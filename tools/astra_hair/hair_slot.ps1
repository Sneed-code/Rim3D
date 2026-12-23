# Hair tuning runs for PR 652 (live PC slot). Runs the hair smoke on the failing styles plus a control, once per
# switch set, and writes one table of face cover per phase. Usage, in the PR's built copy (after building):
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\astra_hair\hair_slot.ps1 [-Only Low_ponytail,Layered,Long_with_bangs] [-Variants base,nowind]
param(
    [string]$Only = "Low_ponytail,Layered,Long_with_bangs",
    [string[]]$Variants = @("base", "nowind", "noinertia", "headframe", "nosim", "stiffall")
)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$out = Join-Path $repo "game\Saved\HairSlot"
New-Item -ItemType Directory -Force $out | Out-Null
$sets = @{
    "base"      = @()
    "nowind"    = @("Pawns.StrandHairWindCap=0")                       # no wind on hair at all
    "noinertia" = @("Pawns.StrandHairInertia=0")                       # no airflow from the head's own travel
    "headframe" = @("Pawns.StrandHairGravityFrame=1")                  # gravity + air turned into the head bone's frame
    "nosim"     = @("r.HairStrands.Simulation=0")                      # rest pose only: is the cover there without physics?
    "stiffall"  = @("Pawns.StrandHairWindCap=0", "Pawns.StrandHairInertia=0", "Pawns.StrandHairGravityFrame=1")
}
foreach ($v in $Variants) {
    $extra = @("-HairOnly=$Only") + ($sets[$v] | ForEach-Object { "-ini:Engine:[SystemSettings]:$_" })
    Write-Host "== $v : $($extra -join ' ')"
    $t0 = Get-Date
    & (Join-Path $repo "tools\smoke.ps1") -Test hair -NoBuild -Force -TimeoutSeconds 600 -ExtraArgs $extra *> (Join-Path $out "$v.log")
    $dst = Join-Path $out $v
    New-Item -ItemType Directory -Force $dst | Out-Null
    Copy-Item (Join-Path $repo "game\Saved\Smoke\hair.json") $dst -Force -ErrorAction SilentlyContinue
    Copy-Item (Join-Path $repo "game\Saved\Smoke\hair\*.png") $dst -Force -ErrorAction SilentlyContinue
    Write-Host ("   done in {0:N0} s" -f ((Get-Date) - $t0).TotalSeconds)
}
python (Join-Path $PSScriptRoot "hair_slot_table.py") $out @Variants
