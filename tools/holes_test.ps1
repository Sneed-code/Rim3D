# Thread 8695qq (wall holes + realistic breaking, PR 634 which also lands #621): builds the PR branch in its test clone
# C:\Dev\Rim3D-rz7trz (real Content copy) with update.py (compile + art steps break-inside-textures and breakables), runs
# the smokes holes, breakage and buildings, pushes pictures and logs to claude/shots-8695qq. If the build, the breakables
# step and the holes smoke pass and GitHub's checks on the PR are green, it merges the PR into main (merge commit pushed
# to main), copies the made breakable assets into C:\Dev\Rim3D (so they aren't made again) and queues the game update.
# Anything else leaves the PR open. Everything is logged in C:\Dev\Rim3D\game\Saved\8695qq\<Tag>\progress.txt.
param([string]$Branch = "claude/project-thread-8695qq", [int]$Pr = 634, [string]$Tag = "t3")
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Clone = "C:\Dev\Rim3D-rz7trz"
$Main = "C:\Dev\Rim3D"
$Out = "C:\Dev\Rim3D\game\Saved\8695qq\$Tag"
$Queue = "C:\Dev\Rim3D\game\Saved\PcQueue"
New-Item -ItemType Directory -Force $Out | Out-Null
function Say($m) { "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m" | Tee-Object -FilePath "$Out\progress.txt" -Append }
Say "start"
$now = Get-Date
if ($now.Hour -ge 23 -or ($now.Hour -eq 22 -and $now.Minute -ge 30) -or $now.Hour -lt 10) { Say "outside PC hours; rerun from 10am"; exit 4 }
Set-Location $Clone
git fetch --quiet https://github.com/Sneed-code/Rim3D.git $Branch
git checkout --quiet --force FETCH_HEAD
$Head = (git rev-parse HEAD)
Say ("at " + $Head.Substring(0, 8))
if ((Get-Item "$Clone\game\Content" -ErrorAction SilentlyContinue).Attributes -band [IO.FileAttributes]::ReparsePoint) { Say "Content is a junction: stopping"; exit 5 }
$waited = 0
while ((Get-Process -Name UnrealEditor,Rim3D -ErrorAction SilentlyContinue) -and $waited -lt 120) {
  if ($waited % 10 -eq 0) { Say "Unreal or the game is open; waiting" }
  Start-Sleep -Seconds 60; $waited++
}
Say "update (build + art steps)"
python tools\update.py --no-pull *> "$Out\update.log"
Say "update exit $LASTEXITCODE"
Get-Content "$Out\update.log" -Tail 200 | Out-File "$Out\update_tail.txt"
Select-String -Path "$Out\update.log" -Pattern "error C|error :|BreakArt|breakable|fracture|FAILED|failed" | Select-Object -First 200 | ForEach-Object { $_.Line } | Out-File "$Out\break_lines.txt"
$log = Get-ChildItem "$Clone\game\Saved\ArtSteps\logs\breakables-*.log" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
if ($log) { Get-Content $log.FullName -Tail 120 | Out-File "$Out\breakables_tail.txt" }
$s = 1
$broke = Select-String -Path "$Out\update.log" -Pattern "breakables FAILED|break-inside-textures FAILED|Compile failed|BUILD FAILED" -Quiet
if (-not $broke) {
  foreach ($t in @(@("holes", 900), @("breakage", 2400), @("buildings", 900))) {
    Say ("smoke " + $t[0])
    powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test $t[0] -NoBuild -Force -TimeoutSeconds $t[1] *> "$Out\smoke_$($t[0]).log"
    $r = $LASTEXITCODE
    Say ("smoke " + $t[0] + " exit $r")
    if ($t[0] -eq "holes") { $s = $r }
  }
} else { Say "breakables or the build failed: no smokes" }
$Shots = "$Out\shots"
Remove-Item $Shots -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $Shots | Out-Null
foreach ($t in "holes","breakage","buildings") {
  if (Test-Path "$Clone\game\Saved\Smoke\$t") { robocopy "$Clone\game\Saved\Smoke\$t" "$Shots\$t" /E /NFL /NDL /NJH /NJS /NP | Out-Null }
  Copy-Item "$Clone\game\Saved\Smoke\$t.json" $Shots -Force -ErrorAction SilentlyContinue
  if (Test-Path "$Out\smoke_$t.log") { Get-Content "$Out\smoke_$t.log" -Tail 300 | Out-File "$Shots\smoke_$($t)_tail.txt" }
}
Copy-Item "$Out\update_tail.txt","$Out\progress.txt","$Out\break_lines.txt","$Out\breakables_tail.txt" $Shots -Force -ErrorAction SilentlyContinue
Push-Location $Shots
git init --quiet
git checkout --quiet -b shots
git add -A
git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "8695qq shots $Tag"
git push --quiet --force https://github.com/Sneed-code/Rim3D.git shots:claude/shots-8695qq
Say ("shots push exit " + $LASTEXITCODE)
Pop-Location
if ($s -ne 0 -or $broke) { Say "not merging (holes smoke $s)"; exit 1 }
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
    git checkout --quiet --force -B merge-8695qq FETCH_HEAD
    git -c user.name="Rim3D PC" -c user.email="noreply@example.com" merge --no-ff --quiet $Head -m "Merge pull request #$Pr from Sneed-code/$Branch (wall holes and realistic breaking, lands #621)"
    if ($LASTEXITCODE -ne 0) { git merge --abort; Say "merge conflict; PR stays open"; exit 0 }
    git push --quiet https://github.com/Sneed-code/Rim3D.git merge-8695qq:main
    if ($LASTEXITCODE -ne 0) { Say "push to main refused; PR stays open"; exit 0 }
    Say "merged PR $Pr into main"
  }
} catch { Say "GitHub not reachable: $_"; exit 0 }
# The made breakable assets and their hashes go to the game folder so its update doesn't fracture everything again.
foreach ($d in "game\Content\Rim3D\Generated\Breakable","game\Content\ThirdParty\BreakInside","game\Saved\Breakable") {
  if (Test-Path "$Clone\$d") { robocopy "$Clone\$d" "$Main\$d" /E /XJ /MT:4 /NFL /NDL /NJH /NJS /NP | Out-Null; Say "copied $d" }
}
$id = (Get-Date -Format 'yyyyMMdd-HHmmss') + "-8695qq-update"
$job = @{ id = $id; name = "8695qq-update-after-634"; cwd = $Main; thread = "Make buildings break into realistic holes and chunks"; timeoutMin = 300; heavy = $true; anytime = $false;
  cmd = @("python", "tools\update.py") } | ConvertTo-Json
Set-Content -Path "$Queue\pending\$id.tmp" -Value $job -Encoding UTF8
Move-Item "$Queue\pending\$id.tmp" "$Queue\pending\$id.json"
Say "update queued as $id"
Say "done"
exit 0
