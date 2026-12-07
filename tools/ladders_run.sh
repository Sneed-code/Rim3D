#!/usr/bin/env bash
# Wall ladders and the welding mask (sneed 2026-12-07): Codex GPT 6.2 Sol high. Git Bash on the PC. Log in the repo root.
cd "$(dirname "$0")/.."
CODEX_MODEL=gpt-6.2-sol CODEX_EFFORT=high JOBS=3 nohup tools/codex_assets/run_codex_assets.sh \
  WallLadderSteel WallLadderWood WeldingMask > ladders_codex.log 2>&1 &
echo started
