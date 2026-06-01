; ============================================================================
; Xbox Knuckles VR Driver  --  Inno Setup Installer Script
; Requires Inno Setup 6.1+  ->  https://jrsoftware.org/isinfo.php
;
; HOW THE INSTALL WORKS (for the user)
; -------------------------------------
; Files go into the user's chosen folder (default: C:\Program Files (x86)\xbox_knuckles).
; A directory junction is then created at SteamVR\drivers\xbox_knuckles pointing
; to that folder. SteamVR follows the junction and treats the driver as a
; standard built-in driver -- it reads driver.json, loads the DLL, and creates
; its config directory using the short name "xbox_knuckles" rather than the
; full install path. The actual files remain in the user's own directory and
; are unaffected if SteamVR updates or is reinstalled.
;
; On uninstall the junction is removed first, then Inno Setup removes the files.
;
; HOW TO BUILD THE INSTALLER (developer, run once per release)
; -------------------------------------------------------------
; Step 1 -- Build the driver DLL (Developer Command Prompt for VS 2022):
;
;   cmake -B build -A x64 -DOPENVR_SDK_PATH=C:\openvr
;   cmake --build build --config Release
;
; Step 2 -- Collect all files into installer\dist\:
;
;   mkdir installer\dist\driver
;   copy build\Release\driver_xbox_knuckles.dll  installer\dist\driver\
;   copy driver.json                              installer\dist\driver\
;   copy app.vrmanifest                           installer\dist\driver\
;   copy icon.ico                                 installer\dist\driver\
;
;   cd ui
;   dotnet publish -c Release -r win-x64 --self-contained -o ..\installer\dist\ui
;   cd ..
;
; Step 3 -- Compile:
;
;   cd installer
;   iscc installer.iss
;   -> installer_out\XboxKnucklesSetup-x.x.exe   <- upload this to GitHub Releases
;
; Step 4 -- Delete before committing to GitHub:
;
;   installer\dist\        (compiled binaries, not for source control)
;   installer\installer_out\  (same)
;   build\                 (CMake output)
;   ui\bin\                (dotnet output)
;   ui\obj\                (dotnet output)
;
; REQUIRED FOLDER STRUCTURE NEXT TO installer.iss AT BUILD TIME
; -------------------------------------------------------------
;   installer.iss
;   dist\
;     driver\
;       driver_xbox_knuckles.dll
;       driver.json
;       app.vrmanifest
;       icon.ico
;     ui\
;       XboxKnucklesUI.exe
;       (all other dotnet publish output files)
;   installer_out\    <- created automatically by Inno Setup
; ============================================================================

#define AppName    "Xbox Knuckles VR Driver"
#define AppVersion "1.0.0"
; AppId must never change between versions -- it is how Inno Setup detects
; an existing installation and offers to uninstall it before reinstalling
#define AppId      "XboxKnucklesVRDriver"
; Registry key used to store the SteamVR path so the uninstaller can find
; the junction it created and remove it cleanly
#define RegKey     "SOFTWARE\XboxKnuckles"

[Setup]
AppName                = {#AppName}
AppVersion             = {#AppVersion}
AppId                  = {#AppId}
AppPublisher           = Toshit Garg
AppPublisherURL        = https://github.com/Tosh2002/xbox-knuckles
AppSupportURL          = https://github.com/Tosh2002/xbox-knuckles/issues
UninstallDisplayName   = {#AppName}
; {pf32} always resolves to C:\Program Files (x86) on 64-bit Windows
DefaultDirName         = {pf32}\xbox_knuckles
OutputDir              = installer_out
OutputBaseFilename     = XboxKnucklesSetup-{#AppVersion}
SetupIconFile          = dist\driver\icon.ico
Compression            = lzma2/ultra64
SolidCompression       = yes
PrivilegesRequired     = admin
MinVersion             = 10.0.17763
WizardStyle            = modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

; ---------------------------------------------------------------------------
; TASKS  --  shown as checkboxes on the Select Tasks wizard page
; ---------------------------------------------------------------------------
[Tasks]
Name: "vcredist"; \
    Description: "Install Visual C++ 2022 Runtime (required by the driver, skipped if already present)"; \
    GroupDescription: "Prerequisites:"; \
    Flags: checkedonce

; ---------------------------------------------------------------------------
; FILES  --  all pre-built, nothing compiles on the user's PC
; ---------------------------------------------------------------------------
[Files]
Source: "dist\driver\driver_xbox_knuckles.dll"; \
    DestDir: "{app}\bin\win64"; Flags: ignoreversion
Source: "dist\driver\driver.json"; \
    DestDir: "{app}"; Flags: ignoreversion
Source: "dist\driver\app.vrmanifest"; \
    DestDir: "{app}"; Flags: ignoreversion
Source: "dist\ui\*"; \
    DestDir: "{app}\ui"; \
    Flags: ignoreversion recursesubdirs createallsubdirs

; ---------------------------------------------------------------------------
; SHORTCUTS
; ---------------------------------------------------------------------------
[Icons]
Name: "{group}\Xbox Knuckles UI"; \
    Filename: "{app}\ui\XboxKnucklesUI.exe"
Name: "{group}\Uninstall Xbox Knuckles"; \
    Filename: "{uninstallexe}"

; ---------------------------------------------------------------------------
; RUN  --  executed after files are copied
; VC++ runtime is downloaded and installed if the task checkbox was left on
; and the runtime is not already present on the system.
; SteamVR launch is optional, shown as a checkbox on the finish page.
; ---------------------------------------------------------------------------
[Run]
Filename: "{tmp}\vc_redist.x64.exe"; \
    Parameters: "/quiet /norestart"; \
    StatusMsg: "Installing Visual C++ 2022 Runtime..."; \
    Check: NeedsVCRedist; \
    Tasks: vcredist; \
    Flags: waituntilterminated

Filename: "{code:GetSteamExe}"; \
    Parameters: "-applaunch 250820"; \
    Description: "Launch SteamVR now"; \
    Flags: postinstall nowait skipifsilent

; ---------------------------------------------------------------------------
; PASCAL SCRIPT
; ---------------------------------------------------------------------------
[Code]

var
  SteamVRPage: TInputDirWizardPage;

// Read Steam's install path from the registry.
// Tries HKCU first (per-user install), then HKLM (system-wide),
// then the WOW6432Node path for 32-bit Steam on a 64-bit machine.
function GetSteamPath(): String;
begin
  Result := '';
  if RegQueryStringValue(HKEY_CURRENT_USER,
      'SOFTWARE\Valve\Steam', 'SteamPath', Result) then Exit;
  if RegQueryStringValue(HKEY_LOCAL_MACHINE,
      'SOFTWARE\Valve\Steam', 'SteamPath', Result) then Exit;
  if RegQueryStringValue(HKEY_LOCAL_MACHINE,
      'SOFTWARE\WOW6432Node\Valve\Steam', 'SteamPath', Result) then Exit;
end;

// Locate the SteamVR installation folder.
// The registry value uses forward slashes on Windows, so we normalise to
// backslashes before building the path. Confirmed by checking for vrserver.exe.
function FindSteamVR(): String;
var
  Base, Candidate: String;
begin
  Result := '';
  Base   := GetSteamPath();
  if Base = '' then Exit;
  StringChange(Base, '/', '\');
  Candidate := AddBackslash(Base) + 'steamapps\common\SteamVR';
  if FileExists(Candidate + '\bin\win64\vrserver.exe') then
    Result := Candidate;
end;

// If the app is already installed, offer to uninstall it before proceeding.
// This runs before the wizard opens so the user starts with a clean slate.
function InitializeSetup(): Boolean;
var
  UninstExe: String;
  ResultCode: Integer;
begin
  Result := True;
  if RegQueryStringValue(HKEY_LOCAL_MACHINE,
      'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\' +
      '{#AppId}_is1', 'UninstallString', UninstExe) then
  begin
    if MsgBox('{#AppName} is already installed.' + #13#10#13#10 +
              'Click Yes to uninstall the existing version first.',
              mbConfirmation, MB_YESNO) = IDYES then
      Exec(RemoveQuotes(UninstExe), '/SILENT', '',
           SW_SHOW, ewWaitUntilTerminated, ResultCode);
  end;
end;

// Add a wizard page asking the user to confirm the SteamVR folder.
// Auto-detected from the registry; the user can correct it if needed.
procedure InitializeWizard();
var
  DefaultPath: String;
begin
  DefaultPath := FindSteamVR();
  if DefaultPath = '' then
    DefaultPath := 'C:\Program Files (x86)\Steam\steamapps\common\SteamVR';

  SteamVRPage := CreateInputDirPage(
    wpSelectTasks,
    'SteamVR Location',
    'Where is SteamVR installed?',
    'The installer will create a junction in the SteamVR drivers folder ' +
    'pointing to your install directory. Detected automatically -- ' +
    'change only if the path below is wrong.',
    False, '');
  SteamVRPage.Add('SteamVR folder (must contain bin\win64\vrserver.exe):');
  SteamVRPage.Values[0] := DefaultPath;
end;

// Validate the SteamVR path before allowing the user to proceed.
function NextButtonClick(CurPageID: Integer): Boolean;
var
  Path: String;
begin
  Result := True;
  if CurPageID = SteamVRPage.ID then begin
    Path := SteamVRPage.Values[0];
    if not FileExists(AddBackslash(Path) + 'bin\win64\vrserver.exe') then begin
      MsgBox('vrserver.exe was not found in:' + #13#10 +
             Path + '\bin\win64' + #13#10#13#10 +
             'Please select the correct SteamVR folder.' + #13#10 +
             'It is usually at: ...\Steam\steamapps\common\SteamVR',
             mbError, MB_OK);
      Result := False;
    end;
  end;
end;

// Path to steam.exe, used to launch SteamVR from the finish page.
function GetSteamExe(Param: String): String;
var
  Base: String;
begin
  Base := GetSteamPath();
  StringChange(Base, '/', '\');
  Result := AddBackslash(Base) + 'steam.exe';
end;

// Returns the path where the junction should be created inside SteamVR.
function GetJunctionPath(): String;
begin
  Result := AddBackslash(SteamVRPage.Values[0]) + 'drivers\xbox_knuckles';
end;

// Create a directory junction at JunctionPath pointing to TargetPath.
// Using a junction instead of copying files means the actual DLL and UI
// stay in the user's own directory. SteamVR sees a normal driver folder.
procedure CreateJunction(JunctionPath, TargetPath: String);
var
  ResultCode: Integer;
begin
  // Remove any existing entry first. rmdir removes a junction without
  // touching the files it points to. On a real non-empty directory it
  // fails safely and mklink below will also fail, triggering the warning.
  Exec(ExpandConstant('{sys}') + '\cmd.exe',
       '/c rmdir "' + JunctionPath + '"',
       '', SW_HIDE, ewWaitUntilTerminated, ResultCode);

  Exec(ExpandConstant('{sys}') + '\cmd.exe',
       '/c mklink /J "' + JunctionPath + '" "' + TargetPath + '"',
       '', SW_HIDE, ewWaitUntilTerminated, ResultCode);

  if not DirExists(JunctionPath) then
    MsgBox('Could not create the SteamVR driver junction at:' + #13#10 +
           JunctionPath + #13#10#13#10 +
           'Try running the installer as Administrator.',
           mbError, MB_OK);
end;

// Remove the junction on uninstall. rmdir on a junction removes only the
// junction itself -- the files in {app} are untouched and Inno Setup's
// own uninstaller then removes those separately.
procedure RemoveJunction(JunctionPath: String);
var
  ResultCode: Integer;
begin
  if DirExists(JunctionPath) then
    Exec(ExpandConstant('{sys}') + '\cmd.exe',
         '/c rmdir "' + JunctionPath + '"',
         '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
end;

// Remove any leftover external_drivers entries for this driver from
// openvrpaths.vrpath. Previous install attempts using the external_drivers
// approach left stale entries that cause SteamVR to fail loading the driver
// before it even sees the junction. PowerShell handles the JSON cleanly.
procedure CleanOldOpenVREntries();
var
  Script: String;
  ResultCode: Integer;
begin
  Script :=
    '$f = Join-Path $env:LOCALAPPDATA "openvr\openvrpaths.vrpath"' + #13#10 +
    'if (-not (Test-Path $f)) { exit 0 }' + #13#10 +
    '$j = Get-Content $f -Raw | ConvertFrom-Json' + #13#10 +
    'if ($null -ne $j.external_drivers) {' + #13#10 +
    '  $j.external_drivers = @($j.external_drivers | Where-Object { $_ -notmatch "(?i)xbox.?knuckles" })' + #13#10 +
    '}' + #13#10 +
    '$j | ConvertTo-Json -Depth 10 | Set-Content $f';

  Exec(ExpandConstant('{sys}') + '\WindowsPowerShell\v1.0\powershell.exe',
       '-NoProfile -ExecutionPolicy Bypass -NonInteractive -Command "' + Script + '"',
       '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
end;

// After all files are copied, save the SteamVR path to the registry,
// clean up any old openvrpaths entries, and create the junction.
procedure CurStepChanged(CurStep: TSetupStep);
var
  AppPath, DllPath: String;
begin
  if CurStep = ssPostInstall then begin
    AppPath := ExpandConstant('{app}');
    DllPath := AppPath + '\bin\win64\driver_xbox_knuckles.dll';

    // Save SteamVR path so the uninstaller can find and remove the junction
    RegWriteStringValue(HKEY_LOCAL_MACHINE, '{#RegKey}',
        'SteamVRPath', SteamVRPage.Values[0]);

    CleanOldOpenVREntries();
    CreateJunction(GetJunctionPath(), AppPath);

    // Verify the DLL landed correctly -- if not, tell the user immediately
    if not FileExists(DllPath) then
      MsgBox('WARNING: driver_xbox_knuckles.dll was not found after install.' + #13#10 +
             'Make sure dist\driver\ was populated before compiling the installer.',
             mbError, MB_OK);
  end;
end;

// Before files are removed, delete the junction and clean up the registry key.
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  SteamVRPath: String;
begin
  if CurUninstallStep = usUninstall then begin
    if RegQueryStringValue(HKEY_LOCAL_MACHINE,
        '{#RegKey}', 'SteamVRPath', SteamVRPath) then
      RemoveJunction(AddBackslash(SteamVRPath) + 'drivers\xbox_knuckles');
    RegDeleteKeyIncludingSubkeys(HKEY_LOCAL_MACHINE, '{#RegKey}');
  end;
end;

// Check whether VC++ 2022 x64 runtime (version 14.30 or later) is installed.
// Returns True if it is missing or too old.
function NeedsVCRedist(): Boolean;
var
  Version: String;
begin
  if RegQueryStringValue(HKEY_LOCAL_MACHINE,
      'SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64',
      'Version', Version) then
    Result := CompareStr(Version, 'v14.30') < 0
  else
    Result := True;
end;

// Download VC++ runtime from Microsoft before installation begins.
// Only runs if the user left the checkbox on and the runtime is not present.
// The file is saved to {tmp} where the [Run] entry picks it up.
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  DownloadPage: TDownloadWizardPage;
begin
  Result       := '';
  NeedsRestart := False;
  if not WizardIsTaskSelected('vcredist') then Exit;
  if not NeedsVCRedist() then Exit;

  DownloadPage := CreateDownloadPage(
    'Downloading Visual C++ 2022 Runtime',
    'Fetching the latest version from Microsoft...', nil);
  DownloadPage.Add(
    'https://aka.ms/vs/17/release/vc_redist.x64.exe',
    'vc_redist.x64.exe',
    '');  // no checksum -- Microsoft updates this file in place
  DownloadPage.Show;
  try
    try
      DownloadPage.Download;
    except
      Result := 'Could not download Visual C++ 2022 Runtime.' + #13#10 +
                'Check your internet connection and try again, or untick ' +
                '"Install Visual C++ 2022 Runtime" and install it manually ' +
                'from https://aka.ms/vs/17/release/vc_redist.x64.exe';
    end;
  finally
    DownloadPage.Hide;
  end;
end;
