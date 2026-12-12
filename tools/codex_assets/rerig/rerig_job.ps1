# pcqueue job: re-rig mechs with the Codex CLI (tools/codex_assets/rerig). Lives in Rim3D_Codex\_rerig\tools on the PC.
#   powershell -File rerig_job.ps1 -Names "Mech_Juggernaut Mech_Legionary Mech_Centurion" [-Model gpt-6.3-astra] [-Effort medium]
param([string]$Names = "", [string]$Model = "", [string]$Effort = "medium", [int]$Jobs = 3)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$RR = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex\_rerig"
$Tools = "$RR\tools"
function Say($m) { "$(Get-Date -Format 'HH:mm:ss') $m" | Tee-Object -FilePath "$RR\progress.txt" -Append }
$codex = (Get-Command codex.cmd -ErrorAction SilentlyContinue).Source
if (-not $codex) { $codex = "$env:APPDATA\npm\codex.cmd" }
Say "start names=[$Names] codex=$codex version=$(& $codex --version 2>&1)"
# The model id: the first candidate that answers.
if (-not $Model) {
  $probe = "$RR\_probe"; New-Item -ItemType Directory -Force $probe | Out-Null
  foreach ($m in "gpt-6.3-astra", "gpt-6.3", "astra-6.3", "gpt-6-astra") {
    $out = $null | & $codex exec --skip-git-repo-check --sandbox read-only -m $m -c 'model_reasoning_effort="medium"' -C $probe "Reply with the single word READY." 2>&1 | Out-String
    $ok = ($LASTEXITCODE -eq 0) -and ($out -match "READY")
    Say "probe $m exit=$LASTEXITCODE ok=$ok"
    Add-Content "$RR\probe.log" "=== $m`n$out"
    if ($ok) { $Model = $m; break }
  }
  if (-not $Model) { Say "no Astra model id answered; see probe.log"; exit 4 }
}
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
$env:ANIMAL_ART = "C:\Dev\Rim3D\assets\animal_art.json"
# npm's sh shim next to codex.cmd, for Git bash.
$env:CODEX = "/c/Users/thill/AppData/Roaming/npm/codex"
& $bash -lc ("/c/Users/thill/OneDrive/Documents/ChatGPT/Models/Rim3D_Codex/_rerig/tools/run_rerig.sh " + $Names) *>> "$RR\run.log"
$rc = $LASTEXITCODE
Stop-Job $watch; Remove-Job $watch -Force
Get-Content "$RR\run.log" -Tail 20
Say "done exit $rc"
exit $rc
