#!/usr/bin/env python3
"""PC job queue: Claude threads put jobs in a folder, one background runner on sneed's PC runs them: one build-lane
job at a time, plus one side-lane job (Neon/Codex/Astra, only waiting on the cloud) beside it; PR tests are batched.

The runner is started by a hidden Windows logon task (install.ps1), not by a Claude session, so a Remote Control
session that drops never stops a job, and the next job starts by itself. Waiting (for update.lock, for another
Unreal or Blender job, for the quiet hours to end) happens here, never in a Claude session polling on a timer.

    python pcqueue.py add --name update --cwd C:\\Dev\\Rim3D -- python tools\\update.py
    python pcqueue.py test --branch <branch> --pr N --smokes melee --merge   PR test in the shared warm copy (prtest.py)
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
from datetime import datetime, timedelta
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
    "batchMax": 4,  # PR tests (kind "prtest") queued together share one warm-copy build and smoke run
    "prtestTimeoutMin": 300,
    # Daily jobs the runner adds itself; one that hasn't started within windowMin is dropped ("expired").
    "daily": [{"name": "warm-main", "at": "21:30", "windowMin": 60,
               "job": {"kind": "warm-main", "timeoutMin": 110, "thread": "nightly warm build + full smokes"}}],
    # The shared warm test copy (tools/pcqueue/prtest.py, docs/setup/pcqueue.md "PR tests").
    "warm": {},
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
                     heavy=False if a.light else None, thread=a.thread, lane=a.lane,
                     after=a.after or None)
    alive, _, _ = pcqRunnerInfo(a.dir)
    if not alive:
        pcqKickRunner()
    print(job["id"])


def cmdTest(a):
    """A PR test: built and smoke-tested in the shared warm copy, batched with other PR tests (prtest.py)."""
    smokes = [t.strip() for t in (a.smokes or "").split(";" if ";" in (a.smokes or "") else ",") if t.strip()]
    tag = a.tag or (a.branch.rsplit("-", 1)[-1] if a.branch.startswith("claude/") else None)
    job = pcqMakeJob(a.dir, a.name or f"{tag or 'pr'}-test", ["prtest"], None, kind="prtest", branch=a.branch,
                     pr=a.pr, smokes=smokes, merge=a.merge or None, require=a.require or None, solo=a.solo or None,
                     tag=tag, thread=a.thread, timeoutMin=a.timeout, art=False if a.no_art else None)
    alive, _, _ = pcqRunnerInfo(a.dir)
    if not alive:
        pcqKickRunner()
    print(job["id"])


def cmdRestart(a):
    """Asks the runner to stop once nothing runs, so a newly installed copy takes over (install.ps1 does this)."""
    (pcqDirs(a.dir) / "restart").write_text(pcqNow(), encoding="utf-8")
    print("restart asked: the runner stops when no job is running; the task starts the new copy")


def pcqDescribe(job):
    bits = [job.get("id", "?"), job.get("status", "")]
    if job.get("exitCode") is not None:
        bits.append(f"exit {job['exitCode']}")
    if job.get("kind") == "prtest":
        bits.append(f"PR test {job.get('branch', '')}" + (f" #{job['pr']}" if job.get("pr") else ""))
    if job.get("lane") == "side":
        bits.append("side lane")
    if job.get("note"):
        bits.append(str(job["note"])[:160])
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


# ---------------------------------------------------------------- lanes, batches, daily jobs

# A "side" job only waits on the cloud (Neon via agy, Codex/Astra): it runs beside the build lane instead of holding the
# whole queue for hours. A job is side if it says "lane": "side", or if its command (and the script it runs) names
# agy/codex/astra and nothing that builds, runs Unreal or Blender. Everything else is the build lane.
SIDE_WORDS = re.compile(r"\bagy\b|agy\.exe|\bcodex\b|\bastra\b", re.I)
BUILD_WORDS = re.compile(r"unrealeditor|build\.bat|smoke\.ps1|update\.py|blender|-run=|prtest|msbuild|cmake", re.I)


def pcqJobText(job):
    """The job's command line plus the text of a .ps1/.py/.bat/.cmd script it names (first 200 KB)."""
    cmd = job.get("cmd") or []
    words = [cmd] if isinstance(cmd, str) else [str(c) for c in cmd]
    text = " ".join(words)
    for w in re.findall(r"[A-Za-z]:\\[^\"'\s]+\.(?:ps1|py|bat|cmd)|[^\"'\s]+\.(?:ps1|py|bat|cmd)", text):
        path = Path(w)
        if not path.is_absolute() and job.get("cwd"):
            path = Path(job["cwd"]) / path
        try:
            with open(path, "r", encoding="utf-8", errors="replace") as f:
                text += "\n" + f.read(200 * 1024)
        except OSError:
            pass
    return text


def pcqLane(job):
    lane = job.get("lane")
    if lane in ("build", "side"):
        return lane
    if job.get("kind") in ("prtest", "warm-main"):
        return "build"
    text = pcqJobText(job)
    return "side" if SIDE_WORDS.search(text) and not BUILD_WORDS.search(text) else "build"


def pcqTag(job):
    """The thread tag of a job: "tag", else the 6-letter word after the time in its id (20261215-100600-7gbsjl-neon)."""
    if job.get("tag"):
        return job["tag"]
    m = re.match(r"^\d{8}-\d{4,6}-([a-z0-9]{6})-", job.get("id", ""))
    return m.group(1) if m else None


def pcqDailyDue(cfg, done, now):
    """Daily jobs from settings whose time has come today and that were not added today yet: [(entry, expires)]."""
    out = []
    today = now.strftime("%Y-%m-%d")
    for entry in cfg.get("daily") or []:
        try:
            hh, mm = [int(x) for x in entry["at"].split(":")]
        except (KeyError, ValueError, AttributeError):
            continue
        at = now.replace(hour=hh, minute=mm, second=0, microsecond=0)
        window = float(entry.get("windowMin", 60))
        if done.get(entry.get("name")) == today or not (at <= now < at + timedelta(minutes=window)):
            continue
        out.append((entry, (at + timedelta(minutes=window)).strftime("%Y-%m-%d %H:%M:%S")))
    return out


# ---------------------------------------------------------------- the runner

class Slot:
    """One running job (or one batch of PR tests) in a lane."""

    def __init__(self, job, run_path, members=None):
        self.job, self.run_path = job, run_path
        self.members = members or []  # [(job, running path)] for a batch
        self.proc = None
        self.begun = time.time()
        self.log = None
        self.adopt_pid = 0  # a job left running by the runner before this one (no handle, no exit code)


class Runner:
    def __init__(self, root, once=False):
        self.root = pcqDirs(root)
        (self.root / "results").mkdir(exist_ok=True)
        self.once = once
        self.cfg = pcqSettings(self.root)
        self.note = ""
        self.slots = {"build": None, "side": None}
        self.last_beat = 0.0
        self.lanes = {}  # job id -> lane (reading the job's script once)
        self.born = time.time()

    @property
    def current(self):
        ids = [s.job["id"] for s in self.slots.values() if s]
        return ", ".join(ids) if ids else None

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
                                                 "note": self.note, "version": 2})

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

    def finish(self, job, src, status, log=None, **extra):
        job.update(status=status, finished=pcqNow(), **extra)
        log = Path(log) if log else self.root / "logs" / f"{job['id']}.log"
        job["log"] = str(log)
        job["logTail"] = pcqTail(log)
        job.pop("waiting", None)
        pcqWrite(self.root / "done" / f"{job['id']}.json", job)
        try:
            Path(src).unlink()
        except OSError:
            pass
        self.log(f"{job['id']}: {status}" + (f" (exit {job.get('exitCode')})" if job.get("exitCode") is not None else ""))

    def requeue(self, job, src, **extra):
        """Back to pending under the same id (so it keeps its place), e.g. a batch member that must run alone."""
        for k in ("started", "status", "waiting", "batch"):
            job.pop(k, None)
        job.update(extra)
        pcqWrite(self.root / "pending" / f"{job['id']}.json", job)
        try:
            Path(src).unlink()
        except OSError:
            pass

    def recover(self):
        """Jobs left in running/ by a runner that died (PC restart): back to the queue once, then given up."""
        for p in sorted((self.root / "running").glob("*.json")):
            job = pcqRead(p) or {"id": p.stem}
            job.setdefault("id", p.stem)
            pid = int(job.get("adoptPid") or 0)
            lane = self.laneOf(job)
            if pid and pcqProcessAlive(pid) and self.slots.get(lane) is None:
                # Still running from a runner that was replaced (install switch): watch its process until it ends.
                slot = Slot(job, p)
                slot.adopt_pid = pid
                slot.begun = time.time()
                self.slots[lane] = slot
                self.log(f"{job['id']}: still running as process {pid}; watched until it ends ({lane} lane)")
                continue
            if job.get("attempts", 1) < 2:
                self.requeue(job, p, requeued=pcqNow())
                self.log(f"{job['id']}: runner stopped mid-job, queued again")
            else:
                self.finish(job, p, "interrupted")

    def tidy(self):
        cutoff = time.time() - self.cfg["keepDays"] * 86400
        for state in ("done", "logs", "results"):
            for p in (self.root / state).iterdir():
                try:
                    if p.is_file() and p.stat().st_mtime < cutoff:
                        p.unlink()
                except OSError:
                    pass

    def addDaily(self):
        state_path = self.root / "daily.json"
        done = pcqRead(state_path) or {}
        for entry, expires in pcqDailyDue(self.cfg, done, datetime.now()):
            job = dict(entry.get("job") or {})
            job.setdefault("cmd", ["daily"])
            job["expires"] = expires
            name = entry["name"]
            cwd = job.pop("cwd", None)
            cmd = job.pop("cmd")
            pcqMakeJob(self.root, name, cmd, cwd, **job)
            done[name] = datetime.now().strftime("%Y-%m-%d")
            pcqWrite(state_path, done)
            self.log(f"daily job {name} added (drops itself if not started by {expires})")

    def pendingJobs(self):
        """Valid pending jobs in queue order; cancelled and expired ones are finished on the way."""
        out = []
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
            if job.get("expires") and pcqNow() >= job["expires"]:
                self.finish(job, p, "expired")
                continue
            out.append((job, p))
        return out

    def laneOf(self, job):
        if job["id"] not in self.lanes:
            self.lanes[job["id"]] = pcqLane(job)
        return self.lanes[job["id"]]

    def blocker(self, job, lane="build"):
        """Why this job can't start yet, or ''."""
        if not job.get("anytime") and pcqInQuietHours(self.cfg):
            return f"quiet hours until {self.cfg['quietEnd']}"
        if lane == "build" and job.get("heavy", True):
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

    def dependsOn(self, job, pending):
        """An earlier job this one must wait for: one named in its "after" list, or an earlier job of the same thread
        (same tag in the id, like 7gbsjl) in the other lane, so a thread's Neon job still ends before its test starts."""
        after = set(job.get("after") or [])
        tag = pcqTag(job)
        active = [s.job for s in self.slots.values() if s] + [j for s in self.slots.values() if s for j, _ in s.members]
        for other in active + [j for j, _ in pending]:
            if other["id"] == job["id"]:
                continue
            if other["id"] in after:
                return other["id"]
            if tag and pcqTag(other) == tag and other["id"] < job["id"] and self.laneOf(other) != self.laneOf(job):
                return other["id"]
        return None

    def markWaiting(self, job, path, why):
        if job.get("waiting") != why:
            job["waiting"] = why
            job["status"] = "waiting"
            pcqWrite(path, job)

    def pick(self, lane, pending):
        """The next job for a lane (first in order; a blocked first job holds its lane, so order is kept).
        A PR test pulls the PR tests queued after it into the same batch (one build, one smoke run)."""
        mine = [(j, p) for j, p in pending if self.laneOf(j) == lane]
        if not mine:
            return None, None, []
        job = path = None
        for j, p in mine:
            dep = self.dependsOn(j, pending)
            if dep:
                self.markWaiting(j, p, f"after {dep}")
                continue
            job, path = j, p
            break
        if job is None:
            return None, None, []
        why = self.blocker(job, lane)
        if why:
            self.markWaiting(job, path, why)
            return None, why, []
        members = []
        if job.get("kind") == "prtest":
            members = [(job, path)]
            if not job.get("solo"):
                for j, p in mine[1:]:
                    if len(members) >= int(self.cfg.get("batchMax", 4)):
                        break
                    if j.get("kind") == "prtest" and not j.get("solo") and not self.blocker(j, lane):
                        members.append((j, p))
        return (job, path), None, members

    def start(self, lane, job, path, members):
        if job.get("kind") == "warm-main":
            job["cmd"] = [sys.executable, str(Path(__file__).resolve().parent / "prtest.py"), "--queue", str(self.root),
                          "--warm-main", job["id"]]
        if members:
            ids = [j["id"] for j, _ in members]
            bid = ids[0] + ("-batch" if len(ids) > 1 else "-run")
            script = self.cfg.get("prtestScript") or str(Path(__file__).resolve().parent / "prtest.py")
            cmd = [sys.executable, script, "--queue", str(self.root), "--batch", bid] + ids
            run_members = []
            for j, p in members:
                j["attempts"] = j.get("attempts", 0) + 1
                j.update(started=pcqNow(), status="running", batch=bid)
                j.pop("waiting", None)
                rp = self.root / "running" / p.name
                pcqWrite(rp, j)
                p.unlink()
                run_members.append((j, rp))
            batch = {"id": bid, "cmd": cmd, "cwd": None, "timeoutMin": self.cfg.get("prtestTimeoutMin", 300),
                     "started": pcqNow(), "attempts": 1}
            slot = Slot(batch, None, run_members)
            self.log(f"{bid}: PR test batch of {len(ids)}: {', '.join(ids)}")
        else:
            job["attempts"] = job.get("attempts", 0) + 1
            job["started"] = pcqNow()
            job["status"] = "running"
            job["lane"] = lane
            job.pop("waiting", None)
            run_path = self.root / "running" / path.name
            pcqWrite(run_path, job)
            path.unlink()
            slot = Slot(job, run_path)
        j = slot.job
        self.log(f"{j['id']}: start ({lane} lane): {j['cmd']} in {j.get('cwd')}")
        log_path = self.root / "logs" / f"{j['id']}.log"
        env = dict(os.environ, PCQUEUE_JOB=j["id"], PCQUEUE_DIR=str(self.root), PYTHONUNBUFFERED="1")
        kw = {}
        if IS_WIN:
            # Below normal priority, no console window, its own process group.
            kw["creationflags"] = 0x00004000 | 0x08000000 | 0x00000200
        else:
            kw["start_new_session"] = True
        slot.log = open(log_path, "a", encoding="utf-8", errors="replace")
        slot.log.write(f"== pcqueue {j['id']} attempt {j['attempts']} started {j['started']}\n== {j['cmd']}\n")
        slot.log.flush()
        try:
            slot.proc = subprocess.Popen(j["cmd"], cwd=j.get("cwd") or None, shell=isinstance(j["cmd"], str),
                                         env=env, stdin=subprocess.DEVNULL, stdout=slot.log,
                                         stderr=subprocess.STDOUT, **kw)
        except OSError as e:
            slot.log.write(f"== could not start: {e}\n")
        self.slots[lane] = slot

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

    def poll(self, lane):
        """Checks a lane's running job: finished, cancelled or over time. True when the lane is free again."""
        slot = self.slots[lane]
        if slot is None:
            return True
        status, code = None, None
        if slot.adopt_pid:
            if self.cancelled(slot.job["id"]):
                self.killTree(type("P", (), {"pid": slot.adopt_pid})())
                status = "cancelled"
            elif not pcqProcessAlive(slot.adopt_pid):
                status = "ended"
            if status is None:
                return False
            self.finish(slot.job, slot.run_path, status, note="ran across a runner switch: exit code unknown, "
                        "check its own result files and the log")
            self.slots[lane] = None
            return True
        if slot.proc is None:
            status = "failed"
        else:
            code = slot.proc.poll()
            ids = [slot.job["id"]] + [j["id"] for j, _ in slot.members]
            if code is not None:
                status = "ok" if code == 0 else "failed"
            elif any(self.cancelled(i) for i in ids):
                self.killTree(slot.proc)
                code, status = slot.proc.wait(), "cancelled"
            elif time.time() - slot.begun > float(slot.job.get("timeoutMin") or 240) * 60:
                self.killTree(slot.proc)
                code, status = slot.proc.wait(), "timeout"
        if status is None:
            return False
        slot.log.write(f"== {status} (exit {code}) at {pcqNow()}\n")
        slot.log.close()
        if slot.members:
            self.finishBatch(slot, status, code)
        else:
            self.finish(slot.job, slot.run_path, status, exitCode=code)
        self.slots[lane] = None
        return True

    def finishBatch(self, slot, status, code):
        """Each PR test in a batch gets the result prtest.py wrote for it; 'requeue' sends it back to run alone."""
        log = self.root / "logs" / f"{slot.job['id']}.log"
        for job, rp in slot.members:
            res = pcqRead(self.root / "results" / f"{job['id']}.json") or {}
            if status == "cancelled" and not res:
                res = {"status": "requeue", "note": "another job in its batch was cancelled"}
            st = res.pop("status", None) or ("failed" if status == "ok" else status)
            if st == "requeue" and not job.get("solo"):
                job["attempts"] = max(0, job.get("attempts", 1) - 1)
                self.requeue(job, rp, solo=True, note=res.get("note", ""))
                self.log(f"{job['id']}: back in the queue to run alone ({res.get('note', '')})")
                continue
            if st == "requeue":
                st = "failed"
            self.finish(job, rp, st, log=log, exitCode=code, batch=slot.job["id"], **res)

    def loop(self):
        if not self.takeLock():
            print("another runner is already running")
            return 0
        try:
            self.log(f"runner started (pid {os.getpid()}, lanes build + side)")
            self.recover()
            self.tidy()
            while True:
                self.cfg = pcqSettings(self.root)
                for lane in self.slots:
                    self.poll(lane)
                if not self.once:
                    self.addDaily()
                busy = any(self.slots.values())
                flag = self.root / "restart"
                if flag.exists() and not busy:
                    try:
                        asked_before_start = flag.stat().st_mtime < self.born
                        flag.unlink()
                    except OSError:
                        asked_before_start = True
                    if not asked_before_start:  # a flag older than this runner was meant for the one before it
                        self.log("restart asked: runner stops so the newly installed copy takes over")
                        break
                pending = self.pendingJobs()
                notes = []
                for lane in self.slots:
                    if self.slots[lane] is not None:
                        notes.append(f"{lane}: running {self.slots[lane].job['id']}")
                        continue
                    picked, why, members = self.pick(lane, pending)
                    if picked:
                        self.start(lane, picked[0], picked[1], members)
                        notes.append(f"{lane}: running {self.slots[lane].job['id']}")
                        pending = self.pendingJobs()
                    elif why:
                        notes.append(f"{lane}: waiting: {why}")
                        if self.once:
                            first = [j for j, _ in pending if self.laneOf(j) == lane][0]
                            print(f"{first['id']}: {why}")
                busy = any(self.slots.values())
                if self.once and not busy:
                    break
                self.beat("; ".join(notes) if notes else "idle", force=False)
                time.sleep(self.cfg["pollSeconds"] if busy or not notes else max(30, self.cfg["pollSeconds"]))
        finally:
            for lane, slot in self.slots.items():
                if slot and slot.proc:
                    slot.log.write(f"== runner stopped at {pcqNow()}; the job was left running\n")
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
    p.add_argument("--lane", choices=["build", "side"], default=None,
                   help="side: only waits on the cloud (Neon, Codex/Astra), runs beside builds (default: guessed)")
    p.add_argument("--after", nargs="*", default=None, help="job ids that must end first")
    p.add_argument("cmd", nargs=argparse.REMAINDER)
    p.set_defaults(fn=cmdAdd)
    p = sub.add_parser("test", help="queue a PR test in the shared warm copy (batched, prints its id)")
    p.add_argument("--branch", required=True)
    p.add_argument("--pr", type=int, default=None)
    p.add_argument("--smokes", default="", help="smoke tests, comma separated; use ; to separate when a test has "
                   "arguments, e.g. 'gunrange -GunRangeOnly=bows;melee'")
    p.add_argument("--merge", action="store_true", help="on a pass: merge once GitHub's checks are green, then update the game")
    p.add_argument("--require", nargs="*", default=None, help="files that must exist on the PC before it merges")
    p.add_argument("--solo", action="store_true", help="never batch it with other PR tests")
    p.add_argument("--no-art", action="store_true", help="don't run the branch's art steps in the warm copy")
    p.add_argument("--name", default=None)
    p.add_argument("--tag", default=None, help="thread tag (default: the branch's last word)")
    p.add_argument("--thread", default=None)
    p.add_argument("--timeout", type=float, default=None)
    p.set_defaults(fn=cmdTest)
    p = sub.add_parser("restart", help="let the runner stop when idle, so a newly installed copy takes over")
    p.set_defaults(fn=cmdRestart)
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
