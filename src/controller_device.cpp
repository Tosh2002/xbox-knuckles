#include "controller_device.h"
#include <cmath>
#include <thread>
#include <chrono>

// Arm geometry constants
static constexpr float kSW   = 0.18f;  // shoulder half-width from HMD centre
static constexpr float kSOY  = -0.15f; // shoulder Y offset below HMD
static constexpr float kSOZ  = 0.05f;  // shoulder Z offset forward from HMD
static constexpr float kAL   = 0.65f;  // max arm reach
static constexpr float kMR   = 0.10f;  // min arm reach
static constexpr float kMaxAz = 1.20f;
static constexpr float kMaxEl = 1.40f;
static constexpr float kMinEl = -0.60f;

// Speed constants for arm movement modes
static constexpr float kAS   = 0.85f;  // azimuth/elevation speed
static constexpr float kRS   = 0.40f;  // reach speed
static constexpr float kRotS = 1.20f;  // rotation speed (pitch/yaw/roll)
static constexpr float kTC   = 0.85f;  // trigger click threshold

float ControllerDevice::Deadzone(float v, float dz) {
    if (fabsf(v) < dz) return 0.f;
    return (v > 0.f ? v - dz : v + dz) / (1.f - dz);
}

float ControllerDevice::NormAxis(SHORT r)  { return Deadzone(r / 32767.f); }
float ControllerDevice::NormTrigger(BYTE r){ return r / 255.f; }

static vr::HmdQuaternion_t Q(float y, float p, float r) {
    float cy = cosf(y * .5f), sy = sinf(y * .5f);
    float cp = cosf(p * .5f), sp = sinf(p * .5f);
    float cr = cosf(r * .5f), sr = sinf(r * .5f);
    return { cy*cp*cr + sy*sp*sr,
             cy*sp*cr + sy*cp*sr,
             sy*cp*cr - cy*sp*sr,
             cy*cp*sr - sy*sp*cr };
}

ControllerDevice::ControllerDevice(bool l) : m_isLeft(l) { m_arm.Reset(l); }

vr::EVRInitError ControllerDevice::Activate(uint32_t objectId) {
    m_objectId = objectId;
    auto P = vr::VRProperties();
    auto I = vr::VRDriverInput();
    auto c = P->TrackedDeviceToPropertyContainer(objectId);

    // Identify as a Valve Knuckles controller so SteamVR uses the correct
    // input profile and render model
    P->SetStringProperty(c, vr::Prop_ManufacturerName_String, "Valve");
    P->SetStringProperty(c, vr::Prop_ModelNumber_String,
        m_isLeft ? "Knuckles Left" : "Knuckles Right");
    P->SetStringProperty(c, vr::Prop_SerialNumber_String,
        m_isLeft ? "XBOX_KNU_LEFT_0" : "XBOX_KNU_RIGHT_0");
    P->SetStringProperty(c, vr::Prop_RenderModelName_String,
        m_isLeft ? "{indexcontroller}valve_controller_knu_1_0_left"
                 : "{indexcontroller}valve_controller_knu_1_0_right");
    P->SetStringProperty(c, vr::Prop_ControllerType_String, "knuckles");
    P->SetStringProperty(c, vr::Prop_InputProfilePath_String,
        "{indexcontroller}/input/index_controller_profile.json");
    P->SetInt32Property(c, vr::Prop_ControllerRoleHint_Int32,
        m_isLeft ? vr::TrackedControllerRole_LeftHand
                 : vr::TrackedControllerRole_RightHand);
    P->SetBoolProperty(c, vr::Prop_DeviceIsWireless_Bool, true);
    P->SetBoolProperty(c, vr::Prop_Identifiable_Bool, false);

    I->CreateHapticComponent(c, "/output/haptic", &m_hapticComponent);

    I->CreateScalarComponent(c, "/input/trigger/value", &m_triggerValue,
        vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedOneSided);
    I->CreateBooleanComponent(c, "/input/trigger/click", &m_triggerClick);
    I->CreateScalarComponent(c, "/input/grip/value", &m_gripValue,
        vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedOneSided);
    I->CreateScalarComponent(c, "/input/grip/force", &m_gripForce,
        vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedOneSided);
    I->CreateBooleanComponent(c, "/input/grip/click", &m_gripClick);
    I->CreateBooleanComponent(c, "/input/a/click", &m_buttonA);
    I->CreateBooleanComponent(c, "/input/b/click", &m_buttonB);
    I->CreateBooleanComponent(c, "/input/system/click", &m_system);
    I->CreateScalarComponent(c, "/input/thumbstick/x", &m_thumbstickX,
        vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedTwoSided);
    I->CreateScalarComponent(c, "/input/thumbstick/y", &m_thumbstickY,
        vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedTwoSided);
    I->CreateBooleanComponent(c, "/input/thumbstick/click", &m_thumbstickClk);
    I->CreateBooleanComponent(c, "/input/thumbstick/touch", &m_thumbstickTouch);
    I->CreateScalarComponent(c, "/input/trackpad/x", &m_trackpadX,
        vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedTwoSided);
    I->CreateScalarComponent(c, "/input/trackpad/y", &m_trackpadY,
        vr::VRScalarType_Absolute, vr::VRScalarUnits_NormalizedTwoSided);
    I->CreateBooleanComponent(c, "/input/trackpad/click", &m_trackpadClk);
    I->CreateBooleanComponent(c, "/input/trackpad/touch", &m_trackpadTouch);

    return vr::VRInitError_None;
}

void ControllerDevice::Deactivate() {
    m_objectId = vr::k_unTrackedDeviceIndexInvalid;
}

void ControllerDevice::TriggerHapticVibrationAction(
    vr::PropertyContainerHandle_t,
    uint32_t,
    float  durationSec,
    float,
    float  amplitude)
{
    int  slot  = m_xInputSlot;
    WORD speed = static_cast<WORD>(Clamp(amplitude, 0.f, 1.f) * 65535.f);
    XINPUT_VIBRATION vib{};
    if (m_isLeft) vib.wLeftMotorSpeed  = speed;
    else          vib.wRightMotorSpeed = speed;
    XInputSetState(slot, &vib);

    int ms = static_cast<int>(durationSec * 1000.f);
    if (ms < 30) ms = 30;
    std::thread([slot, ms]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        XINPUT_VIBRATION stop{};
        XInputSetState(slot, &stop);
    }).detach();
}

// Build the controller's world-space pose from HMD position and arm state.
// The shoulder origin is offset from the HMD centre, then the arm vector is
// rotated by the HMD yaw so controllers always face the same direction as the headset.
vr::DriverPose_t ControllerDevice::GetPose() {
    vr::DriverPose_t p{};
    p.poseIsValid       = m_connected;
    p.deviceIsConnected = m_connected;
    p.result = m_connected ? vr::TrackingResult_Running_OK
                           : vr::TrackingResult_Uninitialized;
    p.qWorldFromDriverRotation = { 1, 0, 0, 0 };
    p.qDriverFromHeadRotation  = { 1, 0, 0, 0 };

    float cy = cosf(m_hmdYaw), sy = sinf(m_hmdYaw);
    float sLX = m_isLeft ? -kSW : kSW;

    // Shoulder position in world space
    float shX = m_hmdX + sLX * cy + kSOZ * sy;
    float shY = m_hmdY + kSOY;
    float shZ = m_hmdZ - sLX * sy + kSOZ * cy;

    // Arm vector in local space, then rotated by HMD yaw
    float r    = Clamp(m_arm.reach, kMR, kAL);
    float cosEl = cosf(m_arm.elevation);
    float aLX  = r * sinf(m_arm.azimuth)  * cosEl;
    float aLY  = r * sinf(m_arm.elevation);
    float aLZ  = -r * cosf(m_arm.azimuth) * cosEl;

    p.vecPosition[0] = shX + aLX * cy + aLZ * sy;
    p.vecPosition[1] = shY + aLY;
    p.vecPosition[2] = shZ - aLX * sy + aLZ * cy;
    p.qRotation = Q(m_hmdYaw + m_arm.yaw, m_arm.pitch, m_arm.roll);
    return p;
}

void ControllerDevice::RunFrame(const XINPUT_STATE& xi, DriveMode dm,
                                 GlobalMode gm, bool paused) {
    if (!paused && gm == GlobalMode::Position)
        UpdateArm(xi, dm);
    UpdateButtons(xi, gm);
    if (m_objectId != vr::k_unTrackedDeviceIndexInvalid)
        vr::VRServerDriverHost()->TrackedDevicePoseUpdated(
            m_objectId, GetPose(), sizeof(vr::DriverPose_t));
}

// Move the arm based on stick input and the current drive mode
void ControllerDevice::UpdateArm(const XINPUT_STATE& xi, DriveMode dm) {
    float sY = NormAxis(m_isLeft ? xi.Gamepad.sThumbLY : xi.Gamepad.sThumbRY);
    float sX = NormAxis(m_isLeft ? xi.Gamepad.sThumbLX : xi.Gamepad.sThumbRX);
    float dt  = m_dt;
    float ext = Clamp(m_arm.reach / kAL, 0.f, 1.f);

    switch (dm) {
    case DriveMode::YX:
        m_arm.elevation = Clamp(m_arm.elevation + sY * kAS * dt, kMinEl, kMaxEl);
        m_arm.azimuth   = Clamp(m_arm.azimuth   + sX * kAS * dt, -kMaxAz, kMaxAz);
        break;
    case DriveMode::ZRoll: {
        float rf = 1.f - 0.35f * ext;
        m_arm.reach = Clamp(m_arm.reach + sY * kRS * rf * dt, kMR, kAL);
        m_arm.roll += sX * kRotS * dt;
        break;
    }
    case DriveMode::PitchYaw: {
        float df = 1.f - 0.40f * ext;
        m_arm.pitch +=  sY * kRotS * df * dt;
        m_arm.yaw   -= sX * kRotS * df * dt;
        break;
    }
    default: break;
    }
}

// Map XInput buttons to Knuckles input components.
// Trigger and grip are always active. Thumbstick and trackpad components
// are set based on the current global mode.
void ControllerDevice::UpdateButtons(const XINPUT_STATE& xi, GlobalMode gm) {
    auto& g = xi.Gamepad;
    auto  h = vr::VRDriverInput();

    // Triggers
    float t = NormTrigger(m_isLeft ? g.bLeftTrigger : g.bRightTrigger);
    h->UpdateScalarComponent(m_triggerValue, t, 0);
    h->UpdateBooleanComponent(m_triggerClick, t >= kTC, 0);

    // Grip -- mapped to shoulder buttons (LB/RB)
    WORD  gb = m_isLeft ? XINPUT_GAMEPAD_LEFT_SHOULDER : XINPUT_GAMEPAD_RIGHT_SHOULDER;
    float gr = (g.wButtons & gb) ? 1.f : 0.f;
    h->UpdateScalarComponent(m_gripValue, gr, 0);
    h->UpdateScalarComponent(m_gripForce, gr, 0);
    h->UpdateBooleanComponent(m_gripClick, gr > 0.5f, 0);

    // Face buttons -- left controller uses X/Y, right uses A/B
    if (m_isLeft) {
        h->UpdateBooleanComponent(m_buttonA, (g.wButtons & XINPUT_GAMEPAD_X) != 0, 0);
        h->UpdateBooleanComponent(m_buttonB, (g.wButtons & XINPUT_GAMEPAD_Y) != 0, 0);
    } else {
        h->UpdateBooleanComponent(m_buttonA, (g.wButtons & XINPUT_GAMEPAD_A) != 0, 0);
        h->UpdateBooleanComponent(m_buttonB, (g.wButtons & XINPUT_GAMEPAD_B) != 0, 0);
    }

    // System buttons -- Back = left system, Start = right system
    WORD sb = m_isLeft ? XINPUT_GAMEPAD_BACK : XINPUT_GAMEPAD_START;
    h->UpdateBooleanComponent(m_system, (g.wButtons & sb) != 0, 0);

    // Clear thumbstick and trackpad before applying the active mode
    h->UpdateScalarComponent(m_thumbstickX, 0, 0);
    h->UpdateScalarComponent(m_thumbstickY, 0, 0);
    h->UpdateBooleanComponent(m_thumbstickClk,   false, 0);
    h->UpdateBooleanComponent(m_thumbstickTouch, false, 0);
    h->UpdateScalarComponent(m_trackpadX, 0, 0);
    h->UpdateScalarComponent(m_trackpadY, 0, 0);
    h->UpdateBooleanComponent(m_trackpadClk,   false, 0);
    h->UpdateBooleanComponent(m_trackpadTouch, false, 0);

    float sx = NormAxis(m_isLeft ? g.sThumbLX : g.sThumbRX);
    float sy = NormAxis(m_isLeft ? g.sThumbLY : g.sThumbRY);
    WORD  sk = m_isLeft ? XINPUT_GAMEPAD_LEFT_THUMB : XINPUT_GAMEPAD_RIGHT_THUMB;
    bool  pr = (g.wButtons & sk) != 0;
    bool  tc = fabsf(sx) > 0.02f || fabsf(sy) > 0.02f || pr;

    switch (gm) {
    case GlobalMode::Thumbstick:
        h->UpdateScalarComponent(m_thumbstickX, sx, 0);
        h->UpdateScalarComponent(m_thumbstickY, sy, 0);
        h->UpdateBooleanComponent(m_thumbstickClk,   pr, 0);
        h->UpdateBooleanComponent(m_thumbstickTouch, tc, 0);
        break;
    case GlobalMode::Trackpad:
        h->UpdateScalarComponent(m_trackpadX, sx, 0);
        h->UpdateScalarComponent(m_trackpadY, sy, 0);
        h->UpdateBooleanComponent(m_trackpadClk,   pr, 0);
        h->UpdateBooleanComponent(m_trackpadTouch, tc, 0);
        break;
    default: break;
    }

    // Positioning lock: override thumbstick with the frozen values
    if (m_thumbFreeze) {
        h->UpdateScalarComponent(m_thumbstickX, m_thumbFreezeX, 0);
        h->UpdateScalarComponent(m_thumbstickY, m_thumbFreezeY, 0);
        h->UpdateBooleanComponent(m_thumbstickTouch,
            fabsf(m_thumbFreezeX) > 0.01f || fabsf(m_thumbFreezeY) > 0.01f, 0);
    }
}
