using System;
using System.Globalization;
using System.IO;
using System.IO.Pipes;
using System.Text;
using System.Text.Json;
using System.Threading.Tasks;

namespace XboxKnucklesUI;

// Sends commands to the driver over a named pipe and reads JSON responses.
// Each call opens a new connection, sends one command, reads one response,
// and closes. The driver handles one request per connection on its end.
public static class DriverClient
{
    private const string PipeName  = "XboxKnucklesDriver";
    private const int    TimeoutMs = 1000;

    public static async Task<string?> SendAsync(string command)
    {
        try
        {
            using var pipe = new NamedPipeClientStream(
                ".", PipeName, PipeDirection.InOut, PipeOptions.Asynchronous);
            await pipe.ConnectAsync(TimeoutMs).ConfigureAwait(false);
            using var w = new StreamWriter(pipe, Encoding.ASCII, leaveOpen: true) { AutoFlush = true };
            using var r = new StreamReader(pipe, Encoding.ASCII, leaveOpen: true);
            await w.WriteLineAsync(command).ConfigureAwait(false);
            await pipe.FlushAsync().ConfigureAwait(false);
            return await r.ReadLineAsync().ConfigureAwait(false);
        }
        catch (Exception ex)
        {
            System.Diagnostics.Debug.WriteLine($"Pipe [{command}]: {ex.Message}");
            return null;
        }
    }

    // Sends HMD pose to the driver using a write-only pipe with a short timeout.
    // Called every 50 ms by HmdTracker; fire-and-forget so the tracker loop
    // never blocks on a slow or unavailable driver.
    public static async Task SendHmdPoseAsync(float x, float y, float z, float yaw)
    {
        try
        {
            using var pipe = new NamedPipeClientStream(
                ".", PipeName, PipeDirection.Out, PipeOptions.Asynchronous);
            await pipe.ConnectAsync(200).ConfigureAwait(false);
            var bytes = Encoding.ASCII.GetBytes(
                string.Format(CultureInfo.InvariantCulture,
                    "HMDPOS {0:F4} {1:F4} {2:F4} {3:F4}\n", x, y, z, yaw));
            await pipe.WriteAsync(bytes).ConfigureAwait(false);
            await pipe.FlushAsync().ConfigureAwait(false);
        }
        catch { }
    }

    public static async Task<DriverStatus?> GetStatusAsync()
    {
        var raw = await SendAsync("STATUS").ConfigureAwait(false);
        if (raw == null) return null;
        try { return JsonSerializer.Deserialize<DriverStatus>(raw); }
        catch { return null; }
    }

    public static Task PauseAsync()                 => SendAsync("PAUSE");
    public static Task ResumeAsync()                => SendAsync("RESUME");
    public static Task StopAsync()                  => SendAsync("STOP");
    public static Task StartAsync()                 => SendAsync("START");
    public static Task ResetAsync()                 => SendAsync("RESET");
    public static Task VibrateAsync()               => SendAsync("VIBRATE");
    public static Task SetGlobalModeAsync(int m)    => SendAsync($"GLOBALMODE {m}");
    public static Task SetControllerAsync(int slot) => SendAsync($"SETCONTROLLER {slot}");
}

public record DriverStatus(
    bool  paused,
    bool  running,
    int   globalMode,
    int   leftAxis,
    int   rightAxis,
    bool  xbox,
    bool  leftOverride,
    bool  rightOverride,
    int   hapticCount,
    int   totalEvents,
    uint  leftIndex,
    uint  rightIndex,
    int   xInputIndex,
    bool  slot0,
    bool  slot1,
    bool  slot2,
    bool  slot3,
    float hmdX,
    float hmdY,
    float hmdZ,
    bool  hmdConnected
);
