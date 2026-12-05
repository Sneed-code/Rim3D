# Registers the "BuildGovernor" logon task for the current user (hidden, no admin needed) and starts it now.
$dir = $PSScriptRoot
$action  = New-ScheduledTaskAction -Execute "$env:SystemRoot\System32\wscript.exe" -Argument "`"$dir\start-hidden.vbs`""
$trigger = New-ScheduledTaskTrigger -AtLogOn -User "$env:USERDOMAIN\$env:USERNAME"
$set     = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit ([TimeSpan]::Zero) `
             -MultipleInstances IgnoreNew -Priority 7
$princ   = New-ScheduledTaskPrincipal -UserId "$env:USERDOMAIN\$env:USERNAME" -LogonType Interactive -RunLevel Limited
Register-ScheduledTask -TaskName 'BuildGovernor' -Action $action -Trigger $trigger -Settings $set -Principal $princ `
    -Description 'Gives build/compile processes the spare CPU cores at low priority (C:\Tools\BuildGovernor).' -Force | Out-Null
Start-ScheduledTask -TaskName 'BuildGovernor'
Write-Host 'BuildGovernor installed and started.'
