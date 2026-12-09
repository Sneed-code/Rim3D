#!/usr/bin/env bash
# Crash-landing intro + magnet gauntlets (sneed 2026-12-09): 2 Neon high assets. Git Bash on the PC. Logs in the repo root.
cd "$(dirname "$0")/.."
OUT=/c/Users/thill/OneDrive/Documents/Rimworld3D/neon_test MODEL=gemini-4-neon-high JOBS=2 \
  nohup tools/neon_assets/run_neon_assets.sh LandingPod Gun_MagnetGauntlets > magnet_pod_neon.log 2>&1 &
echo started
