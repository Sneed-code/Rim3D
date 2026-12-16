# Installs the PC job queue runner (no admin needed). Copies pcqueue.py to C:\Tools\PcQueue (so git pulls and branch
# switches in C:\Dev\Rim3D never touch the running copy), registers the hidden "Rim3D-PcQueue" task for this user
# (at logon, and every 15 minutes in case the runner ever stopped; a second copy sees the first and exits at once),
# and starts it now. Safe to run again: it replaces the copy and the task, and leaves queued jobs alone.
#   powershell -ExecutionPolicy Bypass -File C:\Dev\Rim3D\tools\pcqueue\install.ps1
$ErrorActionPreference = 'Stop'
$dest = 'C:\Tools\PcQueue'
New-Item -ItemType Directory -Force -Path $dest | Out-Null
foreach ($f in 'pcqueue.py', 'prtest.py', 'smoke_map.json') { Copy-Item -Force (Join-Path $PSScriptRoot $f) $dest }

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
$repeat   = New-ScheduledTaskTrigger -Once -At (Get-Date).AddMinutes(1) -RepetitionInterval (New-TimeSpan -Minutes 15)
$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries `
              -ExecutionTimeLimit ([TimeSpan]::Zero) -MultipleInstances IgnoreNew -Priority 7 -StartWhenAvailable
$princ    = New-ScheduledTaskPrincipal -UserId "$env:USERDOMAIN\$env:USERNAME" -LogonType Interactive -RunLevel Limited
Register-ScheduledTask -TaskName 'Rim3D-PcQueue' -Action $action -Trigger @($logon, $repeat) -Settings $settings `
    -Principal $princ -Description 'Runs queued Rim3D PC jobs one at a time at low priority (C:\Tools\PcQueue, docs/setup/pcqueue.md).' `
    -Force | Out-Null
# An idle runner from an older install is stopped so the new copy takes over. A busy one (version 2 and later) gets a
# "restart" flag: it stops once no job is running and the task starts the new copy within 15 minutes. An older busy
# runner finishes its jobs on the old copy until it is idle or the PC restarts (the queue folder format is the same).
$q = 'C:\Dev\Rim3D\game\Saved\PcQueue'
if (Test-Path "$q\runner.json") {
    $beat = Get-Content "$q\runner.json" -Raw | ConvertFrom-Json
    $fresh = (Get-Item "$q\runner.json").LastWriteTime -gt (Get-Date).AddMinutes(-2)
    if ($fresh -and $beat.note -eq 'idle' -and $beat.pid) { Stop-Process -Id $beat.pid -ErrorAction SilentlyContinue; Start-Sleep 1
        Remove-Item "$q\runner.lock" -ErrorAction SilentlyContinue }
}
Set-Content -Path "$q\restart" -Value (Get-Date -Format s) -Encoding ASCII
Start-ScheduledTask -TaskName 'Rim3D-PcQueue'
Write-Host "PC job queue installed and started. Queue folder: C:\Dev\Rim3D\game\Saved\PcQueue"
