; mihonQT per-user Windows installer (Inno Setup 6).
;
; Design goals:
;  - "Double-click does everything": no admin prompt (PrivilegesRequired=lowest
;    installs under {localappdata}\Programs), Start menu + desktop shortcuts,
;    a launch checkbox on the final page, and an uninstaller.
;  - The version is injected by CI: ISCC /DVERSION=v0.5.0-alpha
;  - User data lives OUTSIDE the install dir (QStandardPaths AppDataLocation
;    -> %LOCALAPPDATA%\MihonQT), so uninstall/reinstall never loses reading
;    progress; Inno only removes what it installed.

[Setup]
AppId={{0B2CC20A-E182-44EA-85DA-F9C243033A73}
AppName=MihonQT
AppVersion={#VERSION}
AppVerName=MihonQT {#VERSION}
DefaultDirName={localappdata}\Programs\MihonQT
PrivilegesRequired=lowest
OutputDir=..\..\
OutputBaseFilename=MihonQT-Setup-{#VERSION}
Compression=lzma2
SolidCompression=yes
ArchitecturesInstallIn64BitMode=x64compatible
; The converted docs/logo.png (packaging/windows/mihonqt.ico) also lives in
; MihonQT.exe via the .rc — shortcuts and Add/Remove Programs inherit it.
SetupIconFile=mihonqt.ico
UninstallDisplayIcon={app}\MihonQT.exe
; The portable zip remains the escape hatch for users who want a green folder.

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop shortcut"; \
    GroupDescription: "Shortcuts:"; Flags: checkedonce

[Files]
Source: "..\..\build\Release\*"; DestDir: "{app}"; \
    Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{autoprograms}\MihonQT"; Filename: "{app}\MihonQT.exe"
Name: "{autodesktop}\MihonQT"; Filename: "{app}\MihonQT.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\MihonQT.exe"; Description: "Launch MihonQT"; \
    Flags: nowait postinstall skipifsilent
