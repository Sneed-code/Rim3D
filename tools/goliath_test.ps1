# Thread wyk03c (the Goliath piloted mech, sneed 2026-12-13): builds the PR branch in its own clone C:\Dev\Rim3D-wyk03c
# with the art steps (goliath-copy, goliath-prep in Blender, goliath-art), runs the aircraft smoke (the Goliath phases
# climb in, walk and fire, break into wreck pieces), pushes pictures and logs to claude/shots-wyk03c. If the smoke
# passes and GitHub's checks on the PR are green, it merges the PR into main (a merge commit pushed to main) and queues
# the game update in C:\Dev\Rim3D (python tools\update.py from main). Anything else leaves the PR open.
param([string]$Branch = "claude/project-thread-wyk03c", [int]$Pr = 0)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Clone = "C:\Dev\Rim3D-wyk03c"
$Main = "C:\Dev\Rim3D"
$Out = "C:\Dev\Rim3D\game\Saved\wyk03c"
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
Select-String -Path "$Out\update.log" -Pattern "goliath|Mech_Goliath|AnimalArt|GunArt" | ForEach-Object { $_.Line } | Select-Object -Last 120 | Out-File "$Out\goliath_art.txt"
$s = 1
if ($u -eq 0) {
  Say "smoke aircraft"
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test aircraft -NoBuild -Force -TimeoutSeconds 1200 *> "$Out\smoke.log"
  $s = $LASTEXITCODE
  Say "smoke exit $s"
}
$Shots = "$Out\shots"
Remove-Item $Shots -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $Shots | Out-Null
if (Test-Path "$Clone\game\Saved\Smoke\aircraft") { robocopy "$Clone\game\Saved\Smoke\aircraft" $Shots /E /NFL /NDL /NJH /NJS /NP | Out-Null }
Copy-Item "$Clone\game\Saved\Smoke\aircraft.json" $Shots -Force -ErrorAction SilentlyContinue
Copy-Item "$Clone\assets\raw\codex\Mech_Goliath\Mech_Goliath_info.json" $Shots -Force -ErrorAction SilentlyContinue
Copy-Item "$Out\update_tail.txt","$Out\progress.txt","$Out\goliath_art.txt" $Shots -Force -ErrorAction SilentlyContinue
if (Test-Path "$Out\smoke.log") { Get-Content "$Out\smoke.log" -Tail 200 | Out-File "$Shots\smoke_tail.txt" }
Push-Location $Shots
git init --quiet
git checkout --quiet -b shots
git add -A
git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "wyk03c shots"
git push --quiet --force https://github.com/Sneed-code/Rim3D.git shots:claude/shots-wyk03c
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
    git checkout --quiet --force -B merge-wyk03c FETCH_HEAD
    git -c user.name="Rim3D PC" -c user.email="noreply@example.com" merge --no-ff --quiet $Head -m "Merge pull request #$Pr from Sneed-code/$Branch (the Goliath piloted mech)"
    if ($LASTEXITCODE -ne 0) { git merge --abort; Say "merge conflict; PR stays open"; exit 0 }
    git push --quiet origin merge-wyk03c:main
    if ($LASTEXITCODE -ne 0) { Say "push to main refused; PR stays open"; exit 0 }
    Say "merged PR $Pr into main"
  }
} catch { Say "GitHub not reachable: $_"; exit 0 }
# The game update from main, as its own queued job behind anything waiting.
$id = (Get-Date -Format 'yyyyMMdd-HHmmss') + "-wyk03c-update"
$job = @{ id = $id; name = "wyk03c-update-after-goliath"; cwd = $Main; thread = "Add the ridable Goliath mech"; timeoutMin = 240; heavy = $true; anytime = $false;
  cmd = @("python", "tools\update.py") } | ConvertTo-Json
Set-Content -Path "$Queue\pending\$id.tmp" -Value $job -Encoding UTF8
Move-Item "$Queue\pending\$id.tmp" "$Queue\pending\$id.json"
Say "update queued as $id"
Say "done"
exit 0
