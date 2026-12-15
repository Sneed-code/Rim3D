# Frontier Tropical preset kit (docs/design/preset-buildings.md): ONE Codex Astra 6.3 MEDIUM run of one batch brief,
# below-normal priority, then a one-line note pushed to the build thread's branch so the thread wakes.
# sneed: gpt-6.3-astra ONLY, never fall back (stop instead); one complete brief, no follow-ups.
#
# Queue it (side lane: it only waits on the cloud and Blender at low priority):
#   python tools\pcqueue\pcqueue.py add --name ft-shell --lane side --timeout 360 --thread <thread> -- ^
#     powershell -NoProfile -ExecutionPolicy Bypass -File C:\Dev\Rim3D\tools\presets\run_ft.ps1 -Batch FT_Shell -NoteBranch <branch>
# Batches in order: FT_Shell (first: makes the material library), FT_Base, FT_Props_Living, FT_Props_Care,
# FT_Props_Work, FT_Props_Social, FT_Sounds (any time), FT_Assembly (last, needs all six model batches).
param(
  [Parameter(Mandatory = $true)][ValidateSet("FT_Shell", "FT_Base", "FT_Props_Living", "FT_Props_Care", "FT_Props_Work",
    "FT_Props_Social", "FT_Sounds", "FT_Assembly")][string]$Batch,
  [string]$NoteBranch = "",
  [string]$Repo = "C:\Dev\Rim3D"
)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Root = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex\_presets"
$W = "$Root\$Batch"
New-Item -ItemType Directory -Force -Path $W | Out-Null
$Log = "$W\run.log"
function Say($m) { $l = "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m"; Write-Output $l; $l | Out-File -FilePath "$W\progress.txt" -Append -Encoding utf8 }

# Inputs from the game folder (main): the brief (+ shared rules for model batches), concepts, layouts, plans.
$B = "$Repo\tools\codex_assets\astra\presets"
if (-not (Test-Path "$B\$Batch.md")) { Say "no brief $B\$Batch.md (is $Repo on a main with the presets PR?); stopping"; exit 4 }
$brief = Get-Content "$B\$Batch.md" -Raw
if ($Batch -ne "FT_Sounds") { $brief += "`n`n" + (Get-Content "$B\_ft_shared.md" -Raw) }
Set-Content -Path "$W\BRIEF.md" -Value $brief -Encoding utf8
robocopy "$B\concepts" "$W\concepts" /E /NJH /NJS /NFL /NDL | Out-Null
if ($Batch -ne "FT_Sounds") {
  robocopy "$Repo\tools\presets\layouts" "$W\layouts" *.json /NJH /NJS /NFL /NDL | Out-Null
  robocopy "$Repo\tools\presets\plans" "$W\plans" *.png /NJH /NJS /NFL /NDL | Out-Null
}
if ($Batch -like "FT_Props_*" -or $Batch -eq "FT_Base") {
  if (-not (Test-Path "$Root\FT_Shell\textures")) { Say "FT_Shell textures missing: run FT_Shell first; stopping"; exit 4 }
  robocopy "$Root\FT_Shell\textures" "$W\shared_textures" /E /NJH /NJS /NFL /NDL | Out-Null
}
if ($Batch -eq "FT_Assembly") {
  foreach ($b in "FT_Shell", "FT_Base", "FT_Props_Living", "FT_Props_Care", "FT_Props_Work", "FT_Props_Social") {
    if (-not (Test-Path "$Root\$b\pieces.json")) { Say "$b not delivered; stopping"; exit 4 }
  }
}
Set-Content -Path "$W\empty.txt" -Value "" -Encoding ascii

$Required = "gpt-6.3-astra"
$codex = Get-ChildItem "$env:LOCALAPPDATA\OpenAI\Codex\bin\*\codex.exe" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
if (-not $codex) { Say "no Codex app CLI; stopping"; exit 4 }
$ver = (& $codex --version 2>&1 | Out-String).Trim()
if ($ver -match '(\d+)\.(\d+)\.(\d+)') { $v = [int]$Matches[1] * 10000 + [int]$Matches[2] * 100 + [int]$Matches[3] } else { $v = 0 }
if ($v -lt 1771) { Say "Codex CLI $ver older than 0.177.1; stopping"; exit 4 }
Say "start $Batch with $codex $ver model $Required medium"
$prompt = "Read BRIEF.md in this folder and do everything it says, in one pass, then stop."
$cwd = $W
if ($Batch -eq "FT_Assembly") {
  # It reads and fixes the sibling batch folders, so it works from the _presets folder.
  $cwd = $Root
  $prompt = "Read FT_Assembly\BRIEF.md and do everything it says, in one pass, then stop. Your own folder is FT_Assembly\ (its inputs and outputs live there); the six batch folders are beside it."
}
$cargs = @("exec", "--skip-git-repo-check", "--sandbox", "workspace-write", "-m", $Required, "-c", "model_reasoning_effort=`"medium`"", "-C", "`"$cwd`"", "`"$prompt`"")
$p = Start-Process -FilePath $codex -ArgumentList $cargs -RedirectStandardOutput $Log -RedirectStandardError "$W\run.err" -RedirectStandardInput "$W\empty.txt" -WindowStyle Hidden -PassThru
$p.PriorityClass = "BelowNormal"
# Header check: the log must name gpt-6.3-astra; anything else is killed at once.
$ok = $false
for ($i = 0; $i -lt 60 -and -not $p.HasExited; $i++) {
  Start-Sleep 2
  $head = ((Get-Content $Log -TotalCount 40 -ErrorAction SilentlyContinue) + (Get-Content "$W\run.err" -TotalCount 40 -ErrorAction SilentlyContinue)) -join "`n"
  if ($head -match 'model:\s*(\S+)') { if ($Matches[1] -eq $Required) { $ok = $true; break } else { Say "wrong model $($Matches[1]); killed"; taskkill /T /F /PID $p.Id | Out-Null; exit 5 } }
}
if (-not $ok -and -not $p.HasExited) { Say "no model header in 2 min; killed"; taskkill /T /F /PID $p.Id | Out-Null; exit 5 }
Say "model ok ($Required)"
# pcqueue v3 watchdog: a job must print at least every ~10 min or it is killed as stalled.
$beat = 0
while (-not $p.HasExited) {
  if (($beat++ % 10) -eq 0) { Write-Output "$(Get-Date -Format 'HH:mm:ss') $Batch running ($([int]((Get-Date) - $p.StartTime).TotalMinutes) min)" }
  foreach ($b in (Get-Process blender -ErrorAction SilentlyContinue)) { try { if ($b.PriorityClass -ne 'BelowNormal' -and $b.PriorityClass -ne 'Idle') { $b.PriorityClass = 'BelowNormal' } } catch {} }
  Start-Sleep 30
}
$want = if ($Batch -eq "FT_Sounds") { @("cues", "README.md", "contact.txt") } elseif ($Batch -eq "FT_Assembly") { @("renders", "fit", "contact_sheet.jpg", "README.md") } else { @("pieces", "pieces.json", "textures", "contact_sheet.jpg", "README.md") }
$have = $want | Where-Object { Test-Path "$W\$_" }
$tok = (Select-String -Path $Log, "$W\run.err" -Pattern 'tokens used' -ErrorAction SilentlyContinue | Select-Object -Last 1).Line
Say "astra done exit $($p.ExitCode); have: $($have -join ', ') of $($want -join ', '). $tok"

# Wake the build thread: a one-line note on its branch (text only).
if ($NoteBranch) {
  $suffix = ($NoteBranch -split '-')[-1]
  $G = "C:\Dev\Rim3D-ftnote"
  if (Test-Path $G) { cmd /c rmdir /s /q $G }
  git clone -q --depth 1 --branch $NoteBranch https://github.com/Sneed-code/rim3d.git $G
  if ($LASTEXITCODE -eq 0) {
    Add-Content -Path "$G\docs\status\$suffix.md" -Value "`n- PC $(Get-Date -Format 'yyyy-MM-dd HH:mm'): Astra $Batch finished (exit $($p.ExitCode)); have $($have -join ', ') of $($want -join ', '). $tok"
    git -C $G add "docs/status/$suffix.md"; git -C $G commit -q -m "Astra $Batch finished (PC note)"; git -C $G push -q origin $NoteBranch
    Say "note push exit $LASTEXITCODE"
    cmd /c rmdir /s /q $G
  }
}
