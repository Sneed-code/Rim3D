#!/usr/bin/env bash
# Batch 22 (sneed 2026-12-11): 20 Codex Sol high (rugs, wall torch, curtains, skyhull/orbital parts, lift panel/core,
# voidstone) + 2 Neon high (lift engine, large thruster) + the Poly Haven photoreal decor. Git Bash on the PC.
cd "$(dirname "$0")/.."
OUT=/c/Users/thill/OneDrive/Documents/Rimworld3D/neon_test MODEL=gemini-4-neon-high JOBS=2 \
  nohup tools/neon_assets/run_neon_assets.sh LiftEngine ThrusterLarge > batch22_neon.log 2>&1 &
CODEX_MODEL=gpt-6.2-sol CODEX_EFFORT=high JOBS=4 nohup tools/codex_assets/run_codex_assets.sh \
  RugWoven RugRound RugRunner RugLarge WallTorchLamp Curtains PilotConsole ChemfuelTankSmall ChemfuelTankLarge \
  ThrusterSmall VacBarrier OxygenPump LiftFieldExtender SignalJammer LiftAnchor OrbitalScanner LiftPanel LiftCore \
  BlocksVoidstone ChunkVoidstone > batch22_codex.log 2>&1 &
nohup python tools/polyhaven_models.py /c/Users/thill/OneDrive/Documents/ChatGPT/Models/Rim3D_Codex > batch22_polyhaven.log 2>&1 &
echo started
