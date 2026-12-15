# pcqueue job (thread yrxrmz): raw Stable Audio takes, then Codex Astra 6.3 MEDIUM makes the Bulwark tank model and its sounds.
# Lives in C:\Dev\Rim3D\game\Saved\yrxrmz with Tank_Bulwark.md, Tank_Sounds.md, prompts_tank.py, gen_tank.py, concept.png.
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$RR = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex\_astra"
$Prog = "$Here\progress.txt"
function Say($m) { "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $m" | Tee-Object -FilePath $Prog -Append }
Say "start"
Copy-Item "$Here\Tank_Bulwark.md", "$Here\Tank_Sounds.md" "$RR\tools\" -Force
New-Item -ItemType Directory -Force "$RR\Tank_Bulwark", "$RR\Tank_Sounds\raw" | Out-Null
Copy-Item "$Here\concept.png" "$RR\Tank_Bulwark\concept.png" -Force
# 1. Raw takes (GPU, a few minutes). The SA3 python is the Pinokio app's own.
$py = "C:\pinokio\api\stable-audio-3-small.pinokio\app\env\Scripts\python.exe"
$env:HF_HUB_OFFLINE = "1"; $env:HF_HOME = "C:\pinokio\cache\HF_HOME"
Say "stable audio takes"
& $py "$Here\gen_tank.py" "$RR\Tank_Sounds\raw" *> "$Here\gen.log"
$n = (Get-ChildItem "$RR\Tank_Sounds\raw\*.wav" -ErrorAction SilentlyContinue).Count
Say "raw takes: $n (exit $LASTEXITCODE)"
# 2. Astra 6.3 medium, model and sounds side by side.
Say "astra"
& powershell -NoProfile -ExecutionPolicy Bypass -File "$RR\tools\astra_job.ps1" -Names "Tank_Bulwark Tank_Sounds" -Effort medium -Jobs 2
$rc = $LASTEXITCODE
foreach ($a in "Tank_Bulwark", "Tank_Sounds") {
  $ok = Test-Path "$RR\$a\contact_sheet.jpg"
  Say "$a contact_sheet=$ok"
}
Get-Content "$RR\cost.txt" | Select-String "Tank_" | ForEach-Object { Say "cost $_" }
Say "done exit $rc"
exit $rc
