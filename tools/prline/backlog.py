"""The PC's PR test line (docs/setup/pcqueue.md "PR tests", sneed 2026-12-18): one PR at a time, each in its own test
copy C:\\Dev\\Rim3D-pr<N>. Pass -> merge (CI green) -> next one; one game update when the line is empty. A failed PR holds the line until its
fix is pushed. Number tweaks (tools/fastlane.py says which) skip the copy and the test.

Runs from C:\\Dev\\Rim3D-backlog; the repo's tools/prline is the source. A higher VERSION there installs itself.

  backlog.py add <pr> [smoke ...]   puts a PR at the end of the line (quote a smoke with options: "sky -SmokePhases=a+b")
  backlog.py add <pr> [smoke ...] --tried <copy>   the PR's test goes on in the copy a trial ran in: its compile, art and passes count (trialOf)
  backlog.py ensure         starts the scheduler if it isn't running, restarts it if its heartbeat is 15 min old
  backlog.py watch          ensure + the alert check (the PC queue's 15-minute task runs it; no Claude involved)
  backlog.py wait <n>       blocks until events.log has more than n lines, prints the new ones
  backlog.py sched          the scheduler (start it with ensure); works todo.json until nothing is left
  backlog.py one <pr>       one PR (started by the scheduler)
"""
import datetime
import fnmatch
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
import traceback
from pathlib import Path

QUEUE_CODE = Path(r"C:\Tools\PcQueue")
sys.path.insert(0, str(QUEUE_CODE if QUEUE_CODE.is_dir() else Path(__file__).resolve().parent.parent / "pcqueue"))
import prtest  # noqa: E402  (also makes every child process windowless)
import pcqueue  # noqa: E402

HOME = Path(r"C:\Dev\Rim3D-backlog")
QUEUE = r"C:\Dev\Rim3D\game\Saved\PcQueue"
GAME = Path(r"C:\Dev\Rim3D")
MERGE = Path(r"C:\Dev\Rim3D-merge")  # the clone PRs are merged from: the newest main without touching the game folder
TODO = HOME / "todo.json"
EVENTS = HOME / "events.log"
RESULTS = HOME / "results"
VERSION = 15  # raise it with every change here: the PC then installs the repo's files by itself
MAX_PAR = 1  # sneed 2026-12-18 22:20: one at a time
ACTIONS = 4  # compile jobs at most
# RAM counted per compile job, and what stays free (sneed 2026-12-27: "like 1gb or something so its not 99%"). With 3.5 GB a
# job, four ran in 32 GB beside sneed's programs: Save.cpp 9.1, Replay.cpp 5.7 and two more, memory 98% full. Those two side by
# side take 15 GB and a third 4, so at least this stays free: 1.7 GB with 2 jobs, 2.8 with 3, 3.9 with 4.
JOB_GB = 5.0
KEEP_GB = 6.5
NO_START = datetime.time(22, 45)
RESUME = datetime.time(9, 0)
NOWIN = 0x08000000
CHECKS_FAILED = "GitHub's checks failed"
BEAT = HOME / "sched.beat"  # the scheduler's heartbeat (file time), written every loop (fix 3, 2026-12-19)
CRASH_WAIT_S = 600  # fix 1: a crashed worker is retried after 10 min, so a short GitHub or network blip can't use up the tries
UPDATE_RETRY_S = 1800  # fix 4: a failed game update (Unreal open, a blip) is tried again every 30 min, never dropped
STALE_BEAT_S = 900  # fix 3: `ensure` restarts a scheduler whose heartbeat is older than this
GIT_TIMEOUT_S = 1800  # fix 3: no git call may hang forever (a clone gets this long; the scheduler's own calls less)
FREEZE_S = 5.0  # a frame this long inside a smoke's phases: the PC stood still (a passing run's longest was 5.4 s, most under 3)
LOW_RAM_GB = 1.5  # less free than this during a smoke: the PC ran out of memory
SMOKE_RAM_GB = 14  # what a test game takes at its peak (12.4 GB, 2026-12-24) and a little to spare
# Programs only our own jobs leave behind. (Never waited for longer than a few minutes, and never closed.)
OURS = {"unrealeditor.exe", "unrealeditor-cmd.exe", "shadercompileworker.exe", "crashreportclienteditor.exe",
        "crashreportclient.exe", "unrealbuildtool.exe", "cl.exe", "link.exe", "blender.exe"}
# Changes no smoke can notice: the game and its art come out the same.
NO_EFFECT = ("*.md", "docs/*", ".github/*", "tools/tests/*", "tools/prline/*", "tools/pcqueue/*", "tools/check_*.py", "tools/uecheck*",
             "tools/pack_*.py", "tools/gate_*.py", "tools/simcheck/*", "tools/smoke_passes.json", "tools/known_fixes.json", "tools/known_includes.txt", "assets/pc_files.txt", "game/Plugins/ColonySim/Tests/*",
             "game/Plugins/ColonySim/Tools/*")
GAME_CODE = "game/Source/Rim3D/"
SHARED_BY = 40  # a header this many files of the game include is everybody's: its change reruns every smoke
AFTER_SOMETIMES = 3  # passes in a row a smoke needs that failed only now and then
ART_LOOK_S = 20  # how often the art steps' log is looked at for a failed one
EARLY_LEFT = 3  # more smokes than this still to run: the first fail is told at once
ALERT_AFTER_S = 1800  # fix 7: silent or held this long during PC hours -> one alert


def now():
    return datetime.datetime.now()


def stamp():
    return now().strftime("%Y-%m-%d %H:%M:%S")


def log(msg):
    print(f"{stamp()} {msg}", flush=True)


def compileNoMutex(warm, logf):
    """prtest's compile without UBT's one-at-a-time lock: every editor start asks UBT about SDKs and sat 8 min behind
    another copy's compile (2026-12-18). Safe: the engine is an installed one, each copy writes only its own folders."""
    engine = Path(os.environ.get("UE_ROOT", warm.cfg["engine"]))
    n = prtest.ptActions(prtest.freeRamGb(), float(warm.cfg["gbPerAction"]), float(warm.cfg["reserveGb"]),
                         warm.cfg["maxActions"])
    log(f"compiling ({n} jobs for {prtest.freeRamGb():.0f} GB free RAM); log {logf}")
    cmd = [str(engine / "Engine" / "Build" / "BatchFiles" / "Build.bat"), "Rim3DEditor", "Win64", "Development",
           f"-Project={warm.w / 'game' / 'Rim3D.uproject'}", "-NoMutex", f"-MaxParallelActions={n}",
           f"-Log={warm.w / 'game' / 'Saved' / 'Warm' / 'ubt.log'}"]
    (warm.w / "game" / "Saved" / "Warm").mkdir(parents=True, exist_ok=True)
    with open(logf, "w", encoding="utf-8", errors="replace") as f:
        return subprocess.run(cmd, cwd=str(warm.w), stdout=f, stderr=subprocess.STDOUT).returncode == 0


prtest.Warm.compile = compileNoMutex

_prtestRun = prtest.run


def runWithTimeout(cmd, cwd=None, check=False, quiet=False, **kw):
    """Fix 3 (2026-12-19): prtest's git calls had no timeout, so one hung fetch froze the line with no sign. A git call
    that times out now counts as failed (exit 124), like any other failed git call."""
    if cmd and Path(str(cmd[0])).stem.lower() == "git" and "timeout" not in kw:
        kw["timeout"] = GIT_TIMEOUT_S
    try:
        return _prtestRun(cmd, cwd=cwd, check=check, quiet=quiet, **kw)
    except subprocess.TimeoutExpired:
        log(f"timed out after {kw.get('timeout')} s: {' '.join(map(str, cmd))[:200]}")
        if check:
            raise RuntimeError(f"{' '.join(map(str, cmd))} timed out")
        return subprocess.CompletedProcess(cmd, 124, "", "timed out")


prtest.run = runWithTimeout


def event(msg):
    with open(EVENTS, "a", encoding="utf-8") as f:
        f.write(f"{stamp()} {msg}\n")
    log("EVENT " + msg)


def night():
    t = now().time()
    return t >= NO_START or t < RESUME


def waitDay(what):
    if night():
        log(f"night pause before {what}; resuming at 09:00")
        while night():
            waiting()
            time.sleep(10)


def waitRam(gb, what, max_min=10):
    end = time.time() + max_min * 60
    while prtest.freeRamGb() < gb and time.time() < end:
        log(f"{what}: waiting for {gb} GB free RAM (now {prtest.freeRamGb():.1f})")
        waiting()
        time.sleep(20)


def waitSmokeRam(max_min=4):
    """Before a smoke (sneed 2026-12-24: tests must stand a PC in use): too little memory free while something of ours is
    still closing down is worth a short wait. Memory sneed's own programs hold is not waited for, and nothing is closed."""
    end = time.time() + max_min * 60
    while prtest.freeRamGb() < SMOKE_RAM_GB and time.time() < end:
        left = sorted({v[4].lower() for v in (pcqueue.pcqSnapshot() or {}).values()} & OURS)
        if not left:
            break
        log(f"smoke: {prtest.freeRamGb():.1f} GB free, waiting for our own {', '.join(left)} to close")
        waiting()
        time.sleep(10)


class RamWatch(threading.Thread):
    """The least free memory while a smoke runs."""

    def __init__(self):
        super().__init__(daemon=True)
        self.start_gb = self.least = prtest.freeRamGb()
        self.done = threading.Event()

    def run(self):
        while not self.done.wait(2):
            self.least = min(self.least, prtest.freeRamGb())

    def __enter__(self):
        self.start()
        return self

    def __exit__(self, *_):
        self.done.set()
        self.join()


def freezes(text):
    """Seconds the game stood still inside its phases, longest first, from Unreal's log of the run (its own watch notes
    every frame over about 2 s). Loading before the first phase doesn't count."""
    at = text.find("LogSmoke: Display: Phase ")
    if at < 0:
        return []
    found = [float(x) for x in re.findall(r"very large delta of ([\d.]+) seconds", text[at:])]
    return sorted((x for x in found if FREEZE_S <= x < 3600), reverse=True)


def smokeOnce(warm, spec, run, tag, copy):
    """One run of a smoke: (passed, its log, why the PC spoilt it or "")."""
    waitSmokeRam()
    began = time.time()
    with RamWatch() as ram:
        good, slog = warm.smoke(run, tag)
    try:
        ulog = copy / "game" / "Saved" / "Logs" / "Rim3D.log"
        still = freezes(ulog.read_text(encoding="utf-8", errors="replace")) if ulog.stat().st_mtime >= began else []
    except OSError:
        still = []
    log(f"smoke {prtest.ptSmokeName(spec)}: memory free {ram.start_gb:.1f} GB before, {ram.least:.1f} GB at the least; "
        f"stood still {sum(still):.0f} s in {len(still)} frames; took {time.time() - began:.0f} s")
    why = []
    if still:
        why.append(f"the PC froze for {still[0]:.0f} s")
    if ram.least < LOW_RAM_GB:
        why.append(f"only {ram.least:.1f} GB of memory was left")
    return good, slog, " and ".join(why)


def waitQueue(what):
    """One test at a time on the PC: wait while the PC job queue runs its own (nightly main check, an update)."""
    said = False
    def busy():
        run = [pcqueue.pcqRead(p) or {} for p in (Path(QUEUE) / "running").glob("*.json")]
        wait = [pcqueue.pcqRead(p) or {} for p in (Path(QUEUE) / "pending").glob("*.json")]
        skip = setting("ignoreQueueJobs", []) or []  # ids of queue jobs the line need not wait for
        run = [j for j in run if j.get("id") not in skip]
        return any(j.get("lane") != "side" for j in run) or any(j.get("kind") == "game-update" for j in wait)

    def free():  # between two queue jobs it looks free for a few seconds: look twice
        if busy():
            return False
        if said:
            time.sleep(20)
        return not busy()

    while not free():
        if not said:
            log(f"{what}: waiting for the PC queue's own job to end")
            said = True
        waiting()
        time.sleep(15)
    if said:
        waitDay(what)  # the queue's job may have ended after 22:45


class Lock:
    """A file lock shared by the workers (pid inside; a dead owner's lock is taken over)."""

    def __init__(self, name):
        self.p = HOME / f"{name}.lock"

    def __enter__(self):
        while True:
            try:
                fd = os.open(self.p, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
                os.write(fd, str(os.getpid()).encode())
                os.close(fd)
                return self
            except FileExistsError:
                try:
                    pid = int(self.p.read_text().strip() or 0)
                except (OSError, ValueError):
                    pid = 0
                if pid and not pcqueue.pcqProcessAlive(pid):
                    self.p.unlink(missing_ok=True)
                    continue
                time.sleep(15)

    def __exit__(self, *a):
        self.p.unlink(missing_ok=True)


class ArtSlot:
    """One of two art slots."""

    def __enter__(self):
        while True:
            for n in (1, 2):
                p = HOME / f"art{n}.lock"
                try:
                    if not pcqueue.pcqProcessAlive(int(p.read_text().strip() or 0)):
                        p.unlink(missing_ok=True)
                except (OSError, ValueError):
                    pass
                try:
                    fd = os.open(p, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
                except OSError:
                    continue
                os.write(fd, str(os.getpid()).encode())
                os.close(fd)
                self.p = p
                return self
            time.sleep(15)

    def __exit__(self, *a):
        self.p.unlink(missing_ok=True)


def waitOldWorker():
    """PR 631's worker runs the first version (art and smokes under unreal.lock): no smokes beside its smokes."""
    while any(RESULTS.glob("pr631-smoke-*.log")):
        try:
            if not pcqueue.pcqProcessAlive(int((HOME / "unreal.lock").read_text().strip() or 0)):
                return
        except (OSError, ValueError):
            return
        time.sleep(15)


def workerAlive(pr):
    try:
        return pcqueue.pcqProcessAlive(int((HOME / f"pr{pr}.pid").read_text().strip()))
    except (OSError, ValueError):
        return False


def setting(key, default=None):
    """settings.json beside this script, read again every time, so a change counts from the next look (no restart)."""
    try:
        return json.loads((HOME / "settings.json").read_text(encoding="utf-8-sig")).get(key, default)
    except (OSError, ValueError, AttributeError):
        return default


def updateDue():
    """Is a game update to be made? Not while settings.json says "holdGameUpdate": true (sneed 2026-12-29: plays only when all packs are in)."""
    return (HOME / "update.due").exists() and setting("holdGameUpdate", False) is not True


def readTodo():
    for n in range(20):
        try:
            return json.loads(TODO.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            if n == 19:
                raise
            time.sleep(0.5)


def writeTodo(todo):
    """Whole or not at all: a half-written file once read would end the scheduler."""
    tmp = TODO.with_name(f"todo.{os.getpid()}.tmp")
    tmp.write_text(json.dumps(todo, indent=1), encoding="utf-8")
    for n in range(40):
        try:
            os.replace(tmp, TODO)
            return
        except OSError:  # someone reads it right now
            if n == 39:
                raise
            time.sleep(0.25)


def crashed(pr, why):
    """A worker that ended or hung without a result is no verdict on the PR: twice again by itself, then failed.
    Fix 1 (2026-12-19): the tries are 10 min apart (they came within a minute, so one GitHub blip used all three), and
    the last one comments on the PR (wakes its thread) and sets failedSha, so a new push puts it back in line. Before,
    it was failed with no comment and no failedSha: nothing ever requeued it and the line stood still for good."""
    e = next(x for x in readTodo() if x["pr"] == pr)
    n = e.get("crashes", 0) + 1
    if n <= 2:
        editTodo(pr, status="todo", note=why, crashes=n, notBefore=time.time() + CRASH_WAIT_S)
        log(f"PR {pr}: {why}; trying again in {CRASH_WAIT_S // 60} min ({n} of 2)")
        return
    sha = e.get("sha") or ""
    try:
        cfg = prtest.warmCfg(QUEUE)
        if not sha:
            sha = prtest.ghJson(f"https://api.github.com/repos/{cfg['repo']}/pulls/{pr}", cfg)["head"]["sha"]
        comment(pr, cfg, f"the test crashed 3 times ({why})", dict(sha=sha, log=str(HOME / "logs" / f"pr{pr}.log")),
                hint="If nothing in this PR explains the crash, run `python C:\\Dev\\Rim3D-backlog\\backlog.py add "
                     f"{pr}` on the PC to put it back in line; a new commit also does.")
    except Exception as ex:  # noqa: BLE001 - GitHub away: the alert check still sees the line held by a failed PR
        log(f"PR {pr}: could not read or comment on GitHub ({ex})")
    editTodo(pr, failedSha=sha or "unknown")
    setStatus(pr, "failed", why)
    tellVerdict(pr)
    event(f"PR {pr} FAILED: {why}, log {HOME / 'logs' / f'pr{pr}.log'}")


def beat():
    """The scheduler's heartbeat: `ensure` restarts a scheduler that stops beating, the alert check reports one."""
    try:
        BEAT.write_text(stamp(), encoding="utf-8")
    except OSError:
        pass


def beatAge():
    """Seconds since the scheduler's last heartbeat; None when it has never written one (a version before 8)."""
    try:
        return time.time() - BEAT.stat().st_mtime
    except OSError:
        return None


def waiting(pr=None):
    """Marks this worker as waiting on purpose (file time), so the scheduler's hang check leaves it alone."""
    try:
        (HOME / f"waiting{os.getpid()}").write_text("")
    except OSError:
        pass


def setStatus(pr, status, note=""):
    with Lock("todo"):
        todo = readTodo()
        for e in todo:
            if e["pr"] == pr:
                e["status"], e["note"] = status, note
                if status == "failed":
                    e["failedAt"] = time.time()  # the alert check: held by a failed PR for 30+ min
        writeTodo(todo)


def editTodo(pr, **kw):
    with Lock("todo"):
        todo = readTodo()
        for e in todo:
            if e["pr"] == pr:
                e.update(kw)
        writeTodo(todo)


def comment(pr, cfg, note, extra, hint=None):
    """A failed PR gets a comment, which wakes the thread that owns it; a new commit is then retested by itself."""
    lines = [l[:300] for l in extra.get("errors") or []]
    for f in [extra.get("log")] + list((extra.get("logs") or {}).values()):
        if f and not lines or f and extra.get("logs"):
            try:
                text = Path(f).read_text(encoding="utf-8", errors="replace").splitlines()
            except OSError:
                continue
            lines += [l[:300] for l in text if "ERROR" in l or "CRASH" in l or "failed" in l.lower()][:8]
    body = (f"**PC test failed** ({extra.get('sha', '')[:8]}): {note}\n\n```\n" + "\n".join(lines[:25]) + "\n```\n"
            "Logs are in `C:\\Dev\\Rim3D-backlog\\results`. Fix it and push to this PR's branch: the backlog runner on the PC "
            "sees the new commit, retests, merges and updates the game by itself. Don't queue a test."
            + (f"\n\n{hint}" if hint else ""))
    try:
        prtest.ghPost(f"https://api.github.com/repos/{cfg['repo']}/issues/{pr}/comments", cfg, {"body": body})
    except Exception as ex:  # noqa: BLE001
        log(f"could not comment on PR {pr}: {ex}")


def tellTest(cfg, pr, sha, state, text):
    """The commit status `pc-test`: tools/push_guard.py refuses a push to the branch while it is pending. A push during the test
    threw 733's pass away (2026-12-26). If GitHub doesn't take a status, a comment at least warns the PR's thread."""
    if not sha:
        return
    try:
        prtest.ghPost(f"https://api.github.com/repos/{cfg['repo']}/statuses/{sha}", cfg,
                      dict(state=state, context="pc-test", description=text[:140]))
        return
    except Exception as ex:  # noqa: BLE001 - never a reason not to test
        log(f"PR {pr}: could not tell GitHub that the test is {state}: {ex}")
    if state == "pending":
        try:
            prtest.ghPost(f"https://api.github.com/repos/{cfg['repo']}/issues/{pr}/comments", cfg,
                          {"body": f"**PC test running** ({sha[:8]}): {text}. Don't push to this branch until the verdict is here."})
        except Exception as ex:  # noqa: BLE001
            log(f"could not comment on PR {pr}: {ex}")


def tellVerdict(pr):
    """After a round: the branch is free again, if it was shut. A PR still in line with this commit stays shut: it only waits for its
    merge, or is tested again at once."""
    try:
        e = next((x for x in readTodo() if x["pr"] == pr), {})
        sha, status = e.get("told") or "", e.get("status")
        if not sha or status == "todo":
            return
        state, text = {"merged": ("success", "merged"), "failed": ("failure", "failed: push the fix")}.get(status, ("success", "not on test now"))
        tellTest(prtest.warmCfg(QUEUE), pr, sha, state, text)
        editTodo(pr, told="")
    except Exception as ex:  # noqa: BLE001 - never a reason to lose a result
        log(f"PR {pr}: could not tell GitHub how the test ended: {ex}")


def earlyComment(pr, cfg, sha, note, log_file, then):
    """The first fail is told while the test goes on, so its fix is ready when the last smoke is done."""
    lines = []
    try:
        text = Path(log_file).read_text(encoding="utf-8", errors="replace").splitlines()
        lines = [ln[:300] for ln in text if "ERROR" in ln or "CRASH" in ln or "FAILED" in ln][:12]
    except OSError:
        pass
    body = (f"**PC test, first fail** ({sha[:8]}): {note}\n\n```\n" + "\n".join(lines) + "\n```\n"
            + then)
    try:
        prtest.ghPost(f"https://api.github.com/repos/{cfg['repo']}/issues/{pr}/comments", cfg, {"body": body})
    except Exception as ex:  # noqa: BLE001
        log(f"could not comment on PR {pr}: {ex}")


def requeueChanged():
    """Failed PRs whose branch has a new commit go back in line; ones merged or closed elsewhere are marked so."""
    cfg = prtest.warmCfg(QUEUE)
    for e in readTodo():
        if e["status"] != "failed" or not e.get("failedSha"):
            continue
        if e["failedSha"] == "unknown":  # GitHub was away when it failed: the commit it failed on is the one there now
            try:
                p = prtest.ghJson(f"https://api.github.com/repos/{cfg['repo']}/pulls/{e['pr']}", cfg)
                editTodo(e["pr"], failedSha=p["head"]["sha"])
            except Exception as ex:  # noqa: BLE001
                log(f"GitHub not reachable: {ex}")
            continue
        try:
            p = prtest.ghJson(f"https://api.github.com/repos/{cfg['repo']}/pulls/{e['pr']}", cfg)
        except Exception as ex:  # noqa: BLE001
            log(f"GitHub not reachable: {ex}")
            return
        if p.get("merged") or p.get("state") != "open":
            setStatus(e["pr"], "merged" if p.get("merged") else "skipped", "outside the runner")
        elif p["head"]["sha"] != e["failedSha"] and e["failedSha"] != "unknown":
            log(f"PR {e['pr']} has a new commit: back in line")
            editTodo(e["pr"], status="todo", note="", failedSha="", slowRetries=0, crashes=0, mergeTries=0)


def safeDelete(path):
    """Deletes a test copy: any junction/symlink inside is unlinked first (never followed)."""
    path = Path(path)
    if not path.exists():
        return
    if prtest.isLink(path):
        os.rmdir(path)
        return
    for root, dirs, files in os.walk(path, topdown=True):
        for d in list(dirs):
            if prtest.isLink(Path(root) / d):
                os.rmdir(Path(root) / d)
                dirs.remove(d)
    subprocess.run(["cmd", "/c", "rd", "/s", "/q", str(path)], creationflags=NOWIN)
    if path.exists():
        shutil.rmtree(path, ignore_errors=True)


def runUpd(root, args, logf):
    with open(logf, "w", encoding="utf-8", errors="replace") as f:
        return subprocess.run([sys.executable, str(HOME / "upd.py"), str(root)] + args, cwd=str(root), stdout=f,
                              stderr=subprocess.STDOUT, creationflags=NOWIN).returncode


def tryFailedStepsAgain(copy):
    """update.py leaves a step alone that failed on the same inputs, and still ends well. After a fix that isn't among the step's
    inputs (730, 2026-12-26: only the order of the steps), or a test picked up again, the failed step would be passed over in silence
    and the smokes would judge a game without its art."""
    f = copy / "game" / "Saved" / "ArtSteps" / "stamps.json"
    try:
        stamps = json.loads(f.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return []
    names = sorted(n for n, st in stamps.items() if "failed" in st)
    if names:
        for n in names:
            del stamps[n]["failed"]
        f.write_text(json.dumps(stamps, indent=2, sort_keys=True), encoding="utf-8")
        log(f"art steps that failed before are tried again: {', '.join(names)}")
    return names


def runArt(root, logf, tell):
    """The art steps. tell() is called at the first failed step, while the others go on: they can take two hours more, and the fix can
    be written meanwhile. Returns (exit code, told)."""
    done, told = threading.Event(), []

    def look():
        while not done.wait(ART_LOOK_S):
            try:
                text = Path(logf).read_text(encoding="utf-8", errors="replace")
            except OSError:
                continue
            if re.search(r"^\[update\] +[\w-]+ FAILED, log:", text, re.M):
                told.append(True)
                tell()
                return
    watcher = threading.Thread(target=look, daemon=True)
    watcher.start()
    try:
        code = runUpd(root, ["--no-pull", "--no-build"], logf)
    finally:
        done.set()
        watcher.join(60)
    return code, bool(told)


def repoFile(rel):
    """A file of the newest main. Not from the game folder: that one is only updated when the line is empty."""
    if (MERGE / ".git").exists():
        prtest.git(MERGE, "fetch", "--quiet", "origin", "+refs/heads/main:refs/remotes/origin/main", check=False)
        r = prtest.git(MERGE, "show", f"origin/main:{rel}", check=False)
        if r.returncode == 0:
            return r.stdout
    try:
        return (GAME / rel).read_text(encoding="utf-8")
    except OSError:
        return None


def artSource():
    """Where a new copy gets its art: the last merged PR's copy (the game folder is behind until the line is empty, and
    every copy would make the art of all PRs merged since again), else the game folder."""
    try:
        p = Path((HOME / "artsource.txt").read_text(encoding="utf-8").strip())
        if (p / ".git").exists() and (p / "game" / "Content").is_dir():
            return p
    except OSError:
        pass
    return GAME


def setArtSource(copy):
    """The merged PR's copy is the next art source; the one before it is deleted (copy None: both are done with)."""
    f = HOME / "artsource.txt"
    old = artSource()
    if copy is None:
        f.unlink(missing_ok=True)
    else:
        f.write_text(str(copy), encoding="utf-8")
    if old != GAME and old != copy and re.fullmatch(r"Rim3D-pr\d+", old.name):  # a trial's copy stays for the next pack
        safeDelete(old)
        log(f"deleted {old}; game Content there: {(GAME / 'game' / 'Content').is_dir()}; "
            f"{shutil.disk_usage('C:/').free / 2 ** 30:.0f} GB free")


def mirrorExports(root, src):
    """The Unreal export steps' outputs in game/Saved (MetaHumanHair, ScanSkin...): prtest only mirrors Blender steps'
    outputs, so every fresh copy redid the exports and then 2 h of hair and skin behind them."""
    steps = json.loads((src / "tools" / "art_steps.json").read_text(encoding="utf-8"))["steps"]
    dirs = {"/".join(m.replace("\\", "/").split("/")[:3]) for st in steps for m in st.get("makes", [])
            if m.replace("\\", "/").startswith("game/Saved/") and m.replace("\\", "/").count("/") >= 3}
    for rel in sorted(dirs):
        if (src / rel).is_dir() and not prtest.isLink(src / rel):
            log(f"mirroring {rel}")
            if not prtest.mirror(src / rel, root / rel):
                log(f"mirroring {rel} failed: steps that read it may rerun")


def relocate(copy):
    """Materials files name their textures by full path, some in the copy their art came from (deleted later): this copy's."""
    for f in (copy / "game" / "Saved" / "MakeHuman").rglob("materials.json"):
        old = f.read_bytes()
        new = re.sub(rb"Rim3D-pr\d+(?=\\\\|/)", copy.name.encode(), old)
        if new != old:
            st = f.stat()
            f.write_bytes(new)
            os.utime(f, ns=(st.st_atime_ns, st.st_mtime_ns))  # same time: not a changed input of the art steps


def queueGameUpdate():
    """Fix 4 (2026-12-19): the line's game update runs update.py through upd.py, so "Unreal is open" counts only an
    editor or game of C:\\Dev\\Rim3D itself. Plain update.py counted any UnrealEditor on the PC (a test copy's smoke,
    another project) and gave up. A pending game update is reused, as prtest.queueUpdate does."""
    for p in sorted((Path(QUEUE) / "pending").glob("*.json")):
        j = pcqueue.pcqRead(p) or {}
        if j.get("kind") == "game-update":
            return j["id"]
    j = pcqueue.pcqMakeJob(QUEUE, "update-main", ["python", str(HOME / "upd.py"), str(GAME)], str(GAME),
                           kind="game-update", lane="build", timeoutMin=240, thread="PR backlog")
    return j["id"]


def gameUpdate(tag):
    """The game update goes through the PC queue: it pauses itself at 22:45 and goes on at 9 am. Waits for its end."""
    jid = queueGameUpdate()
    log(f"game update queued as {jid}")
    done = Path(QUEUE) / "done" / f"{jid}.json"
    seen = time.time()
    while True:
        waiting()
        beat()  # the scheduler waits here for hours at times: it is alive, not stuck
        if done.exists() or any((Path(QUEUE) / d / f"{jid}.json").exists() for d in ("pending", "running")):
            seen = time.time()
        elif time.time() - seen > 300:
            return False, "the queue lost the update job"
        st = (pcqueue.pcqRead(done) or {}).get("status")
        if st and st != "paused":
            return st == "ok", Path(QUEUE) / "logs" / f"{jid}.log"
        time.sleep(20)


def onNewestMain(warm, sha):
    """A copy picked up again also gets what main gained since (tested = what gets merged). False: set it up afresh."""
    if prtest.git(warm.w, "merge-base", "--is-ancestor", sha, "HEAD", check=False).returncode != 0:
        return False
    prtest.git(warm.w, "fetch", "--quiet", "origin", "+refs/heads/main:refs/remotes/origin/main")
    if prtest.git(warm.w, "merge-base", "--is-ancestor", "origin/main", "HEAD", check=False).returncode == 0:
        return True
    r = prtest.git(warm.w, "-c", "user.name=Rim3D PC", "-c", "user.email=noreply@example.com", "merge", "--no-ff",
                   "--no-edit", "--quiet", "origin/main", check=False)
    if r.returncode != 0:
        prtest.git(warm.w, "merge", "--abort", check=False)
        return False
    log("merged the newest main into this copy")
    return True


def stepOutputs(warm, rev):
    """{art step: what it makes} of a commit."""
    steps = json.loads(prtest.gitOut(warm.w, "show", f"{rev}:tools/art_steps.json"))["steps"]
    return {st["name"]: sorted(st.get("makes", [])) for st in steps}


def stepsBefore(warm, rev):
    """{art step: the steps it comes after, of those that stand before it in the list} of a commit."""
    out, seen = {}, set()
    for st in json.loads(prtest.gitOut(warm.w, "show", f"{rev}:tools/art_steps.json"))["steps"]:
        out[st["name"]] = {a for a in st.get("after", []) if a in seen}
        seen.add(st["name"])
    return out


def redoMovedSteps(warm, before):
    """In a kept copy an art step that now comes after more steps than before runs again: it was made without what they make. update.py
    can't know, all of them are done (730, 2026-12-26: solid-shapes ran before the ships it measures)."""
    f = warm.w / "game" / "Saved" / "ArtSteps" / "stamps.json"
    try:
        stamps = json.loads(f.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return []
    was = stepsBefore(warm, before)
    names = [n for n, first in stepsBefore(warm, "HEAD").items() if n in stamps and first - was.get(n, set())]
    if names:
        for n in names:
            del stamps[n]
        f.write_text(json.dumps(stamps, indent=2, sort_keys=True), encoding="utf-8")
        log(f"art steps that now come after others are made again: {', '.join(names)}")
    return names


def keepCopy(warm, old, sha, branch):
    """A PR tested again after a fix keeps its own copy: only what the fix changed is compiled and only art whose inputs
    changed is remade (PR 727, 2026-12-24: each new copy compiled for 13 min and made the same 32 art steps for 53 min
    again). Only if the files come out exactly as in a new copy; else False, and a new copy is made as before."""
    def git(*a):
        return prtest.git(warm.w, *a, check=False)

    def no(why):
        log(f"the copy of the last test can't be kept: {why}")
        return False
    if not old or old == sha or not (warm.w / ".git").exists():
        return False
    warm.clean()
    if git("fetch", "--quiet", "origin", branch).returncode != 0:
        return no("GitHub not reachable")
    if any(git("merge-base", "--is-ancestor", old, x).returncode != 0 for x in (sha, "HEAD")):
        return no("the branch's history was rewritten, or the copy holds another commit")
    before = prtest.gitOut(warm.w, "rev-parse", "HEAD")
    # The fix first, main after it: a fix that already solved a clash with main brings the solution along. Main first ran into the
    # solved clash again, and 730's retest of 12-26 made a new copy: 4 to 5 hours instead of about half an hour.
    r = git("-c", "user.name=Rim3D PC", "-c", "user.email=noreply@example.com", "merge", "--no-ff", "--no-edit",
            "--quiet", sha)
    if r.returncode != 0:
        git("merge", "--abort")
        return no("the fix doesn't merge into it")
    if not onNewestMain(warm, sha):
        return no("main clashes with the branch")
    fresh = git("merge-tree", "--write-tree", "origin/main", sha)
    if fresh.returncode != 0 or fresh.stdout.strip() != prtest.gitOut(warm.w, "rev-parse", "HEAD^{tree}"):
        return no("its files would differ from a new copy's")
    was, now = stepOutputs(warm, old), stepOutputs(warm, "HEAD")
    gone = [n for n, makes in was.items() if now.get(n) != makes]  # a dropped output would stay behind and hide a gap
    if gone:
        return no("art steps make other files now: " + ", ".join(gone[:8]))
    redoMovedSteps(warm, before)
    return True


def smokeFiles(hub, sources):
    """{SmokeTest*.cpp: the smokes built in it}, from SmokeTest.cpp's list of names (hub) and every source's text."""
    out = {}
    for name, build in re.findall(r'TestName == TEXT\("(\w+)"\)\)\s*\{\s*(\w+)\(', hub):
        for f, text in sources.items():
            if f.endswith(".cpp") and f"USmokeTestSubsystem::{build}(" in text:
                out.setdefault(f, set()).add(name)
    return out


def touchedSmokes(changed, root, smap):
    """The smokes a change can show in, or None for all of them. A file of the game touches the smokes that look at it: those
    whose test includes its header (directly or through other headers) and those smoke_map.json names. Everything else touches all: the
    sim, data, art, tools, a header SHARED_BY files use, a file nobody claims."""
    folder = Path(root) / "game" / "Source" / "Rim3D"
    src = None
    out = set()
    for f in changed:
        if any(fnmatch.fnmatch(f, g) for g in NO_EFFECT):
            continue
        name = f.rsplit("/", 1)[-1]
        if not f.startswith(GAME_CODE) or not name.endswith((".cpp", ".h")):
            return None
        if src is None:
            src = {p.name: p.read_text(encoding="utf-8", errors="replace") for p in folder.glob("*") if p.suffix in (".cpp", ".h")}
            includes = {n: {i.rsplit("/", 1)[-1] for i in re.findall(r'#include "([^"]+)"', t)} for n, t in src.items()}
            tests = smokeFiles(src.get("SmokeTest.cpp", ""), src)
            sees = {}
            for t in tests:
                seen, todo = set(), set(includes[t])
                while todo:
                    h = todo.pop()
                    seen.add(h)
                    todo |= includes.get(h, set()) - seen
                sees[t] = seen
        if name.startswith("SmokeTest"):
            if name == "SmokeTest.cpp" or name not in tests:
                return None
            out |= tests[name]
            continue
        header = name.rsplit(".", 1)[0] + ".h"
        if header not in src or sum(header in i for i in includes.values()) >= SHARED_BY:
            return None
        hit = {prtest.ptSmokeName(s) for s in prtest.ptSmokesFor([f], smap)} - {"load"}
        for t, seen in sees.items():
            if header in seen:
                hit |= tests[t]
        if not hit:
            return None
        out |= hit
    return out


def keptPasses(warm, e, names, smap):
    """{smoke: why it needn't run again}: it passed in this copy, and nothing it looks at changed since. A retest after a fix ran all
    38 smokes again (100 min), and with some fault anywhere in 1 of 33 runs even a perfect pack got through only 1 time in 3
    (730, 2026-12-25: five rounds). `load` and what failed last time always run."""
    out, touched = {}, {}
    for spec, name in names.items():
        p = (e.get("passes") or {}).get(name)
        if not p or name == "load" or name in (e.get("failedSmokes") or []) or p.get("spec") not in (None, spec):
            continue
        head = p.get("head", "")
        if head not in touched:
            r = prtest.git(warm.w, "diff", "--name-only", "--no-renames", head, "HEAD", check=False)
            touched[head] = touchedSmokes(r.stdout.split("\n")[:-1], warm.w, smap) if head and r.returncode == 0 else None
            log(f"changed since {head[:8]}: touches {'every smoke' if touched[head] is None else sorted(touched[head]) or 'no smoke'}")
        if touched[head] is not None and name not in touched[head]:
            out[name] = f"passed at {head[:8]}"
    return out


def passesFromLog(pr, sha, head):
    """The passes of a last test done by a version before 11, which only logged them: {smoke: pass}."""
    try:
        text = (HOME / "logs" / f"pr{pr}.log").read_text(encoding="utf-8", errors="replace")
    except OSError:
        return {}
    at = text.rfind(f" {sha[:8]} in ")
    if at < 0:
        return {}
    last = dict(re.findall(r"smoke (\w+): (pass|FAIL)", text[at:]))
    return {n: dict(head=head) for n, how in last.items() if how == "pass"}


def provenSmokes():
    """Names of the smokes some merged PR has passed on this PC."""
    try:
        text = EVENTS.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return set()
    return {n for m in re.findall(r"MERGED \(passed with ([^;)]*)", text) for n in m.split(", ")}


def fastLane(pr):
    """Only numbers in existing data files changed (docs/setup/fastlane.md)? Anything but exit 0 means the normal test."""
    text = repoFile("tools/fastlane.py")
    if not text:
        return False
    script = HOME / "fastlane.py"
    script.write_text(text, encoding="utf-8")
    try:
        r = subprocess.run([sys.executable, str(script), "--pr", str(pr)], cwd=str(HOME), capture_output=True, text=True,
                           encoding="utf-8", errors="replace", timeout=120, creationflags=NOWIN)
    except (OSError, subprocess.SubprocessError) as ex:
        log(f"fastlane.py did not answer ({ex}): normal test")
        return False
    log(f"fastlane.py: {(r.stdout or r.stderr).strip()[:300]}")
    return r.returncode == 0


def missingFiles(sha, branch, root, tag):
    """The first minute's look: models, clips and raw files the commit's art steps need that aren't on this PC, by the commit's own
    tools/pack_files.py. What main lacks too is no news and stops nobody (its art steps have always done without). [] when all are
    there, or when the look itself can't be done (then the art steps find out, as before)."""
    prtest.git(GAME, "fetch", "--quiet", "origin", "+refs/heads/main:refs/remotes/origin/main", check=False)
    prtest.git(GAME, "fetch", "--quiet", "origin", branch, check=False)
    tools = HOME / "tmp" / tag / "look" / "tools"
    tools.mkdir(parents=True, exist_ok=True)
    for name in ("pack_files.py", "update.py"):
        r = prtest.git(GAME, "show", f"{sha}:tools/{name}", check=False)
        if r.returncode != 0:
            return []  # a branch from before pack_files.py
        (tools / name).write_text(r.stdout, encoding="utf-8")

    def look(ref):
        try:
            r = subprocess.run([sys.executable, str(tools / "pack_files.py"), "--ref", ref, "--git", str(GAME), "--root", str(root),
                                "--play", str(GAME), "--all"], capture_output=True, text=True, encoding="utf-8", errors="replace",
                               timeout=300, creationflags=NOWIN)
        except subprocess.TimeoutExpired:
            log("looking for missing files took over 5 min: left to the art steps")
            return None
        found = [ln for ln in r.stdout.splitlines() if ln.startswith("MISSING")]
        if r.returncode and not found:
            log(f"could not look for missing files: {(r.stderr or r.stdout).strip()[-300:]}")
            return None
        return found
    missing = look(sha)
    if not missing:
        return []
    old = look("origin/main")
    if old is None:
        return []
    news = [ln for ln in missing if ln not in set(old)]
    log(f"files not on this PC: {len(news)} new, {len(missing) - len(news)} that main lacks too")
    return news[:40] + ([f"MISSING: {len(news) - 40} more files"] if len(news) > 40 else [])


def smokeHub(sha):
    """The commit's SmokeTest.cpp, which knows every smoke's name; "" when it can't be read."""
    r = prtest.git(GAME, "show", f"{sha}:game/Source/Rim3D/SmokeTest.cpp", check=False)
    return r.stdout if r.returncode == 0 else ""


def badSmokes(specs, sha):
    """Wrong names in a smoke list. prtest.py is installed by the PC queue, maybe later than this file: then nothing is said."""
    look = getattr(prtest, "ptBadSmokes", None)
    return look(specs, smokeHub(sha)) if look else []


def one(pr):
    """One round of a PR's test. However it ends, GitHub is told whether the branch is free again."""
    pr = int(pr)
    try:
        return oneRound(pr)
    finally:
        tellVerdict(pr)


def oneRound(pr):
    e = next(x for x in readTodo() if x["pr"] == pr)
    (HOME / f"pr{pr}.pid").write_text(str(os.getpid()))
    tag = f"pr{pr}"
    # Own temp folder: Epic's Build.bat locks %TMP%\\...Build.bat.lock while it runs, and every Unreal start calls it, so
    # one copy's 1 h compile froze every other copy's Unreal for that hour (2026-12-18).
    tmp = HOME / "tmp" / tag
    tmp.mkdir(parents=True, exist_ok=True)
    os.environ["TMP"] = os.environ["TEMP"] = str(tmp)
    cfg = prtest.warmCfg(QUEUE)
    copy = Path(e.get("copy") or rf"C:\Dev\Rim3D-{tag}")
    cfg.update(dir=str(copy), maxActions=ACTIONS, gbPerAction=JOB_GB, reserveGb=KEEP_GB)
    warm = prtest.Warm(QUEUE, cfg)
    warm.out = RESULTS

    def fail(note, **extra):
        e2 = next(x for x in readTodo() if x["pr"] == pr)
        slow = extra.pop("slow", False)
        if slow and e2.get("slowRetries", 0) < 2:  # only ran out of time: the PC was busy, not the PR's fault
            editTodo(pr, status="todo", note=note, slowRetries=e2.get("slowRetries", 0) + 1, notBefore=0)
            log(f"EVENT-LESS RETRY: {note}: only timeouts, again now")
            return 1
        editTodo(pr, failedSha=extra.get("sha", ""))
        if extra.get("logs"):  # a compile or GitHub fail in between keeps the list
            editTodo(pr, failedSmokes=sorted(extra["logs"]), failKinds=extra.pop("kinds", {}))
        comment(pr, cfg, note, extra)
        (RESULTS / f"{tag}.json").write_text(json.dumps(dict(pr=pr, status="failed", note=note, **extra), indent=1))
        setStatus(pr, "failed", note)
        event(f"PR {pr} FAILED: {note}")
        return 1

    p = prtest.ghJson(f"https://api.github.com/repos/{cfg['repo']}/pulls/{pr}", cfg)
    if p.get("merged"):
        setStatus(pr, "merged", "already merged")
        event(f"PR {pr} MERGED (already)")
        return 0
    if p.get("state") != "open":
        setStatus(pr, "skipped", f"PR is {p.get('state')}")
        event(f"PR {pr} SKIPPED: {p.get('state')}")
        return 0
    branch, sha = p["head"]["ref"], p["head"]["sha"]
    log(f"PR {pr} {branch} {sha[:8]} in {copy}")
    editTodo(pr, sha=sha)  # the commit under test: a crash fails this one (fix 1)

    waitDay("setup")
    if e.get("passedSha") == sha:  # passed earlier, only the merge was held up
        return mergeAndUpdate(pr, tag, cfg, copy, branch, sha, e, fail, e.get("passedNote", ""))
    # The PC compiles and tests while GitHub's checks run (sneed 2026-12-19); mergePr still merges only on green. A red
    # check fails the PR like a PC fail, looked at here, after the compile and before each smoke.
    ci = prtest.ciState(sha, cfg)
    if ci == "red":
        return fail(CHECKS_FAILED, sha=sha)
    if fastLane(pr):
        if ci == "pending" and not prtest.noChecks(sha, cfg):  # nothing to do on the PC meanwhile
            editTodo(pr, status="todo", note="GitHub's checks still running", notBefore=time.time() + 60)
            log("GitHub's checks still running: looking again in a minute")
            return 0
        event(f"PR {pr}: fast lane (only numbers changed: no PC test)")
        return mergeAndUpdate(pr, tag, cfg, copy, branch, sha, e, fail, "fast lane")
    tellTest(cfg, pr, sha, "pending", "the PC tests this commit")  # not for a fast lane or a merge that waits: they come round every minute
    editTodo(pr, told=sha)
    marker = copy / "game" / "Saved" / "Warm" / "artdone.txt"  # the PR commit whose build and art are finished here
    setup = marker.with_name("setup.txt")  # the PR commit merged here: an interrupted test goes on with its art steps
    missing = missingFiles(sha, branch, copy if setup.exists() else artSource(), tag)
    if missing:
        return fail("files missing on the PC, nothing was built", sha=sha, errors=missing)
    wrong = badSmokes(e.get("smokes") or [], sha)
    if wrong:
        return fail("the smoke list is wrong, nothing was built: `backlog.py add` it again with the right names", sha=sha, errors=wrong)
    if "passes" not in e and e.get("failedSmokes") and setup.exists():
        last = setup.read_text().strip()
        editTodo(pr, passes=passesFromLog(pr, last, prtest.gitOut(warm.w, "rev-parse", "HEAD")))
    if any(m.exists() and m.read_text().strip() == sha for m in (setup, marker)):
        before = prtest.gitOut(warm.w, "rev-parse", "HEAD")
        if onNewestMain(warm, sha):
            setup.write_text(sha)
            if prtest.gitOut(warm.w, "rev-parse", "HEAD") != before:
                marker.unlink(missing_ok=True)  # main brought something new: compile and art steps look again
        else:
            marker.unlink(missing_ok=True)
            setup.unlink(missing_ok=True)
    resume = kept = False
    if marker.exists() and marker.read_text().strip() == sha:
        resume = prtest.git(warm.w, "merge-base", "--is-ancestor", sha, "HEAD", check=False).returncode == 0
    if resume:
        log("art already done for this commit: build what changed, then smokes")
        waitDay("compile")
        waitQueue("compile")
        ok, blog = warm.build(tag)
        if not ok:
            return fail("compile failed", sha=sha, log=str(blog), errors=prtest.errorLines(blog))
        if prtest.ciState(sha, cfg) == "red":
            return fail(CHECKS_FAILED, sha=sha)
        base = prtest.gitOut(warm.w, "rev-parse", "origin/main")
        return finish(pr, e, tag, cfg, copy, warm, branch, sha, base, fail)
    if (setup.exists() and setup.read_text().strip() == sha
            and prtest.git(warm.w, "merge-base", "--is-ancestor", sha, "HEAD", check=False).returncode == 0):
        log("picking up this copy where it stopped")
        base = prtest.gitOut(warm.w, "rev-parse", "origin/main")
    elif keepCopy(warm, setup.read_text().strip() if setup.exists() else "", sha, branch):
        log("same copy as last time: only what the fix changed is made again")
        kept = True
        marker.unlink(missing_ok=True)
        setup.write_text(sha)
        base = prtest.gitOut(warm.w, "rev-parse", "origin/main")
    else:
        marker.unlink(missing_ok=True)
        setup.unlink(missing_ok=True)
        editTodo(pr, passes={})  # another copy, maybe with other art
        src = artSource()
        if src != copy:
            cfg["game"], warm.game = str(src), src
        log(f"new copy with the art of {warm.game}")
        warm.ensure()
        warm.reset("FETCH_HEAD", from_origin=True)
        mirrorExports(copy, Path(cfg["game"]))
        relocate(copy)
        base = prtest.gitOut(warm.w, "rev-parse", "HEAD")
        prtest.git(warm.w, "fetch", "--quiet", "origin", branch)
        r = prtest.git(warm.w, "-c", "user.name=Rim3D PC", "-c", "user.email=noreply@example.com", "merge", "--no-ff",
                       "--no-edit", "--quiet", sha, check=False)
        if r.returncode != 0:
            prtest.git(warm.w, "merge", "--abort", check=False)
            return fail("conflicts with main", sha=sha)
        setup.parent.mkdir(parents=True, exist_ok=True)
        setup.write_text(sha)
    waitDay("compile")
    waitQueue("compile")
    waitRam(8, "compile")
    ok, blog = warm.build(tag)
    if not ok:
        return fail("compile failed", sha=sha, log=str(blog), errors=prtest.errorLines(blog))
    if prtest.ciState(sha, cfg) == "red":
        return fail(CHECKS_FAILED, sha=sha)

    def artFailed(note):
        earlyComment(pr, cfg, sha, note, alog, "The other art steps and the smokes run all the same, to show what else is wrong (some may only "
                     "miss that art), but no pass of this test is kept. Push the fix as soon as it is ready, don't wait for the end: the next "
                     "smoke isn't started then and the new test begins.")
        tellTest(cfg, pr, sha, "failure", "an art step failed: push the fix")  # so the push must go through now
        editTodo(pr, told="")

    with ArtSlot():
        waitDay("art steps")
        waitQueue("art steps")
        waitRam(6, "art steps")
        alog = RESULTS / f"{tag}-art.log"
        tryFailedStepsAgain(copy)
        # In a kept copy a fail only means a new copy, so nothing is told yet.
        code, told = runArt(warm.w, alog, lambda: None if kept else artFailed("an art step failed, others still run"))
    if code != 0 and kept:
        log(f"an art step failed (exit {code}) in the copy kept from last time: once more in a new copy")
        setup.unlink(missing_ok=True)
        return oneRound(pr)
    if code != 0:
        # The smokes still run: 730's first test told of three art steps only, and its seven failing smokes came a round later.
        note = f"an art step failed (exit {code})"
        if not told:
            artFailed(note)
        return finish(pr, e, tag, cfg, copy, warm, branch, sha, base, lambda n, **kw: fail(
            f"{note}; {n}" if kw.get("logs") or n == CHECKS_FAILED else note, **{"sha": sha, "log": str(alog), **kw, "slow": False}), badArt=True)
    made = re.findall(r"^\[update\] \+ ([\w-]+):", alog.read_text(encoding="utf-8", errors="replace"), re.M)
    if made:
        log(f"art was made again ({', '.join(made[:12])}): every smoke runs")
        editTodo(pr, passes={})
    marker.parent.mkdir(parents=True, exist_ok=True)
    marker.write_text(sha)
    return finish(pr, e, tag, cfg, copy, warm, branch, sha, base, fail)


def timedOut(slog):
    try:
        text = Path(slog).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return False
    return "Timed out" in text or "did not quit in time" in text


def runSmoke(warm, spec, tag, copy, spoilt):
    """One smoke with its verdict: (passed, its log, "every time" or "sometimes" for a fail). A fail the PC caused (frozen, out of
    memory, out of time) is run again and the second run counts, as since version 9. Any other fail stays a fail; it is run again only to
    say how it fails, because a fault that comes and goes is looked for, and proven fixed, in another way."""
    name = prtest.ptSmokeName(spec)
    run = spec if "-TimeoutSeconds" in spec else spec + " -TimeoutSeconds 600"  # two other copies build beside it
    good, slog, why = smokeOnce(warm, spec, run, tag, copy)
    if good:
        return True, slog, ""
    text = slog.read_text(encoding="utf-8", errors="replace")
    if timedOut(slog):
        why = why or "timed out"
    elif "CRASH" in text and "Ran out of memory" not in text:
        why = ""  # a crash is the game's own fault, however busy the PC is
    first = slog.with_name(slog.stem + "-first" + slog.suffix)
    shutil.copy2(slog, first)
    waitDay("smoke " + spec)
    if why:
        log(f"smoke {spec} failed, but {why}: once more")
        spoilt.append(f"{name} ({why})")
        good, slog, _ = smokeOnce(warm, spec, run, tag, copy)
        return good, slog, "" if good else "every time"
    log(f"smoke {spec} failed: once more, only to see whether it fails every time")
    again, _, _ = smokeOnce(warm, spec, run, tag, copy)
    return False, first, "sometimes" if again else "every time"


def finish(pr, e, tag, cfg, copy, warm, branch, sha, base, fail, badArt=False):
    """Smokes, merge, game update."""
    changed = warm.changed(base, sha)
    smap = prtest.ptSmokeMap(warm.w / "tools" / "pcqueue" / "smoke_map.json")
    specs = list(e.get("smokes") or [])
    for t in prtest.ptSmokesFor(changed, smap) if e.get("mapSmokes", True) is not False else []:
        if prtest.ptSmokeName(t) not in [prtest.ptSmokeName(s) for s in specs]:
            specs.append(t)
    e = next((x for x in readTodo() if x["pr"] == pr), e)  # what this test wrote since it began
    names = {s: prtest.ptSmokeName(s) for s in specs}
    kept = {} if badArt else keptPasses(warm, e, names, smap)
    # What failed last time runs first: a fix that didn't work shows in minutes (sneed 2026-12-24).
    # Then load (nothing works if it doesn't), then those no merged PR ever passed: the likeliest to fail.
    again, proven, kinds = set(e.get("failedSmokes") or []), provenSmokes(), e.get("failKinds") or {}
    specs = [s for s in specs if names[s] not in kept]
    specs.sort(key=lambda s: (names[s] not in again, names[s] != "load", names[s] in proven))
    log(f"{len(changed)} files changed; smokes: {specs}; passes kept: {sorted(kept) or 'none'}")

    head = prtest.gitOut(warm.w, "rev-parse", "HEAD")
    passes = {n: p for n, p in (e.get("passes") or {}).items() if n in kept}
    outcome, spoilt, how = {}, [], {}
    # A fail of this very commit stands, also when the PC went off before the test's end: only a new commit (or `add`) clears it.
    fails = dict((e.get("roundFails") or {}).get(sha) or {})
    for n, (kind, slog) in fails.items():
        if n in names.values() and not badArt:
            outcome[n], how[n] = (False, slog), kind
    specs = [s for s in specs if names[s] not in outcome]
    for at, spec in enumerate(specs):
        name = names[spec]
        if badArt and headMoved(pr, cfg, sha):
            log("the fix of the art step is there: this test ends here")
            break
        # A fault that came and went is not proven gone by one pass.
        runs = AFTER_SOMETIMES if name in again and kinds.get(name, "sometimes") == "sometimes" else 1
        for n in range(runs):
            waitDay("smoke " + spec)
            if prtest.ciState(sha, cfg) == "red":
                return fail(CHECKS_FAILED, sha=sha)
            with Lock("smoke"):
                waitQueue("smoke")
                good, slog, kind = runSmoke(warm, spec, tag, copy, spoilt)
            if not good:
                break
        if not good and n:
            kind = "sometimes"
        outcome[name] = (good, str(slog))
        if good:
            if not badArt:  # kept at once: the PC going off in the middle of a test costs one smoke, not all
                passes[name] = dict(head=head, spec=spec)
                editTodo(pr, passes=passes)
            continue
        how[name] = kind
        if not badArt and not timedOut(slog):
            fails[name] = [kind, str(slog)]
            editTodo(pr, roundFails={sha: fails})
        left = len(specs) - at - 1
        if len(how) == 1 and left > EARLY_LEFT and not badArt and not timedOut(slog):
            earlyComment(pr, cfg, sha, f"smoke failed: {name} ({kind})", slog,
                         f"The test goes on, {left} smokes are left. Start on the cause now; a second comment lists every fail when the "
                         "test ends: push ONE fix for all of them after it.")
    bad = [n for n, (g, _) in outcome.items() if not g]
    if bad:
        return fail("smoke failed: " + ", ".join(f"{n} ({how[n]})" for n in bad), slow=all(timedOut(outcome[n][1]) for n in bad), sha=sha,
                    logs={n: l for n, (g, l) in outcome.items() if not g}, kinds=how)
    if badArt:
        return fail("no smoke failed", sha=sha)

    note = ", ".join(list(outcome) + sorted(kept)) or "compile only"
    if kept:
        note += "; passes kept from the last test: " + ", ".join(sorted(kept))
    if spoilt:
        note += "; ran twice: " + ", ".join(spoilt)
    editTodo(pr, passedSha=sha, passedNote=note, failedSmokes=[], failKinds={})
    return mergeAndUpdate(pr, tag, cfg, copy, branch, sha, e, fail, note)


def headMoved(pr, cfg, sha):
    try:
        return prtest.ghJson(f"https://api.github.com/repos/{cfg['repo']}/pulls/{pr}", cfg)["head"]["sha"] != sha
    except Exception:  # noqa: BLE001 - GitHub away: go on
        return False


def mergeAndUpdate(pr, tag, cfg, copy, branch, sha, e, fail, note):
    none = prtest.noChecks(sha, cfg)  # docs only: GitHub runs no checks; "light" lets it merge after 10 min without any
    ok, why = prtest.mergePr(QUEUE, cfg, dict(id=f"backlog-{tag}", pr=pr, sha=sha, branch=branch, light=none,
                                              require=e.get("require")), wait_min=13 if none else 1)
    if not ok:
        tries = next(x for x in readTodo() if x["pr"] == pr).get("mergeTries", 0)
        waitOnly = "still running" in why or "push to main refused" in why
        if waitOnly and tries < 60 + 36:
            # Fix 6 (2026-12-19): a passed PR only waiting on GitHub keeps its pass. Every minute for the first hour, then
            # every 10 min for 6 more hours; it merges the moment GitHub is green, with no retest. Main may move
            # meanwhile, as it already could in the first hour; the merge itself still refuses a conflict.
            wait = 60 if tries < 60 else 600
            editTodo(pr, status="todo", note=why, mergeTries=tries + 1, notBefore=time.time() + wait)
            log(f"passed, merge again in {wait // 60} min ({why})")
            return 0
        if not waitOnly:
            editTodo(pr, passedSha="")  # a conflict or a red check: the fix is a new commit, which is tested afresh
        # GitHub still not green after 7 h: failed, but the pass is kept; `backlog.py add` or the checks going green and
        # a re-add merges it straight away (one() sees passedSha == the PR's commit).
        return fail(f"passed with {note}; {why}", sha=sha)
    setStatus(pr, "merged", "passed with " + note)
    event(f"PR {pr} MERGED (passed with {note})")
    (HOME / "update.due").write_text(str(pr))  # schedStep: once the line is empty, or now (setting)
    try:  # this copy's art goes into the next one; only the newest merged copy is kept, and none once the line is empty
        if note != "fast lane" and (copy / "game" / "Content").is_dir():
            setArtSource(copy)
    except Exception as ex:  # noqa: BLE001
        log(f"deleting an old copy failed: {ex}")
    return 0


class HangCheck:
    """A worker whose whole process tree does no work for 40 min while it isn't waiting on purpose is stuck."""

    def __init__(self):
        self.last, self.seen = {}, {}

    def stuck(self, pid):
        snap = pcqueue.pcqSnapshot()
        if not snap or pid not in snap:
            return None
        tree = pcqueue.pcqTreeOf(snap, pid)
        cpu = sum(snap[p][2] for p in tree)
        try:
            held = time.time() - (HOME / f"waiting{pid}").stat().st_mtime < 120
        except OSError:
            held = False
        old = self.last.get(pid)
        if old is None or held or abs(cpu - old) > 5:
            self.last[pid], self.seen[pid] = cpu, time.time()
        return tree if time.time() - self.seen[pid] > 2400 else None


def sched():
    RESULTS.mkdir(exist_ok=True)
    with Lock("sched"):
        if schedAlive():
            return 0
        (HOME / "sched.pid").write_text(str(os.getpid()))
    procs, hang, state = {}, HangCheck(), dict(start=0.0, look=0.0)
    global GIT_TIMEOUT_S
    GIT_TIMEOUT_S = 300  # the scheduler's own git calls are fetches and shows: keep them well inside STALE_BEAT_S
    while True:
        beat()
        try:
            if schedStep(procs, hang, state):
                return 0
        except Exception:  # noqa: BLE001 - one bad moment (GitHub, a locked file) never ends the line
            log("scheduler step failed, going on:\n" + traceback.format_exc())
        time.sleep(10)


def installNewer():
    """A higher VERSION in main's tools/prline replaces the files here, between two PRs; a fresh scheduler
    takes over."""
    try:
        text = repoFile("tools/prline/backlog.py")
        new = int(re.search(r"^VERSION = (\d+)", text, re.M).group(1))
        if new <= VERSION:
            return False
        compile(text, "backlog.py", "exec")
    except (OSError, AttributeError, SyntaxError, TypeError, ValueError):
        return False
    upd = repoFile("tools/prline/upd.py")
    for f, text in (("upd.py", upd), ("backlog.py", text)):
        if not text:
            continue
        (HOME / (f + ".new")).write_text(text, encoding="utf-8")
        os.replace(HOME / (f + ".new"), HOME / f)
    log(f"installed version {new} from the repo")
    (HOME / "sched.pid").unlink(missing_ok=True)
    startSched()
    return True


def schedStep(procs, hang, state):
    for pr, pp in list(procs.items()):
        if pp.poll() is not None:
            del procs[pr]
            st = next((x["status"] for x in readTodo() if x["pr"] == pr), "?")
            if st == "running":
                crashed(pr, f"worker ended (exit {pp.returncode}) without a result")
            state["start"] = 0.0  # the next one starts at once
    adopted = 0  # workers an earlier scheduler started
    for x in readTodo():
        if x["status"] == "running" and x["pr"] not in procs:
            if workerAlive(x["pr"]):
                adopted += 1
            elif next(y["status"] for y in readTodo() if y["pr"] == x["pr"]) == "running":
                crashed(x["pr"], "worker ended without a result")
    if time.time() - state["look"] > 60:
        state["look"] = time.time()
        for x in readTodo():
            if x["status"] == "running" and workerAlive(x["pr"]):
                tree = hang.stuck(int((HOME / f"pr{x['pr']}.pid").read_text().strip()))
                if tree:
                    log(f"PR {x['pr']}: no work for 40 min, stopping its worker")
                    pcqueue.pcqKillPids(tree)
        requeueChanged()
    if not procs and not adopted and time.time() - state.get("version", 0) > 600:
        state["version"] = time.time()
        if installNewer():
            return True
    left = [x for x in readTodo() if x["status"] in ("todo", "failed", "running")]
    # No shuffling (sneed 2026-12-18 23:04): the first PR that isn't merged is worked on until it is. A failed one holds
    # the line until its fix is pushed (requeueChanged), then it is tested again at once.
    todo = [x for x in left[:1] if x["status"] == "todo" and x.get("notBefore", 0) < time.time()]
    each = setting("updateAfterEachMerge", False) is True
    # Fix 2 (2026-12-19): only PRs still to test count as "not empty". A failed PR waits on its thread's fix, maybe for
    # hours, and held back the update of everything merged before it.
    waitingPrs = [x for x in left if x["status"] in ("todo", "running")]
    due = updateDue()
    if (each or not waitingPrs) and not procs and not adopted and due and time.time() >= updateNextTry():
        ok, ulog = gameUpdate("line")  # the line waits for it: one job at a time on the PC
        event(f"game update: {'ok' if ok else 'FAILED, log ' + str(ulog)}")
        if ok:
            (HOME / "update.due").unlink(missing_ok=True)
            (HOME / "update.failed").unlink(missing_ok=True)
        else:  # fix 4: kept and tried again in 30 min (Unreal open, a blip), never dropped; the alert check sees it
            (HOME / "update.failed").write_text(f"{time.time() + UPDATE_RETRY_S}\n{ulog}", encoding="utf-8")
        return False
    if not left and not procs and not adopted and not due:
        if not (HOME / "update.due").exists():  # an update held back: the game folder's art is old, the last tested copy stays the source
            setArtSource(None)
        event("backlog: nothing left to run")
        return True
    if (todo and len(procs) + adopted < MAX_PAR and not night() and time.time() - state["start"] > 300
            and (not procs and not adopted or prtest.freeRamGb() >= 10)):
        e = todo[0]
        setStatus(e["pr"], "running")
        (HOME / "logs").mkdir(exist_ok=True)
        lf = open(HOME / "logs" / f"pr{e['pr']}.log", "a", encoding="utf-8", errors="replace")
        procs[e["pr"]] = subprocess.Popen([sys.executable.replace("pythonw", "python"), __file__, "one",
                                           str(e["pr"])], stdout=lf, stderr=subprocess.STDOUT, cwd=str(HOME),
                                          creationflags=NOWIN, env=dict(os.environ, PYTHONUNBUFFERED="1"))
        state["start"] = time.time()
        log(f"started PR {e['pr']}")
    return False


def updateNextTry():
    """When a failed game update may run again (0: no failed one)."""
    try:
        return float((HOME / "update.failed").read_text(encoding="utf-8").split()[0])
    except (OSError, ValueError, IndexError):
        return 0.0


def schedAlive():
    try:
        return pcqueue.pcqProcessAlive(int((HOME / "sched.pid").read_text().strip()))
    except (OSError, ValueError):
        return False


def trialOf(copy, sha):
    """(the branch's commit a trial on this PC ran in this copy, its passes {smoke: pass}, why not). A pack is tried here before its PR,
    and the PR then made the same art and ran the same smokes a second time (bodies, 2026-12-29: about 6 h of art). The trial's script
    writes game/Saved/Warm/trial.json: sha, head, passes {smoke: {spec, log}}. The PR's test then goes on in that copy as in one kept
    from a last test: it merges what the PR has on top, compiles, lets update.py look at every art step, and keptPasses judges every
    pass by what changed since. So nothing is taken on trust but a smoke that passed after the last art step."""
    copy = Path(copy)
    try:
        t = json.loads((copy / "game" / "Saved" / "Warm" / "trial.json").read_text(encoding="utf-8"))
        tried, head, found = t["sha"], t["head"], t["passes"]
        art = (copy / "game" / "Saved" / "ArtSteps" / "stamps.json").stat().st_mtime
    except (OSError, ValueError, KeyError) as ex:
        return None, {}, f"no finished trial in {copy} ({ex})"
    if prtest.gitOut(copy, "rev-parse", "HEAD") != head:
        return None, {}, f"{copy} is no longer on the trial's commit {head[:8]}"
    prtest.git(copy, "fetch", "--quiet", "origin", sha, check=False)
    if any(prtest.git(copy, "merge-base", "--is-ancestor", tried, x, check=False).returncode != 0 for x in (head, sha)):
        return None, {}, f"the PR does not hold the trial's commit {tried[:8]}"
    passes = {}
    for name, p in found.items():
        slog = Path(p.get("log", ""))
        if slog.is_file() and slog.stat().st_mtime > art and prtest.ptSmokeName(p.get("spec", "")) == name:
            passes[name] = dict(head=head, spec=p["spec"])
    return tried, passes, ""


def add(pr, smokes, tried=None):
    """Any thread's way into the line. The smokes that smoke_map.json ties to the changed files are added by the test."""
    pr = int(pr)
    cfg = prtest.warmCfg(QUEUE)
    p = prtest.ghJson(f"https://api.github.com/repos/{cfg['repo']}/pulls/{pr}", cfg)
    if p.get("state") != "open":
        print(f"PR {pr} is not open: not added")
        return 1
    if smokes:
        prtest.git(GAME, "fetch", "--quiet", "origin", p["head"]["ref"], check=False)
        wrong = badSmokes(smokes, p["head"]["sha"])
        if wrong:
            print(f"PR {pr} not added: " + "; ".join(wrong))
            return 1
    if tried:
        commit, passes, why = trialOf(tried, p["head"]["sha"])
        if why:
            print(f"PR {pr} not added: {why}")
            return 1
    with Lock("todo"):
        todo = readTodo()
        e = next((x for x in todo if x["pr"] == pr), None)
        if e is None:
            e = dict(pr=pr, branch=p["head"]["ref"], smokes=[], mapSmokes=True, require=None, status="todo", note="")
            todo.append(e)
        elif e["status"] not in ("todo", "running"):
            e.update(status="todo", note="", failedSha="", slowRetries=0, crashes=0, mergeTries=0, roundFails={})
        if smokes:
            e["smokes"] = list(smokes)
        if tried and e["status"] != "running":
            (Path(tried) / "game" / "Saved" / "Warm" / "artdone.txt").unlink(missing_ok=True)
            (Path(tried) / "game" / "Saved" / "Warm" / "setup.txt").write_text(commit)
            e.update(copy=str(tried), passes=passes)
            print(f"goes on in the trial's copy {tried}; passed there: {', '.join(sorted(passes)) or 'nothing'}")
        writeTodo(todo)
    if not schedAlive():
        startSched()
    line = [x["pr"] for x in todo if x["status"] in ("running", "todo")]
    print(f"PR {pr}: {e['status']}, place {line.index(pr) + 1} of {len(line)}. It tests, merges and updates the game by "
          "itself; a fail is commented on the PR, and a new commit is retested by itself.")
    return 0


def ensure():
    """Starts the scheduler if it isn't running and something is left (a PR, or a game update still due).
    Fix 3 (2026-12-19): the PC queue's 15-minute task calls this (through `watch`), and a scheduler that is alive but
    hasn't beaten for 15 min is stopped and started again. Only the scheduler: a PR's worker is its own process, keeps
    running and is picked up by the new scheduler (schedStep "adopted"), so a test in progress is never cut."""
    work = any(x["status"] in ("todo", "running", "failed") for x in readTodo()) or updateDue()
    if schedAlive():
        age = beatAge()
        if age is None or age < STALE_BEAT_S:  # no beat file: a version-7 scheduler, which installs 8 by itself
            print("scheduler running")
            return 0
        try:
            pid = int((HOME / "sched.pid").read_text().strip())
            snap = pcqueue.pcqSnapshot() or {}
            if pid in snap:
                pcqueue.pcqKillPids({pid: snap[pid][1]}, snap)
        except (OSError, ValueError):
            pass
        (HOME / "sched.pid").unlink(missing_ok=True)
        event(f"scheduler silent for {age / 60:.0f} min: restarted it")
    elif not work:
        print("nothing left")
        return 0
    startSched()
    time.sleep(5)
    print("scheduler started", schedAlive())
    return 0


def lineProblem():
    """Fix 7 (2026-12-19): what is wrong with the line right now, in plain words for sneed, or None. Only in PC hours."""
    if night():
        return None
    todo = readTodo()
    left = [x for x in todo if x["status"] in ("todo", "failed", "running")]
    if left:
        if not schedAlive():
            return "the PR test line has stopped and could not be started again"
        age = beatAge()
        if age is not None and age > ALERT_AFTER_S:
            return f"the PR test line has been silent for {age / 60:.0f} minutes"
        first = left[0]
        if first["status"] == "failed" and time.time() - first.get("failedAt", time.time()) > ALERT_AFTER_S:
            return (f"PR {first['pr']} failed {(time.time() - first['failedAt']) / 60:.0f} minutes ago and is holding "
                    f"the line ({first.get('note', '')[:150]}); its thread has not pushed a fix yet")
    if (HOME / "update.failed").exists():
        return "the game update after the last merges failed; the line tries again every 30 minutes"
    return None


def sendAlert(text):
    """Through a GitHub Actions run (.github/workflows/pc-line-alert.yml), which comments on the "PC line alerts" issue
    and @-mentions Sneed-code. The PC posts as sneed's own account, and GitHub never notifies anyone of their own
    @-mention, so the bot has to say it. True when GitHub took it."""
    try:
        cfg = prtest.warmCfg(QUEUE)
        prtest.ghPost(f"https://api.github.com/repos/{cfg['repo']}/dispatches", cfg,
                      {"event_type": "pc-line-alert", "client_payload": {"text": text[:1500]}})
        return True
    except Exception as ex:  # noqa: BLE001 - tried again at the next 15-minute look
        log(f"alert not sent ({ex})")
        return False


def watch():
    """The PC queue's 15-minute task: restart a dead or silent line, then ONE alert per problem and ONE when it is fixed.
    A plain script: no Claude is woken and it costs no tokens."""
    ensure()
    state = pcqueue.pcqRead(HOME / "alert.json") or {}
    problem = lineProblem()
    if problem and not state.get("open"):
        if sendAlert(f"PC line problem: {problem}. ({stamp()} on the PC)"):
            event(f"ALERT sent: {problem}")
            pcqueue.pcqWrite(HOME / "alert.json", {"open": problem, "since": time.time()})
    elif not problem and state.get("open") and not night():
        if sendAlert(f"PC line recovered: it is running again. Earlier problem: {state['open']} ({stamp()} on the PC)"):
            event("ALERT cleared: the line recovered")
            pcqueue.pcqWrite(HOME / "alert.json", {})
    return 0


def startSched():
    """Through WMI, so the scheduler is nobody's child: the PC queue ends whatever a finished job left running."""
    exe = Path(sys.executable).with_name("pythonw.exe")
    subprocess.run(["powershell", "-NoProfile", "-Command",
                    "Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{CommandLine='"
                    f'"{exe}" "{HOME / "backlog.py"}" sched' "'; CurrentDirectory='" + str(HOME) + "'} | Out-Null"],
                   creationflags=NOWIN, timeout=60)


def waitEvents(n):
    n = int(n)
    while True:
        lines = EVENTS.read_text(encoding="utf-8").splitlines() if EVENTS.exists() else []
        if len(lines) > n:
            print("\n".join(lines[n:]))
            print(f"(events now {len(lines)})")
            return 0
        time.sleep(20)


if __name__ == "__main__":
    cmd = sys.argv[1]
    if cmd == "sched":
        sys.stdout = open(HOME / "sched.log", "a", encoding="utf-8", buffering=1)
        sys.stderr = sys.stdout
        sys.exit(sched())
    if cmd == "ensure":
        sys.exit(ensure())
    if cmd == "watch":  # started windowless every 15 min: its words go to watch.log
        sys.stdout = open(HOME / "watch.log", "a", encoding="utf-8", buffering=1)
        sys.stderr = sys.stdout
        sys.exit(watch())
    if cmd == "one":
        sys.exit(one(sys.argv[2]))
    if cmd == "add":
        at = sys.argv.index("--tried") if "--tried" in sys.argv else len(sys.argv)
        sys.exit(add(sys.argv[2], sys.argv[3:at], sys.argv[at + 1] if at + 1 < len(sys.argv) else None))
    if cmd == "wait":
        sys.exit(waitEvents(sys.argv[2]))
