using System;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;

namespace XboxKnucklesUI;

// Runs as a background task in the companion UI process.
// Opens its own OpenVR session (as a background app) to read the HMD pose
// and sends it to the driver via the HMDPOS pipe command every 50 ms.
// The driver also reads HMD pose directly via GetRawTrackedDevicePoses in
// RunFrame, so this serves as a secondary source that keeps pose data fresh
// even on frames where the driver's own query returns an invalid pose.
public sealed class HmdTracker : IDisposable
{
    [DllImport("openvr_api.dll", CharSet = CharSet.Ansi, CallingConvention = CallingConvention.Cdecl)]
    static extern IntPtr VR_Init(ref int error, int appType);

    [DllImport("openvr_api.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern void VR_Shutdown();

    [DllImport("openvr_api.dll", CharSet = CharSet.Ansi, CallingConvention = CallingConvention.Cdecl)]
    static extern IntPtr VR_GetGenericInterface(string version, ref int error);

    // FnTable function pointer delegates.
    // The "FnTable:" interface prefix gives plain C function pointers with no
    // hidden this parameter, which is why we can call them directly as delegates.
    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    delegate void GetPosesFn(int eOrigin, float fPred, IntPtr pPoses, uint nPoses);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    delegate int GetDeviceClassFn(uint nDevice);

    // Matches the layout of TrackedDevicePose_t in the OpenVR SDK
    [StructLayout(LayoutKind.Sequential, Pack = 4)]
    struct Pose {
        public float m00, m01, m02, m03; // row 0: right vector + X position
        public float m10, m11, m12, m13; // row 1: up vector    + Y position
        public float m20, m21, m22, m23; // row 2: back vector  + Z position
        public float vx, vy, vz;         // linear velocity
        public float avx, avy, avz;      // angular velocity
        public int   eResult;
        public byte  bValid, bConn;
        public short _pad;
    }

    const int VRApp_Background = 3;
    const int VRApp_Overlay    = 2;
    const int Class_HMD        = 1;
    const int Slot_GetPoses    = 11; // GetDeviceToAbsoluteTrackingPose in IVRSystem FnTable
    const int Slot_GetClass    = 20; // GetTrackedDeviceClass in IVRSystem FnTable

    GetPosesFn?       _getPoses;
    GetDeviceClassFn? _getClass;
    readonly CancellationTokenSource _cts = new();
    bool _initialized;
    public string Status { get; private set; } = "Not started";

    static T ReadSlot<T>(IntPtr fnTable, int slot) where T : Delegate =>
        Marshal.GetDelegateForFunctionPointer<T>(
            Marshal.ReadIntPtr(fnTable, slot * IntPtr.Size));

    private bool TryInit()
    {
        if (_initialized) return true;

        string[] vers = {
            "FnTable:IVRSystem_022", "FnTable:IVRSystem_021",
            "FnTable:IVRSystem_023", "FnTable:IVRSystem_020"
        };

        foreach (int app in new[] { VRApp_Background, VRApp_Overlay })
        {
            try
            {
                int err = 0;
                VR_Init(ref err, app);
                if (err != 0) {
                    Status = $"VR_Init err={err} (appType={app})";
                    try { VR_Shutdown(); } catch { }
                    continue;
                }

                foreach (var ver in vers)
                {
                    int se = 0;
                    IntPtr ft = VR_GetGenericInterface(ver, ref se);
                    if (ft == IntPtr.Zero || se != 0) continue;

                    var gp = ReadSlot<GetPosesFn>(ft, Slot_GetPoses);
                    var gc = ReadSlot<GetDeviceClassFn>(ft, Slot_GetClass);

                    var test = FindHmd(gp, gc);
                    if (test == null) continue;

                    _getPoses    = gp;
                    _getClass    = gc;
                    _initialized = true;
                    Status       = $"OK ({ver})  HMD y={test.Value.y:F2}m";
                    return true;
                }
                VR_Shutdown();
            }
            catch (Exception ex) {
                Status = ex.Message;
                try { VR_Shutdown(); } catch { }
            }
        }
        Status = "VR_Init failed";
        return false;
    }

    // Find the HMD in the tracked device array and return its position and yaw.
    // Tries the raw tracking universe first because it matches the coordinate
    // space the driver uses for vecPosition. Falls back to standing universe
    // if the raw query returns no valid HMD pose.
    static (float x, float y, float z, float yaw)?
        FindHmd(GetPosesFn gp, GetDeviceClassFn gc)
    {
        const int Max = 16;
        int sz = Marshal.SizeOf<Pose>();
        IntPtr buf = Marshal.AllocHGlobal(sz * Max);
        try
        {
            foreach (int uni in new[] { 2, 1 }) // 2 = raw, 1 = standing
            {
                for (int i = 0; i < sz * Max; i++) Marshal.WriteByte(buf, i, 0);
                gp(uni, 0f, buf, Max);

                for (uint d = 0; d < Max; d++)
                {
                    if (gc(d) != Class_HMD) continue;
                    var p = Marshal.PtrToStructure<Pose>(
                        (IntPtr)(buf.ToInt64() + d * sz));
                    if (p.bValid == 0) continue;
                    return (p.m03, p.m13, p.m23, MathF.Atan2(p.m02, p.m22));
                }
            }
            return null;
        }
        finally { Marshal.FreeHGlobal(buf); }
    }

    (float x, float y, float z, float yaw)? QueryPose()
    {
        if (_getPoses == null || _getClass == null) return null;
        try { return FindHmd(_getPoses, _getClass); }
        catch {
            _initialized = false;
            _getPoses    = null;
            _getClass    = null;
            try { VR_Shutdown(); } catch { }
            return null;
        }
    }

    public void StartTracking()
    {
        Task.Run(async () =>
        {
            while (!_cts.Token.IsCancellationRequested)
            {
                if (!_initialized)
                {
                    TryInit();
                    if (!_initialized) {
                        try { await Task.Delay(5000, _cts.Token); } catch { return; }
                        continue;
                    }
                }
                var p = QueryPose();
                if (p.HasValue)
                    _ = DriverClient.SendHmdPoseAsync(
                        p.Value.x, p.Value.y, p.Value.z, p.Value.yaw);
                try { await Task.Delay(50, _cts.Token); } catch { return; }
            }
        }, _cts.Token);
    }

    public void InitHapticTest() { }
    public bool TriggerHapticOnControllers(uint l, uint r) => false;

    public void Dispose()
    {
        _cts.Cancel();
        if (_initialized) try { VR_Shutdown(); } catch { }
    }
}
