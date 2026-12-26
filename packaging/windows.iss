; Inno Setup script: iscc /DVersion=0.1.0 /DSource=<folder with blipsip.exe> /DOut=<folder> windows.iss
[Setup]
AppId={{6E2E0F5B-7C0B-4B52-9B0E-3B1C6C1F5A57}
AppName=blipSIP
AppVersion={#Version}
AppPublisher=blipSIP
AppPublisherURL=https://github.com/galijas/blipSIP
VersionInfoVersion={#Version}
DefaultDirName={autopf}\blipSIP
DefaultGroupName=blipSIP
DisableProgramGroupPage=yes
; Installs for the current user without admin rights; the user can choose otherwise.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
SetupIconFile=..\res\blipsip.ico
UninstallDisplayIcon={app}\blipsip.exe
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
CloseApplications=yes
OutputDir={#Out}
OutputBaseFilename=blipSIP-{#Version}-windows-setup

[Tasks]
Name: desktopicon; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[Files]
Source: "{#Source}\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{autoprograms}\blipSIP"; Filename: "{app}\blipsip.exe"
Name: "{autodesktop}\blipSIP"; Filename: "{app}\blipsip.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\blipsip.exe"; Description: "{cm:LaunchProgram,blipSIP}"; Flags: nowait postinstall skipifsilent
