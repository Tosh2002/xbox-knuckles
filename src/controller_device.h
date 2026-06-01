#pragma once
#include <openvr_driver.h>
#include <windows.h>
#include <Xinput.h>
#include <cstring>

enum class DriveMode : int { YX=0, ZRoll, PitchYaw, COUNT };
enum class GlobalMode : int { Position=0, Thumbstick, Trackpad, COUNT };

struct ArmState {
    float azimuth=0.f, elevation=0.f, reach=0.35f, yaw=0.f, pitch=0.f, roll=0.f;
    void Reset(bool l) {
        azimuth   = l ? -0.35f :  0.35f;
        elevation = -0.20f;
        reach     =  0.35f;
        yaw       = l ?  0.20f : -0.20f;
        pitch     = -0.10f;
        roll      =  0.f;
    }
};

// ControllerDevice inherits from both ITrackedDeviceServerDriver and IVRDriverInput.
// The dual inheritance is required for haptic feedback to work. SteamVR calls
// GetComponent(IVRDriverInput_Version) to obtain the input interface, and then
// calls TriggerHapticVibrationAction on it when the game requests haptics.
// This function must stay at vtable slot 7 of IVRDriverInput -- slots 0-6 are
// the other interface methods implemented as no-ops for interface compliance.
class ControllerDevice
    : public vr::ITrackedDeviceServerDriver
    , public vr::IVRDriverInput
{
public:
    explicit ControllerDevice(bool isLeft);

    // ITrackedDeviceServerDriver
    vr::EVRInitError Activate(uint32_t objectId) override;
    void Deactivate() override;
    void EnterStandby() override {}
    void DebugRequest(const char*, char*, uint32_t) override {}
    vr::DriverPose_t GetPose() override;

    void* GetComponent(const char* pchName) override {
        if (strcmp(pchName, vr::IVRDriverInput_Version) == 0)
            return static_cast<vr::IVRDriverInput*>(this);
        return nullptr;
    }

    // IVRDriverInput -- no-op implementations required by the interface
    vr::EVRInputError CreateBooleanComponent(
        vr::PropertyContainerHandle_t, const char*, vr::VRInputComponentHandle_t*) override
        { return vr::VRInputError_None; }
    vr::EVRInputError UpdateBooleanComponent(
        vr::VRInputComponentHandle_t, bool, double) override
        { return vr::VRInputError_None; }
    vr::EVRInputError CreateScalarComponent(
        vr::PropertyContainerHandle_t, const char*, vr::VRInputComponentHandle_t*,
        vr::EVRScalarType, vr::EVRScalarUnits) override
        { return vr::VRInputError_None; }
    vr::EVRInputError UpdateScalarComponent(
        vr::VRInputComponentHandle_t, float, double) override
        { return vr::VRInputError_None; }
    vr::EVRInputError CreateHapticComponent(
        vr::PropertyContainerHandle_t, const char*, vr::VRInputComponentHandle_t*) override
        { return vr::VRInputError_None; }
    vr::EVRInputError CreateSkeletonComponent(
        vr::PropertyContainerHandle_t, const char*, const char*, const char*,
        vr::EVRSkeletalTrackingLevel, const vr::VRBoneTransform_t*,
        uint32_t, vr::VRInputComponentHandle_t*) override
        { return vr::VRInputError_None; }
    vr::EVRInputError UpdateSkeletonComponent(
        vr::VRInputComponentHandle_t, vr::EVRSkeletalMotionRange,
        const vr::VRBoneTransform_t*, uint32_t) override
        { return vr::VRInputError_None; }

    // Slot 7: SteamVR calls this when a game requests haptic feedback.
    // Translates the VR haptic parameters into XInput motor speeds and
    // fires an async thread to stop the motor after the requested duration.
    virtual void TriggerHapticVibrationAction(
        vr::PropertyContainerHandle_t container,
        uint32_t  componentIndex,
        float     durationSec,
        float     frequency,
        float     amplitude);

    // IVRDriverInput methods added in newer OpenVR SDK versions
    vr::EVRInputError CreatePoseComponent(
        vr::PropertyContainerHandle_t, const char*, vr::VRInputComponentHandle_t*) override
        { return vr::VRInputError_None; }
    vr::EVRInputError UpdatePoseComponent(
        vr::VRInputComponentHandle_t, const vr::HmdMatrix34_t*, double) override
        { return vr::VRInputError_None; }
    vr::EVRInputError CreateEyeTrackingComponent(
        vr::PropertyContainerHandle_t, const char*, vr::VRInputComponentHandle_t*) override
        { return vr::VRInputError_None; }
    vr::EVRInputError UpdateEyeTrackingComponent(
        vr::VRInputComponentHandle_t, const vr::VREyeTrackingData_t*, double) override
        { return vr::VRInputError_None; }

    // Called every frame by the provider with the current XInput state
    void RunFrame(const XINPUT_STATE& xi, DriveMode dm, GlobalMode gm, bool paused);

    void SetHmdPose(float x, float y, float z, float yaw) {
        m_hmdX = x; m_hmdY = y; m_hmdZ = z; m_hmdYaw = yaw;
    }
    void SetConnected(bool c)    { m_connected = c; }
    void SetXInputSlot(int s)    { m_xInputSlot = s; }
    void SetThumbstickFreeze(bool active, float x = 0, float y = 0) {
        m_thumbFreeze = active; m_thumbFreezeX = x; m_thumbFreezeY = y;
    }
    void ResetPose()             { m_arm.Reset(m_isLeft); }
    uint32_t GetObjectId()       { return m_objectId; }
    vr::VRInputComponentHandle_t GetHapticHandle() { return m_hapticComponent; }

    float m_dt = 0.f;

    static float NormAxis(SHORT r);
    static float NormTrigger(BYTE r);

private:
    bool     m_isLeft;
    uint32_t m_objectId = vr::k_unTrackedDeviceIndexInvalid;
    ArmState m_arm;
    bool     m_connected = true;
    int      m_xInputSlot = 0;
    float    m_hmdX = 0, m_hmdY = 0, m_hmdZ = 0, m_hmdYaw = 0;
    bool     m_thumbFreeze = false;
    float    m_thumbFreezeX = 0, m_thumbFreezeY = 0;

    vr::VRInputComponentHandle_t
        m_triggerValue    = vr::k_ulInvalidInputComponentHandle,
        m_triggerClick    = vr::k_ulInvalidInputComponentHandle,
        m_gripValue       = vr::k_ulInvalidInputComponentHandle,
        m_gripForce       = vr::k_ulInvalidInputComponentHandle,
        m_gripClick       = vr::k_ulInvalidInputComponentHandle,
        m_buttonA         = vr::k_ulInvalidInputComponentHandle,
        m_buttonB         = vr::k_ulInvalidInputComponentHandle,
        m_system          = vr::k_ulInvalidInputComponentHandle,
        m_thumbstickX     = vr::k_ulInvalidInputComponentHandle,
        m_thumbstickY     = vr::k_ulInvalidInputComponentHandle,
        m_thumbstickClk   = vr::k_ulInvalidInputComponentHandle,
        m_thumbstickTouch = vr::k_ulInvalidInputComponentHandle,
        m_trackpadX       = vr::k_ulInvalidInputComponentHandle,
        m_trackpadY       = vr::k_ulInvalidInputComponentHandle,
        m_trackpadClk     = vr::k_ulInvalidInputComponentHandle,
        m_trackpadTouch   = vr::k_ulInvalidInputComponentHandle,
        m_hapticComponent = vr::k_ulInvalidInputComponentHandle;

    void UpdateArm(const XINPUT_STATE& xi, DriveMode dm);
    void UpdateButtons(const XINPUT_STATE& xi, GlobalMode gm);
    static float Deadzone(float v, float dz = 0.12f);
    static float Clamp(float v, float lo, float hi) {
        return v < lo ? lo : v > hi ? hi : v;
    }
};
