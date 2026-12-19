"""Switches the PC job queue runner to a new version right now, even while a job runs (thread l15uxp, 2026-12-15).
The runner normally updates itself from origin/main when idle (pcqueue.py selfUpdate); this is for the first switch
from a runner too old to do that, or to put a branch's runner in place for its PC test. Run on the PC:

    python switch.py [--ref origin/main] [--repo C:\\Dev\\Rim3D]

1. Fetches the ref and puts its pcqueue.py, prtest.py and smoke_map.json in C:\\Tools\\PcQueue\\next, then runs their
   selftest (about 30 s). A failed selftest stops here and changes nothing.
2. For each job the old runner is running now, writes the pid of the job's own process into running\\<id>.json
   ("adoptPid"): the new runner watches it (with the stall watchdog) instead of starting it again.
3. Installs the files (old ones kept as *.prev), stops ONLY the old runner process (its jobs keep running), removes its
   lock and starts the Rim3D-PcQueue task. Queued jobs are untouched. Exit 0 when the new runner reports."""
import argparse
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

DEST = Path(r"C:\Tools\PcQueue")
FILES = ["pcqueue.py", "prtest.py", "smoke_map.json"]
NOWIN = 0x08000000


def say(m):
    print(time.strftime("%H:%M:%S"), m, flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ref", default="origin/main")
    ap.add_argument("--repo", default=r"C:\Dev\Rim3D")
    a = ap.parse_args()
    repo = Path(a.repo)
    q = repo / "game" / "Saved" / "PcQueue"
    branch = a.ref.split("/", 1)[1] if a.ref.startswith("origin/") else "main"
    subprocess.run(["git", "-C", str(repo), "fetch", "--quiet", "origin", f"{branch}:refs/remotes/origin/{branch}"],
                   check=True)
    stage = DEST / "next"
    stage.mkdir(parents=True, exist_ok=True)
    for f in FILES:
        data = subprocess.run(["git", "-C", str(repo), "show", f"{a.ref}:tools/pcqueue/{f}"], capture_output=True,
                              check=True).stdout
        (stage / f).write_bytes(data)
    say(f"runner files of {a.ref} staged; selftest ...")
    r = subprocess.run([sys.executable, str(stage / "pcqueue.py"), "selftest"], capture_output=True, text=True,
                       timeout=600)
    print((r.stdout + r.stderr).strip(), flush=True)
    if r.returncode != 0:
        say("STOPPED: the selftest failed, nothing changed")
        return 1
    sys.path.insert(0, str(stage))
    import pcqueue  # the new one: its process snapshot finds each running job's process

    # 2. Running jobs: find their processes before anything is stopped.
    try:
        old_pid = int((q / "runner.lock").read_text().split()[0])
    except (OSError, ValueError, IndexError):
        old_pid = 0
    snap = pcqueue.pcqSnapshot() or {}
    cmdlines = {}
    out = subprocess.run(["powershell", "-NoProfile", "-Command", "Get-CimInstance Win32_Process -Filter "
                          f"'ParentProcessId={old_pid}' | Select-Object ProcessId,CommandLine | ConvertTo-Json -Compress"],
                         capture_output=True, text=True, creationflags=NOWIN).stdout.strip()
    rows = json.loads(out) if out else []
    for x in rows if isinstance(rows, list) else [rows]:
        cmdlines[x["ProcessId"]] = (x.get("CommandLine") or "").lower()
    me = os.getpid()
    while me in snap and snap[me][0] != old_pid and snap[me][0] in snap:
        me = snap[me][0]  # this script's own job process (a direct child of the old runner)
    for p in sorted((q / "running").glob("*.json")):
        job = json.loads(p.read_text(encoding="utf-8-sig"))
        if job.get("adoptPid") or job.get("pid"):
            continue
        if job["id"] == os.environ.get("PCQUEUE_JOB"):
            pid = me
        else:
            cmd = job["cmd"] if isinstance(job["cmd"], str) else " ".join(job["cmd"])
            script = next((w for w in cmd.split() if w.lower().endswith((".ps1", ".py", ".bat"))), None)
            hits = [pid for pid, line in cmdlines.items() if script and script.lower() in line]
            if not hits:
                say(f"STOPPED, nothing changed: can't find the process of running job {job['id']} ({script})")
                return 1
            pid = hits[0]
        job["adoptPid"] = pid
        p.write_text(json.dumps(job, indent=1), encoding="utf-8")
        say(f"{job['id']} runs as process {pid}: the new runner watches it to its end")

    # 3. New files, old runner out, new one in.
    for f in FILES:
        if (DEST / f).exists():
            shutil.copy2(DEST / f, DEST / (f + ".prev"))
        os.replace(stage / f, DEST / f)
    say("new runner files installed in " + str(DEST))
    if old_pid:
        subprocess.run(["taskkill", "/F", "/PID", str(old_pid)], capture_output=True, creationflags=NOWIN)  # no /T
        time.sleep(2)
        try:
            (q / "runner.lock").unlink()
        except OSError:
            pass
    subprocess.run(["schtasks", "/Run", "/TN", "Rim3D-PcQueue"], capture_output=True, creationflags=NOWIN)
    for _ in range(45):
        time.sleep(2)
        try:
            beat = json.loads((q / "runner.json").read_text(encoding="utf-8-sig"))
        except (OSError, ValueError):
            beat = {}
        if int(beat.get("version") or 0) >= pcqueue.RUNNER_VERSION:
            say(f"new runner {beat.get('version')} running (pid {beat.get('pid')}): {beat.get('note')}")
            return 0
    say("the new runner did not report within 90 s; the task's own trigger starts it within 30 min")
    return 2


if __name__ == "__main__":
    sys.exit(main())
