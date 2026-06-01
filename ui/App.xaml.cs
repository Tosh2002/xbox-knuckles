using System;
using System.Diagnostics;
using System.Threading;
using System.Windows;

namespace XboxKnucklesUI;

public partial class App : Application
{
    public static HmdTracker? Tracker { get; private set; }
    private static Mutex? _mutex;

    protected override void OnStartup(StartupEventArgs e)
    {
        // Prevent more than one instance of the UI from running at a time
        _mutex = new Mutex(true, "XboxKnucklesUI_SingleInstance", out bool isNew);
        if (!isNew) { Shutdown(); return; }

        base.OnStartup(e);

        // Start the HMD tracker immediately. It retries internally until
        // SteamVR is available and keeps sending poses every 50 ms.
        Tracker = new HmdTracker();
        Tracker.StartTracking();
    }

    protected override void OnExit(ExitEventArgs e)
    {
        Tracker?.Dispose();
        _mutex?.ReleaseMutex();
        _mutex?.Dispose();
        base.OnExit(e);
    }
}
