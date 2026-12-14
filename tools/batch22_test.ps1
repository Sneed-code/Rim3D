# Thread qc995e (batch 22: rugs, wall decor, Poly Haven decor, skyhull/orbital parts, Neon lift engine + thruster).
# 1. waits for the Codex/Neon batch to finish, 2. copies the Neon GLBs into Rim3D_Codex, 3. builds the PR branch in
# its own clone C:\Dev\Rim3D-qc995e with the art steps, 4. runs the buildings smoke, 5. pushes pictures and logs to
# the branch claude/shots-qc995e.
param([string]$Branch = "claude/project-thread-qc995e")
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Clone = "C:\Dev\Rim3D-qc995e"
$Main = "C:\Dev\Rim3D"
$Codex = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex"
$Neon = "C:\Users\thill\OneDrive\Documents\Rimworld3D\neon_test"
$Out = "C:\Dev\Rim3D\game\Saved\qc995e"
New-Item -ItemType Directory -Force $Out | Out-Null
function Say($m) { "$(Get-Date -Format 'HH:mm:ss') $m" | Tee-Object -FilePath "$Out\progress.txt" -Append }
Say "start"
$CodexNames = "RugWoven","RugRound","RugRunner","RugLarge","WallTorchLamp","Curtains","PilotConsole","ChemfuelTankSmall","ChemfuelTankLarge","ThrusterSmall","VacBarrier","OxygenPump","LiftFieldExtender","SignalJammer","LiftAnchor","OrbitalScanner","LiftPanel","LiftCore","BlocksVoidstone","ChunkVoidstone"
$NeonNames = "LiftEngine","ThrusterLarge"
# 1. Wait (at most 5 h) while Codex or Neon still work on the batch.
$deadline = (Get-Date).AddHours(5)
while ((Get-Date) -lt $deadline) {
  $codexLeft = @($CodexNames | Where-Object { -not (Test-Path "$Codex\$_\contact_sheet.jpg") })
  $neonLeft = @($NeonNames | Where-Object { -not (Test-Path "$Neon\$_\contact_sheet.jpg") })
  $busy = Get-Process -Name codex,agy -ErrorAction SilentlyContinue
  if (($codexLeft.Count -eq 0 -and $neonLeft.Count -eq 0) -or -not $busy) { break }
  Say ("waiting for the batch: codex left " + ($codexLeft -join ",") + "; neon left " + ($neonLeft -join ","))
  Start-Sleep -Seconds 300
}
Say ("batch: codex missing " + (@($CodexNames | Where-Object { -not (Test-Path "$Codex\$_\$_.glb") }) -join ",") + "; neon missing " + (@($NeonNames | Where-Object { -not (Test-Path "$Neon\$_\$_.glb") }) -join ","))
# 2. Neon GLBs into Rim3D_Codex (codex_prep reads <Rim3D_Codex>\<Name>\<Name>.glb).
foreach ($n in $NeonNames) {
  if (Test-Path "$Neon\$n\$n.glb") {
    New-Item -ItemType Directory -Force "$Codex\$n" | Out-Null
    Copy-Item "$Neon\$n\$n.glb" "$Codex\$n\$n.glb" -Force
    foreach ($f in "contact_sheet.jpg","README.md","rig.json","preview_anim.gif") { if (Test-Path "$Neon\$n\$f") { Copy-Item "$Neon\$n\$f" "$Codex\$n\$f" -Force } }
    Say "copied $n"
  }
}
$now = Get-Date
if ($now.Hour -ge 23 -or ($now.Hour -eq 22 -and $now.Minute -ge 30)) { Say "too late for the build tonight (bedtime); rerun from 10am"; exit 4 }
# 3. The clone.
if (-not (Test-Path "$Clone\.git")) {
  Say "cloning"
  git clone --quiet $Main $Clone
  git -C $Clone remote set-url origin https://github.com/Sneed-code/Rim3D.git
}
Set-Location $Clone
git fetch --quiet origin $Branch
git checkout --quiet --force FETCH_HEAD
Say ("at " + (git rev-parse --short HEAD))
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
Say "Saved copied"
$waited = 0
while ((Get-Process -Name UnrealEditor,Rim3D -ErrorAction SilentlyContinue) -and $waited -lt 120) {
  if ($waited % 10 -eq 0) { Say "Unreal or the game is open; waiting" }
  Start-Sleep -Seconds 60; $waited++
}
python tools\update.py --no-pull *> "$Out\update.log"
$u = $LASTEXITCODE
Say "update exit $u"
Get-Content "$Out\update.log" -Tail 150 | Out-File "$Out\update_tail.txt"
Select-String -Path "$Out\update.log" -Pattern "CODEXPREP (RugWoven|RugRound|RugRunner|RugLarge|WallTorchLamp|Curtains|PilotConsole|Chemfuel|Thruster|VacBarrier|OxygenPump|Lift|SignalJammer|OrbitalScanner|BlocksVoidstone|ChunkVoidstone|Painting|Couch|Ottoman|Chandelier|CeilingLamp|WallLamp|GrandfatherClock|WallClock|WallMirror)" | ForEach-Object { $_.Line } | Out-File "$Out\prep_b22.txt"
# 3b. Measure the solid shapes of the freestanding new models into the clone's Solids.json (docs/design/solids.md).
$SolidNames = "Couch,Ottoman,GrandfatherClock,PilotConsole,ChemfuelTankSmall,ChemfuelTankLarge,ThrusterSmall,ThrusterLarge,LiftFieldExtender,SignalJammer,LiftAnchor,OrbitalScanner,LiftEngine"
if ($u -eq 0) {
  $Engine = $env:UE_ROOT; if (-not $Engine) { $Engine = "C:\Program Files\Epic Games\UE_5.8" }
  Say "measuring solids"
  & "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$Clone\game\Rim3D.uproject" -run=SolidShapes -unattended -nosplash -nullrhi -Collision -Force "-Only=$SolidNames" "-Out=$Clone\data\defs\Solids\Solids.json" *> "$Out\solids.log"
  Say "solids exit $LASTEXITCODE"
}
# 4. Smoke.
$s = 1
if ($u -eq 0) {
  Say "smoke"
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test buildings -NoBuild -Force -TimeoutSeconds 900 *> "$Out\smoke.log"
  $s = $LASTEXITCODE
  Say "smoke exit $s"
}
# 5. Pictures and logs to claude/shots-qc995e.
$Shots = "$Out\shots"
Remove-Item $Shots -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $Shots | Out-Null
if (Test-Path "$Clone\game\Saved\Smoke\buildings") { robocopy "$Clone\game\Saved\Smoke\buildings" $Shots /E /NFL /NDL /NJH /NJS /NP | Out-Null }
Copy-Item "$Clone\game\Saved\Smoke\buildings.json" $Shots -Force -ErrorAction SilentlyContinue
Copy-Item "$Clone\data\defs\Solids\Solids.json" $Shots -Force -ErrorAction SilentlyContinue
if (Test-Path "$Out\solids.log") { Get-Content "$Out\solids.log" -Tail 80 | Out-File "$Shots\solids_tail.txt" }
Copy-Item "$Out\update_tail.txt","$Out\progress.txt","$Out\prep_b22.txt" $Shots -Force -ErrorAction SilentlyContinue
if (Test-Path "$Out\smoke.log") { Get-Content "$Out\smoke.log" -Tail 200 | Out-File "$Shots\smoke_tail.txt" }
New-Item -ItemType Directory -Force "$Shots\sheets" | Out-Null
foreach ($n in $CodexNames + $NeonNames) { if (Test-Path "$Codex\$n\contact_sheet.jpg") { Copy-Item "$Codex\$n\contact_sheet.jpg" "$Shots\sheets\$n.jpg" -Force } }
Set-Location $Shots
git init --quiet
git checkout --quiet -b shots
git add -A
git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "qc995e shots"
git push --quiet --force https://github.com/Sneed-code/Rim3D.git shots:claude/shots-qc995e
Say ("push exit " + $LASTEXITCODE)
Say "done"
exit $s
