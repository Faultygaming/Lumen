; Lumen's Windows installer (plan step W4), built with Inno Setup 6: per user,
; no administrator, into %LOCALAPPDATA%\Programs\Lumen, with a Start menu
; entry and an optional start with Windows.
;
;   iscc /DSourceDir=<folder windeployqt filled> /DAppVersion=0.3.0 /O<out> ci\windows-installer.iss
;
; (/DNumericVersion=x.y.z.w too when AppVersion isn't plain numbers.)
;
; An update runs the next version's installer over this one:
;
;   Lumen-<version>-windows-x86_64-setup.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /RELAUNCH=background
;
; It quits the running Lumen first, so the lights are handed back, keeps the
; choices made at the first install, and with /RELAUNCH=background or
; /RELAUNCH=window starts Lumen again afterwards.
;
; Where OpenRGB isn't installed, a ticked task installs it too: OpenRGB's own
; MSI and the PawnIO driver, downloaded and checked against the SHA-256 in
; ci/windows-openrgb.iss, then ci/windows-openrgb-setup.ps1 run as
; administrator (the one UAC prompt) installs them and adds a task that starts
; OpenRGB's server at sign-in. Lumen itself stays per user. Updates (silent
; installs) never touch OpenRGB.

#ifndef SourceDir
  #error Pass /DSourceDir=<the folder windeployqt filled>
#endif
#ifndef AppVersion
  #error Pass /DAppVersion=<x.y.z>
#endif
#ifndef NumericVersion
  #define NumericVersion AppVersion
#endif
#include "windows-openrgb.iss"

[Setup]
; Never change the AppId: it is how a newer installer finds this Lumen.
AppId={{2AE06E43-55C2-4C78-9A2E-3880883E98C2}
AppName=Lumen
AppVersion={#AppVersion}
AppVerName=Lumen {#AppVersion}
AppPublisher=Lumen
AppPublisherURL=https://github.com/Faultygaming/Lumen
AppSupportURL=https://github.com/Faultygaming/Lumen/issues
AppUpdatesURL=https://github.com/Faultygaming/Lumen/releases
VersionInfoVersion={#NumericVersion}
; Per user: no UAC prompt, so an update can run without asking for rights.
PrivilegesRequired=lowest
; {autopf} is %LOCALAPPDATA%\Programs for a per-user install. One fixed
; place keeps updates simple and makes [InstallDelete] below safe.
DefaultDirName={autopf}\Lumen
DisableDirPage=yes
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputBaseFilename=Lumen-{#AppVersion}-windows-x86_64-setup
Compression=lzma2/max
SolidCompression=yes
; Light or dark as Windows is set, with Windows 11's own look for the controls.
WizardStyle=modern dynamic windows11
; The pictures come from share/lumen.svg (tools/dev/make-icons), drawn large
; so they stay sharp at 250%.
SetupIconFile={#SourcePath}..\share\lumen.ico
WizardImageFile={#SourcePath}..\share\windows\installer-side.png
WizardSmallImageFile={#SourcePath}..\share\windows\installer-small.png
; Dark mode would swap in Inno's own dark pictures; ours suit both.
WizardImageFileDynamicDark={#SourcePath}..\share\windows\installer-side.png
WizardSmallImageFileDynamicDark={#SourcePath}..\share\windows\installer-small.png
; A welcome page, so the picture is seen before the finish page too.
DisableWelcomePage=no
UninstallDisplayIcon={app}\lumen.exe
UninstallDisplayName=Lumen
; Files in use are closed through the Restart Manager, which sends
; WM_ENDSESSION: Lumen hands the lights back on that too.
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "da"; MessagesFile: "compiler:Languages\Danish.isl"

[CustomMessages]
en.StartWithWindows=Start Lumen with Windows
da.StartWithWindows=Start Lumen sammen med Windows
en.InstallOpenRgb=Install OpenRGB {#OpenRgbVersion}, which Lumen reaches the lights through, and start it with Windows (asks once for administrator rights)
da.InstallOpenRgb=Installer OpenRGB {#OpenRgbVersion}, som Lumen styrer lysene gennem, og start det sammen med Windows (beder én gang om administratorrettigheder)
en.SettingUpOpenRgb=Setting up OpenRGB...
da.SettingUpOpenRgb=Sætter OpenRGB op...
en.OpenRgbDeclined=OpenRGB wasn't installed, because administrator rights weren't given. Lumen is installed; run this setup again to install OpenRGB.
da.OpenRgbDeclined=OpenRGB blev ikke installeret, fordi der ikke blev givet administratorrettigheder. Lumen er installeret; kør denne installation igen for at installere OpenRGB.
en.OpenRgbFailed=OpenRGB couldn't be set up (code %1). Lumen is installed. What happened is in:%n%2
da.OpenRgbFailed=OpenRGB kunne ikke sættes op (kode %1). Lumen er installeret. Hvad der skete, står i:%n%2
en.RemoveOpenRgbTask=Also stop starting OpenRGB when you sign in? (Asks for administrator rights.)%n%nOpenRGB itself stays installed; remove it in Settings > Apps if you no longer want it.
da.RemoveOpenRgbTask=Skal OpenRGB også holde op med at starte, når du logger på? (Beder om administratorrettigheder.)%n%nSelve OpenRGB forbliver installeret; fjern det under Indstillinger > Apps, hvis du ikke længere vil have det.

[Tasks]
Name: "startup"; Description: "{cm:StartWithWindows}"; Flags: unchecked
Name: "openrgb"; Description: "{cm:InstallOpenRgb}"; Check: OfferOpenRgb

[InstallDelete]
; Qt's modules and plugins as the last version shipped them: an update
; replaces them whole, so none it dropped is left to be loaded.
Type: filesandordirs; Name: "{app}\qml"
Type: filesandordirs; Name: "{app}\generic"
Type: filesandordirs; Name: "{app}\iconengines"
Type: filesandordirs; Name: "{app}\imageformats"
Type: filesandordirs; Name: "{app}\networkinformation"
Type: filesandordirs; Name: "{app}\platforms"
Type: filesandordirs; Name: "{app}\qmltooling"
Type: filesandordirs; Name: "{app}\tls"
Type: filesandordirs; Name: "{app}\translations"
Type: files; Name: "{app}\*.dll"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "windows-openrgb-setup.ps1"; Flags: dontcopy

[Icons]
Name: "{autoprograms}\Lumen"; Filename: "{app}\lumen.exe"

[Registry]
; The same value Lumen's own "Start with the desktop" switch writes.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "Lumen"; ValueData: """{app}\lumen.exe"" --background"; Tasks: startup
; Removed on uninstall however it was turned on.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "Lumen"; Flags: uninsdeletevalue
; Where this installer notes that it added OpenRGB's sign-in task.
Root: HKCU; Subkey: "Software\Lumen\Installer"; ValueType: none; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Lumen"; ValueType: none; Flags: uninsdeletekeyifempty

[Run]
Filename: "{app}\lumen.exe"; Description: "{cm:LaunchProgram,Lumen}"; Flags: nowait postinstall skipifsilent
Filename: "{app}\lumen.exe"; Parameters: "--background"; Flags: nowait; Check: Relaunch('background')
Filename: "{app}\lumen.exe"; Flags: nowait; Check: Relaunch('window')

[Code]
// A running Lumen keeps a hidden window of this class (platform_windows.cpp).
const
  LumenWindowClass = 'LumenSessionEnd';
  // The task windows-openrgb-setup.ps1 adds, and where that is noted.
  OpenRgbTaskName = 'OpenRGB for Lumen';
  InstallerKey = 'Software\Lumen\Installer';
  ERROR_CANCELLED = 1223;
  ERROR_SUCCESS_REBOOT_REQUIRED = 3010;

var
  DownloadPage: TDownloadWizardPage;
  RestartForOpenRgb: Boolean;

function OpenRgbExe(): String;
begin
  Result := ExpandConstant('{commonpf64}\OpenRGB\OpenRGB.exe');
end;

function PawnIoInstalled(): Boolean;
begin
  Result := RegKeyExists(HKLM64, 'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\PawnIO')
    or RegKeyExists(HKLM32, 'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\PawnIO');
end;

// True while an OpenRGB runs, wherever it was installed (a portable one too).
function OpenRgbRunning(): Boolean;
var
  Locator, Wmi, Found: Variant;
begin
  Result := False;
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Wmi := Locator.ConnectServer('.', 'root\CIMV2');
    Found := Wmi.ExecQuery('SELECT ProcessId FROM Win32_Process WHERE Name = ''OpenRGB.exe''');
    Result := Found.Count > 0;
  except
    Log('Could not ask WMI for a running OpenRGB: ' + GetExceptionMessage);
  end;
end;

// Offered (and ticked) only in an interactive install, and only where OpenRGB
// is neither installed in Program Files nor running from somewhere else.
function OfferOpenRgb(): Boolean;
begin
  Result := not WizardSilent() and not FileExists(OpenRgbExe()) and not OpenRgbRunning();
end;

// Asks a running Lumen to hand the lights back and quit, and waits for it.
procedure QuitLumen();
var
  ResultCode, Waited: Integer;
begin
  if FindWindowByClassName(LumenWindowClass) = 0 then
    Exit;
  if FileExists(ExpandConstant('{app}\lumen.exe')) then
    Exec(ExpandConstant('{app}\lumen.exe'), 'quit', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  Waited := 0;
  while (FindWindowByClassName(LumenWindowClass) <> 0) and (Waited < 5000) do
  begin
    Sleep(100);
    Waited := Waited + 100;
  end;
end;

procedure InitializeWizard();
begin
  DownloadPage := CreateDownloadPage(SetupMessage(msgWizardPreparing), SetupMessage(msgPreparingDesc), nil);
  DownloadPage.ShowBaseNameInsteadOfUrl := True;
end;

// Downloads OpenRGB (and PawnIO where it's missing) before anything is
// installed, so a failed or refused download changes nothing.
function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (CurPageID <> wpReady) or not WizardIsTaskSelected('openrgb') then
    Exit;
  DownloadPage.Clear;
  DownloadPage.Add('{#OpenRgbUrl}', 'OpenRGB.msi', '{#OpenRgbSha256}');
  if not PawnIoInstalled() then
    DownloadPage.Add('{#PawnIoUrl}', 'PawnIO_setup.exe', '{#PawnIoSha256}');
  DownloadPage.Show;
  try
    try
      DownloadPage.Download;
    except
      if not DownloadPage.AbortedByUser then
        SuppressibleMsgBox(AddPeriod(Format('%s: %s', [DownloadPage.LastBaseNameOrUrl, GetExceptionMessage])),
          mbCriticalError, MB_OK, IDOK);
      Result := False;
    end;
  finally
    DownloadPage.Hide;
  end;
end;

// Runs windows-openrgb-setup.ps1 as administrator: the one UAC prompt.
procedure SetUpOpenRgb();
var
  Helper, LogFile, Params: String;
  Code: Integer;
begin
  ExtractTemporaryFile('windows-openrgb-setup.ps1');
  Helper := ExpandConstant('{tmp}\windows-openrgb-setup.ps1');
  LogFile := ExpandConstant('{localappdata}\Lumen\openrgb-setup.log');
  ForceDirectories(ExtractFileDir(LogFile));
  Params := '-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "' + Helper + '"'
    + ' -Msi "' + ExpandConstant('{tmp}\OpenRGB.msi') + '"'
    + ' -OpenRgbExe "' + OpenRgbExe() + '"'
    + ' -User "' + GetEnv('USERDOMAIN') + '\' + GetUserNameString() + '"'
    + ' -Log "' + LogFile + '"';
  if FileExists(ExpandConstant('{tmp}\PawnIO_setup.exe')) then
    Params := Params + ' -PawnIo "' + ExpandConstant('{tmp}\PawnIO_setup.exe') + '"';
  WizardForm.StatusLabel.Caption := CustomMessage('SettingUpOpenRgb');
  if not ShellExec('runas', ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'), Params, '',
                   SW_HIDE, ewWaitUntilTerminated, Code) then
  begin
    if Code = ERROR_CANCELLED then
      SuppressibleMsgBox(CustomMessage('OpenRgbDeclined'), mbInformation, MB_OK, IDOK)
    else
      SuppressibleMsgBox(FmtMessage(CustomMessage('OpenRgbFailed'), [IntToStr(Code), LogFile]), mbError, MB_OK, IDOK);
    Exit;
  end;
  if (Code <> 0) and (Code <> ERROR_SUCCESS_REBOOT_REQUIRED) then
  begin
    SuppressibleMsgBox(FmtMessage(CustomMessage('OpenRgbFailed'), [IntToStr(Code), LogFile]), mbError, MB_OK, IDOK);
    // Code 3 can leave the task behind (added, but failed to start): note it,
    // so uninstalling offers to remove it.
    if Code <> 3 then
      Exit;
  end;
  RegWriteDWordValue(HKCU, InstallerKey, 'OpenRgbTask', 1);
  RestartForOpenRgb := Code = ERROR_SUCCESS_REBOOT_REQUIRED;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and WizardIsTaskSelected('openrgb') then
    SetUpOpenRgb();
end;

// PawnIO can need a restart before RAM and mainboard lighting work.
function NeedRestart(): Boolean;
begin
  Result := RestartForOpenRgb;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  QuitLumen();
  Result := '';
end;

// Offers to remove the sign-in task this installer added. OpenRGB itself has
// its own entry in Settings > Apps and stays.
procedure RemoveOpenRgbTask();
var
  Noted: Cardinal;
  Code: Integer;
begin
  if UninstallSilent() or not RegQueryDWordValue(HKCU, InstallerKey, 'OpenRgbTask', Noted) or (Noted = 0) then
    Exit;
  if MsgBox(CustomMessage('RemoveOpenRgbTask'), mbConfirmation, MB_YESNO) <> IDYES then
    Exit;
  ShellExec('runas', ExpandConstant('{sys}\schtasks.exe'), '/Delete /TN "' + OpenRgbTaskName + '" /F', '',
            SW_HIDE, ewWaitUntilTerminated, Code);
  Log('Removing the OpenRGB task: ' + IntToStr(Code));
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    QuitLumen();
    RemoveOpenRgbTask();
  end;
end;

// True in a silent install (an update) asked to start Lumen again this way.
function Relaunch(How: String): Boolean;
begin
  Result := WizardSilent() and (CompareText(ExpandConstant('{param:RELAUNCH|}'), How) = 0);
end;
