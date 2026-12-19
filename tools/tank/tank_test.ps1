# Thread yrxrmz (sneed 2026-12-15): the Bulwark main battle tank (Codex Astra 6.3 model + sounds) tested in the shared
# test clone C:\Dev\Rim3D-rz7trz (real Content copy), then merged and installed when all is well.
#  1. the clone at the PR branch, compiled (update.py --no-pull --no-art)
#  2. Astra's Tank_Bulwark.glb and its colour scheme maps staged as C:\Dev\Rim3D-yrxrmz-models\Vehicle_TankBulwark,
#     prepped there (codex_prep.py, only the tank), then codex-art in the clone only
#  3. smokes tank (parked, driving through a wall and trees, firing, smoke, damaged, wreck) and aircraft
#  4. pictures and logs pushed to claude/shots-yrxrmz
#  5. on a full pass, green GitHub checks and the star port PR (#646, which this branch is stacked on) already merged:
#     the PR merged into main (merge commit), the GLB and maps copied to Rim3D_Codex\Vehicle_TankBulwark (so sneed's
#     update imports them; the WAVs are in the repo) and the game update queued. If only the star port merge is
#     missing, a merge-only retry is queued behind it (at most 4 tries). Anything else leaves the PR open.
# Logged in C:\Dev\Rim3D\game\Saved\yrxrmz\<Tag>\progress.txt. Run as a pcqueue job.
param([string]$Branch = "claude/project-thread-yrxrmz", [int]$Pr = 648, [string]$Tag = "t1", [int]$Needs = 646,
      [switch]$MergeOnly, [string]$Tested = "", [int]$Try = 1)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Clone = "C:\Dev\Rim3D-rz7trz"
$Stage = "C:\Dev\Rim3D-yrxrmz-models"
$Main = "C:\Dev\Rim3D"
$Codex = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex"
$Src = "$Codex\_astra\Tank_Bulwark"
$Name = "Vehicle_TankBulwark"
$Out = "C:\Dev\Rim3D\game\Saved\yrxrmz\$Tag"
$Queue = "C:\Dev\Rim3D\game\Saved\PcQueue"
$Script = "C:\Dev\Rim3D\game\Saved\yrxrmz\tank_test.ps1"
New-Item -ItemType Directory -Force $Out | Out-Null
function Say($m) { "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m" | Tee-Object -FilePath "$Out\progress.txt" -Append }
function Enqueue($id, $name, $cmd, $timeout) {
  $job = @{ id = $id; name = $name; cwd = $Main; thread = "Add the main battle tank with Astra"; timeoutMin = $timeout; heavy = $true; anytime = $false; cmd = $cmd } | ConvertTo-Json
  [IO.File]::WriteAllText("$Queue\pending\$id.tmp", $job)
  Move-Item "$Queue\pending\$id.tmp" "$Queue\pending\$id.json"
}
Say ("start" + $(if ($MergeOnly) { " (merge-only try $Try)" } else { "" }))
$now = Get-Date
if (-not $MergeOnly -and ($now.Hour -ge 23 -or ($now.Hour -eq 22 -and $now.Minute -ge 30) -or $now.Hour -lt 9)) { Say "outside PC hours; rerun from 9am"; exit 4 }
Set-Location $Clone
if ((Get-Item "$Clone\game\Content" -ErrorAction SilentlyContinue).Attributes -band [IO.FileAttributes]::ReparsePoint) { Say "Content is a junction: stopping"; exit 5 }
if ($MergeOnly) {
  $Head = $Tested
} else {
  # 1. The clone.
  git fetch --quiet https://github.com/Sneed-code/Rim3D.git $Branch
  git checkout --quiet --force FETCH_HEAD
  $Head = (git rev-parse HEAD)
  Say ("at " + $Head.Substring(0, 8))
  $waited = 0
  while ((Get-Process -Name UnrealEditor,UnrealEditor-Cmd,Rim3D -ErrorAction SilentlyContinue) -and $waited -lt 120) {
    if ($waited % 10 -eq 0) { Say "Unreal or the game is open; waiting" }
    Start-Sleep -Seconds 60; $waited++
  }
  Say "building"
  python tools\update.py --no-pull --no-art *> "$Out\build.log"
  $b = $LASTEXITCODE
  Say "build exit $b"
  Get-Content "$Out\build.log" -Tail 150 | Out-File "$Out\build_tail.txt"
  Select-String -Path "$Out\build.log" -Pattern "error C|error :|warning C4" | Select-Object -First 80 | ForEach-Object { $_.Line } | Out-File "$Out\build_errors.txt"
  # 2. The model, prepped and imported in the clone only.
  $glb = Get-Item "$Src\Tank_Bulwark.glb" -ErrorAction SilentlyContinue
  $maps = @(Get-ChildItem "$Src\T_Tank_Bulwark_*.png" -ErrorAction SilentlyContinue)
  $imp = 1
  if (-not $glb) { Say "no Tank_Bulwark.glb in $Src" }
  else {
    New-Item -ItemType Directory -Force "$Stage\$Name" | Out-Null
    if (-not (Test-Path "$Stage\$Name\$Name.glb") -or (Get-Item "$Stage\$Name\$Name.glb").Length -ne $glb.Length) { Copy-Item $glb.FullName "$Stage\$Name\$Name.glb" -Force }
    foreach ($m in $maps) { Copy-Item $m.FullName "$Stage\$Name\" -Force }
    Say ("staged the GLB and " + $maps.Count + " maps")
  }
  $blender = "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe"
  if (-not (Test-Path $blender)) { $blender = Get-ChildItem "C:\Program Files\Blender Foundation\*\blender.exe" | Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName }
  if ($b -eq 0 -and $glb) {
    Say "prep"
    & $blender -b --factory-startup -P tools\codex_prep.py -- $Stage $Name *> "$Out\prep.log"
    Say "prep exit $LASTEXITCODE"
    Select-String -Path "$Out\prep.log" -Pattern "CODEXPREP|Error|Traceback" | ForEach-Object { $_.Line } | Out-File "$Out\prep_lines.txt"
    $fbx = @(Get-ChildItem "$Clone\assets\raw\codex\$Name\*_Game.fbx" -ErrorAction SilentlyContinue).Count
    $png = @(Get-ChildItem "$Clone\assets\raw\codex\$Name\T_Tank_Bulwark_*_BaseColor_*.png" -ErrorAction SilentlyContinue).Count
    Say "prepped $fbx part FBXs, $png scheme maps"
    python tools\update.py --no-pull --no-build --force codex-art *> "$Out\import.log"
    $imp = $LASTEXITCODE
    Say "import exit $imp"
    Get-Content "$Out\import.log" -Tail 150 | Out-File "$Out\import_tail.txt"
  }
  $gen = "$Clone\game\Content\Rim3D\Generated\Buildings\$Name"
  $meshes = @(Get-ChildItem "$gen\SM_$Name*.uasset" -Recurse -ErrorAction SilentlyContinue).Count
  $schemes = @(Get-ChildItem "$gen\T_Tank_Bulwark_*_BaseColor_*.uasset" -Recurse -ErrorAction SilentlyContinue).Count
  Say "imported $meshes meshes, $schemes scheme textures"
  # 3. Smokes.
  $res = @{}
  if ($b -eq 0) {
    foreach ($t in @(@("tank", 1500), @("aircraft", 1200))) {
      Say ("smoke " + $t[0])
      powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test $t[0] -NoBuild -Force -TimeoutSeconds $t[1] *> "$Out\smoke_$($t[0]).log"
      $res[$t[0]] = $LASTEXITCODE
      Say ("smoke " + $t[0] + " exit " + $res[$t[0]])
    }
  }
  # 4. Pictures and logs.
  $Shots = "$Out\shots"
  Remove-Item $Shots -Recurse -Force -ErrorAction SilentlyContinue
  New-Item -ItemType Directory -Force $Shots | Out-Null
  foreach ($t in "tank","aircraft") {
    if (Test-Path "$Clone\game\Saved\Smoke\$t") { robocopy "$Clone\game\Saved\Smoke\$t" "$Shots\$t" /E /NFL /NDL /NJH /NJS /NP | Out-Null }
    Copy-Item "$Clone\game\Saved\Smoke\$t.json" $Shots -Force -ErrorAction SilentlyContinue
    if (Test-Path "$Out\smoke_$t.log") { Get-Content "$Out\smoke_$t.log" -Tail 300 | Out-File "$Shots\smoke_$($t)_tail.txt" }
  }
  Copy-Item "$Out\progress.txt","$Out\build_tail.txt","$Out\build_errors.txt","$Out\prep_lines.txt","$Out\import_tail.txt" $Shots -Force -ErrorAction SilentlyContinue
  Push-Location $Shots
  git init --quiet
  git checkout --quiet -b shots
  git add -A
  git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "yrxrmz shots $Tag"
  git push --quiet --force https://github.com/Sneed-code/Rim3D.git shots:claude/shots-yrxrmz
  Say ("shots push exit " + $LASTEXITCODE)
  Pop-Location
  $ok = ($b -eq 0 -and $imp -eq 0 -and $res["tank"] -eq 0 -and $res["aircraft"] -eq 0 -and $meshes -gt 0 -and $schemes -ge 11)
  if (-not $ok) { Say "not merging (build $b, import $imp, tank $($res['tank']), aircraft $($res['aircraft']), meshes $meshes, schemes $schemes)"; exit 1 }
  Say "full pass"
}
# 5. Merge, install and update only on a full pass.
if ($Pr -le 0) { Say "no PR number given; not merging"; exit 0 }
try {
  $h = @{ "User-Agent" = "rim3d-pcqueue" }
  $p = Invoke-RestMethod -Uri "https://api.github.com/repos/Sneed-code/Rim3D/pulls/$Pr" -Headers $h -TimeoutSec 30
  if ($p.merged) { Say "PR $Pr already merged" }
  elseif ($p.state -ne "open" -or $p.head.sha -ne $Head) { Say "PR $Pr is $($p.state) at $($p.head.sha); tested $Head; not merging"; exit 0 }
  else {
    $runs = Invoke-RestMethod -Uri "https://api.github.com/repos/Sneed-code/Rim3D/commits/$Head/check-runs?per_page=100" -Headers $h -TimeoutSec 30
    $bad = @($runs.check_runs | Where-Object { $_.status -ne "completed" -or ($_.conclusion -ne "success" -and $_.conclusion -ne "skipped" -and $_.conclusion -ne "neutral") })
    if ($runs.total_count -eq 0 -or $bad.Count -gt 0) { Say "CI not green ($($bad.Count) of $($runs.total_count) not passed); PR stays open"; exit 0 }
    if ($Needs -gt 0) {
      $n = Invoke-RestMethod -Uri "https://api.github.com/repos/Sneed-code/Rim3D/pulls/$Needs" -Headers $h -TimeoutSec 30
      if (-not $n.merged) {
        if ($Try -ge 4) { Say "star port PR $Needs still not merged after $Try tries; PR stays open"; exit 0 }
        $id = (Get-Date -Format 'yyyyMMdd-HHmmss') + "-yrxrmz-merge" + ($Try + 1)
        Enqueue $id "yrxrmz-merge-retry" @("powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $Script, "-Pr", "$Pr", "-Tag", $Tag, "-MergeOnly", "-Tested", $Head, "-Try", "$($Try + 1)") 30
        Say "star port PR $Needs not merged yet; merge-only retry queued as $id"
        exit 0
      }
    }
    git fetch --quiet https://github.com/Sneed-code/Rim3D.git main
    git checkout --quiet --force -B merge-yrxrmz FETCH_HEAD
    git fetch --quiet https://github.com/Sneed-code/Rim3D.git $Branch
    git -c user.name="Rim3D PC" -c user.email="noreply@example.com" merge --no-ff --quiet $Head -m "Merge pull request #$Pr from Sneed-code/$Branch (Bulwark main battle tank)"
    if ($LASTEXITCODE -ne 0) { git merge --abort; Say "merge conflict; PR stays open"; exit 0 }
    git push --quiet https://github.com/Sneed-code/Rim3D.git merge-yrxrmz:main
    if ($LASTEXITCODE -ne 0) { Say "push to main refused; PR stays open"; exit 0 }
    Say "merged PR $Pr into main"
  }
} catch { Say "GitHub not reachable: $_"; exit 0 }
New-Item -ItemType Directory -Force "$Codex\$Name" | Out-Null
Copy-Item "$Src\Tank_Bulwark.glb" "$Codex\$Name\$Name.glb" -Force
Copy-Item "$Src\T_Tank_Bulwark_*.png" "$Codex\$Name\" -Force
Say "installed the tank GLB and maps into Rim3D_Codex\$Name"
$id = (Get-Date -Format 'yyyyMMdd-HHmmss') + "-yrxrmz-update"
Enqueue $id "yrxrmz-update-after-$Pr" @("python", "tools\update.py") 300
Say "update queued as $id"
Say "done"
exit 0
