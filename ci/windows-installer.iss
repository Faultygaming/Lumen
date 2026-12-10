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

#ifndef SourceDir
  #error Pass /DSourceDir=<the folder windeployqt filled>
#endif
#ifndef AppVersion
  #error Pass /DAppVersion=<x.y.z>
#endif
#ifndef NumericVersion
  #define NumericVersion AppVersion
#endif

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

[Tasks]
Name: "startup"; Description: "{cm:StartWithWindows}"; Flags: unchecked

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

[Icons]
Name: "{autoprograms}\Lumen"; Filename: "{app}\lumen.exe"

[Registry]
; The same value Lumen's own "Start with the desktop" switch writes.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "Lumen"; ValueData: """{app}\lumen.exe"" --background"; Tasks: startup
; Removed on uninstall however it was turned on.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "Lumen"; Flags: uninsdeletevalue

[Run]
Filename: "{app}\lumen.exe"; Description: "{cm:LaunchProgram,Lumen}"; Flags: nowait postinstall skipifsilent
Filename: "{app}\lumen.exe"; Parameters: "--background"; Flags: nowait; Check: Relaunch('background')
Filename: "{app}\lumen.exe"; Flags: nowait; Check: Relaunch('window')

[Code]
// A running Lumen keeps a hidden window of this class (platform_windows.cpp).
const
  LumenWindowClass = 'LumenSessionEnd';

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

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  QuitLumen();
  Result := '';
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
    QuitLumen();
end;

// True in a silent install (an update) asked to start Lumen again this way.
function Relaunch(How: String): Boolean;
begin
  Result := WizardSilent() and (CompareText(ExpandConstant('{param:RELAUNCH|}'), How) = 0);
end;
