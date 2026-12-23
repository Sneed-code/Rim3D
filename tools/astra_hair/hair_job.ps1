# Hair, one universal rule (thread q2dags, sneed 2026-12-15): one pcqueue job on sneed's PC.
#  1. Fresh clone C:\Dev\Rim3D-hair at the thread branch, with Content, Saved (grooms, bodies) and the non-Git plugins
#     copied in (real copies, never junctions).
#  2. One Codex Astra run (gpt-6.3-astra ONLY, medium effort) on tools/astra_hair/BRIEF.md in that clone; a run whose
#     header names any other model is stopped at once.
#  3. The diff + Astra's report to Rim3D_Codex\_hair\.
#  4. update.py --no-pull in the clone (compile + changed art steps: hair-grow, hair-grooms), then smoke tests hair and
#     feel; results and pictures to Rim3D_Codex\_hair\smoke\. The game folder C:\Dev\Rim3D is never touched.
#   powershell -ExecutionPolicy Bypass -File hair_job.ps1 [-Branch ...] [-SkipAstra] [-SkipBuild]
param([string]$Branch = "claude/project-thread-q2dags", [string]$Effort = "medium", [switch]$SkipAstra, [switch]$SkipBuild)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Main = "C:\Dev\Rim3D"
$Clone = "C:\Dev\Rim3D-hair"
$Out = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex\_hair"
New-Item -ItemType Directory -Force $Out, "$Out\smoke" | Out-Null
function Say($m) { "$(Get-Date -Format 'HH:mm:ss') $m" | Out-File -FilePath "$Out\progress.txt" -Append -Encoding utf8; Write-Host $m }
$Model = "gpt-6.3-astra"
Say "start branch=$Branch effort=$Effort"

# 1. Clone
if (-not (Test-Path "$Clone\.git")) {
  Say "cloning"
  git clone --quiet $Main $Clone
  git -C $Clone remote set-url origin https://github.com/Sneed-code/Rim3D.git
}
Set-Location $Clone
git fetch --quiet origin $Branch
git checkout --quiet --force -B astra-hair FETCH_HEAD   # with -SkipAstra: the reviewed branch, for the build and smoke only
$Base = (git rev-parse HEAD).Trim()
Say "clone at $Base"
foreach ($x in "astra_out/", "build/") {
  if (-not (Select-String -Path "$Clone\.git\info\exclude" -SimpleMatch -Pattern $x -Quiet)) { Add-Content "$Clone\.git\info\exclude" $x }
}
foreach ($p in "DLSS","ImGui","StreamlineCore","StreamlineDLSSG","StreamlineNGXCommon","StreamlineReflex") {
  if ((Test-Path "$Main\game\Plugins\$p") -and -not (Test-Path "$Clone\game\Plugins\$p")) {
    robocopy "$Main\game\Plugins\$p" "$Clone\game\Plugins\$p" /E /XD Intermediate /NFL /NDL /NJH /NJS /NP | Out-Null
  }
}
Say "copying Content and Saved (real copies, no junctions)"
robocopy "$Main\game\Content" "$Clone\game\Content" /E /XO /XJ /MT:4 /NFL /NDL /NJH /NJS /NP | Out-Null
foreach ($d in "MakeHuman","Grooms","MetaHumanHair","MetaHumanDump","ScanSkin","Models","Mocap","TitleArt") {
  if (Test-Path "$Main\game\Saved\$d") { robocopy "$Main\game\Saved\$d" "$Clone\game\Saved\$d" /E /XO /XJ /MT:4 /NFL /NDL /NJH /NJS /NP | Out-Null }
}
if (Test-Path "$Main\assets\raw") { robocopy "$Main\assets\raw" "$Clone\assets\raw" /E /XO /XJ /MT:4 /NFL /NDL /NJH /NJS /NP | Out-Null }
New-Item -ItemType Directory -Force "$Clone\game\Saved\ArtSteps", "$Clone\astra_out" | Out-Null
if (-not (Test-Path "$Clone\game\Saved\ArtSteps\stamps.json")) { Copy-Item "$Main\game\Saved\ArtSteps\stamps.json" "$Clone\game\Saved\ArtSteps\stamps.json" }
Say "copied"

# 2. Astra
if (-not $SkipAstra -and -not (Test-Path "$Out\hair.patch")) {
  $codex = Get-ChildItem "$env:LOCALAPPDATA\OpenAI\Codex\bin\*\codex.exe" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
  if (-not $codex) { Say "no Codex app CLI; stopping"; exit 4 }
  $ver = (& $codex --version 2>&1 | Out-String).Trim()
  if ($ver -match '(\d+)\.(\d+)\.(\d+)') { $v = [int]$Matches[1] * 10000 + [int]$Matches[2] * 100 + [int]$Matches[3] } else { $v = 0 }
  if ($v -lt 1771) { Say "Codex CLI $ver is older than 0.177.1; stopping"; exit 4 }
  $log = "$Out\codex.log"
  Remove-Item $log -ErrorAction SilentlyContinue
  $prompt = "Read tools/astra_hair/BRIEF.md in this repo and do the whole job it describes, start to finish, fully autonomously: nobody will answer questions. Commit your work on the current branch if git lets you (do not push), write astra_out/REPORT.md and the pictures, and do the self-critique pass before you finish."
  $line = "`"$codex`" exec --skip-git-repo-check --sandbox workspace-write -m $Model -c model_reasoning_effort=$Effort -C `"$Clone`" `"$prompt`" < NUL > `"$log`" 2>&1"
  Say "astra start ($ver)"
  $t0 = Get-Date
  $proc = Start-Process -FilePath cmd.exe -ArgumentList "/c", "`"$line`"" -WindowStyle Hidden -PassThru
  $hdr = ""
  for ($i = 0; $i -lt 120 -and -not $proc.HasExited; $i++) {
    if (Test-Path $log) { $hdr = (Select-String -Path $log -Pattern '^model:' -List | Select-Object -First 1).Line }
    if ($hdr) { break }
    Start-Sleep 1
  }
  if ("$hdr".Trim() -ne "model: $Model") {
    taskkill /F /T /PID $proc.Id | Out-Null
    Say "STOPPED: run header '$hdr' is not 'model: $Model'"
    exit 5
  }
  Say "astra running: $hdr"
  # Keep Astra's tools (Blender, compilers, Python) below normal priority while it runs.
  while (-not $proc.HasExited) {
    foreach ($p in Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^(blender|codex|python|cmake|cl|link|MSBuild|UnrealBuildTool|dotnet)' }) {
      try { if ($p.PriorityClass -ne 'BelowNormal' -and $p.PriorityClass -ne 'Idle') { $p.PriorityClass = 'BelowNormal' } } catch {}
    }
    Start-Sleep 15
  }
  Say ("astra ended after {0:N0} min" -f ((Get-Date) - $t0).TotalMinutes)
  git -C $Clone add -A 2>&1 | Out-Null
  git -C $Clone -c user.name="Astra (Codex)" -c user.email="astra@localhost" commit -q -m "Astra hair: uncommitted rest" 2>&1 | Out-Null
  git -C $Clone diff $Base HEAD > "$Out\hair.patch"
  git -C $Clone diff --stat $Base HEAD > "$Out\diffstat.txt"
  git -C $Clone log --oneline "$Base..HEAD" > "$Out\commits.txt"
  robocopy "$Clone\astra_out" "$Out\astra_out" /E /NFL /NDL /NJH /NJS /NP | Out-Null
  Say ("patch {0} lines, report {1}" -f (Get-Content "$Out\hair.patch").Count, (Test-Path "$Out\astra_out\REPORT.md"))
}

# 3. Build, regrow, smoke
if ($SkipBuild) { Say "done (build skipped)"; exit 0 }
$waited = 0
while ((Get-Process -Name UnrealEditor,Rim3D -ErrorAction SilentlyContinue) -and $waited -lt 120) {
  if ($waited % 10 -eq 0) { Say "Unreal or the game is open; waiting" }
  Start-Sleep -Seconds 60; $waited++
}
Say "update.py --no-pull (compile + changed art)"
python tools\update.py --no-pull *> "$Out\smoke\update.log"
$u = $LASTEXITCODE
Get-Content "$Out\smoke\update.log" -Tail 80 | Out-File "$Out\smoke\update_tail.txt"
Select-String -Path "$Out\smoke\update.log" -Pattern "error C|error LNK|warning C|: error|FAILED|Traceback" | Select-Object -First 80 | Out-File "$Out\smoke\update_errors.txt"
Say "update exit $u"
if ($u -ne 0) { Say "done (update failed)"; exit 1 }
$fail = 0
foreach ($t in "hair", "feel") {
  Say "smoke $t"
  $to = if ($t -eq "hair") { 900 } else { 400 }
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test $t -NoBuild -Force -TimeoutSeconds $to *> "$Out\smoke\smoke_$t.log"
  $rc = $LASTEXITCODE
  Say "smoke $t exit $rc"
  if ($rc -ne 0) { $fail++ }
  Copy-Item "$Clone\game\Saved\Smoke\$t.json" "$Out\smoke\$t.json" -Force -ErrorAction SilentlyContinue
  if (Test-Path "$Clone\game\Saved\Smoke\$t") { robocopy "$Clone\game\Saved\Smoke\$t" "$Out\smoke\$t" /E /NFL /NDL /NJH /NJS /NP | Out-Null }
}
Say "done ($fail smoke failures)"
exit $fail
