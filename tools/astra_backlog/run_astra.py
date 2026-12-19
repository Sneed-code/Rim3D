#!/usr/bin/env python3
"""One Astra backlog job on sneed's PC (a side-lane PC queue job): runs Codex Astra 6.3 HIGH on the job
folder's BRIEF.md (with the final-quality rules appended), keeps it and its Blender at below-normal priority, prints a line every few minutes (the queue's
watchdog wants signs of life), then appends one line to the ledger (time, tokens, outputs) so sneed can see speed-ups.

    python run_astra.py <Job> [--want a.glb b.json ...]     job folder = <root>\\<Job> (BRIEF.md and inputs in it)
    python run_astra.py --report                              print the ledger

sneed's rules: model gpt-6.3-astra ONLY, never fall back (a wrong model is killed at once); HIGH effort for art
(sneed 2026-12-15: "do high. i want perfection"); one complete brief, no probe or follow-up runs, but the job itself
iterates until final quality (astra_final_quality.md, kept beside this script). Plain Python 3 standard library.
"""
import argparse
import csv
import glob
import os
import re
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path

ROOT = Path(r"C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex\_backlog")
MODEL = "gpt-6.3-astra"
EFFORT = "high"
MIN_CLI = (0, 177, 1)
BELOW_NORMAL = 0x00004000
NO_WINDOW = 0x08000000
LEDGER_COLS = ["job", "model", "effort", "started", "ended", "minutes", "tokens", "exit", "outputs", "missing"]
QUALITY_NAME = "astra_final_quality.md"
QUALITY_MARK = "# FINAL QUALITY: how every Astra/Neon art job works"
# Sentences older briefs carried that made Astra rush (sneed rejected the results); removed from any BRIEF.md.
RUSH = [(r" ?A complete (job|batch|kit) at slightly lower detail beats a perfect half\.", ""),
        (r"## Quality loop \(do it once\)", "## Quality loop (see FINAL QUALITY: repeat while flaws remain)"),
        (r",? in one pass, then stop", ""), (r"\s+in this (ONE|one)\s+run", ""),
        (r"\[Codex Astra 6\.3,? medium", "[Codex Astra 6.3 HIGH")]


def say(work, text):
    line = f"{datetime.now():%Y-%m-%d %H:%M:%S} {text}"
    print(line, flush=True)
    with open(work / "progress.txt", "a", encoding="utf-8") as f:
        f.write(line + "\n")


def qualityRules():
    for d in (Path(__file__).resolve().parent, Path(__file__).resolve().parent.parent, ROOT):
        if (d / QUALITY_NAME).exists():
            return (d / QUALITY_NAME).read_text(encoding="utf-8")
    return None


def prepareBrief(work):
    """Drops the old rush sentences from BRIEF.md and appends the current final-quality rules (replacing an older copy)."""
    path = work / "BRIEF.md"
    text = path.read_text(encoding="utf-8", errors="replace")
    new = text
    for pat, rep in RUSH:
        new = re.sub(pat, rep, new)
    rules = qualityRules()
    if not rules:
        return False
    if QUALITY_MARK in new:  # replace an older copy of the rules (they were appended last) with the current one
        new = new[:new.index(QUALITY_MARK)]
    new = new.rstrip() + "\n\n" + rules
    if new != text:
        path.write_text(new, encoding="utf-8")
    return True


def findCodex():
    pats = [os.path.expandvars(r"%LOCALAPPDATA%\OpenAI\Codex\bin\*\codex.exe")]
    found = sorted((p for pat in pats for p in glob.glob(pat)), key=os.path.getmtime, reverse=True)
    return found[0] if found else None


def cliVersion(exe):
    try:
        out = subprocess.run([exe, "--version"], capture_output=True, text=True, timeout=60,
                             creationflags=NO_WINDOW).stdout
    except (OSError, subprocess.TimeoutExpired):
        return None
    m = re.search(r"(\d+)\.(\d+)\.(\d+)", out or "")
    return tuple(int(x) for x in m.groups()) if m else None


def lowerBlender():
    """Blender started by Codex runs below normal priority too (best effort, Windows only)."""
    if os.name != "nt":
        return
    subprocess.run(["powershell", "-NoProfile", "-Command",
                    "Get-Process blender -ErrorAction SilentlyContinue | ForEach-Object { try { if ($_.PriorityClass "
                    "-notin 'BelowNormal','Idle') { $_.PriorityClass = 'BelowNormal' } } catch {} }"],
                   capture_output=True, timeout=60, creationflags=NO_WINDOW)


def tokensUsed(*logs):
    """The last 'tokens used' figure Codex printed (same line or the next one), as an int, or None."""
    best = None
    for log in logs:
        try:
            lines = Path(log).read_text(encoding="utf-8", errors="replace").splitlines()
        except OSError:
            continue
        for i, line in enumerate(lines):
            if "tokens used" in line.lower():
                tail = line.lower().split("tokens used", 1)[1] + " " + (lines[i + 1] if i + 1 < len(lines) else "")
                m = re.search(r"\d[\d,]*", tail)
                if m:
                    best = int(m.group(0).replace(",", ""))
    return best


def ledgerAdd(row):
    path = ROOT / "ledger.csv"
    new = not path.exists()
    with open(path, "a", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=LEDGER_COLS)
        if new:
            w.writeheader()
        w.writerow(row)


def report():
    path = ROOT / "ledger.csv"
    if not path.exists():
        print("no Astra backlog runs yet")
        return
    rows = list(csv.DictReader(open(path, encoding="utf-8")))
    print(f"{'job':28} {'ended':16} {'min':>5} {'tokens':>9} {'exit':>4}  outputs")
    for r in rows:
        print(f"{r['job'][:28]:28} {r['ended'][:16]:16} {r['minutes']:>5} {r['tokens'] or '?':>9} {r['exit']:>4}  "
              f"{r['outputs']}{'  MISSING ' + r['missing'] if r['missing'] else ''}")


def main(argv=None):
    global ROOT
    ap = argparse.ArgumentParser()
    ap.add_argument("job", nargs="?")
    ap.add_argument("--want", nargs="*", default=["contact_sheet.jpg", "REPORT.md"])
    ap.add_argument("--report", action="store_true")
    ap.add_argument("--root", default=None)
    ap.add_argument("--part", type=int, default=0,
                    help="run part k of a split job: BRIEF_P<k>.md becomes BRIEF.md, DONE_P<k>.txt marks it done")
    a = ap.parse_args(argv)
    if a.root:
        ROOT = Path(a.root)
    if a.report:
        return report()
    if not a.job:
        sys.exit("give the job name")
    work = ROOT / a.job
    done = work / (f"DONE_P{a.part}.txt" if a.part else "DONE.txt")
    name = f"{a.job}_P{a.part}" if a.part else a.job
    if a.part:
        src = work / f"BRIEF_P{a.part}.md"
        if not src.exists():
            print(f"no brief at {src}; stopping", flush=True)
            return 4
        if not done.exists():
            (work / "BRIEF.md").write_text(src.read_text(encoding="utf-8"), encoding="utf-8")
    if not (work / "BRIEF.md").exists():
        print(f"no brief at {work / 'BRIEF.md'}; stopping", flush=True)
        return 4
    if done.exists():
        print(f"{name} already ran ({done.name}); delete it to run again", flush=True)
        return 0
    if not prepareBrief(work):
        say(work, f"no {QUALITY_NAME} beside run_astra.py; stopping")
        return 4
    exe = findCodex()
    if not exe:
        say(work, "no Codex app CLI found; stopping")
        return 4
    ver = cliVersion(exe)
    if not ver or ver < MIN_CLI:
        say(work, f"Codex CLI {ver} older than {MIN_CLI}; stopping")
        return 4
    (work / "empty.txt").write_text("", encoding="ascii")
    log, err = work / "run.log", work / "run.err"
    prompt = ("Read BRIEF.md in this folder and do everything it says. Work to final quality: build, then refine "
              "with the critique passes in its FINAL QUALITY section (A, B, C; D and E only for a fault still visible or "
              "functional; cap 5) until there are no visible flaws, then stop.")
    t0 = time.time()
    started = datetime.now()
    say(work, f"start {name}: {exe} {'.'.join(map(str, ver))}, model {MODEL} {EFFORT}")
    with open(log, "w", encoding="utf-8") as out, open(err, "w", encoding="utf-8") as er, \
            open(work / "empty.txt", "rb") as nul:
        p = subprocess.Popen([exe, "exec", "--skip-git-repo-check", "--sandbox", "workspace-write", "-m", MODEL,
                              "-c", f'model_reasoning_effort="{EFFORT}"', "-C", str(work), prompt],
                             stdin=nul, stdout=out, stderr=er, cwd=str(work),
                             # RIM3D_HIDE_CONSOLES: the queue's usercustomize.py hides the windows of Blender that
                             # Codex's Python scripts start, also when this runs outside the queue.
                             env=dict(os.environ, RIM3D_HIDE_CONSOLES="1"),
                             creationflags=(BELOW_NORMAL | NO_WINDOW) if os.name == "nt" else 0)
    # Header check: the log must name gpt-6.3-astra; anything else is killed at once (never fall back).
    ok = False
    for _ in range(60):
        if p.poll() is not None:
            break
        time.sleep(2)
        head = ""
        for f in (log, err):
            try:
                head += "\n".join(Path(f).read_text(encoding="utf-8", errors="replace").splitlines()[:40])
            except OSError:
                pass
        m = re.search(r"model:\s*(\S+)", head)
        if m:
            if m.group(1) != MODEL:
                say(work, f"wrong model {m.group(1)}; killed")
                subprocess.run(["taskkill", "/T", "/F", "/PID", str(p.pid)], capture_output=True)
                return 5
            ok = True
            break
    if not ok and p.poll() is None:
        say(work, "no model header in 2 min; killed")
        subprocess.run(["taskkill", "/T", "/F", "/PID", str(p.pid)], capture_output=True)
        return 5
    say(work, f"model ok ({MODEL})")
    last = 0.0
    while p.poll() is None:
        lowerBlender()
        if time.time() - last > 300:  # a sign of life for the queue's watchdog
            last = time.time()
            try:
                size = log.stat().st_size // 1024
            except OSError:
                size = 0
            say(work, f"running {int((time.time() - t0) / 60)} min, log {size} KB")
        time.sleep(30)
    mins = round((time.time() - t0) / 60, 1)
    have = [w for w in a.want if (work / w).exists()]
    miss = [w for w in a.want if w not in have]
    tok = tokensUsed(log, err)
    say(work, f"astra done exit {p.returncode} in {mins} min, tokens {tok}; have {have}; missing {miss}")
    ledgerAdd({"job": name, "model": MODEL, "effort": EFFORT, "started": f"{started:%Y-%m-%d %H:%M}",
               "ended": f"{datetime.now():%Y-%m-%d %H:%M}", "minutes": mins, "tokens": tok or "",
               "exit": p.returncode, "outputs": " ".join(have), "missing": " ".join(miss)})
    done.write_text(f"exit {p.returncode}, {mins} min, tokens {tok}\n", encoding="utf-8")
    return 0 if p.returncode == 0 and not miss else 1


if __name__ == "__main__":
    sys.exit(main() or 0)
