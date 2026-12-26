#!/usr/bin/env python3
"""Runs the Shop Row kit's Astra jobs (briefs/SR_*.md) on a cloud container, 2 at a time, SR_1 before the jobs that
need its material library (docs/design/shop-row.md).

    python3 -I tools/shoprow/cloud_jobs.py <root>          job folders go to <root>/<Job>

Each job folder gets BRIEF.md = briefs/_shared rules (astra_backlog) + _shoprow.md + the job's brief + a note on this
machine; run_astra_cloud.py appends the final-quality rules, runs Codex (gpt-6.3-astra HIGH) and writes the ledger.
"""
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parent
ORDER = ["SR_1", "SR_6", "SR_2", "SR_3", "SR_4", "SR_5"]
NEEDS_LIBRARY = {"SR_2", "SR_3", "SR_4", "SR_5"}
SLOTS = 2
MACHINE = """
## This machine (wins over the shared rules above where they differ)
A Linux cloud container: 4 CPU cores, no GPU, 15 GB RAM, another Astra job runs beside you. `blender` on PATH runs
Blender 5.3 headless (`blender -b -P script.py -- args`); there are no windows here, so ignore the Windows
no-window rules. Cycles on CPU: about 40 s per 1024 px image at 128 samples, so render the contact sheet at sensible
sizes and use OIDN denoising. Keep peak RAM under 6 GB.
"""


def makeBrief(root, job):
    work = root / job
    work.mkdir(parents=True, exist_ok=True)
    shared = (TOOLS / "astra_backlog" / "briefs" / "_shared.md").read_text(encoding="utf-8")
    text = "\n\n".join([shared.strip(), (HERE / "briefs" / "_shoprow.md").read_text(encoding="utf-8").strip(),
                        (HERE / "briefs" / f"{job}.md").read_text(encoding="utf-8").strip(), MACHINE.strip()])
    if not (work / "DONE.txt").exists():
        (work / "BRIEF.md").write_text(text + "\n", encoding="utf-8")
    return work


def libraryReady(root):
    lib = root / "SR_1"
    return (lib / "DONE.txt").exists() and (lib / "SR_Library.blend").exists()


def copyLibrary(root, work):
    lib = root / "SR_1"
    shutil.copy2(lib / "SR_Library.blend", work / "SR_Library.blend")
    if (lib / "textures").is_dir():
        shutil.copytree(lib / "textures", work / "textures", dirs_exist_ok=True)


def main():
    root = Path(sys.argv[1]).resolve()
    waiting = list(ORDER)
    running = {}
    while waiting or running:
        for job, p in list(running.items()):
            if p.poll() is not None:
                print(f"{time.strftime('%H:%M:%S')} {job} finished, exit {p.returncode}", flush=True)
                del running[job]
        for job in list(waiting):
            if len(running) >= SLOTS:
                break
            if job in NEEDS_LIBRARY and not libraryReady(root):
                if (root / "SR_1" / "DONE.txt").exists():  # SR_1 ended without a library: run without it
                    print(f"{job}: SR_1 made no SR_Library.blend; running without it", flush=True)
                else:
                    continue
            work = makeBrief(root, job)
            if job in NEEDS_LIBRARY and libraryReady(root):
                copyLibrary(root, work)
            waiting.remove(job)
            log = open(work / "runner.log", "a", encoding="utf-8")
            running[job] = subprocess.Popen([sys.executable, "-I", str(HERE / "run_astra_cloud.py"), job, "--root", str(root),
                                             "--want", f"{job}.glb", "manifest.json", "contact_sheet.jpg", "REPORT.md"],
                                            stdout=log, stderr=subprocess.STDOUT)
            print(f"{time.strftime('%H:%M:%S')} started {job}", flush=True)
        time.sleep(20)
    print("all jobs done", flush=True)


if __name__ == "__main__":
    main()
