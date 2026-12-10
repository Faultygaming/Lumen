# Lumen's installer runs this once, as administrator (one UAC prompt), when
# "Install OpenRGB" is ticked. The installer has already checked both files'
# SHA-256 (ci/windows-openrgb.iss).
#
#  1. Installs OpenRGB from its own MSI into Program Files, without its
#     service. It gets its own entry in Settings > Apps.
#  2. Installs PawnIO, when given its setup: RAM and some mainboards' lighting
#     need it, and OpenRGB running as administrator.
#  3. Adds the task "OpenRGB for Lumen", which starts OpenRGB's server as
#     administrator, minimized to the tray, when this user signs in, so there
#     is no UAC prompt at every start. Then starts it now.
#
# Exit codes: 0 done; 3010 done, but PawnIO needs a restart; 1 OpenRGB's MSI
# failed; 2 PawnIO failed; 3 the task failed. Each step is written to -Log.
# -WhatIf writes the steps without doing them, and needs no administrator.
param(
    [Parameter(Mandatory)] [string]$Msi,
    [Parameter(Mandatory)] [string]$OpenRgbExe,
    [Parameter(Mandatory)] [string]$User,
    [Parameter(Mandatory)] [string]$Log,
    [string]$PawnIo,
    [switch]$WhatIf
)
$ErrorActionPreference = 'Stop'
$TaskName = 'OpenRGB for Lumen'

function Write-Step([string]$Text) {
    Add-Content -LiteralPath $Log -Value ('{0:HH:mm:ss} {1}' -f (Get-Date), $Text) -Encoding utf8
}

# Runs a program and returns its exit code; 3010 means "done, restart later".
function Invoke-Program([string]$Path, [string[]]$Arguments) {
    Write-Step "run: `"$Path`" $($Arguments -join ' ')"
    if ($WhatIf) { return 0 }
    $process = Start-Process -FilePath $Path -ArgumentList $Arguments -Wait -PassThru -WindowStyle Hidden
    Write-Step "exit: $($process.ExitCode)"
    return $process.ExitCode
}

$restart = $false
try {
    # Only the app: the MSI's own INSTALLLEVEL is 2, which would add the service.
    $code = Invoke-Program "$env:SystemRoot\System32\msiexec.exe" @(
        '/i', "`"$Msi`"", '/qn', '/norestart', 'ADDLOCAL=OpenRGBApplication', 'INSTALLLEVEL=1', '/l*', "`"$Log.msi.txt`"")
    if ($code -eq 3010) { $restart = $true } elseif ($code -ne 0) { exit 1 }

    if ($PawnIo) {
        # Without -silent PawnIO's setup asks for its licence in a window.
        $code = Invoke-Program $PawnIo @('-install', '-silent')
        if ($code -eq 3010) { $restart = $true } elseif ($code -ne 0) { exit 2 }
    }

    Write-Step "task: '$TaskName' for $User runs `"$OpenRgbExe`" --server --startminimized"
    if (-not $WhatIf) {
        if (-not (Test-Path -LiteralPath $OpenRgbExe)) {
            Write-Step "missing after install: $OpenRgbExe"
            exit 3
        }
        $action = New-ScheduledTaskAction -Execute $OpenRgbExe -Argument '--server --startminimized' `
            -WorkingDirectory (Split-Path -LiteralPath $OpenRgbExe)
        $trigger = New-ScheduledTaskTrigger -AtLogOn -User $User
        $principal = New-ScheduledTaskPrincipal -UserId $User -LogonType Interactive -RunLevel Highest
        # No time limit (by default a task is stopped after three days), normal
        # priority rather than below normal, and on battery too.
        $settings = New-ScheduledTaskSettingsSet -ExecutionTimeLimit ([TimeSpan]::Zero) -Priority 5 `
            -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -MultipleInstances IgnoreNew
        Register-ScheduledTask -TaskPath '\' -TaskName $TaskName -Action $action -Trigger $trigger `
            -Principal $principal -Settings $settings -Force `
            -Description 'Starts the OpenRGB server Lumen drives the lights through. Added by the Lumen installer.' | Out-Null
        Start-ScheduledTask -TaskPath '\' -TaskName $TaskName
    }
} catch {
    Write-Step "failed: $_"
    exit 3
}
Write-Step 'done'
if ($restart) { exit 3010 }
exit 0
