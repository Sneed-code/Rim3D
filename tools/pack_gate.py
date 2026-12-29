#!/usr/bin/env python3
"""The gate before a pack's slot on the PC (sneed, 2026-12-25): the mistakes that failed a test before and that only a look can judge,
narrowed down to the few lines THIS pack adds. What a script can judge alone is in check_lessons.py, pack_files.py and tools/tests.

  python tools/pack_gate.py --base origin/main [--ref HEAD] --smokes "<those asked for by hand>"
  python tools/pack_gate.py --ref origin/<branch of the PR on test>      (only: which fixes for known fails are missing there)

A fix for a fail seen on the PC goes into the PR on test, between its runs, and into every pack behind it the same day, with a line in
tools/known_fixes.json. The list is read from every branch, so a pack that never heard of a fix still fails here (730, 2026-12-26: Unreal's
crash hit a second time while its fix waited in the next pack).

A smoke runs on a pack only if it has passed on the PC with main as it is (tools/smoke_passes.json), whether the changed files start it or
somebody asks for it: 733 lost its test on 2026-12-26 to two extras that were broken long before it.

Every line it prints wants one look. A line marked FAIL keeps the pack out of the line (exit code 1). It ends with tools/gate_rules.py: every
pre-flight rule, and the written answers with proof that a script can't replace (docs/setup/pack-gate.md).
"""

import argparse
import json
import re
import shlex
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / "pcqueue"))
import prtest  # noqa: E402

ASSET = (r"U(?:Texture\w*|MaterialI\w+|StaticMesh|SkeletalMesh|AnimSequence|SoundBase|SoundWave|GroomAsset|PhysicsAsset)")
# (what, which files, which added lines)
LOOKS = [
    ("freed while in use: an asset pointer the engine doesn't know of (UPROPERTY, or kept by the art cache?)", r"game/Source/.*\.h$",
     rf"^\s+(?:const )?{ASSET}\*\s+\w+(?: = nullptr)?;|T(?:Array|Map)<[^;(]*{ASSET}\*>+\s+\w+;"),
    ("bone axis: Z of a bone isn't up", r"game/Source/.*\.cpp$", r"(?:Bone|Socket)\w*\(.*(?:EAxis::Z|GetUpVector|GetAxisZ)"),
    ("a check by the clock or the frame rate", r"SmokeTest\w+\.cpp$", r"FPlatformTime::|GetRealTimeSeconds|\bFps\b|AverageFrame"),
    ("easing by the frame on something the sim moves", r"game/Source/.*(?:Anim|Pose|Strike|Swing)\w*\.cpp$", r"\w?InterpTo\(.*Delta"),
    ("a second or later ragdoll: does its model's physics fit its size?", r"game/Source/.*\.cpp$", r"SetAllBodiesSimulatePhysics\(true"),
    ("a file read from an absolute place", r"(?:tools|assets)/.*\.(?:py|json)$", r"[\"'][A-Z]:[\\/]"),
]


def git(*args):
    return subprocess.run(["git", *args], capture_output=True, text=True, encoding="utf-8", errors="replace").stdout


def added(base, ref):
    """{file: [(line number, text)]} of what the pack adds."""
    out, path, at = {}, None, 0
    for line in git("diff", "-U0", "--no-color", f"{base}...{ref}", "--", "game/Source", "tools", "assets").splitlines():
        if line.startswith("+++ "):
            path = line[6:] if line.startswith("+++ b/") else None
        elif line.startswith("@@"):
            at = int(re.search(r"\+(\d+)", line).group(1))
        elif line.startswith("+") and path:
            out.setdefault(path, []).append((at, line[1:]))
            at += 1
    return out


def looks(lines):
    """[(what, file, line, text)]; an asset pointer right under a UPROPERTY is fine."""
    out = []
    for what, files, pattern in LOOKS:
        for path, rows in lines.items():
            if re.search(files, path):
                before = ""
                for at, text in rows:
                    if re.search(pattern, text) and "UPROPERTY" not in before + text and not text.lstrip().startswith("//"):
                        out.append((what, path, at, text.strip()))
                    before = text
    return out


def knownFixes(refs):
    """Every fix for a fail seen on the PC that any of these branches lists."""
    out = {}
    for ref in refs:
        try:
            for fix in json.loads(git("show", f"{ref}:tools/known_fixes.json") or "[]"):
                out[(fix["file"], fix["has"])] = fix
        except ValueError:
            print(f"FAIL {ref}: tools/known_fixes.json can't be read")
    return sorted(out.values(), key=lambda f: f["lesson"])


def missingFixes(fixes, read):
    """The ones whose mark isn't in this tree; "if": only where the file has that text at all."""
    return [f for f in fixes if f["has"] not in read(f["file"]) and f.get("if", "") in read(f["file"])]


def unprovenSmokes(names, record, onMain):
    """[(smoke, why it may not run on a pack)]: no pass on main since the record's day, or new and never tried in the cloud."""
    out = []
    for name in names:
        when = record["passed"].get(name, "")
        if name in record["failed"]:
            out.append((name, "fails on main: " + record["failed"][name]))
        elif name not in onMain:
            if not record["new"].get(name):
                out.append((name, "NEW, and no word of its sim half in the cloud"))
        elif when[:10] < record["since"]:
            out.append((name, f"last pass {when}, main has changed much since" if when else "no pass on the PC known"))
    return out


# What a PC test draws or measures and doesn't own: a pack that changes it needs a new pass in its own trial. 737, 2026-12-29:
# 26 new gun models came with the pack, gunrange's pass was from before them, and 13 guns ran through the arm that held them.
DRAWS = {
    "gunrange": ("assets/guns.json", "assets/gun_reloads.json", "tools/astra_guns/", "data/defs/HoldStyles/"),
    "clothes": ("assets/makehuman_garments.json", "assets/clothes_art.json"),
    "animals": ("assets/animal_art.json",),
    "motion": ("assets/motion_clips.json", "assets/animations.json"),
    "aircraft": ("assets/aircraft.json",),
    "shuttle": ("assets/shuttle.json",),
}


def staleSmokes(names, record, files, pack):
    """[(smoke, why)]: it passed, but not in this pack's own trial, and the pack changes what it draws."""
    out = []
    for name in names:
        when = record["passed"].get(name, "")
        changed = [f for f in files if f.startswith(DRAWS.get(name, ()))]
        if when and changed and not when.endswith(f" {pack} trial"):
            out.append((name, f"last pass {when} is older than what it draws ({', '.join(changed[:3])}); run it in this pack's trial"))
    return out


def smokeNames(text):
    return set(re.findall(r'TestName == TEXT\("(\w+)"\)', text))


def changedKeys(a, b, at=""):
    """Where two versions of a def differ; new keys count too."""
    if isinstance(a, dict) and isinstance(b, dict):
        return [k for key in sorted(a.keys() | b.keys()) for k in changedKeys(a.get(key), b.get(key), f"{at}.{key}".lstrip("."))]
    return [] if a == b else [at]


def changedDefs(old, new):
    """{name: what changed} of the defs both have (their numbers may be older in a PC test than in the game)."""
    def table(text):
        try:
            d = json.loads(text)
        except ValueError:
            return {}
        return {t["defName"]: t for t in (d if isinstance(d, list) else [d]) if isinstance(t, dict) and "defName" in t}
    a, b = table(old), table(new)
    return {n: changedKeys(a[n], b[n]) for n in sorted(a) if n in b and a[n] != b[n]}


def longestElseIf(code):
    """The longest else-if chain (MSVC stops at 128): neighbours at the same depth."""
    best, depth, runs = 0, 0, {}
    for m in re.finditer(r'"(?:\\.|[^"\\\n])*"|//[^\n]*|\{|\}|\belse\s+if\b|\bif\b', code):
        t = m.group(0)
        if t == "{":
            depth += 1
        elif t == "}":
            runs.pop(depth, None)
            depth -= 1
        elif t.startswith("else"):
            runs[depth] = runs.get(depth, 1) + 1
            best = max(best, runs[depth])
        elif t == "if":
            runs[depth] = 1
    return best


def main(argv=None):
    import gate_rules  # it uses this file's functions
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--base", help="what the pack is built on; without it only the known fixes are checked")
    ap.add_argument("--ref", default="HEAD")
    ap.add_argument("--smokes", default="", help="more than those the pack's note asks for by hand, as for backlog.py add")
    ap.add_argument("--pr", type=int, default=0, help="the PR this runs on in GitHub's checks (.github/workflows/sim.yml, job gate)")
    a = ap.parse_args(argv)
    bad = 0
    refs = [a.ref, *git("for-each-ref", "--format=%(refname)", "refs/remotes/origin/main", "refs/remotes/origin/claude/*mks6fz*").split()]
    fixes = knownFixes(refs)
    for fix in missingFixes(fixes, lambda path: git("show", f"{a.ref}:{path}")):
        bad += 1
        print(f"FAIL a fix for a known fail is missing here: lesson {fix['lesson']}, {fix['what']} ({fix['file']})")
    print(f"{len(fixes)} fixes for known fails, {bad} missing")
    if not fixes:
        print("FAIL no list of known fixes found (git fetch origin?)")
        bad += 1
    if not a.base:
        return 1 if bad else 0
    base = git("merge-base", a.base, a.ref).strip()
    files = [f for f in git("diff", "--name-only", base, a.ref).splitlines()]
    last = None
    for what, path, at, text in looks(added(base, a.ref)):
        if what != last:
            print(f"\n{what}")
            last = what
        print(f"  {path}:{at}  {text[:150]}")
    smokes = {p: git("show", f"{a.ref}:{p}") for p in git("ls-tree", "-r", "--name-only", a.ref, "game/Source/Rim3D").splitlines()
              if re.search(r"/SmokeTest\w*\.cpp$", p)}
    print("\na PC test older than the rule: defs whose numbers changed, and the tests that name them")
    for f in files:
        if f.startswith("data/defs/") and f.endswith(".json"):
            for name, keys in changedDefs(git("show", f"{base}:{f}"), git("show", f"{a.ref}:{f}")).items():
                users = [p.split("SmokeTest")[-1][:-4] for p, t in smokes.items() if f'"{name}"' in t]
                if users:
                    print(f"  {f.split('/', 2)[2]} {name} ({', '.join(keys)[:110]}): {', '.join(users)}")
    for f in files:
        if f.endswith(".cpp"):
            n = longestElseIf(git("show", f"{a.ref}:{f}"))
            if n > 120:
                bad += 1
                print(f"FAIL {f}: {n} else-ifs in one chain (MSVC stops at 128)")
    new = [f for f in git("diff", "--name-only", "--diff-filter=A", base, a.ref).splitlines()]
    print("\nnew PC tests (run each one's sim half in the cloud): " + (", ".join(p.split("SmokeTest")[-1][:-4] for p in new if "/SmokeTest" in p) or "none"))
    hub = "game/Source/Rim3D/SmokeTest.cpp"
    noted = gate_rules.Gate(a.base, a.ref).notedSmokes() or []
    specs = prtest.ptSmokesFor(files, json.loads(git("show", f"{a.ref}:tools/pcqueue/smoke_map.json"))) + shlex.split(a.smokes) + noted
    names = list(dict.fromkeys(prtest.ptSmokeName(s) for s in specs))
    onMain, here = smokeNames(git("show", f"origin/main:{hub}")), smokeNames(git("show", f"{a.ref}:{hub}"))
    record = json.loads(git("show", f"{a.ref}:tools/smoke_passes.json"))
    print(f"\nsmokes ({len(names)}): " + " ".join(n + ("" if n in onMain else " (NEW)") for n in names))
    unproven = [(n, "does not exist here") for n in names if n not in here] + unprovenSmokes([n for n in names if n in here], record, onMain)
    unproven += staleSmokes(names, record, files, a.ref.split("mks6fz-")[-1])
    for name, why in unproven:
        bad += 1
        print(f"FAIL smoke {name}: {why}. Run it on main first, or take it off and say why in the status note")
    print("new art commandlets (which pictures or models may rightly be missing?): " + (", ".join(p.split("/")[-1][:-4] for p in new if p.endswith("Commandlet.cpp")) or "none"))
    bad += gate_rules.check(a.base, a.ref, pr=a.pr)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
