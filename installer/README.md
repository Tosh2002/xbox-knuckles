# Installer

This folder contains the Inno Setup installer script for Xbox Knuckles.

## What the installer does

1. Asks the user where to install (default: `C:\Program Files (x86)\xbox_knuckles`)
2. Asks for the SteamVR location (auto-detected from the registry)
3. Optionally downloads and installs Visual C++ 2022 Runtime from Microsoft
4. Copies the pre-built driver and UI files to the chosen install folder
5. Creates a directory junction at `SteamVR\drivers\xbox_knuckles` pointing
   to the install folder -- SteamVR follows the junction and treats the driver
   as a standard built-in driver with no path issues
6. Cleans up any stale entries from previous install attempts
7. Offers to launch SteamVR immediately

On uninstall: the junction is removed first, then all installed files are removed.

## Building the installer

Full step-by-step instructions are at the top of `installer.iss` as comments,
and also in the root [README.md](../README.md) under **Building from source**.

The short version:

```bat
rem From the repo root:
cmake -B build -A x64 -DOPENVR_SDK_PATH=C:\openvr
cmake --build build --config Release

mkdir installer\dist\driver
copy build\Release\driver_xbox_knuckles.dll  installer\dist\driver\
copy driver.json                              installer\dist\driver\
copy app.vrmanifest                           installer\dist\driver\
copy icon.ico                                 installer\dist\driver\

cd ui
dotnet publish -c Release -r win-x64 --self-contained -o ..\installer\dist\ui
cd ..

cd installer
iscc installer.iss
```

Output: `installer\installer_out\XboxKnucklesSetup-x.x.exe`

## Folder structure at build time

```
installer\
  installer.iss           <- this script (committed to git)
  README.md               <- this file (committed to git)
  dist\                   <- NOT committed, you create this before building
    driver\
      driver_xbox_knuckles.dll
      driver.json
      app.vrmanifest
      icon.ico
    ui\
      XboxKnucklesUI.exe
      (all other dotnet publish output)
  installer_out\          <- NOT committed, the compiled .exe appears here
    XboxKnucklesSetup-x.x.exe  <- upload this to GitHub Releases
```

`dist\` and `installer_out\` are in `.gitignore` and should be deleted before
pushing to GitHub. Upload the compiled `.exe` to GitHub Releases instead.
