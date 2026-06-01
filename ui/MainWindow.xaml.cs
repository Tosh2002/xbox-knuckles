using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Threading;
using Microsoft.Win32;

namespace XboxKnucklesUI;

public partial class MainWindow : Window
{
    // ── Colours ───────────────────────────────────────────────────────────────
    static SolidColorBrush C(byte r, byte g, byte b) => new(Color.FromRgb(r,g,b));
    static readonly SolidColorBrush
        Green    = C(0x22,0xC5,0x5E), Red      = C(0xEF,0x44,0x44),
        Orange   = C(0xF5,0x8A,0x00), Gray     = C(0x6B,0x72,0x80),
        Teal     = C(0x3D,0xBA,0x8A), TealBg   = C(0x0A,0x3D,0x2A),
        PurpleBd = C(0x66,0x63,0xC7), PurpleBg = C(0x1E,0x1B,0x4B),
        Amber    = C(0x9A,0x65,0x10), AmberBg  = C(0x3D,0x20,0x00),
        DimBg    = C(0x1A,0x1F,0x28), DimBd    = C(0x2A,0x30,0x40),
        DimText  = C(0x9C,0xA3,0xAF), White    = C(0xE8,0xE6,0xDF);

    static readonly string[] kGlobalNames = { "Position","Thumbstick","Trackpad" };

    // ── State ─────────────────────────────────────────────────────────────────
    private readonly DispatcherTimer _poll = new();
    private bool _isRunning     = false;
    private bool _suppressCombo = false;
    private bool _everConnected = false;
    private bool _settingsOpen  = false;

    // ── Init ─────────────────────────────────────────────────────────────────
    public MainWindow()
    {
        InitializeComponent();
        Loaded += OnLoaded;
    }

    private void OnLoaded(object s, RoutedEventArgs e)
    {
        LoadSettings();

        _poll.Interval = TimeSpan.FromMilliseconds(700);
        _poll.Tick    += async (_, _) => await PollAsync();

        _ = ConnectFlowAsync();
        _ = SteamVRMonitorAsync();
    }

    // ── Settings ──────────────────────────────────────────────────────────────
    private const string RegKey  = @"Software\XboxKnuckles";
    private const string RegAuto = "AutoConnect";

    private void LoadSettings()
    {
        try
        {
            using var k = Registry.CurrentUser.OpenSubKey(RegKey);
            AutoConnectCheck.IsChecked = (k?.GetValue(RegAuto) as string) == "1";
        }
        catch { }
    }

    private static bool AutoConnectSetting()
    {
        try {
            using var k = Microsoft.Win32.Registry.CurrentUser.OpenSubKey(RegKey);
            return (k?.GetValue(RegAuto) as string) == "1";
        } catch { return false; }
    }

    private void SaveSettings()
    {
        try
        {
            using var k = Registry.CurrentUser.CreateSubKey(RegKey);
            k.SetValue(RegAuto, AutoConnectCheck.IsChecked == true ? "1" : "0");
        }
        catch { }
    }

    private void AutoConnectCheck_Changed(object s, RoutedEventArgs e) => SaveSettings();

    private void SettingsBtn_Click(object s, RoutedEventArgs e)
    {
        _settingsOpen = !_settingsOpen;
        SettingsPanel.Visibility = _settingsOpen ? Visibility.Visible : Visibility.Collapsed;
    }

    // ── Connecting flow ───────────────────────────────────────────────────────
    private static bool IsSteamVRRunning() =>
        Process.GetProcessesByName("vrserver").Length  > 0 ||
        Process.GetProcessesByName("vrmonitor").Length > 0;

    private async Task ConnectFlowAsync()
    {
        if (!IsSteamVRRunning())
        {
            SetConnStatus("Launching SteamVR…");
            try { Process.Start(new ProcessStartInfo(
                    "steam://rungameid/250820") { UseShellExecute = true }); }
            catch { }
            await Task.Delay(4000);
        }

        // Single immediate check — no waiting, no retries
        var st = await DriverClient.GetStatusAsync();
        if (st != null)
        {
            _everConnected = true;
            Dispatcher.Invoke(() =>
            {
                ConnectingOverlay.Visibility = Visibility.Collapsed;
                MainContent.Visibility       = Visibility.Visible;
                _poll.Start();
            });

            if (AutoConnectCheck.IsChecked == true)
            {
                for (int r = 0; r < 5; r++)
                {
                    await DriverClient.StartAsync();
                    await Task.Delay(300);
                    var check = await DriverClient.GetStatusAsync();
                    if (check?.running == true) break;
                }
            }
            return;
        }

        if (IsSteamVRRunning())
            ShowConnError(
                "🔌  Add-on not loaded",
                "The Xbox Knuckles add-on is not responding.\n\n" +
                "Possible reasons:\n" +
                "  •  The add-on is disabled — open SteamVR → Settings → Add-ons\n" +
                "     and make sure 'Xbox → Knuckles' is enabled.\n" +
                "  •  The driver DLL failed to load — check Steam\\logs\\vrserver.txt\n" +
                "  •  Try restarting SteamVR.");
        else
            ShowConnError(
                "🚫  SteamVR is not running",
                "SteamVR could not be started or exited before the add-on connected.\n" +
                "Launch SteamVR manually and try again.");
    }

    private async Task AutoStart()
    {
        await DriverClient.StartAsync();
        await PollAsync();
    }

    private void SetConnStatus(string msg) =>
        Dispatcher.Invoke(() => ConnectStatusText.Text = msg);

    private void ShowConnError(string title, string body) => Dispatcher.Invoke(() =>
    {
        ConnectStatusText.Text     = "Could not connect";
        ConnectProgress.Visibility = Visibility.Collapsed;
        ErrorTitle.Text            = title;
        ErrorText.Text             = body;
        ErrorPanel.Visibility      = Visibility.Visible;
        RetryBtn.Visibility        = Visibility.Visible;
        CloseBtnOverlay.Visibility = Visibility.Visible;
    });

    private void RetryBtn_Click(object s, RoutedEventArgs e)
    {
        ErrorPanel.Visibility      = Visibility.Collapsed;
        RetryBtn.Visibility        = Visibility.Collapsed;
        CloseBtnOverlay.Visibility = Visibility.Collapsed;
        ConnectProgress.Visibility = Visibility.Visible;
        ConnectStatusText.Text     = "Retrying…";
        _ = ConnectFlowAsync();
    }

    private void CloseBtnOverlay_Click(object s, RoutedEventArgs e) => Close();

    // ── SteamVR monitor — closes UI when SteamVR exits ───────────────────────
    private async Task SteamVRMonitorAsync()
    {
        while (!_everConnected) await Task.Delay(2000);
        while (true)
        {
            await Task.Delay(3000);
            if (!IsSteamVRRunning())
            {
                Dispatcher.Invoke(Application.Current.Shutdown);
                return;
            }
        }
    }

    // ── Polling ───────────────────────────────────────────────────────────────
    private async Task PollAsync()
    {
        var s = await DriverClient.GetStatusAsync();
        if (s == null)
        {
            SubtitleText.Text      = "Driver not responding";
            StatusDot.Fill         = Red;
            StatusLabel.Text       = "Lost";
            StatusLabel.Foreground = Red;
            return;
        }

        _isRunning = s.running;

        // Status indicator
        var dot = s.running ? Green : Gray;
        StatusDot.Fill         = dot;
        StatusLabel.Text       = s.running ? "Running" : "Stopped";
        StatusLabel.Foreground = dot;
        SubtitleText.Text      = s.running
            ? "SteamVR Driver — Controllers active"
            : "Press ▶ Start to connect controllers";

        // Xbox dot
        XboxDot.Fill         = s.xbox ? Green : Red;
        XboxLabel.Text       = s.xbox ? "Connected" : "Not found";
        XboxLabel.Foreground = s.xbox ? White : Red;

        GlobalModeLabel.Text = s.globalMode is >= 0 and < 3
            ? kGlobalNames[s.globalMode] : "—";

        HighlightGlobal(s.globalMode);
        AxisModePanel.Opacity = (s.globalMode == 0 && s.running) ? 1.0 : 0.35;
        HighlightAxis(LAxis0, LAxis1, LAxis2, s.leftAxis);
        HighlightAxis(RAxis0, RAxis1, RAxis2, s.rightAxis);
        LOverrideDot.Visibility = s.leftOverride  ? Visibility.Visible : Visibility.Collapsed;
        ROverrideDot.Visibility = s.rightOverride ? Visibility.Visible : Visibility.Collapsed;

        // Start / Stop button
        if (s.running)
        {
            ConnectBtn.Content     = "⏹ Stop Controllers";
            ConnectBtn.Background  = C(0x7C,0x1A,0x1A);
            ConnectBtn.BorderBrush = C(0x6D,0x10,0x10);
        }
        else
        {
            ConnectBtn.Content     = "▶ Start Controllers";
            ConnectBtn.Background  = C(0x14,0x53,0x2A);
            ConnectBtn.BorderBrush = C(0x0E,0x40,0x1F);
        }

        // HMD full-screen overlay — no dismiss option
        bool hmdOk = s.hmdConnected;
        if (hmdOk)
        {
            HmdErrorOverlay.Visibility = Visibility.Collapsed;
        }
        else
        {
            bool posIsZero = s.hmdX == 0f && s.hmdY == 0f && s.hmdZ == 0f;
            HmdWarningDetail.Text = posIsZero
                ? "No VR headset was detected by SteamVR.\n\nPosition tracking will not work until a headset is connected.\n\nCheck cables, restart SteamVR, or verify headset drivers are installed."
                : "The headset was detected but tracking appears to be lost.\n\nCheck your play area and make sure nothing is blocking the sensors.";
            HmdErrorOverlay.Visibility = Visibility.Visible;
        }

        // HMD position diagnostic (shown in Settings panel)
        bool hmdZero = s.hmdX == 0f && s.hmdY == 0f && s.hmdZ == 0f;
        string trackerStatus = App.Tracker?.Status ?? "no tracker";
        HmdPosLabel.Text = hmdZero
            ? $"HMD pos: 0,0,0 — tracker: {trackerStatus}"
            : $"HMD pos: x={s.hmdX:F2} y={s.hmdY:F2} z={s.hmdZ:F2} — {trackerStatus}";
        HmdPosLabel.Foreground = hmdZero ? Red : C(0x4B,0x55,0x63);

        UpdateControllerCombo(s);
    }

    // ── Controller combo ──────────────────────────────────────────────────────
    private void UpdateControllerCombo(DriverStatus s)
    {
        _suppressCombo = true;
        bool[] sl = { s.slot0, s.slot1, s.slot2, s.slot3 };
        var items = new List<string>();
        for (int i = 0; i < 4; i++) if (sl[i]) items.Add($"Slot {i} — Xbox Controller");
        if (items.Count == 0) items.Add(s.xbox ? "Slot 0 (auto)" : "No Xbox controller detected");

        bool changed = items.Count != ControllerCombo.Items.Count;
        if (!changed && items.Count > 0)
            changed = ControllerCombo.Items[0]?.ToString() != items[0];

        if (changed)
        {
            ControllerCombo.Items.Clear();
            foreach (var it in items) ControllerCombo.Items.Add(it);
        }

        int sel = 0, idx = 0;
        for (int i = 0; i < 4; i++)
        {
            if (!sl[i]) continue;
            if (i == s.xInputIndex) { sel = idx; break; }
            idx++;
        }
        if (ControllerCombo.Items.Count > sel) ControllerCombo.SelectedIndex = sel;
        _suppressCombo = false;
    }

    private async void ControllerCombo_SelectionChanged(object s, SelectionChangedEventArgs e)
    {
        if (_suppressCombo || ControllerCombo.SelectedItem == null) return;
        var txt = ControllerCombo.SelectedItem.ToString() ?? "";
        if (txt.StartsWith("Slot ") && txt.Length > 5 && char.IsDigit(txt[5]))
            await DriverClient.SetControllerAsync(txt[5] - '0');
    }

    // ── Highlight helpers ─────────────────────────────────────────────────────
    private void HighlightGlobal(int active)
    {
        Border[] cards = { GMode0, GMode1, GMode2 };
        SolidColorBrush[] bgs = { TealBg, PurpleBg, AmberBg };
        SolidColorBrush[] bds = { Teal,   PurpleBd, Amber   };
        for (int i = 0; i < 3; i++)
        {
            bool on = i == active;
            cards[i].Background      = on ? bgs[i] : DimBg;
            cards[i].BorderBrush     = on ? bds[i] : DimBd;
            cards[i].BorderThickness = new Thickness(on ? 1.5 : 1);
            if (cards[i].Child is StackPanel sp)
                foreach (var ch in sp.Children)
                    if (ch is TextBlock tb)
                        tb.Foreground = on
                            ? (tb.FontWeight == FontWeights.SemiBold ? bds[i] : C(0xD0,0xEE,0xE2))
                            : (tb.FontWeight == FontWeights.SemiBold ? Gray    : DimText);
        }
    }

    private static void HighlightAxis(Border b0, Border b1, Border b2, int active)
    {
        Border[] cards = { b0, b1, b2 };
        for (int i = 0; i < 3; i++)
        {
            bool on = i == active;
            cards[i].Background      = on ? TealBg : DimBg;
            cards[i].BorderBrush     = on ? Teal    : DimBd;
            cards[i].BorderThickness = new Thickness(on ? 1.5 : 1);
            if (cards[i].Child is StackPanel sp)
                foreach (var ch in sp.Children)
                    if (ch is TextBlock tb)
                        tb.Foreground = on
                            ? (tb.FontWeight == FontWeights.SemiBold ? Teal : C(0xD0,0xEE,0xE2))
                            : (tb.FontWeight == FontWeights.SemiBold ? Gray : DimText);
        }
    }

    // ── Button handlers ───────────────────────────────────────────────────────
    private async void ConnectBtn_Click(object s, RoutedEventArgs e)
    {
        if (_isRunning) await DriverClient.StopAsync();
        else            await DriverClient.StartAsync();
        await PollAsync();
    }

    private async void ResetBtn_Click(object s, RoutedEventArgs e) =>
        await DriverClient.ResetAsync();

    private async void VibrateBtn_Click(object s, RoutedEventArgs e)
    {
        await DriverClient.VibrateAsync();
        HapticResultLabel.Text       = "🎮 XInput fired — did you feel it?";
        HapticResultLabel.Foreground = Green;
    }

    private async void HapticTestBtn_Click(object s, RoutedEventArgs e)
    {
        var st = await DriverClient.GetStatusAsync();
        if (st == null) return;
        if (st.totalEvents == 0)
        {
            HapticResultLabel.Text       = $"⚠ 0 total VR events — PollNextEvent is empty";
            HapticResultLabel.Foreground = Red;
        }
        else if (st.hapticCount == 0)
        {
            HapticResultLabel.Text       = $"📡 {st.totalEvents} events, 0 haptic — trigger in-game";
            HapticResultLabel.Foreground = Orange;
        }
        else
        {
            HapticResultLabel.Text       = $"✓ Pipeline OK — haptic events: {st.hapticCount}";
            HapticResultLabel.Foreground = Green;
        }
    }

    protected override void OnClosed(EventArgs e)
    {
        _poll.Stop();
        // Disconnect controllers when UI closes
        _ = DriverClient.StopAsync();
        base.OnClosed(e);
    }
}
