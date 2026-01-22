; TokenBoard InnoSetup Installer Script
; Gallows Humor Gaming - Rainulf Lion
; www.gallowshumorgaming.com

#define MyAppName "TokenBoard"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "Gallows Humor Gaming"
#define MyAppURL "https://gallowshumorgaming.com"
#define MyAppExeName "TokenBoard.exe"
#define MyAppDescription "Virtual Tabletop RPG Game Board"

[Setup]
; NOTE: The value of AppId uniquely identifies this application.
; Do not use the same AppId value in installers for other applications.
AppId={{8A7B2C1D-3E4F-5A6B-7C8D-9E0F1A2B3C4D}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
AllowNoIcons=yes
LicenseFile=
OutputDir=installer-output
OutputBaseFilename=TokenBoard-Setup-v{#MyAppVersion}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; Require Windows 10 or later (version 10.0)
MinVersion=10.0
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName={#MyAppName}
SetupIconFile=
DisableProgramGroupPage=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; Main executable
Source: "TokenBoard.exe"; DestDir: "{app}"; Flags: ignoreversion
; Add README if you want to include it
; Source: "README.md"; DestDir: "{app}"; Flags: ignoreversion
; Note: Autosave.json will be created by the application at runtime

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent

[Code]
// Check if Visual C++ 2022 Redistributable (x64) is installed
function VCRedistNeedsInstall: Boolean;
var
  Version: String;
begin
  // Check for VC++ 2015-2022 redistributable (they share the same registry key)
  if RegQueryStringValue(HKEY_LOCAL_MACHINE,
    'SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64', 'Version', Version) then
  begin
    // Version is installed
    Result := False;
  end
  else
  begin
    // Version is not installed
    Result := True;
  end;
end;

function InitializeSetup(): Boolean;
var
  ErrorCode: Integer;
  VCRedistURL: String;
begin
  Result := True;

  // Check if VC++ Redistributable is needed
  if VCRedistNeedsInstall then
  begin
    if MsgBox('TokenBoard requires the Microsoft Visual C++ 2022 Redistributable (x64).' + #13#10 + #13#10 +
              'Would you like to download and install it now?' + #13#10 + #13#10 +
              'Note: You must install it for TokenBoard to run correctly.',
              mbConfirmation, MB_YESNO) = IDYES then
    begin
      VCRedistURL := 'https://aka.ms/vs/17/release/vc_redist.x64.exe';
      ShellExec('open', VCRedistURL, '', '', SW_SHOW, ewNoWait, ErrorCode);

      MsgBox('Please complete the Visual C++ Redistributable installation, ' +
             'then run this installer again.', mbInformation, MB_OK);
      Result := False;
    end
    else
    begin
      MsgBox('Warning: TokenBoard will not run without the Visual C++ 2022 Redistributable.' + #13#10 + #13#10 +
             'You can download it manually from:' + #13#10 +
             'https://aka.ms/vs/17/release/vc_redist.x64.exe',
             mbInformation, MB_OK);
      // Continue installation anyway, but user is warned
    end;
  end;
end;
