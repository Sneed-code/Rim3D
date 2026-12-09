# Removes the PC job queue task and stops the runner (a running job is left to finish). Queued jobs stay in the folder.
Unregister-ScheduledTask -TaskName 'Rim3D-PcQueue' -Confirm:$false -ErrorAction SilentlyContinue
$lock = 'C:\Dev\Rim3D\game\Saved\PcQueue\runner.lock'
if (Test-Path $lock) {
    $runnerPid = [int]((Get-Content $lock -Raw).Split(' ')[0])
    Stop-Process -Id $runnerPid -ErrorAction SilentlyContinue
    Remove-Item $lock -ErrorAction SilentlyContinue
}
Write-Host 'PC job queue removed.'
