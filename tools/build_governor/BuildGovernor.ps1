<#
  BuildGovernor.ps1 - gives build/compile jobs whatever CPU the rest of the PC is not using.

  Plain rules, no AI. Purely resource based: it does not care whether you are at the PC
  or which window is in front. Every 2 seconds it measures:
    - how much CPU everything that is NOT a build uses,
    - free RAM,
    - GPU load (cheap, every ~10 s while builds run),
    - new programs that are starting up (CPU or memory climbing fast).
  Then it sets the priority and CPU affinity of build processes
  (Unreal, MSVC, Blender, msbuild/cmake/ninja/node, and children of build scripts):

    cores    = as many as keep the whole PC near TargetTotalCpu (default 85%),
               fewer when free RAM drops toward ReserveRamMB, fewer while a program
               is starting up (extra headroom for its loading spike)
    priority = BelowNormal, or Idle when other programs are busy,
               so whatever you are using always wins the scheduler

  Load going up cuts build cores at the next poll (about 2 s). Load going down gives
  cores back gradually (a couple of cores per poll once the spike has faded).

  It only changes priority and affinity of processes that are already running.
  It never kills, pauses or starts anything.

  Off switch: create a file named "off" next to this script (off.cmd does that).
  The governor then puts managed processes back to how it found them and waits.
  Delete the file (on.cmd) to resume.
#>
param(
    [string]$Dir = $PSScriptRoot,
    [int]$MaxLoops = 0,          # testing: stop after this many polls (0 = run forever)
    [switch]$DryRun              # testing: decide and log, but change nothing
)

$ErrorActionPreference = 'Continue'
Set-StrictMode -Off

# ---------------------------------------------------------------- settings
$defaults = [ordered]@{
    PollSeconds          = 2
    ProcessScanSeconds   = 15      # full parent/child scan (CIM) at most this often
    TargetTotalCpu       = 85      # keep whole-PC CPU near this %
    MinBuildCores        = 1
    SmokeGameCores       = 6       # a merge test's game (UnrealEditor -SmokeTest=) never gets fewer: on 1 it ran at 20 fps and failed tests
    ReserveRamMB         = 4096    # free RAM at or below this: builds squeezed to MinBuildCores, Idle priority
    SoftRamMB            = 8192    # between Reserve and Soft: build cores scaled down linearly
    IdlePriorityOtherPct = 15      # non-build CPU above this % (or a launch / GPU busy): Idle instead of BelowNormal
    OtherDecay           = 0.80    # how fast a load spike is forgotten per poll (lower = faster ramp-up)
    MaxCoreStepUp        = 2       # cores given back per poll at most
    LaunchWindowSeconds  = 45      # a process this young counts as "starting up"
    LaunchCpuPct         = 6       # ...and it uses this % of the whole CPU (about 1 core) or more
    LaunchRamMB          = 500     # ...or its memory reached this size
    LaunchHeadroomPct    = 25      # extra CPU % kept free while something is starting up
    LaunchHoldSeconds    = 15      # keep that extra headroom this long after the last startup sign
    LaunchIgnore         = @('chrome','msedge','firefox','brave','opera','claude','Claude','node','git','conhost','powershell','pwsh','cmd',
                             'bash','sh','python','pythonw','py','wscript','cscript','nvidia-smi','WmiPrvSE','svchost','RuntimeBroker',
                             'SearchProtocolHost','SearchFilterHost','backgroundTaskHost','dllhost','taskhostw','smartscreen','consent','rg','wsl','wslhost')
    GpuBusyPct           = 70      # GPU above this %: adds GpuHeadroomPct (games are often CPU-bound on their render thread)
    GpuHeadroomPct       = 10
    VramReserveMB        = 1500    # free VRAM below this: Idle priority and builds capped at half the cores
    GpuPollSeconds       = 10
    BuildNames           = @('UnrealBuildTool','cl','link','lib','clang','clang-cl','clang++','lld-link','ld','ld.lld','rc','mt',
                             'UnrealEditor-Cmd','ShaderCompileWorker','UnrealPak','UnrealLightmass','UnrealInsights-Cmd',
                             'blender','msbuild','MSBuild','cmake','ninja','ctest','make','mingw32-make','gcc','g++','cc1','cc1plus',
                             'cargo','rustc','tsc','esbuild','javac','gradle','vctip','mspdbsrv','dotnet-build')
    # These count as build processes only when their command line matches BuildCmdPattern
    # or they descend from a build root.
    MaybeNames           = @('python','pythonw','py','dotnet','UnrealEditor','java','node','cmd','powershell','pwsh','bash','sh')
    BuildCmdPattern      = '(?i)update\.py|UnrealBuildTool|RunUAT|BuildCookRun|smoke\.ps1|package\.ps1|-run=|-nullrhi|-RenderOffScreen|\bbuild\b|compile|webpack|vite|rollup|next build'
    RootCmdPattern       = '(?i)update\.py|RunUAT|BuildCookRun|smoke\.ps1|package\.ps1|UnrealBuildTool'
    NeverTouch           = @('explorer','dwm','csrss','winlogon','System','Idle','svchost','conhost','claude','Claude','chrome','msedge','firefox','steam','vmmem','vmmemWSL','audiodg')
    LogMaxLines          = 400
}

$settingsFile = Join-Path $Dir 'settings.json'
$S = $defaults
if (Test-Path $settingsFile) {
    try {
        $user = Get-Content $settingsFile -Raw | ConvertFrom-Json
        foreach ($p in $user.PSObject.Properties) { $S[$p.Name] = $p.Value }
    } catch { }
}

$logFile  = Join-Path $Dir 'governor.log'
$offFile  = Join-Path $Dir 'off'
$stateFile = Join-Path $Dir 'status.txt'

function Write-Log([string]$msg) {
    $line = '{0:yyyy-MM-dd HH:mm:ss}  {1}' -f (Get-Date), $msg
    try {
        Add-Content -Path $logFile -Value $line -Encoding UTF8
        $script:logWrites++
        if ($script:logWrites % 50 -eq 0) {
            $all = Get-Content $logFile -Encoding UTF8
            if ($all.Count -gt $S.LogMaxLines) {
                $all | Select-Object -Last ([int]($S.LogMaxLines * 0.75)) | Set-Content $logFile -Encoding UTF8
            }
        }
    } catch { }
}
$script:logWrites = 0

# ---------------------------------------------------------------- single instance
$mutexName = if ($DryRun) { 'Global\BuildGovernorMutexDryRun' } else { 'Global\BuildGovernorMutex' }
$mutex = New-Object System.Threading.Mutex($false, $mutexName)
if (-not $mutex.WaitOne(0)) { exit 0 }

$logical  = [Environment]::ProcessorCount
$fullMask = [int64]([math]::Pow(2, $logical) - 1)
$myPid    = $PID

function Get-MaskForCores([int]$n) {
    # Use the highest-numbered logical cores for builds; games/OS mostly favour the low ones.
    $n = [math]::Max(1, [math]::Min($logical, $n))
    $m = [int64]0
    for ($i = $logical - $n; $i -lt $logical; $i++) { $m = $m -bor ([int64]1 -shl $i) }
    return $m
}

$cpuCounter = $null; $ramCounter = $null
try { $cpuCounter = New-Object System.Diagnostics.PerformanceCounter('Processor', '% Processor Time', '_Total'); [void]$cpuCounter.NextValue() } catch { }
try { $ramCounter = New-Object System.Diagnostics.PerformanceCounter('Memory', 'Available MBytes') } catch { }

$nvsmi = $null
foreach ($c in @("$env:SystemRoot\System32\nvidia-smi.exe", "$env:ProgramFiles\NVIDIA Corporation\NVSMI\nvidia-smi.exe")) {
    if (Test-Path $c) { $nvsmi = $c; break }
}
$gpuPct = 0; $vramFreeMB = 99999; $lastGpu = [datetime]::MinValue

function Update-Gpu {
    if (-not $nvsmi) { return }
    if (((Get-Date) - $script:lastGpu).TotalSeconds -lt $S.GpuPollSeconds) { return }
    $script:lastGpu = Get-Date
    try {
        $o = (& $nvsmi --query-gpu=utilization.gpu,memory.free --format=csv,noheader,nounits 2>$null | Select-Object -First 1) -split ','
        $script:gpuPct = [int]$o[0].Trim(); $script:vramFreeMB = [int]$o[1].Trim()
    } catch { $script:gpuPct = 0; $script:vramFreeMB = 99999 }
}

# ---------------------------------------------------------------- process bookkeeping
$buildSet  = @{}     # pid -> $true (decided build) / $false (decided not)
$origState = @{}     # pid -> @{Pri=..; Mask=..; Name=..}
$prevCpu   = @{}     # pid -> TotalProcessorTime ms
$lastScan  = [datetime]::MinValue
$needScan  = $true
$cimInfo   = @{}     # pid -> @{Parent=..; Cmd=..}

$buildNames = @{}; foreach ($n in $S.BuildNames) { $buildNames[$n.ToLower()] = $true }
$maybeNames = @{}; foreach ($n in $S.MaybeNames) { $maybeNames[$n.ToLower()] = $true }
$never      = @{}; foreach ($n in $S.NeverTouch) { $never[$n.ToLower()] = $true }

function Update-Cim {
    $script:cimInfo = @{}
    try {
        foreach ($w in Get-CimInstance Win32_Process -Property ProcessId, ParentProcessId, CommandLine, ExecutablePath -ErrorAction Stop) {
            $script:cimInfo[[int]$w.ProcessId] = @{ Parent = [int]$w.ParentProcessId; Cmd = [string]$w.CommandLine; Path = [string]$w.ExecutablePath }
        }
    } catch { }
    $script:lastScan = Get-Date
    $script:needScan = $false
}

function Test-UnderRoot([int]$id) {
    $seen = 0
    $cur = $id
    while ($seen -lt 12) {
        $info = $cimInfo[$cur]
        if (-not $info) { return $false }
        if ($cur -ne $id -and $info.Cmd -and $info.Cmd -match $S.RootCmdPattern) { return $true }
        if ($info.Parent -eq 0 -or $info.Parent -eq $cur) { return $false }
        $cur = $info.Parent; $seen++
    }
    return $false
}

function Test-IsMyAncestor([int]$id) {
    $cur = $myPid; $seen = 0
    while ($seen -lt 12) {
        if ($cur -eq $id) { return $true }
        $info = $cimInfo[$cur]; if (-not $info) { return $false }
        $cur = $info.Parent; $seen++
    }
    return $false
}

function Test-IsBuild($p) {
    $n = $p.ProcessName.ToLower()
    if ($p.Id -eq $myPid -or $never[$n]) { return $false }
    $info = $cimInfo[$p.Id]
    if ($buildNames[$n]) {
        if ($n -eq 'node' -and $info -and $info.Path -match '(?i)\\(Claude|AnthropicClaude)\\') { return $false }
        return $true
    }
    if (-not $info) { return $null }          # unknown yet: decide after next scan
    if (Test-IsMyAncestor $p.Id) { return $false }
    if ($maybeNames[$n] -and $info.Cmd -match $S.BuildCmdPattern) {
        # interactive Unreal editor is the user's, not a build
        if ($n -eq 'unrealeditor' -and $info.Cmd -notmatch '(?i)-run=|-nullrhi|-RenderOffScreen|-unattended') { return $false }
        return $true
    }
    if (Test-UnderRoot $p.Id) { return $true }
    return $false
}

function Set-ProcState($p, $pri, [int64]$mask) {
    $changed = $false
    if ($DryRun) { return $false }
    try {
        if ($p.PriorityClass -ne $pri) { $p.PriorityClass = $pri; $changed = $true }
    } catch { }
    try {
        if ([int64]$p.ProcessorAffinity -ne $mask) { $p.ProcessorAffinity = [IntPtr]$mask; $changed = $true }
    } catch { }
    return $changed
}


# ---------------------------------------------------------------- main loop
$launchIgnore = @{}; foreach ($n in $S.LaunchIgnore) { $launchIgnore[$n.ToLower()] = $true }
$seen      = @{}     # pid -> $true once seen (startup detection only looks at processes born after the governor started)
$young     = @{}     # pid -> first-seen time, for processes that started while the governor ran
$youngCpu  = @{}     # pid -> TotalProcessorTime ms at last poll
$loops = 0; $cores = $logical; $pri = 'BelowNormal'
$othersHeld = 0.0; $holdUntil = [datetime]::MinValue; $launchName = ''
$wasOff = $false; $first = $true
$lastLogged = ''
Write-Log "started (pid $myPid, $logical logical cores, resource based: target $($S.TargetTotalCpu)% CPU, keep $($S.ReserveRamMB) MB RAM free)"

while ($true) {
    $t0 = Get-Date

    # ----- off switch
    if (Test-Path $offFile) {
        if (-not $wasOff) {
            $n = 0
            foreach ($id in @($origState.Keys)) {
                $p = Get-Process -Id $id -ErrorAction SilentlyContinue
                if ($p) { if (Set-ProcState $p $origState[$id].Pri $fullMask) { $n++ } }
            }
            Write-Log "switched OFF: put $n processes back (original priority, all cores)"
            $origState = @{}; $buildSet = @{}; $lastLogged = ''
            $wasOff = $true
            Set-Content $stateFile "OFF since $(Get-Date -f 'yyyy-MM-dd HH:mm')" -Encoding UTF8
        }
        Start-Sleep -Seconds 5
        continue
    }
    if ($wasOff) { Write-Log 'switched ON'; $wasOff = $false; $needScan = $true }

    # ----- gather processes
    $procs = Get-Process
    $alive = @{}
    foreach ($p in $procs) { $alive[$p.Id] = $p }
    foreach ($id in @($buildSet.Keys)) { if (-not $alive.ContainsKey($id)) { $buildSet.Remove($id); $origState.Remove($id); $prevCpu.Remove($id) } }
    foreach ($id in @($seen.Keys))     { if (-not $alive.ContainsKey($id)) { $seen.Remove($id); $young.Remove($id); $youngCpu.Remove($id) } }

    $unknown = $false
    foreach ($p in $procs) {
        if (-not $seen.ContainsKey($p.Id)) {
            $seen[$p.Id] = $true
            if (-not $first) { $young[$p.Id] = $t0 }
        }
        if (-not $buildSet.ContainsKey($p.Id) -and $maybeNames[$p.ProcessName.ToLower()] -and -not $cimInfo.ContainsKey($p.Id)) { $unknown = $true }
    }
    $first = $false
    $sinceScan = ((Get-Date) - $lastScan).TotalSeconds
    if ($needScan -or ($unknown -and $sinceScan -ge $S.PollSeconds) -or $sinceScan -ge $S.ProcessScanSeconds) { Update-Cim }

    $interval = [math]::Max(0.5, $S.PollSeconds) * 1000.0
    if ($lastLoop) { $interval = [math]::Max(500, ($t0 - $lastLoop).TotalMilliseconds) }
    $script:lastLoop = $t0

    $builds = New-Object System.Collections.ArrayList
    $buildCpuMs = 0.0
    foreach ($p in $procs) {
        $id = $p.Id
        if (-not $buildSet.ContainsKey($id)) {
            $r = Test-IsBuild $p
            if ($r -ne $null) { $buildSet[$id] = $r }
        }
        if ($buildSet[$id] -ne $true) { continue }
        $ms = $null
        try { $ms = $p.TotalProcessorTime.TotalMilliseconds } catch { }
        if ($ms -ne $null) {
            if ($prevCpu.ContainsKey($id)) { $buildCpuMs += [math]::Max(0, $ms - $prevCpu[$id]) }
            $prevCpu[$id] = $ms
        }
        [void]$builds.Add($p)
        if (-not $origState.ContainsKey($id)) {
            $pri0 = 'Normal'; try { $pri0 = $p.PriorityClass } catch { }
            $origState[$id] = @{ Pri = $pri0; Name = $p.ProcessName }
        }
    }

    # ----- startup detection: a young, non-build process climbing in CPU or memory
    $launchNow = ''
    foreach ($id in @($young.Keys)) {
        if (($t0 - $young[$id]).TotalSeconds -gt $S.LaunchWindowSeconds) { $young.Remove($id); $youngCpu.Remove($id); continue }
        if ($buildSet[$id] -eq $true) { continue }
        $p = $alive[$id]
        if ($launchIgnore[$p.ProcessName.ToLower()]) { continue }
        $ms = $null; try { $ms = $p.TotalProcessorTime.TotalMilliseconds } catch { }
        $pct = 0.0
        if ($ms -ne $null) {
            if ($youngCpu.ContainsKey($id)) { $pct = 100.0 * [math]::Max(0, $ms - $youngCpu[$id]) / ($interval * $logical) }
            $youngCpu[$id] = $ms
        }
        $ws = 0; try { $ws = $p.WorkingSet64 } catch { }
        if ($pct -ge $S.LaunchCpuPct -or $ws -ge ($S.LaunchRamMB * 1MB)) { $launchNow = $p.ProcessName; break }
    }
    if ($launchNow) {
        if ($t0 -gt $holdUntil) { $launchName = $launchNow }
        $holdUntil = $t0.AddSeconds($S.LaunchHoldSeconds)
    }
    $launching = $t0 -lt $holdUntil

    # ----- measurements
    $total = 0.0; if ($cpuCounter) { try { $total = $cpuCounter.NextValue() } catch { } }
    $buildPct = [math]::Min(100, 100.0 * $buildCpuMs / ($interval * $logical))
    $others   = [math]::Max(0, $total - $buildPct)
    # rise at once, fade slowly: cores drop on the next poll, come back over several
    $othersHeld = [math]::Max($others, $othersHeld * $S.OtherDecay)
    $freeMB = 99999; if ($ramCounter) { try { $freeMB = [int]$ramCounter.NextValue() } catch { } }
    if ($builds.Count -gt 0) { Update-Gpu }

    # ----- decide
    $headroom = 0; $why = @()
    if ($launching) { $headroom += $S.LaunchHeadroomPct; $why += "starting: $launchName" }
    $gpuBusy = $builds.Count -gt 0 -and $gpuPct -ge $S.GpuBusyPct
    if ($gpuBusy) { $headroom += $S.GpuHeadroomPct; $why += "GPU $gpuPct%" }
    $budget = $S.TargetTotalCpu - $othersHeld - $headroom
    $want = [int][math]::Floor($logical * $budget / 100.0)

    $ramLow = $freeMB -le $S.ReserveRamMB
    if ($ramLow) { $want = $S.MinBuildCores; $why += "free RAM $freeMB MB" }
    elseif ($freeMB -lt $S.SoftRamMB) {
        $f = ($freeMB - $S.ReserveRamMB) / [double]($S.SoftRamMB - $S.ReserveRamMB)
        $want = [math]::Min($want, [int][math]::Floor($logical * $f))
        $why += "free RAM $freeMB MB"
    }
    $vramLow = $builds.Count -gt 0 -and $vramFreeMB -lt $S.VramReserveMB
    if ($vramLow) { $want = [math]::Min($want, [int]($logical / 2)); $why += "free VRAM $vramFreeMB MB" }
    $want = [math]::Max($S.MinBuildCores, [math]::Min($logical, $want))

    if ($want -lt $cores) { $cores = $want }                                         # down: at once
    elseif ($want -gt $cores) { $cores = [math]::Min($want, $cores + $S.MaxCoreStepUp) }  # up: a step at a time

    # Idle when other programs are busy; back to BelowNormal only once they are clearly quieter (no flip-flopping)
    $otherLimit = if ($pri -eq 'Idle') { $S.IdlePriorityOtherPct - 5 } else { $S.IdlePriorityOtherPct }
    $pri = if ($ramLow -or $vramLow -or $launching -or $gpuBusy -or $othersHeld -ge $otherLimit) { 'Idle' } else { 'BelowNormal' }
    $mask = if ($cores -ge $logical) { $fullMask } else { Get-MaskForCores $cores }

    $smokeCores = [int][math]::Max($cores, [math]::Min($logical, $S.SmokeGameCores))
    $smokeMask = if ($smokeCores -ge $logical) { $fullMask } else { Get-MaskForCores $smokeCores }
    foreach ($p in $builds) {
        $isSmoke = $p.ProcessName -eq 'UnrealEditor' -and $cimInfo[$p.Id] -and $cimInfo[$p.Id].Cmd -match '(?i)-SmokeTest='
        [void](Set-ProcState $p $pri $(if ($isSmoke) { $smokeMask } else { $mask }))
    }

    $whyText = if ($why.Count) { $why -join ', ' } else { 'spare capacity' }
    $key = "$pri/$cores"
    $bigChange = $key -ne $lastLogged -and (-not $lastLogged -or $pri -ne $lastPri -or [math]::Abs($cores - $lastCores) -ge 2 -or $cores -le 2)
    if ($builds.Count -gt 0 -and $bigChange) {
        $lastPri = $pri; $lastCores = $cores
        Write-Log ('{0,-11} {1,2}/{2} cores, {3} build procs | other CPU {4:0}% (held {5:0}%), builds {6:0}%, free RAM {7} MB | {8}' -f `
            $pri, $cores, $logical, $builds.Count, $others, $othersHeld, $buildPct, $freeMB, $whyText)
        $lastLogged = $key
    } elseif ($builds.Count -eq 0) { $lastLogged = '' }

    try {
        Set-Content $stateFile -Encoding UTF8 -Value ("{0:yyyy-MM-dd HH:mm:ss}  {1} priority, {2}/{3} cores, {4} build procs | CPU {5:0}% (other {6:0}%, builds {7:0}%) free RAM {8} MB, GPU {9}% free VRAM {10} MB | {11}" -f `
            (Get-Date), $pri, $cores, $logical, $builds.Count, $total, $others, $buildPct, $freeMB, $gpuPct, $vramFreeMB, $whyText)
    } catch { }

    $loops++
    if ($MaxLoops -gt 0 -and $loops -ge $MaxLoops) {
        Write-Host (Get-Content $stateFile -Raw)
        Write-Host ('build procs: ' + (($builds | ForEach-Object { "$($_.ProcessName)($($_.Id))" }) -join ' '))
        break
    }
    $spent = ((Get-Date) - $t0).TotalSeconds
    Start-Sleep -Milliseconds ([int]([math]::Max(0.5, $S.PollSeconds - $spent) * 1000))
}
