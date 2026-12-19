# Combat motion pass on sneed's PC (tools/astra_combat): three Codex Astra 6.3 (high) jobs at once, each in its own
# clone, below normal priority. No Unreal. Progress in Rim3D_Codex\_combat\progress.txt; ends when all three are done.
#   powershell -ExecutionPolicy Bypass -File run.ps1 [-Areas "melee hold_spray hits"] [-Effort high]
param([string]$Areas = "melee hold_spray hits", [string]$Effort = "high")
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Out = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex\_combat"
New-Item -ItemType Directory -Force $Out | Out-Null
function Say($m) { "$(Get-Date -Format 'HH:mm:ss') $m" | Out-File -FilePath "$Out\progress.txt" -Append -Encoding utf8; Write-Host $m }
$codex = Get-ChildItem "$env:LOCALAPPDATA\OpenAI\Codex\bin\*\codex.exe" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
if (-not $codex) { Say "no Codex app CLI under $env:LOCALAPPDATA\OpenAI\Codex\bin; stopping"; exit 4 }
$ver = (& $codex --version 2>&1 | Out-String).Trim()
if ($ver -match '(\d+)\.(\d+)\.(\d+)') { $v = [int]$Matches[1] * 10000 + [int]$Matches[2] * 100 + [int]$Matches[3] } else { $v = 0 }
if ($v -lt 1771) { Say "Codex CLI $ver is older than 0.177.1; stopping"; exit 4 }
Say "start areas=[$Areas] effort=$Effort codex=$codex $ver"
$watch = Start-Job -ScriptBlock {
  while ($true) {
    foreach ($p in Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^(blender|codex|python|cmake|cl|link|MSBuild|colonysim)' }) {
      try { if ($p.PriorityClass -ne 'BelowNormal' -and $p.PriorityClass -ne 'Idle') { $p.PriorityClass = 'BelowNormal' } } catch {}
    }
    Start-Sleep 15
  }
}
$bash = "C:\Program Files\Git\bin\bash.exe"
$env:CODEX = "/" + $codex.Substring(0,1).ToLower() + ($codex.Substring(2) -replace "\\","/")
$env:CODEX_EFFORT = $Effort
& $bash -lc ("/c/Users/thill/OneDrive/Documents/ChatGPT/Models/Rim3D_Codex/_combat/tools/run.sh " + $Areas) *>> "$Out\run.log"
$rc = $LASTEXITCODE
Stop-Job $watch; Remove-Job $watch -Force
Get-Content "$Out\run.log" -Tail 12 | ForEach-Object { Say $_ }
Say "done exit $rc"
exit $rc
