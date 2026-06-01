# Xbox Knuckles VR Accessibility Controller

**Full VR Knuckles controller emulation for people with limited hand and arm mobility, using a standard Xbox controller.**

[![GitHub release](https://img.shields.io/github/v/release/Tosh2002/xbox-knuckles?label=latest%20release)](https://github.com/Tosh2002/xbox-knuckles/releases/latest)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![GitHub Sponsors](https://img.shields.io/badge/Sponsor-%E2%9D%A4-pink?logo=github-sponsors)](https://github.com/sponsors/Tosh2002)

---

## Why I built this

I have DMD, a progressive muscle condition that means I have limited arm and hand movement and can't use VR Knuckles controllers like most people.

For years in VRChat I used a single Quest controller with constant struggle, unable to do basic things other players took for granted. About two months ago I found Driver4VR, which lets you emulate two virtual HTC Wand controllers from a gamepad. It was a step forward. I could finally play more easily. But it had real limits. No full arm extension. No proper hand rotation. And still, I couldn't give headpats.

That might sound small. For me it isn't. Headpats are how I show affection, how I comfort people, how I express care. Everyone around me could reach out and touch someone naturally. I had to trigger an animation. It always felt like expressing love through a button press rather than a gesture.

So I built this.

This software gives you full control over two virtual Knuckles controllers using a standard Xbox gamepad, with proper arm movement, hand rotation, and everything Knuckles controllers allow. Every interaction I wished I could have, mapped and working.

Built by someone who needed it because nothing good enough existed.

**If you use VR with limited hand or arm mobility, this was made for you.**

---

## Download and install

**[Download the latest installer from Releases](https://github.com/Tosh2002/xbox-knuckles/releases/latest)**

Run the installer. It will:
- Install the driver to a folder of your choice
- Detect SteamVR automatically
- Register the driver with SteamVR
- Install Visual C++ 2022 Runtime if needed, downloaded from Microsoft

Then plug in your Xbox controller and launch SteamVR. The companion UI opens automatically.

**Requirements:**
- Windows 10 or later, 64-bit
- SteamVR installed via Steam
- A standard Xbox controller, XInput compatible

---

## What it does

Xbox Knuckles gives you full VR Knuckles controller functionality using a standard Xbox controller. Unlike existing solutions, it simulates the complete range of hand and arm movement, including arm extension and hand rotation, giving wheelchair users and people with limited mobility a genuine VR experience rather than a workaround.

---

## Current version: 0.3

Full Knuckles controller emulation with three axis modes:
- Default: Y + X movement
- Mode 1: Z + Roll
- Mode 2: Pitch + Yaw

**Smart mode switching:** a single button cycles between positioning, thumbstick, and trackpad modes without losing your place.

**Positioning lock:** long press D-pad down to freeze controller position while locomotion stays active, then release to unlock.

**Controller positioning linked to your headset** for accurate tracking with a real VR headset.

Vibration feedback, full UI with start/stop toggle, controller selection, automatic SteamVR integration, and headset detection.

---

## Button layout

| Button | Function |
|--------|----------|
| L2 / R2 | Trigger, left and right |
| L1 / R1 | Grip, left and right |
| Y / X | A/B buttons, left controller |
| A / B | A/B buttons, right controller |
| Share | System button, left controller |
| Start | System button, right controller |
| D-pad down | Cycle between positioning, thumbstick and trackpad modes |
| D-pad down (long press) | Toggle positioning lock |
| D-pad up | Reset controllers to default position |
| D-pad left | Enter mouse mode, control your PC with the controller without removing your headset |
| D-pad left (long press) | Cycle between positioning and thumbstick mode for left stick |
| D-pad right (long press) | Cycle between positioning and thumbstick mode for right stick |
| L3 / R3 | Cycle between the three axis modes in positioning mode, or act as thumbstick and trackpad click in their respective modes |

---

## How I use it

I use an 8BitDo Lite SE controller in Nintendo Switch controller mode, combined with Handheld Companion, a free open source software that presents it to Windows as an Xbox controller. This gives me full XInput compatibility without needing a physical Xbox controller.

I have mapped D-pad left in Handheld Companion to switch the controller into mouse mode, along with several keyboard shortcuts on other buttons. Combined with the Windows on-screen keyboard, I can do almost everything on my PC, browse, type, navigate menus, without ever touching a real keyboard or mouse. I don't have the dexterity to use them, so this setup gives me full PC control from a single small controller I can hold comfortably.

In VR, that same controller drives both my virtual Knuckles controllers and my PC when I need it. One device for everything.

If you have a similar setup or a different controller you want to use, any controller that presents itself to Windows as an XInput device will work with this software.

---

## Known limitations in 0.3

**Controller input overlap**

This affects two different situations and the workaround is different for each.

If you want to play a desktop game inside VR in desktop mode, and that game also supports Xbox controller input, Windows gives both the driver and the game access to the controller simultaneously. Your stick movements move your VR hands and control the game at the same time. The proper fix for this is planned, see the roadmap. Until then the cleanest workaround is the exclusive controller mode described in the roadmap, which is not yet implemented. Currently you would need to stop the Xbox Knuckles controllers in the UI before using the controller for desktop games, then start them again when returning to VR.

If you are playing a SteamVR native game that has Xbox controller support, the fix is simpler. Disable Steam Input for that game in its Steam properties, and make sure the game window is not in focus while you are using VR. SteamVR games generally do not interfere as long as Steam Input is off and the game is not the active foreground window.

**Steam Input conflict**

Controllers stop responding when SteamVR is in focus after opening an external application with Steam Input enabled. Workaround: disable Steam Input for that application.

---

## Roadmap

**Version 0.4, coming next:**
- Full control remapping so you can customise the layout for your needs
- Headpat mode
- HMD axis control, move your view with the controller
- Vibration sensitivity adjustment

**Exclusive controller mode and game passthrough:**
The proper solution to the input overlap problem. The driver will claim exclusive access to the physical controller so games cannot see it at all. A dedicated mode button will switch the driver into passthrough mode, where it forwards all raw controller input to a virtual Xbox controller that the game can see normally, while VR controller movement is suspended. Switching back exits passthrough mode and returns to VR control. This means you can play VR games with knuckles controllers and seamlessly switch to full gamepad control for desktop or mixed games without any configuration changes.

This requires integration with HidHide, which hides physical devices from selected applications, and ViGEm, which creates virtual Xbox controllers. Both are open source.

**Physical controller:**
A custom controller designed specifically for this software is in development, four sticks, optimized button layout, pill-shaped trackpad. Built for the people who need it most.

**Full accessibility suite:**
The long term vision is a complete accessibility toolkit for VR, virtual trackers simulation and control and hardware purpose-built for wheelchair users and people with limited mobility.

---

## Building from source

### Prerequisites

| Tool | Download |
|------|----------|
| Visual Studio 2022 | https://visualstudio.microsoft.com, install the Desktop development with C++ workload |
| .NET 6 SDK | https://dotnet.microsoft.com/download |
| CMake 3.16+ | https://cmake.org/download, tick Add to PATH during install |
| OpenVR SDK | https://github.com/ValveSoftware/openvr, download ZIP and extract to e.g. C:\openvr |
| SteamVR | Already installed via Steam |
| Inno Setup 6 | https://jrsoftware.org/isinfo.php, only needed to build the installer |

### Repository structure

```
xbox-knuckles/
├── src/                   <- C++ SteamVR driver source
├── ui/                    <- C# WPF companion app source
├── installer/
│   ├── installer.iss      <- Inno Setup script
│   ├── dist/              <- gitignored, you fill this before building installer
│   └── installer_out/     <- gitignored, compiled installer appears here
├── CMakeLists.txt
├── app.vrmanifest
├── driver.json
├── icon.ico
├── README.md
├── LICENSE
└── CONTRIBUTING.md
```

---

### Option A: Test without building the installer

The fastest loop for development. Build the driver and UI, copy files directly into SteamVR, test immediately.

**Step 1: Build the driver DLL**

Open a Developer Command Prompt for VS 2022:

```bat
cmake -B build -A x64 -DOPENVR_SDK_PATH=C:\openvr
cmake --build build --config Release
```

Output: `build\Release\driver_xbox_knuckles.dll`

**Step 2: Build the UI**

```bat
cd ui
dotnet build -c Release
cd ..
```

Output: `ui\bin\Release\net6.0-windows\XboxKnucklesUI.exe`

**Step 3: Copy files into SteamVR**

```bat
set SVRD=C:\Program Files (x86)\Steam\steamapps\common\SteamVR\drivers\xbox_knuckles

mkdir "%SVRD%\bin\win64"
mkdir "%SVRD%\ui"

copy build\Release\driver_xbox_knuckles.dll  "%SVRD%\bin\win64\"
copy driver.json                              "%SVRD%\"
copy app.vrmanifest                           "%SVRD%\"
xcopy /E /Y ui\bin\Release\net6.0-windows\*  "%SVRD%\ui\"
```

**Step 4: Test**

Launch SteamVR. The driver loads automatically and the UI opens.

To iterate: stop SteamVR, replace the DLL or UI files, restart SteamVR.

---

### Option B: Build the installer

Produces `XboxKnucklesSetup-x.x.exe` ready to distribute.

**Step 1: Complete Option A steps 1 and 2 first**

**Step 2: Collect all files into dist**

```bat
mkdir installer\dist\driver
copy build\Release\driver_xbox_knuckles.dll  installer\dist\driver\
copy driver.json                              installer\dist\driver\
copy app.vrmanifest                           installer\dist\driver\
copy icon.ico                                 installer\dist\driver\

dotnet publish ui -c Release -r win-x64 --self-contained -o installer\dist\ui
```

**Step 3: Compile the installer**

```bat
cd installer
iscc installer.iss
```

Output: `installer\installer_out\XboxKnucklesSetup-x.x.exe`

---

### Making a release

Only the project owner does this. Contributors submit pull requests, they do not make releases.

1. Build the installer using Option B
2. Delete these folders before committing, they contain binaries and do not belong in the repo:
   - `build\`
   - `ui\bin\`
   - `ui\obj\`
   - `installer\dist\`
   - `installer\installer_out\`
3. Commit and push your changes to main
4. On GitHub, go to Releases, draft a new release, create tag `vx.x`
5. Upload `XboxKnucklesSetup-x.x.exe` as the release asset
6. Publish

Create the tag immediately after publishing. The tag permanently freezes the source at this exact version. Do not make any further changes before tagging.

---

## How it works

The project has two parts.

**Driver (src/):** A SteamVR driver DLL written in C++ that registers two virtual Valve Knuckles controllers. It polls XInput every frame, translates stick and button inputs into 6-DOF controller positions and button states, and sends pose updates to SteamVR. HMD position is read directly from SteamVR's internal pose system so controllers are positioned relative to the headset.

**Companion UI (ui/):** A C# WPF application that communicates with the driver via a named pipe. It displays current state, lets you start and stop controllers, and shows diagnostics. The driver auto-launches it on SteamVR startup.

---

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Bug reports, pull requests, and accessibility feedback all welcome.

---

## Support this project

This software is free and open source. If it helps you or someone you know, consider supporting development.

Every contribution goes directly toward building the physical controller and expanding the accessibility suite.

**[Sponsor on GitHub](https://github.com/sponsors/Tosh2002)**

---

## License

[MIT](LICENSE), free to use, modify, and share.
