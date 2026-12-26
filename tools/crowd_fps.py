#!/usr/bin/env python3
"""Times the 100 against 100 battle with parts of the crowd drawing switched on and off (docs/design/crowd-fps.md).

One build, the same fight every time (-BattleSeed), one row per switch: fps, game thread, render thread, GPU, and where
the crowd's share of the game thread went (the RimCrowd columns of Unreal's CSV profiler). PC only, from a built checkout:

    python tools\\crowd_fps.py              # all runs, about 20 minutes, drawn offscreen, no windows
    python tools\\crowd_fps.py --only old new
    python tools\\crowd_fps.py --dry-run    # print the commands

Results: game\\Saved\\Smoke\\crowd_fps.json and .md, each run's battle.json and screenshot in game\\Saved\\Smoke\\crowd_fps\\.
"""
import argparse
import csv
import json
import shutil
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SAVED = REPO / "game" / "Saved"
NO_WINDOW = 0x08000000

# name, console variables, what the difference tells
RUNS = [
    ("old", "Pawns.CrowdSavings=0", "everything worked out every frame, as before"),
    ("new", "", "the savings (against old: what they gave)"),
    ("far", "Pawns.BigCrowd=0", "faraway people drawn as fully as near ones (against new: what the big crowd rule gives)"),
    ("mannequins", "Pawns.RandomPeople=0", "no MakeHuman bodies or clothes (against new: all they cost)"),
    ("no bends", "Garments.Bends=0", "clothes without bend shapes (against new)"),
    ("no faces", "Pawns.LiveFace=0", "still faces (against new)"),
    ("no shadows", "ShowFlag.DynamicShadows=0", "no shadows at all (against new: what they cost)"),
    ("no bodies", "ShowFlag.SkeletalMeshes=0", "bodies and clothes posed but not drawn (against new: the drawing itself)"),
    ("new again", "", "against new: how far two equal runs differ"),
]


def crowd_columns(path):
    """Mean of each RimCrowd column (ms a frame) in a CSV profile, the first 300 frames left out."""
    with open(path, newline="", encoding="utf-8", errors="replace") as f:
        rows = list(csv.reader(f))
    head = next((r for r in rows if any(c.startswith("RimCrowd/") for c in r)), None)
    if head is None:
        return {}
    wanted = {i: c.split("/", 1)[1] for i, c in enumerate(head) if c.startswith("RimCrowd/")}
    sums, count = dict.fromkeys(wanted.values(), 0.0), 0
    frames = [r for r in rows if r is not head and len(r) >= max(wanted) + 1 and not any(c.startswith("RimCrowd/") for c in r)]
    for row in frames[300:] if len(frames) > 600 else frames:
        try:
            values = {name: float(row[i] or 0) for i, name in wanted.items()}
        except ValueError:
            continue
        count += 1
        for name, value in values.items():
            sums[name] += value
    return {name: total / count for name, total in sums.items()} if count else {}


def table(results):
    parts = sorted({p for r in results for p in r["crowd"]})
    head = ["run", "fps", "p95 frame", "game thread", "render thread", "GPU"] + parts
    lines = ["| " + " | ".join(head) + " |", "|" + "---|" * len(head)]
    for r in results:
        cells = [r["name"]] + [f"{r[k]:.1f}" for k in ("avgFps", "p95FrameMs", "medianGameThreadMs", "medianRenderThreadMs", "medianGpuMs")]
        cells += [f"{r['crowd'][p]:.2f}" if p in r["crowd"] else "" for p in parts]
        lines.append("| " + " | ".join(cells) + " |")
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--only", nargs="+", choices=[r[0] for r in RUNS])
    ap.add_argument("--seed", type=int, default=4242)
    ap.add_argument("--resolution", default="2560x1440")
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()
    out = SAVED / "Smoke" / "crowd_fps"
    results, failed = [], []
    for name, cvars, tells in RUNS:
        if args.only and name not in args.only:
            continue
        cmd = ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(REPO / "tools" / "smoke.ps1"), "-Test", "battle", "-NoBuild",
               "-Force", "-Resolution", args.resolution, f"-BattleSeed={args.seed}", "-BattleCsv"]
        if cvars:
            cmd.append(f"-BattleCvars={cvars}")
        print(f"{name}: {tells}", flush=True)
        if args.dry_run:
            print("  " + " ".join(cmd))
            continue
        result = SAVED / "Smoke" / "battle.json"
        result.unlink(missing_ok=True)
        started = time.time()
        subprocess.run(cmd, creationflags=NO_WINDOW if sys.platform == "win32" else 0, check=False)
        if not result.exists():
            failed.append(name)
            print(f"  {name}: no result")
            continue
        data = json.loads(result.read_text(encoding="utf-8"))
        folder = out / name.replace(" ", "_")
        shutil.rmtree(folder, ignore_errors=True)
        folder.mkdir(parents=True)
        shutil.copy(result, folder)
        shot = SAVED / "Smoke" / "battle" / "battle.png"
        if shot.exists():
            shutil.copy(shot, folder)
        # The battle notes each variable it set: a run where one did not arrive would time the wrong thing.
        arrived = not cvars or any("set to" in n and cvars.split("=")[0] in n for n in data.get("notes", []))
        if data["status"] != "pass" or not arrived:
            failed.append(name if arrived else f"{name} ({cvars} did not reach the game)")
        profiles = [p for p in (SAVED / "Profiling" / "CSV").glob("**/*.csv") if p.stat().st_mtime >= started]
        crowd = crowd_columns(max(profiles, key=lambda p: p.stat().st_mtime)) if profiles else {}
        if data["phases"]:
            results.append({"name": name, "cvars": cvars, "resolution": data.get("resolution"), "crowd": crowd, **data["phases"][0]})
    if args.dry_run:
        return 0
    text = table(results)
    print(text)
    (SAVED / "Smoke" / "crowd_fps.json").write_text(json.dumps(results, indent=1), encoding="utf-8")
    (SAVED / "Smoke" / "crowd_fps.md").write_text(text, encoding="utf-8")
    if failed:
        print("failed: " + ", ".join(failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
