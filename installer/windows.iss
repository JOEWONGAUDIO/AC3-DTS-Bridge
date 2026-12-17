#define AppName "AC3-DTS Bridge"
#define AppVersion "0.2.6"
[Setup]
AppId={{8A0D2656-ACD3-4A48-B536-A95D22F5A123}
AppName={#AppName}
AppVersion={#AppVersion}
DefaultDirName={localappdata}\Programs\AC3-DTS Bridge
DefaultGroupName={#AppName}
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.22000
OutputDir=..\..\..\output
OutputBaseFilename=AC3-DTS-Bridge-0.2.6-Windows-x64-Setup
SetupIconFile=..\app\windows\native\assets\Bridge.ico
UninstallDisplayIcon={app}\AC3DTSBridge.exe
Compression=lzma2/fast
SolidCompression=yes
WizardStyle=modern
CloseApplications=force
LicenseFile=..\LICENSE
[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked
[Files]
Source: "..\dist\windows\AC3-DTS Bridge 0.2.6\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: "validation\*"
[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\AC3DTSBridge.exe"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\AC3DTSBridge.exe"; Tasks: desktopicon
[Run]
Filename: "{app}\AC3DTSBridge.exe"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent
