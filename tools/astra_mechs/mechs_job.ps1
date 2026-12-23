# Astra mech remake (thread vd8uyh, sneed 2026-12-15): Stable Audio raw takes + 11 Codex Astra 6.3 MEDIUM runs, 3 at a
# time, below-normal priority, then a one-line note on the PR branch so the thread wakes. Lives in
# Rim3D_Codex\_mechs\tools (copy of tools/astra_mechs + briefs\). gpt-6.3-astra ONLY, never fall back: stop instead.
param([string]$Names = "Mech_Juggernaut Mech_Disruptor Mech_Centurion Mech_Centroid Mech_Reaper Mech_Termite Mech_Dragoon Mech_Legionary Mech_Lancer Mech_Scorcher Mech_Militor", [int]$Jobs = 3)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$C = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex"
$M = "$C\_mechs"
$T = "$M\tools"
function Say($m) { [IO.File]::AppendAllText("$M\progress.txt", "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m`r`n") }
$Required = "gpt-6.3-astra"
$codex = Get-ChildItem "$env:LOCALAPPDATA\OpenAI\Codex\bin\*\codex.exe" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
if (-not $codex) { Say "no Codex app CLI; stopping"; exit 4 }
$ver = (& $codex --version 2>&1 | Out-String).Trim()
if ($ver -match '(\d+)\.(\d+)\.(\d+)') { $v = [int]$Matches[1] * 10000 + [int]$Matches[2] * 100 + [int]$Matches[3] } else { $v = 0 }
if ($v -lt 1771) { Say "Codex CLI $ver older than 0.177.1; stopping"; exit 4 }
Say "start $ver names=[$Names] jobs=$Jobs"
# 1. Machine folders: reference crops, the old model (GLB + wiring docs only), empty raw/.
foreach ($n in $Names.Split(" ")) {
  $d = "$M\$n"
  New-Item -ItemType Directory -Force "$d\src", "$d\raw" | Out-Null
  Copy-Item "$T\refs\$($n)_ref.png" "$d\ref.png" -Force
  Copy-Item "$T\refs\$($n)_scene.jpg" "$d\scene.jpg" -Force
  if (Test-Path "$C\$n") { Get-ChildItem "$C\$n" -File | Where-Object { $_.Extension -in ".glb", ".json", ".md", ".png", ".jpg" -and $_.Name -notlike "neon*" -and $_.Name -ne "BRIEF.md" -and $_.Length -lt 150MB } | Copy-Item -Destination "$d\src" -Force }
}
# 2. Stable Audio 3 Medium raw takes in the background (GPU, ~15 min); each folder gets DONE.txt when finished.
$py = "C:\pinokio\api\stable-audio-3-small.pinokio\app\env\Scripts\python.exe"
$env:HF_HUB_OFFLINE = "1"; $env:HF_HOME = "C:\pinokio\cache\HF_HOME"
$sa = Start-Process -FilePath $py -ArgumentList @("`"$T\gen_mechs.py`"", "`"$M`"") -WorkingDirectory $T -RedirectStandardOutput "$M\gen.log" -RedirectStandardError "$M\gen.err" -WindowStyle Hidden -PassThru
try { $sa.PriorityClass = "BelowNormal" } catch {}
Say "stable audio pid $($sa.Id)"
# 3. Astra runs (keep codex and its Blender runs below normal priority).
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
$env:CODEX_MODEL = $Required; $env:CODEX_EFFORT = "medium"; $env:JOBS = "$Jobs"
$env:CODEX = "/" + $codex.Substring(0,1).ToLower() + ($codex.Substring(2) -replace "\\","/")
& $bash -lc ("/c/Users/thill/OneDrive/Documents/ChatGPT/Models/Rim3D_Codex/_mechs/tools/run_mechs.sh " + $Names) *>> "$M\run.log"
$rc = $LASTEXITCODE
Stop-Job $watch; Remove-Job $watch -Force
$done = @(); $miss = @()
foreach ($n in $Names.Split(" ")) { if (Test-Path "$M\$n\contact_sheet.jpg") { $done += $n } else { $miss += $n } }
Say "astra done exit $rc; done: $($done -join ' '); missing: $($miss -join ' ')"
# 4. Wake the thread: one text line on the PR branch.
$G = "C:\Dev\Rim3D-vd8uyh-note"
if (Test-Path $G) { cmd /c rmdir /s /q $G }
git clone -q --depth 1 --branch claude/project-thread-vd8uyh https://github.com/Sneed-code/rim3d.git $G
if ($LASTEXITCODE -eq 0) {
  $cost = (Get-Content "$M\cost.txt" -ErrorAction SilentlyContinue) -join "; "
  Add-Content -Path "$G\docs\status\vd8uyh.md" -Value "`n- PC $(Get-Date -Format 'yyyy-MM-dd HH:mm'): Astra mech runs finished (exit $rc). Done: $($done -join ', '). Missing: $($miss -join ', '). Cost: $cost"
  git -C $G add docs/status/vd8uyh.md
  git -C $G -c user.name="sneed PC" -c user.email="noreply@anthropic.com" commit -q -m "Astra mech runs finished (PC note)"
  git -C $G push -q origin claude/project-thread-vd8uyh
  Say "note push exit $LASTEXITCODE"
}
exit $rc
