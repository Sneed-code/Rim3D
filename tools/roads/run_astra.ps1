# City street kit on sneed's PC (docs/design/roads.md "Art"): Codex Astra 6.3 (medium) makes the models and sounds, 3 runs
# at once, below normal priority. No Unreal. Progress in <Out>\progress.txt.
#   powershell -ExecutionPolicy Bypass -File run_astra.ps1 [-Astra "RD_Kit RD_Street RD_Furniture RD_Sounds"]
param(
  [string]$Neon = "",
  [string]$Astra = "RD_Kit RD_Street RD_Furniture RD_Sounds"
)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Out = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex\_roads"
$Tools = "$Out\tools"
function Say($m) { "$(Get-Date -Format 'HH:mm:ss') $m" | Out-File -FilePath "$Out\progress.txt" -Append -Encoding utf8; Write-Host $m }
$bash = "C:\Program Files\Git\bin\bash.exe"
$toolsBash = "/c/Users/thill/OneDrive/Documents/ChatGPT/Models/Rim3D_Codex/_roads/tools"
Say "start neon=[$Neon] astra=[$Astra]"
# Keep codex, agy and every Blender they start below normal priority.
$watch = Start-Job -ScriptBlock {
  while ($true) {
    foreach ($p in Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^(blender|agy|codex|python)' }) {
      try { if ($p.PriorityClass -ne 'BelowNormal' -and $p.PriorityClass -ne 'Idle') { $p.PriorityClass = 'BelowNormal' } } catch {}
    }
    Start-Sleep 20
  }
}
$jobs = @()
if ($Astra) {
  $codex = Get-ChildItem "$env:LOCALAPPDATA\OpenAI\Codex\bin\*\codex.exe" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName
  if (-not $codex) { $codex = Get-ChildItem "C:\Users\thill\AppData\Local\OpenAI\Codex\bin\*\codex.exe" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName }
  if ($codex) {
    $ver = (& $codex --version 2>&1 | Out-String).Trim()
    Say "codex $codex $ver"
    $codexBash = "/" + $codex.Substring(0,1).ToLower() + ($codex.Substring(2) -replace "\\","/")
    $jobs += Start-Process -FilePath $bash -ArgumentList "-lc", "`"WHAT=astra CODEX='$codexBash' $toolsBash/run_astra.sh $Astra >> '$toolsBash/../astra.log' 2>&1`"" -WindowStyle Hidden -PassThru
  } else { Say "no Codex app CLI found; Astra skipped" }
}
if ($Neon) {
  $jobs += Start-Process -FilePath $bash -ArgumentList "-lc", "`"WHAT=neon $toolsBash/run_astra.sh $Neon >> '$toolsBash/../neon.log' 2>&1`"" -WindowStyle Hidden -PassThru
}
foreach ($j in $jobs) { $j.WaitForExit() }
Stop-Job $watch; Remove-Job $watch -Force
foreach ($n in ($Neon + " " + $Astra).Split(" ", [StringSplitOptions]::RemoveEmptyEntries)) {
  Say ("$n sheet=" + (Test-Path "$Out\$n\contact_sheet.jpg") + " glb=" + (Test-Path "$Out\$n\$n.glb"))
}
if (Test-Path "$Out\cost.txt") { Get-Content "$Out\cost.txt" | ForEach-Object { Say "cost $_" } }
Say "done"
