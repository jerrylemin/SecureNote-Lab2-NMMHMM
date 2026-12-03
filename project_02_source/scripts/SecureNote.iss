#define AppVersion "1.4.0"
[Setup]
AppId={{4D68C29D-9584-477A-8FC7-5AC5F328394E}
AppName=SecureNote
AppVersion={#AppVersion}
DefaultDirName={localappdata}\Programs\SecureNote
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=D:\SecureNote-Build\output
OutputBaseFilename=SecureNote-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\SecureNote.exe

[Files]
Source: "D:\SecureNote-Build\output\SecureNote.exe"; DestDir: "{app}"; Flags: ignoreversion

Source: "D:\SecureNote-Build\output\SecureNote-Dashboard.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{userprograms}\SecureNote"; Filename: "{app}\SecureNote.exe"
Name: "{userprograms}\SecureNote Global Live Dashboard"; Filename: "{app}\SecureNote-Dashboard.exe"
