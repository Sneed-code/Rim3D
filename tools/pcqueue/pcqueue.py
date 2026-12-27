#!/usr/bin/env python3
"""PC job queue: Claude threads put jobs in a folder, one background runner on sneed's PC runs them: one build-lane
job at a time, plus up to sideSlots side-lane jobs (Neon/Codex/Astra, mostly waiting on the cloud) beside it; PR
tests run one PR at a time (test, merge, update, next).

The runner is started by a hidden Windows logon task (install.ps1), not by a Claude session, so a Remote Control
session that drops never stops a job, and the next job starts by itself. Waiting (for update.lock, for another
Unreal or Blender job, for the quiet hours to end) happens here, never in a Claude session polling on a timer.

    python pcqueue.py add --name update --cwd C:\\Dev\\Rim3D -- python tools\\update.py
    python C:/Dev/Rim3D-backlog/backlog.py add N melee   PR test (its own line, docs/setup/pcqueue.md)
    python pcqueue.py status                 runner alive? pending, running and the last finished jobs
    python pcqueue.py wait <id> [--max 9]    block until the job ends (or --max minutes), then print its result
    python pcqueue.py show <id>              result and log tail of one job
    python pcqueue.py cancel <id>            drop a pending job or stop a running one
    python pcqueue.py run [--once]           the runner itself (the logon task starts it)

The queue folder (default C:\\Dev\\Rim3D\\game\\Saved\\PcQueue, RIM3D_PCQUEUE or --dir overrides) holds pending/,
running/, done/, logs/, cancel/, runner.json (heartbeat) and an optional settings.json. A job is a JSON file; a
thread with only folder access can enqueue by writing one (write <id>.tmp, then rename to <id>.json). Plain Python
3 standard library, no Unreal code. docs/setup/pcqueue.md has the details.

Self-healing (2026-12-15, after one job held the queue for 9.5 hours): a watchdog kills a job whose log, CPU and disk
all stand still (stallMin) or that runs while the PC is out of RAM (ramStarveMin), retries it once later, and writes
the reason into done/<id>.json and problems.log; timeouts are capped per lane (maxTimeoutMin); processes a job leaves
behind are killed; a hung runner is replaced by the next task start; and the installed runner updates itself from
origin/main when it is idle (selftest first).
"""
import argparse
import ctypes
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from datetime import datetime, timedelta
from pathlib import Path

IS_WIN = os.name == "nt"


def pcqHideConsoles():
    """The runner and prtest.py run under pythonw, which has no console, so every console program they start (git,
    cmd, robocopy, Build.bat...) opened a window of its own: dozens of flashing git windows a minute on 2026-12-16.
    Every child now starts with CREATE_NO_WINDOW unless it asked for a console or none at all."""
    if not IS_WIN or getattr(subprocess.Popen, "pcqHidden", False):
        return
    base = subprocess.Popen

    class PcqHiddenPopen(base):
        pcqHidden = True

        def __init__(self, *args, **kw):
            flags = kw.get("creationflags") or 0
            if not flags & (0x00000010 | 0x00000008):  # CREATE_NEW_CONSOLE, DETACHED_PROCESS
                kw["creationflags"] = flags | 0x08000000  # CREATE_NO_WINDOW
            super().__init__(*args, **kw)

    subprocess.Popen = PcqHiddenPopen


pcqHideConsoles()
DEFAULT_DIR = r"C:\Dev\Rim3D\game\Saved\PcQueue" if IS_WIN else str(Path.home() / "pcqueue")
DEFAULTS = {
    "quietStart": "22:45",  # no new job (and no new piece of a running one) starts from 10:45 pm ...
    "quietEnd": "09:00",  # ... until PC hours begin (sneed's local time); a job with "anytime": true ignores this
    "lockFiles": [r"C:\Dev\Rim3D\game\Saved\ArtSteps\update.lock"],  # a heavy job waits while one is held
    "busyProcesses": ["UnrealEditor-Cmd.exe", "blender.exe", "UnrealBuildTool.exe"],  # ... or one of these runs
    "pollSeconds": 10,
    "keepDays": 14,
    "prtestTimeoutMin": 300,
    # Daily jobs the runner adds itself; one that hasn't started within windowMin is dropped ("expired").
    "daily": [{"name": "warm-main", "at": "21:30", "windowMin": 60,
               "job": {"kind": "warm-main", "timeoutMin": 110, "thread": "nightly warm build + full smokes"}}],
    # The shared warm test copy (tools/pcqueue/prtest.py, docs/setup/pcqueue.md "PR tests").
    "warm": {},
}
# The watchdog (Runner.watch): every watchSeconds it measures each running job's whole process tree. A job makes
# progress when its log grows, or its processes use at least progressCpuSec of CPU or progressIoKb of disk/network I/O
# per minute. No progress for stallMin minutes -> killed as "stalled". Less than ramLowGb of RAM available on the PC
# for ramStarveMin minutes while a build-lane job runs -> killed as "ram-starved" (a compile paging to disk can crawl for
# hours). Either one is retried once, retryDelayMin later (a RAM-starved one also waits, up to ramWaitMaxMin, for
# ramStartGb free). No job runs past maxTimeoutMin of its lane, whatever its own timeoutMin says.
DEFAULTS.update({
    "prtestTimeoutMin": 240,
    "watchSeconds": 60,
    "stallMin": {"build": 25, "side": 60},
    "defaultTimeoutMin": {"build": 150, "side": 240},
    "maxTimeoutMin": {"build": 240, "side": 360},
    # Side-lane jobs mostly wait on the cloud (a trickle of network I/O), so their bar is lower.
    "progressCpuSec": {"build": 1.0, "side": 0.2},
    "progressIoKb": {"build": 256, "side": 16},
    "ramLowGb": 1.5,
    "ramStarveMin": 15,
    "ramStartGb": 8,
    "ramWaitMaxMin": 60,
    "retryDelayMin": 15,
    "maxAttempts": 2,
    # Processes of these names that a job started and left running after it ended are killed ("*": any).
    "leftoverKill": ["UnrealEditor-Cmd.exe", "UnrealEditor.exe", "UnrealBuildTool.exe", "ShaderCompileWorker.exe",
                     "blender.exe", "cl.exe", "link.exe", "dotnet.exe", "Rim3D.exe", "Rim3D-Win64-Shipping.exe"],
    "staleRunnerMin": 15,  # a runner whose heartbeat is older than this is hung: the next task start replaces it
    "selfUpdate": True,  # the copy in installDir follows origin/main of selfUpdateRepo (selftest first; jobs adopted)
    "selfUpdateEveryMin": 10,
    "installDir": r"C:\Tools\PcQueue",
    "selfUpdateRepo": r"C:\Dev\Rim3D",
})
# Side lane slots (2026-12-15, sneed wants Astra busy): up to sideSlots side jobs run at once. The first always may
# start; each extra one only while the PC has sideExtraRamGb of RAM free (Astra/Neon jobs run Blender locally). Two
# side jobs of the same thread (same tag) still run one after the other unless the later one says "parallel": true.
DEFAULTS.update({"sideSlots": 3, "sideExtraRamGb": 6})
# Build lane order (2026-12-16: a backlog of the day before's one-off clone tests, 1-2.5 h each, held the lane all day
# and no PR merged): PR tests first (batched, they merge PRs), then game updates and the nightly warm build, then other
# jobs in queue order; a plain job queued more than staleHours ago goes behind the fresh ones. A PR test still waits
# for a fresh earlier job of its own thread (same tag).
DEFAULTS.update({"staleHours": 18})
# Merge watch (2026-12-16): PR tests waiting with none running for mergeStallMin minutes of PC hours (quiet hours not
# counted) -> problems.log and the status line say so. It never stops or touches a running job.
DEFAULTS.update({"mergeStallMin": 180})
# Speed-ups (sneed 2026-12-16, runner v8):
# - artSideLane: art jobs (Neon/agy, Codex, Astra, Blender-only) always run in the side lane, never the build lane, so PR
#   tests don't wait behind them. An art job that ends with update.py still runs there: update.py waits for the build
#   lane to be free and then holds update.lock, which keeps the build lane waiting until the update ends.
# - lightPrSkipTest: a PR test whose PR changes only docs, briefs, status notes and queue scripts (lightSkipGlobs) gets no
#   PC test: it passes at once and (with --merge) merges on green GitHub checks, then the normal game update. Set it to
#   false in settings.json to test every PR on the PC again.
# - idleMainBuild: when the build lane is idle and main has moved since its last check, main is built and smoke-tested in
#   the warm copy (kind warm-main with a sha). A failure goes in problems.log and main-health.json, is bisected over the
#   merges since the last good main, and update.py refuses to pull a main known to fail.
DEFAULTS.update({"artSideLane": True, "lightPrSkipTest": True, "idleMainBuild": False, "mainCheckEveryMin": 10,
                 "mainCheckTimeoutMin": 150,
                 "lightSkipGlobs": ["*.md", "docs/*", "tools/pcqueue/*", "tools/tests/test_pcqueue.py",
                                    "tools/tests/test_prtest.py"]})
# Light PR sweep (sneed 2026-12-17): every sweepEveryMin, open non-draft PRs of this repo that change only lightSkipGlobs
# get the usual side-lane merge job (green GitHub checks -> merge -> one game update) even if no thread queued a test, so
# a docs/scripts/briefs PR never sits unmerged. Each PR head is looked at once (sweep.json); at most sweepMaxPerPass
# branches are fetched per pass. Off with "autoSweepLight": false (also off when lightPrSkipTest is false).
# idleMainBuild is off since runner v16 (sneed 2026-12-17): an idle-time main build could hold the build lane for
# hours ahead of a PR test that arrived meanwhile. PR tests run one PR at a time; there are no batches.
DEFAULTS.update({"autoSweepLight": True, "sweepEveryMin": 30, "sweepMaxPerPass": 10})
# Hidden art consoles (sneed 2026-12-17, runner v11): Codex/Astra and Neon start blender.exe themselves, through their own
# sandboxes, so CREATE_NO_WINDOW on our side never reaches it and every Blender run popped a black console window. While
# the runner is up, a watcher hides (never closes) any console window owned by a process named in hideConsoles, a few
# times a second. Blender's own app window is not a console window and is never touched. [] turns it off.
DEFAULTS.update({"hideConsoles": ["blender.exe"], "hideConsolesEverySec": 0.25})
# Night pause (sneed 2026-12-18, runner v18): from quietStart (22:45) a running job finishes the piece it is on (one
# compile, one art step or model import, one smoke test; an Astra pass is a job of its own) and starts no new one. It
# exits PAUSE_EXIT, is marked "paused after part N" and goes back in the queue first in line; at quietEnd (09:00) it
# resumes from part N+1 (pieces/<id>.json says which parts are done). Pauses never comment on PRs or wake threads.
# Off switch: "nightPause": false (jobs then run to their end, as before; quietStart still stops new jobs).
# Startup repair (runner v18): git index.lock files no git process holds and update.lock files whose process is gone
# are removed; a game update that was cut off (its update.lock left behind) is queued again from main.
DEFAULTS.update({"nightPause": True,
                 "repairRepos": [r"C:\Dev\Rim3D", r"C:\Dev\Rim3D-warm", r"C:\Dev\Rim3D-merge"],
                 "repairLocks": [r"C:\Dev\Rim3D-warm\game\Saved\ArtSteps\update.lock"]})
# One-off test jobs (a thread's own clone + full build) are refused by `add`: PR tests go through `test`.
ONEOFF_TEST_NAME = re.compile(r"(^|[-_])(test|pctest|smoketest)\d*([-_]|$)", re.I)
ONEOFF_TEST_CMD = re.compile(r"pc_test|_test\.ps1|[\\/]test\.ps1", re.I)
RUNNER_VERSION = 24
RUNNER_FILES = ("pcqueue.py", "prtest.py", "smoke_map.json")
RETRY_STATUSES = ("stalled", "ram-starved")
STATES = ("pending", "running", "done", "logs", "cancel", "pieces")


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
        alive = pcqWinAlive(pid)
        if alive is not None:
            return alive
        try:
            out = subprocess.run(["tasklist", "/FI", f"PID eq {pid}", "/NH"], capture_output=True, text=True,
                                 creationflags=0x08000000, timeout=60).stdout
        except subprocess.TimeoutExpired:
            return True
        return str(pid) in out
    try:
        os.kill(pid, 0)
    except OSError:
        return False
    try:  # a zombie (ended, not yet reaped) is not alive
        with open(f"/proc/{pid}/stat", encoding="utf-8", errors="replace") as f:
            return f.read().rsplit(")", 1)[1].split()[0] != "Z"
    except (OSError, IndexError):
        return True


# ---------------------------------------------------------------- process trees, CPU, I/O, RAM (the watchdog)
# A snapshot is {pid: (parent pid, start stamp, cpu seconds, io bytes, image name)}. Windows: Toolhelp + GetProcessTimes +
# GetProcessIoCounters through ctypes (no PowerShell, fast); Linux: /proc (the tests). None when it can't be read.

if IS_WIN:
    from ctypes import wintypes as _wt

    class _PE32(ctypes.Structure):
        _fields_ = [("dwSize", _wt.DWORD), ("cntUsage", _wt.DWORD), ("th32ProcessID", _wt.DWORD),
                    ("th32DefaultHeapID", ctypes.c_size_t), ("th32ModuleID", _wt.DWORD), ("cntThreads", _wt.DWORD),
                    ("th32ParentProcessID", _wt.DWORD), ("pcPriClassBase", ctypes.c_long), ("dwFlags", _wt.DWORD),
                    ("szExeFile", ctypes.c_wchar * 260)]

    class _IOC(ctypes.Structure):
        _fields_ = [(n, ctypes.c_ulonglong) for n in ("ro", "wo", "oo", "rb", "wb", "ob")]

    class _MEMSTAT(ctypes.Structure):
        _fields_ = [("dwLength", _wt.DWORD), ("dwMemoryLoad", _wt.DWORD), ("ullTotalPhys", ctypes.c_ulonglong),
                    ("ullAvailPhys", ctypes.c_ulonglong), ("ullTotalPageFile", ctypes.c_ulonglong),
                    ("ullAvailPageFile", ctypes.c_ulonglong), ("ullTotalVirtual", ctypes.c_ulonglong),
                    ("ullAvailVirtual", ctypes.c_ulonglong), ("ullAvailExtendedVirtual", ctypes.c_ulonglong)]

    _k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    _k32.CreateToolhelp32Snapshot.restype = _wt.HANDLE
    _k32.CreateToolhelp32Snapshot.argtypes = [_wt.DWORD, _wt.DWORD]
    _k32.Process32FirstW.argtypes = [_wt.HANDLE, ctypes.POINTER(_PE32)]
    _k32.Process32NextW.argtypes = [_wt.HANDLE, ctypes.POINTER(_PE32)]
    _k32.OpenProcess.restype = _wt.HANDLE
    _k32.OpenProcess.argtypes = [_wt.DWORD, _wt.BOOL, _wt.DWORD]
    _k32.CloseHandle.argtypes = [_wt.HANDLE]
    _k32.GetProcessTimes.argtypes = [_wt.HANDLE] + [ctypes.POINTER(_wt.FILETIME)] * 4
    _k32.GetProcessIoCounters.argtypes = [_wt.HANDLE, ctypes.POINTER(_IOC)]
    _k32.GetExitCodeProcess.argtypes = [_wt.HANDLE, ctypes.POINTER(_wt.DWORD)]
    _k32.TerminateProcess.argtypes = [_wt.HANDLE, ctypes.c_uint]
    _k32.GlobalMemoryStatusEx.argtypes = [ctypes.POINTER(_MEMSTAT)]


def pcqWinAlive(pid):
    try:
        h = _k32.OpenProcess(0x1000, False, pid)  # PROCESS_QUERY_LIMITED_INFORMATION
        if not h:
            return ctypes.get_last_error() == 5  # access denied: it exists
        try:
            code = _wt.DWORD()
            if not _k32.GetExitCodeProcess(h, ctypes.byref(code)):
                return None
            return code.value == 259  # STILL_ACTIVE
        finally:
            _k32.CloseHandle(h)
    except Exception:  # noqa: BLE001
        return None


class PcqExitWatch:
    """The exit code of a process this runner did not start (runner v24, 2026-12-24). A runner that replaces another
    one takes over its running jobs by pid only, so it wrote "ended" for a game update that had worked, and the PR line
    counted that as a failure. Windows keeps a process's exit code readable for as long as somebody holds a handle to
    it, so the new runner opens one while the job still runs. Elsewhere (the tests): no code, code() stays None."""

    def __init__(self, pid):
        self.handle = None
        if IS_WIN and pid > 0:
            try:
                self.handle = _k32.OpenProcess(0x1000, False, pid) or None  # PROCESS_QUERY_LIMITED_INFORMATION
            except Exception:  # noqa: BLE001
                pass

    def code(self):
        """The exit code once the process has ended; None while it runs or when it can't be known."""
        if not self.handle:
            return None
        try:
            code = _wt.DWORD()
            if not _k32.GetExitCodeProcess(self.handle, ctypes.byref(code)) or code.value == 259:  # STILL_ACTIVE
                return None
            return code.value
        except Exception:  # noqa: BLE001
            return None

    def close(self):
        if self.handle:
            _k32.CloseHandle(self.handle)
            self.handle = None


def pcqHideMatch(title, exe, names):
    """True when a console window should be hidden: its owning process (exe path) or, if that can't be read, the program
    path that is a console's default title (conhost can own the window) ends in one of names (case-insensitive file names)."""
    want = {n.lower() for n in names or ()}
    if not want:
        return False
    if exe and exe.replace("\\", "/").rsplit("/", 1)[-1].lower() in want:
        return True
    t = (title or "").strip().strip('"').lower().replace("\\", "/")
    return any(t == n or t.endswith("/" + n) for n in want)


_pcqUser32 = None


def pcqHideConsolesNow(names):
    """Hides every visible console window owned by one of names. Returns how many it hid (Windows only, else 0)."""
    global _pcqUser32
    if not IS_WIN or not names:
        return 0
    if _pcqUser32 is None:
        u = ctypes.WinDLL("user32", use_last_error=True)
        u.WNDENUMPROC = ctypes.WINFUNCTYPE(_wt.BOOL, _wt.HWND, _wt.LPARAM)
        u.EnumWindows.argtypes = [u.WNDENUMPROC, _wt.LPARAM]
        u.GetClassNameW.argtypes = [_wt.HWND, _wt.LPWSTR, ctypes.c_int]
        u.GetWindowTextW.argtypes = [_wt.HWND, _wt.LPWSTR, ctypes.c_int]
        u.IsWindowVisible.argtypes = [_wt.HWND]
        u.GetWindowThreadProcessId.argtypes = [_wt.HWND, ctypes.POINTER(_wt.DWORD)]
        u.ShowWindow.argtypes = [_wt.HWND, ctypes.c_int]
        _k32.QueryFullProcessImageNameW.argtypes = [_wt.HANDLE, _wt.DWORD, _wt.LPWSTR, ctypes.POINTER(_wt.DWORD)]
        _pcqUser32 = u
    u32 = _pcqUser32
    found = []

    def onWindow(hwnd, _lp):
        cls = ctypes.create_unicode_buffer(64)
        u32.GetClassNameW(hwnd, cls, 64)
        if cls.value == "ConsoleWindowClass" and u32.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    u32.EnumWindows(u32.WNDENUMPROC(onWindow), 0)
    hid = 0
    for hwnd in found:
        title = ctypes.create_unicode_buffer(512)
        u32.GetWindowTextW(hwnd, title, 512)
        pid = _wt.DWORD()
        u32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        exe = ""
        h = _k32.OpenProcess(0x1000, False, pid.value) if pid.value else None
        if h:
            try:
                buf, n = ctypes.create_unicode_buffer(1024), _wt.DWORD(1024)
                if _k32.QueryFullProcessImageNameW(h, 0, buf, ctypes.byref(n)):
                    exe = buf.value
            finally:
                _k32.CloseHandle(h)
        if pcqHideMatch(title.value, exe, names):
            u32.ShowWindow(hwnd, 0)  # SW_HIDE: the program keeps running, only the window goes
            hid += 1
    return hid


# Written by the runner into its Python's user site-packages (runner v12): every new Python process of this user imports
# it, and inside queue jobs it starts every child with a hidden console (kept here, not in a file of its own, so an
# older runner's self-update brings it along).
PCQ_USERCUSTOMIZE = '# Rim3D PC queue (runner v12): no console windows from queue jobs. Installed by pcqueue.py into this Python\'s user\n# site-packages, so every new Python process of this user imports it; it acts only inside queue jobs (PCQUEUE_JOB set,\n# inherited by everything a job starts, Codex/Astra included) or where RIM3D_HIDE_CONSOLES=1.\n# Why: a job\'s pythonw scripts (update.py -> mh_creator.py) and Codex\'s sandboxed scripts start blender.exe, a console\n# program; with no console to share it opened a new black window that stole focus (sneed 2026-12-17). Every child they\n# start now gets CREATE_NO_WINDOW (a hidden console its own children share); a request for a new console is turned\n# into a hidden one. DETACHED_PROCESS (no console at all) is left alone. rim3d-usercustomize-marker\nimport os\n\nif os.name == "nt" and (os.environ.get("PCQUEUE_JOB") or os.environ.get("RIM3D_HIDE_CONSOLES") == "1"):\n    try:\n        import subprocess as _rim3dSp\n\n        if not getattr(_rim3dSp.Popen, "rim3dHidden", False):\n            _rim3dBase = _rim3dSp.Popen\n\n            class _Rim3dHiddenPopen(_rim3dBase):\n                rim3dHidden = True\n                pcqHidden = True\n\n                def __init__(self, *args, **kw):\n                    flags = kw.get("creationflags") or 0\n                    if not flags & 0x00000008:  # DETACHED_PROCESS\n                        kw["creationflags"] = (flags & ~0x00000010) | 0x08000000  # -CREATE_NEW_CONSOLE +CREATE_NO_WINDOW\n                    super().__init__(*args, **kw)\n\n            _rim3dSp.Popen = _Rim3dHiddenPopen\n    except Exception:  # noqa: BLE001 - never break a Python start\n        pass\n'


def pcqInstallUserCustomize(site_dir=None):
    """Puts PCQ_USERCUSTOMIZE into this Python's user site-packages as usercustomize.py. Leaves a usercustomize.py
    that isn't ours alone. Returns "installed", "same" or "foreign"."""
    if site_dir is None:
        import site
        site_dir = site.getusersitepackages()
    dest = Path(site_dir) / "usercustomize.py"
    data = PCQ_USERCUSTOMIZE.encode("utf-8")
    if dest.exists():
        old = dest.read_bytes().replace(b"\r\n", b"\n")
        if old == data:
            return "same"
        if b"rim3d-usercustomize-marker" not in old:
            return "foreign"
    dest.parent.mkdir(parents=True, exist_ok=True)
    tmp = dest.with_suffix(".tmp")
    tmp.write_bytes(data)
    os.replace(tmp, dest)
    return "installed"


def pcqStartConsoleHider(get_cfg):
    """Background thread for the runner's lifetime: hides art-job consoles (hideConsoles) as they appear."""
    if not IS_WIN:
        return None
    import threading

    def run():
        while True:
            cfg = get_cfg() or {}
            try:
                pcqHideConsolesNow(cfg.get("hideConsoles") or [])
            except Exception:  # noqa: BLE001 - the watcher never takes the runner down
                time.sleep(5)
            time.sleep(max(0.1, float(cfg.get("hideConsolesEverySec") or 0.25)))

    t = threading.Thread(target=run, name="pcq-hide-consoles", daemon=True)
    t.start()
    return t


def _pcqFt(ft):
    return (ft.dwHighDateTime << 32) | ft.dwLowDateTime


def pcqSnapshot():
    """All processes: {pid: (ppid, start, cpu_s, io_bytes, name)}, or None if they can't be read here."""
    try:
        return pcqSnapshotWin() if IS_WIN else pcqSnapshotProc()
    except Exception:  # noqa: BLE001
        return None


def pcqSnapshotWin():
    snap = _k32.CreateToolhelp32Snapshot(0x2, 0)  # TH32CS_SNAPPROCESS
    if not snap or snap == _wt.HANDLE(-1).value:
        return None
    entries = []
    try:
        e = _PE32()
        e.dwSize = ctypes.sizeof(_PE32)
        ok = _k32.Process32FirstW(snap, ctypes.byref(e))
        while ok:
            entries.append((e.th32ProcessID, e.th32ParentProcessID, e.szExeFile))
            ok = _k32.Process32NextW(snap, ctypes.byref(e))
    finally:
        _k32.CloseHandle(snap)
    out = {}
    for pid, ppid, name in entries:
        start = cpu = io = 0
        h = _k32.OpenProcess(0x1000, False, pid) if pid else None
        if h:
            try:
                c, x, k, u = (_wt.FILETIME() for _ in range(4))
                if _k32.GetProcessTimes(h, ctypes.byref(c), ctypes.byref(x), ctypes.byref(k), ctypes.byref(u)):
                    start, cpu = _pcqFt(c), (_pcqFt(k) + _pcqFt(u)) / 1e7
                ioc = _IOC()
                if _k32.GetProcessIoCounters(h, ctypes.byref(ioc)):
                    io = ioc.rb + ioc.wb + ioc.ob
            finally:
                _k32.CloseHandle(h)
        out[pid] = (ppid, start, cpu, io, name)
    return out


def pcqSnapshotProc():
    if not os.path.isdir("/proc"):
        return None
    tick = os.sysconf("SC_CLK_TCK")
    out = {}
    for d in os.listdir("/proc"):
        if not d.isdigit():
            continue
        try:
            with open(f"/proc/{d}/stat", encoding="utf-8", errors="replace") as f:
                raw = f.read()
            name = raw[raw.index("(") + 1:raw.rindex(")")]
            f2 = raw.rsplit(")", 1)[1].split()
            if f2[0] == "Z":
                continue
            io = 0
            try:
                with open(f"/proc/{d}/io", encoding="utf-8") as f:
                    for line in f:
                        k, _, v = line.partition(":")
                        if k in ("rchar", "wchar"):
                            io += int(v)
            except OSError:
                pass
            out[int(d)] = (int(f2[1]), int(f2[19]), (int(f2[11]) + int(f2[12])) / tick, io, name)
        except (OSError, ValueError, IndexError):
            continue
    return out


def pcqTreeOf(snap, root_pid, known=None):
    """{pid: start} of root_pid and everything below it, plus earlier-seen members still alive (same start stamp)."""
    tree = {}
    if root_pid in snap:
        tree[root_pid] = snap[root_pid][1]
    for pid, start in (known or {}).items():
        if pid in snap and snap[pid][1] == start:
            tree[pid] = start
    grew = True
    while grew:
        grew = False
        for pid, (ppid, start, *_rest) in snap.items():
            if pid not in tree and ppid in tree and ppid != pid and start >= tree[ppid]:
                tree[pid] = start
                grew = True
    return tree


def pcqAvailRamGb():
    """RAM the PC can hand out now (free + standby cache), GB; None if unknown."""
    try:
        if IS_WIN:
            m = _MEMSTAT()
            m.dwLength = ctypes.sizeof(_MEMSTAT)
            if _k32.GlobalMemoryStatusEx(ctypes.byref(m)):
                return m.ullAvailPhys / 2 ** 30
            return None
        with open("/proc/meminfo", encoding="utf-8") as f:
            for line in f:
                if line.startswith("MemAvailable:"):
                    return int(line.split()[1]) / 2 ** 20
    except Exception:  # noqa: BLE001
        return None
    return None


def pcqKillPids(pids, snap=None):
    """Kills these processes ({pid: start}), each only if the same process (start stamp) still runs."""
    snap = snap if snap is not None else (pcqSnapshot() or {})
    for pid, start in pids.items():
        if pid == os.getpid() or pid not in snap or snap[pid][1] != start:
            continue
        try:
            if IS_WIN:
                h = _k32.OpenProcess(0x0001, False, pid)  # PROCESS_TERMINATE
                if h:
                    _k32.TerminateProcess(h, 1)
                    _k32.CloseHandle(h)
            else:
                import signal
                os.kill(pid, signal.SIGKILL)
        except Exception:  # noqa: BLE001
            pass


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


PAUSE_EXIT = 75  # a job that stopped between two pieces for the night: paused, resumes at quietEnd


def pcqPauseEnv(cfg, job):
    """Environment that tells a job when to pause between pieces ({} for a job that never pauses)."""
    if cfg.get("nightPause", True) is False or job.get("anytime") or not cfg.get("quietStart") or not cfg.get("quietEnd"):
        return {}
    return {"PCQUEUE_PAUSE_AT": str(cfg["quietStart"]), "PCQUEUE_RESUME_AT": str(cfg["quietEnd"])}


def pcqPauseDue(now=None, env=None):
    """True when a queue job must not start its next piece (between PCQUEUE_PAUSE_AT and PCQUEUE_RESUME_AT)."""
    env = os.environ if env is None else env
    a, b = env.get("PCQUEUE_PAUSE_AT"), env.get("PCQUEUE_RESUME_AT")
    if not a or not b:
        return False
    return pcqInQuietHours({"quietStart": a, "quietEnd": b}, now)


def pcqNextResume(cfg, now=None):
    """The next quietEnd (09:00) after now, as a queue time string."""
    now = now or datetime.now()
    try:
        hh, mm = [int(x) for x in str(cfg.get("quietEnd") or "09:00").split(":")]
    except ValueError:
        hh, mm = 9, 0
    at = now.replace(hour=hh, minute=mm, second=0, microsecond=0)
    if at <= now:
        at += timedelta(days=1)
    return at.strftime("%Y-%m-%d %H:%M:%S")


class PcqPieces:
    """Which pieces of a job are done (pieces/<job id>.json), so a paused or killed job redoes only the unfinished one."""

    def __init__(self, root, job_id):
        self.path = Path(root) / "pieces" / f"{job_id}.json"
        self.st = pcqRead(self.path) or {}
        self.st.setdefault("done", [])
        self.st.setdefault("data", {})

    def has(self, name):
        return name in self.st["done"]

    def get(self, name, default=None):
        return self.st["data"].get(name, default)

    def done(self, name, data=None):
        if name not in self.st["done"]:
            self.st["done"].append(name)
        if data is not None:
            self.st["data"][name] = data
        self.st["part"] = len(self.st["done"])
        self.path.parent.mkdir(parents=True, exist_ok=True)
        pcqWrite(self.path, self.st)

    def part(self):
        return int(self.st.get("part") or len(self.st["done"]))

    def reset(self):
        self.st = {"done": [], "data": {}}
        try:
            self.path.unlink()
        except OSError:
            pass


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
    """(state, path) of a job by id or unique id prefix, newest state first. An exact id wins (a retry queued under
    its old job's time stamp shares that job's id as a prefix)."""
    for state in ("running", "pending", "done"):
        if (Path(root) / state / f"{job_id}.json").exists():
            return state, Path(root) / state / f"{job_id}.json"
    for state in ("running", "pending", "done"):
        hits = sorted((Path(root) / state).glob(f"{job_id}*.json"))
        if hits:
            return state, hits[-1]
    return None, None


# ---------------------------------------------------------------- enqueue / inspect (threads)

PCQ_STAMP = re.compile(r"^(\d{8}-\d{6})-")


def pcqRetryStamp(old_id):
    """The time stamp a retry of old_id is queued under (sneed 2026-12-18): every retry of a fixed PR keeps the
    original job's stamp, so it keeps its place in line (jobs run in id order). None: no stamp in old_id, use now."""
    m = PCQ_STAMP.match(old_id or "")
    return m.group(1) if m else None


def pcqMakeJob(root, name, cmd, cwd, stamp=None, **opts):
    root = pcqDirs(root)
    slug = re.sub(r"[^A-Za-z0-9_-]+", "-", name).strip("-")[:40] or "job"
    base = (stamp or datetime.now().strftime("%Y%m%d-%H%M%S")) + "-" + slug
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


def pcqOneOffTest(name, cmd, lane=None):
    """A thread's own PR test job (by its name or script), which must go through `test` instead."""
    if lane == "side":
        return False
    return bool(ONEOFF_TEST_NAME.search(name) or ONEOFF_TEST_CMD.search(cmd if isinstance(cmd, str) else " ".join(cmd)))


def cmdAdd(a):
    cmd = a.cmd[1:] if a.cmd and a.cmd[0] == "--" else a.cmd
    if not cmd:
        sys.exit("pcqueue add: give the command after --")
    if not a.allow_oneoff and pcqOneOffTest(a.name, cmd, a.lane):
        sys.exit("pcqueue add: this looks like a PR test of your own (a clone and a full build, 1-2.5 h). Use\n"
                 f"  python {PR_LINE} add <PR number> [smokes]\n"
                 "(the PR test line). For a test that is not a PR test, add --allow-oneoff.")
    if a.shell:
        cmd = " ".join(cmd)
    job = pcqMakeJob(a.dir, a.name, cmd, a.cwd, timeoutMin=a.timeout, anytime=a.anytime or None,
                     heavy=False if a.light else None, thread=a.thread, lane=a.lane,
                     after=a.after or None, parallel=a.parallel or None)
    alive, _, _ = pcqRunnerInfo(a.dir)
    if not alive:
        pcqKickRunner()
    print(job["id"])


# The PC's PR test line (sneed 2026-12-18): one PR at a time, each in its own copy. `test` on the PC's own queue goes there.
PR_LINE = r"C:\Dev\Rim3D-backlog\backlog.py"


def pcqToPrLine(a, smokes):
    """Puts the PR in the PR test line instead of the queue. None when this is not the PC's own queue (tests, other
    folders) or the line's script is missing."""
    if os.path.normcase(os.path.abspath(a.dir)) != os.path.normcase(os.path.abspath(DEFAULT_DIR)):
        return None
    if not Path(PR_LINE).exists():
        return None
    if not a.pr:
        print("PR tests go through the PR test line now and need the PR number: "
              f"python {PR_LINE} add <PR number> [smokes]", file=sys.stderr)
        return 2
    print(f"PR tests go through the PR test line now: python {PR_LINE} add {a.pr} (no job id, nothing to wait for)",
          flush=True)
    kw = {"creationflags": 0x08000000} if IS_WIN else {}
    return subprocess.run([sys.executable, PR_LINE, "add", str(a.pr)] + smokes, **kw).returncode


def cmdTest(a):
    """A PR test. On the PC it goes to the PR test line (pcqToPrLine); elsewhere it is a queue job (prtest.py)."""
    smokes = [t.strip() for t in (a.smokes or "").split(";" if ";" in (a.smokes or "") else ",") if t.strip()]
    code = pcqToPrLine(a, smokes)
    if code is not None:
        return sys.exit(code)
    tag = a.tag or (a.branch.rsplit("-", 1)[-1] if a.branch.startswith("claude/") else None)
    stamp = pcqRetryStamp(a.retry_of) if a.retry_of else None
    name = a.name or f"{tag or 'pr'}-test"
    if a.retry_of:
        name += "-retry"
        if not stamp:
            print(f"(no time stamp in {a.retry_of}: queued at the back of the line)", file=sys.stderr)
    job = pcqMakeJob(a.dir, name, ["prtest"], None, stamp=stamp, retryOf=a.retry_of, kind="prtest", branch=a.branch,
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
    if job.get("reason"):
        bits.append("WHY: " + str(job["reason"])[:300])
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
    day_ago = (datetime.now() - timedelta(days=1)).strftime("%Y-%m-%d %H:%M:%S")
    probs = [ln for ln in pcqTail(root / "problems.log", 200).splitlines() if ln[:19] >= day_ago]
    if probs:
        print(f"watchdog, last 24 h ({len(probs)}):")
        for ln in probs[-15:]:
            print("  " + ln)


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
# An art job may end with update.py (it waits for the build lane itself), but one that runs Unreal or a build directly
# stays in the build lane.
UNREAL_WORDS = re.compile(r"unrealeditor|build\.bat|smoke\.ps1|-run=|prtest|msbuild|cmake", re.I)
BLENDER_WORDS = re.compile(r"blender", re.I)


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


def pcqIsArt(text):
    """An art job: Neon/Codex/Astra, or Blender, and no direct Unreal run or build (update.py at the end is fine)."""
    return bool((SIDE_WORDS.search(text) or BLENDER_WORDS.search(text)) and not UNREAL_WORDS.search(text))


def pcqLane(job, art_side=True):
    lane = job.get("lane")
    if job.get("kind") in ("prtest", "warm-main", "game-update"):
        return "build"
    if lane == "side":
        return lane
    text = pcqJobText(job)
    if art_side and pcqIsArt(text):
        return "side"  # even if it says "build": art never holds up PR tests (2026-12-16)
    if lane == "build":
        return lane
    return "side" if SIDE_WORDS.search(text) and not BUILD_WORDS.search(text) else "build"


def pcqQueuedAt(job, path=None):
    """When a job was queued (epoch seconds): from its id (20261215-100600-...), else its file's time."""
    m = re.match(r"^(\d{8})-(\d{4})(\d{2})?-", job.get("id", ""))
    if m:
        try:
            return datetime.strptime(m.group(1) + m.group(2) + (m.group(3) or "00"), "%Y%m%d%H%M%S").timestamp()
        except ValueError:
            pass
    try:
        return path.stat().st_mtime if path else time.time()
    except OSError:
        return time.time()


HEAVY_PR_FILES = ("tools/art_steps.json",)  # a PR that adds art steps runs Blender/commandlets in its test
HEAVY_PR_PATTERNS = ("*.Build.cs", "*.Target.cs", "*.uproject", "*.uplugin",  # build rules: a clean rebuild
                     # hair, bodies, MetaHuman and editor commandlets: long art steps in the test
                     "tools/makehuman/*", "assets/mh_faceshapes/*", "assets/face_mocap/*", "game/Source/Rim3DEditor/*",
                     "*[Mm]eta[Hh]uman*", "*[Hh]air*")


def pcqPrWeight(changed, heavy_inputs=()):
    """'heavy' for a PR test that runs art steps or a clean rebuild (or changes an input of a Blender art step),
    else 'light' (a small compile at most)."""
    import fnmatch
    for f in changed:
        if f in HEAVY_PR_FILES or any(fnmatch.fnmatch(f, pat) for pat in HEAVY_PR_PATTERNS + tuple(heavy_inputs)):
            return "heavy"
    return "light"


def pcqAloneReason(changed, failed_notes):
    """Why a PR test should run alone instead of in a batch, or None. Build rule changes force a clean rebuild of
    everyone's code; a branch whose PR test failed (compile or smoke) in the last two days is likelier to fail again
    (sneed 2026-12-17: risky PRs run alone)."""
    import fnmatch
    if any(fnmatch.fnmatch(f, p) for f in changed for p in ("*.Build.cs", "*.Target.cs", "*.uproject", "*.uplugin")):
        return "changes build rules"
    if failed_notes:
        return "its PR test failed in the last 48 hours"
    return None


def pcqPrSkippable(changed, globs, heavy_inputs=()):
    """True for a PR that changes only light files (docs, briefs, status notes, queue scripts): no PC test needed."""
    import fnmatch
    if not changed:
        return False
    return all(any(fnmatch.fnmatch(f, g) for g in globs) and pcqPrWeight([f], heavy_inputs) == "light"
               for f in changed)


def pcqBisectNext(commits):
    """The commit to test next between a good and a bad main (commits oldest first, the bad one last), or None when
    only the bad one is left (it is the culprit)."""
    if len(commits) <= 1:
        return None
    return commits[(len(commits) - 1) // 2]


def pcqMainHealth(root):
    return pcqRead(Path(root) / "main-health.json") or {}


def pcqProblem(root, job_id, text):
    """One line in problems.log (what `status` shows)."""
    with open(Path(root) / "problems.log", "a", encoding="utf-8") as f:
        f.write(f"{pcqNow()} {job_id}: {text}\n")


QUIET_END_STATES = ("ok", "cancelled", "expired", "paused")


def pcqFailureText(job):
    """What a failed PR test tells its PR (and so its thread, through the PR subscription)."""
    lines = [f"**PC test {job.get('status')}** on `{(job.get('sha') or '')[:8]}` (job `{job.get('id')}`): "
             f"{job.get('note') or job.get('reason') or 'see the log'}"]
    bad = [n for n, r in (job.get("smokes") or {}).items() if r == "fail"] if isinstance(job.get("smokes"), dict) else []
    if bad:
        lines.append("Failed smoke tests: " + ", ".join(bad) + ". Logs on the PC: " + ", ".join(
            str((job.get("smokeLogs") or {}).get(n, "")) for n in bad))
    errs = job.get("errors") or []
    if errs:
        lines.append("```\n" + "\n".join(str(e) for e in errs[:15]) + "\n```")
    lines.append(f"Log on the PC: `{job.get('log', '')}`. Fix it, push, and queue the PC test again "
                 f"(`python {PR_LINE} add <PR number> [smokes]`).")
    return "\n\n".join(lines)


def pcqNotifyFailure(root, job):
    """A PR test that ended any way but ok comments on its PR, so the thread that owns it is woken with the error
    (sneed 2026-12-17: no failed PR sits silent). Best effort: a GitHub hiccup only goes in problems.log."""
    if not job.get("pr"):
        pcqProblem(root, job.get("id", "?"), f"PR test {job.get('status')} on {job.get('branch')} but it has no PR "
                                             "number, so no PR comment: queue tests with --pr")
        return
    try:
        import prtest  # noqa: E402 - prtest imports this module; only needed here
        cfg = prtest.warmCfg(root)
        prtest.ghPost(f"https://api.github.com/repos/{cfg['repo']}/issues/{job['pr']}/comments", cfg,
                      {"body": pcqFailureText(job)})
    except Exception as e:  # noqa: BLE001
        pcqProblem(root, job.get("id", "?"), f"could not comment on PR {job.get('pr')} about its failed test: {e}")


def pcqGit(repo, *args, timeout=180):
    kw = {"creationflags": 0x08000000} if IS_WIN else {}
    try:
        r = subprocess.run(["git", "-C", str(repo)] + list(args), capture_output=True, text=True, timeout=timeout, **kw)
    except (OSError, subprocess.SubprocessError):
        return None
    return r.stdout.strip() if r.returncode == 0 else None


def pcqHeavyInputs(repo):
    """Input globs of main's Blender art steps (tools/art_steps.json on origin/main), which take minutes to hours."""
    try:
        r = subprocess.run(["git", "-C", str(repo), "show", "origin/main:tools/art_steps.json"], capture_output=True,
                           timeout=60)
        steps = json.loads(r.stdout.decode("utf-8")).get("steps", []) if r.returncode == 0 else []
    except (OSError, subprocess.SubprocessError, ValueError):
        return ()
    return tuple(g for st in steps if "blender" in st.get("needs", [])
                 or any("blender" in c for c in st.get("run", []))
                 for g in st.get("inputs", []))


def pcqPrChanged(repo, branch):
    """Files a PR branch changes against origin/main (fetched into repo; nothing checked out). None if unreadable."""
    ref = "refs/pcq/weigh"
    git = ["git", "-C", str(repo)]
    try:
        if subprocess.run(git + ["fetch", "--quiet", "origin", f"+{branch}:{ref}", "main:refs/remotes/origin/main"],
                          capture_output=True, timeout=120).returncode != 0:
            return None
        r = subprocess.run(git + ["diff", "--name-only", f"origin/main...{ref}"], capture_output=True, text=True,
                           timeout=60)
    except (OSError, subprocess.SubprocessError):
        return None
    return r.stdout.split() if r.returncode == 0 else None


def pcqOpenPrs(cfg):
    """Open pull requests on GitHub (the REST list; one unauthenticated call). None if GitHub can't be read."""
    import urllib.request
    url = f"https://api.github.com/repos/{cfg['repo']}/pulls?state=open&per_page=100"
    req = urllib.request.Request(url, headers={"User-Agent": "rim3d-pcqueue", "Accept": "application/vnd.github+json"})
    try:
        with urllib.request.urlopen(req, timeout=30) as r:
            return json.loads(r.read().decode("utf-8"))
    except Exception:  # noqa: BLE001 - an offline GitHub only skips this sweep
        return None


def pcqPrHead(repo):
    """The commit pcqPrChanged last fetched for a branch."""
    return pcqGit(repo, "rev-parse", "refs/pcq/weigh", timeout=60)


def pcqBuildRank(job, stale_hours, now=None):
    """Build-lane order: -1 game updates (test, merge, update, then the next test: the next PR test then starts from
    main's finished art instead of redoing it, runner v17), 0 light PR tests, 1 heavy PR tests, 2 the warm build,
    3 other jobs, 4 stale other jobs."""
    kind = job.get("kind")
    if job.get("pausedAfter") is not None:  # a paused job resumes first: its warm copy and art are as it left them
        return -2
    if kind == "game-update":
        return -1
    if kind == "prtest":
        return 1 if job.get("weight") == "heavy" else 0
    if kind == "warm-main":
        return 2
    age_h = ((now or time.time()) - pcqQueuedAt(job)) / 3600.0
    return 4 if stale_hours and age_h > float(stale_hours) else 3


def pcqSlotLane(key):
    """Slot names: "build", "side", "side2", "side3"...; the lane is the name without its number."""
    return "side" if key.startswith("side") else "build"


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
        self.adopt_pid = 0  # a job left running by the runner before this one
        self.exit_watch = None  # its PcqExitWatch: the exit code of a job this runner did not start
        self.lane = "build"
        self.timeout_min = 240.0
        # watchdog state
        self.tree = {}  # {pid: start} of every process seen in the job's tree
        self.cpu = {}  # {pid: (cpu_s, io_bytes)} at the last look
        self.w_last = 0.0
        self.w_log = -1
        self.w_progress = time.time()
        self.low_ram_since = None

    @property
    def pid(self):
        return self.adopt_pid or (self.proc.pid if self.proc else 0)

    @property
    def log_path(self):
        return self.job.get("_log")


class Runner:
    def __init__(self, root, once=False):
        self.root = pcqDirs(root)
        (self.root / "results").mkdir(exist_ok=True)
        self.once = once
        self.cfg = pcqSettings(self.root)
        self.note = ""
        self.slots = {"build": None, "side": None}
        self.syncSlots()
        self.last_beat = 0.0
        self.lanes = {}  # job id -> lane (reading the job's script once)
        self.born = time.time()
        self.blocked = {}  # lane -> [since, reported, what]
        self.quick_fails = 0  # build-lane jobs in a row that failed within quickFailSeconds
        self.build_hold_until = 0.0  # after several quick failures the build lane pauses (backoff)
        self.last_selfcheck = time.time() - 5 * 60  # first look about 5 minutes after starting
        self.last_linewatch = 0.0
        self.selftest_failed = None
        self.restart_after = False

    def syncSlots(self):
        """One build slot plus sideSlots side slots (a lowered setting never drops a slot whose job still runs)."""
        n = max(1, int(self.cfg.get("sideSlots", 1) or 1))
        want = ["build", "side"] + [f"side{i}" for i in range(2, n + 1)]
        for k in want:
            self.slots.setdefault(k, None)
        for k in [k for k in self.slots if k not in want and self.slots[k] is None]:
            del self.slots[k]

    def freeSlot(self, lane):
        return next((k for k, s in self.slots.items() if s is None and pcqSlotLane(k) == lane), None)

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
                    if not self.hungRunner(pid):
                        return False
                    self.log(f"runner {pid} is hung (no heartbeat for {self.cfg['staleRunnerMin']} min): replaced; "
                             "its jobs keep running and are watched to their end")
                    self.problem("-", f"runner process {pid} hung (no heartbeat); replaced by a new runner")
                    pcqKillPids({pid: (pcqSnapshot() or {}).get(pid, (0, None))[1]})
                    time.sleep(1)
                try:
                    lock.unlink()
                except OSError:
                    time.sleep(1)
                continue
            with os.fdopen(fd, "w", encoding="utf-8") as f:
                f.write(f"{os.getpid()} {pcqNow()}\n")
            return True
        return False

    def hungRunner(self, pid):
        """The runner holding the lock has written no heartbeat for staleRunnerMin (stuck in a call): True."""
        try:
            age = time.time() - (self.root / "runner.json").stat().st_mtime
            beat = pcqRead(self.root / "runner.json") or {}
        except OSError:
            return False
        return age > float(self.cfg["staleRunnerMin"]) * 60 and int(beat.get("pid") or 0) == pid

    def problem(self, job_id, text):
        """One line in problems.log (what `status` shows): every watchdog kill, retry and long block."""
        pcqProblem(self.root, job_id, text)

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
                                                 "note": self.note, "version": RUNNER_VERSION})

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
        job.pop("_log", None)
        log = Path(log) if log else self.root / "logs" / f"{job['id']}.log"
        job["log"] = str(log)
        job["logTail"] = pcqTail(log)
        job.pop("waiting", None)
        pcqWrite(self.root / "done" / f"{job['id']}.json", job)
        try:
            Path(src).unlink()
        except OSError:
            pass
        for pid_ in {job["id"], job.get("batch")} - {None}:
            try:
                (self.root / "pieces" / f"{pid_}.json").unlink()
            except OSError:
                pass
        if job.get("kind") == "prtest" and status not in QUIET_END_STATES:
            pcqNotifyFailure(self.root, job)
        self.log(f"{job['id']}: {status}" + (f" (exit {job.get('exitCode')})" if job.get("exitCode") is not None else ""))

    def requeue(self, job, src, **extra):
        """Back to pending under the same id (so it keeps its place), e.g. a batch member that must run alone."""
        for k in ("started", "status", "waiting", "batch", "pid", "adoptPid", "_log"):
            job.pop(k, None)
        job.update(extra)
        pcqWrite(self.root / "pending" / f"{job['id']}.json", job)
        try:
            Path(src).unlink()
        except OSError:
            pass

    def pause(self, job, src, piece_id=None):
        """Night pause: back to pending, first in line, held until quietEnd; no PR comment, no problems.log line."""
        part = PcqPieces(self.root, piece_id or job["id"]).part()
        until = pcqNextResume(self.cfg)
        job.pop("exitCode", None)
        job.pop("attempts", None)
        job.pop("recoveries", None)
        self.requeue(job, src, pausedAfter=part, resumeAfter=until, pausedAt=pcqNow())
        try:
            (self.root / "results" / f"{job['id']}.json").unlink()
        except OSError:
            pass
        self.log(f"{job['id']}: paused after part {part}; resumes at {until[11:16]} from part {part + 1}")

    def recover(self):
        """Jobs left in running/ by a runner that died (PC restart): back to the queue once, then given up."""
        for p in sorted((self.root / "running").glob("*.json")):
            job = pcqRead(p) or {"id": p.stem}
            job.setdefault("id", p.stem)
            pid = int(job.get("adoptPid") or job.get("pid") or 0)
            lane = self.laneOf(job)
            if pid and job.get("pidStart") is not None:
                snap = pcqSnapshot()
                if snap is not None and (pid not in snap or snap[pid][1] != job["pidStart"]):
                    pid = 0  # that process ended; the number now belongs to another one
            alive = bool(pid) and pcqProcessAlive(pid)
            same = next((s for k, s in self.slots.items() if s and pcqSlotLane(k) == lane and s.adopt_pid == pid), None)
            if alive and job.get("batch") and same:
                same.members.append((job, p))  # another PR test of the same batch process
                continue
            key = self.freeSlot(lane)
            if alive and key is not None:
                # Still running from a runner that was replaced (switch, hang): watch its process until it ends.
                if job.get("batch"):
                    batch = {"id": job["batch"], "cmd": "prtest batch", "started": job.get("started"),
                             "timeoutMin": self.cfg.get("prtestTimeoutMin", 240)}
                    slot = Slot(batch, None, [(job, p)])
                    job = batch
                else:
                    slot = Slot(job, p)
                slot.adopt_pid = pid
                slot.exit_watch = PcqExitWatch(pid)
                slot.lane = lane
                slot.timeout_min = self.timeoutFor(job, lane)
                try:
                    slot.begun = datetime.strptime(job["started"], "%Y-%m-%d %H:%M:%S").timestamp()
                except (KeyError, ValueError):
                    slot.begun = time.time()
                job["_log"] = str(self.root / "logs" / f"{job['id']}.log")
                self.slots[key] = slot
                self.log(f"{job['id']}: still running as process {pid}; watched until it ends ({key} slot)")
                continue
            # Killed mid-piece (PC shut down): a job with finished pieces resumes from the unfinished one (up to 3 times).
            progress = any(PcqPieces(self.root, k).part() for k in {job["id"], job.get("batch")} - {None})
            if progress and int(job.get("recoveries", 0)) < 3:
                job.pop("attempts", None)
                self.requeue(job, p, requeued=pcqNow(), recoveries=int(job.get("recoveries", 0)) + 1)
                self.log(f"{job['id']}: runner stopped mid-job, queued again to redo only its unfinished piece")
            elif job.get("attempts", 1) < 2:
                self.requeue(job, p, requeued=pcqNow())
                self.log(f"{job['id']}: runner stopped mid-job, queued again")
            else:
                self.finish(job, p, "interrupted")

    def startupRepair(self):
        """After a shutdown: stale git index.lock / update.lock files go, and a cut-off game update runs again."""
        names = pcqRunningImages() if IS_WIN else set()
        for repo in self.cfg.get("repairRepos") or []:
            lk = Path(repo) / ".git" / "index.lock"
            if lk.exists() and "git.exe" not in names and time.time() - lk.stat().st_mtime > 60:
                try:
                    lk.unlink()
                    self.log(f"startup repair: removed {lk} (no git process held it)")
                except OSError as e:
                    self.log(f"startup repair: could not remove {lk}: {e}")
        cut = False
        for lf in list(self.cfg.get("lockFiles") or []) + list(self.cfg.get("repairLocks") or []):
            try:
                pid = int(Path(lf).read_text(encoding="utf-8").split()[0])
            except (OSError, ValueError, IndexError):
                continue
            if pcqProcessAlive(pid):
                continue
            try:
                Path(lf).unlink()
            except OSError:
                continue
            self.log(f"startup repair: removed {lf} (process {pid} is gone)")
            cut = cut or lf in (self.cfg.get("lockFiles") or [])
        if cut and not any(j.get("kind") == "game-update" for j in self.activeJobs()):
            game = self.cfg.get("selfUpdateRepo") or r"C:\Dev\Rim3D"
            j = pcqMakeJob(self.root, "update-main", ["python", r"tools\update.py"], game, kind="game-update",
                           thread="startup repair: the last game update was cut off")
            self.log(f"startup repair: the last game update was cut off; {j['id']} reruns it from main")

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

    def lineWatch(self):
        """Every 15 min (2026-12-19, line fixes 3 and 7): `backlog.py ensure` restarts the PR test line if it is dead or
        silent, then sends one GitHub alert per problem (and one when fixed). Started hidden and not waited for, so a
        slow GitHub never holds this runner."""
        if not IS_WIN or not Path(PR_LINE).exists() or time.time() - self.last_linewatch < 15 * 60:
            return
        self.last_linewatch = time.time()
        exe = str(Path(sys.executable).with_name("pythonw.exe"))
        if not Path(exe).exists():
            exe = sys.executable
        try:  # `watch` runs `ensure` first; a line still on version 7 knows only `ensure`
            what = "watch" if "def watch(" in Path(PR_LINE).read_text(encoding="utf-8", errors="replace") else "ensure"
            subprocess.Popen([exe, PR_LINE, what], cwd=str(Path(PR_LINE).parent), stdout=subprocess.DEVNULL,
                             stderr=subprocess.DEVNULL, creationflags=0x08000000)
        except OSError as e:
            self.log(f"PR line watch not started: {e}")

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
            self.lanes[job["id"]] = pcqLane(job, self.cfg.get("artSideLane", True))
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
            busy = {b.lower() for b in self.cfg["busyProcesses"]} & self.outsideImages()
            if busy:
                return "busy: " + ", ".join(sorted(busy))
        return ""

    def outsideImages(self):
        """Running process names, leaving out the side lane's own jobs (an Astra job's Blender must not hold up the
        build lane: 2026-12-16)."""
        side = [s for s in self.slots.values() if s and s.lane == "side" and s.pid]
        snap = pcqSnapshot() if side else None
        if not snap:
            return pcqRunningImages()
        mine = set()
        for s in side:
            mine |= set(pcqTreeOf(snap, s.pid, s.tree))
        return {v[4].lower() for p, v in snap.items() if p not in mine}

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
            if tag and pcqTag(other) == tag and other["id"] < job["id"] and (
                    self.laneOf(other) != self.laneOf(job)
                    or (self.laneOf(job) == "side" and not job.get("parallel"))
                    or (job.get("kind") == "prtest" and other.get("kind") != "prtest"
                        and pcqBuildRank(other, self.cfg.get("staleHours")) < 3)):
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
        if lane == "build":  # stable: queue order within a rank
            self.weigh(mine)
            now = time.time()
            mine.sort(key=lambda jp: pcqBuildRank(jp[0], self.cfg.get("staleHours"), now))
        if not mine:
            return None, None, []
        job = path = None
        for j, p in mine:
            dep = self.dependsOn(j, pending)
            if dep:
                self.markWaiting(j, p, f"after {dep}")
                continue
            hold = self.retryHold(j)
            if hold:  # a job the watchdog stopped waits for its retry time without holding up the lane
                self.markWaiting(j, p, hold)
                continue
            job, path = j, p
            break
        if job is None:
            return None, None, []
        why = self.blocker(job, lane)
        if why:
            self.markWaiting(job, path, why)
            return None, why, []
        # One PR at a time (sneed 2026-12-17, runner v16): a PR test runs alone, then merges, then the next one starts.
        # No batches, so a failure only ever touches its own PR and nothing is rerun to find out whose it was.
        members = [(job, path)] if job.get("kind") == "prtest" else []
        return (job, path), None, members

    def weigh(self, jobs):
        """Weighs each PR test once (light ones batch and run before heavy ones) and marks the ones that need no PC test
        (lightPrSkipTest). Reads the branch from GitHub into the game folder's git (nothing checked out)."""
        repo = self.cfg.get("selfUpdateRepo") or r"C:\Dev\Rim3D"
        for j, p in jobs:
            if j.get("kind") != "prtest" or j.get("weight") or not j.get("branch"):
                continue
            changed = pcqPrChanged(repo, j["branch"])
            heavy = pcqHeavyInputs(repo) if changed is not None else ()
            j["weight"] = pcqPrWeight(changed, heavy) if changed is not None else "light"
            why = pcqAloneReason(changed or [], self.recentFailures(j))
            if why and not j.get("solo"):
                j["solo"], j["soloWhy"] = True, why
            if changed is not None and pcqPrSkippable(changed, self.cfg.get("lightSkipGlobs") or [], heavy):
                j["skippable"] = True
                j["sha"] = pcqPrHead(repo)
            pcqWrite(p, j)

    def recentFailures(self, job, hours=48):
        """Notes of this thread's PR tests (same tag and branch) that failed in the last `hours`."""
        cutoff = time.strftime("%Y%m%d-%H%M%S", time.localtime(time.time() - hours * 3600))
        out = []
        for p in (self.root / "done").glob(f"*-{job.get('tag') or '#'}-*.json"):
            if p.name[:15] < cutoff:
                continue
            d = pcqRead(p) or {}
            if d.get("kind") == "prtest" and d.get("branch") == job.get("branch") and d.get("status") == "failed":
                out.append(str(d.get("note") or ""))
        return out

    def skipLight(self, pending):
        """PR tests of light PRs (docs, briefs, queue scripts) pass without a PC test; with --merge they get the usual
        side-lane merge job (green GitHub checks, merge, one game update). Off with "lightPrSkipTest": false."""
        if not self.cfg.get("lightPrSkipTest", True):
            return False
        tests = [(j, p) for j, p in pending if j.get("kind") == "prtest"]
        self.weigh(tests)
        done = False
        for j, p in tests:
            if not j.get("skippable") or not j.get("sha") or j.get("solo") or self.dependsOn(j, pending):
                continue
            extra = {}
            if j.get("merge"):
                sys.path.insert(0, str(Path(__file__).resolve().parent))
                import prtest  # noqa: E402 - prtest imports this module; only needed here
                extra["mergeJob"] = prtest.queueMerge(self.root, j, light=True)
            self.finish(j, p, "ok", note="light PR (docs, briefs, status notes or queue scripts only): no PC test"
                        + ("; merges when GitHub's checks are green, then the game updates" if j.get("merge") else ""),
                        skipped="light", **extra)
            done = True
        return done

    def mainCheck(self, pending):
        """Build lane idle and main moved since its last check: queue a main build + smoke run (warm-main at that sha)."""
        if self.once or not self.cfg.get("idleMainBuild", True) or self.slots.get("build") is not None:
            return
        if any(self.laneOf(j) == "build" for j, _ in pending) or pcqInQuietHours(self.cfg):
            return
        now = time.time()
        if now - getattr(self, "last_maincheck", 0.0) < float(self.cfg.get("mainCheckEveryMin", 10)) * 60:
            return
        self.last_maincheck = now
        repo = self.cfg.get("selfUpdateRepo") or r"C:\Dev\Rim3D"
        if pcqGit(repo, "fetch", "--quiet", "origin", "main:refs/remotes/origin/main") is None:
            return
        sha = pcqGit(repo, "rev-parse", "refs/remotes/origin/main", timeout=60)
        if not sha or (pcqMainHealth(self.root).get("last") or {}).get("sha") == sha:
            return
        if any(j.get("kind") == "warm-main" for j in self.activeJobs()):
            return
        job = pcqMakeJob(self.root, "main-check", ["warm-main"], None, kind="warm-main", sha=sha,
                         timeoutMin=self.cfg.get("mainCheckTimeoutMin", 150),
                         thread="main build + smokes (build lane idle, main moved)")
        self.log(f"{job['id']}: main moved to {sha[:8]}; build + smokes queued")

    def lightSweep(self, force=False):
        """Open light PRs (docs, briefs, status notes, queue scripts only) that no thread queued get a side-lane merge
        job: it merges on green GitHub checks (red: stays open) and queues one game update. Each head commit once."""
        cfg = self.cfg
        if not cfg.get("autoSweepLight", True) or not cfg.get("lightPrSkipTest", True):
            return []
        now = time.time()
        if not force and (pcqInQuietHours(cfg)
                          or now - getattr(self, "last_sweep", 0.0) < float(cfg.get("sweepEveryMin", 30)) * 60):
            return []
        self.last_sweep = now
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import prtest  # noqa: E402 - prtest imports this module; only needed here
        wcfg = prtest.warmCfg(self.root)
        prs = pcqOpenPrs(wcfg)
        if prs is None:
            return []
        seen_path = self.root / "sweep.json"
        seen = pcqRead(seen_path) or {}
        busy = {str(j.get("pr")) for j in self.activeJobs() if j.get("pr")}
        repo = cfg.get("selfUpdateRepo") or r"C:\Dev\Rim3D"
        heavy, fetched, queued = None, 0, []
        for p in prs:
            n, head = str(p.get("number")), p.get("head") or {}
            sha, ref = head.get("sha"), head.get("ref")
            same_repo = ((head.get("repo") or {}).get("full_name") or "").lower() == wcfg["repo"].lower()
            if p.get("draft") or not sha or not ref or not same_repo or seen.get(n) == sha or n in busy:
                continue
            if fetched >= int(cfg.get("sweepMaxPerPass", 10)):
                break
            fetched += 1
            changed = pcqPrChanged(repo, ref)
            if changed is None or pcqPrHead(repo) != sha:
                continue  # unreadable or moved meanwhile: next pass looks again
            seen[n] = sha
            if heavy is None:
                heavy = pcqHeavyInputs(repo)
            if not pcqPrSkippable(changed, cfg.get("lightSkipGlobs") or [], heavy):
                continue
            sweep_job = {"id": f"sweep-{n}", "tag": f"sweep{n}", "branch": ref, "pr": int(n), "sha": sha,
                         "thread": f"light PR sweep: #{n} {p.get('title', '')}"[:120]}
            mid = prtest.queueMerge(self.root, sweep_job, light=True)
            self.log(f"{mid}: light PR #{n} ({len(changed)} docs/script files) had no merge job; merges on green checks")
            queued.append(mid)
        open_now = {str(p.get("number")) for p in prs}
        pcqWrite(seen_path, {k: v for k, v in seen.items() if k in open_now})
        return queued

    def activeJobs(self):
        out = []
        for state in ("running", "pending"):
            for p in (self.root / state).glob("*.json"):
                out.append(pcqRead(p) or {})
        return out

    def retryHold(self, job):
        """Why a job the watchdog stopped can't start again yet ('' when it can)."""
        if job.get("resumeAfter") and pcqNow() < job["resumeAfter"]:
            return f"paused after part {job.get('pausedAfter', 0)}; resumes at {job['resumeAfter'][11:16]}"
        ra = job.get("retryAfter")
        if ra and pcqNow() < ra:
            return f"retry at {ra[11:16]} after: {job.get('lastProblem', '')}"[:200]
        if job.get("ramWait") and pcqNow() < job.get("ramWaitUntil", ""):
            free = pcqAvailRamGb()
            want = float(self.cfg["ramStartGb"])
            if free is not None and free < want:
                return f"waiting for free RAM ({free:.1f} GB free, wants {want:.0f}; runs anyway at {job['ramWaitUntil'][11:16]})"
        return ""

    def timeoutFor(self, job, lane):
        """The job's own timeoutMin (or the lane default), never more than the lane's maxTimeoutMin."""
        cap = float((self.cfg.get("maxTimeoutMin") or {}).get(lane, 240))
        own = job.get("timeoutMin") or (self.cfg.get("defaultTimeoutMin") or {}).get(lane, 150)
        return min(float(own), cap)

    def start(self, key, job, path, members):
        lane = pcqSlotLane(key)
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
            batch = {"id": bid, "cmd": cmd, "cwd": None, "timeoutMin": self.cfg.get("prtestTimeoutMin", 240),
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
        slot.lane = lane
        slot.timeout_min = self.timeoutFor(j, lane)
        if j.get("timeoutMin") and float(j["timeoutMin"]) > slot.timeout_min:
            self.log(f"{j['id']}: asked for {j['timeoutMin']} min, capped at {slot.timeout_min:.0f} ({lane} lane)")
        self.log(f"{j['id']}: start ({key} slot): {j['cmd']} in {j.get('cwd')}")
        log_path = self.root / "logs" / f"{j['id']}.log"
        j["_log"] = str(log_path)
        env = dict(os.environ, PCQUEUE_JOB=j["id"], PCQUEUE_DIR=str(self.root), PCQUEUE_LANE=lane, PYTHONUNBUFFERED="1")
        for k in ("PCQUEUE_PAUSE_AT", "PCQUEUE_RESUME_AT"):
            env.pop(k, None)
        env.update(pcqPauseEnv(self.cfg, members[0][0] if members else job))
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
        if slot.proc is not None and slot.run_path is not None:
            snap = pcqSnapshot() or {}
            j["pid"] = slot.proc.pid  # a later runner (after a hang or restart) watches this process, never reruns it
            j["pidStart"] = snap.get(slot.proc.pid, (0, None))[1]
            pcqWrite(slot.run_path, {k: v for k, v in j.items() if k != "_log"})
        elif slot.proc is not None:
            start = (pcqSnapshot() or {}).get(slot.proc.pid, (0, None))[1]
            for m, rp in slot.members:
                m.update(pid=slot.proc.pid, pidStart=start)
                pcqWrite(rp, m)
        self.slots[key] = slot

    def killTree(self, pid):
        if IS_WIN:
            try:
                subprocess.run(["taskkill", "/T", "/F", "/PID", str(pid)], capture_output=True, creationflags=0x08000000,
                               timeout=60)
            except subprocess.TimeoutExpired:
                pass
        else:
            import signal
            try:
                os.killpg(pid, signal.SIGKILL)
            except OSError:
                try:
                    os.kill(pid, signal.SIGKILL)
                except OSError:
                    pass

    def jobLog(self, slot, text):
        try:
            if slot.log and not slot.log.closed:
                slot.log.write(text)
                slot.log.flush()
            elif slot.log_path:
                with open(slot.log_path, "a", encoding="utf-8") as f:
                    f.write(text)
        except OSError:
            pass

    def stopSlot(self, slot):
        """Kills the job's whole process tree: taskkill /T, then every process seen in its tree that still runs."""
        pid = slot.pid
        if pid:
            self.killTree(pid)
        snap = pcqSnapshot()
        if snap:
            pcqKillPids(pcqTreeOf(snap, pid, slot.tree), snap)
        if slot.proc is not None:
            try:
                return slot.proc.wait(timeout=60)
            except subprocess.TimeoutExpired:
                return None
        return None

    def killLeftovers(self, slot):
        """Processes the job started that outlived it (an editor, a compiler, Blender) would block the next job."""
        snap = pcqSnapshot()
        if not snap or not slot.pid:
            return
        names = {n.lower() for n in self.cfg.get("leftoverKill") or []}
        left = {p: st for p, st in pcqTreeOf(snap, slot.pid, slot.tree).items()
                if p != slot.pid and p != os.getpid() and ("*" in names or snap[p][4].lower() in names)}
        if left:
            pcqKillPids(left, snap)
            what = ", ".join(sorted({f"{snap[p][4]} ({p})" for p in left}))[:300]
            self.log(f"{slot.job['id']}: killed processes it left running: {what}")
            self.problem(slot.job["id"], f"left processes running after it ended, killed: {what}")

    def perLane(self, key, lane, default):
        v = self.cfg.get(key, default)
        return float(v.get(lane, default) if isinstance(v, dict) else v)

    def watch(self, slot):
        """The stall watchdog: (status, reason) when the job must be stopped, else None."""
        now = time.time()
        if now - slot.w_last < float(self.cfg["watchSeconds"]):
            return None
        snap = pcqSnapshot()
        if snap is None:  # can't measure here: only the timeout applies
            slot.w_last = now
            return None
        tree = pcqTreeOf(snap, slot.pid, slot.tree)
        slot.tree.update(tree)
        try:
            size = os.path.getsize(slot.log_path) if slot.log_path else -1
        except OSError:
            size = -1
        cur = {p: (snap[p][2], snap[p][3]) for p in tree}
        if slot.w_last:
            mins = max((now - slot.w_last) / 60, 1e-6)
            dcpu = sum(max(0.0, c - slot.cpu.get(p, (0, 0))[0]) for p, (c, _) in cur.items())
            dio = sum(max(0, i - slot.cpu.get(p, (0, 0))[1]) for p, (_, i) in cur.items())
            if (size > slot.w_log or dcpu >= self.perLane("progressCpuSec", slot.lane, 1.0) * mins
                    or dio >= self.perLane("progressIoKb", slot.lane, 256) * 1024 * mins):
                slot.w_progress = now
        slot.cpu, slot.w_log, slot.w_last = cur, size, now
        stall = min(float(slot.job.get("stallMin") or self.perLane("stallMin", slot.lane, 25)), 120.0)
        idle = (now - slot.w_progress) / 60
        if idle >= stall:
            return "stalled", (f"stuck: no new log output and no CPU or disk work in its {len(tree)} process(es) for "
                               f"{idle:.0f} min (limit {stall:g} min)")
        free = pcqAvailRamGb()
        if slot.lane == "build" and free is not None and free < float(self.cfg["ramLowGb"]):
            slot.low_ram_since = slot.low_ram_since or now
            low = (now - slot.low_ram_since) / 60
            if low >= float(self.cfg["ramStarveMin"]):
                return "ram-starved", (f"the PC was out of RAM (under {float(self.cfg['ramLowGb']):g} GB available) for "
                                       f"{low:.0f} min while it ran: a build paging to disk crawls for hours")
        else:
            slot.low_ram_since = None
        return None

    def retryOrFinish(self, job, path, status, reason, log=None, **extra):
        """A job the watchdog stopped goes back in the queue once (retryDelayMin later); else it is finished."""
        if status in RETRY_STATUSES and job.get("attempts", 1) < int(self.cfg["maxAttempts"]) and not job.get("noRetry"):
            later = datetime.now() + timedelta(minutes=float(self.cfg["retryDelayMin"]))
            opts = {"retryAfter": later.strftime("%Y-%m-%d %H:%M:%S"), "lastProblem": f"{status}: {reason}"}
            if status == "ram-starved":
                opts.update(ramWait=True, ramWaitUntil=(later + timedelta(minutes=float(self.cfg["ramWaitMaxMin"])))
                            .strftime("%Y-%m-%d %H:%M:%S"))
            job.setdefault("problems", []).append(f"{pcqNow()} {status}: {reason}")
            self.requeue(job, path, **opts)
            self.log(f"{job['id']}: {status}, back in the queue for one retry at {opts['retryAfter'][11:16]}")
            self.problem(job["id"], f"{status}: {reason}. Killed; retry at {opts['retryAfter'][11:16]}")
            return
        if reason:
            extra["reason"] = reason
            self.problem(job["id"], f"{status}: {reason}" + (" (no more retries)" if status in RETRY_STATUSES else ""))
        self.finish(job, path, status, log=log, **extra)

    def poll(self, key):
        """Checks a slot's running job: finished, cancelled, over time or stuck. True when the slot is free again."""
        slot = self.slots[key]
        if slot is None:
            return True
        lane = slot.lane
        status, code, reason = None, None, None
        ids = [slot.job["id"]] + [j["id"] for j, _ in slot.members]
        if slot.adopt_pid:
            if any(self.cancelled(i) for i in ids):
                status = "cancelled"
            elif not pcqProcessAlive(slot.adopt_pid):
                code = slot.exit_watch.code() if slot.exit_watch else None
                status = "ended" if code is None else self.exitStatus(slot, code)
        elif slot.proc is None:
            status, reason = "failed", "the command could not be started (see the log)"
        else:
            code = slot.proc.poll()
            if code is not None:
                status = self.exitStatus(slot, code)
            elif any(self.cancelled(i) for i in ids):
                status = "cancelled"
        if status is None:
            if time.time() - slot.begun > slot.timeout_min * 60:
                status, reason = "timeout", (f"still running after {slot.timeout_min:.0f} min, the most a {lane}-lane "
                                             "job may run")
            else:
                status, reason = self.watch(slot) or (None, None)
        if status is None:
            return False
        if status in ("cancelled", "timeout") + RETRY_STATUSES:
            got = self.stopSlot(slot)
            code = got if slot.proc is not None else code
        if slot.exit_watch:
            slot.exit_watch.close()
        self.killLeftovers(slot)
        self.jobLog(slot, (f"== watchdog: {reason}\n" if reason and status != "failed" else "")
                    + (f"== paused for the night at {pcqNow()}; resumes at {pcqNextResume(self.cfg)[11:16]}\n"
                       if status == "paused" else f"== {status} (exit {code}) at {pcqNow()}\n"))
        if slot.log and not slot.log.closed:
            slot.log.close()
        if key == "build":
            self.noteQuickFail(status, time.time() - slot.begun)
        if slot.members:
            self.finishBatch(slot, status, code, reason)
        elif status == "paused":
            self.pause(slot.job, slot.run_path)
        elif slot.adopt_pid and status == "ended":
            self.finish(slot.job, slot.run_path, status, note="ran across a runner switch: exit code unknown, "
                        "check its own result files and the log")
        else:
            self.retryOrFinish(slot.job, slot.run_path, status, reason, exitCode=code)
        self.slots[key] = None
        return True

    def exitStatus(self, slot, code):
        if code == PAUSE_EXIT and pcqPauseEnv(self.cfg, slot.job) and pcqInQuietHours(self.cfg):
            return "paused"
        return "ok" if code == 0 else "failed"

    def noteQuickFail(self, status, seconds):
        """Backoff: when build-lane jobs keep failing within seconds (main itself does not compile, the engine is
        missing...), the runner raced through every queued PR test, one failure every 10 s. After quickFailsBeforeHold
        such failures in a row the build lane pauses, 2 min doubling up to 30; any job that passes or runs longer
        resets it."""
        if status == "failed" and seconds < float(self.cfg.get("quickFailSeconds", 120)):
            self.quick_fails += 1
        else:
            self.quick_fails = 0
            self.build_hold_until = 0.0
            return
        over = self.quick_fails - int(self.cfg.get("quickFailsBeforeHold", 3))
        if over >= 0:
            mins = min(30.0, 2.0 * 2 ** over)
            self.build_hold_until = time.time() + mins * 60
            self.log(f"build lane: {self.quick_fails} jobs in a row failed within seconds; pausing it {mins:.0f} min")

    def finishBatch(self, slot, status, code, reason=None):
        """Each PR test in a batch gets the result prtest.py wrote for it; 'requeue' sends it back to run alone,
        'rebatch' back to the queue as it was (its batch failed in another PR's files)."""
        log = self.root / "logs" / f"{slot.job['id']}.log"
        for job, rp in slot.members:
            res = pcqRead(self.root / "results" / f"{job['id']}.json") or {}
            if status == "cancelled" and not res:
                res = {"status": "cancelled", "note": "cancelled while it ran"}  # quiet: no PR comment
            if status in RETRY_STATUSES + ("timeout",) and not res:
                self.retryOrFinish(job, rp, status, reason, log=log, exitCode=code, batch=slot.job["id"])
                continue
            st = res.pop("status", None) or ("failed" if status == "ok" else status)
            if st == "paused" or (status == "paused" and not res):
                self.pause(job, rp, slot.job["id"])
                continue
            if st in ("requeue", "rebatch"):  # one PR per run: never rerun, it is that PR's own result
                st = "failed"
            self.finish(job, rp, st, log=log, exitCode=code, batch=slot.job["id"], **res)

    def loop(self):
        if not self.takeLock():
            print("another runner is already running")
            return 0
        try:
            self.log(f"runner started (pid {os.getpid()}, version {RUNNER_VERSION}, slots {', '.join(self.slots)})")
            self.recover()
            if not self.once:
                self.startupRepair()
            self.tidy()
            if not self.once:
                pcqStartConsoleHider(lambda: self.cfg)
                if IS_WIN:
                    try:
                        how = pcqInstallUserCustomize()
                    except OSError as e:
                        how = f"failed ({e})"
                    self.log(f"usercustomize.py (hidden job consoles): {how}")
                    if how.startswith(("foreign", "failed")):
                        self.problem("-", f"usercustomize.py not installed: {how}; job consoles may pop up")
            while True:
                self.cfg = pcqSettings(self.root)
                self.syncSlots()
                for key in list(self.slots):
                    self.poll(key)
                if not self.once:
                    self.addDaily()
                    self.lineWatch()
                busy = any(self.slots.values())
                # Running jobs, build lane included, keep running across a self-update: the new runner adopts them by
                # pid (recover). Waiting for an idle build lane kept the v12 pop-up fix off the PC for hours behind
                # back-to-back PR tests (sneed 2026-12-17), so a new runner goes in whatever is running.
                if not self.once and self.selfUpdate():
                    self.restart_after = True
                    break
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
                if self.skipLight(pending):
                    pending = self.pendingJobs()
                self.mainCheck(pending)
                if not self.once:
                    self.lightSweep()
                pending = self.pendingJobs()
                notes = []
                for key in list(self.slots):
                    lane = pcqSlotLane(key)
                    if self.slots[key] is not None:
                        notes.append(f"{key}: running {self.slots[key].job['id']}")
                        continue
                    if key != lane:  # an extra side slot: only with RAM to spare, and quietly when there's none
                        if not any(self.laneOf(j) == lane for j, _ in pending):
                            continue
                        free = pcqAvailRamGb()
                        if free is not None and free < float(self.cfg.get("sideExtraRamGb", 6)):
                            notes.append(f"{key}: waiting: {free:.1f} GB RAM free")
                            continue
                    if lane == "build" and time.time() < self.build_hold_until:
                        notes.append(f"build: paused until {datetime.fromtimestamp(self.build_hold_until):%H:%M} "
                                     f"after {self.quick_fails} quick failures in a row")
                        continue
                    picked, why, members = self.pick(lane, pending)
                    if picked:
                        self.blocked.pop(lane, None)
                        self.start(key, picked[0], picked[1], members)
                        notes.append(f"{key}: running {self.slots[key].job['id']}")
                        pending = self.pendingJobs()
                    elif why and key == lane:
                        notes.append(f"{lane}: waiting: {why}")
                        self.noteBlocked(lane, why)
                        if self.once:
                            first = [j for j, _ in pending if self.laneOf(j) == lane][0]
                            print(f"{first['id']}: {why}")
                alarm = self.mergeWatch(pending)
                if alarm:
                    notes.append(alarm)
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
        if self.restart_after:
            pcqKickRunner()  # the task starts the new copy now (it would anyway within 15 min)
        return 0

    def mergeWatch(self, pending):
        """Counts PC-hours time in which PR tests wait and none runs; past mergeStallMin it is reported once (problems.log)
        and shown in the status line. Running jobs are never touched: a long batch that is running resets the count."""
        now = time.time()
        dt = min(now - getattr(self, "mw_last", now), 600)
        self.mw_last = now
        waiting = [j for j, _ in pending if j.get("kind") == "prtest"]
        testing = any(s and (s.members or s.job.get("kind") == "prtest") for s in self.slots.values())
        if not waiting or testing:
            self.mw_stall, self.mw_told = 0.0, False
            return ""
        if pcqInQuietHours(self.cfg):
            return ""
        self.mw_stall = getattr(self, "mw_stall", 0.0) + dt
        if self.mw_stall < float(self.cfg.get("mergeStallMin", 180)) * 60:
            return ""
        msg = (f"merge watch: {len(waiting)} PR test(s) waiting and none has run for {int(self.mw_stall // 60)} min of "
               f"PC hours (build lane busy with other work or blocked)")
        if not getattr(self, "mw_told", False):
            self.problem("merge watch", msg)
            self.mw_told = True
        return msg

    def noteBlocked(self, lane, why):
        """A lane blocked by something outside the queue (update.lock, an editor, Blender) for an hour goes in problems.log."""
        if why.startswith("quiet hours"):
            self.blocked.pop(lane, None)
            return
        key = why.split(":")[0]
        cur = self.blocked.get(lane)
        if cur is None or cur[2] != key:
            cur = [time.time(), False, key]
        if not cur[1] and time.time() - cur[0] > 3600:
            self.problem(f"{lane} lane", f"blocked for over an hour by something outside the queue: {why}")
            cur[1] = True
        self.blocked[lane] = cur

    def selfUpdate(self):
        """The installed runner follows origin/main: every selfUpdateEveryMin, whatever runs (running jobs are
        adopted by pid), it fetches main in the game folder, and if main's runner files differ and are not an older version, it runs main's selftest, installs them
        and stops, so the task starts the new copy. True when it did. Never from a repository checkout."""
        here = Path(__file__).resolve().parent
        if not self.cfg.get("selfUpdate") or not IS_WIN or here != Path(self.cfg["installDir"]).resolve():
            return False
        if time.time() - self.last_selfcheck < float(self.cfg["selfUpdateEveryMin"]) * 60:
            return False
        self.last_selfcheck = time.time()
        repo = self.cfg["selfUpdateRepo"]
        try:
            run = dict(capture_output=True, timeout=180, creationflags=0x08000000)
            subprocess.run(["git", "-C", repo, "fetch", "--quiet", "origin", "main:refs/remotes/origin/main"], **run)
            new = {}
            for f in RUNNER_FILES:
                r = subprocess.run(["git", "-C", repo, "show", f"origin/main:tools/pcqueue/{f}"], **run)
                if r.returncode != 0:
                    return False
                new[f] = r.stdout
        except (OSError, subprocess.TimeoutExpired):
            return False
        m = re.search(rb"^RUNNER_VERSION = (\d+)", new["pcqueue.py"], re.M)
        if not m or int(m.group(1)) < RUNNER_VERSION:
            return False
        if all((here / f).exists() and (here / f).read_bytes().replace(b"\r\n", b"\n") == new[f].replace(b"\r\n", b"\n")
               for f in RUNNER_FILES):
            return False
        stage = here / "next"
        stage.mkdir(exist_ok=True)
        for f, data in new.items():
            (stage / f).write_bytes(data)
        try:
            r = subprocess.run([sys.executable, str(stage / "pcqueue.py"), "selftest"], capture_output=True, text=True,
                               timeout=600, creationflags=0x08000000)
            ok = r.returncode == 0
            out = (r.stdout + r.stderr)[-1500:]
        except (OSError, subprocess.TimeoutExpired) as e:
            ok, out = False, str(e)
        sha = m.group(0).decode()
        if not ok:
            if self.selftest_failed != new["pcqueue.py"]:
                self.selftest_failed = new["pcqueue.py"]
                self.problem("-", "main's new runner failed its selftest; this runner stays. " + out.replace("\n", " | ")[-600:])
            return False
        for f in RUNNER_FILES:
            if (here / f).exists():
                shutil.copy2(here / f, here / (f + ".prev"))
            os.replace(stage / f, here / f)
        self.log(f"self-update: installed the runner from origin/main ({sha}, selftest passed); restarting")
        return True


# ---------------------------------------------------------------- selftest (run on the PC before a runner is installed)

def pcqSelftest(say=print):
    """Runs a small queue in a temp folder with second-scale limits: a normal job, a silent stuck job (stopped, retried
    once, stopped again), a stuck job with a child process (whole tree killed) and a job that leaves a process behind
    (killed). Returns a list of failures (empty: all good)."""
    bad = []
    snap = pcqSnapshot()
    if not snap or os.getpid() not in snap:
        bad.append("can't read the process list")
    elif pcqAvailRamGb() is None:
        bad.append("can't read free RAM")
    for want in (0, 7) if IS_WIN else ():  # a job taken over from another runner: its exit code stays readable
        child = subprocess.Popen([sys.executable, "-c", f"import sys, time; time.sleep(1); sys.exit({want})"])
        watch = PcqExitWatch(child.pid)
        early = watch.code()
        child.wait()
        child._handle.Close()  # nobody else holds the process any more
        got = watch.code()
        watch.close()
        if early is not None or got != want:
            bad.append(f"exit code of a taken-over job: {early} while it ran, then {got} instead of {want}")
    with tempfile.TemporaryDirectory() as tmp:
        root = pcqDirs(tmp)
        (root / "settings.json").write_text(json.dumps({
            "lockFiles": [], "busyProcesses": [], "quietStart": "00:00", "quietEnd": "00:00", "pollSeconds": 0.2,
            "watchSeconds": 0.5, "stallMin": {"build": 0.08, "side": 0.08}, "retryDelayMin": 0, "daily": [],
            "leftoverKill": ["*"], "selfUpdate": False, "sideSlots": 3, "sideExtraRamGb": 0}), encoding="utf-8")
        py = sys.executable
        pidf = Path(tmp) / "child.pid"
        leftf = Path(tmp) / "left.pid"
        spawn = ("import subprocess, sys, time, pathlib; c = subprocess.Popen([sys.executable, '-c', "
                 "'import time; time.sleep(120)']); pathlib.Path(r'%s').write_text(str(c.pid)); ")
        jobs = {
            "ok": pcqMakeJob(root, "ok", [py, "-c", "print('selftest ok')"], tmp),
            "stuck": pcqMakeJob(root, "stuck", [py, "-c", "import time; time.sleep(120)"], tmp),
            "tree": pcqMakeJob(root, "tree", [py, "-c", spawn % pidf + "time.sleep(120)"], tmp, noRetry=True),
            "left": pcqMakeJob(root, "left", [py, "-u", "-c", spawn % leftf +
                                              "[print(i, flush=True) or time.sleep(0.4) for i in range(8)]"], tmp),
        }
        # Three side jobs of one thread marked parallel run at once; a fourth without "parallel" waits for them.
        tick = "import time; [print(i, flush=True) or time.sleep(0.3) for i in range(10)]"
        for i in range(3):
            jobs[f"side{i}"] = pcqMakeJob(root, f"side{i}", [py, "-u", "-c", tick], tmp, lane="side", tag="sidetest",
                                          parallel=True)
        jobs["sideserial"] = pcqMakeJob(root, "sideserial", [py, "-u", "-c", tick], tmp, lane="side", tag="sidetest")
        for j in jobs.values():
            os.utime(root / "pending" / f"{j['id']}.json", (0, 0))
        t0 = time.time()
        Runner(root, once=True).loop()
        res = {k: pcqRead(root / "done" / f"{j['id']}.json") or {} for k, j in jobs.items()}
        say(f"selftest queue ran in {time.time() - t0:.0f} s: " + ", ".join(f"{k} {r.get('status')}" for k, r in res.items()))
        if res["ok"].get("status") != "ok" or "selftest ok" not in res["ok"].get("logTail", ""):
            bad.append(f"plain job: {res['ok'].get('status')}")
        if res["stuck"].get("status") != "stalled" or res["stuck"].get("attempts") != 2 or not res["stuck"].get("reason"):
            bad.append(f"stuck job: {res['stuck'].get('status')} after {res['stuck'].get('attempts')} attempt(s)")
        if res["tree"].get("status") != "stalled":
            bad.append(f"stuck job with a child: {res['tree'].get('status')}")
        if res["left"].get("status") != "ok":
            bad.append(f"job leaving a process: {res['left'].get('status')}")
        side = [res[f"side{i}"] for i in range(3)]
        if any(r.get("status") != "ok" for r in side + [res["sideserial"]]):
            bad.append("side jobs: " + ", ".join(str(r.get("status")) for r in side + [res["sideserial"]]))
        elif max(r["started"] for r in side) >= min(r["finished"] for r in side):
            bad.append("side jobs marked parallel did not run at the same time")
        elif res["sideserial"]["started"] < max(r["finished"] for r in side):
            bad.append("a side job of the same thread without parallel started before the others ended")
        time.sleep(1)
        for name, f in (("child of a stuck job", pidf), ("process left behind", leftf)):
            try:
                pid = int(f.read_text())
            except (OSError, ValueError):
                bad.append(f"{name}: never started")
                continue
            if pcqProcessAlive(pid):
                bad.append(f"{name} (pid {pid}) still running")
                pcqKillPids({pid: (pcqSnapshot() or {}).get(pid, (0, None))[1]})
        if pcqPrWeight(["game/Source/Rim3D/X.cpp", "BACKLOG.md"]) != "light" or pcqPrWeight(
                ["tools/art_steps.json"]) != "heavy":
            bad.append("PR weight")
        if pcqPrWeight(["tools/makehuman/grow_hair.py"], ("tools/makehuman/*.py",)) != "heavy":
            bad.append("PR weight from art step inputs")
        if not pcqOneOffTest("abc123-test2", ["powershell", "-File", "x.ps1"]) or pcqOneOffTest(
                "abc123-neon", ["powershell", "-File", "neon.ps1"]) or pcqOneOffTest("x-test", ["a"], "side"):
            bad.append("one-off test detection")
        # Build-lane order: game updates (runner v17), PR tests, then fresh jobs, then stale ones.
        now = time.time()
        old = time.strftime("%Y%m%d-%H%M%S", time.localtime(now - 30 * 3600))
        new = time.strftime("%Y%m%d-%H%M%S", time.localtime(now - 600))
        order = sorted([{"id": f"{old}-aaaaaa-test"}, {"id": f"{new}-bbbbbb-art"}, {"id": f"{old}-cccccc-update",
                         "kind": "game-update"}, {"id": f"{old}-eeeeee-test", "kind": "prtest", "weight": "heavy"},
                        {"id": f"{new}-dddddd-test", "kind": "prtest", "weight": "light"}],
                       key=lambda j: pcqBuildRank(j, 18, now))
        if [j["id"].split("-", 2)[2] for j in order] != ["cccccc-update", "dddddd-test", "eeeeee-test", "bbbbbb-art",
                                                          "aaaaaa-test"]:
            bad.append("build lane order: " + ", ".join(j["id"] for j in order))
        bad += pcqPauseSelftest(root)
        probs = pcqTail(root / "problems.log", 50)
        if probs.count("stalled") < 3 or "left processes running" not in probs:
            bad.append("problems.log is missing lines: " + probs.replace("\n", " | ")[-400:])
    return bad


def pcqPauseSelftest(root):
    """Night pause (runner v18): due only inside the window, paused job back in line first and held until 09:00, a
    killed job with finished pieces requeued to redo only its unfinished piece, nothing in problems.log."""
    bad = []
    env = {"PCQUEUE_PAUSE_AT": "22:45", "PCQUEUE_RESUME_AT": "09:00"}
    at = datetime(2026, 12, 18, 22, 44)
    if pcqPauseDue(at, env) or not pcqPauseDue(at.replace(minute=46), env) or not pcqPauseDue(
            at.replace(day=19, hour=3), env) or pcqPauseDue(at.replace(hour=9, minute=0), env) or pcqPauseDue(at, {}):
        bad.append("pause window")
    if pcqNextResume({"quietEnd": "09:00"}, at) != "2026-12-19 09:00:00":
        bad.append("resume time")
    if pcqPauseEnv({"quietStart": "22:45", "quietEnd": "09:00", "nightPause": False}, {}) or pcqPauseEnv(
            {"quietStart": "22:45", "quietEnd": "09:00"}, {"anytime": True}):
        bad.append("off switch / anytime jobs still pause")
    r = Runner(root, once=True)
    job = pcqMakeJob(root, "pausetest", ["x"], None)
    src = root / "pending" / f"{job['id']}.json"
    run = root / "running" / src.name
    os.replace(src, run)
    pc = PcqPieces(root, job["id"])
    pc.done("compile")
    pc.done("art")
    before = pcqTail(root / "problems.log", 200)
    r.pause(dict(job, attempts=1), run)
    back = pcqRead(src) or {}
    if back.get("pausedAfter") != 2 or not back.get("resumeAfter") or run.exists() or back.get("attempts"):
        bad.append(f"paused job not back in line: {back}")
    elif not r.retryHold(back).startswith("paused after part 2") or pcqBuildRank(back, 18) != -2:
        bad.append("paused job not held until morning or not first in line")
    if not PcqPieces(root, job["id"]).has("art"):
        bad.append("pieces lost on pause")
    os.replace(src, run)
    pcqWrite(run, dict(back, attempts=2, pid=0))
    r.recover()
    again = pcqRead(src) or {}
    if again.get("recoveries") != 1:
        bad.append("killed job with finished pieces was not queued again")
    if pcqTail(root / "problems.log", 200) != before:
        bad.append("a pause wrote to problems.log")
    r.finish(again, src, "cancelled")
    if (root / "pieces" / f"{job['id']}.json").exists():
        bad.append("pieces file left after the job finished")
    return bad


def cmdSelftest(a):
    bad = pcqSelftest()
    for b in bad:
        print("FAIL: " + b)
    print("selftest " + ("FAILED" if bad else "passed") + f" (runner version {RUNNER_VERSION})")
    sys.exit(1 if bad else 0)


def main(argv=None):
    ap = argparse.ArgumentParser(prog="pcqueue", description=__doc__.split("\n\n")[0])
    ap.add_argument("--dir", default=os.environ.get("RIM3D_PCQUEUE", DEFAULT_DIR), help="queue folder")
    sub = ap.add_subparsers(dest="what", required=True)
    p = sub.add_parser("add", help="queue a job; prints its id")
    p.add_argument("--name", required=True)
    p.add_argument("--allow-oneoff", action="store_true", help="a test job that is not a PR test (see `test`)")
    p.add_argument("--cwd", default=None, help="working folder (default: the runner's)")
    p.add_argument("--timeout", type=float, default=None, help="minutes before it is stopped (default 240)")
    p.add_argument("--anytime", action="store_true", help="may start in the quiet hours (23:30 to 09:00)")
    p.add_argument("--light", action="store_true", help="don't wait for update.lock / Unreal / Blender")
    p.add_argument("--shell", action="store_true", help="run the words as one cmd.exe line (pipes, &&)")
    p.add_argument("--thread", default=None, help="who queued it (free text)")
    p.add_argument("--lane", choices=["build", "side"], default=None,
                   help="side: only waits on the cloud (Neon, Codex/Astra), runs beside builds (default: guessed)")
    p.add_argument("--after", nargs="*", default=None, help="job ids that must end first")
    p.add_argument("--parallel", action="store_true",
                   help="side lane: may run beside the same thread's other side jobs (they wait for each other otherwise)")
    p.add_argument("cmd", nargs=argparse.REMAINDER)
    p.set_defaults(fn=cmdAdd)
    p = sub.add_parser("test", help="put a PR in the PC's PR test line (same as backlog.py add)")
    p.add_argument("--branch", required=True)
    p.add_argument("--pr", type=int, default=None)
    p.add_argument("--smokes", default="", help="smoke tests, comma separated; use ; to separate when a test has "
                   "arguments, e.g. 'gunrange -GunRangeOnly=bows;melee'")
    p.add_argument("--merge", action="store_true", help="on a pass: merge once GitHub's checks are green, then update the game")
    p.add_argument("--require", nargs="*", default=None, help="files that must exist on the PC before it merges")
    p.add_argument("--solo", action="store_true", help="(kept for old callers: every PR test runs alone now)")
    p.add_argument("--no-art", action="store_true", help="don't run the branch's art steps in the warm copy")
    p.add_argument("--retry-of", default=None, metavar="OLD_ID",
                   help="the failed test's job id: a retry of a fixed PR keeps the original job's place in line")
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
    p = sub.add_parser("selftest", help="check the watchdog on this PC in a temp queue (about 30 s)")
    p.set_defaults(fn=cmdSelftest)
    p = sub.add_parser("run", help="the runner (started by the logon task)")
    p.add_argument("--once", action="store_true", help="run what can run now, then stop (tests)")
    p.set_defaults(fn=lambda a: sys.exit(Runner(a.dir, a.once).loop()))
    a = ap.parse_args(argv)
    a.fn(a)


if __name__ == "__main__":
    main()
