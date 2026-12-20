#!/usr/bin/env bash
# Astra mech remake (thread vd8uyh): Git Bash on sneed's PC, started by mechs_job.ps1.
#   CODEX=<codex.exe bash path> CODEX_MODEL=gpt-6.3-astra CODEX_EFFORT=medium JOBS=3 run_mechs.sh Name ...
# Each machine works in OUT/_mechs/<Name>/ (BRIEF.md = _mech_common.md + <Name>.md, ref.png, scene.jpg, src/, raw/).
# The game's own Rim3D_Codex/<Name>/ is never touched here. A folder whose contact_sheet.jpg exists is skipped.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${OUT:-/c/Users/thill/OneDrive/Documents/ChatGPT/Models/Rim3D_Codex}"
AS="$OUT/_mechs"
JOBS="${JOBS:-3}"
CODEX="${CODEX:-codex}"
# Only gpt-6.3-astra (sneed 2026-12-12): no default, no fallback.
[ "${CODEX_MODEL:-}" = "gpt-6.3-astra" ] || { echo "CODEX_MODEL must be gpt-6.3-astra (got '${CODEX_MODEL:-}')"; exit 4; }
MODEL_ARGS=(-m "$CODEX_MODEL" -c "model_reasoning_effort=\"${CODEX_EFFORT:-medium}\"")

run_one() {
  local name="$1" dir="$AS/$1"
  if [ -f "$dir/contact_sheet.jpg" ]; then echo "skip $name (done)"; return; fi
  { cat "$HERE/_mech_common.md"; echo; echo "---"; echo; cat "$HERE/briefs/$name.md"; } | sed "s/<Name>/$name/g" > "$dir/BRIEF.md"
  echo "start $name $(date +%H:%M:%S)"
  local t0=$(date +%s)
  "$CODEX" exec --skip-git-repo-check --sandbox workspace-write "${MODEL_ARGS[@]}" -C "$dir" \
    "Read BRIEF.md in this folder and make the war machine it describes, start to finish, fully autonomously (nobody will answer questions). The machine is $name; ref.png and scene.jpg are its reference, src/ is the old model and its game contract. Deliver every file the brief lists (GLB, Textures, Sounds, manifest.json, rig.json, contact_sheet.jpg, clips_sheet.jpg, REPORT.md) and do the self-check and the improvement pass." \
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
  local rc=$? min=$(( ($(date +%s) - t0) / 60 ))
  local tok="$(tr -d '\000\r' < "$dir/codex.log" | grep -a -A1 -i 'tokens used' | tail -1)"
  echo "$name model=$CODEX_MODEL effort=${CODEX_EFFORT:-medium} minutes=$min tokens=$tok exit=$rc" >> "$AS/cost.txt"
  echo "end $name $(date +%H:%M:%S) exit $rc min=$min tokens=$tok sheet=$([ -f "$dir/contact_sheet.jpg" ] && echo yes || echo NO) glb=$([ -f "$dir/$name.glb" ] && echo yes || echo NO)"
}

for n in "$@"; do
  while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do wait -n; done
  run_one "$n" &
  sleep 20
done
wait
echo "all done $(date +%H:%M:%S)"
