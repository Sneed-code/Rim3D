#!/usr/bin/env bash
# Combat motion pass with Codex Astra 6.3 (sneed 2026-12-14). Git Bash on sneed's PC, started by run.ps1:
#   CODEX=<codex.exe as /c/...> CODEX_EFFORT=high BRANCH=claude/project-thread-tob2st run.sh melee hold_spray hits
# Each area gets its own clone C:/Dev/Rim3D-astra-<area> (branch astra-<area> from BRANCH) and runs one Astra job in it
# with BRIEF = _rules.md + <area>.md. Results go to OUT/<area>/: <area>.patch (git diff from the start), astra_out/*
# (REPORT.md, previews), codex.log. Only gpt-6.3-astra: a run whose header names another model is stopped at once.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${OUT:-/c/Users/thill/OneDrive/Documents/ChatGPT/Models/Rim3D_Codex/_combat}"
CODEX="${CODEX:-codex}"
MODEL="gpt-6.3-astra"
EFFORT="${CODEX_EFFORT:-high}"
BRANCH="${BRANCH:-claude/project-thread-tob2st}"
REPO="https://github.com/sneed-code/rim3d.git"
mkdir -p "$OUT"

run_area() {
  local area="$1" clone="/c/Dev/Rim3D-astra-$1" out="$OUT/$1"
  mkdir -p "$out"
  if [ -f "$out/$area.patch" ]; then echo "skip $area (done)"; return; fi
  if [ ! -d "$clone/.git" ]; then
    git clone -q --reference /c/Dev/Rim3D --branch "$BRANCH" --single-branch "$REPO" "$clone" || { echo "clone failed $area"; return; }
  fi
  git -C "$clone" checkout -q -B "astra-$area"
  local base; base="$(git -C "$clone" rev-parse HEAD)"
  echo "$base" > "$out/base.txt"
  grep -qx "astra_out/" "$clone/.git/info/exclude" 2>/dev/null || echo "astra_out/" >> "$clone/.git/info/exclude"
  grep -qx "build/" "$clone/.git/info/exclude" 2>/dev/null || echo "build/" >> "$clone/.git/info/exclude"
  mkdir -p "$clone/astra_out"
  { cat "$HERE/_rules.md"; echo; echo "---"; echo; cat "$HERE/$area.md"; } > "$clone/astra_out/BRIEF.md"
  echo "start $area $(date +%H:%M:%S) base $base"
  local t0; t0=$(date +%s)
  "$CODEX" exec --skip-git-repo-check --sandbox workspace-write -m "$MODEL" -c "model_reasoning_effort=\"$EFFORT\"" -C "$(cygpath -w "$clone")" \
    "Read astra_out/BRIEF.md in this repo (the rules for every job, then your area) and do the whole job it describes, start to finish, fully autonomously: nobody will answer questions. Commit your work on the current branch (do not push), write astra_out/REPORT.md and the previews, and do the self-critique pass before you finish." \
    </dev/null > "$out/codex.log" 2>&1 &
  local pid=$! i=0 hdr=""
  while [ $i -lt 120 ] && kill -0 $pid 2>/dev/null; do
    hdr="$(tr -d '\000' < "$out/codex.log" 2>/dev/null | grep -a -m1 '^model:' | tr -d '\r')"
    [ -n "$hdr" ] && break
    sleep 1; i=$((i + 1))
  done
  if [ "$hdr" != "model: $MODEL" ]; then
    kill $pid 2>/dev/null; taskkill //F //T //PID "$(cat /proc/$pid/winpid 2>/dev/null)" >/dev/null 2>&1
    echo "STOPPED $area: run header '$hdr' is not 'model: $MODEL'"
    return
  fi
  wait $pid
  local rc=$?
  # Anything Astra left uncommitted is kept too.
  git -C "$clone" add -A >/dev/null 2>&1
  git -C "$clone" -c user.name="Astra (Codex)" -c user.email="astra@localhost" commit -q -m "Astra $area: uncommitted rest" >/dev/null 2>&1
  git -C "$clone" diff "$base" HEAD > "$out/$area.patch"
  git -C "$clone" log --oneline "$base..HEAD" > "$out/commits.txt"
  cp -r "$clone/astra_out/." "$out/" 2>/dev/null
  echo "end $area $(date +%H:%M:%S) exit $rc min=$(( ($(date +%s) - t0) / 60 )) patch=$(wc -l < "$out/$area.patch") lines report=$([ -f "$out/REPORT.md" ] && echo yes || echo NO)"
}

areas=("$@"); [ ${#areas[@]} -eq 0 ] && areas=(melee hold_spray hits)
for a in "${areas[@]}"; do run_area "$a" & sleep 20; done
wait
echo "all done $(date +%H:%M:%S)"
