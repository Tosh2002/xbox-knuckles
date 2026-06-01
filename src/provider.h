#pragma once
#include <openvr_driver.h>
#include <windows.h>
#include <Xinput.h>
#include <memory>
#include <chrono>
#include <atomic>
#include <thread>
#include <string>
#include "controller_device.h"

extern "C" __declspec(dllexport) void* HmdDriverFactory(const char*, int*);

// Ordinal 100 in xinput1_3.dll -- reads XInput state even when the application
// does not have focus. Used so controller input works while SteamVR is active.
using XInputNoFocusFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);

class XboxKnucklesProvider : public vr::IServerTrackedDeviceProvider {
public:
    vr::EVRInitError   Init(vr::IVRDriverContext* pContext) override;
    void               Cleanup()                            override;
    const char* const* GetInterfaceVersions()               override;
    void               RunFrame()                           override;
    bool               ShouldBlockStandbyMode()             override { return false; }
    void               EnterStandby()                       override {}
    void               LeaveStandby()                       override {}

    // Shared state -- written by RunFrame, read by the pipe thread for STATUS
    std::atomic<bool>  m_paused{false};
    std::atomic<int>   m_globalMode{0};
    std::atomic<int>   m_leftAxisMode{0};
    std::atomic<int>   m_rightAxisMode{0};
    std::atomic<float> m_hmdX{0}, m_hmdY{0}, m_hmdZ{0}, m_hmdYaw{0};
    std::atomic<bool>  m_hmdConnected{false};
    std::atomic<bool>  m_running{false};
    std::atomic<int>   m_xInputIndex{0};
    std::atomic<int>   m_totalEventsReceived{0};
    std::atomic<int>   m_hapticEventsReceived{0};
    std::atomic<bool>  m_leftStickOverride{false};
    std::atomic<bool>  m_rightStickOverride{false};

private:
    std::unique_ptr<ControllerDevice> m_left;
    std::unique_ptr<ControllerDevice> m_right;

    XInputNoFocusFn m_xInputNoFocus = nullptr;
    DWORD PollXInput(DWORD idx, XINPUT_STATE* state);

    // D-pad down: short press cycles global mode, long press toggles positioning lock
    bool  m_dpadDown        = false;
    float m_dpadHoldSec     = 0.f;
    bool  m_dpadLongActive  = false;
    bool  m_dpadFreezeActive = false;
    float m_frozenRightX    = 0.f;
    float m_frozenRightY    = 0.f;

    // D-pad up: reset both controllers to default position
    bool  m_dpadUpWas = false;

    // D-pad left/right: long press toggles per-stick mode override
    bool  m_dpadLDown = false, m_dpadRDown = false;
    float m_dpadLHoldSec = 0.f, m_dpadRHoldSec = 0.f;
    bool  m_dpadLLongDone = false, m_dpadRLongDone = false;

    // L3/R3: short press cycles axis mode for the respective controller
    bool  m_l3Down = false, m_r3Down = false;
    float m_l3HoldSec = 0.f, m_r3HoldSec = 0.f;
    bool  m_l3LongDone = false, m_r3LongDone = false;

    static constexpr float kLongPressSec = 0.50f;

    std::chrono::steady_clock::time_point m_lastFrame;

    // Vibration test triggered by the UI test button
    bool  m_vibrateTest = false;
    std::chrono::steady_clock::time_point m_vibrateStopTime{};

    // Named pipe IPC -- a background thread runs PipeServerLoop, receives
    // commands from the companion UI and writes JSON responses back
    std::thread       m_pipeThread;
    std::atomic<bool> m_pipeRunning{false};
    void PipeServerLoop();
    void HandleCommand(const std::string& cmd, HANDLE pipe);
};
