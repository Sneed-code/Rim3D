<#
.SYNOPSIS
  Builds the Rim3D game at low priority, runs one smoke test, and reports the result.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\smoke.ps1 -Test load

.NOTES
  Tests: load, crowd, terrain, sim (see game/Source/Rim3D/SmokeTest.h).
  Output: game\Saved\Smoke\<test>.json and game\Saved\Smoke\<test>\*.png
  Exit code: 0 pass, 1 test failed, 2 build failed or PC busy, 3 crashed or timed out.
  Only run this while the PC is free: no game and no local AI tool (ComfyUI and the like).
#>
param(
    [Parameter(Mandatory = $true)][string]$Test,
    [switch]$NoBuild,
    [switch]$BuildOnly,                   # compile, but do not start the game
    [switch]$Visible,                     # show the game window (default: draw offscreen, no pop-up)
    [switch]$Force,                       # skip the "is the PC busy" check
    [switch]$Packaged,                    # run the packaged game from tools\package.ps1 instead of the editor (no build)
    [string]$PackageDir = "",            # where tools\package.ps1 put it (default: Rim3D-packaged next to the repo)
    [string]$Resolution = "1920x1080",
    [int]$Threads = 0,                    # cap for compiler jobs (0: as many as fit in free RAM, 6 GB each, 1 to 12)
    [int]$TimeoutSeconds = 300,           # the test fails itself after this long
    [string]$EngineDir = "C:\Program Files\Epic Games\UE_5.8",
    [string]$LookLabel = "",              # look test only: a word added to the Saved\Look folder's name (before, after)
    [string[]]$ExtraArgs = @(),          # more game arguments, e.g. "-ini:Engine:[SystemSettings]:Terrain.Textured=0" (a console variable from the first frame)
    # Through "powershell -File", an -ExtraArgs list arrives as separate words and only the first binds to it: the rest
    # land here and are game arguments too (a thread's test script failed on "-ini" and "-GunRangeOnly=bows", 2026-12-10).
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$MoreArgs = @()
)

$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"   # compilers and the game inherit this
$Repo = Split-Path -Parent $PSScriptRoot
$Project = Join-Path $Repo "game\Rim3D.uproject"
$SmokeDir = Join-Path $Repo "game\Saved\Smoke"
$Editor = Join-Path $EngineDir "Engine\Binaries\Win64\UnrealEditor.exe"
$BuildBat = Join-Path $EngineDir "Engine\Build\BatchFiles\Build.bat"

if (-not $PackageDir) { $PackageDir = Join-Path (Split-Path -Parent $Repo) "Rim3D-packaged" }
$GameExe = Join-Path $PackageDir "Windows\Rim3D.exe"
if ($Packaged) {
    # The packaged game keeps its Saved folder next to itself and reads the defs from the repo.
    if (-not (Test-Path $GameExe)) { Write-Host "Missing: $GameExe (run tools\package.ps1 first)"; exit 2 }
    $SmokeDir = Join-Path $PackageDir "Windows\Rim3D\Saved\Smoke"
    $NoBuild = $true
}

foreach ($path in @($Project, $Editor, $BuildBat)) {
    if (-not (Test-Path $path)) { Write-Host "Missing: $path"; exit 2 }
}

# --- Is the PC free? -------------------------------------------------------
if (-not $Force -and -not $BuildOnly) {
    $busy = @()
    if (Get-Process -Name "UnrealEditor", "UnrealEditor-Cmd" -ErrorAction SilentlyContinue) { $busy += "Unreal Editor is already running" }
    $smi = Get-Command nvidia-smi -ErrorAction SilentlyContinue
    if ($smi) {
        $gpu = (& nvidia-smi --query-gpu=memory.used,utilization.gpu --format=csv,noheader,nounits) -split ","
        $usedMb = [int]$gpu[0].Trim()
        $util = [int]$gpu[1].Trim()
        if ($usedMb -gt 3000 -or $util -gt 30) { $busy += "the graphics card is in use ($usedMb MB, $util% busy)" }
    }
    if ($busy.Count -gt 0) {
        Write-Host "PC looks busy: $($busy -join '; '). Close that, or rerun with -Force."
        exit 2
    }
}

# --- Build at low priority --------------------------------------------------
if (-not $NoBuild) {
    if ($Threads -le 0) {
        # Parallel cl.exe took 8-9 GB each and ran the PC out of RAM (2026-12-15): one job per 6 GB free, 4 GB kept.
        $freeGb = (Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1MB
        $Threads = [math]::Max(1, [math]::Min(12, [math]::Floor(($freeGb - 4) / 6)))
    }
    Write-Host "Building Rim3DEditor (below-normal priority, $Threads jobs)..."
    # One log per checkout, so two copies building at once don't fight over it; and a build that never ran
    # (the log couldn't be opened) keeps exit -1 instead of passing on a stale $LASTEXITCODE.
    $logTag = (Split-Path (Split-Path (Split-Path $Project -Parent) -Parent) -Leaf)
    $buildLog = Join-Path $env:TEMP "rim3d-build-$logTag.log"
    $global:LASTEXITCODE = -1
    & $BuildBat Rim3DEditor Win64 Development "-Project=$Project" "-MaxParallelActions=$Threads" -WaitMutex *> $buildLog
    $buildExit = $LASTEXITCODE
    if ($buildExit -ne 0) {
        Write-Host "Build failed (exit $buildExit). Last lines of $buildLog :"
        Get-Content $buildLog -Tail 25
        exit 2
    }
    Write-Host "Build ok."
    if ($BuildOnly) { exit 0 }
}

# --- Run the test -----------------------------------------------------------
Remove-Item (Join-Path $SmokeDir "$Test.json") -Force -ErrorAction SilentlyContinue
Remove-Item (Join-Path $SmokeDir $Test) -Recurse -Force -ErrorAction SilentlyContinue

$res = $Resolution -split "x"
$gameArgs = @(
    "`"$Project`"", "/Game/Levels/DefaultLevel", "-game", "-windowed", "-ResX=$($res[0])", "-ResY=$($res[1])",
    "-nosplash", "-nosound", "-unattended", "-SmokeTest=$Test", "-SmokeTimeout=$TimeoutSeconds",
    # An engine warning ("ensure") still goes in the log with its call stack, but no report is packed for Epic: that froze
    # the game for 30 to 80 s in the middle of a test when the PC was short of memory (PR 727, 2026-12-24).
    "-nocrashreports"
)
$exe = $Editor
if ($Packaged) {
    $exe = $GameExe
    $gameArgs = @("/Game/Levels/DefaultLevel", "-windowed", "-ResX=$($res[0])", "-ResY=$($res[1])", "-nosplash", "-nosound", "-unattended",
        "-SmokeTest=$Test", "-SmokeTimeout=$TimeoutSeconds", "-SimData=`"$(Join-Path $Repo 'data')`"")
}
if (-not $Visible) { $gameArgs += "-RenderOffScreen" }
# orders_world runs on the playtest's start (tools\play-rainforest.bat): the world, the rainforest colony, the moved origin.
if ($Test -eq "orders_world") { $gameArgs += @("-SimWorld", "-SimScenario=CrashlandedRainforest", "-SimOriginX=300000", "-Overseer") }
$gameArgs += $ExtraArgs
$gameArgs += $MoreArgs
Write-Host "Running smoke test '$Test' at $Resolution$(if ($Packaged) { ' (packaged build)' })..."
$game = Start-Process -FilePath $exe -ArgumentList $gameArgs -PassThru
try { $game.PriorityClass = "BelowNormal" } catch { }
if (-not $game.WaitForExit(($TimeoutSeconds + 120) * 1000)) {
    Write-Host "The game did not quit in time; stopping it."
    $game.Kill()
    $game.WaitForExit()
    $timedOut = $true
}

# --- Report -----------------------------------------------------------------
$jsonPath = Join-Path $SmokeDir "$Test.json"
if (-not (Test-Path $jsonPath)) {
    Write-Host "CRASH or no result: $jsonPath was not written (exit code $($game.ExitCode))."
    $log = if ($Packaged) { Join-Path $PackageDir "Windows\Rim3D\Saved\Logs\Rim3D.log" } else { Join-Path $Repo "game\Saved\Logs\Rim3D.log" }
    if (Test-Path $log) { Write-Host "Last log lines:"; Get-Content $log -Tail 20 }
    exit 3
}

$r = Get-Content $jsonPath -Raw | ConvertFrom-Json
Write-Host ""
Write-Host "Smoke test '$($r.test)': $($r.status.ToUpper())  ($([math]::Round($r.durationSeconds)) s, $($r.gpu), $($r.resolution))"
foreach ($p in $r.phases) {
    $shot = Join-Path $SmokeDir $p.screenshot
    $shotOk = if (Test-Path $shot) { "screenshot ok" } else { "NO SCREENSHOT" }
    "{0,-26} {1,6:N1} fps  game {2,5:N1} ms  render {3,5:N1} ms  gpu {4,5:N1} ms  {5}" -f $p.phase, $p.avgFps, $p.medianGameThreadMs, $p.medianRenderThreadMs, $p.medianGpuMs, $shotOk
    if (-not (Test-Path $shot)) { $missingShot = $true }
}
foreach ($n in $r.notes) { Write-Host "note: $n" }
foreach ($e in $r.errors) { Write-Host "ERROR: $e" }
Write-Host "Screenshots: $(Join-Path $SmokeDir $Test)"

# The look bench (L1): keep this run's shots under Saved\Look\<date> and lay them beside the last run's.
if ($Test -eq "look") {
    & (Join-Path $PSScriptRoot "look_sheet.ps1") -Shots (Join-Path $SmokeDir $Test) -LookDir (Join-Path (Split-Path -Parent $SmokeDir) "Look") -Label $LookLabel
}

if ($r.status -ne "pass" -or $missingShot) { exit 1 }
exit 0



