# Turns the governor off (build processes restored), stops it and removes the logon task.
$dir = $PSScriptRoot
New-Item -ItemType File -Path "$dir\off" -Force | Out-Null
Start-Sleep -Seconds 7
schtasks /end /tn BuildGovernor | Out-Null
Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" | Where-Object { $_.CommandLine -match 'BuildGovernor\.ps1' } |
    ForEach-Object { Stop-Process -Id $_.ProcessId }
Unregister-ScheduledTask -TaskName 'BuildGovernor' -Confirm:$false -ErrorAction SilentlyContinue
Remove-Item "$dir\off" -ErrorAction SilentlyContinue
Write-Host 'BuildGovernor removed.'
