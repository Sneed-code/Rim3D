#!/usr/bin/env bash
# Re-rig the existing mechs with the Codex CLI (sneed 2026-12-12: try OpenAI's Astra 6.3 at medium effort). Git Bash on
# sneed's PC, run as a pcqueue job:
#   CODEX_MODEL=gpt-6.3-astra CODEX_EFFORT=medium JOBS=3 tools/codex_assets/rerig/run_rerig.sh [Mech_Name ...]
# Each machine gets OUT/_rerig/<Name>/ with src/ (a copy of OUT/<Name>, the model the game uses now), BRIEF.md
# (_rerig.md + the machine's game wiring from make_briefs.py) and codex.log. A folder whose contact_sheet.jpg exists is
# skipped. The game's own Rim3D_Codex/<Name>/ is never touched here: the thread checks the results and copies them in.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${OUT:-/c/Users/thill/OneDrive/Documents/ChatGPT/Models/Rim3D_Codex}"
RR="$OUT/_rerig"
JOBS="${JOBS:-3}"
CODEX="${CODEX:-codex}"
# Only gpt-6.3-astra (sneed 2026-12-12): no default, no fallback; codex exec fails on its own if the CLI refuses it.
[ "${CODEX_MODEL:-}" = "gpt-6.3-astra" ] || { echo "CODEX_MODEL must be gpt-6.3-astra (got '${CODEX_MODEL:-}')"; exit 4; }
MODEL_ARGS=(-m "$CODEX_MODEL")
[ -n "${CODEX_EFFORT:-}" ] && MODEL_ARGS+=(-c "model_reasoning_effort=\"$CODEX_EFFORT\"")
mkdir -p "$RR/_briefs"
python "$HERE/make_briefs.py" "$RR/_briefs" "$@" || exit 2
names=("$@")
if [ ${#names[@]} -eq 0 ]; then for f in "$RR/_briefs"/*.md; do names+=("$(basename "$f" .md)"); done; fi

run_one() {
  local name="$1" dir="$RR/$1"
  mkdir -p "$dir/src"
  if [ -f "$dir/contact_sheet.jpg" ]; then echo "skip $name (done)"; return; fi
  for f in "$OUT/$name"/*; do
    case "$(basename "$f")" in neon*.log|codex.log|BRIEF.md|reference.png) ;; *) [ -f "$f" ] && cp -n "$f" "$dir/src/" ;; esac
  done
  { sed "s/<Name>/$name/g" "$HERE/_rerig.md"; echo; echo "---"; echo; cat "$RR/_briefs/$name.md"; } > "$dir/BRIEF.md"
  echo "start $name $(date +%H:%M:%S)"
  local t0=$(date +%s)
  "$CODEX" exec --skip-git-repo-check --sandbox workspace-write "${MODEL_ARGS[@]}" -C "$dir" \
    "Read BRIEF.md in this folder and re-rig the machine it describes, start to finish, fully autonomously (nobody will answer questions). The machine is $name; its current files are in src/. Deliver every file the brief lists (the GLB, rig.json, rig_report.json, the previews, contact_sheet.jpg and README.md) and do the self-critique improvement pass." \
    </dev/null > "$dir/codex.log" 2>&1 &
  local pid=$!
  # The run header must say the model we asked for; anything else is stopped at once (sneed 2026-12-12).
  local i=0 hdr=""
  while [ $i -lt 90 ] && kill -0 $pid 2>/dev/null; do
    hdr="$(tr -d '\000' < "$dir/codex.log" 2>/dev/null | grep -a -m1 '^model:' | tr -d '\r')"
    [ -n "$hdr" ] && break
    sleep 1; i=$((i + 1))
  done
  if [ "$hdr" != "model: $CODEX_MODEL" ]; then
    kill $pid 2>/dev/null; taskkill //F //T //PID "$(cat /proc/$pid/winpid 2>/dev/null)" >/dev/null 2>&1
    echo "STOPPED $name: run header '$hdr' is not 'model: $CODEX_MODEL'"
    return
  fi
  wait $pid
  local rc=$?
  echo "end $name $(date +%H:%M:%S) exit $rc min=$(( ($(date +%s) - t0) / 60 )) sheet=$([ -f "$dir/contact_sheet.jpg" ] && echo yes || echo NO) glb=$([ -f "$dir/$name.glb" ] && echo yes || echo NO)"
}

for n in "${names[@]}"; do
  while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do wait -n; done
  run_one "$n" &
  sleep 5
done
wait
echo "all done $(date +%H:%M:%S)"
