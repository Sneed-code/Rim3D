#!/usr/bin/env python3
"""Runs the piece jobs that Astra's street design job (UR_0) planned, 2 at a time, on a cloud container.

    python3 -I tools/urbstreet/run_jobs.py <root>      (UR_0's output is <root>/UR_0; jobs go to <root>/<Job>)

Order and library needs come from <root>/UR_0/jobs/jobs.json ([{"job": "UR_1", "needsLibrary": false}, ...]); the
library job is the first one with needsLibrary false that makes UR_Library.blend. Each BRIEF.md = the shared Astra rules
+ the job brief UR_0 wrote + a note on this machine; the concept art goes with it. The runner (shoprow's
run_astra_cloud.py) appends the final-quality rules, runs Codex gpt-6.3-astra HIGH and keeps the ledger.
"""
import json
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parent
SLOTS = 2
MACHINE = """
## This machine (wins over the shared rules above where they differ)
A Linux cloud container: 4 CPU cores, no GPU, 15 GB RAM, another Astra job runs beside you. `blender` on PATH runs
Blender 5.3 headless (`blender -b -P script.py -- args`); ignore the Windows no-window rules. Cycles on CPU: about 40 s
per 1024 px image at 128 samples; use OIDN. Keep peak RAM under 6 GB. The street's design is in `design/DESIGN.md`
(read it: your pieces must fit its grid and rules) and the city's concept art in `design/concepts/`.
"""


def main():
    root = Path(sys.argv[1]).resolve()
    design = root / "UR_0"
    jobs = json.loads((design / "jobs" / "jobs.json").read_text(encoding="utf-8"))
    shared = (TOOLS / "astra_backlog" / "briefs" / "_shared.md").read_text(encoding="utf-8")
    libJob = next((j["job"] for j in jobs if not j.get("needsLibrary")), jobs[0]["job"])
    waiting = [j for j in jobs]
    running = {}
    while waiting or running:
        for name, p in list(running.items()):
            if p.poll() is not None:
                print(f"{time.strftime('%H:%M:%S')} {name} finished, exit {p.returncode}", flush=True)
                del running[name]
        for j in list(waiting):
            if len(running) >= SLOTS:
                break
            name = j["job"]
            lib = root / libJob
            libReady = (lib / "DONE.txt").exists()
            if j.get("needsLibrary") and not libReady:
                continue
            work = root / name
            work.mkdir(parents=True, exist_ok=True)
            brief = (design / "jobs" / f"{name}.md").read_text(encoding="utf-8")
            if not (work / "DONE.txt").exists():
                (work / "BRIEF.md").write_text("\n\n".join([shared.strip(), brief.strip(), MACHINE.strip()]) + "\n",
                                               encoding="utf-8")
            (work / "design").mkdir(exist_ok=True)
            shutil.copy2(design / "DESIGN.md", work / "design" / "DESIGN.md")
            shutil.copytree(design / "reference" / "concepts", work / "design" / "concepts", dirs_exist_ok=True)
            if j.get("needsLibrary") and libReady:
                for f in lib.glob("UR_Library*.blend"):
                    shutil.copy2(f, work / f.name)
                if (lib / "textures").is_dir():
                    shutil.copytree(lib / "textures", work / "textures", dirs_exist_ok=True)
            waiting.remove(j)
            log = open(work / "runner.log", "a", encoding="utf-8")
            running[name] = subprocess.Popen([sys.executable, "-I", str(TOOLS / "shoprow" / "run_astra_cloud.py"), name,
                                              "--root", str(root), "--want", "manifest.json", "contact_sheet.jpg",
                                              "REPORT.md"], stdout=log, stderr=subprocess.STDOUT)
            print(f"{time.strftime('%H:%M:%S')} started {name}", flush=True)
        time.sleep(20)
    print("all jobs done", flush=True)


if __name__ == "__main__":
    main()
