# PC test of the Astra combat motion pass (thread tob2st, sneed 2026-12-14), run as a pcqueue job.
# In the shared test clone C:\Dev\Rim3D-rz7trz (has Content): checks out the PR branch, compiles, remakes the melee clips
# from mocap (art step melee-clips: Blender + MakeHumanArt -Clips), then runs the smokes. Core smokes (melee, hurt,
# fights, motion, jump) must pass; duel recorder, gun range spray/holds and holsters are recorded for review. If the core
# passes and every GitHub check on the PR is green, merges the PR into main and queues the game update.
#   powershell -File pc_test.ps1 -Pr <n> [-Tag t1] [-NoMerge]
param([string]$Branch = "claude/project-thread-tob2st", [int]$Pr = 0, [string]$Tag = "t1", [switch]$NoMerge, [switch]$Report)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Clone = "C:\Dev\Rim3D-rz7trz"
$Main = "C:\Dev\Rim3D"
$Out = "C:\Dev\Rim3D\game\Saved\tob2st\$Tag"
$Queue = "C:\Dev\Rim3D\game\Saved\PcQueue"
$Engine = "C:\Program Files\Epic Games\UE_5.8"
New-Item -ItemType Directory -Force $Out | Out-Null
function Say($m) { "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m" | Tee-Object -FilePath "$Out\progress.txt" -Append }
Say "start $Branch PR $Pr"
# -Report: the outcome is written into the branch's status note and pushed to the PR branch (only that branch), so the
# PR's CI run tells the thread the test is done; the thread then merges from the cloud. Nothing here touches main.
function Report($outcome) {
  if (-not $Report) { return }
  $note = "docs\status\tob2st.md"
  if (-not (Test-Path $note)) { return }
  $lines = @("", "**PC test $Tag ($(Get-Date -Format 'yyyy-MM-dd HH:mm') at $($Head.Substring(0, 8))): $outcome**")
  if ($results.Count -gt 0) { $lines += ("Smokes: " + (($results.GetEnumerator() | ForEach-Object { "$($_.Key) $($_.Value)" }) -join ", ") + " (0 = pass).") }
  Add-Content -Path $note -Value $lines -Encoding UTF8
  git add $note
  git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "PC test ${Tag}: $outcome"
  git push --quiet origin "HEAD:$Branch"
  Say "reported to $Branch (push exit $LASTEXITCODE)"
}
$results = [ordered]@{}
$now = Get-Date
if ($now.Hour -ge 23 -or ($now.Hour -eq 22 -and $now.Minute -ge 30) -or $now.Hour -lt 10) { Say "outside PC hours; rerun from 10am"; exit 4 }
if (-not (Test-Path "$Clone\.git")) { Say "no clone $Clone"; exit 2 }
Set-Location $Clone
git remote set-url origin https://github.com/Sneed-code/Rim3D.git
git fetch --quiet origin $Branch
git checkout --quiet --force FETCH_HEAD
$Head = (git rev-parse HEAD)
Say ("at " + $Head.Substring(0, 8))
foreach ($p in "DLSS","ImGui","StreamlineCore","StreamlineDLSSG","StreamlineNGXCommon","StreamlineReflex") {
  if (-not (Test-Path "$Clone\game\Plugins\$p")) { robocopy "$Main\game\Plugins\$p" "$Clone\game\Plugins\$p" /E /XD Intermediate /NFL /NDL /NJH /NJS /NP | Out-Null }
}
# The mocap library the clip maker reads (not in Git).
robocopy "$Main\game\Saved\Mocap" "$Clone\game\Saved\Mocap" /E /XO /NFL /NDL /NJH /NJS /NP | Out-Null

Say "compiling"
powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test colony -BuildOnly -Force *> "$Out\build.log"
$b = $LASTEXITCODE
Get-Content "$Out\build.log" -Tail 150 | Out-File "$Out\build_tail.txt"
Say "compile exit $b"
if ($b -ne 0) { Say "compile failed; see build_tail.txt"; Report "compile FAILED"; exit 1 }

Say "melee clips (Blender)"
$blender = Get-ChildItem "C:\Program Files\Blender Foundation\Blender*\blender.exe" | Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
& $blender -b -t 4 -noaudio --python tools\makehuman\melee_clips.py -- game\Saved\Mocap\MixamoNew *> "$Out\melee_clips.log"
$bl = $LASTEXITCODE
Say "blender exit $bl"
$steps = Get-Content tools\art_steps.json -Raw | ConvertFrom-Json
$step = @($steps.steps | Where-Object { $_.name -eq "melee-clips" })[0]
$only = (@($step.run | Where-Object { $_.commandlet -eq "MakeHumanArt" })[0]).args
Say "importing clips: $($only -join ' ')"
& "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$Clone\game\Rim3D.uproject" -run=MakeHumanArt -unattended -nosplash @only *> "$Out\import.log"
$im = $LASTEXITCODE
Say "import exit $im"
$missing = @($step.makes | Where-Object { -not (Test-Path (Join-Path $Clone $_)) })
if ($bl -ne 0 -or $im -ne 0 -or $missing.Count -gt 0) { Say "clip art failed ($($missing.Count) missing: $($missing -join ', '))"; Report "melee clip art FAILED"; exit 1 }

function Smoke($name, $test, [string[]]$extra, [int]$timeout = 600) {
  Say "smoke $name"
  $sargs = @("-NoProfile","-ExecutionPolicy","Bypass","-File","tools\smoke.ps1","-Test",$test,"-NoBuild","-Force","-TimeoutSeconds",$timeout) + $extra
  & powershell @sargs *> "$Out\smoke_$name.log"
  $rc = $LASTEXITCODE
  $results[$name] = $rc
  if (Test-Path "game\Saved\Smoke\$test.json") { Copy-Item "game\Saved\Smoke\$test.json" "$Out\$name.json" -Force }
  if (Test-Path "game\Saved\Smoke\$test") { robocopy "game\Saved\Smoke\$test" "$Out\$name" /E /NFL /NDL /NJH /NJS /NP | Out-Null }
  Say "smoke $name exit $rc"
}
Smoke "melee" "melee" @()
Smoke "hurt" "hurt" @()
Smoke "fights" "fights" @()
Smoke "motion" "motion" @()
Smoke "jump" "jump" @()
Smoke "handson" "handson" @()
Smoke "duel_clips" "duel" @("-ExtraArgs","-DuelClips","-BENCHMARK","-FPS=30") 900
Smoke "duel_lunges" "duel" @("-ExtraArgs","-DuelLunges","-BENCHMARK","-FPS=30") 900
Smoke "spray" "gunrange" @("-ExtraArgs","-GunRangeScript","-GunRangeOnly=spray","-GunRangeMinutes=0.5") 900
Smoke "holds" "gunrange" @("-ExtraArgs","-GunRangeScript","-GunRangeOnly=holds") 1200
Smoke "holsters" "holsters" @()
$results | ConvertTo-Json | Out-File "$Out\results.json"
$core = @("melee","hurt","fights","motion","jump") | Where-Object { $results[$_] -ne 0 }
if ($core.Count -gt 0) { Say "core smokes failed: $($core -join ', '); not merging"; Report "core smokes FAILED ($($core -join ', '))"; exit 1 }
Say "core smokes passed"
Report "core smokes PASSED"
if ($NoMerge -or $Pr -le 0) { Say "not merging (NoMerge or no PR)"; exit 0 }
try {
  $h = @{ "User-Agent" = "rim3d-pcqueue" }
  for ($i = 0; $i -lt 45; $i++) {
    $p = Invoke-RestMethod -Uri "https://api.github.com/repos/Sneed-code/Rim3D/pulls/$Pr" -Headers $h -TimeoutSec 30
    if ($p.merged) { Say "PR $Pr already merged"; break }
    if ($p.state -ne "open" -or $p.head.sha -ne $Head) { Say "PR $Pr is $($p.state) at $($p.head.sha); tested $Head; not merging"; exit 0 }
    $runs = Invoke-RestMethod -Uri "https://api.github.com/repos/Sneed-code/Rim3D/commits/$Head/check-runs?per_page=100" -Headers $h -TimeoutSec 30
    $pending = @($runs.check_runs | Where-Object { $_.status -ne "completed" })
    $bad = @($runs.check_runs | Where-Object { $_.status -eq "completed" -and $_.conclusion -ne "success" -and $_.conclusion -ne "skipped" -and $_.conclusion -ne "neutral" })
    if ($bad.Count -gt 0) { Say "CI failed ($($bad.Count) checks); PR stays open"; exit 0 }
    if ($runs.total_count -gt 0 -and $pending.Count -eq 0) {
      git fetch --quiet origin main
      git checkout --quiet --force -B merge-tob2st FETCH_HEAD
      git -c user.name="Rim3D PC" -c user.email="noreply@example.com" merge --no-ff --quiet $Head -m "Merge pull request #$Pr from Sneed-code/$Branch (fluid combat motion by Astra)"
      if ($LASTEXITCODE -ne 0) { git merge --abort; Say "merge conflict; PR stays open"; exit 0 }
      git push --quiet origin merge-tob2st:main
      if ($LASTEXITCODE -ne 0) { Say "push to main refused; PR stays open"; exit 0 }
      Say "merged PR $Pr into main"
      break
    }
    if ($i -eq 44) { Say "CI still running after 90 minutes; PR stays open"; exit 0 }
    Start-Sleep -Seconds 120
  }
} catch { Say "GitHub not reachable: $_"; exit 0 }
$id = (Get-Date -Format 'yyyyMMdd-HHmmss') + "-tob2st-update"
$job = @{ id = $id; name = "tob2st-update-after-merge"; cwd = $Main; thread = "Make all melee combat fluid with Astra"; timeoutMin = 240; heavy = $true; anytime = $false;
  cmd = @("python", "tools\update.py") } | ConvertTo-Json
Set-Content -Path "$Queue\pending\$id.tmp" -Value $job -Encoding UTF8
Move-Item "$Queue\pending\$id.tmp" "$Queue\pending\$id.json"
Say "update queued as $id"
Say "done"
exit 0
