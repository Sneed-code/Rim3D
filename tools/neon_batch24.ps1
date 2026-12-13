# Thread gkt4va (sneed 2026-12-13): 8 Neon high decor props. Runs Neon 4 at a time, copies GLBs into Rim3D_Codex,
# pushes contact sheets to claude/shots-gkt4va. No Unreal, no build.
$ErrorActionPreference = "Continue"
(Get-Process -Id $PID).PriorityClass = "BelowNormal"
$Here = "C:\Dev\Rim3D\game\Saved\gkt4va"
$Codex = "C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex"
$Neon = "C:\Users\thill\OneDrive\Documents\Rimworld3D\neon_test"
function Say($m) { "$(Get-Date -Format 'HH:mm:ss') $m" | Tee-Object -FilePath "$Here\progress.txt" -Append }
$Names = "PottedPalm","PottedMonstera","DeskComputer","ServerRack","PlanterLong","FloorVase","CoffeeTable","SideTableRadio"
Say "start"
$env:OUT = "/c/Users/thill/OneDrive/Documents/Rimworld3D/neon_test"; $env:MODEL = "gemini-4-neon-high"; $env:JOBS = "4"
& "C:\Program Files\Git\bin\bash.exe" -lc ("cd /c/Dev/Rim3D/game/Saved/gkt4va/neon && bash ./run_neon_assets.sh " + ($Names -join " ")) *> "$Here\neon.log"
Say "neon exit $LASTEXITCODE"
foreach ($n in $Names) {
  $ok = Test-Path "$Neon\$n\$n.glb"
  Say ("$n sheet=" + (Test-Path "$Neon\$n\contact_sheet.jpg") + " glb=$ok")
  if ($ok) {
    New-Item -ItemType Directory -Force "$Codex\$n" | Out-Null
    Copy-Item "$Neon\$n\$n.glb" "$Codex\$n\$n.glb" -Force
    foreach ($f in "contact_sheet.jpg","README.md") { if (Test-Path "$Neon\$n\$f") { Copy-Item "$Neon\$n\$f" "$Codex\$n\$f" -Force } }
  }
}
$Shots = "$Here\shots"
Remove-Item $Shots -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $Shots | Out-Null
foreach ($n in $Names) {
  foreach ($f in "contact_sheet.jpg","preview_34.png","README.md","neon_times.txt") {
    if (Test-Path "$Neon\$n\$f") { Copy-Item "$Neon\$n\$f" "$Shots\${n}_$f" -Force }
  }
}
Copy-Item "$Here\progress.txt","$Here\neon.log" $Shots -Force -ErrorAction SilentlyContinue
Set-Location $Shots
git init --quiet
git checkout --quiet -b shots
git add -A
git -c user.name="Rim3D PC" -c user.email="noreply@example.com" commit --quiet -m "gkt4va neon shots"
git push --quiet --force https://github.com/Sneed-code/Rim3D.git shots:claude/shots-gkt4va
Say ("push exit " + $LASTEXITCODE)
Say "done"
