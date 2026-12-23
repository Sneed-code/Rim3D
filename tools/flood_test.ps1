# Thread jz42df (water flows and floods, sneed 2026-12-14): builds the PR branch in its own clone C:\Dev\Rim3D-jz42df,
# runs the flood smoke (pool and tank fill, tank bursts and floods, river bank dug through) and the water smoke, pushes
# pictures and logs to claude/shots-jz42df. If both smokes pass and GitHub's checks on the PR are green, it merges the
# PR into main (a merge commit pushed to main) and queues the game update in C:\Dev\Rim3D. Anything else leaves it open.
param([string]$Branch = "claude/project-thread-jz42df", [int]$Pr = 0)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Clone = "C:\Dev\Rim3D-jz42df"
$Main = "C:\Dev\Rim3D"
$Out = "C:\Dev\Rim3D\game\Saved\jz42df"
$Queue = "C:\Dev\Rim3D\game\Saved\PcQueue"
New-Item -ItemType Directory -Force $Out | Out-Null
function Say($m) { "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m" | Tee-Object -FilePath "$Out\progress.txt" -Append }
Say "start"
$now = Get-Date
if ($now.Hour -ge 23 -or ($now.Hour -eq 22 -and $now.Minute -ge 30) -or $now.Hour -lt 10) { Say "outside PC hours; rerun from 10am"; exit 4 }
if (-not (Test-Path "$Clone\.git")) {
  Say "cloning"
  git clone --quiet $Main $Clone
  git -C $Clone remote set-url origin https://github.com/Sneed-code/Rim3D.git
}
Set-Location $Clone
git fetch --quiet origin $Branch
git checkout --quiet --force FETCH_HEAD
$Head = (git rev-parse HEAD)
Say ("at " + $Head.Substring(0, 8))
foreach ($p in "DLSS","ImGui","StreamlineCore","StreamlineDLSSG","StreamlineNGXCommon","StreamlineReflex") {
  if (-not (Test-Path "$Clone\game\Plugins\$p")) { robocopy "$Main\game\Plugins\$p" "$Clone\game\Plugins\$p" /E /XD Intermediate /NFL /NDL /NJH /NJS /NP | Out-Null }
}
Say "copying Content (real copies, no junctions)"
robocopy "$Main\game\Content" "$Clone\game\Content" /E /XO /XJ /MT:4 /NFL /NDL /NJH /NJS /NP | Out-Null
foreach ($d in "MakeHuman","Grooms","MetaHumanHair","MetaHumanDump","ScanSkin","Models","Mocap","TitleArt") {
  if (Test-Path "$Main\game\Saved\$d") { robocopy "$Main\game\Saved\$d" "$Clone\game\Saved\$d" /E /XO /XJ /MT:4 /NFL /NDL /NJH /NJS /NP | Out-Null }
}
if (Test-Path "$Main\assets\raw") { robocopy "$Main\assets\raw" "$Clone\assets\raw" /E /XO /XJ /MT:4 /NFL /NDL /NJH /NJS /NP | Out-Null }
New-Item -ItemType Directory -Force "$Clone\game\Saved\ArtSteps" | Out-Null
Copy-Item "$Main\game\Saved\ArtSteps\stamps.json" "$Clone\game\Saved\ArtSteps\stamps.json" -Force
Say "copied"
$waited = 0
while ((Get-Process -Name UnrealEditor,Rim3D -ErrorAction SilentlyContinue) -and $waited -lt 120) {
  if ($waited % 10 -eq 0) { Say "Unreal or the game is open; waiting" }
  Start-Sleep -Seconds 60; $waited++
}
python tools\update.py --no-pull *> "$Out\update.log"
$u = $LASTEXITCODE
Say "update exit $u"
Get-Content "$Out\update.log" -Tail 200 | Out-File "$Out\update_tail.txt"
$s = 1
if ($u -eq 0) {
  Say "smoke flood"
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test flood -NoBuild -Force -TimeoutSeconds 1200 *> "$Out\smoke.log"
  $s = $LASTEXITCODE
  Say "smoke flood exit $s"
  if ($s -eq 0) {
    powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test water -NoBuild -Force -TimeoutSeconds 1200 *> "$Out\smoke_water.log"
    $s = $LASTEXITCODE
    Say "smoke water exit $s"
  }
}
$Shots = "$Out\shots"
Remove-Item $Shots -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $Shots | Out-Null
foreach ($t in "flood","water") {
  if (Test-Path "$Clone\game\Saved\Smoke\$t") { robocopy "$Clone\game\Saved\Smoke\$t" "$Shots\$t" /E /NFL /NDL /NJH /NJS /NP | Out-Null }
  Copy-Item "$Clone\game\Saved\Smoke\$t.json" $Shots -Force -ErrorAction SilentlyContinue
}
Copy-Item "$Out\update_tail.txt","$Out\progress.txt" $Shots -Force -ErrorAction SilentlyContinue
if (Test-Path "$Out\smoke_water.log") { Get-Content "$Out\smoke_water.log" -Tail 200 | Out-File "$Shots\smoke_water_tail.txt" }
if (Test-Path "$Out\smoke.log") { Get-Content "$Out\smoke.log" -Tail 200 | Out-File "$Shots\smoke_tail.txt" }
Push-Location $Shots
git init --quiet
git checkout --quiet -b shots
git add -A
git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "jz42df shots"
git push --quiet --force https://github.com/Sneed-code/Rim3D.git shots:claude/shots-jz42df
Say ("shots push exit " + $LASTEXITCODE)
Pop-Location
if ($s -ne 0 -or $Pr -le 0) { Say "not merging (smoke $s, PR $Pr)"; exit $s }
# Merge: only when the PR is open, still at the tested commit, and every GitHub check on it passed.
try {
  $h = @{ "User-Agent" = "rim3d-pcqueue" }
  $p = Invoke-RestMethod -Uri "https://api.github.com/repos/Sneed-code/Rim3D/pulls/$Pr" -Headers $h -TimeoutSec 30
  if ($p.merged) { Say "PR $Pr already merged" }
  elseif ($p.state -ne "open" -or $p.head.sha -ne $Head) { Say "PR $Pr is $($p.state) at $($p.head.sha); tested $Head; not merging"; exit 0 }
  else {
    $runs = Invoke-RestMethod -Uri "https://api.github.com/repos/Sneed-code/Rim3D/commits/$Head/check-runs?per_page=100" -Headers $h -TimeoutSec 30
    $bad = @($runs.check_runs | Where-Object { $_.status -ne "completed" -or ($_.conclusion -ne "success" -and $_.conclusion -ne "skipped" -and $_.conclusion -ne "neutral") })
    if ($runs.total_count -eq 0 -or $bad.Count -gt 0) { Say "CI not green ($($bad.Count) of $($runs.total_count) not passed); PR stays open"; exit 0 }
    git fetch --quiet origin main
    git checkout --quiet --force -B merge-jz42df FETCH_HEAD
    git -c user.name="Rim3D PC" -c user.email="noreply@example.com" merge --no-ff --quiet $Head -m "Merge pull request #$Pr from Sneed-code/$Branch (water flows and floods)"
    if ($LASTEXITCODE -ne 0) { git merge --abort; Say "merge conflict; PR stays open"; exit 0 }
    git push --quiet origin merge-jz42df:main
    if ($LASTEXITCODE -ne 0) { Say "push to main refused; PR stays open"; exit 0 }
    Say "merged PR $Pr into main"
  }
} catch { Say "GitHub not reachable: $_"; exit 0 }
# The game update from main, as its own queued job behind anything waiting.
$id = (Get-Date -Format 'yyyyMMdd-HHmmss') + "-jz42df-update"
$job = @{ id = $id; name = "jz42df-update-after-flood"; cwd = $Main; thread = "Make water flow and flood"; timeoutMin = 240; heavy = $true; anytime = $false;
  cmd = @("python", "tools\update.py") } | ConvertTo-Json
Set-Content -Path "$Queue\pending\$id.tmp" -Value $job -Encoding UTF8
Move-Item "$Queue\pending\$id.tmp" "$Queue\pending\$id.json"
Say "update queued as $id"
Say "done"
exit 0
