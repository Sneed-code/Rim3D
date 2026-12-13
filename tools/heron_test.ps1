# Thread 91538u (sneed 2026-12-13): the two Neon high remnant cluster buildings (MechShieldPylon, MechDefoliator) and the two
# Codex Astra 6.3 (high) machines (Helicopter_Heron, the new Vehicle_Buggy), tested in their own clone before they go in.
#  1. waits (up to 3 h) for the four models: Neon in Documents\Rimworld3D\neon_mech\<Name>, Astra in Rim3D_Codex\_astra\<Name>
#  2. clone C:\Dev\Rim3D-91538u at the PR branch, built with the main game's art copied in (no junctions)
#  3. the four GLBs staged in C:\Dev\Rim3D-91538u-models and prepped there (codex_prep.py, only these four), then imported
#     (codex-art) into the clone only; Rim3D_Codex and sneed's game are not touched
#  4. smokes aircraft (Heron crew, door gunner, wreck, buggy springs, the cluster buildings) and buildings
#  5. contact sheets, rig.json, READMEs, the Astra cost lines, smoke pictures and logs pushed to claude/shots-91538u
# Run as a pcqueue job. Exit 0 only when both smokes pass.
param([string]$Branch = "claude/project-thread-91538u", [int]$WaitMinutes = 180)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Clone = "C:\Dev\Rim3D-91538u"
$Stage = "C:\Dev\Rim3D-91538u-models"
$Main = "C:\Dev\Rim3D"
$Neon = "C:\Users\thill\OneDrive\Documents\Rimworld3D\neon_mech"
$Astra = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex\_astra"
$Out = "C:\Dev\Rim3D\game\Saved\91538u"
New-Item -ItemType Directory -Force $Out | Out-Null
function Say($m) { "$(Get-Date -Format 'HH:mm:ss') $m" | Tee-Object -FilePath "$Out\progress.txt" -Append }
$Models = [ordered]@{ "MechShieldPylon" = $Neon; "MechDefoliator" = $Neon; "Helicopter_Heron" = $Astra; "Vehicle_Buggy" = $Astra }
Say "start"
# 1. The models (a job still running writes its GLB before its contact sheet; a finished one has both).
$deadline = (Get-Date).AddMinutes($WaitMinutes)
while ($true) {
  $missing = @($Models.Keys | Where-Object { -not ((Test-Path "$($Models[$_])\$_\$_.glb") -and (Test-Path "$($Models[$_])\$_\contact_sheet.jpg")) })
  if ($missing.Count -eq 0) { break }
  if ((Get-Date) -gt $deadline) { Say ("still missing after $WaitMinutes min: " + ($missing -join ",") + "; going on without them") ; break }
  Start-Sleep 60
}
foreach ($n in $Models.Keys) { Say ("$n glb=" + (Test-Path "$($Models[$n])\$n\$n.glb") + " sheet=" + (Test-Path "$($Models[$n])\$n\contact_sheet.jpg")) }
if (Test-Path "$Astra\cost.txt") { Get-Content "$Astra\cost.txt" | ForEach-Object { Say "astra cost: $_" } }
# 2. The clone.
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
Say "Saved copied; building"
python tools\update.py --no-pull --no-art *> "$Out\build.log"
$b = $LASTEXITCODE
Say "build exit $b"
Get-Content "$Out\build.log" -Tail 120 | Out-File "$Out\build_tail.txt"
# 3. Prep and import the four, in the clone only.
$prepped = @()
foreach ($n in $Models.Keys) {
  if (Test-Path "$($Models[$n])\$n\$n.glb") {
    New-Item -ItemType Directory -Force "$Stage\$n" | Out-Null
    Copy-Item "$($Models[$n])\$n\$n.glb" "$Stage\$n\$n.glb" -Force
    $prepped += $n
  }
}
$blender = Get-ChildItem "C:\Program Files\Blender Foundation\*\blender.exe" -ErrorAction SilentlyContinue | Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
if ($b -eq 0 -and $prepped.Count -gt 0 -and $blender) {
  Say ("prep " + ($prepped -join ","))
  & $blender -b --factory-startup -P tools\codex_prep.py -- $Stage @prepped *> "$Out\prep.log"
  Say "prep exit $LASTEXITCODE"
  Select-String -Path "$Out\prep.log" -Pattern "CODEXPREP" | ForEach-Object { $_.Line } | Out-File "$Out\prep_lines.txt"
  python tools\update.py --no-pull --no-build --force codex-art *> "$Out\import.log"
  Say "import exit $LASTEXITCODE"
  Get-Content "$Out\import.log" -Tail 80 | Out-File "$Out\import_tail.txt"
}
foreach ($n in "MechShieldPylon","MechShieldPylon_Crown","MechDefoliator","MechDefoliator_Head","Helicopter_Heron","Helicopter_Heron_MainRotor","Helicopter_Heron_TailBoom","Vehicle_Buggy","Vehicle_Buggy_ArmLowerFL","Vehicle_Buggy_WheelFL") {
  Say ("$n uasset=" + (Test-Path "$Clone\game\Content\Rim3D\Generated\Buildings\$n\SM_$n.uasset"))
}
# 4. Smokes.
$s1 = 1
$s2 = 1
if ($b -eq 0) {
  Say "smoke aircraft"
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test aircraft -NoBuild -Force -TimeoutSeconds 1200 *> "$Out\smoke_aircraft.log"
  $s1 = $LASTEXITCODE
  Say "smoke aircraft exit $s1"
  Say "smoke buildings"
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test buildings -NoBuild -Force -TimeoutSeconds 900 *> "$Out\smoke_buildings.log"
  $s2 = $LASTEXITCODE
  Say "smoke buildings exit $s2"
}
# 5. Pictures, sheets and logs to claude/shots-91538u.
$Shots = "$Out\shots"
Remove-Item $Shots -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $Shots | Out-Null
foreach ($t in "aircraft","buildings") {
  if (Test-Path "$Clone\game\Saved\Smoke\$t") { robocopy "$Clone\game\Saved\Smoke\$t" "$Shots\$t" /E /NFL /NDL /NJH /NJS /NP | Out-Null }
  Copy-Item "$Clone\game\Saved\Smoke\$t.json" $Shots -Force -ErrorAction SilentlyContinue
  if (Test-Path "$Out\smoke_$t.log") { Get-Content "$Out\smoke_$t.log" -Tail 200 | Out-File "$Shots\smoke_${t}_tail.txt" }
}
Copy-Item "$Out\progress.txt","$Out\build_tail.txt","$Out\prep_lines.txt","$Out\import_tail.txt" $Shots -Force -ErrorAction SilentlyContinue
if (Test-Path "$Astra\cost.txt") { Copy-Item "$Astra\cost.txt" "$Shots\astra_cost.txt" -Force }
New-Item -ItemType Directory -Force "$Shots\sheets" | Out-Null
foreach ($n in $Models.Keys) {
  $dir = "$($Models[$n])\$n"
  foreach ($f in "contact_sheet.jpg","preview_anim.gif","preview_rider.png","preview_riders.png","preview_wreck.png","preview_suspension.png","preview_cabin.png","README.md","rig.json","neon_times.txt") {
    if (Test-Path "$dir\$f") { Copy-Item "$dir\$f" "$Shots\sheets\${n}_$f" -Force }
  }
  if (Test-Path "$Clone\assets\raw\codex\$n\${n}_info.json") { Copy-Item "$Clone\assets\raw\codex\$n\${n}_info.json" "$Shots\sheets\${n}_info.json" -Force }
  # The token lines from the Codex logs (sneed weighs the compute cost).
  if (Test-Path "$dir\codex.log") { Select-String -Path "$dir\codex.log" -Pattern "tokens used|^model:|reasoning effort" -Context 0,1 | ForEach-Object { $_.ToString() } | Out-File "$Shots\sheets\${n}_codex_tokens.txt" }
  if (Test-Path "$dir\neon.log") { Get-Content "$dir\neon.log" -Tail 40 | Out-File "$Shots\sheets\${n}_neon_tail.txt" }
}
Set-Location $Shots
git init --quiet
git checkout --quiet -b shots
git add -A
git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "91538u shots"
git push --quiet --force https://github.com/Sneed-code/Rim3D.git shots:claude/shots-91538u
Say ("push exit " + $LASTEXITCODE)
Say "done"
if ($b -ne 0) { exit 2 }
if ($s1 -ne 0 -or $s2 -ne 0) { exit 1 }
exit 0
