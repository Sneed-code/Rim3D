# Vanguard warsuit (thread 7n3hom): one Codex Astra 6.3 MEDIUM run on BRIEF.md, below-normal priority, then a short note
# pushed to the PR branch so the thread wakes. sneed 2026-12-12: gpt-6.3-astra ONLY, never fall back: stop instead.
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$W = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex\_suit\Vanguard"
$Log = "$W\run.log"
function Say($m) { "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m" | Out-File -FilePath "$W\progress.txt" -Append -Encoding utf8 }
$Required = "gpt-6.3-astra"
$codex = Get-ChildItem "$env:LOCALAPPDATA\OpenAI\Codex\bin\*\codex.exe" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
if (-not $codex) { Say "no Codex app CLI; stopping"; exit 4 }
$ver = (& $codex --version 2>&1 | Out-String).Trim()
if ($ver -match '(\d+)\.(\d+)\.(\d+)') { $v = [int]$Matches[1] * 10000 + [int]$Matches[2] * 100 + [int]$Matches[3] } else { $v = 0 }
if ($v -lt 1771) { Say "Codex CLI $ver older than 0.177.1; stopping"; exit 4 }
Say "start $codex $ver model $Required medium"
$prompt = "Read BRIEF.md in this folder and do everything it says, in one pass, then stop. The references and Rig.blend and mocap/ are in this folder."
$p = Start-Process -FilePath $codex -ArgumentList @("exec","--skip-git-repo-check","--sandbox","workspace-write","-m",$Required,"-c","model_reasoning_effort=`"medium`"","-C","`"$W`"","`"$prompt`"") -RedirectStandardOutput $Log -RedirectStandardError "$W\run.err" -RedirectStandardInput "$W\empty.txt" -WindowStyle Hidden -PassThru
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
# Keep codex and the Blender it starts below normal priority.
while (-not $p.HasExited) {
  foreach ($b in (Get-Process blender -ErrorAction SilentlyContinue)) { try { if ($b.PriorityClass -ne 'BelowNormal' -and $b.PriorityClass -ne 'Idle') { $b.PriorityClass = 'BelowNormal' } } catch {} }
  Start-Sleep 30
}
$have = @("Vanguard.glb","manifest.json","contact_sheet.jpg","REPORT.md") | Where-Object { Test-Path "$W\$_" }
Say "astra done exit $($p.ExitCode); have: $($have -join ', ')"
$tok = (Select-String -Path $Log,"$W\run.err" -Pattern 'tokens used' -ErrorAction SilentlyContinue | Select-Object -Last 1).Line
# Wake the thread: a one-line note on the PR branch (text only).
$G = "C:\Dev\Rim3D-7n3hom-note"
if (Test-Path $G) { cmd /c rmdir /s /q $G }
git clone -q --depth 1 --branch claude/project-thread-7n3hom https://github.com/Sneed-code/rim3d.git $G
if ($LASTEXITCODE -eq 0) {
  Add-Content -Path "$G\docs\status\7n3hom.md" -Value "`n- PC $(Get-Date -Format 'yyyy-MM-dd HH:mm'): Astra run finished (exit $($p.ExitCode)); outputs: $($have -join ', '). $tok"
  git -C $G add docs/status/7n3hom.md; git -C $G commit -q -m "Astra warsuit run finished (PC note)"; git -C $G push -q origin claude/project-thread-7n3hom
  Say "note push exit $LASTEXITCODE"
}
