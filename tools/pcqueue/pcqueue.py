#!/usr/bin/env python3
"""PC job queue: Claude threads put jobs in a folder, one background runner on sneed's PC runs them one at a time.

The runner is started by a hidden Windows logon task (install.ps1), not by a Claude session, so a Remote Control
session that drops never stops a job, and the next job starts by itself. Waiting (for update.lock, for another
Unreal or Blender job, for the quiet hours to end) happens here, never in a Claude session polling on a timer.

    python pcqueue.py add --name update --cwd C:\\Dev\\Rim3D -- python tools\\update.py
    python pcqueue.py status                 runner alive? pending, running and the last finished jobs
    python pcqueue.py wait <id> [--max 9]    block until the job ends (or --max minutes), then print its result
    python pcqueue.py show <id>              result and log tail of one job
    python pcqueue.py cancel <id>            drop a pending job or stop a running one
    python pcqueue.py run [--once]           the runner itself (the logon task starts it)

The queue folder (default C:\\Dev\\Rim3D\\game\\Saved\\PcQueue, RIM3D_PCQUEUE or --dir overrides) holds pending/,
running/, done/, logs/, cancel/, runner.json (heartbeat) and an optional settings.json. A job is a JSON file; a
thread with only folder access can enqueue by writing one (write <id>.tmp, then rename to <id>.json). Plain Python
3 standard library, no Unreal code. docs/setup/pcqueue.md has the details.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path

IS_WIN = os.name == "nt"
DEFAULT_DIR = r"C:\Dev\Rim3D\game\Saved\PcQueue" if IS_WIN else str(Path.home() / "pcqueue")
DEFAULTS = {
    "quietStart": "23:30",  # no new job starts from bedtime ...
    "quietEnd": "09:00",  # ... until PC hours begin (sneed's local time); a job with "anytime": true ignores this
    "lockFiles": [r"C:\Dev\Rim3D\game\Saved\ArtSteps\update.lock"],  # a heavy job waits while one is held
    "busyProcesses": ["UnrealEditor-Cmd.exe", "blender.exe", "UnrealBuildTool.exe"],  # ... or one of these runs
    "pollSeconds": 10,
    "keepDays": 14,
}
STATES = ("pending", "running", "done", "logs", "cancel")


# ---------------------------------------------------------------- small helpers

def pcqNow():
    return datetime.now().strftime("%Y-%m-%d %H:%M:%S")


def pcqDirs(root):
    root = Path(root)
    for s in STATES:
        (root / s).mkdir(parents=True, exist_ok=True)
    return root


def pcqSettings(root):
    cfg = dict(DEFAULTS)
    try:
        cfg.update(json.loads((Path(root) / "settings.json").read_text(encoding="utf-8-sig")))
    except (OSError, ValueError):
        pass
    return cfg


def pcqRead(path):
    try:
        return json.loads(Path(path).read_text(encoding="utf-8-sig"))
    except (OSError, ValueError):
        return None


def pcqWrite(path, data):
    """Writes JSON so a reader never sees half a file (temp file, then rename)."""
    path = Path(path)
    tmp = path.with_suffix(path.suffix + ".part")
    tmp.write_text(json.dumps(data, indent=1), encoding="utf-8")
    os.replace(tmp, path)


def pcqProcessAlive(pid):
    if pid <= 0:
        return False
    if IS_WIN:
        out = subprocess.run(["tasklist", "/FI", f"PID eq {pid}", "/NH"], capture_output=True, text=True,
                             creationflags=0x08000000).stdout
        return str(pid) in out
    try:
        os.kill(pid, 0)
    except OSError:
        return False
    return True


def pcqRunningImages():
    """Lower-case image names of all running processes (Windows); empty elsewhere."""
    if not IS_WIN:
        return set()
    out = subprocess.run(["tasklist", "/FO", "CSV", "/NH"], capture_output=True, text=True,
                         creationflags=0x08000000).stdout
    return {line.split('","')[0].strip('"').lower() for line in out.splitlines() if line.startswith('"')}


def pcqInQuietHours(cfg, now=None):
    now = now or datetime.now()
    try:
        qs = [int(x) for x in cfg["quietStart"].split(":")]
        qe = [int(x) for x in cfg["quietEnd"].split(":")]
    except (KeyError, ValueError, AttributeError):
        return False
    t, a, b = now.hour * 60 + now.minute, qs[0] * 60 + qs[1], qe[0] * 60 + qe[1]
    if a == b:
        return False
    return a <= t < b if a < b else (t >= a or t < b)


def pcqTail(path, lines=60):
    try:
        with open(path, "rb") as f:
            f.seek(0, 2)
            size = f.tell()
            f.seek(max(0, size - 64 * 1024))
            text = f.read().decode("utf-8", "replace")
    except OSError:
        return ""
    return "\n".join(text.splitlines()[-lines:])


def pcqFind(root, job_id):
    """(state, path) of a job by id or unique id prefix, newest state first."""
    for state in ("running", "pending", "done"):
        hits = sorted((Path(root) / state).glob(f"{job_id}*.json"))
        if hits:
            return state, hits[-1]
    return None, None


# ---------------------------------------------------------------- enqueue / inspect (threads)

def pcqMakeJob(root, name, cmd, cwd, **opts):
    root = pcqDirs(root)
    slug = re.sub(r"[^A-Za-z0-9_-]+", "-", name).strip("-")[:40] or "job"
    base = datetime.now().strftime("%Y%m%d-%H%M%S") + "-" + slug
    job_id, n = base, 1
    while any((root / s / f"{job_id}.json").exists() for s in ("pending", "running", "done")):
        n += 1
        job_id = f"{base}-{n}"
    job = {"id": job_id, "name": name, "cmd": cmd, "cwd": cwd, "added": pcqNow()}
    job.update({k: v for k, v in opts.items() if v is not None})
    pcqWrite(root / "pending" / f"{job_id}.json", job)
    return job


def pcqRunnerInfo(root):
    beat = pcqRead(Path(root) / "runner.json") or {}
    try:
        age = time.time() - (Path(root) / "runner.json").stat().st_mtime
    except OSError:
        age = None
    alive = age is not None and age < 120
    return alive, age, beat


def pcqKickRunner():
    """Asks Task Scheduler to start the runner (it runs outside this session, so a dropped session can't stop it)."""
    if IS_WIN:
        subprocess.run(["schtasks", "/Run", "/TN", "Rim3D-PcQueue"], capture_output=True, creationflags=0x08000000)


def cmdAdd(a):
    cmd = a.cmd[1:] if a.cmd and a.cmd[0] == "--" else a.cmd
    if not cmd:
        sys.exit("pcqueue add: give the command after --")
    if a.shell:
        cmd = " ".join(cmd)
    job = pcqMakeJob(a.dir, a.name, cmd, a.cwd, timeoutMin=a.timeout, anytime=a.anytime or None,
                     heavy=False if a.light else None, thread=a.thread)
    alive, _, _ = pcqRunnerInfo(a.dir)
    if not alive:
        pcqKickRunner()
    print(job["id"])


def pcqDescribe(job):
    bits = [job.get("id", "?"), job.get("status", "")]
    if job.get("exitCode") is not None:
        bits.append(f"exit {job['exitCode']}")
    if job.get("waiting"):
        bits.append(f"waiting: {job['waiting']}")
    if job.get("started"):
        bits.append(f"started {job['started']}")
    if job.get("finished"):
        bits.append(f"finished {job['finished']}")
    return "  ".join(b for b in bits if b)


def cmdStatus(a):
    root = pcqDirs(a.dir)
    alive, age, beat = pcqRunnerInfo(root)
    if alive:
        print(f"runner: running (pid {beat.get('pid')}, seen {int(age)} s ago){'  ' + beat['note'] if beat.get('note') else ''}")
    else:
        print("runner: NOT running" + (f" (last seen {int(age // 60)} min ago)" if age is not None else ""))
    for state in ("running", "pending"):
        jobs = sorted((root / state).glob("*.json"))
        print(f"{state}: {len(jobs)}")
        for p in jobs:
            print("  " + pcqDescribe(pcqRead(p) or {"id": p.stem}))
    done = sorted((root / "done").glob("*.json"))[-a.last:]
    print(f"last finished ({len(done)}):")
    for p in done:
        print("  " + pcqDescribe(pcqRead(p) or {"id": p.stem}))


def cmdShow(a):
    state, path = pcqFind(a.dir, a.id)
    if not path:
        sys.exit(f"no job {a.id}")
    job = pcqRead(path) or {}
    job.setdefault("status", state)
    print(pcqDescribe(job))
    print(f"command: {job.get('cmd')}  in {job.get('cwd')}")
    log = Path(a.dir) / "logs" / f"{path.stem}.log"
    print(f"log: {log}")
    print(pcqTail(log, a.lines))


def cmdWait(a):
    """Blocks in this script (not in Claude) until the job is done, or --max minutes pass (fits a tool time limit)."""
    end = time.time() + a.max * 60
    while True:
        state, path = pcqFind(a.dir, a.id)
        if not path:
            sys.exit(f"no job {a.id}")
        if state == "done":
            job = pcqRead(path) or {}
            print(pcqDescribe(job))
            print(job.get("logTail", ""))
            sys.exit(0 if job.get("status") == "ok" else 1)
        if time.time() >= end:
            job = pcqRead(path) or {}
            job.setdefault("status", state)
            print("still " + pcqDescribe(job) + "  (call wait again)")
            sys.exit(3)
        time.sleep(5)


def cmdCancel(a):
    state, path = pcqFind(a.dir, a.id)
    if not path or state == "done":
        sys.exit(f"no pending or running job {a.id}")
    (pcqDirs(a.dir) / "cancel" / path.stem).write_text(pcqNow(), encoding="utf-8")
    print(f"cancel asked for {path.stem} ({state}); the runner acts within {DEFAULTS['pollSeconds']} s")


# ---------------------------------------------------------------- the runner

class Runner:
    def __init__(self, root, once=False):
        self.root = pcqDirs(root)
        self.once = once
        self.cfg = pcqSettings(self.root)
        self.note = ""
        self.current = None
        self.last_beat = 0.0

    # One runner at a time: runner.lock holds its pid; a lock whose pid is dead is taken over.
    def takeLock(self):
        lock = self.root / "runner.lock"
        for _ in range(3):
            try:
                fd = os.open(str(lock), os.O_CREAT | os.O_EXCL | os.O_WRONLY)
            except FileExistsError:
                try:
                    pid = int(lock.read_text(encoding="utf-8").split()[0])
                except (OSError, ValueError, IndexError):
                    pid = 0
                if pid != os.getpid() and pcqProcessAlive(pid):
                    return False
                try:
                    lock.unlink()
                except OSError:
                    time.sleep(1)
                continue
            with os.fdopen(fd, "w", encoding="utf-8") as f:
                f.write(f"{os.getpid()} {pcqNow()}\n")
            return True
        return False

    def releaseLock(self):
        lock = self.root / "runner.lock"
        try:
            if int(lock.read_text(encoding="utf-8").split()[0]) == os.getpid():
                lock.unlink()
        except (OSError, ValueError, IndexError):
            pass

    def beat(self, note=None, force=False):
        if note is not None:
            self.note = note
        if force or time.time() - self.last_beat > 30:
            self.last_beat = time.time()
            pcqWrite(self.root / "runner.json", {"pid": os.getpid(), "seen": pcqNow(), "job": self.current,
                                                 "note": self.note})

    def log(self, text):
        with open(self.root / "runner.log", "a", encoding="utf-8") as f:
            f.write(f"{pcqNow()} {text}\n")

    def cancelled(self, job_id):
        flag = self.root / "cancel" / job_id
        if flag.exists():
            try:
                flag.unlink()
            except OSError:
                pass
            return True
        return False

    def finish(self, job, src, status, **extra):
        job.update(status=status, finished=pcqNow(), **extra)
        log = self.root / "logs" / f"{job['id']}.log"
        job["log"] = str(log)
        job["logTail"] = pcqTail(log)
        job.pop("waiting", None)
        pcqWrite(self.root / "done" / f"{job['id']}.json", job)
        try:
            Path(src).unlink()
        except OSError:
            pass
        self.log(f"{job['id']}: {status}" + (f" (exit {job.get('exitCode')})" if "exitCode" in job else ""))

    def recover(self):
        """Jobs left in running/ by a runner that died (PC restart): back to the queue once, then given up."""
        for p in sorted((self.root / "running").glob("*.json")):
            job = pcqRead(p) or {"id": p.stem}
            job.setdefault("id", p.stem)
            if job.get("attempts", 1) < 2:
                job["requeued"] = pcqNow()
                job.pop("started", None)
                pcqWrite(self.root / "pending" / p.name, job)
                p.unlink()
                self.log(f"{job['id']}: runner stopped mid-job, queued again")
            else:
                self.finish(job, p, "interrupted")

    def tidy(self):
        cutoff = time.time() - self.cfg["keepDays"] * 86400
        for state in ("done", "logs"):
            for p in (self.root / state).iterdir():
                try:
                    if p.stat().st_mtime < cutoff:
                        p.unlink()
                except OSError:
                    pass

    def nextJob(self):
        for p in sorted((self.root / "pending").glob("*.json")):
            job = pcqRead(p)
            if job is None:
                try:
                    if time.time() - p.stat().st_mtime < 15:  # maybe still being written
                        continue
                except OSError:
                    continue
                bad = p.with_suffix(".bad")
                os.replace(p, bad)
                self.log(f"{p.name}: not valid JSON, renamed to {bad.name}")
                continue
            job.setdefault("id", p.stem)
            if self.cancelled(job["id"]):
                self.finish(job, p, "cancelled")
                continue
            return job, p
        return None, None

    def blocker(self, job):
        """Why this job can't start yet, or ''."""
        if not job.get("anytime") and pcqInQuietHours(self.cfg):
            return f"quiet hours until {self.cfg['quietEnd']}"
        if job.get("heavy", True):
            for lf in self.cfg["lockFiles"]:
                try:
                    pid = int(Path(lf).read_text(encoding="utf-8").split()[0])
                except (OSError, ValueError, IndexError):
                    continue
                if pcqProcessAlive(pid):
                    return f"{Path(lf).name} held by process {pid}"
            busy = {b.lower() for b in self.cfg["busyProcesses"]} & pcqRunningImages()
            if busy:
                return "busy: " + ", ".join(sorted(busy))
        return ""

    def killTree(self, proc):
        if IS_WIN:
            subprocess.run(["taskkill", "/T", "/F", "/PID", str(proc.pid)], capture_output=True,
                           creationflags=0x08000000)
        else:
            import signal
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except OSError:
                proc.kill()

    def runJob(self, job, path):
        job_id = job["id"]
        job["attempts"] = job.get("attempts", 0) + 1
        job["started"] = pcqNow()
        job["status"] = "running"
        job.pop("waiting", None)
        run_path = self.root / "running" / path.name
        pcqWrite(run_path, job)
        path.unlink()
        self.current = job_id
        self.beat(f"running {job_id}", force=True)
        self.log(f"{job_id}: start: {job['cmd']} in {job.get('cwd')}")
        log_path = self.root / "logs" / f"{job_id}.log"
        env = dict(os.environ, PCQUEUE_JOB=job_id, PYTHONUNBUFFERED="1")
        kw = {}
        if IS_WIN:
            # Below normal priority, no console window, its own process group.
            kw["creationflags"] = 0x00004000 | 0x08000000 | 0x00000200
        else:
            kw["start_new_session"] = True
        cmd = job["cmd"]
        timeout = float(job.get("timeoutMin") or 240) * 60
        status, code = "failed", None
        with open(log_path, "a", encoding="utf-8", errors="replace") as log:
            log.write(f"== pcqueue {job_id} attempt {job['attempts']} started {job['started']}\n== {cmd}\n")
            log.flush()
            try:
                proc = subprocess.Popen(cmd, cwd=job.get("cwd") or None, shell=isinstance(cmd, str), env=env,
                                        stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT, **kw)
            except OSError as e:
                log.write(f"== could not start: {e}\n")
                proc = None
            if proc:
                begun = time.time()
                while True:
                    try:
                        code = proc.wait(timeout=self.cfg["pollSeconds"])
                        status = "ok" if code == 0 else "failed"
                        break
                    except subprocess.TimeoutExpired:
                        pass
                    if self.cancelled(job_id):
                        self.killTree(proc)
                        code, status = proc.wait(), "cancelled"
                        break
                    if time.time() - begun > timeout:
                        self.killTree(proc)
                        code, status = proc.wait(), "timeout"
                        break
                    self.beat()
            log.write(f"== {status} (exit {code}) at {pcqNow()}\n")
        self.current = None
        self.finish(job, run_path, status, exitCode=code)

    def loop(self):
        if not self.takeLock():
            print("another runner is already running")
            return 0
        try:
            self.log(f"runner started (pid {os.getpid()})")
            self.recover()
            self.tidy()
            while True:
                self.cfg = pcqSettings(self.root)
                job, path = self.nextJob()
                if job is None:
                    if self.once:
                        break
                    self.beat("idle")
                    time.sleep(self.cfg["pollSeconds"])
                    continue
                why = self.blocker(job)
                if why:
                    if job.get("waiting") != why:
                        job["waiting"] = why
                        job["status"] = "waiting"
                        pcqWrite(path, job)
                    if self.once:
                        print(f"{job['id']}: {why}")
                        break
                    self.beat(f"{job['id']} waiting: {why}")
                    time.sleep(max(30, self.cfg["pollSeconds"]))
                    continue
                self.runJob(job, path)
        finally:
            self.beat("stopped", force=True)
            self.releaseLock()
        return 0


def main(argv=None):
    ap = argparse.ArgumentParser(prog="pcqueue", description=__doc__.split("\n\n")[0])
    ap.add_argument("--dir", default=os.environ.get("RIM3D_PCQUEUE", DEFAULT_DIR), help="queue folder")
    sub = ap.add_subparsers(dest="what", required=True)
    p = sub.add_parser("add", help="queue a job; prints its id")
    p.add_argument("--name", required=True)
    p.add_argument("--cwd", default=None, help="working folder (default: the runner's)")
    p.add_argument("--timeout", type=float, default=None, help="minutes before it is stopped (default 240)")
    p.add_argument("--anytime", action="store_true", help="may start in the quiet hours (23:30 to 09:00)")
    p.add_argument("--light", action="store_true", help="don't wait for update.lock / Unreal / Blender")
    p.add_argument("--shell", action="store_true", help="run the words as one cmd.exe line (pipes, &&)")
    p.add_argument("--thread", default=None, help="who queued it (free text)")
    p.add_argument("cmd", nargs=argparse.REMAINDER)
    p.set_defaults(fn=cmdAdd)
    p = sub.add_parser("status")
    p.add_argument("--last", type=int, default=10)
    p.set_defaults(fn=cmdStatus)
    p = sub.add_parser("show")
    p.add_argument("id")
    p.add_argument("--lines", type=int, default=60)
    p.set_defaults(fn=cmdShow)
    p = sub.add_parser("wait")
    p.add_argument("id")
    p.add_argument("--max", type=float, default=9, help="minutes to wait at most (default 9)")
    p.set_defaults(fn=cmdWait)
    p = sub.add_parser("cancel")
    p.add_argument("id")
    p.set_defaults(fn=cmdCancel)
    p = sub.add_parser("run", help="the runner (started by the logon task)")
    p.add_argument("--once", action="store_true", help="run what can run now, then stop (tests)")
    p.set_defaults(fn=lambda a: sys.exit(Runner(a.dir, a.once).loop()))
    a = ap.parse_args(argv)
    a.fn(a)


if __name__ == "__main__":
    main()
