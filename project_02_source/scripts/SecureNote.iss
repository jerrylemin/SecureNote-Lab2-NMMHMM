#define AppVersion "1.0.0"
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

[Icons]
Name: "{userprograms}\SecureNote"; Filename: "{app}\SecureNote.exe"
