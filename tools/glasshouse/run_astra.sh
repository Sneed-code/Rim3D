#!/usr/bin/env bash
# Runs the glass house briefs on sneed's PC (tools/glasshouse/README.md). Git Bash, from run_astra.ps1.
#   WHAT=astra OUT=<folder> run_astra.sh Name ...  (copied from tools/wallkits/run_walls.sh)
# Neon: gemini-4-neon-high through the Antigravity CLI (agy), 4 at a time. Astra: gpt-6.3-astra, reasoning high,
# 2 at a time; a run whose header names another model is stopped at once (sneed 2026-12-12: never another model).
# A kit whose folder already has contact_sheet.jpg is skipped. Each run: OUT/<Name>/ (BRIEF.md, the log, the outputs),
# times in OUT/<Name>/times.txt, Astra token use in OUT/cost.txt.
set -u
export MSYS_NO_PATHCONV=1
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${OUT:-/c/Users/thill/OneDrive/Documents/ChatGPT/Models/Rim3D_Codex/_glass}"
WHAT="${WHAT:-neon}"
mkdir -p "$OUT"
if [ "$WHAT" = neon ]; then
  JOBS="${JOBS:-4}"
  AGY="${AGY:-}"
  for c in "$LOCALAPPDATA/agy/bin/agy.exe" "/c/Users/thill/AppData/Local/Packages/Claude_pzs8sxrjxfjjc/LocalCache/Local/agy/bin/agy.exe" "/c/Users/thill/AppData/Local/agy/bin/agy.exe"; do
    [ -z "$AGY" ] && [ -f "$c" ] && AGY="$c"
  done
  [ -n "$AGY" ] || { echo "no agy.exe found"; exit 4; }
  echo "agy: $AGY"
else
  JOBS="${JOBS:-3}"
  CODEX="${CODEX:-codex}"
fi
PROMPT_TAIL="Look at concept.png. Deliver every file the brief lists (pieces, textures, pieces.json or sounds.json, the previews, contact_sheet.jpg and README.md) and do the self-critique improvement pass."
run_one() {
  local name="$1" dir="$OUT/$1"
  mkdir -p "$dir"
  if [ -f "$dir/contact_sheet.jpg" ]; then echo "skip $name (done)"; return; fi
  cp "$HERE/briefs/$name.md" "$dir/BRIEF.md"
  cp "$HERE/concept.png" "$dir/concept.png" 2>/dev/null
  local t0=$(date +%s)
  echo "start $name $(date +%H:%M:%S)" | tee -a "$dir/times.txt"
  local ask="Read BRIEF.md in this folder and make what it describes, start to finish, fully autonomously (nobody will answer questions). The name is $name. Work only inside this folder. Run Blender only in background mode: blender -b --factory-startup -P script.py (Blender is under C:\\Program Files\\Blender Foundation\\). $PROMPT_TAIL"
  if [ "$WHAT" = neon ]; then
    ( cd "$dir" && "$AGY" --model gemini-4-neon-high --sandbox --dangerously-skip-permissions --output-format json -p "$ask" \
      </dev/null > neon.log 2> neon.err.log )
    local rc=$?
  else
    "$CODEX" exec --skip-git-repo-check --sandbox workspace-write -m gpt-6.3-astra -c 'model_reasoning_effort="high"' -C "$(cygpath -w "$dir")" "$ask" \
      </dev/null > "$dir/codex.log" 2>&1 &
    local pid=$! i=0 hdr=""
    while [ $i -lt 120 ] && kill -0 $pid 2>/dev/null; do
      hdr="$(tr -d '\000' < "$dir/codex.log" 2>/dev/null | grep -a -m1 '^model:' | tr -d '\r')"
      [ -n "$hdr" ] && break
      sleep 1; i=$((i + 1))
    done
    if [ "$hdr" != "model: gpt-6.3-astra" ]; then
      kill $pid 2>/dev/null; taskkill //F //T //PID "$(cat /proc/$pid/winpid 2>/dev/null)" >/dev/null 2>&1
      echo "STOPPED $name: run header '$hdr' is not 'model: gpt-6.3-astra'" | tee -a "$dir/times.txt"
      return
    fi
    wait $pid
    local rc=$?
    local tok="$(tr -d '\000\r' < "$dir/codex.log" | grep -a -A1 -i 'tokens used' | tail -1)"
    echo "$name model=gpt-6.3-astra effort=high minutes=$(( ($(date +%s) - t0) / 60 )) tokens=$tok exit=$rc" >> "$OUT/cost.txt"
  fi
  echo "end $name $(date +%H:%M:%S) exit $rc min=$(( ($(date +%s) - t0) / 60 )) sheet=$([ -f "$dir/contact_sheet.jpg" ] && echo yes || echo NO)" | tee -a "$dir/times.txt"
}
for n in "$@"; do
  while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do wait -n; done
  run_one "$n" &
  sleep 8
done
wait
echo "all done $WHAT $(date +%H:%M:%S)"
