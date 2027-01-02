#!/usr/bin/env python3
"""Brings this copy of the game up to date in one go (docs/setup/update.md): pulls the newest main from GitHub, builds
the editor, then runs only the one-off art steps (tools/art_steps.json) whose inputs changed since they last ran here,
several at once where they don't depend on each other. CPU and priority are left to the build governor
(C:/Tools/BuildGovernor: about 85% CPU, 4 GB RAM kept free), so the updater itself sets no low priority or job caps.
tools/update-and-play.bat runs this and then starts the game on the title screen.

  python tools/update.py               pull, build, art steps
  python tools/update.py --list        show every art step and whether it would run, change nothing
  python tools/update.py --adopt       mark every art step as done for the files as they are now, run nothing
                                       (after the steps were run by hand)
  python tools/update.py --force hair-grow blood-art   run these steps even if nothing changed
  python tools/update.py --no-pull --no-build --offline   skip parts (offline: skip steps that need internet)
  python tools/update.py --build       compile even when only data or docs changed since the last build (the fast lane
                                       skips that compile: docs/setup/fastlane.md)
  python tools/update.py --jobs 1      one art step at a time (default: up to 4 Blender/Python steps beside one Unreal)

Exit code: 0 all done, 1 an art step failed (the game still runs, without that step's update), 2 the pull or the build
failed or the game is open, 3 the newest main failed its build + smoke check on the PC (the game stays as it is).

Run from a PC queue side-lane job (an art job that ends with an update), it first waits for the queue's build lane to be
free, then holds update.lock, which keeps the build lane waiting until the update is done.
"""

import argparse
import atexit
import ctypes
import fnmatch
import hashlib
import importlib.util
import json
import os
import queue
import shutil
import re
import subprocess
import sys
import threading
import time
from pathlib import Path


# Windows: never pop a console window for any child process (UnrealEditor-Cmd, UBT, Blender, git, powershell...).
if sys.platform == "win32" and not getattr(subprocess.Popen, "_rim3d_nowin", False):
    _popenInit = subprocess.Popen.__init__

    def _popenNoWindow(self, *a, **kw):
        kw["creationflags"] = kw.get("creationflags", 0) | 0x08000000  # CREATE_NO_WINDOW
        _popenInit(self, *a, **kw)

    subprocess.Popen.__init__ = _popenNoWindow
    subprocess.Popen._rim3d_nowin = True



def consolePython(exe=None):
    """The python.exe beside pythonw.exe. Art steps (mh_creator.py...) start blender.exe, a console program: under
    pythonw they have no console to share, so every Blender run opened a window that stole sneed's typing (2026-12-17).
    python.exe started with CREATE_NO_WINDOW gets a hidden console that Blender then shares."""
    exe = Path(exe or sys.executable)
    if exe.name.lower() == "pythonw.exe" and (exe.parent / "python.exe").exists():
        return str(exe.parent / "python.exe")
    return str(exe)


ROOT = Path(__file__).resolve().parent.parent
OWN_SOURCE = Path(__file__).resolve().read_bytes()  # what runs now; a pull may bring a newer one (newer_self)
OWN_TAG = hashlib.sha1(OWN_SOURCE.replace(b"\r\n", b"\n")).hexdigest()[:12]
STEPS_FILE = ROOT / "tools" / "art_steps.json"
PROJECT = ROOT / "game" / "Rim3D.uproject"
STATE_DIR = ROOT / "game" / "Saved" / "ArtSteps"
STAMPS_FILE = STATE_DIR / "stamps.json"
BUILD_STAMP = STATE_DIR / "build.json"  # the commit the last good compile here was made from (fast lane)
SOURCE_DIRS = [ROOT / "game" / "Source" / "Rim3DEditor", ROOT / "game" / "Source" / "Rim3D"]
DEFAULT_ENGINE = r"C:\Program Files\Epic Games\UE_5.8"
BLENDER_DIR = r"C:\Program Files\Blender Foundation"


def find_blender():
    """The BLENDER environment variable if it names a real file, else the newest installed Blender (so a Blender
    upgrade, e.g. 5.2 to 5.3, never silently stops the Blender art steps again, as it did 2026-12-14 to 12-17)."""
    env = os.environ.get("BLENDER")
    if env and Path(env).exists():
        return env
    found = []
    for exe in Path(BLENDER_DIR).glob("Blender */blender.exe"):
        try:
            found.append((tuple(int(x) for x in exe.parent.name.split()[1].split(".")), str(exe)))
        except (IndexError, ValueError):
            continue
    return max(found)[1] if found else (env or str(Path(BLENDER_DIR) / "Blender" / "blender.exe"))


DEFAULT_BLENDER = find_blender()


def carry_mpfb(blender):
    """The MakeHuman add-on (MPFB) was installed for Blender 5.2; a newer Blender has its own add-on folder. Copy it
    across once so the MakeHuman steps can enable it there (its data stays where 5.2 keeps it, mh_export.py)."""
    roaming = Path(os.environ.get("APPDATA", "")) / "Blender Foundation" / "Blender"
    version = re.sub(r"^Blender\s*", "", Path(blender).parent.name)
    source = roaming / "5.2" / "extensions" / "user_default" / "mpfb"
    target = roaming / version / "extensions" / "user_default" / "mpfb"
    if not version or version == "5.2":
        return
    import shutil
    if source.is_dir() and not target.exists():
        shutil.copytree(source, target, ignore=shutil.ignore_patterns("__pycache__"))
        say(f"copied the MakeHuman add-on (MPFB) from Blender 5.2 to Blender {version}")
    # Its user data too (the skins, eyebrows, eyes, clothes it loads, and its settings): a fresh add-on starts empty
    # and fails on the first asset ("Cannot load empty file name").
    user = Path("extensions") / ".user" / "user_default" / "mpfb"
    for part in ("data", "config"):
        old_dir = roaming / "5.2" / user / part
        new_dir = roaming / version / user / part
        if old_dir.is_dir() and not (new_dir.is_dir() and any(new_dir.iterdir())):
            shutil.copytree(old_dir, new_dir, dirs_exist_ok=True)
            say(f"copied MPFB's {part} from Blender 5.2 to Blender {version}")
# Folders outside the repo that steps name as {key} in their commands and raw folders.
PLACES = {
    "codex": os.environ.get("RIM3D_CODEX", os.path.expanduser(os.path.join("~", "OneDrive", "Documents", "ChatGPT", "Models", "Rim3D_Codex"))),
}
# Art steps at once. Unreal commandlets run one at a time (they share the project, its asset registry and the DDC, and
# each takes ~10 GB); Blender and Python steps (mostly one core each) run beside them, up to DEFAULT_JOBS, and only
# while RAM_RESERVE_GB stays free after their expected use (STEP_RAM_GB, or a step's own "ramGB").
DEFAULT_JOBS = max(1, min(4, (os.cpu_count() or 4) // 4))
RAM_RESERVE_GB = 4.0
STEP_RAM_GB = {"commandlet": 10.0, "blender": 3.0, "python": 1.5}
# Art cache (2026-12-16): a step with "cacheDirs" keeps the files it wrote there, keyed by its inputs and the keys of the
# steps it builds on, in ART_CACHE (shared by the game folder and the PC queue's warm test copy). When the same key
# comes up again (the warm copy testing a PR, then the game update after the merge), the files are copied back instead
# of running Blender again. RIM3D_ARTCACHE=off turns it off. The newest ART_CACHE_KEEP keys of each step are kept.
# A cacheDirs entry may be a glob (stumps-fit: .../Garments/Stump_*), and "cacheSkip" globs leave out files another
# step writes into the same folder (garments-fit skips the stumps), so two steps can share a folder and still run side
# by side without one's cache holding the other's files. "cacheSkipFrom" names the model lists (assets/*.json with a
# "prep" table) of other steps that write one folder a model into the same cacheDirs: their models are left out too.
ART_CACHE = Path(os.environ.get("RIM3D_ARTCACHE") or (ROOT.parent / "Rim3D-artcache"))
ART_CACHE_KEEP = 2


def say(*parts):
    print("[update]", *parts, flush=True)


# ---- The steps and their fingerprints ---------------------------------------------------------------------------

def load_play_only(path=STEPS_FILE):
    """art_steps.json "playFolderOnly": hand-made inputs under game/Saved that are not in Git and that no step makes
    (the mocap clips in game/Saved/Mocap). They exist only in sneed's game folder."""
    try:
        return list(json.loads(Path(path).read_text(encoding="utf-8")).get("playFolderOnly", []))
    except (OSError, ValueError):
        return []


def seed_play_only(rels, root=ROOT, play=None):
    """A test copy gets the play-only folders' files it lacks from the game folder (2026-12-21: test copies never had
    game/Saved/Mocap, so makehuman-clips emptied the game's animation clips in every copy and still passed). Files
    already here are never overwritten (a step in this copy may have remade them). Returns the number copied."""
    root, play = Path(root), Path(play or PLAY_FOLDER)
    if is_play_folder(root) or not play.is_dir():
        return 0
    n = 0
    for rel in rels:
        src = play / rel
        for dirpath, _, files in os.walk(src):
            for f in files:
                s = Path(dirpath) / f
                d = root / rel / s.relative_to(src)
                if d.exists():
                    continue
                try:
                    d.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(s, d)
                    n += 1
                except OSError as e:
                    say(f"could not copy {s} ({e})")
    return n


def relative_play_only(rels, root=ROOT):
    """The clip lists in the play-only folders (mixamo.json...) name files by absolute path, so a list copied from
    another folder points there (2026-12-22: 437 paths into the deleted C:\\Dev\\Rim3D-bodies failed sleep-poses,
    melee-clips and makehuman-clips). Any absolute path to a file under such a folder becomes relative to the repo (the
    commandlet reads relative paths from the repo root). Times kept; the first original kept as <file>.before-relative.
    Returns the number of files changed."""
    root = Path(root)
    n = 0
    for rel in rels:
        tail = re.escape(rel.replace("\\", "/").strip("/"))
        pattern = re.compile(r'"(?:[A-Za-z]:)?(?:/|\\\\)[^"]*?(?:/|\\\\)(' + tail.replace("/", r"(?:/|\\\\)") + r'(?:/|\\\\)[^"]*)"')
        for f in sorted((root / rel).rglob("*.json")) if (root / rel).is_dir() else []:
            try:
                text = f.read_text(encoding="utf-8")
            except (OSError, UnicodeDecodeError):
                continue
            new = pattern.sub(lambda m: '"' + re.sub(r"(?:\\\\)+", "/", m.group(1)) + '"', text)
            if new == text:
                continue
            st = f.stat()
            backup = f.with_name(f.name + ".before-relative")
            if not backup.exists():
                shutil.copy2(f, backup)
            f.write_text(new, encoding="utf-8")
            os.utime(f, ns=(st.st_atime_ns, st.st_mtime_ns))
            n += 1
    return n


def load_steps(path=STEPS_FILE):
    steps = json.loads(Path(path).read_text(encoding="utf-8"))["steps"]
    problems = check_steps(steps)
    if problems:
        raise SystemExit("tools/art_steps.json: " + "; ".join(problems))
    return steps


def check_steps(steps):
    """Names are unique, and 'after', 'coveredBy' and 'waitsFor' name steps earlier in the list."""
    problems = []
    seen = set()
    for step in steps:
        name = step.get("name")
        if not name or name in seen:
            problems.append(f"step name {name!r} missing or used twice")
        for key in ("after", "coveredBy", "waitsFor"):
            for other in step.get(key, []):
                if other not in seen:
                    problems.append(f"{name}: {key} {other!r} is not an earlier step")
        if not step.get("run"):
            problems.append(f"{name}: nothing to run")
        for command in step.get("run", []):
            if len([k for k in ("python", "blender", "commandlet") if k in command]) != 1:
                problems.append(f"{name}: each run entry needs exactly one of python, blender, commandlet")
        seen.add(name)
    return problems


def git_blobs(patterns, root=ROOT):
    """{path: blob id} for the files in Git matching the globs (Git's own ids: no file is read)."""
    if not patterns:
        return {}
    out = subprocess.run(["git", "ls-files", "-s", "--"] + [f":(glob){p}" for p in patterns], cwd=root,
                         capture_output=True, text=True, check=False).stdout
    blobs = {}
    for line in out.splitlines():
        meta, _, path = line.partition("\t")
        parts = meta.split()
        if len(parts) >= 2:
            blobs[path] = parts[1]
    return blobs


INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"/]+\.h)"', re.M)


def commandlet_sources(name, source_dirs=SOURCE_DIRS, root=ROOT):
    """The commandlet's own .cpp/.h and the project headers it includes (followed inside the editor module; a header
    of the game module is counted but not followed, so a commandlet does not depend on half the game)."""
    editor = source_dirs[0]
    if not (editor / f"{name}Commandlet.cpp").exists():
        # A plugin's own: its editor module, and the public headers beside it.
        for path in sorted((root / "game" / "Plugins").glob(f"*/Source/*/Private/{name}Commandlet.cpp")):
            editor = path.parent
            source_dirs = [editor, *sorted(editor.parents[1].glob("*/Public"))]
    found = []
    todo = [editor / f"{name}Commandlet.cpp", editor / f"{name}Commandlet.h"]
    while todo:
        path = todo.pop()
        if path in found or not path.exists():
            continue
        found.append(path)
        if path.parent != editor:
            continue
        for header in INCLUDE.findall(path.read_text(encoding="utf-8", errors="replace")):
            for folder in source_dirs:
                if (folder / header).exists():
                    todo.append(folder / header)
                    break
    return sorted(p.relative_to(root).as_posix() for p in found)


def expand(text, places=None):
    """{codex} and the like -> the folder (PLACES)."""
    for key, value in (PLACES if places is None else places).items():
        text = text.replace("{" + key + "}", value)
    return text


def raw_subdirs(step, root=ROOT):
    """A step's "rawSubdirsFrom": {"file": <repo json>, "key": <table>} names the only top-level folders of its raw
    folders it reads: the table's keys and their "from" and "sharedSlots" (codex_prep reads <Rim3D_Codex>/<Name>/ and a
    kit's shared maps, and nothing else). The rest of such a folder (Megascans, the Astra _backlog/_polish/_cloud work folders) changes all day and made the Codex
    chain (about 35 min) rerun in every PR test and game update (2026-12-21). None = list everything (also when the file
    can't be read: then the step reruns rather than being wrongly skipped)."""
    spec = step.get("rawSubdirsFrom")
    if not spec:
        return None
    try:
        table = json.loads((Path(root) / spec["file"]).read_text(encoding="utf-8"))[spec["key"]]
    except (OSError, ValueError, KeyError, TypeError):
        return None
    if not isinstance(table, dict):
        return None
    names = set(table)
    names.update(e[k] for e in table.values() if isinstance(e, dict) for k in ("from", "sharedSlots")
                 if isinstance(e.get(k), str))
    return names


def raw_named(step, folder, root=ROOT):
    """A step's "rawNamedIn": {<raw folder>: <repo json>}: of that raw folder it reads only the subfolders the JSON names in
    its paths ("<raw folder>/<Name>/..."). Many steps write their models side by side in assets/raw/codex, afresh each time
    they run: a step that listed the whole folder ran again after any of them (50 minutes in PR 733's test, 2026-12-26).
    With "rawSubdirsFrom" beside it the step reads both lists. None = list everything (also when the file can't be read or
    names none)."""
    file = (step.get("rawNamedIn") or {}).get(folder)
    if not file:
        return None
    try:
        text = (Path(root) / file).read_text(encoding="utf-8")
    except (OSError, ValueError):
        return None
    return set(re.findall(re.escape(folder) + r'/([^/"]+)', text)) or None


def raw_listing(folders, root=ROOT, only=None, skip=()):
    """Names, sizes and modified times of every file under the folders (downloads and Blender output, not in Git).
    only: the set of top-level subfolders to list (files right in the folder are always listed); None = all.
    skip: a step's "rawSkip", patterns of paths under the folder that it need not run again for, because another step brings
    them in (makehuman-bodies ran again, and all skins, hair and kin after it, whenever only a garment was fitted anew though
    makehuman-garments had just imported it: over two hours, PC 2026-12-30)."""
    rows = []
    for folder in folders:
        base = root / expand(folder)
        if not base.exists():
            rows.append(f"{folder}: missing")
            continue
        for dirpath, dirnames, filenames in os.walk(base):
            if only is not None and Path(dirpath) == base:
                dirnames[:] = [d for d in dirnames if d in only]
            dirnames.sort()
            for f in sorted(filenames):
                p = Path(dirpath) / f
                if skip and any(fnmatch.fnmatch(p.relative_to(base).as_posix(), pattern) for pattern in skip):
                    continue
                try:
                    st = p.stat()
                except OSError:
                    continue
                try:
                    name = p.relative_to(root).as_posix()
                except ValueError:  # a folder outside the repo ({codex})
                    name = p.relative_to(base).as_posix()
                rows.append(f"{folder}/{name} {st.st_size} {int(st.st_mtime)}")
    return rows


def input_part(path, key):
    """A step's "inputsPart": {<repo json>: <table>}: of that input it reads only this one table, so only the table counts
    (codex_prep.py reads "prep" of codex_art.json; the sky pack changed only its "buildings", and all 1,500 models, the guns
    and their followers were made again: 51 minutes, PC 2026-12-30). In the file's own order: the first model of a kit writes
    its shared maps. None = the whole file counts (also when it can't be read: rather once too often than wrongly skipped)."""
    try:
        table = json.loads(path.read_text(encoding="utf-8"))[key]
    except (OSError, ValueError, KeyError, TypeError):
        return None
    return f"{key} " + hashlib.sha256(json.dumps(table).encode()).hexdigest()


def fingerprint(step, root=ROOT, source_dirs=SOURCE_DIRS, blobs=None):
    """blobs: {path: blob id} in place of today's, for files the step lists (a step's fingerprint before a change)."""
    patterns = list(step.get("inputs", []))
    for command in step.get("run", []):
        if "commandlet" in command:
            patterns += commandlet_sources(command["commandlet"], source_dirs, root)
    if step.get("commandletSource"):
        patterns += commandlet_sources(step["commandletSource"], source_dirs, root)
    h = hashlib.sha256()
    h.update(json.dumps(step.get("run"), sort_keys=True).encode())
    found = git_blobs(sorted(set(patterns)), root)
    found.update({k: v for k, v in (blobs or {}).items() if k in found})
    for path, key in step.get("inputsPart", {}).items():
        part = input_part(Path(root) / path, key)
        if path in found and part is not None:
            found[path] = part
    for path, blob in sorted(found.items()):
        h.update(f"{path} {blob}\n".encode())
    only = raw_subdirs(step, root)
    for folder in step.get("raw", []):
        named = raw_named(step, folder, root)
        for row in raw_listing([folder], root, only if named is None else named | (only or set()), step.get("rawSkip", ())):
            h.update((row + "\n").encode())
    return h.hexdigest()


def load_stamps():
    try:
        return json.loads(STAMPS_FILE.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def save_stamps(stamps):
    STATE_DIR.mkdir(parents=True, exist_ok=True)
    STAMPS_FILE.write_text(json.dumps(stamps, indent=2, sort_keys=True), encoding="utf-8")


def plan(steps, stamps, prints, forced=(), have=lambda need: True, root=ROOT):
    """Decides each step in order. prints: {name: fingerprint}. Returns [(step, decision, why)] where decision is
    'run', 'skip' (up to date), 'covered' (an earlier step this update does its work), 'wait' (a need is missing) or
    'failed' (it failed last time on these same inputs). 'run' assumes every step before it succeeds; update() re-plans
    the rest after a failure."""
    running = set()
    out = []
    for step in steps:
        name = step["name"]
        stamp = stamps.get(name, {})
        why = None
        if name in forced:
            why = "asked for"
        elif stamp.get("done") != prints[name]:
            why = "first run here" if not stamp.get("done") else "its inputs changed"
        triggers = [a for a in step.get("after", []) if a in running]
        if not why and triggers:
            why = "after " + ", ".join(triggers)
        if not why and stamp.get("owed"):
            why = "after " + ", ".join(stamp["owed"]) + ", which ran in an update that stopped before this step"
        if not why:
            missing = [m for m in step.get("makes", []) if not (root / m).exists()]
            if missing:
                why = "missing " + missing[0]
        if not why:
            out.append((step, "skip", "up to date"))
            continue
        covered = [c for c in step.get("coveredBy", []) if c in running]
        if covered:
            out.append((step, "covered", "done by " + covered[0]))
            continue
        lacking = [n for n in step.get("needs", []) if not have(n)]
        if lacking:
            out.append((step, "wait", "needs " + ", ".join(lacking)))
            continue
        # A newer update.py may be the very fix (2026-12-26: five steps failed on the old one's fault and were never tried again).
        if name not in forced and stamp.get("failed") == prints[name] and stamp.get("failedBy") == OWN_TAG and not triggers and not stamp.get("owed"):
            out.append((step, "failed", f"failed last time on these inputs (see its log; --force {name} to retry)"))
            continue
        running.add(name)
        out.append((step, "run", why))
    return out


# ---- Running things -----------------------------------------------------------------------------------------------

RUNNING = set()  # the art step processes running now, stopped all together on Ctrl+C
RUNNING_LOCK = threading.Lock()
STOPPING = threading.Event()


def run_logged(cmd, log_path, cwd=ROOT):
    """Runs cmd with its output in log_path. Normal priority: the build governor lowers it when the PC is busy."""
    log_path.parent.mkdir(parents=True, exist_ok=True)
    with open(log_path, "w", encoding="utf-8", errors="replace") as log:
        log.write(" ".join(str(c) for c in cmd) + "\n\n")
        log.flush()
        proc = subprocess.Popen([str(c) for c in cmd], cwd=cwd, stdout=log, stderr=subprocess.STDOUT)
        with RUNNING_LOCK:
            RUNNING.add(proc)
        try:
            return proc.wait()
        finally:
            with RUNNING_LOCK:
                RUNNING.discard(proc)


UNREAL_GAP_S = 15  # an Unreal step starts at least this long after the last one ended
ZEN_RETRIES = 2
ZEN_WAIT_S = 30
ZEN_BUSY = "ZenServerState.cpp"  # with "!m_IsReadOnly": the cache service's state file still held by the editor before
_LAST_UNREAL_END = [0.0]


def zen_busy(log_path):
    """True when Unreal died at startup because the shared cache (Zen) state file was still held (2026-12-21, PR 715:
    makehuman-clips crashed 1 s after the previous step's editor had exited)."""
    try:
        text = Path(log_path).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return False
    return ZEN_BUSY in text and "m_IsReadOnly" in text


def run_unreal_logged(cmd, log_path, cwd=ROOT, sleep=time.sleep):
    """An Unreal commandlet: started UNREAL_GAP_S after the last one ended, and tried again (ZEN_RETRIES times, ZEN_WAIT_S
    apart) when it only died on the busy cache state, never on any other failure."""
    for attempt in range(ZEN_RETRIES + 1):
        wait = _LAST_UNREAL_END[0] + UNREAL_GAP_S - time.time()
        if wait > 0:
            sleep(wait)
        try:
            code = run_logged(cmd, log_path, cwd)
        finally:
            _LAST_UNREAL_END[0] = time.time()
        if code == 0 or code in INTERRUPTED_CODES or STOPPING.is_set() or not zen_busy(log_path):
            return code
        if attempt < ZEN_RETRIES:
            say(f"  Unreal's cache was still busy ({Path(log_path).name}): trying again in {ZEN_WAIT_S} s")
            sleep(ZEN_WAIT_S)
    return code


def stop_running():
    STOPPING.set()
    with RUNNING_LOCK:
        procs = list(RUNNING)
    for proc in procs:
        try:
            proc.kill()
        except OSError:
            pass


def command_line(command, engine, blender):
    if "python" in command:
        return [consolePython()] + [expand(a) for a in command["python"]]
    if "blender" in command:
        # Without this Blender ends "well" when its script crashed, and the step after it fails instead (PR 730, 2026-12-25).
        stop = [] if "--python-exit-code" in command["blender"] else ["--python-exit-code", "1"]
        return [blender] + stop + [expand(a) for a in command["blender"]]
    editor_cmd = Path(engine) / "Engine" / "Binaries" / "Win64" / "UnrealEditor-Cmd.exe"
    return [editor_cmd, PROJECT, f"-run={command['commandlet']}", "-unattended", "-nosplash"] + [expand(a) for a in command.get("args", [])]


LOCK_FILE = STATE_DIR / "update.lock"


def process_alive(pid):
    if pid <= 0:
        return False
    if os.name == "nt":
        out = subprocess.run(["tasklist", "/FI", f"PID eq {pid}", "/NH"], capture_output=True, text=True).stdout
        return str(pid) in out
    try:
        os.kill(pid, 0)
    except OSError:
        return False
    return True


STALE_LOCK_SECONDS = 6 * 3600


def is_updater(pid):
    """True if the process looks like an update (python), not some other program that reused a dead update's id."""
    if os.name == "nt":
        out = subprocess.run(["tasklist", "/FI", f"PID eq {pid}", "/NH"], capture_output=True, text=True).stdout
        return "python" in out.lower()
    try:
        return b"update" in Path(f"/proc/{pid}/cmdline").read_bytes()
    except OSError:
        return True


def update_holder():
    """The process id of another update that is running now (it holds update.lock), or 0. A lock whose owner is dead,
    is not a python process (the id was reused), or is over 6 h old is stale: it is removed, with one printed line."""
    try:
        pid = int(LOCK_FILE.read_text(encoding="utf-8").split()[0])
        age = time.time() - LOCK_FILE.stat().st_mtime
    except (OSError, ValueError, IndexError):
        return 0
    if pid == os.getpid():
        return 0
    if process_alive(pid) and is_updater(pid) and age < STALE_LOCK_SECONDS:
        return pid
    if process_alive(pid):
        say(f"removing a stale update lock (process {pid} is not a running update)")
    return 0


def wait_for_other_update():
    """Another update (a click on update-and-play, or one Claude started after a merge) is rewriting the art: starting
    the game now would load half-written pictures (the grey checkerboard fire of 2026-12-04), so wait it out."""
    pid = update_holder()
    if not pid:
        return
    say("another update is still running (making the newest art); waiting for it to finish before going on...")
    waited = 0
    while process_alive(pid):
        time.sleep(10)
        waited += 10
        if waited % 120 == 0:
            say(f"  still updating ({waited // 60} min so far)")
    say("the other update has finished")


def take_lock():
    """Holds update.lock for this update, waiting for any other one that holds it. The file is made only if it isn't
    there (one step, so two updates started together can't both take it: 2026-12-04 three ran at once); a lock left by
    an update that died is taken over."""
    STATE_DIR.mkdir(parents=True, exist_ok=True)
    while True:
        try:
            fd = os.open(str(LOCK_FILE), os.O_CREAT | os.O_EXCL | os.O_WRONLY)
        except FileExistsError:
            if update_holder():
                wait_for_other_update()
                continue
            # Ours from before, or one whose update died: clear it and try again.
            try:
                LOCK_FILE.unlink()
            except OSError:
                time.sleep(1)
            continue
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write(f"{os.getpid()} {time.strftime('%Y-%m-%d %H:%M:%S')}\n")
        return


def queue_dir():
    return Path(os.environ.get("PCQUEUE_DIR") or os.environ.get("RIM3D_PCQUEUE")
                or Path(PLAY_FOLDER) / "game" / "Saved" / "PcQueue")


def build_lane_job(qdir=None):
    """The PC queue's running build-lane job (a PR test batch, an update, a main check), or None."""
    me = os.environ.get("PCQUEUE_JOB")
    for p in sorted((qdir or queue_dir()).joinpath("running").glob("*.json")):
        try:
            j = json.loads(p.read_text(encoding="utf-8-sig"))
        except (OSError, ValueError):
            continue
        if j.get("id") != me and (j.get("batch") or j.get("lane") == "build"):
            return j.get("id") or p.stem
    return None


def queue_note(text):
    """A line in this queue job's own log too (its watchdog sees a job that prints nothing for long as stuck)."""
    job, qdir = os.environ.get("PCQUEUE_JOB"), os.environ.get("PCQUEUE_DIR")
    if job and qdir:
        try:
            with open(Path(qdir) / "logs" / f"{job}.log", "a", encoding="utf-8") as f:
                f.write(f"{time.strftime('%H:%M:%S')} update.py: {text}\n")
        except OSError:
            pass


def take_lock_after_build_lane(sleep=time.sleep):
    """Side-lane queue jobs (art that ends with an update): wait until the build lane is free, then hold update.lock
    (the build lane waits for it). If a build job slipped in meanwhile, let go and wait again."""
    waited = 0
    while True:
        busy = build_lane_job()
        if not busy:
            take_lock()
            busy = build_lane_job()
            if not busy:
                return waited
            release_lock()
        if waited % 300 == 0:
            msg = f"waiting for the PC queue's build lane ({busy}) before updating ({waited // 60} min so far)"
            say(msg)
            queue_note(msg)
        sleep(30)
        waited += 30


def main_known_bad():
    """The failed main check (PC queue main-health.json) that the newest main still contains, or None."""
    try:
        h = json.loads((queue_dir() / "main-health.json").read_text(encoding="utf-8-sig"))
    except (OSError, ValueError):
        return None
    last = h.get("last") or {}
    if last.get("ok") is not False or not last.get("sha") or os.environ.get("RIM3D_ALLOW_BAD_MAIN"):
        return None
    if subprocess.run(["git", "fetch", "--quiet", "origin", "main"], cwd=ROOT).returncode != 0:
        return None
    r = subprocess.run(["git", "merge-base", "--is-ancestor", last["sha"], "FETCH_HEAD"], cwd=ROOT,
                       capture_output=True)
    return last if r.returncode == 0 else None


REFUSED = "refused"
PAUSE_EXIT = 75  # the PC queue's night pause (tools/pcqueue/pcqueue.py PAUSE_EXIT)


def pause_due(now=None):
    """The PC queue's night pause (sneed 2026-12-18): a queue job past PCQUEUE_PAUSE_AT (22:45) finishes the compile or
    art steps it is on and starts no new one; the queue runs it again at PCQUEUE_RESUME_AT (09:00) and the stamps make
    it go on from the next step. Outside the queue (update-and-play) these are not set: never pauses."""
    a, b = os.environ.get("PCQUEUE_PAUSE_AT"), os.environ.get("PCQUEUE_RESUME_AT")
    if not a or not b:
        return False
    try:
        a = [int(x) for x in a.split(":")]
        b = [int(x) for x in b.split(":")]
    except ValueError:
        return False
    now = now or time.localtime()
    t, start, end = now.tm_hour * 60 + now.tm_min, a[0] * 60 + a[1], b[0] * 60 + b[1]
    if start == end:
        return False
    return start <= t < end if start < end else (t >= start or t < end)


def piece_done(name):
    """One more finished part in the queue's pieces file (the queue then says "paused after part N")."""
    job, qdir = os.environ.get("PCQUEUE_JOB"), os.environ.get("PCQUEUE_DIR")
    if not job or not qdir or os.environ.get("PCQUEUE_PIECES") == "0":
        return
    path = Path(qdir) / "pieces" / f"{job}.json"
    try:
        st = json.loads(path.read_text(encoding="utf-8-sig"))
    except (OSError, ValueError):
        st = {}
    st.setdefault("done", []).append(name)
    st.setdefault("data", {})
    st["part"] = len(st["done"])
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        tmp = path.with_suffix(".json.part")
        tmp.write_text(json.dumps(st, indent=1), encoding="utf-8")
        os.replace(tmp, path)
    except OSError:
        pass


def release_lock():  # also run at exit, so a failed or interrupted update never leaves the lock
    try:
        if int(LOCK_FILE.read_text(encoding="utf-8").split()[0]) == os.getpid():
            LOCK_FILE.unlink()
    except (OSError, ValueError, IndexError):
        pass


def game_running():
    if os.name != "nt":
        return False
    out = subprocess.run(["tasklist", "/FI", "IMAGENAME eq UnrealEditor.exe", "/NH"], capture_output=True, text=True).stdout
    out += subprocess.run(["tasklist", "/FI", "IMAGENAME eq UnrealEditor-Cmd.exe", "/NH"], capture_output=True, text=True).stdout
    return "UnrealEditor" in out


def git(*args, check=True):
    say("git", " ".join(args))
    return subprocess.run(["git"] + list(args), cwd=ROOT, check=check).returncode


# sneed's one game folder (docs/setup/update.md). It must always be on main: on 2026-12-05 a thread left it on its test
# branch and updates quietly built that branch, missing the day's merges. Test copies live in other folders.
PLAY_FOLDER = os.environ.get("RIM3D_PLAY_FOLDER", r"C:\Dev\Rim3D")


def is_play_folder(root=None):
    return os.path.normcase(os.path.normpath(str(root or ROOT))) == os.path.normcase(os.path.normpath(PLAY_FOLDER))


def current_branch():
    return subprocess.run(["git", "rev-parse", "--abbrev-ref", "HEAD"], cwd=ROOT, capture_output=True, text=True).stdout.strip()


def back_to_main(branch):
    """Puts the play folder back on main. Changes in tracked files are stashed (named, so nothing is lost: `git stash
    list` shows them); the branch itself stays, so its commits are kept too. Returns False if it could not switch."""
    say(f"this is the game folder but it is on branch {branch}, not main: switching back to main")
    subprocess.run(["git", "checkout", "--", "game/Config/DefaultEngine.ini"], cwd=ROOT, check=False)
    dirty = subprocess.run(["git", "status", "--porcelain", "--untracked-files=no"], cwd=ROOT, capture_output=True,
                           text=True).stdout.strip()
    if dirty:
        label = f"update.py: changes left on {branch} {time.strftime('%Y-%m-%d %H:%M')}"
        if git("stash", "push", "-m", label, check=False) != 0:
            say("could not put the changes aside (see above); staying on this branch")
            return False
        say(f"  changes put aside in git stash: \"{label}\"")
    if git("checkout", "main", check=False) != 0:
        say("could not switch to main (see above); staying on this branch")
        return False
    return True


def pull(force_main=False):
    branch = current_branch()
    if branch != "main" and (force_main or is_play_folder()):
        if not back_to_main(branch):
            say("THE GAME FOLDER IS NOT ON MAIN: this update would miss the newest merges. Ask Claude to fix it.")
            return False
        branch = current_branch()
    if branch != "main":
        say(f"on branch {branch}, not main: not pulling (this is a test copy)")
        return True
    bad = main_known_bad()
    if bad:
        say(f"NOT UPDATING: main {bad['sha'][:8]} failed its build + smoke check on the PC ({bad.get('note', '')}); "
            "the game stays as it is until a newer main passes (the PC queue checks it and updates then)")
        return REFUSED
    # The editor writes a phone file-server token into DefaultEngine.ini when it runs; it is never wanted in Git.
    subprocess.run(["git", "checkout", "--", "game/Config/DefaultEngine.ini"], cwd=ROOT, check=False)
    before = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, capture_output=True, text=True).stdout.strip()
    if git("pull", "--ff-only", "--autostash", "origin", "main", check=False) != 0:
        say("could not pull the newest version (see above); carrying on with the version here")
        return False
    after = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, capture_output=True, text=True).stdout.strip()
    if before != after:
        subprocess.run(["git", "--no-pager", "log", "--oneline", f"{before}..{after}"], cwd=ROOT, check=False)
    else:
        say("already the newest version")
    return True


BUILD_GB_PER_ACTION = 6.0  # one compile job's RAM (cl.exe reached 8-9 GB on the old big unity files, 2026-12-15)
BUILD_RESERVE_GB = 4.0


def ram_actions(free_gb, per_action=BUILD_GB_PER_ACTION, reserve=BUILD_RESERVE_GB, most=12):
    """Compile jobs that fit in free RAM, so parallel cl.exe can't run the PC out of memory (it did 2026-12-15)."""
    if free_gb is None:
        return None
    return max(1, min(most, int((free_gb - reserve) // per_action)))


def build_command(engine, threads=None):
    """Compile jobs: --threads if given, else as many as fit in free RAM (the build governor still paces the CPU)."""
    build_bat = Path(engine) / "Engine" / "Build" / "BatchFiles" / "Build.bat"
    cmd = [build_bat, "Rim3DEditor", "Win64", "Development", f"-Project={PROJECT}", "-WaitMutex"]
    threads = threads or ram_actions(free_ram_gb())
    if threads:
        cmd.append(f"-MaxParallelActions={threads}")
    return cmd


BUILD_STEP = re.compile(r"\[(\d+)/(\d+)\]")
TICK_SECONDS = 15


def build_progress(log_text):
    """(n, m) from the last UBT '[n/m]' line of the build log, or None."""
    found = BUILD_STEP.findall(log_text)
    return (int(found[-1][0]), int(found[-1][1])) if found else None


def fmt_elapsed(seconds):
    seconds = int(seconds)
    return f"{seconds // 60}:{seconds % 60:02d}"


def progress_line(done, total, names, elapsed, compile_nm=None):
    """'Step 3 of 12 (25%), garments-fit + makehuman-clips, 4:05' (+ 'compiling 120/800 (15%)')."""
    shown = done + 1 if names and done < total else done
    pct = int(100 * done / total) if total else 100
    parts = [f"Step {min(shown, total)} of {total} ({pct}%)"]
    if names:
        parts.append(" + ".join(names))
    if compile_nm:
        n, m = compile_nm
        parts.append(f"compiling {n}/{m} ({int(100 * n / m) if m else 0}%)")
    parts.append(fmt_elapsed(elapsed))
    return ", ".join(parts)


def head_sha(root=ROOT):
    r = subprocess.run(["git", "rev-parse", "HEAD"], cwd=root, capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else None


def save_build_stamp(root=ROOT, stamp=None):
    sha = head_sha(root)
    if sha:
        path = Path(stamp or BUILD_STAMP)
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps({"sha": sha, "when": time.strftime("%Y-%m-%d %H:%M")}), encoding="utf-8")


def build_up_to_date(root=ROOT, stamp=None):
    """The fast lane (docs/setup/fastlane.md): None when the last good compile here was made from a commit and every file
    changed since then (committed or not) is one the Unreal build never reads (data, docs: tools/fastlane.py
    NO_COMPILE), else the reason a compile is needed."""
    try:
        sha = json.loads(Path(stamp or BUILD_STAMP).read_text(encoding="utf-8")).get("sha")
    except (OSError, ValueError, AttributeError):
        return "no record of the last build"
    try:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import fastlane
    except ImportError:
        return "tools/fastlane.py missing"
    out = []
    for args in (["diff", "--name-only", sha, "HEAD"], ["status", "--porcelain", "--untracked-files=no"]):
        r = subprocess.run(["git", *args], cwd=root, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if r.returncode != 0:
            return "git could not compare with the last build"
        out += [ln[3:] if args[0] == "status" else ln for ln in r.stdout.splitlines() if ln.strip()]
    paths = [p.split(" -> ")[-1].strip().strip('"') for p in out]
    if fastlane.compileNeeded(paths):
        return "code or build files changed since the last build"
    return None


def build(engine, threads=None):
    jobs = f"{threads} jobs" if threads else "the build governor sets the pace"
    say(f"building the game ({jobs}); log in game/Saved/ArtSteps/logs/build.log")
    started = time.time()
    log_path = STATE_DIR / "logs" / "build.log"
    done = threading.Event()

    def tick():
        while not done.wait(TICK_SECONDS):
            try:
                text = log_path.read_text(encoding="utf-8", errors="replace")
            except OSError:
                continue
            say("  " + progress_line(0, 1, ["build"], time.time() - started, build_progress(text)))

    ticker = threading.Thread(target=tick, daemon=True)
    ticker.start()
    try:
        code = run_logged(build_command(engine, threads), log_path)
    finally:
        done.set()
    say(f"build {'ok' if code == 0 else 'FAILED'} in {time.time() - started:.0f} s")
    return code == 0


def update(args):
    steps = load_steps()
    play_only = load_play_only()
    copied = seed_play_only(play_only)
    if copied:
        say(f"copied {copied} hand-made files (game/Saved/Mocap...) from the game folder {PLAY_FOLDER}")
    fixed = relative_play_only(play_only)
    if fixed:
        say(f"made the file paths in {fixed} clip list(s) relative to this folder")
    stamps = load_stamps()
    blender = find_blender()
    if Path(blender).exists():
        os.environ["BLENDER"] = blender
        carry_mpfb(blender)
    engine = os.environ.get("UE_ROOT", args.engine)
    have = {"internet": not args.offline, "blender": Path(blender).exists(), "codex": Path(PLACES["codex"]).exists()}
    prints = {s["name"]: fingerprint(s) for s in steps}
    unknown = [f for f in args.force if f not in prints]
    if unknown:
        raise SystemExit("no such step: " + ", ".join(unknown) + " (python tools/update.py --list)")

    if getattr(args, "seed_art_cache", False):
        say(f"art cache {ART_CACHE}: {cache_seed(steps, stamps, prints)} steps seeded")
        return 0

    if args.adopt:
        for s in steps:
            stamps[s["name"]] = {"done": prints[s["name"]], "when": time.strftime("%Y-%m-%d %H:%M")}
        save_stamps(stamps)
        say(f"marked all {len(steps)} art steps as done for the files as they are now")
        return 0

    decisions = plan(steps, stamps, prints, set(args.force), lambda n: have.get(n, True))
    if args.list:
        for step, decision, why in decisions:
            print(f"  {decision:8} {step['name']:20} {why}  ({step.get('what', '')})")
        return 0

    failed = []
    ran = set()
    try:
        code = run_steps(steps, stamps, prints, decisions, engine, blender, failed, ran, args.jobs)
        if code == PAUSE_EXIT:
            return code
    except KeyboardInterrupt:
        # Ctrl+C or a closed window: whatever was running is left half done, so it is not stamped (done or failed)
        # and runs again on the next update.
        save_stamps(stamps)
        say("stopped part way through; the unfinished art step runs again next time (run update-and-play again)")
        return 2
    if art_cache_on():  # up-to-date output that the cache doesn't have yet (made before the cache existed)
        try:
            cache_seed(steps, stamps, {s["name"]: fingerprint(s) for s in steps}, only_missing=True)
        except OSError as e:
            say(f"art cache not seeded ({e})")
    return code


INTERRUPTED_CODES = {130, -2, 0xC000013A, -1073741510}  # Ctrl+C / console closed (POSIX, Windows STATUS_CONTROL_C_EXIT)


def stamp_done(stamps, step, steps=()):
    """Done, with the step's fingerprint taken now: its raw folders may hold what earlier steps in this update just
    wrote (Blender bodies, grown hair), and a fingerprint from before them would make it run again next time."""
    stamps[step["name"]] = {"done": fingerprint(step), "when": time.strftime("%Y-%m-%d %H:%M")}
    # What comes after it is owed a run until it had one: plan() only sees the steps of its own update, and one stopped for the night
    # after gun-art called concord-art up to date the next time (PC, 2026-12-29).
    for later in steps:
        if step["name"] in later.get("after", []) and later["name"] in stamps:
            owed = stamps[later["name"]].setdefault("owed", [])
            if step["name"] not in owed:
                owed.append(step["name"])


def missing_makes(step, root=None):
    """What the step should have made but isn't there (a folder with no files counts as missing)."""
    out = []
    for m in step.get("makes", []):
        p = Path(root or ROOT) / expand(m)
        if not p.exists() or (p.is_dir() and not any(files for _, _, files in os.walk(p))):
            out.append(m)
    return out


def uses_unreal(step):
    return any("commandlet" in c for c in step["run"])


def step_ram_gb(step):
    if "ramGB" in step:
        return float(step["ramGB"])
    kinds = [k for c in step["run"] for k in STEP_RAM_GB if k in c]
    if "blender" in step.get("needs", []):
        kinds.append("blender")  # a Python step that drives Blender (creator-bodies)
    return max(STEP_RAM_GB[k] for k in kinds)


def cache_skips(step, root=None):
    """The globs a step's cache leaves out: "cacheSkip", and every model of the lists in "cacheSkipFrom" (its folder,
    its .json, its shared maps). A list that can't be read leaves everything out: no cache rather than a wrong one."""
    out = [expand(g).replace("\\", "/") for g in step.get("cacheSkip", [])]
    for rel in step.get("cacheSkipFrom", []):
        try:
            table = json.loads((Path(root or ROOT) / rel).read_text(encoding="utf-8"))["prep"]
            names = set(table) | {e["sharedSlots"] for e in table.values() if e.get("sharedSlots")}
        except (OSError, ValueError, KeyError, AttributeError, TypeError):
            return ["*"]
        dirs = [expand(d).replace("\\", "/").rstrip("/") for d in step.get("cacheDirs", [])]
        out += [f"{d}/{n}{tail}" for d in dirs for n in sorted(names) for tail in ("/*", ".json")]
    return out


def _cache_skipped(step, path):
    """True if the step's cacheSkip globs leave this path (and everything under it) out of its cache."""
    p = expand(path).replace("\\", "/").rstrip("/")
    return any(fnmatch.fnmatchcase(q, g) for g in cache_skips(step) for q in (p, p + "/-"))


def _paths_overlap(a_list, b_list):
    def norm(p):
        return expand(p).replace("\\", "/").rstrip("/").lower()
    for a in map(norm, a_list):
        for b in map(norm, b_list):
            if a == b or a.startswith(b + "/") or b.startswith(a + "/"):
                return True
    return False


def step_deps(steps):
    """{name: earlier steps it must wait for}: its 'after', 'coveredBy' and 'waitsFor' steps, earlier steps that make
    something in its raw folders or that make the same files, and (for an Unreal step) the Unreal step before it, so
    commandlets keep the list's order and never run two at once."""
    deps = {}
    last_unreal = None
    for i, step in enumerate(steps):
        need = set(step.get("after", [])) | set(step.get("coveredBy", [])) | set(step.get("waitsFor", []))
        for earlier in steps[:i]:
            # (a folder one of the two leaves out of its cache with cacheSkip is the other's alone)
            mine = [p for p in step.get("raw", []) + step.get("makes", []) + step.get("cacheDirs", [])
                    if not _cache_skipped(earlier, p)]
            theirs = [p for p in earlier.get("makes", []) + earlier.get("cacheDirs", []) if not _cache_skipped(step, p)]
            if _paths_overlap(mine, theirs):
                need.add(earlier["name"])
        if uses_unreal(step):
            if last_unreal:
                need.add(last_unreal)
            last_unreal = step["name"]
        deps[step["name"]] = need
    return deps


def free_ram_gb():
    """Physical memory free now, in GB (None if it can't be read: no RAM limit then)."""
    try:
        if os.name == "nt":
            class MemoryStatus(ctypes.Structure):
                _fields_ = [("length", ctypes.c_ulong), ("load", ctypes.c_ulong)] + [
                    (n, ctypes.c_ulonglong) for n in ("total", "avail", "totalPage", "availPage", "totalVirtual",
                                                      "availVirtual", "availExtended")]
            status = MemoryStatus()
            status.length = ctypes.sizeof(MemoryStatus)
            if not ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status)):
                return None
            return status.avail / 2 ** 30
        return os.sysconf("SC_AVPHYS_PAGES") * os.sysconf("SC_PAGE_SIZE") / 2 ** 30
    except (AttributeError, OSError, ValueError):
        return None


# A step with "runsSideBySide" (hair-grow: one Blender per creator base) starts its runs together when RAM has room for
# all of them, each "runGB" (default SIDE_BY_SIDE_GB), above RAM_RESERVE_GB; otherwise one after another, as before.
# RIM3D_SIDE_BY_SIDE=off turns it off. One hair-grow run peaked at 3.8 GB (2026-12-22, a 60,000-strand long style).
SIDE_BY_SIDE_GB = 6.0


def side_by_side(step, free=None):
    if not step.get("runsSideBySide") or len(step.get("run", [])) < 2:
        return False
    if os.environ.get("RIM3D_SIDE_BY_SIDE", "").lower() == "off":
        return False
    free = free_ram_gb() if free is None else free
    if free is None:
        return False
    return free - RAM_RESERVE_GB >= float(step.get("runGB", SIDE_BY_SIDE_GB)) * len(step["run"])


def _run_one_command(name, i, command, engine, blender):
    """(code, log) of one of a step's runs."""
    log = STATE_DIR / "logs" / f"{name}{'' if i == 0 else '-' + str(i + 1)}.log"
    if STOPPING.is_set():
        return None, log
    if "commandlet" in command:
        return run_unreal_logged(command_line(command, engine, blender), log), log
    return run_logged(command_line(command, engine, blender), log), log


def _run_step_commands(step, engine, blender, results):
    name = step["name"]
    if side_by_side(step):
        say(f"  {name}: its {len(step['run'])} runs side by side (RAM has room; RIM3D_SIDE_BY_SIDE=off stops this)")
        try:
            from concurrent.futures import ThreadPoolExecutor
            with ThreadPoolExecutor(len(step["run"])) as pool:
                done = list(pool.map(lambda ic: _run_one_command(name, ic[0], ic[1], engine, blender),
                                     enumerate(step["run"])))
        except Exception as e:  # noqa: BLE001 - a step that can't start fails; the others carry on
            results.put((name, "failed", f"could not run: {e}"))
            return
        if STOPPING.is_set() or any(code is None or code in INTERRUPTED_CODES for code, _ in done):
            results.put((name, "interrupted", next((log for code, log in done if code != 0), done[0][1])))
            return
        failed = [log for code, log in done if code != 0]
        results.put((name, "failed", failed[0]) if failed else (name, "ok", None))
        return
    try:
        for i, command in enumerate(step["run"]):
            log = STATE_DIR / "logs" / f"{name}{'' if i == 0 else '-' + str(i + 1)}.log"
            if STOPPING.is_set():
                results.put((name, "interrupted", log))
                return
            if "commandlet" in command:
                code = run_unreal_logged(command_line(command, engine, blender), log)
            else:
                code = run_logged(command_line(command, engine, blender), log)
            if code in INTERRUPTED_CODES or STOPPING.is_set():
                results.put((name, "interrupted", log))
                return
            if code != 0:
                results.put((name, "failed", log))
                return
        results.put((name, "ok", None))
    except Exception as e:  # noqa: BLE001 - a step that can't start fails; the others carry on
        results.put((name, "failed", f"could not run: {e}"))


def art_cache_on():
    return os.environ.get("RIM3D_ARTCACHE", "").lower() != "off"


def cache_key(step, steps, memo=None, root=None):
    """The art cache key: the step's own inputs (raw folders other steps write left out) plus the keys of the steps it
    comes after or whose output it reads. Same key = same output, in any copy of the repo."""
    root = Path(root or ROOT)
    memo = {} if memo is None else memo
    name = step["name"]
    if name in memo:
        return memo[name]
    i = next(k for k, s in enumerate(steps) if s["name"] == name)
    earlier = steps[:i]
    made = lambda s: s.get("makes", []) + s.get("cacheDirs", [])  # noqa: E731
    own_raw = [r for r in step.get("raw", []) if not any(_paths_overlap([r], made(e)) for e in earlier)]
    upstream = [e for e in earlier if e["name"] in step.get("after", []) or _paths_overlap(step.get("raw", []), made(e))]
    h = hashlib.sha256(fingerprint(dict(step, raw=own_raw), root).encode())
    for e in upstream:
        h.update(f"{e['name']} {cache_key(e, steps, memo, root)}\n".encode())
    memo[name] = h.hexdigest()[:32]
    return memo[name]


def cache_listing(step, root=None):
    """{relative path: (size, mtime_ns)} of every file under the step's cacheDirs."""
    root = Path(root or ROOT)
    out = {}
    skip = cache_skips(step, root)
    for rel in step.get("cacheDirs", []):
        pattern = expand(rel).replace("\\", "/")
        bases = sorted(root.glob(pattern)) if any(c in pattern for c in "*?[") else [root / pattern]
        for base in bases:
            if base.is_file():
                walked = [(str(base.parent), [], [base.name])]
            else:
                walked = os.walk(base)
            for dirpath, _, files in walked:
                for f in files:
                    fp = Path(dirpath) / f
                    rp = fp.relative_to(root).as_posix()
                    if any(fnmatch.fnmatchcase(rp, g) for g in skip):
                        continue
                    try:
                        st = fp.stat()
                    except OSError:
                        continue
                    out[rp] = (st.st_size, st.st_mtime_ns)
    return out


def cache_store(step, key, before, root=None, cache=None):
    """Keeps the files the step wrote (new or changed since `before`) under the cache key. Returns how many.
    A step with "cacheWhole" (one that rebuilds only part of its output, like hair-grow) keeps every file in its
    cacheDirs: what it wrote this time is only the part that changed here, and a copy that is further behind would get
    the new keys with the old rest (2026-12-22)."""
    root = Path(root or ROOT)
    import shutil
    cache = Path(cache or ART_CACHE)
    after = cache_listing(step, root)
    if step.get("cacheWhole"):
        before = {}
    wrote = sorted(f for f, v in after.items() if before.get(f) != v)
    home = cache / step["name"]
    tmp = home / f".{key}.tmp"
    shutil.rmtree(tmp, ignore_errors=True)
    for rel in wrote:
        dst = tmp / "files" / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(root / rel, dst)
    tmp.mkdir(parents=True, exist_ok=True)
    (tmp / "manifest.json").write_text(json.dumps({"files": wrote, "when": time.strftime("%Y-%m-%d %H:%M")}),
                                       encoding="utf-8")
    shutil.rmtree(home / key, ignore_errors=True)
    os.replace(tmp, home / key)
    entries = sorted((d for d in home.iterdir() if d.is_dir() and not d.name.startswith(".")),
                     key=lambda d: d.stat().st_mtime, reverse=True)
    for old in entries[ART_CACHE_KEEP:]:
        shutil.rmtree(old, ignore_errors=True)
    return len(wrote)


def cache_relocate(path, root):
    """A cached materials.json names its textures by full path, in the copy that made them: point it at this folder.
    (2026-12-19: the game's bodies failed because that copy was deleted.)"""
    text = path.read_text(encoding="utf-8")
    here = json.dumps(str(root))[1:-1].replace("\\", "\\\\")  # JSON text, and escaped again for re.sub
    new = re.sub(r'(?<=")[A-Za-z]:[^"]*?(?=(?:\\\\|/)game(?:\\\\|/)Saved(?:\\\\|/))', here, text)
    if new != text:
        st = path.stat()
        path.write_text(new, encoding="utf-8", newline="")
        os.utime(path, ns=(st.st_atime_ns, st.st_mtime_ns))


def cache_restore(step, key, root=None, cache=None):
    """Copies a cached output back. True if there was one, it has files under every cacheDirs entry, and every 'makes'
    exists afterwards. Files the step's cacheSkip leaves out are not copied (an entry stored before the skip was added
    may hold another step's files: copied back they could overwrite that step's newer ones)."""
    root = Path(root or ROOT)
    import shutil
    entry = Path(cache or ART_CACHE) / step["name"] / key
    try:
        files = json.loads((entry / "manifest.json").read_text(encoding="utf-8"))["files"]
    except (OSError, ValueError, KeyError):
        return False
    skip = cache_skips(step, root)
    files = [f for f in files if not any(fnmatch.fnmatchcase(f, g) for g in skip)]
    for rel in step.get("cacheDirs", []):
        pattern = expand(rel).replace("\\", "/").rstrip("/")
        if not any(fnmatch.fnmatchcase(f, pattern) or fnmatch.fnmatchcase(f, pattern + "/*") for f in files):
            return False  # a partial entry: run the step instead
    try:
        for rel in files:
            dst = root / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(entry / "files" / rel, dst)
            if dst.name == "materials.json":
                cache_relocate(dst, root)
        os.utime(entry, None)  # recently used: kept longer
    except OSError:
        return False
    return all((root / expand(m)).exists() for m in step.get("makes", []))


def cache_seed(steps, stamps, prints, root=None, cache=None, only_missing=False):
    """Stores the current output of each cached step that is up to date here (all its cacheDirs files)."""
    root = Path(root or ROOT)
    memo = {}
    n = 0
    for step in steps:
        if not step.get("cacheDirs") or stamps.get(step["name"], {}).get("done") != prints[step["name"]]:
            continue
        if not all((root / expand(m)).exists() for m in step.get("makes", [])):
            continue
        key = cache_key(step, steps, memo, root)
        if only_missing and (Path(cache or ART_CACHE) / step["name"] / key / "manifest.json").exists():
            continue
        count = cache_store(step, key, {}, root, cache)
        say(f"art cache: {step['name']} seeded ({count} files)")
        n += 1
    return n


def run_steps(steps, stamps, prints, decisions, engine, blender, failed, ran, jobs=None):
    """Runs the 'run' decisions, several at once: a step starts once every step it waits for (step_deps) is finished,
    an Unreal step only when no other is running, a Blender/Python step only while fewer than `jobs` are running, and
    any step (beyond the first one running) only while its expected RAM leaves RAM_RESERVE_GB free. Stamps are written
    as each step finishes, with its fingerprint taken then."""
    jobs = max(1, jobs or DEFAULT_JOBS)
    deps = step_deps(steps)
    keys = {}  # art cache keys, worked out when first needed
    before = {}  # name -> cacheDirs listing taken just before the step started
    pending = list(decisions)
    finished = set()
    running = {}  # name -> (step, started, thread)
    results = queue.Queue()
    STOPPING.clear()
    if sum(1 for d in decisions if d[1] == "run") > 1:
        say(f"art steps run side by side: up to {jobs} Blender/Python steps beside one Unreal step"
            f" (keeping {RAM_RESERVE_GB:.0f} GB RAM free)")

    def room_for(step):
        """'yes', 'busy' (its lane is full) or 'ram' (not enough memory free for it now)."""
        if uses_unreal(step):
            if any(uses_unreal(r[0]) for r in running.values()):
                return "busy"
        elif sum(1 for r in running.values() if not uses_unreal(r[0])) >= jobs:
            return "busy"
        if not running:
            return "yes"
        free = free_ram_gb()
        if free is None:
            return "yes"
        # Steps started in the last minute may not have reached their full size yet.
        settling = sum(step_ram_gb(r[0]) for r in running.values() if time.time() - r[1] < 60)
        return "yes" if free - settling - step_ram_gb(step) >= RAM_RESERVE_GB else "ram"

    def start_ready():
        for entry in list(pending):
            step, decision, why = entry
            name = step["name"]
            if decision not in ("run", "covered"):
                if decision in ("wait", "failed"):
                    say(f"- {name}: {why}")
                if decision == "wait":
                    # A missing tool must not leave art silently stale (the game then lacks meshes and every PR's
                    # smoke test fails for a reason no one sees): count it as a failed step, so the update says so.
                    say(f"ERROR: {name} cannot run, it {why}: install it or set the environment variable")
                    failed.append(name)
                pending.remove(entry)
                finished.add(name)
                continue
            if not deps[name] <= finished:
                continue
            # A step that comes after one that failed waits for next time, unless it has reasons of its own.
            # A step that is owed a run from an update that was paused has them, unless one before it failed today (PC, 2026-12-31:
            # blood-art and cloth-art would have waited for ever).
            owed = stamps.get(name, {}).get("owed") and not any(a in failed for a in step.get("after", []))
            if decision == "run" and why.startswith("after ") and not owed and not any(a in ran for a in step.get("after", [])):
                say(f"- {name}: waits (the step before it failed)")
                pending.remove(entry)
                finished.add(name)
                continue
            if decision == "covered":
                if any(c in ran for c in step.get("coveredBy", [])):
                    pending.remove(entry)
                    finished.add(name)
                    continue
                decision, why = "run", why.replace("done by", "instead of")
            if step.get("cacheDirs") and art_cache_on() and why != "asked for":
                key = cache_key(step, steps, keys)
                if cache_restore(step, key):
                    pending.remove(entry)
                    finished.add(name)
                    ran.add(name)
                    stamp_done(stamps, step, steps)
                    save_stamps(stamps)
                    say(f"+ {name}: copied from the art cache ({why}; same inputs ran before)")
                    continue
            room = room_for(step)
            if room == "ram":
                break  # nothing later starts ahead of it, or small steps could keep a big one waiting
            if room != "yes":
                continue
            pending.remove(entry)
            say(f"+ {name}: {step.get('what', '')} ({why})")
            if step.get("cacheDirs") and art_cache_on():
                before[name] = cache_listing(step)
            thread = threading.Thread(target=_run_step_commands, args=(step, engine, blender, results), daemon=True)
            running[name] = (step, time.time(), thread)
            thread.start()

    def finish(name, outcome, log):
        step, started, _ = running.pop(name)
        finished.add(name)
        if outcome == "ok":
            gone = missing_makes(step)
            if gone:
                # It "passed" but made nothing (2026-12-21: makehuman-clips with no clip files emptied the clips
                # folder and passed in every test copy): a failure, said out loud.
                say(f"ERROR: {name} ended well but did not make {gone[0]}" + (f" (+{len(gone) - 1} more)" if len(gone) > 1 else ""))
                outcome = "failed"
        if outcome == "failed":
            say(f"  {name} FAILED, log: {log}")
        say(f"  {name} {'done' if outcome == 'ok' else 'failed'} in {time.time() - started:.0f} s")
        if outcome == "ok":
            piece_done(name)
            ran.add(name)
            stamp_done(stamps, step, steps)
            if name in before:
                try:
                    count = cache_store(step, cache_key(step, steps, keys), before.pop(name))
                    say(f"  {name}: {count} files kept in the art cache")
                except OSError as e:
                    say(f"  {name}: art cache not written ({e})")
            for s in steps:  # steps this one covers count as done too
                if name in s.get("coveredBy", []) and any(d[0] is s and d[1] == "covered" for d in decisions):
                    stamp_done(stamps, s, steps)
        else:
            failed.append(name)
            stamps.setdefault(name, {}).update(failed=fingerprint(step), failedBy=OWN_TAG)
            stamps[name].pop("owed", None)  # it had its run
        save_stamps(stamps)

    total = sum(1 for d in decisions if d[1] in ("run", "covered"))
    began = time.time()
    last_tick = [began]
    paused = False
    try:
        while True:
            if not paused and pending and pause_due():
                paused = True
                msg = "night pause: finishing the art steps running now, starting no new one"
                say(msg)
                queue_note(msg)
            if not paused:
                start_ready()
            if not running:
                if paused:
                    save_stamps(stamps)
                    say("paused for the night; the PC queue resumes from the next art step at 9 am")
                    return PAUSE_EXIT
                if pending:  # can't happen (steps only wait for earlier ones); run the rest one by one
                    for step, _, _ in pending:
                        deps[step["name"]] = set()
                    continue
                break
            try:
                name, outcome, log = results.get(timeout=1)
            except queue.Empty:
                if time.time() - last_tick[0] >= TICK_SECONDS and total > 1:
                    last_tick[0] = time.time()
                    say("  " + progress_line(len(finished & {d[0]["name"] for d in decisions if d[1] in ("run", "covered")}), total,
                                             list(running), time.time() - began))
                continue  # wakes now and then for Ctrl+C and to retry steps that waited for RAM
            if outcome == "interrupted":
                raise KeyboardInterrupt
            finish(name, outcome, log)
    except KeyboardInterrupt:
        # Everything running is left half done: stop it all, stamp none of it (done or failed), so it runs again.
        stop_running()
        for _, _, thread in list(running.values()):
            thread.join(timeout=10)
        raise
    if failed:
        say("art steps that failed: " + ", ".join(failed) + " (the game still runs; logs in game/Saved/ArtSteps/logs)")
        return 1
    say("art steps up to date")
    return 0


def quick_edit_off(mode):
    """Console mode with Quick Edit cleared (a click in the window would otherwise pause all output). Extended flags
    must stay set or Windows ignores the change."""
    return (mode & ~0x0040) | 0x0080


def disable_quick_edit():
    """Stops a click inside this console from freezing the update. Only this console window, not the user's settings."""
    if os.name != "nt":
        return
    try:
        k = ctypes.windll.kernel32
        h = k.GetStdHandle(-10)
        mode = ctypes.c_uint32()
        if k.GetConsoleMode(h, ctypes.byref(mode)):
            k.SetConsoleMode(h, quick_edit_off(mode.value))
    except Exception:
        pass


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--list", action="store_true", help="show what would run, change nothing")
    p.add_argument("--adopt", action="store_true", help="mark every art step as done for the files as they are now")
    p.add_argument("--force", nargs="*", default=[], help="art steps to run even if nothing changed")
    p.add_argument("--no-pull", action="store_true")
    p.add_argument("--main", action="store_true", help="switch to main first even if this is not the game folder")
    p.add_argument("--no-build", action="store_true")
    p.add_argument("--build", action="store_true", help="compile even if only data or docs changed since the last build")
    p.add_argument("--no-art", action="store_true")
    p.add_argument("--seed-art-cache", action="store_true",
                   help="store the current output of up-to-date cached art steps in the art cache, change nothing else")
    p.add_argument("--offline", action="store_true", help="skip the art steps that need internet")
    p.add_argument("--engine", default=DEFAULT_ENGINE)
    p.add_argument("--threads", type=int, default=None,
                   help="cap the compile jobs (default: as many as fit in free RAM, 6 GB each)")
    p.add_argument("--jobs", type=int, default=int(os.environ.get("RIM3D_ART_JOBS", DEFAULT_JOBS)),
                   help=f"Blender/Python art steps at once beside one Unreal step (default {DEFAULT_JOBS})")
    args = p.parse_args(argv)
    disable_quick_edit()

    if args.list or args.adopt or args.seed_art_cache:
        return update(args)
    if os.environ.get("PCQUEUE_LANE") == "side" and not args.no_pull:
        take_lock_after_build_lane()
    else:
        take_lock()
    atexit.register(release_lock)
    try:
        if game_running():
            say("Unreal or the game is open: close it first, then run this again")
            return 2
        return run_update(args, argv)
    finally:
        release_lock()


def newer_self():
    """The update.py the pull just brought, loaded, or None when it is the one that runs. PR 730's own game update
    (2026-12-26) went on with the old one in memory: it couldn't fill in {codex} for commandlets, four art steps failed."""
    me = Path(__file__).resolve()
    if me.read_bytes() == OWN_SOURCE:
        return None
    spec = importlib.util.spec_from_file_location("rim3d_update_new", me)
    new = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = new
    spec.loader.exec_module(new)
    new.game_running = game_running  # tools/prline/upd.py puts its own in place
    return new


def run_update(args, argv=None):
    if not args.no_pull:
        got = pull(args.main)
        if got == REFUSED:
            return 3
        if not got and current_branch() != "main":
            return 2
        new = newer_self()
        if new is not None:
            say("the pull brought a newer update.py: going on with that one")
            release_lock()
            return new.main(list(sys.argv[1:] if argv is None else argv) + ["--no-pull"])
    if not args.no_build and not args.build:
        why = build_up_to_date()
        if why is None:
            say("only data or docs changed since the last build: no compile needed (fast lane, docs/setup/fastlane.md)")
            args.no_build = True
        else:
            say(f"compiling: {why}")
    if not args.no_build and pause_due():
        say("night pause: not starting the compile; the PC queue resumes this update at 9 am")
        return PAUSE_EXIT
    if not args.no_build:
        if not build(args.engine, args.threads):
            say("the build failed; the last lines of game/Saved/ArtSteps/logs/build.log:")
            lines = (STATE_DIR / "logs" / "build.log").read_text(encoding="utf-8", errors="replace").splitlines()
            print("\n".join(lines[-25:]))
            return 2
        save_build_stamp()
    if args.no_art:
        return 0
    return update(args)


if __name__ == "__main__":
    sys.exit(main())
