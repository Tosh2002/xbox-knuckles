#include "provider.h"
#include <shellapi.h>
#include <thread>
#include <chrono>
#include <string>
#include <sstream>
#include <cmath>

static const char* const k_InterfaceVersions[] = {
    vr::ITrackedDeviceServerDriver_Version,
    vr::IServerTrackedDeviceProvider_Version,
    nullptr
};

static constexpr wchar_t kPipeName[] = L"\\\\.\\pipe\\XboxKnucklesDriver";

DWORD XboxKnucklesProvider::PollXInput(DWORD idx, XINPUT_STATE* state) {
    if (m_xInputNoFocus) return m_xInputNoFocus(idx, state);
    return XInputGetState(idx, state);
}

// ── Init / Cleanup ────────────────────────────────────────────────────────────

vr::EVRInitError XboxKnucklesProvider::Init(vr::IVRDriverContext* pContext) {
    VR_INIT_SERVER_DRIVER_CONTEXT(pContext);

    // Launch the companion UI from the ui\ folder next to the driver DLL.
    // The vrmanifest auto_launch flag also handles this after the installer
    // registers the manifest with SteamVR, so on subsequent launches SteamVR
    // opens the UI itself. ShellExecuteW ensures it opens on first install too.
    {
        HMODULE hMod = nullptr;
        if (GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&HmdDriverFactory), &hMod))
        {
            WCHAR dll[MAX_PATH]{};
            if (GetModuleFileNameW(hMod, dll, MAX_PATH)) {
                std::wstring p(dll);
                auto pos = p.rfind(L"bin\\win64\\");
                if (pos != std::wstring::npos) {
                    std::wstring ui = p.substr(0, pos) + L"ui\\XboxKnucklesUI.exe";
                    ShellExecuteW(nullptr, L"open", ui.c_str(),
                                  nullptr, nullptr, SW_SHOWNORMAL);
                }
            }
        }
    }

    // Load the no-focus XInput function from xinput1_3.dll (ordinal 100).
    // This lets the driver read controller state while SteamVR has focus.
    HMODULE hXi = LoadLibraryW(L"xinput1_3.dll");
    if (hXi)
        m_xInputNoFocus = reinterpret_cast<XInputNoFocusFn>(
            GetProcAddress(hXi, (LPCSTR)100));

    m_left  = std::make_unique<ControllerDevice>(true);
    m_right = std::make_unique<ControllerDevice>(false);

    vr::VRServerDriverHost()->TrackedDeviceAdded(
        "XBOX_KNU_LEFT_0",  vr::TrackedDeviceClass_Controller, m_left.get());
    vr::VRServerDriverHost()->TrackedDeviceAdded(
        "XBOX_KNU_RIGHT_0", vr::TrackedDeviceClass_Controller, m_right.get());


    m_lastFrame   = std::chrono::steady_clock::now();
    m_pipeRunning = true;
    m_pipeThread  = std::thread(&XboxKnucklesProvider::PipeServerLoop, this);
    return vr::VRInitError_None;
}

void XboxKnucklesProvider::Cleanup() {
    // Stop any active vibration before disconnecting
    XINPUT_VIBRATION vib{};
    XInputSetState(m_xInputIndex.load(), &vib);

    // Wake the pipe thread by opening a dummy connection so it exits its loop
    m_pipeRunning = false;
    HANDLE h = CreateFileW(kPipeName, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    if (m_pipeThread.joinable()) m_pipeThread.join();

    m_left.reset();
    m_right.reset();
    VR_CLEANUP_SERVER_DRIVER_CONTEXT();
}

const char* const* XboxKnucklesProvider::GetInterfaceVersions() {
    return k_InterfaceVersions;
}

void XboxKnucklesProvider::RunFrame() {
    auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - m_lastFrame).count();
    dt = (dt > 0.1f) ? 0.1f : dt; // cap delta to avoid large jumps after stalls
    m_lastFrame = now;

    // Drain SteamVR event queue and forward haptic events to XInput motors
    {
        vr::VREvent_t ev;
        while (vr::VRServerDriverHost()->PollNextEvent(&ev, sizeof(ev))) {
            m_totalEventsReceived.fetch_add(1);
            if (ev.eventType == vr::VREvent_Input_HapticVibration) {
                m_hapticEventsReceived.fetch_add(1);
                auto& h = ev.data.hapticVibration;
                if (h.componentHandle == m_left->GetHapticHandle()
                    || ev.trackedDeviceIndex == m_left->GetObjectId())
                    m_left->TriggerHapticVibrationAction(0,0,
                        h.fDurationSeconds, h.fFrequency, h.fAmplitude);
                else if (h.componentHandle == m_right->GetHapticHandle()
                         || ev.trackedDeviceIndex == m_right->GetObjectId())
                    m_right->TriggerHapticVibrationAction(0,0,
                        h.fDurationSeconds, h.fFrequency, h.fAmplitude);
            }
        }
    }

    // Read XInput state for the selected controller slot
    XINPUT_STATE xi{};
    bool hasInput = (PollXInput(m_xInputIndex.load(), &xi) == ERROR_SUCCESS);

    if (hasInput) {
        auto& g = xi.Gamepad;

        // D-pad up: reset both controllers to their default arm positions
        bool dpadUp = (g.wButtons & XINPUT_GAMEPAD_DPAD_UP) != 0;
        if (dpadUp && !m_dpadUpWas) { m_left->ResetPose(); m_right->ResetPose(); }
        m_dpadUpWas = dpadUp;

        // D-pad down: short press cycles global mode (position/thumbstick/trackpad)
        //             long press toggles positioning lock on the right stick
        bool dpadNow = (g.wButtons & XINPUT_GAMEPAD_DPAD_DOWN) != 0;
        if (dpadNow && !m_dpadDown) { m_dpadHoldSec = 0.f; m_dpadLongActive = false; }
        if (dpadNow) {
            m_dpadHoldSec += dt;
            if (!m_dpadLongActive && m_dpadHoldSec >= kLongPressSec) {
                m_dpadLongActive = true;
                if (!m_dpadFreezeActive) {
                    if (m_globalMode.load() == static_cast<int>(GlobalMode::Thumbstick)) {
                        m_frozenRightX = ControllerDevice::NormAxis(g.sThumbRX);
                        m_frozenRightY = ControllerDevice::NormAxis(g.sThumbRY);
                        m_globalMode.store(static_cast<int>(GlobalMode::Position));
                        m_leftStickOverride.store(false);
                        m_rightStickOverride.store(false);
                        m_dpadFreezeActive = true;
                    }
                } else {
                    m_globalMode.store(static_cast<int>(GlobalMode::Thumbstick));
                    m_frozenRightX = m_frozenRightY = 0.f;
                    m_dpadFreezeActive = false;
                }
            }
        } else if (m_dpadDown && !m_dpadLongActive) {
            if (m_dpadFreezeActive) {
                m_globalMode.store(static_cast<int>(GlobalMode::Thumbstick));
                m_frozenRightX = m_frozenRightY = 0.f;
                m_dpadFreezeActive = false;
            } else {
                int next = (m_globalMode.load() + 1) % static_cast<int>(GlobalMode::COUNT);
                m_globalMode.store(next);
                m_leftStickOverride.store(false);
                m_rightStickOverride.store(false);
            }
        }
        m_dpadDown = dpadNow;

        // D-pad left long press: toggle left stick between position and thumbstick mode
        bool dpadL = (g.wButtons & XINPUT_GAMEPAD_DPAD_LEFT) != 0;
        if (dpadL && !m_dpadLDown) { m_dpadLHoldSec = 0.f; m_dpadLLongDone = false; }
        if (dpadL) {
            m_dpadLHoldSec += dt;
            if (!m_dpadLLongDone && m_dpadLHoldSec >= kLongPressSec) {
                m_dpadLLongDone = true;
                m_leftStickOverride.store(!m_leftStickOverride.load());
            }
        }
        m_dpadLDown = dpadL;

        // D-pad right long press: toggle right stick between position and thumbstick mode
        bool dpadR = (g.wButtons & XINPUT_GAMEPAD_DPAD_RIGHT) != 0;
        if (dpadR && !m_dpadRDown) { m_dpadRHoldSec = 0.f; m_dpadRLongDone = false; }
        if (dpadR) {
            m_dpadRHoldSec += dt;
            if (!m_dpadRLongDone && m_dpadRHoldSec >= kLongPressSec) {
                m_dpadRLongDone = true;
                m_rightStickOverride.store(!m_rightStickOverride.load());
            }
        }
        m_dpadRDown = dpadR;

        // L3 short press: cycle left controller axis mode (YX -> ZRoll -> PitchYaw)
        bool l3Now = (g.wButtons & XINPUT_GAMEPAD_LEFT_THUMB) != 0;
        if (l3Now && !m_l3Down) { m_l3HoldSec = 0.f; m_l3LongDone = false; }
        if (l3Now) {
            m_l3HoldSec += dt;
            if (!m_l3LongDone && m_l3HoldSec >= kLongPressSec) m_l3LongDone = true;
        } else if (m_l3Down && !m_l3LongDone)
            m_leftAxisMode.store((m_leftAxisMode.load() + 1) % static_cast<int>(DriveMode::COUNT));
        m_l3Down = l3Now;

        // R3 short press: cycle right controller axis mode (YX -> ZRoll -> PitchYaw)
        bool r3Now = (g.wButtons & XINPUT_GAMEPAD_RIGHT_THUMB) != 0;
        if (r3Now && !m_r3Down) { m_r3HoldSec = 0.f; m_r3LongDone = false; }
        if (r3Now) {
            m_r3HoldSec += dt;
            if (!m_r3LongDone && m_r3HoldSec >= kLongPressSec) m_r3LongDone = true;
        } else if (m_r3Down && !m_r3LongDone)
            m_rightAxisMode.store((m_rightAxisMode.load() + 1) % static_cast<int>(DriveMode::COUNT));
        m_r3Down = r3Now;
    }

    // Resolve effective per-stick mode, accounting for per-stick overrides.
    // An override swaps the stick between position and thumbstick mode
    // independently of the global mode setting.
    GlobalMode gMode    = static_cast<GlobalMode>(m_globalMode.load());
    bool       paused   = m_paused.load();
    bool lOver = m_leftStickOverride.load(), rOver = m_rightStickOverride.load();
    GlobalMode effLeft  = lOver ? (gMode == GlobalMode::Position ? GlobalMode::Thumbstick : GlobalMode::Position) : gMode;
    GlobalMode effRight = rOver ? (gMode == GlobalMode::Position ? GlobalMode::Thumbstick : GlobalMode::Position) : gMode;

    bool running = m_running.load();
    m_left->SetConnected(running);
    m_right->SetConnected(running);
    int xSlot = m_xInputIndex.load();
    m_left->SetXInputSlot(xSlot);
    m_right->SetXInputSlot(xSlot);

    // Read the HMD pose from SteamVR. Device index 0 is always the HMD.
    // GetRawTrackedDevicePoses returns poses in the raw tracking coordinate
    // space, which matches the space the driver uses for vecPosition.
    {
        vr::TrackedDevicePose_t hmdPose{};
        vr::VRServerDriverHost()->GetRawTrackedDevicePoses(0.f, &hmdPose, 1);
        m_hmdConnected.store(hmdPose.bDeviceIsConnected);
        if (hmdPose.bPoseIsValid) {
            const auto& mat = hmdPose.mDeviceToAbsoluteTracking.m;
            m_hmdX.store(mat[0][3]);
            m_hmdY.store(mat[1][3]);
            m_hmdZ.store(mat[2][3]);
            // Yaw from the rotation matrix: atan2(right.z, back.z)
            m_hmdYaw.store(atan2f(mat[0][2], mat[2][2]));
        }
    }

    // Push current HMD pose to both controllers so they position relative to the headset
    float hx = m_hmdX.load(), hy = m_hmdY.load(), hz = m_hmdZ.load(), hyw = m_hmdYaw.load();
    m_left->SetHmdPose(hx, hy, hz, hyw);
    m_right->SetHmdPose(hx, hy, hz, hyw);

    // Apply right stick freeze when positioning lock is active
    m_right->SetThumbstickFreeze(m_dpadFreezeActive, m_frozenRightX, m_frozenRightY);
    m_left->SetThumbstickFreeze(false);

    m_left->m_dt  = dt;
    m_right->m_dt = dt;
    m_left->RunFrame(xi,  static_cast<DriveMode>(m_leftAxisMode.load()),  effLeft,  paused || !hasInput);
    m_right->RunFrame(xi, static_cast<DriveMode>(m_rightAxisMode.load()), effRight, paused || !hasInput);
}

// ── Named pipe command handler ────────────────────────────────────────────────

void XboxKnucklesProvider::HandleCommand(const std::string& cmd, HANDLE pipe) {
    std::string resp;

    if (cmd == "STATUS") {
        XINPUT_STATE xi{};
        bool xboxOk = (PollXInput(m_xInputIndex.load(), &xi) == ERROR_SUCCESS);
        // Scan all 4 XInput slots so the UI can show which are connected
        bool s0=false, s1=false, s2=false, s3=false;
        { XINPUT_STATE tmp{}; s0 = (XInputGetState(0, &tmp) == ERROR_SUCCESS); }
        { XINPUT_STATE tmp{}; s1 = (XInputGetState(1, &tmp) == ERROR_SUCCESS); }
        { XINPUT_STATE tmp{}; s2 = (XInputGetState(2, &tmp) == ERROR_SUCCESS); }
        { XINPUT_STATE tmp{}; s3 = (XInputGetState(3, &tmp) == ERROR_SUCCESS); }
        std::ostringstream ss;
        ss << "{\"paused\":"        << (m_paused.load()             ? "true" : "false")
           << ",\"running\":"       << (m_running.load()            ? "true" : "false")
           << ",\"globalMode\":"    <<  m_globalMode.load()
           << ",\"leftAxis\":"      <<  m_leftAxisMode.load()
           << ",\"rightAxis\":"     <<  m_rightAxisMode.load()
           << ",\"xbox\":"          << (xboxOk                      ? "true" : "false")
           << ",\"leftOverride\":"  << (m_leftStickOverride.load()  ? "true" : "false")
           << ",\"rightOverride\":" << (m_rightStickOverride.load() ? "true" : "false")
           << ",\"hapticCount\":"   <<  m_hapticEventsReceived.load()
           << ",\"totalEvents\":"   <<  m_totalEventsReceived.load()
           << ",\"leftIndex\":"     <<  m_left->GetObjectId()
           << ",\"rightIndex\":"    <<  m_right->GetObjectId()
           << ",\"xInputIndex\":"   <<  m_xInputIndex.load()
           << ",\"slot0\":"         << (s0 ? "true" : "false")
           << ",\"slot1\":"         << (s1 ? "true" : "false")
           << ",\"slot2\":"         << (s2 ? "true" : "false")
           << ",\"slot3\":"         << (s3 ? "true" : "false")
           << ",\"hmdX\":"          <<  m_hmdX.load()
           << ",\"hmdY\":"          <<  m_hmdY.load()
           << ",\"hmdZ\":"          <<  m_hmdZ.load()
           << ",\"hmdConnected\":"  << (m_hmdConnected.load()       ? "true" : "false")
           << "}";
        resp = ss.str();
    }
    else if (cmd == "PAUSE")  { m_paused.store(true);  resp = "OK"; }
    else if (cmd == "RESUME") { m_paused.store(false); resp = "OK"; }
    else if (cmd == "STOP")   { m_running.store(false); resp = "OK"; }
    else if (cmd == "START")  { m_running.store(true);  resp = "OK"; }
    else if (cmd == "RESET")  { m_left->ResetPose(); m_right->ResetPose(); resp = "OK"; }
    else if (cmd == "VIBRATE") {
        // 300 ms test pulse at ~80% strength to confirm XInput vibration is working
        int slot = m_xInputIndex.load();
        XINPUT_VIBRATION vib{};
        vib.wLeftMotorSpeed = vib.wRightMotorSpeed = 52428;
        XInputSetState(slot, &vib);
        std::thread([slot]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            XINPUT_VIBRATION stop{};
            XInputSetState(slot, &stop);
        }).detach();
        resp = "OK";
    }
    else if (cmd.rfind("GLOBALMODE ", 0) == 0) {
        int v = std::stoi(cmd.substr(11));
        if (v >= 0 && v < static_cast<int>(GlobalMode::COUNT)) m_globalMode.store(v);
        resp = "OK";
    }
    else if (cmd.rfind("SETCONTROLLER ", 0) == 0) {
        int v = std::stoi(cmd.substr(14));
        if (v >= 0 && v <= 3) m_xInputIndex.store(v);
        resp = "OK";
    }
    else if (cmd.rfind("HMDPOS ", 0) == 0) {
        // Fallback HMD pose from the companion UI's own OpenVR session.
        // RunFrame also reads pose directly via GetRawTrackedDevicePoses,
        // so this path only matters if that call returns an invalid pose.
        float x = 0, y = 0, z = 0, yaw = 0;
        std::istringstream ss(cmd.substr(7));
        ss >> x >> y >> z >> yaw;
        m_hmdX.store(x); m_hmdY.store(y); m_hmdZ.store(z); m_hmdYaw.store(yaw);
        resp = "OK";
    }
    else { resp = "ERR unknown"; }

    resp += "\n";
    DWORD w;
    WriteFile(pipe, resp.c_str(), static_cast<DWORD>(resp.size()), &w, nullptr);
}

// ── Named pipe server ─────────────────────────────────────────────────────────
// Each connection is a single request/response pair. The server creates a new
// pipe instance for every connection so the UI and driver never block each other.

void XboxKnucklesProvider::PipeServerLoop() {
    while (m_pipeRunning) {
        HANDLE pipe = CreateNamedPipeW(kPipeName,
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            PIPE_UNLIMITED_INSTANCES, 4096, 4096, 0, nullptr);
        if (pipe == INVALID_HANDLE_VALUE) { Sleep(500); continue; }
        if (!ConnectNamedPipe(pipe, nullptr) &&
            GetLastError() != ERROR_PIPE_CONNECTED) {
            CloseHandle(pipe); continue;
        }
        char buf[512]{};
        DWORD read = 0;
        if (ReadFile(pipe, buf, sizeof(buf) - 1, &read, nullptr) && read > 0) {
            std::string cmd(buf, read);
            while (!cmd.empty() && (cmd.back() == '\n' || cmd.back() == '\r'))
                cmd.pop_back();
            if (!cmd.empty()) HandleCommand(cmd, pipe);
        }
        FlushFileBuffers(pipe);
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
}
