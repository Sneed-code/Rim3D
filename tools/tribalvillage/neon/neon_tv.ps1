# Thread llxo7d (sneed 2026-12-21): Gemini 4 Neon HIGH writes tropical clan village textures + generator.
# Runs agy (Neon) headless in C:\Dev\Rim3D\game\Saved\llxo7d\TV. Neon only writes files (no Blender/compiles here);
# the cloud thread compiles, bakes and renders. Usage: neon_tv.ps1 -Pass 1|2
param([int]$Pass = 1)
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Here = "C:\Dev\Rim3D\game\Saved\llxo7d"
$Dir = "$Here\TV"
function Say($m) { $l = "$(Get-Date -Format 'HH:mm:ss') $m"; $l | Out-File -FilePath "$Here\progress.txt" -Append -Encoding utf8; Write-Output $l }
$Cache = "C:\Users\thill\AppData\Local\Packages\Claude_pzs8sxrjxfjjc\LocalCache"
if (Test-Path "$Cache\Local\agy\bin\agy.exe") {
  $env:LOCALAPPDATA = "$Cache\Local"; $env:APPDATA = "$Cache\Roaming"; $Agy = "$Cache\Local\agy\bin\agy.exe"
} elseif (Test-Path "C:\Users\thill\AppData\Local\agy\bin\agy.exe") {
  $Agy = "C:\Users\thill\AppData\Local\agy\bin\agy.exe"
} else { Say "agy.exe not found"; exit 2 }
if ($Pass -eq 1) {
  $Prompt = "Read BRIEF.md in this folder and do the whole job it describes, start to finish, fully autonomously (nobody will answer questions). Work only inside this folder. Keep this PC light: never run Blender, Unreal, compilers or heavy processes; only the small 512 px texture runs the brief allows. Deliver every file the brief lists."
} else {
  $Prompt = "This is pass 2 of the job in BRIEF.md in this folder. Read BRIEF.md, then PASS2.md and every file in the review folder it names (renders, compile and test output, critique), then improve your work as PASS2.md says, fully autonomously (nobody will answer questions). Work only inside this folder. Keep this PC light: never run Blender, Unreal, compilers or heavy processes; only the small 512 px texture runs the brief allows. Update REPORT.md with what pass 2 changed."
}
Say "pass $Pass start ($Agy)"
$p = Start-Process -FilePath $Agy -WorkingDirectory $Dir -NoNewWindow -PassThru `
  -ArgumentList ('--model gemini-4-neon-high --sandbox --dangerously-skip-permissions --output-format json -p "' + $Prompt + '"') `
  -RedirectStandardInput "$Here\empty.txt" -RedirectStandardOutput "$Dir\neon_pass$Pass.log" -RedirectStandardError "$Dir\neon_pass$Pass.err.log"
$t0 = Get-Date
while (-not $p.HasExited) {
  Start-Sleep -Seconds 300
  if (-not $p.HasExited) { Say ("pass $Pass running " + [int]((Get-Date) - $t0).TotalMinutes + " min; files " + (Get-ChildItem $Dir -Recurse -File | Measure-Object).Count) }
}
$p.WaitForExit()
Say ("pass $Pass exit " + $p.ExitCode + " after " + [int]((Get-Date) - $t0).TotalMinutes + " min")
"pass $Pass done $(Get-Date -Format 'HH:mm:ss') exit $($p.ExitCode)" | Out-File -FilePath "$Dir\DONE_pass$Pass.txt" -Encoding utf8
exit 0
