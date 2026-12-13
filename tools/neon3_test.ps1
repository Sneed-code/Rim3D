# Thread 25qlp6 (batch 23, sneed 2026-12-12): three Neon high models (MechCore, Autodoor, Cooler).
# 1. runs Neon (agy) on the three briefs unless their contact sheets exist, 2. copies the GLBs into Rim3D_Codex,
# 3. builds the PR branch in its own clone C:\Dev\Rim3D-25qlp6 with the art steps, 4. runs the buildings smoke,
# 5. pushes contact sheets, previews and logs to the branch claude/shots-25qlp6.
# Run as a pcqueue job (it waits for the queue's locks itself only through update.py).
param([string]$Branch = "claude/project-thread-25qlp6")
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Clone = "C:\Dev\Rim3D-25qlp6"
$Main = "C:\Dev\Rim3D"
$Codex = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex"
$Neon = "C:\Users\thill\OneDrive\Documents\Rimworld3D\neon_test"
$Out = "C:\Dev\Rim3D\game\Saved\25qlp6"
New-Item -ItemType Directory -Force $Out | Out-Null
function Say($m) { "$(Get-Date -Format 'HH:mm:ss') $m" | Tee-Object -FilePath "$Out\progress.txt" -Append }
Say "start"
$Names = "MechCore","Autodoor","Cooler"
# The clone first (Neon reads the briefs from it).
if (-not (Test-Path "$Clone\.git")) {
  Say "cloning"
  git clone --quiet $Main $Clone
  git -C $Clone remote set-url origin https://github.com/Sneed-code/Rim3D.git
}
Set-Location $Clone
git fetch --quiet origin $Branch
git checkout --quiet --force FETCH_HEAD
Say ("at " + (git rev-parse --short HEAD))
# 1. Neon, three at once.
$todo = @($Names | Where-Object { -not (Test-Path "$Neon\$_\contact_sheet.jpg") })
if ($todo.Count -gt 0) {
  $bash = "C:\Program Files\Git\bin\bash.exe"
  Say ("neon " + ($todo -join ","))
  $env:OUT = "/c/Users/thill/OneDrive/Documents/Rimworld3D/neon_test"; $env:MODEL = "gemini-4-neon-high"; $env:JOBS = "3"
  & $bash -lc ("cd /c/Dev/Rim3D-25qlp6 && tools/neon_assets/run_neon_assets.sh " + ($todo -join " ")) *> "$Out\neon.log"
  Say "neon exit $LASTEXITCODE"
}
foreach ($n in $Names) { Say ("$n sheet=" + (Test-Path "$Neon\$n\contact_sheet.jpg") + " glb=" + (Test-Path "$Neon\$n\$n.glb")) }
# 2. Neon GLBs into Rim3D_Codex (codex_prep reads <Rim3D_Codex>\<Name>\<Name>.glb).
foreach ($n in $Names) {
  if (Test-Path "$Neon\$n\$n.glb") {
    New-Item -ItemType Directory -Force "$Codex\$n" | Out-Null
    Copy-Item "$Neon\$n\$n.glb" "$Codex\$n\$n.glb" -Force
    foreach ($f in "contact_sheet.jpg","README.md","rig.json","preview_anim.gif") { if (Test-Path "$Neon\$n\$f") { Copy-Item "$Neon\$n\$f" "$Codex\$n\$f" -Force } }
    Say "copied $n"
  }
}
$now = Get-Date
if ($now.Hour -ge 23 -or ($now.Hour -eq 22 -and $now.Minute -ge 50)) { Say "too late for the build tonight (bedtime); rerun from 10am"; exit 4 }
# 3. The clone's art.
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
python tools\update.py --no-pull *> "$Out\update.log"
$u = $LASTEXITCODE
Say "update exit $u"
Get-Content "$Out\update.log" -Tail 150 | Out-File "$Out\update_tail.txt"
Select-String -Path "$Out\update.log" -Pattern "(MechCore|Autodoor|Cooler)" | ForEach-Object { $_.Line } | Out-File "$Out\prep_b23.txt"
foreach ($n in "MechCore","Autodoor","Cooler","Cooler_FanCold","Cooler_FanHot") {
  Say ("$n uasset=" + (Test-Path "$Clone\game\Content\Rim3D\Generated\Buildings\$n\SM_$n.uasset"))
}
Say ("Cooler anims=" + (Test-Path "$Clone\game\Content\Rim3D\Generated\PropAnims\Cooler.json"))
# 4. Smoke.
$s = 1
if ($u -eq 0) {
  Say "smoke"
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test buildings -NoBuild -Force -TimeoutSeconds 900 *> "$Out\smoke.log"
  $s = $LASTEXITCODE
  Say "smoke exit $s"
}
# 5. Pictures and logs to claude/shots-25qlp6.
$Shots = "$Out\shots"
Remove-Item $Shots -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $Shots | Out-Null
if (Test-Path "$Clone\game\Saved\Smoke\buildings") { robocopy "$Clone\game\Saved\Smoke\buildings" $Shots /E /NFL /NDL /NJH /NJS /NP | Out-Null }
Copy-Item "$Clone\game\Saved\Smoke\buildings.json" $Shots -Force -ErrorAction SilentlyContinue
Copy-Item "$Out\update_tail.txt","$Out\progress.txt","$Out\prep_b23.txt","$Out\neon.log" $Shots -Force -ErrorAction SilentlyContinue
if (Test-Path "$Out\smoke.log") { Get-Content "$Out\smoke.log" -Tail 200 | Out-File "$Shots\smoke_tail.txt" }
New-Item -ItemType Directory -Force "$Shots\sheets" | Out-Null
foreach ($n in $Names) {
  foreach ($f in "contact_sheet.jpg","preview_anim.gif","preview_top.png","preview_back.png","README.md","neon_times.txt") {
    if (Test-Path "$Neon\$n\$f") { Copy-Item "$Neon\$n\$f" "$Shots\sheets\${n}_$f" -Force }
  }
}
Set-Location $Shots
git init --quiet
git checkout --quiet -b shots
git add -A
git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "25qlp6 shots"
git push --quiet --force https://github.com/Sneed-code/Rim3D.git shots:claude/shots-25qlp6
Say ("push exit " + $LASTEXITCODE)
Say "done"
exit $s
