#!/usr/bin/env python3
"""PR tests in one shared warm test copy (run by the PC job queue, tools/pcqueue/pcqueue.py; not by hand).

PR tests on the PC now go through the PR test line (docs/setup/pcqueue.md), which uses this file's parts.

The queue batches the PR tests waiting together and starts this script once for the batch:

1. Skips a PR whose GitHub checks on its newest commit already failed (broken code never takes a PC slot).
2. Makes the warm copy (C:\\Dev\\Rim3D-warm) exactly the game folder's commit plus the PRs: aborts any merge, hard
   resets, removes every untracked non-ignored file, mirrors game\\Content, assets\\raw and the third-party plugins
   from the game folder (robocopy /MIR /XJ: never through a junction), copies the art-step stamps, then merges each
   PR's branch. A PR that conflicts is sent back to run alone. The merges are then un-committed onto the base
   (reset --soft), so Unreal's adaptive unity build compiles only the changed files on their own.
3. Builds only when the code differs from what the warm copy was last built from (art and data-only PRs skip the
   compile). Changed build rules (*.Build.cs, *.Target.cs, .uproject, .uplugin) clean the project's build folders
   first; a failed incremental build is retried once from clean before the PR is blamed. Compile jobs are capped by
   free RAM (gbPerAction).
4. Runs the branch's own art steps (update.py --no-pull --no-build; the stamps make it run only what changed), then
   the smoke tests each PR asked for plus those tools/pcqueue/smoke_map.json ties to its changed files.
5. In a batch of several PRs, a failure is not blamed on everyone: the PRs it may belong to go back to run alone.
6. A PR that passed with --merge gets a side-lane job that waits for GitHub's checks, merges it into main and queues
   one game update (an update already waiting is reused).

Writes <queue>/results/<job id>.json for each PR; the runner turns those into done/<job id>.json.
Also: --warm-main <id> (nightly: warm copy = game folder, build, full smoke set) and --merge-when-green <id>.

Night pause (runner v18): the parts are setup (reset + merge), compile, art steps (update.py pauses between steps) and
each smoke test. From 22:45 no new part starts: the test exits pcqueue.PAUSE_EXIT and the queue resumes it at 09:00 from
the next part, on the same warm copy (its imports kept: the reset is skipped while the copy is still held by it).
"""
import argparse
import fnmatch
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pcqueue  # noqa: E402

PR_LINE_HOME = Path(r"C:\Dev\Rim3D-backlog")  # the PR test line (tools/prline)


# Windows: never pop a console window for any child process (UnrealEditor-Cmd, UBT, Blender, git, powershell...).
if sys.platform == "win32" and not getattr(subprocess.Popen, "_rim3d_nowin", False):
    _popenInit = subprocess.Popen.__init__

    def _popenNoWindow(self, *a, **kw):
        kw["creationflags"] = kw.get("creationflags", 0) | 0x08000000  # CREATE_NO_WINDOW
        _popenInit(self, *a, **kw)

    subprocess.Popen.__init__ = _popenNoWindow
    subprocess.Popen._rim3d_nowin = True

IS_WIN = os.name == "nt"
WARM_DEFAULTS = {
    "dir": r"C:\Dev\Rim3D-warm",
    "game": r"C:\Dev\Rim3D",
    "merge": r"C:\Dev\Rim3D-merge",  # plain git clone for merging (never built, no Content)
    "engine": r"C:\Program Files\Epic Games\UE_5.8",
    "remote": "https://github.com/Sneed-code/Rim3D.git",
    "repo": "Sneed-code/Rim3D",
    "gbPerAction": 6.0,  # RAM one compile job may take (cl.exe reached 8-9 GB on the old big unity files)
    "reserveGb": 4.0,  # kept free for Windows and whatever sneed runs
    "maxActions": 12,
    "mirror": ["game/Content", "assets/raw"],
    "ciWaitMin": 120,
}
SOURCE_TREES = ["game/Source", "game/Plugins/ColonySim/Source"]
SOURCE_FILES = ["game/Rim3D.uproject", "game/Plugins/ColonySim/ColonySim.uplugin"]
RULE_PATTERNS = ["*.Build.cs", "*.Target.cs", "*.uproject", "*.uplugin"]
LIVE_BUILD_LOG = "build.log"


def say(msg):
    print(time.strftime("%H:%M:%S") + " " + msg, flush=True)


# ---------------------------------------------------------------- pure helpers (tested in tools/tests)

def ptActions(free_gb, gb_per_action=6.0, reserve_gb=4.0, max_actions=12):
    """Compile jobs that fit in the free RAM: (free - reserve) / per job, at least 1."""
    return max(1, min(int(max_actions), int((free_gb - reserve_gb) // max(0.5, gb_per_action))))


def ptSmokeMap(path):
    """The tested tree's smoke_map.json (so a PR can add rules), else the one next to this script, plus every
    smoke_map.d/*.json beside it (name order): their "rules" are added after the main file's and their "full" names
    joined, so a PR adds its own small file instead of editing the shared one. A file that doesn't read is skipped."""
    for p in (Path(path), Path(__file__).resolve().parent / "smoke_map.json"):
        try:
            m = json.loads(p.read_text(encoding="utf-8-sig"))
        except (OSError, ValueError):
            continue
        return ptSmokeMapExtras(m, p.parent / "smoke_map.d")
    return {}


def ptSmokeMapExtras(m, folder):
    """m with the rules and full names of folder/*.json added (see ptSmokeMap)."""
    try:
        files = sorted(Path(folder).glob("*.json"))
    except OSError:
        files = []
    if not files:
        return m
    m = dict(m)
    m["rules"] = list(m.get("rules", []))
    m["full"] = list(m.get("full", []))
    for f in files:
        try:
            x = json.loads(f.read_text(encoding="utf-8-sig"))
        except (OSError, ValueError):
            continue
        if not isinstance(x, dict):
            continue
        m["rules"] += [r for r in x.get("rules", []) if isinstance(r, dict)]
        m["full"] += [t for t in x.get("full", []) if t not in m["full"]]
    return m


def ptSmokesFor(changed, smoke_map):
    """Smoke tests tied to changed files by smoke_map.json rules (fnmatch globs on repo paths), in rule order."""
    out = []
    for rule in smoke_map.get("rules", []):
        if any(fnmatch.fnmatch(f, g) for f in changed for g in rule.get("paths", [])):
            for t in rule.get("smokes", []):
                if t not in out:
                    out.append(t)
    return out


def ptSmokeName(spec):
    return spec.split()[0] if spec.split() else spec


def ptTouchesCode(changed):
    return any(f.startswith(t + "/") for f in changed for t in SOURCE_TREES) or any(f in SOURCE_FILES for f in changed) \
        or any(fnmatch.fnmatch(f, p) for f in changed for p in RULE_PATTERNS)


def ptCiState(check_runs):
    """'red' if a finished check failed, 'green' if all finished fine, 'pending' otherwise (or none yet).
    A check cancelled by a newer push doesn't count: that push is a newer commit."""
    runs = check_runs or []
    bad = [r for r in runs if r.get("status") == "completed"
           and r.get("conclusion") in ("failure", "timed_out", "action_required", "startup_failure")]
    if bad:
        return "red"
    if runs and all(r.get("status") == "completed" for r in runs):
        return "green"
    return "pending"


def ptBlame(jobs, failed_smokes, job_smokes):
    """Which PRs a failed smoke may belong to: those that asked for it or whose files map to it; nobody -> all."""
    hit = [j for j in jobs if set(failed_smokes) & set(job_smokes.get(j, []))]
    return hit or list(jobs)


GATE_MAX_FILES = 40  # files the gate compiles alone per PR (changed ones first, then direct includers of changed headers)
ERROR_FILE = re.compile(r"^\s*(?:\d+>)?([A-Za-z]:[\\/][^()]+|/[^()]+|[^:()\s][^():]*)\((\d+)(?:,\d+)?\)\s*:\s*(?:fatal )?error\b",
                        re.I)


def ptGateFiles(changed, includers, cap=GATE_MAX_FILES):
    """What the gate compiles alone for one PR: its changed .cpp/.h files under the source trees, then the .cpp files
    that directly include a header it changed (includers: header path -> [cpp paths]), at most cap in all."""
    mine = [f for f in changed if f.endswith((".cpp", ".h")) and any(f.startswith(t + "/") for t in SOURCE_TREES)]
    out = [f for f in mine if f.endswith(".cpp")] + [f for f in mine if f.endswith(".h")]
    for h in [f for f in mine if f.endswith(".h")]:
        for c in sorted(includers.get(h, [])):
            if c not in out:
                out.append(c)
    return out[:cap]


def ptErrorFiles(lines, root=None):
    """Repo paths (forward slashes) of the files a build log reports errors in."""
    got = []
    base = str(root).replace("\\", "/").rstrip("/") + "/" if root else None
    for line in lines:
        m = ERROR_FILE.match(line)
        if not m:
            continue
        f = m.group(1).strip().replace("\\", "/")
        if base and f.lower().startswith(base.lower()):
            f = f[len(base):]
        if f not in got:
            got.append(f)
    return got


def ptBuildBlame(ids, own, bad_files):
    """PRs whose changed files are among those the build log reports errors in; [] when nobody's are (or no
    error file was found)."""
    bad = set(bad_files)
    return [i for i in ids if bad & set(own.get(i, []))]


# ---------------------------------------------------------------- PC side

def run(cmd, cwd=None, check=False, quiet=False, **kw):
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, errors="replace", **kw)
    if not quiet and (r.returncode != 0 or r.stdout.strip()):
        out = (r.stdout + r.stderr).strip()
        if out:
            print("\n".join(out.splitlines()[-30:]), flush=True)
    if check and r.returncode != 0:
        raise RuntimeError(f"{' '.join(map(str, cmd))} failed ({r.returncode})")
    return r


def git(w, *args, check=True, quiet=True):
    return run(["git", "-C", str(w)] + list(args), check=check, quiet=quiet)


def gitOut(w, *args):
    return git(w, *args).stdout.strip()


def freeRamGb():
    if IS_WIN:
        import ctypes

        class MS(ctypes.Structure):
            _fields_ = [("dwLength", ctypes.c_ulong), ("dwMemoryLoad", ctypes.c_ulong),
                        ("ullTotalPhys", ctypes.c_ulonglong), ("ullAvailPhys", ctypes.c_ulonglong),
                        ("ullTotalPageFile", ctypes.c_ulonglong), ("ullAvailPageFile", ctypes.c_ulonglong),
                        ("ullTotalVirtual", ctypes.c_ulonglong), ("ullAvailVirtual", ctypes.c_ulonglong),
                        ("ullAvailExtendedVirtual", ctypes.c_ulonglong)]
        m = MS()
        m.dwLength = ctypes.sizeof(MS)
        ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m))
        return m.ullAvailPhys / 2 ** 30
    try:
        for line in open("/proc/meminfo"):
            if line.startswith("MemAvailable:"):
                return int(line.split()[1]) / 2 ** 20
    except OSError:
        pass
    return 16.0


def isLink(path):
    """True for a symlink or a Windows junction (a reparse point): never delete or mirror through one."""
    p = Path(path)
    try:
        if p.is_symlink():
            return True
        st = os.lstat(p)
    except OSError:
        return False
    return bool(getattr(st, "st_file_attributes", 0) & 0x400)


def removeTree(path, inside):
    """Deletes a build folder inside the warm copy, refusing junctions anywhere on the way or inside."""
    path, inside = Path(path).resolve(), Path(inside).resolve()
    if inside not in path.parents or not path.exists():
        return
    for parent in [path] + list(path.parents):
        if parent == inside.parent:
            break
        if isLink(parent):
            raise RuntimeError(f"refusing to delete {path}: {parent} is a junction")
    for root, dirs, files in os.walk(path):
        for d in dirs:
            if isLink(Path(root) / d):
                raise RuntimeError(f"refusing to delete {path}: {Path(root) / d} is a junction")
    shutil.rmtree(path)


def mirror(src, dst):
    """robocopy /MIR into the warm copy; /XJ never follows junctions. Exit codes under 8 are success."""
    src, dst = Path(src), Path(dst)
    if not src.exists():
        return True
    if isLink(dst):
        raise RuntimeError(f"{dst} is a junction; the warm copy must hold real folders (refusing to mirror)")
    if not IS_WIN:
        return True
    # Tried 3 times: a file another program is writing at that moment fails one pass (2026-12-16: the first batch ever
    # stopped on it; the same mirror by hand a minute later passed). Errors are printed from robocopy's own log.
    log = Path(tempfile.gettempdir()) / "prtest_mirror.log"
    for attempt in range(3):
        r = subprocess.run(["robocopy", str(src), str(dst), "/MIR", "/XJ", "/MT:8", "/R:2", "/W:5", "/NFL", "/NDL",
                            "/NJH", "/NP", "/XD", "Intermediate", f"/LOG:{log}"], capture_output=True, text=True,
                           errors="replace")
        if r.returncode < 8:
            return True
        try:
            errors = [ln.strip() for ln in log.read_text(encoding="utf-8", errors="replace").splitlines()
                      if "ERROR" in ln][-10:]
        except OSError:
            errors = []
        say(f"mirroring {src.name} failed (robocopy {r.returncode}, try {attempt + 1} of 3): "
            + (" | ".join(errors) or "no error lines"))
        time.sleep(30)
    return False


_GH_TOKEN = []


def ghToken(cfg=None):
    """The GitHub token git already stores (git credential fill, never interactive, no window); None if there is none.
    Authenticated calls get 5000 an hour instead of 60, and may comment on a PR."""
    if not _GH_TOKEN:
        tok = os.environ.get("GITHUB_TOKEN")
        if not tok:
            env = dict(os.environ, GIT_TERMINAL_PROMPT="0", GCM_INTERACTIVE="never")
            try:
                out = subprocess.run(["git", "credential", "fill"], input="protocol=https\nhost=github.com\n\n",
                                     capture_output=True, text=True, timeout=30, env=env,
                                     creationflags=0x08000000 if os.name == "nt" else 0).stdout
                tok = dict(ln.split("=", 1) for ln in out.splitlines() if "=" in ln).get("password")
            except (OSError, subprocess.SubprocessError):
                tok = None
        _GH_TOKEN.append(tok)
    return _GH_TOKEN[0]


def ghHeaders():
    tok = ghToken()
    return {"User-Agent": "rim3d-pcqueue", "Accept": "application/vnd.github+json",
            **({"Authorization": "token " + tok} if tok else {})}


def ghJson(url, cfg):
    req = urllib.request.Request(url, headers=ghHeaders())
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.loads(r.read().decode("utf-8"))


def ghPost(url, cfg, body):
    req = urllib.request.Request(url, data=json.dumps(body).encode(), method="POST", headers=ghHeaders())
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.loads(r.read() or b"null")


def ciState(sha, cfg):
    try:
        data = ghJson(f"https://api.github.com/repos/{cfg['repo']}/commits/{sha}/check-runs?per_page=100", cfg)
    except Exception as e:  # noqa: BLE001 - offline GitHub never blocks a test
        say(f"GitHub checks not readable ({e}); testing anyway")
        return "unknown"
    return ptCiState(data.get("check_runs"))


class Warm:
    def __init__(self, queue, cfg):
        self.queue = Path(queue)
        self.cfg = cfg
        self.w = Path(cfg["dir"])
        self.game = Path(cfg["game"])
        self.state_path = self.w / "game" / "Saved" / "Warm" / "state.json"
        self.out = self.queue / "results"

    # -- the copy itself

    def ensure(self):
        if not (self.w / ".git").exists():
            say(f"making the warm copy {self.w} (once)")
            run(["git", "clone", "--quiet", str(self.game), str(self.w)], check=True)
            git(self.w, "remote", "set-url", "origin", self.cfg["remote"])
        for rel in self.cfg["mirror"] + ["game/Plugins"]:
            if isLink(self.w / rel):
                raise RuntimeError(f"{self.w / rel} is a junction; refusing to use the warm copy")

    def state(self):
        return pcqueue.pcqRead(self.state_path) or {}

    def saveState(self, st):
        self.state_path.parent.mkdir(parents=True, exist_ok=True)
        pcqueue.pcqWrite(self.state_path, st)

    def clean(self):
        """No leftovers: abort merges, tracked files back to HEAD, untracked (non-ignored) files removed."""
        git(self.w, "merge", "--abort", check=False)
        git(self.w, "reset", "--quiet", "--hard")
        git(self.w, "clean", "-ffdq")

    def reset(self, base, from_origin=False):
        """The warm copy = base (a commit of the game folder, or with from_origin one of GitHub's main) on the game
        folder's Content, raw assets and plugins."""
        st = self.state()
        if st.get("heldBy"):
            st["heldBy"] = None
            self.saveState(st)
        self.clean()
        say("mirroring Content, raw assets and plugins from the game folder")
        for rel in self.cfg["mirror"]:
            if not mirror(self.game / rel, self.w / rel):
                raise RuntimeError(f"mirroring {rel} failed")
        plugins = self.game / "game" / "Plugins"
        tracked = {p.split("/")[2] for p in gitOut(self.w, "ls-files", "game/Plugins").splitlines() if p.count("/") > 2}
        for d in sorted(plugins.iterdir()) if plugins.exists() else []:
            if d.is_dir() and d.name not in tracked and not isLink(d):
                mirror(d, self.w / "game" / "Plugins" / d.name)
        self.mirrorBlenderOutputs()
        stamps = self.game / "game" / "Saved" / "ArtSteps" / "stamps.json"
        if stamps.exists():
            dst = self.w / "game" / "Saved" / "ArtSteps" / "stamps.json"
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(stamps, dst)
        if from_origin:
            git(self.w, "fetch", "--quiet", "origin", "main")
        else:
            git(self.w, "fetch", "--quiet", str(self.game), base)
        git(self.w, "checkout", "--quiet", "--force", "-B", "warm", base)
        self.clean()

    def hold(self, job_key, base):
        """The warm copy is set up for this job (a paused job finds it as it left it, imports and all)."""
        st = self.state()
        st.update(heldBy=job_key, heldBase=base)
        self.saveState(st)

    def heldBy(self, job_key, base):
        st = self.state()
        return st.get("heldBy") == job_key and st.get("heldBase") == base and gitOut(self.w, "rev-parse", "HEAD") == base

    def mirrorBlenderOutputs(self):
        """Blender steps' outputs (game/Saved/Grooms, MakeHuman bodies...) from the game folder: the copied stamps call
        those steps done, so a later step that reads them (hair-grooms) must find them here too (12-17: three PR tests
        failed on 'no Hair_S_*.abc')."""
        try:
            steps = json.loads((self.game / "tools" / "art_steps.json").read_text(encoding="utf-8")).get("steps", [])
        except (OSError, ValueError):
            return
        done = set()
        for st in steps:
            if "blender" not in st.get("needs", []) and not any("blender" in c for c in st.get("run", [])):
                continue
            for rel in st.get("makes", []) + st.get("cacheDirs", []):
                rel = rel.replace("\\", "/").rstrip("/")
                if rel in done or rel.startswith("game/Content") or any(rel.startswith(m) for m in self.cfg["mirror"]):
                    continue
                done.add(rel)
                src, dst = self.game / rel, self.w / rel
                if src.is_dir() and not isLink(src):
                    if not mirror(src, dst):
                        say(f"mirroring {rel} failed: steps that read it may fail")
                elif src.is_file():
                    dst.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(src, dst)

    def fetchBranch(self, branch):
        git(self.w, "fetch", "--quiet", "origin", branch)
        return gitOut(self.w, "rev-parse", "FETCH_HEAD")

    def changed(self, base, sha=None):
        """Files a branch changed since it left base (base...sha), or the index against base (sha None)."""
        args = ["diff", "--name-only", f"{base}...{sha}"] if sha else ["diff", "--name-only", "--cached", base]
        return [l for l in gitOut(self.w, *args).splitlines() if l]

    def keys(self):
        """What the binaries depend on: the code trees (srcKey) and the build rules (rulesKey), from the index."""
        tree = gitOut(self.w, "write-tree")
        parts = []
        for t in SOURCE_TREES + SOURCE_FILES:
            r = git(self.w, "rev-parse", f"{tree}:{t}", check=False)
            parts.append(r.stdout.strip())
        rules = gitOut(self.w, "ls-files", "-s", "--", *RULE_PATTERNS)
        return hashlib.sha1("|".join(parts).encode()).hexdigest(), hashlib.sha1(rules.encode()).hexdigest()

    # -- building

    def cleanProject(self):
        say("cleaning the project's build folders (build rules changed, or an incremental build failed)")
        for rel in ["game/Intermediate/Build", "game/Binaries", "game/Plugins/ColonySim/Intermediate",
                    "game/Plugins/ColonySim/Binaries"]:
            removeTree(self.w / rel, self.w)

    def compile(self, log):
        engine = Path(os.environ.get("UE_ROOT", self.cfg["engine"]))
        n = ptActions(freeRamGb(), float(self.cfg["gbPerAction"]), float(self.cfg["reserveGb"]), self.cfg["maxActions"])
        say(f"compiling ({n} jobs for {freeRamGb():.0f} GB free RAM); log {log}")
        cmd = [str(engine / "Engine" / "Build" / "BatchFiles" / "Build.bat"), "Rim3DEditor", "Win64", "Development",
               f"-Project={self.w / 'game' / 'Rim3D.uproject'}", "-WaitMutex", f"-MaxParallelActions={n}"]
        with open(log, "w", encoding="utf-8", errors="replace") as f:
            code = subprocess.run(cmd, cwd=str(self.w), stdout=f, stderr=subprocess.STDOUT).returncode
        return code == 0

    def compileFiles(self, files, log):
        """Compiles the given repo files one by one, outside unity blobs (UBT -SingleFile, compile only: no link, the
        warm binaries and makefile stay as they were). Proves each file compiles on its own, whatever unity blob a later
        build puts it in."""
        engine = Path(os.environ.get("UE_ROOT", self.cfg["engine"]))
        n = ptActions(freeRamGb(), float(self.cfg["gbPerAction"]), float(self.cfg["reserveGb"]), self.cfg["maxActions"])
        say(f"compiling {len(files)} file(s) alone ({n} jobs); log {log}")
        cmd = [str(engine / "Engine" / "Build" / "BatchFiles" / "Build.bat"), "Rim3DEditor", "Win64", "Development",
               f"-Project={self.w / 'game' / 'Rim3D.uproject'}", "-WaitMutex", f"-MaxParallelActions={n}"]
        cmd += [f"-SingleFile={self.w / f}" for f in files]
        with open(log, "w", encoding="utf-8", errors="replace") as f:
            code = subprocess.run(cmd, cwd=str(self.w), stdout=f, stderr=subprocess.STDOUT).returncode
        return code == 0

    def includers(self):
        """Header (repo path) -> .cpp files of the source trees that include it directly (by file name)."""
        by_name = {}
        for t in SOURCE_TREES:
            for h in (self.w / t).rglob("*.h"):
                by_name.setdefault(h.name, []).append(h.relative_to(self.w).as_posix())
        out = {}
        for t in SOURCE_TREES:
            for c in (self.w / t).rglob("*.cpp"):
                try:
                    text = c.read_text(encoding="utf-8", errors="replace")
                except OSError:
                    continue
                for inc in re.findall(r'^\s*#\s*include\s*"([^"]+)"', text, re.M):
                    for h in by_name.get(inc.split("/")[-1], []):
                        out.setdefault(h, []).append(c.relative_to(self.w).as_posix())
        return out

    def gate(self, base, sha, tag):
        """Before a PR joins a batch: on base, merge it alone and compile the files it changed (and direct includers
        of its changed headers) each on its own. Returns (verdict, log, note): verdict "ok", "fail" or "conflict".
        Errors only in files the PR didn't touch are checked on base too: if they fail there as well, they are
        main's problem, not the PR's (the gate passes and says so)."""
        self.clean()
        r = git(self.w, "-c", "user.name=Rim3D PC", "-c", "user.email=noreply@example.com", "merge", "--no-ff",
                "--no-edit", "--quiet", sha, check=False)
        if r.returncode != 0:
            git(self.w, "merge", "--abort", check=False)
            self.clean()
            return "conflict", None, "the branch conflicts with main"
        changed = self.changed(base, sha)
        git(self.w, "reset", "--quiet", "--soft", base)
        files = ptGateFiles(changed, self.includers())
        if not files:
            self.clean()
            return "ok", None, "no C++ files to check"
        log = self.out / f"{tag}-gate.log"
        ok = self.compileFiles(files, log)
        note = ""
        if not ok:
            bad = ptErrorFiles(Path(log).read_text(encoding="utf-8", errors="replace").splitlines(), self.w)
            theirs = [f for f in bad if f in changed]
            foreign = [f for f in bad if f not in changed and f.endswith(".cpp")]
            if bad and not theirs and foreign:
                self.clean()
                blog = self.out / f"{tag}-gate-base.log"
                say(f"errors only in files the PR didn't change ({', '.join(foreign)}): checking them on main")
                if not self.compileFiles(foreign, blog):
                    ok = True
                    note = "main's own files fail to compile alone: " + ", ".join(foreign)
        self.clean()
        return ("ok" if ok else "fail"), log, note

    def build(self, tag):
        """True when the binaries match the index (built now, or already). Retries once from clean."""
        src, rules = self.keys()
        st = self.state()
        if st.get("srcKey") == src and (self.w / "game" / "Binaries").exists():
            say("no code differs from the last warm build: not compiling")
            return True, None
        log = self.out / f"{tag}-build.log"
        cleaned = False
        if st.get("rulesKey") != rules:
            self.cleanProject()
            cleaned = True
        st["srcKey"] = None
        self.saveState(st)
        ok = self.compile(log)
        if not ok and not cleaned:
            self.cleanProject()
            ok = self.compile(log)
        if ok:
            st.update(srcKey=src, rulesKey=rules, built=pcqueue.pcqNow())
            self.saveState(st)
        return ok, log

    # -- art and smokes

    def art(self, tag):
        log = self.out / f"{tag}-art.log"
        say("art steps changed by the branch (update.py --no-pull --no-build)")
        for _ in range(16):  # update.py won't run while the game or an editor is open: wait up to 30 min
            with open(log, "w", encoding="utf-8", errors="replace") as f:
                code = subprocess.run([sys.executable, "tools/update.py", "--no-pull", "--no-build"],
                                      cwd=str(self.w), stdout=f, stderr=subprocess.STDOUT,
                                      env=dict(os.environ, PCQUEUE_PIECES="0")).returncode
            if code == pcqueue.PAUSE_EXIT:
                say("art steps paused for the night after the step they were on")
                raise Paused()
            if code == 0 or "close it first" not in log.read_text(encoding="utf-8", errors="replace"):
                break
            say("Unreal or the game is open; art steps wait 2 min")
            time.sleep(120)
        return code == 0, log

    def smoke(self, spec, tag):
        words = spec.split()
        name = words[0]
        log = self.out / f"{tag}-smoke-{name}.log"
        cmd = ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(self.w / "tools" / "smoke.ps1"),
               "-Test", name, "-NoBuild", "-Force"] + words[1:]
        say(f"smoke {spec}")
        with open(log, "w", encoding="utf-8", errors="replace") as f:
            code = subprocess.run(cmd, cwd=str(self.w), stdout=f, stderr=subprocess.STDOUT).returncode
        res = self.w / "game" / "Saved" / "Smoke" / f"{name}.json"
        if res.exists():
            shutil.copy2(res, self.out / f"{tag}-smoke-{name}.json")
        say(f"smoke {name}: {'pass' if code == 0 else 'FAIL (exit %d)' % code}")
        return code == 0, log


class Paused(Exception):
    """Night pause between two parts (pcqueue.pcqPauseDue)."""


def checkpoint(pieces, name):
    """True when this part was done before a pause or a shutdown (skip it). A new part never starts in the night pause."""
    if pieces.has(name):
        say(f"part {name}: done before, skipped")
        return True
    if pcqueue.pcqPauseDue():
        raise Paused()
    return False


def resumeState(pieces, warm, job_key, shas):
    """The setup a paused test can go on from, or None (it starts over): same commits, warm copy still held by it."""
    st = pieces.get("setup")
    if not st:
        if pieces.part():
            pieces.reset()
        return None
    if st.get("shas") != shas or not warm.heldBy(job_key, st.get("base")):
        say("the paused test's commits or warm copy changed meanwhile: starting it over")
        pieces.reset()
        return None
    say(f"resuming after part {pieces.part()} on the warm copy as it was left")
    return st


def result(queue, job_id, status, **extra):
    pcqueue.pcqWrite(Path(queue) / "results" / f"{job_id}.json", dict(status=status, **extra))


def warmCfg(queue):
    cfg = dict(WARM_DEFAULTS)
    cfg.update(pcqueue.pcqSettings(queue).get("warm") or {})
    return cfg


def runBatch(queue, batch, ids):
    cfg = warmCfg(queue)
    jobs = {}
    for i in ids:
        j = pcqueue.pcqRead(Path(queue) / "running" / f"{i}.json")
        if j:
            jobs[i] = j
    solo = True  # one PR per run (runner v16): every failure is that PR's own
    warm = Warm(queue, cfg)
    warm.out.mkdir(parents=True, exist_ok=True)

    def fail(i, note, **extra):
        result(queue, i, "failed" if solo else "requeue", note=note, **extra)

    warm.ensure()
    pieces = pcqueue.PcqPieces(queue, batch)
    for i in ids:  # a paused attempt's result is not this attempt's
        if (pcqueue.pcqRead(Path(queue) / "results" / f"{i}.json") or {}).get("status") == "paused":
            (Path(queue) / "results" / f"{i}.json").unlink()
    base = (pieces.get("setup") or {}).get("base") or gitOut(cfg["game"], "rev-parse", "HEAD")
    say(f"batch {batch}: {len(jobs)} PR test(s) on the game folder's {base[:8]}")
    active = []
    for i, j in jobs.items():
        try:
            sha = warm.fetchBranch(j["branch"])
        except RuntimeError:
            result(queue, i, "failed", note=f"branch {j['branch']} not found on GitHub")
            continue
        j["sha"] = sha
        ci = ciState(sha, cfg)
        if ci == "red":
            result(queue, i, "ci-red", sha=sha, note="GitHub's checks already failed on this commit: fix CI first, "
                                                     "then queue the test again (no PC time used)")
            say(f"{j['branch']}: CI is red, skipped")
            continue
        active.append(i)
    if not active:
        return 0
    try:
        return runParts(queue, batch, cfg, warm, pieces, jobs, active, base, fail, solo)
    except Paused:
        part = pieces.part()
        say(f"night pause: paused after part {part}; resumes at {pcqueue.pcqNextResume(pcqueue.pcqSettings(queue))[11:16]}"
            f" from part {part + 1}")
        for i in ids:
            if not (Path(queue) / "results" / f"{i}.json").exists():
                result(queue, i, "paused", pausedAfter=part)
        return pcqueue.PAUSE_EXIT


def runParts(queue, batch, cfg, warm, pieces, jobs, active, base, fail, solo):
    shas = {i: jobs[i]["sha"] for i in active}
    st = resumeState(pieces, warm, batch, shas)
    if st:
        merged = [i for i in st.get("merged", []) if i in jobs]
        if not merged:
            return 0
        return runAfterSetup(queue, batch, cfg, warm, pieces, jobs, merged, base, fail, solo)
    if pcqueue.pcqPauseDue():
        raise Paused()
    warm.reset(base)
    merged = []
    for i in active:
        j = jobs[i]
        r = git(warm.w, "-c", "user.name=Rim3D PC", "-c", "user.email=noreply@example.com", "merge", "--no-ff",
                "--no-edit", "--quiet", j["sha"], check=False)
        if r.returncode != 0:
            git(warm.w, "merge", "--abort", check=False)
            note = "merge conflict with main (or with another PR in the batch)"
            if solo:
                note = "the branch conflicts with main: merge main into it, then queue the test again"
            fail(i, note, sha=j["sha"])
            continue
        merged.append(i)
    if not merged:
        return 0
    git(warm.w, "reset", "--quiet", "--soft", base)  # the PRs' changes become "modified" for adaptive unity
    warm.hold(batch, base)
    pieces.done("setup", {"base": base, "shas": shas, "merged": merged})
    return runAfterSetup(queue, batch, cfg, warm, pieces, jobs, merged, base, fail, solo)


def ueCheck(w):
    """tools/uecheck.py on the merged copy, before the compile: (ok, error lines). A PR's green CI can be older than
    main's newest checks or code (#649 went green on 12-15, before uecheck existed, and then failed C4458 on the PC),
    so the seconds-long check runs again here instead of finding it in a 30-minute compile. Never blocks a test when
    the checker can't run (no tree-sitter and pip can't install it)."""
    tool = Path(w) / "tools" / "uecheck.py"
    if not tool.exists():
        return True, []
    probe = [sys.executable, "-c", "import tree_sitter, tree_sitter_cpp"]
    if run(probe, quiet=True).returncode != 0:
        run([sys.executable, "-m", "pip", "install", "--user", "--quiet", "--disable-pip-version-check",
             "tree-sitter==0.25.2", "tree-sitter-cpp==0.23.4"], quiet=True)
        if run(probe, quiet=True).returncode != 0:
            say("uecheck skipped: its C++ parser (tree-sitter) could not be installed")
            return True, []
    r = run([sys.executable, str(tool)], cwd=str(w), quiet=True)
    lines = [ln for ln in r.stdout.splitlines() if ": error " in ln]
    if r.returncode != 0 and not lines:
        say("uecheck could not run: " + " ".join((r.stdout + r.stderr).split())[-200:])
        return True, []
    return r.returncode == 0, lines


def runAfterSetup(queue, batch, cfg, warm, pieces, jobs, merged, base, fail, solo):
    own = {i: warm.changed(base, jobs[i]["sha"]) for i in merged}
    combined = warm.changed(base)
    smoke_map = ptSmokeMap(warm.w / "tools" / "pcqueue" / "smoke_map.json")
    job_smokes = {}
    for i in merged:
        specs = list(jobs[i].get("smokes") or [])
        for t in ptSmokesFor(own[i], smoke_map) if jobs[i].get("mapSmokes", True) else []:
            if ptSmokeName(t) not in [ptSmokeName(s) for s in specs]:
                specs.append(t)
        job_smokes[i] = specs
    code_changed = ptTouchesCode(combined)
    say(f"{len(combined)} files changed; code {'changed' if code_changed else 'unchanged (no compile needed)'}")

    ok, blog = True, None
    if not checkpoint(pieces, "compile"):
        uok, ulines = ueCheck(warm.w) if code_changed else (True, [])
        if not uok:
            for i in merged:
                fail(i, f"uecheck found {len(ulines)} Windows build breaker(s) on the PR merged with main (no compile "
                        "run): fix them, run python3 tools/uecheck.py, push, then queue the test again",
                     sha=jobs[i]["sha"], errors=ulines[:25])
            return 1
        ok, blog = warm.build(batch)
        if ok:
            pieces.done("compile")
    if not ok:
        errs = errorLines(blog)
        guilty = [] if solo else ptBuildBlame(merged, own, ptErrorFiles(errorLines(blog, 200), warm.w))
        for i in merged:
            if solo or not guilty or len(guilty) == len(merged):
                fail(i, "compile failed" + ("" if solo else " in the batch: runs alone to find whose"),
                     sha=jobs[i]["sha"], buildLog=str(blog), errors=errs)
            elif i in guilty:
                fail(i, "compile failed in the batch in a file this PR changed: runs alone to check",
                     sha=jobs[i]["sha"], buildLog=str(blog), errors=errs)
            else:
                result(queue, i, "rebatch", sha=jobs[i]["sha"],
                       note="its batch failed to compile in another PR's files: back in the queue to batch again")
        return 1
    if any(jobs[i].get("art", True) is not False for i in merged) and not checkpoint(pieces, "art"):
        aok, alog = warm.art(batch)
        if aok:
            pieces.done("art")
        if not aok:
            for i in merged:
                fail(i, "an art step failed" + ("" if solo else " in the batch: runs alone to find whose"),
                     sha=jobs[i]["sha"], artLog=str(alog))
            return 1
    specs = []
    for i in merged:
        for s in job_smokes[i]:
            if s not in specs:
                specs.append(s)
    outcome = {}
    for spec in specs:
        part = "smoke:" + ptSmokeName(spec)
        if checkpoint(pieces, part):
            outcome[ptSmokeName(spec)] = tuple(pieces.get(part) or (False, ""))
            continue
        good, slog = warm.smoke(spec, batch)
        outcome[ptSmokeName(spec)] = (good, slog)
        pieces.done(part, [good, str(slog)])
    failed = [n for n, (good, _) in outcome.items() if not good]
    names = {i: [ptSmokeName(s) for s in job_smokes[i]] for i in merged}
    blamed = set(ptBlame(merged, failed, names)) if failed else set()
    for i in merged:
        mine = {n: ("pass" if outcome[n][0] else "fail") for n in names[i]}
        logs = {n: str(outcome[n][1]) for n in names[i]}
        if i in blamed:
            if solo:
                note = "smoke failed: " + ", ".join(failed)
            else:
                note = "smoke failed in the batch (" + ", ".join(failed) + "): runs alone to check"
            fail(i, note, sha=jobs[i]["sha"], smokes=mine, smokeLogs=logs)
            continue
        passed = "passed" + (" with " + ", ".join(names[i]) if names[i] else " (compile only)")
        if jobs[i].get("merge"):
            # Same job, straight away (sneed 2026-12-17): merge, check GitHub shows it merged, queue the game update.
            # The test only counts as ok once the PR is merged; otherwise it fails loudly here, now.
            ok, why = mergePr(queue, cfg, dict(jobs[i], id=i), wait_min=cfg.get("mergeWaitMin", 45))
            if not ok:
                result(queue, i, "failed", sha=jobs[i]["sha"], smokes=mine, smokeLogs=logs, note=f"{passed}; {why}")
                continue
            passed += f"; {why}; game update queued as {queueUpdate(queue, cfg, jobs[i].get('thread'))}"
        result(queue, i, "ok", sha=jobs[i]["sha"], smokes=mine, smokeLogs=logs, merged=bool(jobs[i].get("merge")),
               note=passed)
    return 0


def gateCache(queue):
    return Path(queue) / "results" / "gates.json"


def gateAll(queue, warm, base, jobs, active, batch):
    """Runs the gate for each PR of a batch (skipping a commit that already passed it) and returns those that passed.
    A PR that fails it fails for good (it doesn't compile on main by itself) and never enters the batch."""
    path = gateCache(queue)
    cache = pcqueue.pcqRead(path) or {}
    passed = []
    for i in active:
        j = jobs[i]
        if (cache.get(j["sha"]) or {}).get("ok"):
            say(f"{j['branch']}: gate passed before for {j['sha'][:8]}")
            passed.append(i)
            continue
        say(f"gate {j['branch']} ({j['sha'][:8]}): its own changes compiled alone on main")
        verdict, log, note = warm.gate(base, j["sha"], f"{batch}-{i}")
        if verdict == "conflict":
            result(queue, i, "failed", sha=j["sha"], note="the branch conflicts with main: merge main into it, then "
                                                          "queue the test again")
            continue
        if verdict == "fail":
            result(queue, i, "failed", sha=j["sha"], gateLog=str(log), errors=errorLines(log),
                   note="compile failed (checked alone on main before batching; fix it, run tools/uecheck.py, "
                        "queue the test again)")
            say(f"{j['branch']}: gate FAILED")
            continue
        if note:
            say(f"{j['branch']}: gate passed ({note})")
            pcqueue.pcqProblem(queue, i, f"gate: {note} (main needs a fix; the PR was let through)")
        cache[j["sha"]] = {"ok": True, "base": base, "at": pcqueue.pcqNow(), "note": note}
        passed.append(i)
    keep = dict(sorted(cache.items(), key=lambda kv: kv[1].get("at", ""))[-300:])
    pcqueue.pcqWrite(path, keep)
    return passed


def errorLines(log, n=25):
    try:
        lines = Path(log).read_text(encoding="utf-8", errors="replace").splitlines()
    except (OSError, TypeError):
        return []
    hits = [l for l in lines if re.search(r"\berror\b|: fatal|LNK\d{4}", l, re.I)]
    return (hits or lines)[-n:]


def queueMerge(queue, job, light=False):
    """A side-lane job that waits for GitHub's checks, merges and queues the game update. light: a PR the queue let
    through without a PC test (docs and scripts only; GitHub may run no checks at all for it)."""
    here = Path(__file__).resolve()
    m = pcqueue.pcqMakeJob(queue, f"{job.get('tag') or 'pr'}-merge", [sys.executable, str(here), "--queue", str(queue),
                           "--merge-when-green", job["id"]], None, lane="side", heavy=False, timeoutMin=180,
                           tag=job.get("tag"), thread=job.get("thread"), branch=job["branch"], pr=job.get("pr"),
                           sha=job["sha"], require=job.get("require"), light=light or None)
    return m["id"]


def queueUpdate(queue, cfg, thread=None):
    """One game update from main; a pending one is reused (several merges, one update)."""
    for p in sorted((Path(queue) / "pending").glob("*.json")):
        j = pcqueue.pcqRead(p) or {}
        if j.get("kind") == "game-update":
            return j["id"]
    j = pcqueue.pcqMakeJob(queue, "update-main", ["python", r"tools\update.py"], cfg["game"], kind="game-update",
                           lane="build", timeoutMin=240, thread=thread)
    return j["id"]


def prLineBusy(home=None):
    """True while the PR test line has PRs to test and game updates are batched (one when the line is empty)."""
    home = Path(home or PR_LINE_HOME)
    if (pcqueue.pcqRead(home / "settings.json") or {}).get("updateAfterEachMerge") is True:
        return False
    try:
        todo = json.loads((home / "todo.json").read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return False
    # A failed PR waits on its thread's fix and doesn't hold back the update (line fix 2, 2026-12-19).
    return any(e.get("status") in ("todo", "running") for e in todo)


def mergePr(queue, cfg, j, wait_min=None):
    """Merges a tested PR: waits for GitHub's checks, merges into main, and checks that GitHub shows the PR merged.
    Returns (True, note) only when GitHub says merged; otherwise (False, why) and a loud line in problems.log plus a
    comment on the PR, so a passed PR never sits unmerged without anyone being told (sneed 2026-12-17)."""
    pr, sha, branch = j.get("pr"), j.get("sha"), j.get("branch")
    if not pr or not sha:
        return False, "no PR number or commit: nothing to merge"

    def notMerged(why):
        text = f"PASSED BUT NOT MERGED: PR {pr} ({branch}): {why}"
        say(text)
        pcqueue.pcqProblem(queue, j.get("id", "merge"), text)
        if j.get("light"):  # a side-lane merge job: no PR test result comments for it, so say it here
            pcqueue.pcqNotifyFailure(queue, dict(j, status="failed", note=text))
        return False, "passed, but NOT MERGED: " + why

    missing = [p for p in j.get("require") or [] if not Path(p).exists()]
    if missing:
        return notMerged("missing " + ", ".join(missing))
    began = time.time()
    end = began + float(wait_min if wait_min is not None else cfg["ciWaitMin"]) * 60
    while True:
        try:
            p = ghJson(f"https://api.github.com/repos/{cfg['repo']}/pulls/{pr}", cfg)
        except Exception as e:  # noqa: BLE001
            if time.time() > end:
                return notMerged(f"GitHub not reachable: {e}")
            say(f"GitHub not reachable ({e}); trying again in 2 min")
            time.sleep(120)
            continue
        if p.get("merged"):
            return True, f"PR {pr} merged"
        if p.get("state") != "open":
            return notMerged(f"the PR is {p.get('state')}")
        if p["head"]["sha"] != sha:
            return notMerged(f"the branch moved to {p['head']['sha'][:8]} after the test ({sha[:8]})")
        ci = ciState(sha, cfg)
        if ci == "pending" and j.get("light") and time.time() - began > 10 * 60 and noChecks(sha, cfg):
            say("no GitHub checks ran in 10 min (docs-only changes skip CI): merging")
            ci = "green"
        if ci == "red":
            return notMerged("GitHub's checks failed")
        if ci == "green":
            m = Path(cfg["merge"])
            if not (m / ".git").exists():
                run(["git", "clone", "--quiet", "--no-checkout", cfg["remote"], str(m)], check=True)
            git(m, "fetch", "--quiet", "origin", "main", branch)
            git(m, "checkout", "--quiet", "--force", "-B", "merge-pr", "origin/main")
            r = git(m, "-c", "user.name=Rim3D PC", "-c", "user.email=noreply@example.com", "merge", "--no-ff", "--quiet",
                    sha, "-m", f"Merge pull request #{pr} from Sneed-code/{branch}", check=False)
            if r.returncode != 0:
                git(m, "merge", "--abort", check=False)
                return notMerged("merge conflict with main: merge main into the branch")
            if git(m, "push", "--quiet", "origin", "merge-pr:main", check=False).returncode != 0:
                return notMerged("push to main refused")
            for _ in range(12):  # GitHub marks the PR merged a few seconds after the push
                time.sleep(10)
                try:
                    if ghJson(f"https://api.github.com/repos/{cfg['repo']}/pulls/{pr}", cfg).get("merged"):
                        say(f"merged PR {pr} into main (GitHub shows it merged)")
                        return True, f"PR {pr} merged"
                except Exception:  # noqa: BLE001
                    pass
            return notMerged("pushed to main, but GitHub does not show the PR merged after 2 min")
        if time.time() > end:
            return notMerged(f"GitHub's checks still running after {(time.time() - began) / 60:.0f} min")
        say(f"GitHub's checks still running on {sha[:8]}; next look in 2 min")  # a line now and then: the runner's
        time.sleep(120)  # stall watchdog sees a silent job with no CPU or disk work as stuck


def mergeWhenGreen(queue, job_id):
    """Side-lane merge job for a light PR (docs/scripts only, no PC test): same merge as after a PC test."""
    cfg = warmCfg(queue)
    # The job's own record: queueMerge names the PR test's id on the command line (the merge job's own id isn't known
    # yet then), so read this job's record by PCQUEUE_JOB first; the named id's record (running or done) is the
    # fallback. Before 12-17 only running/<test id> was read, which never exists: every merge job failed at once.
    j = {}
    for jid in (os.environ.get("PCQUEUE_JOB"), job_id):
        if not jid:
            continue
        for state in ("running", "done", "pending"):
            j = pcqueue.pcqRead(Path(queue) / state / f"{jid}.json") or {}
            if j.get("pr") and j.get("sha"):
                break
        if j.get("pr") and j.get("sha"):
            break
    ok, note = mergePr(queue, cfg, j)
    say(note)
    if not ok:
        return 1
    if prLineBusy():
        # sneed 2026-12-19: one update when the line is empty. An update for a docs/tools PR held up a PR test for over
        # 25 min; update.due makes the line run it once the last PR is merged.
        (PR_LINE_HOME / "update.due").write_text(str(j.get("pr")))
        say("no game update now: the PR test line runs one when it is empty")
        return 0
    say("game update queued as " + queueUpdate(queue, cfg, j.get("thread")))
    return 0


def noChecks(sha, cfg):
    try:
        return not ghJson(f"https://api.github.com/repos/{cfg['repo']}/commits/{sha}/check-runs?per_page=1",
                          cfg).get("check_runs")
    except Exception:  # noqa: BLE001
        return False


def updateAfterMerge(queue, pr, max_min=240):
    """Waits (printing a line every 2 min) until PR `pr` is merged on GitHub, then queues one game update. For a PR
    that merges by GitHub auto-merge instead of a PC test: queue it with --lane side --light."""
    cfg = warmCfg(queue)
    end = time.time() + max_min * 60
    while True:
        try:
            p = ghJson(f"https://api.github.com/repos/{cfg['repo']}/pulls/{pr}", cfg)
        except Exception as e:  # noqa: BLE001
            p = {}
            say(f"GitHub not reachable ({e}); trying again in 2 min")
        if p.get("merged"):
            say(f"PR {pr} is merged; game update queued as " + queueUpdate(queue, cfg, f"after PR {pr}"))
            return 0
        if p.get("state") == "closed":
            say(f"PR {pr} was closed without merging: no update")
            return 0
        if time.time() > end:
            say(f"PR {pr} not merged after {max_min} min: no update (it stays for sneed or a later fix)")
            return 1
        say(f"PR {pr} not merged yet; next look in 2 min")
        time.sleep(120)


def warmMain(queue, job_id):
    """Main built in the warm copy with the full smoke set (smoke_map.json "full"). Nightly: the game folder's commit.
    With a "sha" in the job (the queue's idle main check, or a bisect step): that commit of GitHub's main, with its art
    steps. The outcome goes in main-health.json; a failing main is bisected over the merges since the last good one."""
    cfg = warmCfg(queue)
    job = pcqueue.pcqRead(Path(queue) / "running" / f"{job_id}.json") or {}
    sha = job.get("sha")
    warm = Warm(queue, cfg)
    warm.out.mkdir(parents=True, exist_ok=True)
    warm.ensure()
    pieces = pcqueue.PcqPieces(queue, job_id)
    base = sha or (pieces.get("setup") or {}).get("base") or gitOut(cfg["game"], "rev-parse", "HEAD")
    say(f"main check of {base[:8]}" + (" (bisect step)" if job.get("bisect") else ""))
    try:
        return warmMainParts(queue, job_id, job, sha, warm, pieces, base)
    except Paused:
        say(f"night pause: paused after part {pieces.part()}; resumes at 09:00 from part {pieces.part() + 1}")
        return pcqueue.PAUSE_EXIT


def warmMainParts(queue, job_id, job, sha, warm, pieces, base):
    if not resumeState(pieces, warm, job_id, {"main": base}):
        if pcqueue.pcqPauseDue():
            raise Paused()
        warm.reset(base, from_origin=bool(sha))
        warm.hold(job_id, base)
        pieces.done("setup", {"base": base, "shas": {"main": base}})
    ok, log = True, None
    if not checkpoint(pieces, "compile"):
        ok, log = warm.build(job_id)
        if ok:
            pieces.done("compile")
    if not ok:
        note = f"main {base[:8]} does not compile in the warm copy (see {log})"
        result(queue, job_id, "failed", note=note, errors=errorLines(log))
        mainResult(queue, warm, job, base, False, note)
        return 1
    if sha and not checkpoint(pieces, "art"):
        aok, alog = warm.art(job_id)
        if aok:
            pieces.done("art")
        if not aok:
            note = f"an art step failed on main {base[:8]} (see {alog})"
            result(queue, job_id, "failed", note=note)
            mainResult(queue, warm, job, base, False, note)
            return 1
    full = ptSmokeMap(warm.w / "tools" / "pcqueue" / "smoke_map.json").get("full", [])
    outcome = {}
    for s in full:
        part = "smoke:" + ptSmokeName(s)
        if not checkpoint(pieces, part):
            pieces.done(part, "pass" if warm.smoke(s, job_id)[0] else "fail")
        outcome[ptSmokeName(s)] = pieces.get(part)
    bad = [n for n, v in outcome.items() if v != "pass"]
    note = f"main {base[:8]}: " + (", ".join(bad) + " failed" if bad else f"all {len(outcome)} smokes pass")
    result(queue, job_id, "failed" if bad else "ok", smokes=outcome, note=note)
    mainResult(queue, warm, job, base, not bad, note)
    return 1 if bad else 0


def isAncestor(w, a, b):
    return git(w, "merge-base", "--is-ancestor", a, b, check=False).returncode == 0


def mainResult(queue, warm, job, sha, ok, note):
    """Records a main check in main-health.json ("last": the newest main checked, "lastGood"), and bisects a failure:
    the merges between the last good main and the failing one are tested halfway each time until one is left."""
    path = Path(queue) / "main-health.json"
    h = pcqueue.pcqRead(path) or {}
    w = warm.w
    git(w, "fetch", "--quiet", "origin", "main", check=False)  # the commits named in the file, for the checks below
    jid = job.get("id", "main-check")
    if job.get("bisect"):
        b = h.get("bisect") or {}
        if not b:
            return
        b["good" if ok else "bad"] = sha
    else:
        last = (h.get("last") or {}).get("sha")
        if last and last != sha and isAncestor(w, sha, last):
            say(f"{sha[:8]} is older than the last main checked ({last[:8]}): main-health.json not changed")
            return
        was_bad = (h.get("last") or {}).get("ok") is False
        h["last"] = {"sha": sha, "ok": ok, "at": pcqueue.pcqNow(), "note": note, "job": jid}
        if ok:
            h["lastGood"] = sha
            h.pop("bisect", None)
            pcqueue.pcqWrite(path, h)
            if was_bad:  # the update refused the broken main: bring the game up to this good one
                say(f"main passes again; game update queued as {queueUpdate(queue, warmCfg(queue), 'main fixed')}")
            return
        pcqueue.pcqProblem(queue, jid, "MAIN FAILS: " + note + "; the game update refuses this main until it is fixed")
        good = h.get("lastGood")
        if not good or not isAncestor(w, good, sha):
            pcqueue.pcqWrite(path, h)
            return
        b = h["bisect"] = {"good": good, "bad": sha, "started": pcqueue.pcqNow()}
    commits = gitOut(w, "rev-list", "--first-parent", "--reverse", f"{b['good']}..{b['bad']}").split()
    nxt = pcqueue.pcqBisectNext(commits)
    if nxt is None:
        culprit = b["bad"]
        subject = gitOut(w, "log", "-1", "--format=%s", culprit)
        h["culprit"] = {"sha": culprit, "subject": subject, "at": pcqueue.pcqNow()}
        h.pop("bisect", None)
        pcqueue.pcqProblem(queue, jid, f"main broke at {culprit[:8]}: {subject}")
    else:
        j = pcqueue.pcqMakeJob(queue, "main-bisect", ["warm-main"], None, kind="warm-main", sha=nxt, bisect=True,
                               timeoutMin=job.get("timeoutMin") or 150, thread="bisect a failing main")
        say(f"bisect: {len(commits)} merges between good {b['good'][:8]} and bad {b['bad'][:8]}; next {nxt[:8]} "
            f"({j['id']})")
    pcqueue.pcqWrite(path, h)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--queue", required=True)
    ap.add_argument("--batch")
    ap.add_argument("--warm-main")
    ap.add_argument("--merge-when-green")
    ap.add_argument("--update-after-merge", type=int, help="PR number: wait for it to merge, then queue a game update")
    ap.add_argument("ids", nargs="*")
    a = ap.parse_args(argv)
    try:
        if a.update_after_merge:
            return updateAfterMerge(a.queue, a.update_after_merge)
        if a.merge_when_green:
            return mergeWhenGreen(a.queue, a.merge_when_green)
        if a.warm_main:
            return warmMain(a.queue, a.warm_main)
        return runBatch(a.queue, a.batch, a.ids)
    except RuntimeError as e:
        say(f"STOPPED: {e}")
        for i in a.ids:
            if not (Path(a.queue) / "results" / f"{i}.json").exists():
                result(a.queue, i, "failed", note=f"warm copy problem: {e}")
        return 2


if __name__ == "__main__":
    sys.exit(main())
