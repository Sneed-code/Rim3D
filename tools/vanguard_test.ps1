# Thread 7n3hom (the Vanguard warsuit, sneed 2026-12-15; this branch also carries the Goliath, #630): builds the PR branch
# in its own clone C:\Dev\Rim3D-7n3hom with the art steps (vanguard-copy, vanguard-art, vanguard-pilot-clips, and the
# Goliath's), runs the aircraft smoke (Goliath phases, then the Vanguard: climb in through the back, a string of hammer
# blows on a raider, broken with the pilot thrown out the back), pushes pictures and logs to claude/shots-7n3hom, and
# appends one result line to docs/status/7n3hom.md on the PR branch (that push runs CI and wakes the thread, which merges
# from the cloud and queues the game update). It never touches main or C:\Dev\Rim3D's checkout.
param([string]$Branch = "claude/project-thread-7n3hom")
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Clone = "C:\Dev\Rim3D-7n3hom"
$Main = "C:\Dev\Rim3D"
$Out = "C:\Dev\Rim3D\game\Saved\7n3hom"
New-Item -ItemType Directory -Force $Out | Out-Null
function Say($m) { "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m" | Tee-Object -FilePath "$Out\progress.txt" -Append }
Say "start"
$now = Get-Date
if ($now.Hour -ge 23 -or ($now.Hour -eq 22 -and $now.Minute -ge 30) -or $now.Hour -lt 9) { Say "outside PC hours; rerun from 9am"; exit 4 }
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
Select-String -Path "$Out\update.log" -Pattern "vanguard|Vanguard|goliath|Goliath|Pawn_|AnimalArt|GunArt|error C|error:" | ForEach-Object { $_.Line } | Select-Object -Last 160 | Out-File "$Out\art.txt"
$s = 1
if ($u -eq 0) {
  Say "smoke aircraft"
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test aircraft -NoBuild -Force -TimeoutSeconds 1500 *> "$Out\smoke.log"
  $s = $LASTEXITCODE
  Say "smoke exit $s"
}
$Shots = "$Out\shots"
Remove-Item $Shots -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $Shots | Out-Null
if (Test-Path "$Clone\game\Saved\Smoke\aircraft") { robocopy "$Clone\game\Saved\Smoke\aircraft" $Shots /E /NFL /NDL /NJH /NJS /NP | Out-Null }
Copy-Item "$Clone\game\Saved\Smoke\aircraft.json" $Shots -Force -ErrorAction SilentlyContinue
Copy-Item "$Out\update_tail.txt","$Out\progress.txt","$Out\art.txt" $Shots -Force -ErrorAction SilentlyContinue
if (Test-Path "$Out\smoke.log") { Get-Content "$Out\smoke.log" -Tail 250 | Out-File "$Shots\smoke_tail.txt" }
$fails = ""
if (Test-Path "$Out\smoke.log") { $fails = ((Select-String -Path "$Out\smoke.log" -Pattern "FAIL|aircraft_vanguard" | Select-Object -Last 8 | ForEach-Object { $_.Line.Trim() }) -join " | ") }
Push-Location $Shots
git init --quiet
git checkout --quiet -b shots
git add -A
git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "7n3hom shots"
git push --quiet --force https://github.com/Sneed-code/Rim3D.git shots:claude/shots-7n3hom
Say ("shots push exit " + $LASTEXITCODE)
Pop-Location
# Wake the thread: one result line on the PR branch (text only, from the branch's newest commit).
git fetch --quiet origin $Branch
git checkout --quiet --force -B note-7n3hom FETCH_HEAD
$verdict = if ($u -ne 0) { "UPDATE FAILED (exit $u)" } elseif ($s -ne 0) { "SMOKE FAILED (exit $s)" } else { "PASS" }
if ($fails.Length -gt 900) { $fails = $fails.Substring(0, 900) }
Add-Content -Path "$Clone\docs\status\7n3hom.md" -Value "- PC $(Get-Date -Format 'yyyy-MM-dd HH:mm'): test at $($Head.Substring(0, 8)): $verdict. Shots and logs: branch claude/shots-7n3hom. $fails"
git add docs/status/7n3hom.md
git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "Vanguard PC test: $verdict (PC note)"
git push --quiet origin HEAD:$Branch
Say ("note push exit " + $LASTEXITCODE)
Say "done"
exit $s
