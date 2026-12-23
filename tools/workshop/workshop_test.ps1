# Thread 5dqnoh (sneed 2026-12-13): the vehicle workshop kit (Codex Astra 6.3 high, 45 pieces) tested in its own clone.
#  1. clone C:\Dev\Rim3D-5dqnoh at the PR branch, built with the main game's art copied in (real copies, no junctions)
#  2. every piece's GLB (Rim3D_Codex\_astra\WS_*\pieces\<P>.glb) staged in C:\Dev\Rim3D-5dqnoh-models and prepped there
#     (codex_prep.py, only these), the concrete floor texture fetched, then surface-materials + codex-art in the clone only
#  3. smokes workshop (build, inside, blast) and levels
#  4. pictures and logs pushed to claude/shots-5dqnoh
#  5. -Install (only when both smokes pass): each GLB copied to Rim3D_Codex\<P>\<P>.glb, so sneed's update picks them up
# Run as a pcqueue job. Exit 0 only when both smokes pass.
param([string]$Branch = "claude/project-thread-5dqnoh", [switch]$Install)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Clone = "C:\Dev\Rim3D-5dqnoh"
$Stage = "C:\Dev\Rim3D-5dqnoh-models"
$Main = "C:\Dev\Rim3D"
$Codex = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex"
$Astra = "$Codex\_astra"
$Out = "C:\Dev\Rim3D\game\Saved\5dqnoh"
New-Item -ItemType Directory -Force $Out | Out-Null
function Say($m) { "$(Get-Date -Format 'HH:mm:ss') $m" | Tee-Object -FilePath "$Out\progress.txt" -Append }
Say "start"
# 1. The clone.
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
foreach ($d in "MakeHuman","Grooms","MetaHumanHair","MetaHumanDump","ScanSkin","Models","Mocap","TitleArt","Breakable") {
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
# 2. The pieces, prepped and imported in the clone only.
$names = @()
foreach ($kit in Get-ChildItem "$Clone\tools\workshop\pieces\*.json") {
  $j = Get-Content $kit.FullName -Raw | ConvertFrom-Json
  $list = if ($j.pieces) { $j.pieces } else { $j }
  foreach ($p in $list) { $n = if ($p.name) { $p.name } else { "$p" }; if ($n -like "WS_*") { $names += $n } }
}
$names = @($names | Sort-Object -Unique)
$staged = @()
foreach ($n in $names) {
  $glb = Get-ChildItem "$Astra\WS_*\pieces\$n.glb" -ErrorAction SilentlyContinue | Select-Object -First 1
  if ($glb) {
    New-Item -ItemType Directory -Force "$Stage\$n" | Out-Null
    if (-not (Test-Path "$Stage\$n\$n.glb") -or (Get-Item "$Stage\$n\$n.glb").Length -ne $glb.Length) { Copy-Item $glb.FullName "$Stage\$n\$n.glb" -Force }
    $staged += $n
  } else { Say "no GLB for $n" }
}
Say ("staged " + $staged.Count + " of " + $names.Count)
$blender = "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe"
if (-not (Test-Path $blender)) { $blender = Get-ChildItem "C:\Program Files\Blender Foundation\*\blender.exe" | Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName }
$imp = 1
if ($b -eq 0 -and $staged.Count -gt 0) {
  Say "prep"
  & $blender -b --factory-startup -P tools\codex_prep.py -- $Stage @staged *> "$Out\prep.log"
  Say "prep exit $LASTEXITCODE"
  Select-String -Path "$Out\prep.log" -Pattern "CODEXPREP|Error|Traceback" | ForEach-Object { $_.Line } | Out-File "$Out\prep_lines.txt"
  python tools\update.py --no-pull --no-build --force stuff-textures surface-materials codex-art *> "$Out\import.log"
  $imp = $LASTEXITCODE
  Say "import exit $imp"
  Get-Content "$Out\import.log" -Tail 120 | Out-File "$Out\import_tail.txt"
}
$have = @($staged | Where-Object { Test-Path "$Clone\game\Content\Rim3D\Generated\Buildings\$_\SM_$_.uasset" })
Say ("imported meshes " + $have.Count + " of " + $staged.Count)
# 3. Smokes.
$s1 = 1
$s2 = 1
if ($b -eq 0) {
  Say "smoke workshop"
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test workshop -NoBuild -Force -TimeoutSeconds 1200 *> "$Out\smoke_workshop.log"
  $s1 = $LASTEXITCODE
  Say "smoke workshop exit $s1"
  Say "smoke levels"
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test levels -NoBuild -Force -TimeoutSeconds 900 *> "$Out\smoke_levels.log"
  $s2 = $LASTEXITCODE
  Say "smoke levels exit $s2"
}
# 4. Pictures and logs to claude/shots-5dqnoh.
$Shots = "$Out\shots"
Remove-Item $Shots -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $Shots | Out-Null
foreach ($t in "workshop","levels") {
  if (Test-Path "$Clone\game\Saved\Smoke\$t") { robocopy "$Clone\game\Saved\Smoke\$t" "$Shots\$t" /E /NFL /NDL /NJH /NJS /NP | Out-Null }
  Copy-Item "$Clone\game\Saved\Smoke\$t.json" $Shots -Force -ErrorAction SilentlyContinue
  if (Test-Path "$Out\smoke_$t.log") { Get-Content "$Out\smoke_$t.log" -Tail 200 | Out-File "$Shots\smoke_${t}_tail.txt" }
}
Copy-Item "$Out\progress.txt","$Out\build_tail.txt","$Out\prep_lines.txt","$Out\import_tail.txt" $Shots -Force -ErrorAction SilentlyContinue
Set-Location $Shots
git init --quiet
git checkout --quiet -b shots
git add -A
git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "5dqnoh shots"
git push --quiet --force https://github.com/Sneed-code/Rim3D.git shots:claude/shots-5dqnoh
Say "shots pushed"
# 5. Install into Rim3D_Codex only on a full pass.
$ok = ($b -eq 0 -and $imp -eq 0 -and $s1 -eq 0 -and $s2 -eq 0 -and $have.Count -eq $staged.Count)
if ($ok -and $Install) {
  foreach ($n in $staged) {
    New-Item -ItemType Directory -Force "$Codex\$n" | Out-Null
    Copy-Item "$Stage\$n\$n.glb" "$Codex\$n\$n.glb" -Force
  }
  Say ("installed " + $staged.Count + " GLBs into Rim3D_Codex")
}
Say ("done ok=" + $ok)
if ($ok) { exit 0 } else { exit 1 }
