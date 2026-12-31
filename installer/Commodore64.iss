#define MyAppName "Commodore 64 Emulator"
#define MyAppPublisher "Christopher Broschard"
#define MyAppURL "https://github.com/cbroschard/Commodore-64-Emulator"
#define MyAppExeName "Commodore.exe"

#ifndef MyAppVersion
    #error MyAppVersion must be supplied by build-installer.ps1
#endif

#define PackageDir "..\dist\Commodore-" + MyAppVersion + "-Windows-x64"

[Setup]
AppId=ChristopherBroschard.Commodore64Emulator
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}/issues
AppUpdatesURL={#MyAppURL}/releases

DefaultDirName={autopf}\Commodore
DefaultGroupName={#MyAppName}
SetupIconFile=..\resources\Commodore.ico

AllowNoIcons=yes
DisableProgramGroupPage=yes

; Preserve previous installation settings
UsePreviousAppDir=yes
UsePreviousGroup=yes
UsePreviousTasks=yes

ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os

PrivilegesRequired=admin
MinVersion=10.0

OutputDir=..\dist
OutputBaseFilename=Commodore-{#MyAppVersion}-Windows-x64-Setup

Compression=lzma2
SolidCompression=yes
WizardStyle=modern

UninstallDisplayName={#MyAppName}
UninstallDisplayIcon={app}\{#MyAppExeName}

; Handle running emulator instances during upgrades
CloseApplications=yes
CloseApplicationsFilter=*.exe,*.dll
RestartApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional shortcuts:"; Flags: unchecked

[Files]
Source: "{#PackageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: "portable.flag"

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"
Name: "{group}\Uninstall {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{commondesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Launch {#MyAppName}"; Flags: nowait postinstall skipifsilent runasoriginaluser

[Code]

function NextButtonClick(CurPageID: Integer): Boolean;
begin
    Result := True;

    if CurPageID = wpSelectDir then
    begin
        if FileExists(AddBackslash(WizardDirValue) + 'portable.flag') then
        begin
            MsgBox(
                'The selected directory contains a portable installation ' +
                'of the Commodore 64 Emulator.' + #13#10 + #13#10 +
                'Please select a different installation directory to ' +
                'protect your portable configuration and user data.',
                mbError,
                MB_OK
            );

            Result := False;
        end;
    end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
    Result := '';

    if FileExists(AddBackslash(ExpandConstant('{app}')) + 'portable.flag') then
    begin
        Result :=
            'Installation cannot continue because the destination ' +
            'contains a portable installation. Select a different directory.';
    end;
end;