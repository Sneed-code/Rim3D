<#
  BuildGovernor.ps1 - keeps build/compile jobs from fighting you for the PC.

  Plain rules, no AI. Every few seconds it looks at:
    - whether you are at the PC (keyboard/mouse in the last few minutes),
    - what window is in front (game, browser, editor...),
    - heavy apps running anywhere (games, local AI such as Pinokio/Ollama),
    - total CPU, free RAM and GPU load.
  Then it sets the priority and CPU affinity of build processes
  (Unreal, MSVC, Blender, msbuild/cmake/ninja/node, and children of build scripts):

    IDLE   you are away, nothing heavy  -> Normal priority, all cores
    LIGHT  you are using the PC lightly -> Below normal, all cores
    BUSY   game / browser / AI / high load -> Idle priority, only as many cores
           as keep total CPU near the target (default 80%), fewer if RAM is low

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
    PollSeconds          = 4
    ProcessScanSeconds   = 15      # full parent/child scan (CIM) at most this often
    AwaySeconds          = 300     # no input this long = you are away
    TargetTotalCpu       = 80      # BUSY: keep whole-PC CPU near this %
    MinBuildCores        = 2
    LowRamMB             = 6000    # below this free RAM: BUSY and cores squeezed to the minimum
    WarnRamMB            = 10000   # below this free RAM while you are at the PC: BUSY
    OtherCpuBusyPct      = 30      # non-build CPU above this % = BUSY
    GpuBusyPct           = 50      # GPU above this % while builds aren't the cause = BUSY
    CalmPollsToRelax     = 5       # consecutive calm polls before stepping back up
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
    # Foreground apps that mean BUSY when in front (plus anything under GamePaths)
    HeavyForeground      = @('chrome','msedge','firefox','brave','opera','vivaldi','UnrealEditor','Rim3D','Quake','vkQuake','quakespasm','obs64','Resolve','Photoshop','blender-launcher')
    GamePaths            = @('\steamapps\common\','\Epic Games\','\GOG Galaxy\Games\','\XboxGames\','C:\Games\','\Riot Games\','\Battle.net\','\EA Games\','\Ubisoft Game Launcher\games\')
    NotGamePaths         = @('\Epic Games\UE_','\Epic Games\Launcher\','\FishS2')
    # Running anywhere (not just in front) and using CPU or lots of RAM = BUSY
    LocalAiNames         = @('ollama','ollama_llama_server','LM Studio','koboldcpp','llama-server','ComfyUI')
    LocalAiPaths         = @('C:\pinokio\')
    LocalAiCpuPct        = 3       # % of the whole CPU
    LocalAiRamMB         = 3000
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
$mutex = New-Object System.Threading.Mutex($false, 'Global\BuildGovernorMutex')
if (-not $mutex.WaitOne(0)) { exit 0 }

# ---------------------------------------------------------------- native helpers
Add-Type -Namespace BG -Name Native -MemberDefinition @'
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
[StructLayout(LayoutKind.Sequential)] public struct LASTINPUTINFO { public uint cbSize; public uint dwTime; }
[DllImport("user32.dll")] public static extern bool GetLastInputInfo(ref LASTINPUTINFO plii);
public static uint IdleMs() {
    LASTINPUTINFO l = new LASTINPUTINFO(); l.cbSize = (uint)Marshal.SizeOf(l);
    if (!GetLastInputInfo(ref l)) return 0;
    return (uint)Environment.TickCount - l.dwTime;
}
public static uint ForegroundPid() {
    uint pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid;
}
'@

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
$gpuPct = 0; $lastGpu = [datetime]::MinValue

function Get-GpuPct {
    if (-not $nvsmi) { return 0 }
    if (((Get-Date) - $script:lastGpu).TotalSeconds -lt 12) { return $script:gpuPct }
    $script:lastGpu = Get-Date
    try {
        $o = & $nvsmi --query-gpu=utilization.gpu --format=csv,noheader,nounits 2>$null
        $script:gpuPct = [int](($o | Select-Object -First 1).Trim())
    } catch { $script:gpuPct = 0 }
    return $script:gpuPct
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
$heavyFg    = @{}; foreach ($n in $S.HeavyForeground) { $heavyFg[$n.ToLower()] = $true }
$aiNames    = @{}; foreach ($n in $S.LocalAiNames) { $aiNames[$n.ToLower()] = $true }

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

function Test-GameLike([string]$path) {
    if (-not $path) { return $false }
    foreach ($x in $S.NotGamePaths) { if ($path.IndexOf($x, [StringComparison]::OrdinalIgnoreCase) -ge 0) { return $false } }
    foreach ($g in $S.GamePaths)    { if ($path.IndexOf($g, [StringComparison]::OrdinalIgnoreCase) -ge 0) { return $true } }
    return $false
}

# ---------------------------------------------------------------- main loop
$loops = 0; $mode = ''; $cores = $logical; $calm = 0; $lastReason = ''
$othersEma = 0.0
$wasOff = $false
Write-Log "started (pid $myPid, $logical logical cores, target $($S.TargetTotalCpu)% when busy)"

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
            $origState = @{}; $buildSet = @{}; $mode = ''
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

    $unknown = $false
    foreach ($p in $procs) {
        if (-not $buildSet.ContainsKey($p.Id)) {
            $n = $p.ProcessName.ToLower()
            if ($maybeNames[$n] -or $aiNames[$n]) { if (-not $cimInfo.ContainsKey($p.Id)) { $unknown = $true } }
        }
    }
    $sinceScan = ((Get-Date) - $lastScan).TotalSeconds
    if ($needScan -or ($unknown -and $sinceScan -ge $S.PollSeconds) -or $sinceScan -ge $S.ProcessScanSeconds) { Update-Cim }

    $builds = New-Object System.Collections.ArrayList
    $buildCpuMs = 0.0; $aiCpuMs = 0.0; $aiRam = 0; $aiName = ''
    foreach ($p in $procs) {
        $id = $p.Id
        if (-not $buildSet.ContainsKey($id)) {
            $r = Test-IsBuild $p
            if ($r -ne $null) { $buildSet[$id] = $r }
        }
        $isBuild = $buildSet[$id] -eq $true
        $n = $p.ProcessName.ToLower()
        $isAi = $false
        if (-not $isBuild) {
            if ($aiNames[$n]) { $isAi = $true }
            else {
                $info = $cimInfo[$id]
                if ($info -and $info.Path) { foreach ($ap in $S.LocalAiPaths) { if ($info.Path.StartsWith($ap, [StringComparison]::OrdinalIgnoreCase)) { $isAi = $true; break } } }
            }
        }
        if (-not ($isBuild -or $isAi)) { continue }
        $ms = $null
        try { $ms = $p.TotalProcessorTime.TotalMilliseconds } catch { }
        $d = 0.0
        if ($ms -ne $null) {
            if ($prevCpu.ContainsKey($id)) { $d = [math]::Max(0, $ms - $prevCpu[$id]) }
            $prevCpu[$id] = $ms
        }
        if ($isBuild) {
            [void]$builds.Add($p); $buildCpuMs += $d
            if (-not $origState.ContainsKey($id)) {
                $pri = 'Normal'; try { $pri = $p.PriorityClass } catch { }
                $origState[$id] = @{ Pri = $pri; Name = $p.ProcessName }
            }
        } else {
            $aiCpuMs += $d; $aiRam += $p.WorkingSet64
            if ($d -gt 0 -and -not $aiName) { $aiName = $p.ProcessName }
        }
    }

    # ----- measurements
    $interval = [math]::Max(0.5, $S.PollSeconds) * 1000.0
    if ($lastLoop) { $interval = [math]::Max(500, ((Get-Date) - $lastLoop).TotalMilliseconds) }
    $script:lastLoop = Get-Date
    $total = 0.0; if ($cpuCounter) { try { $total = $cpuCounter.NextValue() } catch { } }
    $buildPct = [math]::Min(100, 100.0 * $buildCpuMs / ($interval * $logical))
    $aiPct    = 100.0 * $aiCpuMs / ($interval * $logical)
    $others   = [math]::Max(0, $total - $buildPct)
    $othersEma = 0.6 * $othersEma + 0.4 * $others
    $freeMB = 99999; if ($ramCounter) { try { $freeMB = [int]$ramCounter.NextValue() } catch { } }
    $idleSec = [BG.Native]::IdleMs() / 1000.0
    $present = $idleSec -lt $S.AwaySeconds

    $fgPid = [int][BG.Native]::ForegroundPid()
    $fgName = ''; $fgHeavy = $false
    if ($alive.ContainsKey($fgPid)) {
        $fp = $alive[$fgPid]; $fgName = $fp.ProcessName
        if ($buildSet[$fgPid] -ne $true) {
            if ($heavyFg[$fgName.ToLower()]) { $fgHeavy = $true }
            $fpath = $null; if ($cimInfo[$fgPid]) { $fpath = $cimInfo[$fgPid].Path }
            if (Test-GameLike $fpath) { $fgHeavy = $true }
        }
    }
    # a game counts even in the background (gamepad input doesn't reset the idle timer)
    $gameRunning = ''
    foreach ($k in $cimInfo.Keys) {
        $ci = $cimInfo[$k]
        if ($ci.Path -and $alive.ContainsKey($k) -and (Test-GameLike $ci.Path)) {
            $ws = 0; try { $ws = $alive[$k].WorkingSet64 } catch { }
            if ($ws -gt 800MB) { $gameRunning = $alive[$k].ProcessName; break }
        }
    }
    $gpu = 0
    if ($builds.Count -gt 0) { $gpu = Get-GpuPct }

    # ----- decide
    $reasons = @()
    if ($gameRunning)                                  { $reasons += "game $gameRunning" }
    if ($present -and $fgHeavy)                         { $reasons += "using $fgName" }
    if ($aiPct -ge $S.LocalAiCpuPct -or $aiRam -ge ($S.LocalAiRamMB * 1MB)) { if ($aiName -or $aiRam -ge ($S.LocalAiRamMB * 1MB)) { $reasons += "local AI $aiName" } }
    if ($othersEma -ge $S.OtherCpuBusyPct)              { $reasons += ('other CPU {0:0}%' -f $othersEma) }
    if ($freeMB -lt $S.LowRamMB)                        { $reasons += "free RAM $freeMB MB" }
    elseif ($present -and $freeMB -lt $S.WarnRamMB)     { $reasons += "free RAM $freeMB MB" }
    if ($present -and $gpu -ge $S.GpuBusyPct -and -not $fgHeavy) {
        # builds that use the GPU (shader/commandlet) shouldn't throttle themselves: only count it if you're in front of something
        if ($fgName -and $buildSet[$fgPid] -ne $true -and $fgName -notmatch '^(explorer|Claude|claude)$') { $reasons += "GPU $gpu%" }
    }

    if ($reasons.Count -gt 0)  { $want = 'BUSY' }
    elseif ($present)          { $want = 'LIGHT' }
    else                       { $want = 'IDLE' }

    $rank = @{ IDLE = 0; LIGHT = 1; BUSY = 2 }
    $newMode = $mode
    if (-not $mode) { $newMode = $want; $calm = 0 }
    elseif ($rank[$want] -gt $rank[$mode]) { $newMode = $want; $calm = 0 }       # step down quickly
    elseif ($rank[$want] -lt $rank[$mode]) {                                      # step up after a calm spell
        $calm++
        if ($calm -ge $S.CalmPollsToRelax) { $newMode = $want; $calm = 0 }
    } else { $calm = 0 }

    if ($newMode -eq 'BUSY') {
        $budget = $S.TargetTotalCpu - $othersEma
        $coreWant = [int][math]::Floor($logical * $budget / 100.0)
        if ($freeMB -lt $S.LowRamMB) { $coreWant = $S.MinBuildCores }
        $coreWant = [math]::Max($S.MinBuildCores, [math]::Min($logical - 2, $coreWant))
        if ($mode -ne 'BUSY' -or $coreWant -lt $cores -or ($coreWant - $cores) -ge 2) { $cores = $coreWant }
        $pri = 'Idle'
    } elseif ($newMode -eq 'LIGHT') { $cores = $logical; $pri = 'BelowNormal' }
    else { $cores = $logical; $pri = 'Normal' }
    $mask = if ($cores -ge $logical) { $fullMask } else { Get-MaskForCores $cores }

    $changedCount = 0
    foreach ($p in $builds) { if (Set-ProcState $p $pri $mask) { $changedCount++ } }

    $reasonText = ($reasons -join ', ')
    if ($newMode -ne $mode -or ($newMode -eq 'BUSY' -and $cores -ne $script:loggedCores)) {
        $why = if ($reasonText) { $reasonText } elseif ($newMode -eq 'LIGHT') { 'you are at the PC' } else { "away $([int]$idleSec)s" }
        Write-Log ('{0,-5} {1} priority, {2}/{3} cores, {4} build procs | {5} | CPU {6:0}% (builds {7:0}%), free RAM {8} MB' -f `
            $newMode, $pri, $cores, $logical, $builds.Count, $why, $total, $buildPct, $freeMB)
        $script:loggedCores = $cores
    }
    $mode = $newMode

    try {
        Set-Content $stateFile -Encoding UTF8 -Value ("{0:yyyy-MM-dd HH:mm:ss}  {1}  {2} priority, {3}/{4} cores, {5} build procs  | CPU {6:0}% builds {7:0}% free RAM {8} MB  | {9}" -f `
            (Get-Date), $mode, $pri, $cores, $logical, $builds.Count, $total, $buildPct, $freeMB, $reasonText)
    } catch { }

    $loops++
    if ($MaxLoops -gt 0 -and $loops -ge $MaxLoops) {
        Write-Host (Get-Content $stateFile -Raw)
        Write-Host ('build procs: ' + (($builds | ForEach-Object { "$($_.ProcessName)($($_.Id))" }) -join ' '))
        break
    }
    $spent = ((Get-Date) - $t0).TotalSeconds
    Start-Sleep -Milliseconds ([int]([math]::Max(1, $S.PollSeconds - $spent) * 1000))
}
