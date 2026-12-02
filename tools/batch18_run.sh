#!/usr/bin/env bash
# Batch 18 (sneed 2026-12-02): 2 Neon high + 20 Codex (9 Sol high incl. the riding drone, 11 medium). Git Bash on the PC.
# Logs in the repo root: batch18_neon.log, batch18_codex_high.log, batch18_codex_med.log.
cd "$(dirname "$0")/.."
HIGH="Drone_Skyrider GrowthVat GeneAssembler GeneExtractor DeathrestCasket SubcoreSoftscanner SubcoreRipscanner VanometricPowerCell HoldingPlatform"
MED="MechBooster GeneBank HemogenPack OrbitalTargeterPowerBeam PsychicShockLance PsychicInsanityLance Lectern Pew Skullspike Darktorch Apparel_AdvancedHelmet"
OUT=/c/Users/thill/OneDrive/Documents/Rimworld3D/neon_test MODEL=gemini-4-neon-high JOBS=2 \
  nohup tools/neon_assets/run_neon_assets.sh Apparel_PackJumpNeon Gunship_Kestrel > batch18_neon.log 2>&1 &
CODEX_MODEL=gpt-6.2-sol CODEX_EFFORT=high JOBS=3 nohup tools/codex_assets/run_codex_assets.sh $HIGH > batch18_codex_high.log 2>&1 &
CODEX_MODEL=gpt-6.2-sol CODEX_EFFORT=medium JOBS=2 nohup tools/codex_assets/run_codex_assets.sh $MED > batch18_codex_med.log 2>&1 &
echo started
