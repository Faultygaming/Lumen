# Builds, tests and packages Lumen for Windows, the same way in CI and on a
# desktop: the app, the folder windeployqt fills (with the MSVC runtime beside
# lumen.exe, since a per-user install can't run vc_redist), and the Inno Setup
# installer. Run it with PowerShell 7 from an x64 Visual Studio developer
# shell (cl on the PATH, VCToolsRedistDir set):
#
#   pwsh ci/windows.ps1
#
# Qt comes from the Qt Company's own binaries, fetched into the work folder
# the first time (or pass -Qt <...\msvc2022_64> for one already installed).
# The version is CMakeLists.txt's, and only there: lumen.exe's version
# resource, the installer's name and the version it shows all come from it,
# and the script stops when any of them disagrees (or, for a tag build, when
# the tag does). The installer lands in dist/.
#
# -InstallCheck also installs the installer silently for this user, starts the
# installed Lumen, and uninstalls it. CI does that on its throwaway machine;
# on a desktop it would replace the Lumen you have installed.
[CmdletBinding()]
param(
    [string]$Qt = '',
    [string]$QtVersion = '6.12.1',
    [string]$Work = '',
    [switch]$InstallCheck
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$PSNativeCommandUseErrorActionPreference = $false

$src = (Resolve-Path "$PSScriptRoot\..").Path
if (-not $Work) { $Work = Join-Path $src 'build-windows' }
$dist = Join-Path $src 'dist'
$logs = Join-Path $Work 'logs'
New-Item -ItemType Directory -Force -Path $Work, $dist, $logs | Out-Null
$script:LastLog = $null

# Runs a program with its output in logs\<name>.log (and on the console),
# and stops on a non-zero exit.
function Invoke-Logged([string]$Name, [string]$Program, [string[]]$Arguments) {
    $log = Join-Path $logs "$Name.log"
    $script:LastLog = $log
    Write-Host "== $Name"
    & $Program @Arguments 2>&1 | ForEach-Object { "$_" } | Tee-Object -FilePath $log | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "$Name failed (exit $LASTEXITCODE); see $log" }
}

# Starts a window program (lumen.exe has no console) and waits up to
# $Seconds for it; true when it exited by itself with code 0.
function Wait-Program([string]$Program, [string[]]$Arguments, [int]$Seconds) {
    $process = Start-Process -FilePath $Program -ArgumentList $Arguments -PassThru
    if (-not $process.WaitForExit($Seconds * 1000)) {
        $process.Kill()
        return $false
    }
    return $process.ExitCode -eq 0
}

# The window, drawn offscreen with made-up devices and saved, the way
# ci/appimage.sh checks the AppImage: proof that Qt's pieces all load from
# the folder alone, with no Qt on the PATH.
function Test-Window([string]$Exe, [string]$Name) {
    $shot = Join-Path $Work "$Name.png"
    Remove-Item -Force -ErrorAction SilentlyContinue $shot
    $saved = @{}
    foreach ($key in 'PATH', 'OMARCHY_LOOK_SCREENSHOT', 'OMARCHY_LOOK_DELAY_MS', 'QT_QPA_PLATFORM', 'QT_QPA_FONTDIR', 'QT_PLUGIN_PATH', 'QML_IMPORT_PATH', 'QML2_IMPORT_PATH') {
        $saved[$key] = [Environment]::GetEnvironmentVariable($key)
    }
    try {
        $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\WindowsPowerShell\v1.0"
        $env:OMARCHY_LOOK_SCREENSHOT = $shot
        $env:OMARCHY_LOOK_DELAY_MS = '1500'
        $env:QT_QPA_PLATFORM = 'offscreen'
        $env:QT_QPA_FONTDIR = "$env:SystemRoot\Fonts"
        $env:QT_PLUGIN_PATH = $null
        $env:QML_IMPORT_PATH = $null
        $env:QML2_IMPORT_PATH = $null
        $exited = Wait-Program $Exe @('--demo') 90
    } finally {
        foreach ($key in $saved.Keys) { [Environment]::SetEnvironmentVariable($key, $saved[$key]) }
    }
    if (-not (Test-Path $shot) -or (Get-Item $shot).Length -eq 0) {
        throw "$Name`: $Exe didn't draw its window (exited by itself: $exited)"
    }
    Write-Host "== $Name`: the window draws"
}

# The ProductVersion in an exe's version resource (Inno Setup pads its own
# with spaces to a fixed width).
function Get-ProductVersion([string]$Exe) {
    return "$((Get-Item $Exe).VersionInfo.ProductVersion)".Trim([char[]]" `0")
}

function Find-Iscc {
    # CI installs a pinned Inno Setup and says where.
    if ($env:ISCC) { return $env:ISCC }
    $command = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    foreach ($dir in "${env:ProgramFiles(x86)}\Inno Setup 6", "$env:ProgramFiles\Inno Setup 6", "$env:LOCALAPPDATA\Programs\Inno Setup 6") {
        if (Test-Path "$dir\ISCC.exe") { return "$dir\ISCC.exe" }
    }
    throw 'Inno Setup 6 (ISCC.exe) not found'
}

# Qt for MSVC 2022 x64 straight from download.qt.io: every archive is checked
# against a SHA-256 pinned here, then unpacked where Qt's own installer puts it
# (Updates.xml's Extract operations: everything into the prefix, opengl32sw
# into bin). Archives are kept in <Root>\archives so CI can cache that folder.
function Install-Qt([string]$Version, [string]$Root) {
    $pinned = '6.12.1'
    if ($Version -ne $pinned) { throw "Install-Qt has pins for Qt $pinned only, not $Version" }
    # The build stamp in front of every archive name. If Qt re-rolls the
    # release the names change and the downloads 404: read the Version in
    # $repo/Updates.xml, then update the stamp and the hashes.
    $stamp = '6.12.1-0-202611180427'
    $repo = 'https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6121/qt6_6121_msvc2022_64'
    $pkg = "$repo/qt.qt6.6121.win64_msvc2022_64"
    $suffix = '-Windows-Windows_11_24H2-MSVC2022-Windows-Windows_11_24H2-X86_64.7z'
    $pins = @(
        @{ Name = "qtbase$suffix";         Sha256 = '7e96dac9569f350c4e328be9f4a53ed18175ebfeec3e997cdd16832582ceb71e'; Dir = '.' }
        @{ Name = "qtdeclarative$suffix";  Sha256 = '00e0c3b59893fdb19379a50d695a795ba0264c5038c99b6f291f5b42752ebbe1'; Dir = '.' }
        @{ Name = "qtsvg$suffix";          Sha256 = 'a45551f4e5876ad1b2cd8d969967f78f5040f3c31cf9991892a3da130b8ee739'; Dir = '.' }
        @{ Name = "qttools$suffix";        Sha256 = '38870d9905d612d6801d2b2e0d2a1e48dc84a641f0674ee7106df3a80f820215'; Dir = '.' }
        @{ Name = "qttranslations$suffix"; Sha256 = '716a4c98a0a9db9f1ef043be44eac7a711e165f19e7b882625ba311617298a3e'; Dir = '.' }
        @{ Name = 'opengl32sw-64-mesa_11_2_2-signed_sha256.7z'; Sha256 = '0a3913ba2b7472043a5eb7cbb5d081cf8753ae76fea92856545e9b54c8a8b9ea'; Dir = 'bin' }
    )

    $prefix = Join-Path $Root "$Version\msvc2022_64"
    $done = Join-Path $prefix "installed-$stamp"
    if ((Test-Path $done) -and (Test-Path "$prefix\bin\windeployqt.exe")) { return $prefix }

    $cache = Join-Path $Root 'archives'
    New-Item -ItemType Directory -Force -Path $prefix, $cache | Out-Null

    # Under Set-StrictMode -Version Latest, reading .Source off a $null result
    # throws, so look the command up first and read .Source only when found.
    $sevenZip = $null
    $found = Get-Command 7z.exe -ErrorAction SilentlyContinue
    if ($found) { $sevenZip = $found.Source }
    if (-not $sevenZip -and (Test-Path "$env:ProgramFiles\7-Zip\7z.exe")) { $sevenZip = "$env:ProgramFiles\7-Zip\7z.exe" }
    if (-not $sevenZip) { throw 'Install-Qt needs 7-Zip (7z.exe on PATH or in Program Files\7-Zip)' }

    foreach ($pin in $pins) {
        $file = Join-Path $cache ($stamp + $pin.Name)
        $have = (Test-Path $file) -and ((Get-FileHash -Algorithm SHA256 -Path $file).Hash -eq $pin.Sha256)
        if ($have) {
            Write-Host "== Qt: $($pin.Name) (cached)"
        } else {
            Write-Host "== Qt: $($pin.Name)"
            $url = "$pkg/$stamp$($pin.Name)"
            # download.qt.io answers with a 302 to a mirror; -f turns a 404 into an error.
            & curl.exe -fsSL --retry 5 --retry-all-errors --retry-delay 5 --connect-timeout 30 -o "$file.part" $url 2>&1 | Out-Host
            if ($LASTEXITCODE -ne 0) { throw "download failed: $url (re-rolled? see $repo/Updates.xml)" }
            Move-Item -Force -Path "$file.part" -Destination $file
            $got = (Get-FileHash -Algorithm SHA256 -Path $file).Hash
            if ($got -ne $pin.Sha256) {
                Remove-Item -Force $file
                throw "SHA-256 mismatch for $($pin.Name): want $($pin.Sha256), got $got"
            }
        }
        $to = Join-Path $prefix $pin.Dir
        & $sevenZip x -y -bso0 -bsp0 "-o$to" $file 2>&1 | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "7-Zip failed on $file (exit $LASTEXITCODE)" }
    }

    # What aqtinstall adds that matters: qt.conf, so qmake/qtpaths/windeployqt
    # take their prefix from where they sit. (aqt also writes bin\qtenv2.bat and
    # rewrites the .prl files' line endings; CMake reads neither.)
    Set-Content -Path "$prefix\bin\qt.conf" -Value "[Paths]`r`nPrefix=..`r`n" -NoNewline -Encoding ascii
    if (-not (Test-Path "$prefix\bin\windeployqt.exe")) { throw "no bin\windeployqt.exe in $prefix" }
    Set-Content -Path $done -Value $stamp -Encoding ascii
    return $prefix
}

try {
    if (-not $Qt) { $Qt = Install-Qt $QtVersion (Join-Path $Work 'qt') }
    if (-not (Test-Path "$Qt\bin\windeployqt.exe")) { throw "no Qt at $Qt (bin\windeployqt.exe is missing)" }
    if (-not $env:VCToolsRedistDir) { throw 'run this from an x64 Visual Studio developer shell (VCToolsRedistDir is unset)' }

    $build = Join-Path $Work 'build'
    Invoke-Logged 'configure' cmake @('-S', $src, '-B', $build, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', "-DCMAKE_PREFIX_PATH=$Qt")
    Invoke-Logged 'build' cmake @('--build', $build)

    # Qt Quick draws in software offscreen; FreeType there finds no fonts
    # unless told where Windows keeps them.
    if (-not (Get-ChildItem "$env:SystemRoot\Fonts" -Filter *.ttf | Select-Object -First 1)) { throw "no .ttf fonts in $env:SystemRoot\Fonts" }
    $path = $env:PATH
    $env:PATH = "$Qt\bin;$env:PATH"
    $env:QT_QPA_PLATFORM = 'offscreen'
    $env:QT_QPA_FONTDIR = "$env:SystemRoot\Fonts"
    $env:QT_FORCE_STDERR_LOGGING = '1'
    try {
        Invoke-Logged 'test' ctest @('--test-dir', $build, '--output-on-failure', '--no-tests=error', '--timeout', '170')
    } finally {
        $env:PATH = $path
        Remove-Item Env:QT_QPA_PLATFORM
    }

    # The one version, and everything that must agree with it.
    $version = (Select-String -Path "$build\CMakeCache.txt" -Pattern '^CMAKE_PROJECT_VERSION:STATIC=(.*)$').Matches[0].Groups[1].Value
    if (-not $version) { throw 'no CMAKE_PROJECT_VERSION in CMakeCache.txt' }
    if ($env:GITHUB_REF -like 'refs/tags/*' -and $env:GITHUB_REF_NAME -ne "v$version") {
        throw "the tag is $env:GITHUB_REF_NAME but CMakeLists.txt says $version"
    }
    $built = Get-ProductVersion "$build\lumen.exe"
    if ($built -ne $version) { throw "lumen.exe says $built in its version resource, CMakeLists.txt says $version" }
    Write-Host "== Lumen $version"

    # The folder the installer packs: lumen.exe, the Qt it needs, and the
    # MSVC runtime.
    $stage = Join-Path $Work 'Lumen'
    Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $stage
    New-Item -ItemType Directory -Path $stage | Out-Null
    Copy-Item "$build\lumen.exe" $stage
    Invoke-Logged 'windeployqt' "$Qt\bin\windeployqt.exe" @('--release', '--qmldir', "$src\src", '--no-compiler-runtime', '--include-plugins', 'qoffscreen', '--skip-plugin-types', 'qmltooling', '--qtpaths', "$Qt\bin\qtpaths.exe", "$stage\lumen.exe")
    # Every DLL of the one runtime folder (System32's newer runtime would
    # hide a missing one on a build machine, so the list below checks).
    $crt = @(Get-ChildItem -Directory -Path "$env:VCToolsRedistDir\x64" -Filter 'Microsoft.VC14?.CRT')
    if ($crt.Count -ne 1) { throw "want one MSVC runtime folder under $env:VCToolsRedistDir\x64, found $($crt.Count)" }
    foreach ($dll in Get-ChildItem "$($crt[0].FullName)\*.dll") {
        Copy-Item $dll.FullName $stage
        Write-Host "   $($dll.Name) $($dll.VersionInfo.FileVersion)"
    }
    # HTTPS (the update check) goes through Windows' own TLS, as a plugin.
    foreach ($file in 'vcruntime140.dll', 'vcruntime140_1.dll', 'msvcp140.dll', 'platforms\qwindows.dll', 'platforms\qoffscreen.dll', 'tls\qschannelbackend.dll', 'iconengines\qsvgicon.dll') {
        if (-not (Test-Path (Join-Path $stage $file))) { throw "missing from the Windows folder: $file" }
    }
    Test-Window "$stage\lumen.exe" 'folder'

    $iscc = Find-Iscc
    Invoke-Logged 'installer' $iscc @('/Qp', "/DSourceDir=$stage", "/DAppVersion=$version", "/O$dist", "$src\ci\windows-installer.iss")
    $setup = Join-Path $dist "Lumen-$version-windows-x86_64-setup.exe"
    if (-not (Test-Path $setup)) { throw "the installer isn't at $setup" }
    $setupVersion = Get-ProductVersion $setup
    if ($setupVersion -ne $version) { throw "the installer says $setupVersion, CMakeLists.txt says $version" }

    if ($InstallCheck) {
        # Installs for this user, as a user would (silently, so OpenRGB isn't
        # offered), and checks what Windows and the files say.
        $app = Join-Path $env:LOCALAPPDATA 'Programs\Lumen'
        if (-not (Wait-Program $setup @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CURRENTUSER', "/LOG=$logs\install.log") 300)) {
            $script:LastLog = "$logs\install.log"
            throw 'the silent install failed'
        }
        if ((Get-ProductVersion "$app\lumen.exe") -ne $version) { throw "the installed lumen.exe isn't $version" }
        foreach ($file in 'vcruntime140.dll', 'msvcp140.dll', 'tls\qschannelbackend.dll') {
            if (-not (Test-Path (Join-Path $app $file))) { throw "the install lacks $file" }
        }
        $entry = Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{2AE06E43-55C2-4C78-9A2E-3880883E98C2}_is1'
        if ($entry.DisplayVersion -ne $version) { throw "Installed apps shows $($entry.DisplayVersion), not $version" }
        Test-Window "$app\lumen.exe" 'installed'
        # The uninstaller hands over to a copy of itself and returns, so wait
        # for the folder to go.
        Wait-Program "$app\unins000.exe" @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/LOG=$logs\uninstall.log") 120 | Out-Null
        $deadline = (Get-Date).AddSeconds(120)
        while ((Test-Path "$app\lumen.exe") -and (Get-Date) -lt $deadline) { Start-Sleep -Seconds 2 }
        if (Test-Path "$app\lumen.exe") {
            $script:LastLog = "$logs\uninstall.log"
            throw 'the uninstall left lumen.exe behind'
        }
        Write-Host '== installs, runs and uninstalls'
    }
    Get-ChildItem $dist | Format-Table Name, Length | Out-Host
} catch {
    $message = "$_"
    if ($script:LastLog -and (Test-Path $script:LastLog)) {
        $message += "`n--- last lines of $(Split-Path -Leaf $script:LastLog):`n" + ((Get-Content $script:LastLog -Tail 60) -join "`n")
    }
    if ($env:GITHUB_ACTIONS) {
        # An annotation, so the failure is readable on the run's page (and
        # through the API) without the full log.
        $escaped = $message.Replace('%', '%25').Replace("`r", '%0D').Replace("`n", '%0A')
        Write-Host "::error title=ci/windows.ps1::$escaped"
    }
    Write-Error $message -ErrorAction Continue
    exit 1
}
