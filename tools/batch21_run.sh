#!/usr/bin/env bash
# Batch 21 (sneed 2026-12-06): 3 Neon high vehicles (motorcycle, buggy, technical) + 8 Codex Sol high (toolkit + its
# tools, bookcase, book, Game of Ur table, small altar, ideogram). Git Bash on the PC. Logs in the repo root.
cd "$(dirname "$0")/.."
OUT=/c/Users/thill/OneDrive/Documents/Rimworld3D/neon_test MODEL=gemini-4-neon-high JOBS=3 \
  nohup tools/neon_assets/run_neon_assets.sh Vehicle_Motorcycle Vehicle_Buggy Vehicle_Technical > batch21_neon.log 2>&1 &
CODEX_MODEL=gpt-6.2-sol CODEX_EFFORT=high JOBS=4 nohup tools/codex_assets/run_codex_assets.sh \
  ToolkitTools_Build ToolkitTools_Field Toolkit Bookcase GameOfUrBoard AltarSmall Ideogram Book > batch21_codex.log 2>&1 &
echo started
