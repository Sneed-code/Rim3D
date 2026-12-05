# Registers the "BuildGovernor" logon task for the current user (hidden, no admin needed) and starts it now.
$dir = $PSScriptRoot
$action  = New-ScheduledTaskAction -Execute "$env:SystemRoot\System32\wscript.exe" -Argument "`"$dir\start-hidden.vbs`""
$trigger = New-ScheduledTaskTrigger -AtLogOn -User "$env:USERDOMAIN\$env:USERNAME"
$set     = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit ([TimeSpan]::Zero) `
             -MultipleInstances IgnoreNew -Priority 7
$princ   = New-ScheduledTaskPrincipal -UserId "$env:USERDOMAIN\$env:USERNAME" -LogonType Interactive -RunLevel Limited
Register-ScheduledTask -TaskName 'BuildGovernor' -Action $action -Trigger $trigger -Settings $set -Principal $princ `
    -Description 'Lowers build/compile process priority and cores while you use the PC (C:\Tools\BuildGovernor).' -Force | Out-Null
Start-ScheduledTask -TaskName 'BuildGovernor'
Write-Host 'BuildGovernor installed and started.'
