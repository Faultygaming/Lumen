; Lumen's Windows installer (plan step W4), built with Inno Setup 6: per user,
; no administrator, into %LOCALAPPDATA%\Programs\Lumen, with a Start menu
; entry and an optional start with Windows.
;
;   iscc /DSourceDir=<folder windeployqt filled> /O<out> ci\windows-installer.iss
;
; (ci/windows.ps1 does that, after building and testing.) The version is
; lumen.exe's own, which CMakeLists.txt sets, so the installer's name, the
; version Windows lists and the app's can't differ; a /DAppVersion passed
; anyway must match it.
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
#define ExeVersion GetStringFileInfo(AddBackslash(SourceDir) + "lumen.exe", "ProductVersion")
#if ExeVersion == ""
  #error lumen.exe in SourceDir has no version
#endif
#ifndef AppVersion
  #define AppVersion ExeVersion
#endif
#if AppVersion != ExeVersion
  #error AppVersion differs from lumen.exe's version
#endif
; Windows' four-part form of it (0.4.1 -> 0.4.1.0).
#define NumericVersion GetVersionNumbersString(AddBackslash(SourceDir) + "lumen.exe")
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
; The setup file's own Details tab: the same three-part version as Lumen's.
VersionInfoTextVersion={#AppVersion}
VersionInfoProductVersion={#NumericVersion}
VersionInfoProductTextVersion={#AppVersion}
VersionInfoProductName=Lumen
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
Name: "de"; MessagesFile: "compiler:Languages\German.isl"
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "it"; MessagesFile: "compiler:Languages\Italian.isl"
Name: "ja"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "ko"; MessagesFile: "compiler:Languages\Korean.isl"
Name: "nl"; MessagesFile: "compiler:Languages\Dutch.isl"
Name: "pl"; MessagesFile: "compiler:Languages\Polish.isl"
Name: "ptBR"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "ru"; MessagesFile: "compiler:Languages\Russian.isl"
Name: "tr"; MessagesFile: "compiler:Languages\Turkish.isl"

[CustomMessages]
en.StartWithWindows=Start Lumen with Windows
da.StartWithWindows=Start Lumen sammen med Windows
de.StartWithWindows=Lumen mit Windows starten
es.StartWithWindows=Iniciar Lumen con Windows
fr.StartWithWindows=Lancer Lumen au démarrage de Windows
it.StartWithWindows=Avvia Lumen con Windows
ja.StartWithWindows=Windows の起動時に Lumen を起動する
ko.StartWithWindows=Windows 시작 시 Lumen 실행
nl.StartWithWindows=Start Lumen met Windows
pl.StartWithWindows=Uruchamiaj Lumen razem z systemem Windows
ptBR.StartWithWindows=Iniciar o Lumen com o Windows
ru.StartWithWindows=Запускать Lumen вместе с Windows
tr.StartWithWindows=Lumen, Windows ile birlikte başlatılsın
en.InstallOpenRgb=Install OpenRGB {#OpenRgbVersion}, which Lumen reaches the lights through, and start it with Windows (asks once for administrator rights)
da.InstallOpenRgb=Installer OpenRGB {#OpenRgbVersion}, som Lumen styrer lysene gennem, og start det sammen med Windows (beder én gang om administratorrettigheder)
de.InstallOpenRgb=OpenRGB {#OpenRgbVersion}, über das Lumen die Beleuchtung steuert, installieren und mit Windows starten (fragt einmalig nach Administratorrechten)
es.InstallOpenRgb=Instalar OpenRGB {#OpenRgbVersion}, a través del cual Lumen controla las luces, e iniciarlo con Windows (pide permisos de administrador una sola vez)
fr.InstallOpenRgb=Installer OpenRGB {#OpenRgbVersion}, par lequel Lumen pilote l'éclairage, et le lancer au démarrage de Windows (demande une seule fois les droits d'administration)
it.InstallOpenRgb=Installa OpenRGB {#OpenRgbVersion}, tramite cui Lumen controlla le luci, e avvialo con Windows (richiede una sola volta i privilegi di amministratore)
ja.InstallOpenRgb=OpenRGB {#OpenRgbVersion} をインストールし、Windows の起動時に起動する (Lumen がライティングの制御に使います。管理者権限を 1 回だけ求められます)
ko.InstallOpenRgb=OpenRGB {#OpenRgbVersion} 설치 및 Windows 시작 시 실행(Lumen이 조명을 제어할 때 사용하며, 관리자 권한을 한 번 요청함)
nl.InstallOpenRgb=Installeer OpenRGB {#OpenRgbVersion}, waarmee Lumen de verlichting aanstuurt, en start het met Windows (vraagt één keer om beheerdersrechten)
pl.InstallOpenRgb=Zainstaluj OpenRGB {#OpenRgbVersion}, przez który Lumen steruje podświetleniem, i uruchamiaj go razem z systemem Windows (jednorazowo poprosi o uprawnienia administratora)
ptBR.InstallOpenRgb=Instalar o OpenRGB {#OpenRgbVersion}, por meio do qual o Lumen controla as luzes, e iniciá-lo com o Windows (pede privilégios administrativos uma única vez)
ru.InstallOpenRgb=Установить OpenRGB {#OpenRgbVersion}, через который Lumen управляет подсветкой, и запускать его вместе с Windows (один раз запросит права администратора)
tr.InstallOpenRgb=Lumen'in ışıklara ulaşmak için kullandığı OpenRGB {#OpenRgbVersion} kurulsun ve Windows ile başlatılsın (bir kez yönetici izni ister)
en.SettingUpOpenRgb=Setting up OpenRGB...
da.SettingUpOpenRgb=Sætter OpenRGB op...
de.SettingUpOpenRgb=OpenRGB wird eingerichtet...
es.SettingUpOpenRgb=Configurando OpenRGB...
fr.SettingUpOpenRgb=Configuration d'OpenRGB...
it.SettingUpOpenRgb=Configurazione di OpenRGB...
ja.SettingUpOpenRgb=OpenRGB をセットアップしています...
ko.SettingUpOpenRgb=OpenRGB를 설정하는 중...
nl.SettingUpOpenRgb=OpenRGB wordt ingesteld...
pl.SettingUpOpenRgb=Konfigurowanie OpenRGB...
ptBR.SettingUpOpenRgb=Configurando o OpenRGB...
ru.SettingUpOpenRgb=Настройка OpenRGB...
tr.SettingUpOpenRgb=OpenRGB kuruluyor...
en.OpenRgbDeclined=OpenRGB wasn't installed, because administrator rights weren't given. Lumen is installed; run this setup again to install OpenRGB.
da.OpenRgbDeclined=OpenRGB blev ikke installeret, fordi der ikke blev givet administratorrettigheder. Lumen er installeret; kør denne installation igen for at installere OpenRGB.
de.OpenRgbDeclined=OpenRGB wurde nicht installiert, da keine Administratorrechte erteilt wurden. Lumen ist installiert; führen Sie das Setup erneut aus, um OpenRGB zu installieren.
es.OpenRgbDeclined=OpenRGB no se instaló porque no se concedieron permisos de administrador. Lumen está instalado; vuelve a ejecutar este instalador para instalar OpenRGB.
fr.OpenRgbDeclined=OpenRGB n'a pas été installé, car les droits d'administration n'ont pas été accordés. Lumen est installé ; relancez cette installation pour installer OpenRGB.
it.OpenRgbDeclined=OpenRGB non è stato installato perché non sono stati concessi i privilegi di amministratore. Lumen è installato; esegui di nuovo il programma di installazione per aggiungere OpenRGB.
ja.OpenRgbDeclined=管理者権限が許可されなかったため、OpenRGB はインストールされませんでした。Lumen はインストールされています。OpenRGB をインストールするには、このセットアップをもう一度実行してください。
ko.OpenRgbDeclined=관리자 권한이 허용되지 않아 OpenRGB를 설치하지 않았습니다. Lumen은 설치되었습니다. OpenRGB를 설치하려면 이 설치 프로그램을 다시 실행하세요.
nl.OpenRgbDeclined=OpenRGB is niet geïnstalleerd omdat er geen beheerdersrechten zijn verleend. Lumen is wel geïnstalleerd; voer Setup opnieuw uit om OpenRGB te installeren.
pl.OpenRgbDeclined=OpenRGB nie został zainstalowany, ponieważ nie przyznano uprawnień administratora. Lumen jest zainstalowany; aby zainstalować OpenRGB, uruchom ten instalator ponownie.
ptBR.OpenRgbDeclined=O OpenRGB não foi instalado porque os privilégios administrativos não foram concedidos. O Lumen está instalado; execute esta instalação novamente para instalar o OpenRGB.
ru.OpenRgbDeclined=OpenRGB не установлен, так как права администратора не были предоставлены. Lumen установлен; чтобы установить OpenRGB, запустите эту программу установки ещё раз.
tr.OpenRgbDeclined=Yönetici izni verilmediği için OpenRGB kurulmadı. Lumen kuruldu; OpenRGB'yi kurmak için kurulum yardımcısını yeniden çalıştırın.
en.OpenRgbFailed=OpenRGB couldn't be set up (code %1). Lumen is installed. What happened is in:%n%2
da.OpenRgbFailed=OpenRGB kunne ikke sættes op (kode %1). Lumen er installeret. Hvad der skete, står i:%n%2
de.OpenRgbFailed=OpenRGB konnte nicht eingerichtet werden (Code %1). Lumen ist installiert. Details finden Sie in:%n%2
es.OpenRgbFailed=No se pudo configurar OpenRGB (código %1). Lumen está instalado. Los detalles están en:%n%2
fr.OpenRgbFailed=OpenRGB n'a pas pu être configuré (code %1). Lumen est installé. Les détails se trouvent dans :%n%2
it.OpenRgbFailed=Impossibile configurare OpenRGB (codice %1). Lumen è installato. I dettagli sono in:%n%2
ja.OpenRgbFailed=OpenRGB をセットアップできませんでした (コード %1)。Lumen はインストールされています。詳しい情報は次の場所にあります:%n%2
ko.OpenRgbFailed=OpenRGB를 설정하지 못했습니다(코드 %1). Lumen은 설치되었습니다. 자세한 내용은 다음 위치에 있습니다:%n%2
nl.OpenRgbFailed=OpenRGB kon niet worden ingesteld (code %1). Lumen is wel geïnstalleerd. Wat er is gebeurd, staat in:%n%2
pl.OpenRgbFailed=Nie udało się skonfigurować OpenRGB (kod %1). Lumen jest zainstalowany. Szczegóły znajdziesz w pliku:%n%2
ptBR.OpenRgbFailed=Não foi possível configurar o OpenRGB (código %1). O Lumen está instalado. Os detalhes estão em:%n%2
ru.OpenRgbFailed=Не удалось настроить OpenRGB (код %1). Lumen установлен. Подробности в файле:%n%2
tr.OpenRgbFailed=OpenRGB kurulamadı (kod %1). Lumen kuruldu. Ayrıntılar şu dosyada:%n%2
en.RemoveOpenRgbTask=Also stop starting OpenRGB when you sign in? (Asks for administrator rights.)%n%nOpenRGB itself stays installed; remove it in Settings > Apps if you no longer want it.
da.RemoveOpenRgbTask=Skal OpenRGB også holde op med at starte, når du logger på? (Beder om administratorrettigheder.)%n%nSelve OpenRGB forbliver installeret; fjern det under Indstillinger > Apps, hvis du ikke længere vil have det.
de.RemoveOpenRgbTask=Soll OpenRGB auch nicht mehr bei der Anmeldung gestartet werden? (Erfordert Administratorrechte.)%n%nOpenRGB selbst bleibt installiert; entfernen Sie es unter „Einstellungen > Apps“, wenn Sie es nicht mehr benötigen.
es.RemoveOpenRgbTask=¿Desactivar también el inicio automático de OpenRGB al iniciar sesión? (Pide permisos de administrador.)%n%nOpenRGB seguirá instalado; desinstálalo en Configuración > Aplicaciones si ya no lo necesitas.
fr.RemoveOpenRgbTask=Arrêter aussi le lancement d'OpenRGB à l'ouverture de session ? (Demande les droits d'administration.)%n%nOpenRGB lui-même reste installé ; désinstallez-le dans Paramètres > Applications si vous n'en voulez plus.
it.RemoveOpenRgbTask=Vuoi anche che OpenRGB non si avvii più all'accesso? (Richiede i privilegi di amministratore.)%n%nOpenRGB resta installato; rimuovilo da Impostazioni > App se non ti serve più.
ja.RemoveOpenRgbTask=サインイン時の OpenRGB の自動起動も停止しますか? (管理者権限が必要です。)%n%nOpenRGB 自体はインストールされたままです。不要になった場合は、「設定 > アプリ」から削除してください。
ko.RemoveOpenRgbTask=로그인할 때 OpenRGB가 자동으로 시작되는 것도 중지하시겠습니까? (관리자 권한이 필요합니다.)%n%nOpenRGB 자체는 설치된 상태로 남습니다. 더 이상 필요하지 않으면 설정 > 앱에서 제거하세요.
nl.RemoveOpenRgbTask=OpenRGB ook niet meer starten bij het aanmelden? (Vraagt om beheerdersrechten.)%n%nOpenRGB zelf blijft geïnstalleerd; verwijder het via Instellingen > Apps als u het niet meer nodig hebt.
pl.RemoveOpenRgbTask=Wyłączyć również uruchamianie OpenRGB po zalogowaniu? (Wymaga uprawnień administratora.)%n%nSam OpenRGB pozostanie zainstalowany; jeśli nie jest już potrzebny, odinstaluj go w obszarze Ustawienia > Aplikacje.
ptBR.RemoveOpenRgbTask=Deseja também que o OpenRGB deixe de iniciar quando você entrar no Windows? (Pede privilégios administrativos.)%n%nO OpenRGB em si continua instalado; remova-o em Configurações > Aplicativos se não quiser mais usá-lo.
ru.RemoveOpenRgbTask=Также отключить запуск OpenRGB при входе в систему? (Потребуются права администратора.)%n%nСам OpenRGB останется установленным; если он больше не нужен, удалите его в разделе «Параметры > Приложения».
tr.RemoveOpenRgbTask=OpenRGB'nin oturum açtığınızda başlaması da durdurulsun mu? (Yönetici izni ister.)%n%nOpenRGB'nin kendisi kurulu kalır; artık istemiyorsanız Ayarlar > Uygulamalar bölümünden kaldırın.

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
