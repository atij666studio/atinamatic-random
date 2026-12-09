; =============================================================================
;  AtiNAMatiC-Random — Inno Setup 6 script
;  ATIJ STUDIO · 2026
; =============================================================================

#define AppName        "AtiNAMatiC-Random"
#ifndef AppVersion
  #define AppVersion   "1.0.0"
#endif
#define AppPublisher   "ATIJ STUDIO"
#define AppURL         "https://atij666studio.github.io/atijstudio/plugins/atinamatic-random/"
#define NoticesDir     "{commonappdata}\ATIJ STUDIO\AtiNAMatiC-Random\notices"
#define ProjectRoot    ".."
#define Bundle         ProjectRoot + "\Installer\Bundle"
#define MyShortcutName "A-Random"
#define MyAppExeName   "A-Random.exe"
#define MyAppIconName  "Random.ico"

[Setup]
AppId={{A3D2F591-7C84-4B2E-8F63-9E1A0D5B4C72}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}
AppUpdatesURL={#AppURL}
DefaultDirName={autopf}\{#AppPublisher}\{#AppName}
DisableDirPage=yes
DefaultGroupName={#AppPublisher}\{#AppName}
DisableProgramGroupPage=yes
OutputDir={#ProjectRoot}\Installer\Output
OutputBaseFilename=AtiNAMatiC-Random-{#AppVersion}-Setup
SetupIconFile={#ProjectRoot}\Resources\{#MyAppIconName}
Compression=lzma
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
LicenseFile={#ProjectRoot}\LICENSE
PrivilegesRequired=admin

; ---- Components ---
[Components]
Name: standalone; Description: "Standalone Application"; Flags: checkablealone
Name: vst3;       Description: "VST3 Plugin";             Flags: checkablealone
Name: clap;       Description: "CLAP Plugin";             Flags: checkablealone

; ---- Files ---
[Files]
; Standalone (A-Random.exe)
Source: "{#Bundle}\{#MyAppExeName}"; \
    DestDir: "{autopf}\{#AppPublisher}\{#AppName}"; \
    Flags: ignoreversion; \
    Components: standalone

; Icon (.ico shipped alongside exe so shortcuts get a stable, cache-friendly icon)
Source: "{#ProjectRoot}\Resources\{#MyAppIconName}"; \
    DestDir: "{autopf}\{#AppPublisher}\{#AppName}"; \
    Flags: ignoreversion; \
    Components: standalone

; VST3 (folder)
Source: "{#Bundle}\VST3\AtiNAMatiC-Random.vst3\*"; \
    DestDir: "{commoncf64}\VST3\AtiNAMatiC-Random.vst3"; \
    Flags: ignoreversion recursesubdirs createallsubdirs; \
    Components: vst3

; CLAP
Source: "{#Bundle}\CLAP\AtiNAMatiC-Random.clap"; \
    DestDir: "{commoncf64}\CLAP"; \
    Flags: ignoreversion; \
    Components: clap

; Third-party notices and licences (always installed)
Source: "{#Bundle}\notices\*"; \
    DestDir: "{#NoticesDir}"; \
    Flags: ignoreversion recursesubdirs createallsubdirs

; User manual (HTML, images embedded)
Source: "{#Bundle}\AtiNAMatiC-Random-Manual.html"; \
    DestDir: "{autopf}\{#AppPublisher}\{#AppName}"; \
    Flags: ignoreversion

; ---- Icons ---
[Icons]
; Start menu — short label "A-Random", explicit IconFilename to dodge shell icon cache
Name: "{group}\{#MyShortcutName}"; \
    Filename: "{autopf}\{#AppPublisher}\{#AppName}\{#MyAppExeName}"; \
    IconFilename: "{autopf}\{#AppPublisher}\{#AppName}\{#MyAppIconName}"; \
    WorkingDir: "{autopf}\{#AppPublisher}\{#AppName}"; \
    Components: standalone

Name: "{group}\User manual"; Filename: "{autopf}\{#AppPublisher}\{#AppName}\AtiNAMatiC-Random-Manual.html"
Name: "{group}\Third-party notices"; Filename: "{#NoticesDir}\THIRD-PARTY-NOTICES.txt"
Name: "{group}\Uninstall {#AppName}"; Filename: "{uninstallexe}"

; Desktop (optional — user can decline via task)
Name: "{autodesktop}\{#MyShortcutName}"; \
    Filename: "{autopf}\{#AppPublisher}\{#AppName}\{#MyAppExeName}"; \
    IconFilename: "{autopf}\{#AppPublisher}\{#AppName}\{#MyAppIconName}"; \
    WorkingDir: "{autopf}\{#AppPublisher}\{#AppName}"; \
    Tasks: desktopicon; \
    Components: standalone

; 1.0.0 test builds installed under "Atij 666 Studio"
[InstallDelete]
Type: files;          Name: "{autopf}\{#AppPublisher}\{#AppName}\AtiNAMatiC-Random-Manual.md"
Type: filesandordirs; Name: "{autopf}\{#AppPublisher}\{#AppName}\images"
Type: filesandordirs; Name: "{autopf}\Atij 666 Studio\AtiNAMatiC-Random"
Type: dirifempty;     Name: "{autopf}\Atij 666 Studio"
Type: filesandordirs; Name: "{commonprograms}\Atij 666 Studio\AtiNAMatiC-Random"

; ---- Tasks ---
[Tasks]
Name: desktopicon; Description: "Create a &desktop shortcut (Standalone)"; GroupDescription: "Additional shortcuts:"; Flags: unchecked

; ---- Run ---
[Run]
Filename: "{autopf}\{#AppPublisher}\{#AppName}\{#MyAppExeName}"; \
    Description: "Launch {#AppName} Standalone"; \
    Flags: nowait postinstall skipifsilent; \
    Components: standalone

; ---- Code ---
[Code]

function InitializeSetup(): Boolean;
begin
  // Require 64-bit OS
  if not Is64BitInstallMode() then
  begin
    MsgBox(
      'AtiNAMatiC-Random requires a 64-bit version of Windows.' + #13#10 +
      'Setup will now exit.',
      mbError, MB_OK);
    Result := False;
  end
  else
    Result := True;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssDone then
  begin
    MsgBox(
      'Installation complete!' + #13#10 + #13#10 +
      'Please rescan your DAW''s plugin list to detect AtiNAMatiC-Random.' + #13#10 +
      '(e.g. Reaper: Options > Preferences > Plug-ins > VST > Re-scan)',
      mbInformation, MB_OK);
  end;
end;
