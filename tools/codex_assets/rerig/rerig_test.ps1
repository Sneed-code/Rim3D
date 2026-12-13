# pcqueue job (thread cwecia, 2026-12-12): test the re-rigged mechs in their own clone, and only if the mechs smoke passes
# put them in the game. Lives in Rim3D_Codex\_rerig\tools on the PC (and tools/codex_assets/rerig in Git).
#  1. clone C:\Dev\Rim3D-cwecia at $Branch (main once the PR is merged), copy plugins/Content/Saved/raw like other tests
#  2. build, put the new GLBs in the clone's assets\raw\codex, re-import the machines (animal-art), run smoke "mechs"
#  3. push pictures + logs to claude/shots-cwecia
#  4. smoke passed: old GLBs backed up to _rerig\<Name>\old\, new GLBs copied to Rim3D_Codex\<Name>\, then
#     python tools\update.py in C:\Dev\Rim3D (on main) so sneed's game imports them. Failed: the game is left alone.
param([string]$Branch = "main", [string]$Names = "Mech_Juggernaut Mech_Legionary Mech_Centurion", [switch]$NoInstall)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Clone = "C:\Dev\Rim3D-cwecia"
$Main = "C:\Dev\Rim3D"
$Codex = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex"
$RR = "$Codex\_rerig"
$Out = "C:\Dev\Rim3D\game\Saved\cwecia"
New-Item -ItemType Directory -Force $Out | Out-Null
function Say($m) { "$(Get-Date -Format 'HH:mm:ss') $m" | Tee-Object -FilePath "$Out\progress.txt" -Append }
$List = $Names -split '\s+' | Where-Object { $_ }
Say "start $Branch [$($List -join ',')]"
foreach ($n in $List) { if (-not (Test-Path "$RR\$n\$n.glb")) { Say "missing $RR\$n\$n.glb"; exit 2 } }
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
python tools\update.py --no-pull --no-art *> "$Out\build.log"
$u = $LASTEXITCODE
Say "build exit $u"
if ($u -eq 0) {
  foreach ($n in $List) {
    New-Item -ItemType Directory -Force "$Clone\assets\raw\codex\$n" | Out-Null
    Copy-Item "$RR\$n\$n.glb" "$Clone\assets\raw\codex\$n\$n.glb" -Force
  }
  Say "new GLBs in the clone; importing"
  python tools\update.py --no-pull --no-build --force animal-art *> "$Out\import.log"
  $u = $LASTEXITCODE
  Say "import exit $u"
  Get-Content "$Out\import.log" -Tail 150 | Out-File "$Out\import_tail.txt"
}
$s = 1
if ($u -eq 0) {
  Say "smoke mechs"
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test mechs -NoBuild -Force -TimeoutSeconds 1200 *> "$Out\smoke.log"
  $s = $LASTEXITCODE
  Say "smoke exit $s"
}
$Shots = "$Out\shots"
Remove-Item $Shots -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $Shots | Out-Null
if (Test-Path "$Clone\game\Saved\Smoke\mechs") { robocopy "$Clone\game\Saved\Smoke\mechs" $Shots /E /NFL /NDL /NJH /NJS /NP | Out-Null }
Copy-Item "$Clone\game\Saved\Smoke\mechs.json" $Shots -Force -ErrorAction SilentlyContinue
Copy-Item "$Out\progress.txt","$Out\import_tail.txt" $Shots -Force -ErrorAction SilentlyContinue
if (Test-Path "$Out\build.log") { Get-Content "$Out\build.log" -Tail 80 | Out-File "$Shots\build_tail.txt" }
if (Test-Path "$Out\smoke.log") { Get-Content "$Out\smoke.log" -Tail 200 | Out-File "$Shots\smoke_tail.txt" }
$log = Get-ChildItem "$Clone\game\Saved\Logs\*.log" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($log) { Select-String -Path $log.FullName -Pattern "Smoke|Mech|Wreck|Error|error C" | Select-Object -Last 300 | ForEach-Object { $_.Line } | Out-File "$Shots\game_log.txt" }
Push-Location $Shots
git init --quiet
git checkout --quiet -b shots
git add -A
git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "cwecia shots"
git push --quiet --force https://github.com/Sneed-code/Rim3D.git shots:claude/shots-cwecia
Say ("push exit " + $LASTEXITCODE)
Pop-Location
if ($s -ne 0) { Say "smoke failed: the game's mechs are left as they were"; exit $s }
if ($NoInstall) { Say "passed; -NoInstall, done"; exit 0 }
# Into the game: Rim3D_Codex is where every update reads the machines from (art step codex-models).
foreach ($n in $List) {
  New-Item -ItemType Directory -Force "$RR\$n\old" | Out-Null
  if (-not (Test-Path "$RR\$n\old\$n.glb")) { Copy-Item "$Codex\$n\$n.glb" "$RR\$n\old\$n.glb" -Force }
  Copy-Item "$RR\$n\$n.glb" "$Codex\$n\$n.glb" -Force
  Say "installed $n"
}
Set-Location $Main
$br = (git rev-parse --abbrev-ref HEAD).Trim()
if ($br -ne "main") { Say "C:\Dev\Rim3D is on $br, not main: not updating"; exit 6 }
Say "updating C:\Dev\Rim3D"
python tools\update.py *> "$Out\update.log"
$g = $LASTEXITCODE
Get-Content "$Out\update.log" -Tail 60 | Out-File "$Out\update_tail.txt"
Say "update exit $g"
exit $g
