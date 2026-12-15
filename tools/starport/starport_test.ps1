# Thread pijurp (sneed 2026-12-15): the star port kit (Codex Astra 6.3, SP_*) and the vehicle workshop kit (#627, WS_*)
# tested in the shared test clone C:\Dev\Rim3D-rz7trz (real Content copy), then merged and installed when all is well.
#  1. the clone at the PR branch, compiled (update.py --no-pull --no-art)
#  2. every SP_/WS_ piece's GLB (Rim3D_Codex\_astra\<Kit>\pieces\<P>.glb) staged in C:\Dev\Rim3D-pijurp-models, prepped
#     there (codex_prep.py, only these), then stuff-textures, surface-materials and codex-art in the clone only
#  3. smokes starport (build, picture's angle, inside, a shuttle made on the pad, blasts), workshop and buildings
#  4. pictures and logs pushed to claude/shots-pijurp
#  5. when the build, the import and the starport + workshop smokes pass and GitHub's checks on the PR are green: the PR
#     merged into main (merge commit), the GLBs copied to Rim3D_Codex\<P>\<P>.glb (so sneed's update imports them),
#     the SP_ sound WAVs are already in the repo, and the game update queued. Anything else leaves the PR open.
# Logged in C:\Dev\Rim3D\game\Saved\pijurp\<Tag>\progress.txt. Run as a pcqueue job.
param([string]$Branch = "claude/project-thread-pijurp", [int]$Pr = 646, [string]$Tag = "t1")
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Clone = "C:\Dev\Rim3D-rz7trz"
$Stage = "C:\Dev\Rim3D-pijurp-models"
$Main = "C:\Dev\Rim3D"
$Codex = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex"
$Astra = "$Codex\_astra"
$Out = "C:\Dev\Rim3D\game\Saved\pijurp\$Tag"
$Queue = "C:\Dev\Rim3D\game\Saved\PcQueue"
New-Item -ItemType Directory -Force $Out | Out-Null
function Say($m) { "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m" | Tee-Object -FilePath "$Out\progress.txt" -Append }
Say "start"
$now = Get-Date
if ($now.Hour -ge 23 -or ($now.Hour -eq 22 -and $now.Minute -ge 30) -or $now.Hour -lt 9) { Say "outside PC hours; rerun from 9am"; exit 4 }
# 1. The clone.
Set-Location $Clone
if ((Get-Item "$Clone\game\Content" -ErrorAction SilentlyContinue).Attributes -band [IO.FileAttributes]::ReparsePoint) { Say "Content is a junction: stopping"; exit 5 }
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
# 2. The pieces, prepped and imported in the clone only.
$names = @()
foreach ($kit in @(Get-ChildItem "$Clone\tools\workshop\pieces\*.json") + @(Get-ChildItem "$Clone\tools\starport\pieces\*.json")) {
  $j = Get-Content $kit.FullName -Raw | ConvertFrom-Json
  $list = if ($j.pieces) { $j.pieces } else { $j }
  foreach ($p in $list) { $n = if ($p.name) { $p.name } else { "$p" }; if ($n -like "WS_*" -or $n -like "SP_*") { $names += $n } }
}
$names = @($names | Sort-Object -Unique)
$staged = @()
foreach ($n in $names) {
  $kitDir = if ($n -like "SP_*") { "SP_Kit" } else { "WS_*" }
  $glb = Get-ChildItem "$Astra\$kitDir\pieces\$n.glb" -ErrorAction SilentlyContinue | Select-Object -First 1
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
  Get-Content "$Out\import.log" -Tail 150 | Out-File "$Out\import_tail.txt"
}
$have = @($staged | Where-Object { Test-Path "$Clone\game\Content\Rim3D\Generated\Buildings\$_\SM_$_.uasset" })
Say ("imported meshes " + $have.Count + " of " + $staged.Count)
# 3. Smokes.
$res = @{}
if ($b -eq 0) {
  foreach ($t in @(@("starport", 1500), @("workshop", 1200), @("buildings", 900))) {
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
foreach ($t in "starport","workshop","buildings") {
  if (Test-Path "$Clone\game\Saved\Smoke\$t") { robocopy "$Clone\game\Saved\Smoke\$t" "$Shots\$t" /E /NFL /NDL /NJH /NJS /NP | Out-Null }
  Copy-Item "$Clone\game\Saved\Smoke\$t.json" $Shots -Force -ErrorAction SilentlyContinue
  if (Test-Path "$Out\smoke_$t.log") { Get-Content "$Out\smoke_$t.log" -Tail 300 | Out-File "$Shots\smoke_$($t)_tail.txt" }
}
Copy-Item "$Out\progress.txt","$Out\build_tail.txt","$Out\build_errors.txt","$Out\prep_lines.txt","$Out\import_tail.txt" $Shots -Force -ErrorAction SilentlyContinue
Push-Location $Shots
git init --quiet
git checkout --quiet -b shots
git add -A
git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "pijurp shots $Tag"
git push --quiet --force https://github.com/Sneed-code/Rim3D.git shots:claude/shots-pijurp
Say ("shots push exit " + $LASTEXITCODE)
Pop-Location
# 5. Merge, install and update only on a full pass.
$ok = ($b -eq 0 -and $imp -eq 0 -and $res["starport"] -eq 0 -and $res["workshop"] -eq 0 -and $have.Count -eq $staged.Count -and $staged.Count -eq $names.Count)
if (-not $ok) { Say "not merging (build $b, import $imp, starport $($res['starport']), workshop $($res['workshop']), meshes $($have.Count)/$($names.Count))"; exit 1 }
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
    git fetch --quiet https://github.com/Sneed-code/Rim3D.git main
    git checkout --quiet --force -B merge-pijurp FETCH_HEAD
    git -c user.name="Rim3D PC" -c user.email="noreply@example.com" merge --no-ff --quiet $Head -m "Merge pull request #$Pr from Sneed-code/$Branch (star port, flying machines research; lands #627 vehicle workshop)"
    if ($LASTEXITCODE -ne 0) { git merge --abort; Say "merge conflict; PR stays open"; exit 0 }
    git push --quiet https://github.com/Sneed-code/Rim3D.git merge-pijurp:main
    if ($LASTEXITCODE -ne 0) { Say "push to main refused; PR stays open"; exit 0 }
    Say "merged PR $Pr into main"
  }
} catch { Say "GitHub not reachable: $_"; exit 0 }
foreach ($n in $staged) {
  New-Item -ItemType Directory -Force "$Codex\$n" | Out-Null
  Copy-Item "$Stage\$n\$n.glb" "$Codex\$n\$n.glb" -Force
}
Say ("installed " + $staged.Count + " GLBs into Rim3D_Codex")
$id = (Get-Date -Format 'yyyyMMdd-HHmmss') + "-pijurp-update"
$job = @{ id = $id; name = "pijurp-update-after-$Pr"; cwd = $Main; thread = "Build the star port with Astra"; timeoutMin = 300; heavy = $true; anytime = $false;
  cmd = @("python", "tools\update.py") } | ConvertTo-Json
[IO.File]::WriteAllText("$Queue\pending\$id.tmp", $job)
Move-Item "$Queue\pending\$id.tmp" "$Queue\pending\$id.json"
Say "update queued as $id"
Say "done"
exit 0
