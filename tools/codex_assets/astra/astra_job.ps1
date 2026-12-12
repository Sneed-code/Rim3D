# pcqueue job: make new assets with Codex Astra 6.3 (tools/codex_assets/astra). Lives in Rim3D_Codex\_astra\tools on the PC.
#   powershell -File astra_job.ps1 -Names "Helicopter_Heron Vehicle_Buggy" [-Model gpt-6.3-astra] [-Effort medium]
param([string]$Names = "", [string]$Model = "", [string]$Effort = "high", [int]$Jobs = 2)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$RR = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex\_astra"
$Tools = "$RR\tools"
function Say($m) { "$(Get-Date -Format 'HH:mm:ss') $m" | Tee-Object -FilePath "$RR\progress.txt" -Append }
# Only the Codex desktop app's bundled CLI (codex-cli 0.177+) offers gpt-6.3-astra on sneed's ChatGPT account; npm's
# codex-cli 0.169 refuses it. sneed 2026-12-12: run ONLY gpt-6.3-astra, never fall back to another model: stop instead.
$Required = "gpt-6.3-astra"
if ($Model -and $Model -ne $Required) { Say "refusing model $($Model): only $Required is allowed"; exit 4 }
$Model = $Required
$codex = Get-ChildItem "$env:LOCALAPPDATA\OpenAI\Codex\bin\*\codex.exe" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
if (-not $codex) { Say "no Codex desktop app CLI under $env:LOCALAPPDATA\OpenAI\Codex\bin; stopping"; exit 4 }
$ver = (& $codex --version 2>&1 | Out-String).Trim()
Say "start names=[$Names] codex=$codex version=$ver"
if ($ver -match '(\d+)\.(\d+)\.(\d+)') { $v = [int]$Matches[1] * 10000 + [int]$Matches[2] * 100 + [int]$Matches[3] } else { $v = 0 }
if ($v -lt 1771) { Say "Codex CLI $ver is older than 0.177.1; stopping"; exit 4 }
Say "model $Model effort $Effort"
# Keep everything the job starts (codex, its Blender runs) below normal priority.
$watch = Start-Job -ScriptBlock {
  while ($true) {
    $all = Get-CimInstance Win32_Process
    $ids = New-Object System.Collections.Generic.HashSet[int]
    foreach ($r in ($all | Where-Object { $_.CommandLine -like '*codex*exec*' -or $_.Name -like 'blender*' })) { [void]$ids.Add([int]$r.ProcessId) }
    do { $n = $ids.Count; foreach ($p in $all) { if ($ids.Contains([int]$p.ParentProcessId)) { [void]$ids.Add([int]$p.ProcessId) } } } while ($ids.Count -ne $n)
    foreach ($id in $ids) { try { $pr = Get-Process -Id $id -ErrorAction Stop; if ($pr.PriorityClass -ne 'BelowNormal' -and $pr.PriorityClass -ne 'Idle') { $pr.PriorityClass = 'BelowNormal' } } catch {} }
    Start-Sleep 20
  }
}
$bash = "C:\Program Files\Git\bin\bash.exe"
$env:CODEX_MODEL = $Model; $env:CODEX_EFFORT = $Effort; $env:JOBS = "$Jobs"
# The same codex.exe, as a Git bash path.
$env:CODEX = "/" + $codex.Substring(0,1).ToLower() + ($codex.Substring(2) -replace "\\","/")
& $bash -lc ("/c/Users/thill/OneDrive/Documents/ChatGPT/Models/Rim3D_Codex/_astra/tools/run_astra.sh " + $Names) *>> "$RR\run.log"
$rc = $LASTEXITCODE
Stop-Job $watch; Remove-Job $watch -Force
Get-Content "$RR\run.log" -Tail 20
if (Test-Path "$RR\cost.txt") { Get-Content "$RR\cost.txt" | ForEach-Object { Say "cost $_" } }
Say "done exit $rc"
exit $rc
