#!/usr/bin/env python3
"""The Unreal 5.9 port trial (docs/plans/ue59-port.md): builds the game with UE 5.9 in its own copy and runs the smokes,
while the game folder C:\\Dev\\Rim3D stays on 5.8 until the copy passes.

    python tools\\ue59\\port.py build  [--ref <git ref>]   copy + plugins + EngineAssociation 5.9 + compile
    python tools\\ue59\\port.py smokes [--smokes a,b]      the smoke set (smoke_map.json "full") in the copy
    python tools\\ue59\\port.py engine                     just print where UE 5.9 is installed

Runs on sneed's PC through the PC job queue (tools/pcqueue). Results for the thread:
C:\\Dev\\Rim3D\\game\\Saved\\ue59\\summary.json, errors.txt (compile errors grouped by module), deprecations.txt and the
full logs next to them.

The copy is C:\\Dev\\Rim3D-ue59, a plain git clone of the game folder whose game\\Content is a real copy (robocopy /MIR
/XJ, never a junction): 5.9 may re-save assets, and an asset saved by 5.9 can't be opened by 5.8, so the game folder's
Content must never be shared with it. Nothing here deletes anything outside the copy, and the copy refuses to work
through a junction. Plain Python 3 standard library.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.request
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "pcqueue"))
import prtest  # noqa: E402  (isLink, removeTree, freeRamGb, ptActions, ptSmokeMap)

VERSION = "5.9"
CFG = {
    "dir": r"C:\Dev\Rim3D-ue59",
    "game": r"C:\Dev\Rim3D",
    "remote": "https://github.com/Sneed-code/Rim3D.git",
    "dlssDir": r"C:\Dev\Rim3D-dlss",
    # NVIDIA's 5.9 plugin is a beta built for 5.9 Preview 2 (2026-11-24); the final 5.9 one isn't out yet. Tried first;
    # if it won't build against 5.9, the copy runs with DLSS off (the game falls back to TSR by itself).
    "dlssUrl": "https://developer.nvidia.com/downloads/assets/gameworks/downloads/secure/dlss/ue-dlss-5.9/8.9.1/"
               "2026.11.24_ue5.9_preview2_dlss4.5plugin_v8.9.1_beta.zip",
    "gbPerAction": 6.0,
    "reserveGb": 4.0,
    "maxActions": 12,
}
DLSS_PLUGINS = ["DLSS", "StreamlineNGXCommon", "StreamlineCore", "StreamlineDLSSG", "StreamlineReflex"]
OTHER_PLUGINS = ["ImGui"]  # third-party plugins mirrored from the game folder (not in Git)
PRINT_EVERY = 300  # seconds: the queue's watchdog wants a line now and then


def say(msg):
    print(time.strftime("%H:%M:%S") + " " + msg, flush=True)


# ---------------------------------------------------------------- pure helpers (tested in tools/tests/test_ue59_port.py)

def portEngineCandidates(version, env, launcher_json=None, registry_dir=None):
    """Where UE <version> may be installed, best first: UE59_ROOT, the Epic launcher's list, the registry, the user's
    own Epic Games folder, the usual folders on drives C to F."""
    out = []
    if env.get("UE59_ROOT"):
        out.append(env["UE59_ROOT"])
    if launcher_json:
        for inst in launcher_json.get("InstallationList", []):
            if inst.get("AppName") == f"UE_{version}" and inst.get("InstallLocation"):
                out.append(inst["InstallLocation"])
    if registry_dir:
        out.append(registry_dir)
    if env.get("USERPROFILE"):  # sneed's 5.9 is in C:\Users\<him>\Epic Games\UE_5.9 (2026-12-15)
        out.append(os.path.join(env["USERPROFILE"], "Epic Games", f"UE_{version}"))
    for drive in "CDEF":
        out += [rf"{drive}:\Program Files\Epic Games\UE_{version}", rf"{drive}:\Epic Games\UE_{version}",
                rf"{drive}:\UE_{version}"]
    seen, uniq = set(), []
    for p in out:
        key = p.rstrip("\\/").lower()
        if key not in seen:
            seen.add(key)
            uniq.append(p)
    return uniq


def portUproject(text, version, disable=()):
    """The .uproject with EngineAssociation = version and the named plugins turned off (added if missing)."""
    proj = json.loads(text)
    proj["EngineAssociation"] = version
    plugins = proj.setdefault("Plugins", [])
    for name in disable:
        hit = [p for p in plugins if p.get("Name") == name]
        if hit:
            for p in hit:
                p["Enabled"] = False
        else:
            plugins.append({"Name": name, "Enabled": False})
    return json.dumps(proj, indent="\t") + "\n"


ERROR_RE = re.compile(r"(\berror [A-Z]+\d+\b|\bfatal error\b|: error\b|\berror LNK\d+|^ERROR: |\bUnable to build\b)", re.I)
DEPRECATION_RE = re.compile(r"\bwarning C4996\b|\bdeprecated\b", re.I)
FILE_RE = re.compile(r"([A-Za-z]:[\\/][^(:]+?|\b(?:game|Plugins|Source)[\\/][^(:]+?)\(\d+")


def portModule(line):
    """Which part of the game a compiler line belongs to (for grouping errors)."""
    low = line.replace("\\", "/").lower()
    for key, name in (("/plugins/imgui/", "ImGui plugin"), ("/plugins/dlss", "DLSS plugin"),
                      ("/plugins/streamline", "Streamline plugin"), ("/plugins/colonysim/", "ColonySim (sim)"),
                      ("/source/rim3deditor/", "Rim3DEditor (commandlets)"), ("/source/rim3d/", "Rim3D (game)")):
        if key in low:
            return name
    return "other"


def portErrors(log_text, limit=400):
    """Unique error lines, grouped by module: {module: [lines]}, in log order."""
    groups, seen, n = {}, set(), 0
    for raw in log_text.splitlines():
        line = raw.strip()
        if not ERROR_RE.search(line) or line in seen:
            continue
        seen.add(line)
        groups.setdefault(portModule(line), []).append(line)
        n += 1
        if n >= limit:
            break
    return groups


def portDeprecations(log_text):
    """Unique deprecation warnings (code that builds on 5.9 now but must change before a later engine)."""
    out, seen = [], set()
    for raw in log_text.splitlines():
        line = raw.strip()
        if DEPRECATION_RE.search(line) and "warning" in line.lower() and line not in seen:
            seen.add(line)
            out.append(line)
    return out


def portErrorFiles(groups):
    files = set()
    for lines in groups.values():
        for line in lines:
            m = FILE_RE.search(line)
            if m:
                files.add(m.group(1).replace("\\", "/"))
    return sorted(files)


def portBlamesDlss(groups):
    """True when every error is in the DLSS/Streamline plugins (then the copy retries with them off)."""
    mods = [m for m, lines in groups.items() if lines]
    return bool(mods) and all(m in ("DLSS plugin", "Streamline plugin") for m in mods)


# ---------------------------------------------------------------- PC side

def run(cmd, cwd=None, log=None, check=False):
    if log:
        with open(log, "a", encoding="utf-8", errors="replace") as f:
            f.write("\n> " + " ".join(str(c) for c in cmd) + "\n")
            f.flush()
            r = subprocess.run([str(c) for c in cmd], cwd=cwd, stdout=f, stderr=subprocess.STDOUT)
    else:
        r = subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True, errors="replace")
    if check and r.returncode != 0:
        raise RuntimeError(f"failed ({r.returncode}): {' '.join(str(c) for c in cmd)}")
    return r


def findEngine():
    launcher = None
    dat = Path(os.environ.get("ProgramData", r"C:\ProgramData")) / "Epic" / "UnrealEngineLauncher" / "LauncherInstalled.dat"
    try:
        launcher = json.loads(dat.read_text(encoding="utf-8-sig"))
    except (OSError, ValueError):
        pass
    reg = None
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, rf"SOFTWARE\EpicGames\Unreal Engine\{VERSION}") as k:
            reg = winreg.QueryValueEx(k, "InstalledDirectory")[0]
    except (ImportError, OSError):
        pass
    for cand in portEngineCandidates(VERSION, os.environ, launcher, reg):
        if (Path(cand) / "Engine" / "Build" / "BatchFiles" / "Build.bat").exists():
            return Path(cand)
    return None


def engineVersion(engine):
    try:
        v = json.loads((engine / "Engine" / "Build" / "Build.version").read_text(encoding="utf-8-sig"))
        return f"{v['MajorVersion']}.{v['MinorVersion']}.{v['PatchVersion']} (CL {v.get('Changelist')})"
    except (OSError, ValueError, KeyError):
        return "unknown"


class Port:
    def __init__(self, cfg):
        self.cfg = cfg
        self.w = Path(cfg["dir"])
        self.game = Path(cfg["game"])
        self.out = self.game / "game" / "Saved" / "ue59"
        self.out.mkdir(parents=True, exist_ok=True)
        self.summary_path = self.out / "summary.json"

    def summary(self):
        try:
            return json.loads(self.summary_path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return {}

    def save(self, **kw):
        s = self.summary()
        s.update(kw, updated=time.strftime("%Y-%m-%d %H:%M:%S"))
        tmp = self.summary_path.with_suffix(".tmp")
        tmp.write_text(json.dumps(s, indent=1), encoding="utf-8")
        os.replace(tmp, self.summary_path)
        return s

    def guard(self):
        for rel in ["", "game", "game/Content", "game/Plugins"] + [f"game/Plugins/{p}" for p in DLSS_PLUGINS + OTHER_PLUGINS]:
            if prtest.isLink(self.w / rel):
                raise RuntimeError(f"{self.w / rel} is a junction or link: the 5.9 copy must hold real folders. Stopping.")

    # -- the copy

    def prepare(self, ref):
        self.guard()
        if not (self.w / ".git").exists():
            say(f"cloning the game folder into {self.w}")
            run(["git", "clone", "--no-checkout", str(self.game), str(self.w)], check=True)
            run(["git", "-C", str(self.w), "remote", "set-url", "origin", self.cfg["remote"]], check=True)
        run(["git", "-C", str(self.w), "fetch", "--quiet", str(self.game), "HEAD"], check=True)
        game_head = run(["git", "-C", str(self.game), "rev-parse", "HEAD"], check=True).stdout.strip()
        target = game_head
        if ref:
            run(["git", "-C", str(self.w), "fetch", "--quiet", "origin"], check=True)
            target = run(["git", "-C", str(self.w), "rev-parse", ref], check=True).stdout.strip()
        say(f"copy at {target[:10]} ({ref or 'game folder HEAD'})")
        run(["git", "-C", str(self.w), "checkout", "--quiet", "-f", "--detach", target], check=True)
        run(["git", "-C", str(self.w), "reset", "--quiet", "--hard", target], check=True)
        self.guard()
        say("copying game\\Content and the third-party plugins from the game folder (real copies, no junctions)")
        self.mirror(self.game / "game" / "Content", self.w / "game" / "Content")
        for p in OTHER_PLUGINS:
            self.mirror(self.game / "game" / "Plugins" / p, self.w / "game" / "Plugins" / p, skip=["Binaries", "Intermediate"])
        return target

    def mirror(self, src, dst, skip=("Intermediate",)):
        if not src.exists():
            say(f"missing {src}, not copied")
            return
        self.guard()
        r = subprocess.run(["robocopy", str(src), str(dst), "/MIR", "/XJ", "/MT:8", "/R:1", "/W:1", "/NFL", "/NDL",
                            "/NJH", "/NP", "/XD", *skip], capture_output=True, text=True, errors="replace")
        if r.returncode >= 8:
            print(r.stdout[-2000:], flush=True)
            raise RuntimeError(f"robocopy {src} -> {dst} failed ({r.returncode})")

    def dlssZip(self):
        name = self.cfg["dlssUrl"].rsplit("/", 1)[-1]
        places = [Path(self.cfg["dlssDir"]), Path.home() / "Downloads"]
        for d in places:
            for z in sorted(d.glob("*ue5.9*dlss*.zip")) if d.exists() else []:
                return z
        dst = places[0] / name
        dst.parent.mkdir(parents=True, exist_ok=True)
        say(f"downloading NVIDIA's 5.9 DLSS plugin (about 1.2 GB) to {dst}")
        try:
            req = urllib.request.Request(self.cfg["dlssUrl"], headers={"User-Agent": "Mozilla/5.0"})
            with urllib.request.urlopen(req, timeout=120) as r, open(str(dst) + ".part", "wb") as f:
                if "zip" not in (r.headers.get("Content-Type") or "") and "octet" not in (r.headers.get("Content-Type") or ""):
                    raise OSError(f"not a zip: {r.headers.get('Content-Type')}")
                last = time.time()
                while True:
                    block = r.read(1 << 20)
                    if not block:
                        break
                    f.write(block)
                    if time.time() - last > 60:
                        say(f"  {f.tell() >> 20} MB")
                        last = time.time()
            os.replace(str(dst) + ".part", dst)
            return dst
        except OSError as e:
            say(f"DLSS download failed: {e}")
            return None

    def installDlss(self):
        """Puts the 5.9 DLSS plugins into the copy. False if there is no 5.9 plugin to use."""
        z = self.dlssZip()
        if not z:
            return False
        tmp = self.w / "game" / "Saved" / "dlss59"
        prtest.removeTree(tmp, self.w)
        with zipfile.ZipFile(z) as zf:
            zf.extractall(tmp)
        for p in DLSS_PLUGINS:
            hits = [d for d in tmp.rglob(p) if d.is_dir() and (d / f"{p}.uplugin").exists()]
            if not hits:
                say(f"{p} missing from {z.name}")
                return False
            dst = self.w / "game" / "Plugins" / p
            prtest.removeTree(dst, self.w)
            shutil.copytree(hits[0], dst)
        say(f"DLSS plugins from {z.name} installed in the copy")
        return True

    def setUproject(self, disable):
        up = self.w / "game" / "Rim3D.uproject"
        up.write_text(portUproject(up.read_text(encoding="utf-8"), VERSION, disable), encoding="utf-8")

    # -- the build

    def compile(self, engine, log):
        n = prtest.ptActions(prtest.freeRamGb(), self.cfg["gbPerAction"], self.cfg["reserveGb"], self.cfg["maxActions"])
        say(f"compiling Rim3DEditor with UE {VERSION} ({n} jobs); log {log}")
        cmd = [engine / "Engine" / "Build" / "BatchFiles" / "Build.bat", "Rim3DEditor", "Win64", "Development",
               f"-Project={self.w / 'game' / 'Rim3D.uproject'}", "-WaitMutex", "-NoHotReloadFromIDE",
               f"-MaxParallelActions={n}"]
        log.write_text("", encoding="utf-8")
        proc = subprocess.Popen([str(c) for c in cmd], cwd=str(self.w), stdout=open(log, "a", encoding="utf-8",
                                errors="replace"), stderr=subprocess.STDOUT)
        start = time.time()
        while proc.poll() is None:
            time.sleep(10)
            if int(time.time() - start) % PRINT_EVERY < 10:
                tail = log.read_text(encoding="utf-8", errors="replace").splitlines()[-1:] or [""]
                say(f"  still compiling ({int(time.time() - start) // 60} min): {tail[0][:120]}")
        return proc.returncode == 0

    def report(self, log, tag):
        text = log.read_text(encoding="utf-8", errors="replace") if log.exists() else ""
        groups = portErrors(text)
        deps = portDeprecations(text)
        with open(self.out / f"errors-{tag}.txt", "w", encoding="utf-8") as f:
            for mod, lines in groups.items():
                f.write(f"== {mod}: {len(lines)}\n" + "\n".join(lines) + "\n\n")
        (self.out / f"deprecations-{tag}.txt").write_text("\n".join(deps) + "\n", encoding="utf-8")
        shutil.copy2(self.out / f"errors-{tag}.txt", self.out / "errors.txt")
        shutil.copy2(self.out / f"deprecations-{tag}.txt", self.out / "deprecations.txt")
        counts = {m: len(v) for m, v in groups.items()}
        say(f"errors by module: {counts or 'none'}; deprecation warnings: {len(deps)}")
        for mod, lines in groups.items():
            for line in lines[:8]:
                print("  " + line[:300], flush=True)
        return groups, counts, len(deps)

    def build(self, ref):
        engine = findEngine()
        if not engine:
            self.save(stage="engine", ok=False, note=f"UE {VERSION} is not installed where the launcher, the registry "
                      "or the usual folders say. Install it from the Epic Games Launcher, or set UE59_ROOT.")
            say(f"UE {VERSION} not found")
            return 2
        say(f"UE {VERSION} at {engine}, version {engineVersion(engine)}")
        sha = self.prepare(ref)
        dlss = self.installDlss()
        disabled = [] if dlss else list(DLSS_PLUGINS)
        self.setUproject(disabled)
        self.save(stage="build", engine=str(engine), engineVersion=engineVersion(engine), sha=sha, ref=ref or "",
                  dlss=bool(dlss), ok=None)
        log = self.out / "build.log"
        ok = self.compile(engine, log)
        groups, counts, ndep = self.report(log, "first")
        if not ok and dlss and portBlamesDlss(groups):
            say("only the DLSS beta plugin failed to build: building again with DLSS off (TSR)")
            for p in DLSS_PLUGINS:
                prtest.removeTree(self.w / "game" / "Plugins" / p, self.w)
            disabled = list(DLSS_PLUGINS)
            self.setUproject(disabled)
            log = self.out / "build-nodlss.log"
            ok = self.compile(engine, log)
            groups, counts, ndep = self.report(log, "nodlss")
            dlss = False
        self.save(stage="build", ok=ok, dlss=bool(dlss) and ok, errors=counts, errorFiles=portErrorFiles(groups)[:200],
                  deprecations=ndep, buildLog=str(log))
        say("BUILD " + ("OK" if ok else "FAILED") + f" with UE {VERSION}; DLSS {'on' if dlss else 'off'}")
        return 0 if ok else 1

    # -- smokes

    def smokes(self, names):
        s = self.summary()
        engine = Path(s["engine"]) if s.get("engine") else findEngine()
        if not s.get("ok") or not engine:
            say("the 5.9 copy hasn't built yet: run 'port.py build' first")
            return 2
        if not names:
            names = prtest.ptSmokeMap(self.w / "tools" / "pcqueue" / "smoke_map.json").get("full", [])
        results = {}
        for i, spec in enumerate(names):
            words = spec.split()
            name = words[0]
            # The first start compiles 5.9's shaders (cold cache): give it an hour.
            timeout = 3600 if i == 0 else 600
            log = self.out / f"smoke-{name}.log"
            say(f"smoke {spec} (UE {VERSION})")
            cmd = ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", self.w / "tools" / "smoke.ps1",
                   "-Test", name, "-NoBuild", "-Force", "-EngineDir", engine, "-TimeoutSeconds", str(timeout)] + words[1:]
            log.write_text("", encoding="utf-8")
            code = run(cmd, cwd=str(self.w), log=log).returncode
            res = self.w / "game" / "Saved" / "Smoke" / f"{name}.json"
            if res.exists():
                shutil.copy2(res, self.out / f"smoke-{name}.json")
            results[name] = "pass" if code == 0 else f"fail (exit {code})"
            say(f"smoke {name}: {results[name]}")
            self.save(smokes=results)
        bad = [n for n, r in results.items() if r != "pass"]
        self.save(smokesOk=not bad)
        say(f"SMOKES on UE {VERSION}: " + (f"{len(bad)} failed: {', '.join(bad)}" if bad else f"all {len(results)} pass"))
        return 1 if bad else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["build", "smokes", "engine"])
    ap.add_argument("--ref", default="", help="git ref to build (e.g. origin/claude/ue59-fixes); default: game folder HEAD")
    ap.add_argument("--smokes", default="", help="comma list; default smoke_map.json 'full'")
    ap.add_argument("--dir", default=CFG["dir"])
    a = ap.parse_args(argv)
    cfg = dict(CFG, dir=a.dir)
    if a.what == "engine":
        e = findEngine()
        print(f"UE {VERSION}: {e} ({engineVersion(e)})" if e else f"UE {VERSION}: not found")
        return 0 if e else 2
    port = Port(cfg)
    try:
        if a.what == "build":
            return port.build(a.ref)
        return port.smokes([s for s in a.smokes.split(",") if s.strip()])
    except Exception as e:  # noqa: BLE001  (the result file must say why)
        port.save(stage=a.what, ok=False if a.what == "build" else port.summary().get("ok"), note=f"{type(e).__name__}: {e}")
        say(f"STOPPED: {e}")
        return 3


if __name__ == "__main__":
    sys.exit(main())
