# Installs the PC job queue runner (no admin needed). Copies pcqueue.py to C:\Tools\PcQueue (so git pulls and branch
# switches in C:\Dev\Rim3D never touch the running copy), registers the hidden "Rim3D-PcQueue" task for this user
# (at logon, and every 30 minutes in case the runner ever stopped; a second copy sees the first and exits at once),
# and starts it now. Safe to run again: it replaces the copy and the task, and leaves queued jobs alone.
#   powershell -ExecutionPolicy Bypass -File C:\Dev\Rim3D\tools\pcqueue\install.ps1
$ErrorActionPreference = 'Stop'
$dest = 'C:\Tools\PcQueue'
New-Item -ItemType Directory -Force -Path $dest | Out-Null
Copy-Item -Force (Join-Path $PSScriptRoot 'pcqueue.py') $dest

$py = (Get-Command python -ErrorAction Stop).Source
$pyw = Join-Path (Split-Path $py) 'pythonw.exe'
if (-not (Test-Path $pyw)) { $pyw = $py }
# A small hidden launcher: wscript runs pythonw with no window at all.
$vbs = @"
' Starts the PC job queue runner with no window. Used by the Rim3D-PcQueue task.
CreateObject("WScript.Shell").Run """$pyw"" ""$dest\pcqueue.py"" run", 0, False
"@
Set-Content -Path (Join-Path $dest 'start-hidden.vbs') -Value $vbs -Encoding ASCII

$action   = New-ScheduledTaskAction -Execute "$env:SystemRoot\System32\wscript.exe" -Argument "`"$dest\start-hidden.vbs`""
$logon    = New-ScheduledTaskTrigger -AtLogOn -User "$env:USERDOMAIN\$env:USERNAME"
$repeat   = New-ScheduledTaskTrigger -Once -At (Get-Date).AddMinutes(1) -RepetitionInterval (New-TimeSpan -Minutes 30)
$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries `
              -ExecutionTimeLimit ([TimeSpan]::Zero) -MultipleInstances IgnoreNew -Priority 7 -StartWhenAvailable
$princ    = New-ScheduledTaskPrincipal -UserId "$env:USERDOMAIN\$env:USERNAME" -LogonType Interactive -RunLevel Limited
Register-ScheduledTask -TaskName 'Rim3D-PcQueue' -Action $action -Trigger @($logon, $repeat) -Settings $settings `
    -Principal $princ -Description 'Runs queued Rim3D PC jobs one at a time at low priority (C:\Tools\PcQueue, docs/setup/pcqueue.md).' `
    -Force | Out-Null
# An idle runner from an older install is stopped so the new copy takes over; a busy one finishes its job first and
# keeps running the old copy until the PC restarts (the queue folder format doesn't change between versions).
$q = 'C:\Dev\Rim3D\game\Saved\PcQueue'
if (Test-Path "$q\runner.json") {
    $beat = Get-Content "$q\runner.json" -Raw | ConvertFrom-Json
    $fresh = (Get-Item "$q\runner.json").LastWriteTime -gt (Get-Date).AddMinutes(-2)
    if ($fresh -and $beat.note -eq 'idle' -and $beat.pid) { Stop-Process -Id $beat.pid -ErrorAction SilentlyContinue; Start-Sleep 1
        Remove-Item "$q\runner.lock" -ErrorAction SilentlyContinue }
}
Start-ScheduledTask -TaskName 'Rim3D-PcQueue'
Write-Host "PC job queue installed and started. Queue folder: C:\Dev\Rim3D\game\Saved\PcQueue"
