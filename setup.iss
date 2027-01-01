; SPDX-License-Identifier: MIT OR Apache-2.0
; Independent current-user installation. The upstream installer owns a different path.
#define AppVersion "0.9.3"
[Setup]
AppId=BellumLabs.WinRustStorage
AppName=WinRust Storage
AppVersion={#AppVersion}
AppPublisher=Bellum Labs
AppPublisherURL=https://github.com/RexBellum/WinRust-Storage
AppSupportURL=https://github.com/RexBellum/WinRust-Storage/issues
VersionInfoVersion={#AppVersion}.0
VersionInfoCompany=Bellum Labs
DefaultDirName={localappdata}\Programs\Bellum Labs\WinRust Storage
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
SetupIconFile=storage.ico
UninstallDisplayIcon={app}\winrust-storage.exe
OutputDir=outputs
OutputBaseFilename=WinRust-Storage-{#AppVersion}-Setup-x64
Compression=lzma2
SolidCompression=yes
CloseApplications=yes
RestartApplications=no
ChangesAssociations=no
[Files]
Source: "winrust-storage.exe"; DestDir: "{app}"
Source: "GUIDE.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "RELEASE.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "LICENSE-MIT"; DestDir: "{app}"; Flags: ignoreversion
Source: "LICENSE-APACHE"; DestDir: "{app}"; Flags: ignoreversion
Source: "WinRust-MIT.txt"; DestDir: "{app}"; Flags: ignoreversion
[Icons]
Name: "{userprograms}\WinRust Storage (Bellum Labs)"; Filename: "{app}\winrust-storage.exe"; WorkingDir: "{app}"
[Run]
Filename: "{app}\winrust-storage.exe"; Description: "Open WinRust Storage"; Flags: nowait postinstall skipifsilent unchecked
