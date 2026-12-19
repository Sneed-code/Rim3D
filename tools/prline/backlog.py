"""The PC's PR test line (docs/setup/pcqueue.md "PR tests", sneed 2026-12-18): one PR at a time, each in its own test
copy C:\\Dev\\Rim3D-pr<N>. Pass -> merge (CI green) -> next one; one game update when the line is empty. A failed PR holds the line until its
fix is pushed. Number tweaks (tools/fastlane.py says which) skip the copy and the test.

Runs from C:\\Dev\\Rim3D-backlog; the repo's tools/prline is the source. A higher VERSION there installs itself.

  backlog.py add <pr> [smoke ...]   puts a PR at the end of the line (quote a smoke with options: "sky -SmokePhases=a+b")
  backlog.py ensure         starts the scheduler if it isn't running (the PC queue's hourly job)
  backlog.py wait <n>       blocks until events.log has more than n lines, prints the new ones
  backlog.py sched          the scheduler (start it with ensure); works todo.json until nothing is left
  backlog.py one <pr>       one PR (started by the scheduler)
"""
import datetime
import json
import os
import re
import shutil
import subprocess
import sys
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
VERSION = 7  # raise it with every change here: the PC then installs the repo's files by itself
MAX_PAR = 1  # sneed 2026-12-18 22:20: one at a time
ACTIONS = 4  # compile jobs
NO_START = datetime.time(22, 45)
RESUME = datetime.time(9, 0)
NOWIN = 0x08000000
CHECKS_FAILED = "GitHub's checks failed"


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
    """A worker that ended or hung without a result is no verdict on the PR: twice again by itself, then failed."""
    e = next(x for x in readTodo() if x["pr"] == pr)
    n = e.get("crashes", 0) + 1
    if n <= 2:
        editTodo(pr, status="todo", note=why, crashes=n, notBefore=0)
        log(f"PR {pr}: {why}; trying again ({n} of 2)")
    else:
        setStatus(pr, "failed", why)
        event(f"PR {pr} FAILED: {why}, log {HOME / 'logs' / f'pr{pr}.log'}")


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
        writeTodo(todo)


def editTodo(pr, **kw):
    with Lock("todo"):
        todo = readTodo()
        for e in todo:
            if e["pr"] == pr:
                e.update(kw)
        writeTodo(todo)


def comment(pr, cfg, note, extra):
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
            "sees the new commit, retests, merges and updates the game by itself. Don't queue a test.")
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
        try:
            p = prtest.ghJson(f"https://api.github.com/repos/{cfg['repo']}/pulls/{e['pr']}", cfg)
        except Exception as ex:  # noqa: BLE001
            log(f"GitHub not reachable: {ex}")
            return
        if p.get("merged") or p.get("state") != "open":
            setStatus(e["pr"], "merged" if p.get("merged") else "skipped", "outside the runner")
        elif p["head"]["sha"] != e["failedSha"]:
            log(f"PR {e['pr']} has a new commit: back in line")
            editTodo(e["pr"], status="todo", note="", failedSha="", slowRetries=0)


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
    if old != GAME and old != copy:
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


def gameUpdate(tag):
    """The game update goes through the PC queue: it pauses itself at 22:45 and goes on at 9 am. Waits for its end."""
    jid = prtest.queueUpdate(QUEUE, prtest.warmCfg(QUEUE), "PR backlog")
    log(f"game update queued as {jid}")
    done = Path(QUEUE) / "done" / f"{jid}.json"
    seen = time.time()
    while True:
        waiting()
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


def one(pr):
    pr = int(pr)
    e = next(x for x in readTodo() if x["pr"] == pr)
    (HOME / f"pr{pr}.pid").write_text(str(os.getpid()))
    tag = f"pr{pr}"
    # Own temp folder: Epic's Build.bat locks %TMP%\\...Build.bat.lock while it runs, and every Unreal start calls it, so
    # one copy's 1 h compile froze every other copy's Unreal for that hour (2026-12-18).
    tmp = HOME / "tmp" / tag
    tmp.mkdir(parents=True, exist_ok=True)
    os.environ["TMP"] = os.environ["TEMP"] = str(tmp)
    cfg = prtest.warmCfg(QUEUE)
    copy = Path(rf"C:\Dev\Rim3D-{tag}")
    cfg.update(dir=str(copy), maxActions=ACTIONS, gbPerAction=3.5)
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
    marker = copy / "game" / "Saved" / "Warm" / "artdone.txt"  # the PR commit whose build and art are finished here
    setup = marker.with_name("setup.txt")  # the PR commit merged here: an interrupted test goes on with its art steps
    if any(m.exists() and m.read_text().strip() == sha for m in (setup, marker)):
        before = prtest.gitOut(warm.w, "rev-parse", "HEAD")
        if onNewestMain(warm, sha):
            setup.write_text(sha)
            if prtest.gitOut(warm.w, "rev-parse", "HEAD") != before:
                marker.unlink(missing_ok=True)  # main brought something new: compile and art steps look again
        else:
            marker.unlink(missing_ok=True)
            setup.unlink(missing_ok=True)
    resume = False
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
    else:
        marker.unlink(missing_ok=True)
        setup.unlink(missing_ok=True)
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

    with ArtSlot():
        waitDay("art steps")
        waitQueue("art steps")
        waitRam(6, "art steps")
        alog = RESULTS / f"{tag}-art.log"
        code = runUpd(warm.w, ["--no-pull", "--no-build"], alog)
    if code != 0:
        return fail(f"an art step failed (exit {code})", sha=sha, log=str(alog))
    marker.parent.mkdir(parents=True, exist_ok=True)
    marker.write_text(sha)
    return finish(pr, e, tag, cfg, copy, warm, branch, sha, base, fail)


def finish(pr, e, tag, cfg, copy, warm, branch, sha, base, fail):
    """Smokes, merge, game update."""
    changed = warm.changed(base, sha)
    smap = prtest.ptSmokeMap(warm.w / "tools" / "pcqueue" / "smoke_map.json")
    specs = list(e.get("smokes") or [])
    for t in prtest.ptSmokesFor(changed, smap) if e.get("mapSmokes", True) is not False else []:
        if prtest.ptSmokeName(t) not in [prtest.ptSmokeName(s) for s in specs]:
            specs.append(t)
    log(f"{len(changed)} files changed; smokes: {specs}")

    outcome = {}
    for spec in specs:
        waitDay("smoke " + spec)
        if prtest.ciState(sha, cfg) == "red":
            return fail(CHECKS_FAILED, sha=sha)
        with Lock("smoke"):
            waitQueue("smoke")
            waitRam(6, "smoke")
            run = spec if "-TimeoutSeconds" in spec else spec + " -TimeoutSeconds 600"  # two other copies build beside it
            good, slog = warm.smoke(run, tag)
            text = slog.read_text(encoding="utf-8", errors="replace")
            if not good and ("Timed out" in text or "did not quit in time" in text):
                log(f"smoke {spec} timed out: once more")
                good, slog = warm.smoke(run, tag)
        outcome[prtest.ptSmokeName(spec)] = (good, str(slog))
    bad = [n for n, (g, _) in outcome.items() if not g]
    if bad:
        def timedOut(n):
            t = Path(outcome[n][1]).read_text(encoding="utf-8", errors="replace")
            return "Timed out" in t or "did not quit in time" in t
        return fail("smoke failed: " + ", ".join(bad), slow=all(timedOut(n) for n in bad), sha=sha, logs={n: l for n, (g, l) in outcome.items() if not g})

    note = ", ".join(outcome) or "compile only"
    editTodo(pr, passedSha=sha, passedNote=note)
    return mergeAndUpdate(pr, tag, cfg, copy, branch, sha, e, fail, note)


def mergeAndUpdate(pr, tag, cfg, copy, branch, sha, e, fail, note):
    none = prtest.noChecks(sha, cfg)  # docs only: GitHub runs no checks; "light" lets it merge after 10 min without any
    ok, why = prtest.mergePr(QUEUE, cfg, dict(id=f"backlog-{tag}", pr=pr, sha=sha, branch=branch, light=none,
                                              require=e.get("require")), wait_min=13 if none else 1)
    if not ok:
        tries = next(x for x in readTodo() if x["pr"] == pr).get("mergeTries", 0)
        if tries < 60 and ("still running" in why or "push to main refused" in why):
            editTodo(pr, status="todo", note=why, mergeTries=tries + 1, notBefore=time.time() + 60)
            log(f"passed, merge again in a minute ({why})")
            return 0
        editTodo(pr, passedSha="")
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
    while True:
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
    if (each or not left) and not procs and not adopted and (HOME / "update.due").exists():
        (HOME / "update.due").unlink()
        ok, ulog = gameUpdate("line")  # the line waits for it: one job at a time on the PC
        event(f"game update: {'ok' if ok else 'FAILED, log ' + str(ulog)}")
        return False
    if not left and not procs and not adopted:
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


def schedAlive():
    try:
        return pcqueue.pcqProcessAlive(int((HOME / "sched.pid").read_text().strip()))
    except (OSError, ValueError):
        return False


def add(pr, smokes):
    """Any thread's way into the line. The smokes that smoke_map.json ties to the changed files are added by the test."""
    pr = int(pr)
    cfg = prtest.warmCfg(QUEUE)
    p = prtest.ghJson(f"https://api.github.com/repos/{cfg['repo']}/pulls/{pr}", cfg)
    if p.get("state") != "open":
        print(f"PR {pr} is not open: not added")
        return 1
    with Lock("todo"):
        todo = readTodo()
        e = next((x for x in todo if x["pr"] == pr), None)
        if e is None:
            e = dict(pr=pr, branch=p["head"]["ref"], smokes=[], mapSmokes=True, require=None, status="todo", note="")
            todo.append(e)
        elif e["status"] not in ("todo", "running"):
            e.update(status="todo", note="", failedSha="", slowRetries=0, crashes=0, mergeTries=0)
        if smokes:
            e["smokes"] = list(smokes)
        writeTodo(todo)
    if not schedAlive():
        startSched()
    line = [x["pr"] for x in todo if x["status"] in ("running", "todo")]
    print(f"PR {pr}: {e['status']}, place {line.index(pr) + 1} of {len(line)}. It tests, merges and updates the game by "
          "itself; a fail is commented on the PR, and a new commit is retested by itself.")
    return 0


def ensure():
    """Starts the scheduler if it isn't running and something is left (the PC queue's daily jobs call this)."""
    if schedAlive() or not any(x["status"] in ("todo", "running", "failed") for x in readTodo()):
        print("scheduler running, or nothing left")
        return 0
    startSched()
    time.sleep(5)
    print("scheduler was not running: started", schedAlive())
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
    if cmd == "one":
        sys.exit(one(sys.argv[2]))
    if cmd == "add":
        sys.exit(add(sys.argv[2], sys.argv[3:]))
    if cmd == "wait":
        sys.exit(waitEvents(sys.argv[2]))
