#!/usr/bin/env python3
"""Every pre-flight rule in one table, and the checks and written answers behind the ones that used to depend on somebody remembering
(sneed, 2026-12-26). It only reads. tools/pack_gate.py --base ends with it; alone:

  python tools/gate_rules.py --base <pack before it, or origin/main> --ref origin/<branch>     exit 0 = the pack may get its PR
  python tools/gate_rules.py --list                                                            the rules, and what holds each one

A rule is held by "auto" (another check that runs on GitHub or in the line; `where` names the file and a piece of text that must be in it),
"here" (a check in this file) or "answer". For an answer the gate prints the lines or files that need a look and a digest of them. The pack
answers in docs/gate/<branch name after "project-thread-">.json:

  {"clock": {"digest": "1a2b3c4d5e", "answer": "what was looked at and why it is right", "proof": "commit:<sha>"}}

A changed line changes the digest, so an old answer never covers new code. Proofs, each one checked:
  commit:<sha>             a commit of this pack, with the fix or the look
  log:<path in the repo>   a log committed with the pack (docs/gate/logs/...). It must name the commit it was made on ("commit <sha>"), and
                           what the rule is about must be the same there as now. The rules in LOG_ONLY take nothing else.
"""

import argparse
import hashlib
import json
import re
import subprocess
import sys
import time
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pack_gate  # noqa: E402

REPO = "sneed-code/rim3d"
GAME = "game/Source/"
SIM = "game/Plugins/ColonySim/Source"
CODE = ("game/Source", SIM, "game/Plugins/ColonySim/ColonySim.uplugin", "game/Config", "game/Rim3D.uproject")
NOTES = ("docs/", "tools/smoke_passes.json")  # what may change after the full online run

# (id, lesson in pr-lessons.md or "project", held by, where, the rule)
RULES = [
    ("scene-names", "2", "auto", "tools/check_lessons.py|smoke-name", "a PC test names only defs, factions and strategies that exist"),
    ("short-phase", "4", "auto", "tools/check_lessons.py|short-phase", "one frozen frame can't use up a phase"),
    ("shared-pool", "6", "auto", "tools/check_lessons.py|shared-pool", "nothing waits in Unreal's shared worker pool"),
    ("files-listed", "7", "auto", "tools/prline/backlog.py|def missingFiles", "the line looks for missing files in a test's first minute"),
    ("art-order", "8, 37", "auto", "tools/tests/test_update.py|test_steps_that_read_every_building_come_after_all_who_make_one",
     "an art step comes after those who make what it reads"),
    ("blender-exit", "8", "auto", "tools/known_fixes.json|--python-exit-code", "a crashed Blender script is a failed step"),
    ("shadowed", "9", "auto", "tools/uecheck.py|def ", "no shadowed or twice used names, every sim header included"),
    ("sim-names", "9, 45", "auto", "tools/simcheck/simcheck.py|def sure", "Unreal's side names only what the sim and our own headers really have"),
    ("links", "9", "auto", "tools/check_lessons.py|no-api", "sim functions Unreal calls have COLONY_API; GetSim is const; known headers only"),
    ("else-ifs", "9", "auto", "tools/pack_gate.py|def longestElseIf", "no chain of more than 128 else-ifs"),
    ("collections", "14", "auto", "game/Source/Rim3DEditor/WetLookCommandlet.cpp|ollection", "a material reads two parameter collections at most"),
    ("live-list", "15", "auto", "tools/check_lessons.py|live-list", "no panel loops over a live sim list and gives orders"),
    ("smoke-started", "18", "auto", "tools/check_lessons.py|smoke-map", "every PC test is started by a rule of smoke_map.json"),
    ("line-names", "19", "auto", "tools/prline/backlog.py|def badSmokes", "the line refuses wrong PC test names"),
    ("control-late", "20", "auto", "tools/check_lessons.py|control-at-start", "control is taken a phase after the start"),
    ("kit-pictures", "22", "auto", "tools/pack_files.py|plain grey", "a kit's picture folder is looked for"),
    ("models-named", "23", "auto", "tools/tests/test_models_named.py|def test", "no def without its model"),
    ("stale-sim", "27", "auto", "tools/check_lessons.py|stale-sim", "a remembered sim is compared with the bridge's"),
    ("step-edge", "28", "auto", "tools/check_lessons.py|step-edge", "a beginning is told from the view last drawn"),
    ("known-fixes", "29, 40", "auto", "tools/pack_gate.py|def missingFixes", "every fix for a fail seen on the PC is in the pack"),
    ("passed-on-pc", "43", "auto", "tools/pack_gate.py|def unprovenSmokes", "every PC test of the pack has passed on the PC with main as it is"),
    ("plain-plants", "31", "auto", "tools/known_fixes.json|bShapes", "no plant keeps the simple shapes' material"),
    ("copy-kept", "32", "auto", "tools/prline/backlog.py|def keepCopy", "a clash the fix solved doesn't throw the test copy away"),
    ("slow-physics", "33", "auto", "tools/check_lessons.py|slow-physics", "falling keeps its speed on a slow PC"),
    ("merge-marker", "36", "auto", "tools/check_lessons.py|merge-marker", "no line left over from a merge"),
    ("fresh-updater", "41, 42", "auto", "tools/known_fixes.json|def newer_self", "an update restarts with the newest update.py and repeats failed steps"),
    ("saves", "project", "auto", "tools/check_save_sections.py|section", "every save section is written and read"),
    ("surfaces", "project", "auto", "tools/check_surfaces.py|def ", "no plain part on a model"),
    ("solids", "project", "auto", "tools/check_defs.py|def check_solid_shapes", "every building model has a measured shape"),

    ("on-main", "17", "here", "", "main's newest commit is in the pack"),
    ("online-run", "39, 44", "here", "", "the full online run is green on the pack's last commit"),
    ("on-github", "38", "here", "", "what is tested is what GitHub has"),
    ("bodies", "9", "here", "", "every function declared in a game/Source header has a body"),
    ("filled-texture", "8", "here", "", "a texture's settings come before its pixels (UpdateSourceFromFunction)"),
    ("cache-list", "8", "here", "", "a new codex_prep.py model list is in codex-models' cacheSkipFrom"),
    ("loose-commandlet", "8", "here", "", "a new art commandlet belongs to an art step"),
    ("unlit", "24", "here", "", "a new model prep script turns unlit models into lit ones"),
    ("closing", "25", "here", "", "a Deinitialize that empties its lists also says \"not built\""),
    ("panel-drawn", "30", "here", "", "a new panel or menu is drawn by a PC test"),
    ("note", "project", "here", "", "the pack has its note, STATUS.md is untouched, CLAUDE.md stays under 150 lines"),
    ("note-names", "19", "here", "", "the PC tests the pack's note asks for exist and end"),
    ("line-file", "32", "here", "", "tools/prline/backlog.py is main's, or has a higher VERSION"),
    ("quiet", "project", "here", "", "nothing new opens a window or plays a sound on the PC"),

    ("old-rule", "1", "answer", "", "PC tests that name a def whose numbers changed: do they still expect the right thing?"),
    ("scene", "2, 12, 21", "answer", "", "new and changed PC tests: was each one's sim half run in the cloud with this pack's data (people stay, rows fit the map)?"),
    ("clock", "3", "answer", "", "checks by the clock or the frame rate: do they hold at 8 frames a second?"),
    ("easing", "5", "answer", "", "easing by the frame on something the sim moves: does it keep up after a freeze?"),
    ("files-there", "7", "answer", "", "pack_files.py on the PC: nothing missing (a log)"),
    ("art-run", "8", "answer", "", "new and changed art steps: run in the cloud, also with a model or picture that may rightly be missing?"),
    ("paths", "8", "answer", "", "files read from an absolute place: does it exist in every test copy?"),
    ("compiled", "9", "answer", "", "compiled in Unreal on the PC with exactly this code (a log)"),
    ("freed", "10", "answer", "", "asset pointers the engine doesn't know of: what keeps them alive?"),
    ("bone-axis", "11", "answer", "", "Z of a bone taken for up"),
    ("ragdoll", "12, 26", "answer", "", "limp bodies: does the physics fit the model's size, and is only what the player sees checked?"),
    ("same-frame", "13", "answer", "", "PC tests that compare a drawn bone or socket: is the other side from the same frame?"),
    ("pulls", "33", "answer", "", "new pushes and pulls on physics bodies: steady at 10 frames a second?"),
    ("both-sides", "17, 39", "answer", "", "functions two merged branches both changed: read whole, do both changes still work together?"),
    ("lost-lines", "17", "answer", "", "lines a merge dropped: on purpose?"),
]

LOG_ONLY = {"files-there": r"^0 missing\b", "compiled": r"Result: Succeeded", "scene": r"\S", "art-run": r"\S"}  # and what the log must say
LOOKS = {  # pack_gate.LOOKS by the start of its text, and what it lacks
    "freed": "freed while in use", "bone-axis": "bone axis", "clock": "a check by the clock", "easing": "easing by the frame",
    "ragdoll": "a second or later ragdoll", "paths": "a file read from an absolute place"}
MORE_LOOKS = {
    "same-frame": (r"SmokeTest\w+\.cpp$", r"Get(?:Socket|Bone)(?:Location|Transform|Rotation|Quaternion)\("),
    "pulls": (r"game/Source/Rim3D/.*\.cpp$", r"\b(?:AddForce|AddTorque|AddImpulse|SetTargetLocation\w*|SetPhysicsLinearVelocity|"
                                            r"SetPhysicsAngularVelocity\w*|SetLinearDriveParams|SetAngularDriveParams)\w*\("),
}
QUIET = re.compile(r"os\.startfile|\bwinsound\b|SoundPlayer|webbrowser\.open|\bMessageBox\b|Start-Process(?!.*(?:-WindowStyle Hidden|-NoNewWindow))")
FUNCTION = re.compile(r"^[A-Za-z_][^;=#]*?\b((?:\w+::)*~?\w+)\s*\([^;]*$")


def git(*args):
    return pack_gate.git(*args)


def digest(lines):
    return hashlib.sha256("\n".join(sorted(lines)).encode("utf-8")).hexdigest()[:10]


def packName(ref):
    """What the pack's note and answers are called: the branch name's last part."""
    return ref.split("project-thread-")[-1].split("/")[-1]


class Gate:
    def __init__(self, base, ref, pack=None, fetch=None, pr=0):
        self.ref, self.sha, self.base = ref, git("rev-parse", ref).strip(), git("merge-base", base, ref).strip()
        self.pack = pack or packName(ref)
        self.fetch = fetch or self.askGitHub
        self.status = [ln.split("\t") for ln in git("diff", "--name-status", "--no-renames", self.base, self.sha).splitlines()]
        self.changed = [s[-1] for s in self.status]
        self.new = [s[-1] for s in self.status if s[0] == "A"]
        self.added = pack_gate.added(self.base, self.sha)
        self.texts = {}
        self.pr = pr
        self.tested = pr and self.testedOnPc()

    # ---- helpers
    def read(self, path, rev=None):
        key = (rev or self.sha, path)
        if key not in self.texts:
            self.texts[key] = git("show", f"{key[0]}:{path}")
        return self.texts[key]

    def askGitHub(self, path):
        """Asked again when GitHub stumbles: on a PR a false FAIL would end its PC test."""
        for wait in (0, 5, 15, 30):
            time.sleep(wait)
            if (got := self.online(path)) is not None:
                return got
        return None

    @staticmethod
    def online(path):
        try:
            r = subprocess.run(["gh", "api", f"repos/{REPO}/{path}"], capture_output=True, text=True, encoding="utf-8", timeout=60)
            if r.returncode == 0:
                return json.loads(r.stdout)
        except (OSError, ValueError, subprocess.SubprocessError):
            pass
        try:
            with urllib.request.urlopen(f"https://api.github.com/repos/{REPO}/{path}", timeout=60) as f:  # noqa: S310 - the repo is public
                return json.load(f)
        except (OSError, ValueError):
            return None

    def files(self, pattern, among=None):
        return [f for f in (self.changed if among is None else among) if re.search(pattern, f)]

    def testedOnPc(self):
        """Has the PC's line already tested a commit of this PR (it says so in a comment)?"""
        said = self.fetch(f"issues/{self.pr}/comments?per_page=100") or []
        said = [c.get("body") or "" for c in said if c.get("author_association") == "OWNER"]
        shas = [m.group(1) for body in said for m in [re.match(r"\*\*PC test[^(]*\((?:sha )?([0-9a-f]{8,40})\)", body)] if m]
        return any(self.inside(s) for s in shas)

    def inside(self, sha):
        return subprocess.run(["git", "merge-base", "--is-ancestor", sha, self.sha], capture_output=True).returncode == 0

    # ---- the checks: each gives a list of what is wrong
    def check_on_main(self):
        main = git("rev-parse", "origin/main").strip()
        inside = subprocess.run(["git", "merge-base", "--is-ancestor", main, self.sha], capture_output=True).returncode == 0
        return [] if main and inside else [f"main {main[:9]} isn't in it: merge main first"]

    def check_online_run(self):
        """A green full run on this very code; only notes may have changed since. A PR's run may skip the C++ jobs, a dispatched one never does.
        On a PR the check is part of the run itself, whose summary is only green when every other job is."""
        if self.pr:
            return []
        runs = (self.fetch(f"actions/workflows/sim.yml/runs?status=success&event=workflow_dispatch&branch={self.branch()}&per_page=30") or {}).get("workflow_runs")
        if runs is None:
            return ["GitHub didn't answer, so nothing is known"]
        for r in runs:
            if r["head_sha"] == self.sha:
                return []
            if git("cat-file", "-t", r["head_sha"]).strip() == "commit":
                since = git("diff", "--name-only", r["head_sha"], self.sha).split()
                if all(f.startswith(NOTES) for f in since):
                    return []
        return [f"no green full run (sim.yml, started by hand on the branch) for {self.sha[:9]}"]

    def branch(self):
        return self.ref.removeprefix("refs/remotes/").removeprefix("origin/")

    def check_on_github(self):
        if self.pr:
            return []  # GitHub runs this on what it has
        there = (self.fetch(f"commits/{self.branch()}") or {}).get("sha")
        return [] if there == self.sha else [f"GitHub's {self.branch()} is {str(there)[:9]}, this is {self.sha[:9]}"]

    def check_bodies(self):
        """Declared in a header, never written: the PC's linker is the first to notice."""
        if not self.files(r"^game/Source/Rim3D/"):
            return []
        text = {f: self.read(f) for f in git("ls-tree", "-r", "--name-only", self.sha, "game/Source/Rim3D").split() if f.endswith((".h", ".cpp", ".inl"))}
        return missingBodies(text)

    def check_filled_texture(self):
        out = []
        for f in self.files(r"^game/Source/Rim3DEditor/.*\.cpp$"):
            code = self.read(f)
            for m in re.finditer(r"(\w+)->UpdateSourceFromFunction\(", code):
                end = re.search(r"^\t?\}", code[m.end():], re.M)
                rest = code[m.end():m.end() + (end.start() if end else 4000)]
                late = re.search(rf"\b{m.group(1)}->(SRGB|CompressionSettings|MipGenSettings|Filter|LODGroup)\s*=", rest)
                if late:
                    out.append(f"{f}: {m.group(1)}->{late.group(1)} is set after its pixels are filled")
        return out

    def check_cache_list(self):
        try:
            steps = json.loads(self.read("tools/art_steps.json"))["steps"]
        except ValueError:
            return ["tools/art_steps.json can't be read"]
        skip = next((s.get("cacheSkipFrom", []) for s in steps if s["name"] == "codex-models"), [])
        lists = {m for s in steps if "codex_prep.py" in json.dumps(s.get("run", [])) + json.dumps(s.get("inputs", []))
                 for m in re.findall(r"-List=([\w/.-]+)|\b(assets/\w+\.json)", json.dumps(s))}
        lists = {a or b for a, b in lists if (a or b) in self.new}
        return [f"{f} is missing in codex-models' cacheSkipFrom" for f in sorted(lists - set(skip))]

    def check_loose_commandlet(self):
        steps = self.read("tools/art_steps.json")
        return [f"{f} is in no art step" for f in self.files(r"^game/Source/Rim3DEditor/\w+Commandlet\.cpp$", self.new)
                if f'"{f.split("/")[-1][:-len("Commandlet.cpp")]}"' not in steps]

    def check_unlit(self):
        out = []
        for f in self.files(r"^tools/.*prep\w*\.py$", self.new):
            code = self.read(f)
            if re.search(r"import_scene\.gltf|\.glb", code) and "unlit" not in code.lower() and "codex_prep" not in code:
                out.append(f"{f} reads .glb files and never asks whether one is unlit (it would stand black)")
        return out

    def check_closing(self):
        out = []
        for f in self.files(r"^game/Source/Rim3D/\w+\.cpp$"):
            code, header = self.read(f), self.read(f[:-3] + "h")
            m = re.search(r"::Deinitialize\(\)\s*\{(.*?)^\}", code, re.S | re.M)
            if not m or not any(text.strip() and text in m.group(1) for _, text in self.added.get(f, [])):
                continue  # only a Deinitialize this pack touched
            for flag in sorted(set(re.findall(r"\b(BuiltSim|LastSim|bBuilt\w*)\s*(?:=[^;]*)?;", header))):
                if re.search(r"\.(?:Empty|Reset)\(", m.group(1)) and flag not in m.group(1):
                    out.append(f"{f}: Deinitialize empties its lists but leaves {flag} as it was")
        return out

    def check_panel_drawn(self):
        tests = "\n".join(self.read(f) for f in git("ls-tree", "-r", "--name-only", self.sha, "game/Source/Rim3D").split() if "/SmokeTest" in f)
        out = []
        for f in self.files(r"^game/Source/Rim3D/\w+\.cpp$", self.new):
            name = f.split("/")[-1][:-4]
            code = self.read(f)
            if "/SmokeTest" not in f and re.search(r"ImGui::Begin(?:Popup\w*|Child)?\(", code):
                owners = {name} | set(re.findall(r"^\w[^\n;]*\bU?(\w+)::\w+\(", code, re.M))
                if not any(re.search(rf"\bU?{re.escape(o)}\b", tests) for o in owners):
                    out.append(f"{f} draws a window no PC test ever opens")
        return out

    def check_note(self):
        out = []
        if not self.read(f"docs/status/{self.pack}.md").strip():
            out.append(f"docs/status/{self.pack}.md is missing")
        if "STATUS.md" in self.changed:
            out.append("STATUS.md was changed; notes go in docs/status")
        if len(self.read("CLAUDE.md").splitlines()) >= 150:
            out.append("CLAUDE.md has 150 lines or more")
        return out

    def notedSmokes(self):
        """What the note's line "Smokes to add by hand: `a b c`" asks for; None without such a line."""
        listed = re.findall(r"[Ss]mokes (?:to add )?by hand:?\**:?\s*`([^`]+)`", self.read(f"docs/status/{self.pack}.md"))
        return [s for text in listed for s in re.findall(r"\w+(?:\s+-\w+(?:=\w+|\s+\d+)?)*", text) if s != "none"] if listed else None

    def check_note_names(self):
        sys.path.insert(0, str(Path(__file__).resolve().parent / "pcqueue"))
        import prtest
        specs = self.notedSmokes()
        if specs is None:
            return [f'docs/status/{self.pack}.md has no line "Smokes to add by hand: `...`" (`none` if there are none)']
        return prtest.ptBadSmokes(specs, self.read("game/Source/Rim3D/SmokeTest.cpp"))

    def check_line_file(self):
        def version(text):
            m = re.search(r"^VERSION = (\d+)", text, re.M)
            return int(m.group(1)) if m else 0
        path = "tools/prline/backlog.py"
        ours, main = self.read(path), self.read(path, "origin/main")
        return [] if ours == main or version(ours) > version(main) else [f"{path} isn't main's: take main's whole file"]

    def check_quiet(self):
        return [f"{f}:{at} {text.strip()[:120]}" for f, rows in self.added.items() if f.endswith((".py", ".ps1", ".bat")) and "/tests/" not in f
                and f != "tools/gate_rules.py" for at, text in rows if QUIET.search(text) and not text.lstrip().startswith("#")]

    # ---- what an answer is asked for: each gives the lines or files to look at; nothing there = nothing to answer
    def asks(self):
        out = {}
        found = pack_gate.looks(self.added)
        for rule, start in LOOKS.items():
            out[rule] = [f"{path}: {text}" for what, path, _, text in found if what.startswith(start)]
        for rule, (files, pattern) in MORE_LOOKS.items():
            out[rule] = [f"{f}: {text.strip()}" for f, rows in self.added.items() if re.search(files, f) for _, text in rows
                         if re.search(pattern, text) and not text.lstrip().startswith("//")]
        tests = {f: self.read(f) for f in git("ls-tree", "-r", "--name-only", self.sha, "game/Source/Rim3D").split() if re.search(r"/SmokeTest\w*\.cpp$", f)}
        out["old-rule"] = []
        for f in self.files(r"^data/defs/.*\.json$"):
            for name, keys in pack_gate.changedDefs(self.read(f, self.base), self.read(f)).items():
                users = [p.split("SmokeTest")[-1][:-4] for p, t in tests.items() if f'"{name}"' in t]
                if users:
                    out["old-rule"].append(f"{name} ({', '.join(keys)[:110]}): {', '.join(users)}")
        out["scene"] = [f"{f} {digest(text for _, text in self.added.get(f, []))}" for f in self.files(r"/SmokeTest\w+\.cpp$") if self.added.get(f)]
        out["art-run"] = self.changedSteps()
        out["compiled"] = ["the code " + self.codeOf(self.sha)] if self.codeOf(self.sha) != self.codeOf(self.base) else []
        out["files-there"] = ["the lists " + digest([self.read("assets/pc_files.txt"), self.read("assets/codex_art.json"), self.read("tools/art_steps.json")])] \
            if self.files(r"^(?:assets/|tools/art_steps\.json)") else []
        out["both-sides"], out["lost-lines"] = self.merges()
        return out

    def changedSteps(self, rev=None):
        def table(rev):
            try:
                return {s["name"]: json.dumps(s, sort_keys=True) for s in json.loads(self.read("tools/art_steps.json", rev))["steps"]}
            except ValueError:
                return {}
        rev = rev or self.sha
        old, now = table(self.base), table(rev)
        scripts = [f for f in self.changed if f.startswith("tools/") and f.endswith(".py") or "/Rim3DEditor/" in f]
        out = []
        for name, step in now.items():
            why = [] if old.get(name) == step else ["new" if name not in old else "changed"]
            why += [f for f in scripts if f in step or f.endswith("Commandlet.cpp") and f'"{f.split("/")[-1][:-len("Commandlet.cpp")]}"' in step]
            if why:
                out.append(f"{name}: {', '.join(why)} {digest([step] + [self.read(f, rev) for f in why if '/' in f])}")
        return out

    @staticmethod
    def codeOf(rev, paths=CODE):
        return digest(git("ls-tree", rev, "--", *paths).splitlines())

    def sameThere(self, rule, rev):
        """Is what the rule is about the same in this commit as in the pack now?"""
        if rule == "files-there":
            return all(self.read(f, rev) == self.read(f) for f in ("assets/pc_files.txt", "assets/codex_art.json", "tools/art_steps.json"))
        if rule == "art-run":
            return self.changedSteps(rev) == self.changedSteps()
        if rule == "scene":
            return self.codeOf(rev, (SIM, "data")) == self.codeOf(self.sha, (SIM, "data")) \
                and all(self.read(f, rev) == self.read(f) for f in self.files(r"/SmokeTest\w+\.cpp$"))
        return self.codeOf(rev) == self.codeOf(self.sha)

    def merges(self):
        """(functions both sides of a merge changed, lines one side added that the merge dropped and the pack still lacks)."""
        both, lost = set(), set()
        with ThreadPoolExecutor(max_workers=4) as pool:  # nearly all of it is waiting for Git
            for functions, lines in pool.map(self.oneMerge, git("rev-list", "--merges", f"{self.base}..{self.sha}").split()):
                both |= functions
                lost |= lines
        return sorted(both), sorted(lost)

    def oneMerge(self, m):
        """merges() for one of them. Git is asked once for all its files: a call for each took a quarter of an hour on a big pack."""
        both, lost = set(), set()
        parents = git("rev-parse", f"{m}^1", f"{m}^2").split()
        root = git("merge-base", *parents).strip()
        if not root:
            return both, lost
        sides = [set(git("diff", "--name-only", "--no-renames", root, p, "--", "game", "tools", "data", "assets").splitlines()) for p in parents]
        files = [f for f in sorted(sides[0] & sides[1]) if f.endswith((".cpp", ".h", ".py", ".ini", ".json"))]
        if not files:
            return both, lost
        texts = blobs([f"{rev}:{f}" for rev in (m, root) for f in files])
        brought = [fileDiffs(root, p, files) for p in parents]
        taken = [fileDiffs(p, m, files) for p in parents]
        for f in files:
            merged, before = texts[f"{m}:{f}"], texts[f"{root}:{f}"]
            if f.startswith("game/") and f.endswith((".cpp", ".h")):
                mine, theirs = (functionsAt(merged, changedAt(side.get(f, ""))) for side in taken)
                both |= {f"{f}: {name}" for name in mine & theirs}
            have = {ln.strip() for ln in merged.splitlines()} | {ln.strip() for ln in before.splitlines()}
            adds = [{ln[1:].strip() for ln in side.get(f, "").splitlines() if ln.startswith("+") and not ln.startswith("+++") and ln[1:].strip()} for side in brought]
            gone = [ln for a in adds for ln in a if len(ln) > 24 and ln not in have and not ln.startswith(("//", "#", "*"))]
            if gone:
                now = self.read(f)
                lost |= {f"{f}: {ln}" for ln in gone if ln not in now}
        return both, lost

    # ---- the verdict
    def proofFault(self, rule, proof):
        """Why a proof doesn't hold, or ""."""
        kind, _, what = str(proof).partition(":")
        if kind == "commit" and rule not in LOG_ONLY:
            sha = git("rev-parse", "--verify", "--quiet", f"{what}^{{commit}}").strip()
            inside = sha and subprocess.run(["git", "merge-base", "--is-ancestor", sha, self.sha], capture_output=True).returncode == 0
            return "" if inside and sha != self.base else f"commit {what} isn't in this pack"
        if kind == "log":
            text = self.read(what)
            if not text.strip():
                return f"no log {what} in the pack"
            shas = {git("rev-parse", "--verify", "--quiet", f"{s}^{{commit}}").strip() for s in set(re.findall(r"\b[0-9a-f]{8,40}\b", text))} - {""}
            # A fix after a failed PC test: the retest looks for the files and compiles before anything else, so the log from before counts.
            again = self.tested and rule in ("compiled", "files-there")
            if not any(self.inside(sha) if again else self.sameThere(rule, sha) for sha in sorted(shas)):
                return f"{what} names no commit where this was the same as now"
            if rule in LOG_ONLY and not re.search(LOG_ONLY[rule], text, re.M):
                return f"{what} doesn't say {LOG_ONLY[rule]}"
            return ""
        return "it needs a log (log:<path>)" if rule in LOG_ONLY else "a proof is commit:<sha> or log:<path>"

    def answers(self):
        """[(rule, fault, what to look at)]."""
        path = f"docs/gate/{self.pack}.json"
        try:
            given = json.loads(self.read(path) or "{}")
        except ValueError:
            return [("answers", f"{path} can't be read", [])]
        out = []
        for rule, rows in self.asks().items():
            if not rows:
                continue
            a, want = given.get(rule) or {}, digest(rows)
            if a.get("digest") != want:
                fault = f"no answer in {path}" if not a else "the answer is for other lines than today's"
            elif len(str(a.get("answer", "")).strip()) < 40:
                fault = "the answer must say what was looked at and why it is right"
            else:
                fault = self.proofFault(rule, a.get("proof", ""))
            out.append((rule, fault and f"{fault} (digest {want})", rows))
        return out


def fileDiffs(a, b, files):
    """{file: its diff without context} from one commit to another."""
    out = {}
    for part in re.split(r"(?m)^diff --git ", git("diff", "-U0", "--no-color", "--no-renames", a, b, "--", *files))[1:]:
        head = part.split("\n", 1)[0]  # "a/<path> b/<path>", twice the same
        out[head[2:2 + (len(head) - 5) // 2]] = part
    return out


def blobs(names):
    """{"<commit>:<path>": its text}, "" where there is none."""
    raw = subprocess.run(["git", "cat-file", "--batch"], input="\n".join(names).encode("utf-8") + b"\n", capture_output=True).stdout
    out, at = {}, 0
    for name in names:
        end = raw.index(b"\n", at)
        head = raw[at:end].split(b" ")
        at = end + 1
        out[name] = ""
        if head[-1] != b"missing":
            size = int(head[-1])
            out[name] = raw[at:at + size].decode("utf-8", "replace").replace("\r\n", "\n")
            at += size + 1
    return out


def changedAt(diff):
    """The line numbers a diff without context changes, in the newer file; where lines only went, the one before."""
    out = set()
    for start, count in re.findall(r"^@@ -\S+ \+(\d+)(?:,(\d+))? @@", diff, re.M):
        out |= set(range(int(start), int(start) + max(1, int(count or 1))))
    return out


def functionsAt(code, lines):
    """The functions of a file that hold one of these line numbers."""
    out, name = set(), ""
    for at, ln in enumerate(code.splitlines(), 1):
        m = FUNCTION.match(ln)
        if m and not ln.startswith(("namespace", "using", "typedef", "return")):
            name = m.group(1)
        if name and at in lines:
            out.add(name)
        if ln.startswith("}"):
            name = ""
    return out


def missingBodies(text):
    """Member functions declared in a header (path: text) without a body anywhere."""
    everything = "\n".join(text.values())
    defined = set(re.findall(r"\b(\w+)::(~?\w+)\s*\(", everything))
    out = []
    for path, t in text.items():
        if not path.endswith(".h"):
            continue
        t = re.sub(r"//[^\n]*", "", re.sub(r"/\*.*?\*/", "", t, flags=re.S))
        for m in re.finditer(r"(?:class|struct)\s+(?:RIM3D_API\s+)?([UAFS]\w+)[^;{]*\{", t):
            at, depth = m.end(), 1
            while at < len(t) and depth:
                depth += {"{": 1, "}": -1}.get(t[at], 0)
                at += 1
            body, before = re.sub(r"UFUNCTION\([^)]*\)", "", t[m.end():at - 1]), None
            while body != before:
                before, body = body, re.sub(r"\{[^{}]*\}", "@;", body)
            for ln in body.split(";"):
                ln = " ".join(ln.split())
                q = re.search(r"(?<![\w:=.>])(~?[A-Z]\w+)\s*\((?!.*=\s*(0|default|delete)\s*$)[^()]*(\([^()]*\)[^()]*)*\)\s*(const)?\s*(override|final)?\s*$", ln)
                if q and not ln.endswith("@") and "=" not in ln[:q.start(1)] and ln[:q.start(1)].strip() \
                        and not ln.startswith(("GENERATED", "UPROPERTY", "DECLARE", "using", "return", "friend")) and (m[1], q[1]) not in defined:
                    out.append(f"{path}: {m[1]}::{q[1]} has no body")
    return out


def brokenTable(read):
    """An "auto" rule whose check is gone, or a check without its rule: the table would promise what nothing holds."""
    out = []
    for name, _, held, where, _ in RULES:
        if held == "auto":
            path, mark = where.split("|", 1)
            if mark not in read(path):
                out.append(f"{name}: '{mark}' isn't in {path} any more")
        elif held == "here" and not hasattr(Gate, "check_" + name.replace("-", "_")):
            out.append(f"{name}: no such check")
    return out


def check(base, ref, pack=None, fetch=None, say=print, pr=0):
    """Runs everything; the number of faults."""
    gate, bad = Gate(base, ref, pack, fetch, pr), 0
    if not gate.sha or not gate.base:
        say(f"FAIL {ref} or {base} isn't here: git fetch origin")
        return 1
    say(f"\nthe gate for {gate.pack} at {gate.sha[:9]}, against {gate.base[:9]}")
    for fault in brokenTable(gate.read):
        bad += 1
        say(f"FAIL the table of rules: {fault}")
    for name, lesson, held, _, rule in RULES:
        if held == "here":
            faults = getattr(gate, "check_" + name.replace("-", "_"))()
            bad += len(faults)
            for f in faults:
                say(f"FAIL {name} (lesson {lesson}: {rule}): {f}")
    text = {r[0]: r[4] for r in RULES}
    for rule, fault, rows in gate.answers():
        if fault:
            bad += 1
            say(f"\nFAIL {rule}: {text.get(rule, '')}\n  {fault}")
            for row in rows[:40]:
                say(f"    {row[:170]}")
            if len(rows) > 40:
                say(f"    and {len(rows) - 40} more (--all {rule})")
        else:
            say(f"ok   {rule}: answered with proof")
    say(f"\n{'NO PR YET: ' + str(bad) + ' to settle' if bad else 'the pack may get its PR'}")
    return bad


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--base", default="origin/main")
    ap.add_argument("--ref", default="HEAD")
    ap.add_argument("--pack", help="the pack's name, if the branch isn't called project-thread-<name>")
    ap.add_argument("--list", action="store_true", help="only the rules")
    ap.add_argument("--all", metavar="RULE", help="every line this rule asks about")
    a = ap.parse_args(argv)
    if a.list:
        for name, lesson, held, where, rule in RULES:
            print(f"{held:7}{name:18}{lesson:9}{rule}" + (f"  [{where.split('|')[0]}]" if where else ""))
        print(", ".join(f"{sum(r[2] == k for r in RULES)} {k}" for k in ("auto", "here", "answer")))
        return 0
    if a.all:
        print("\n".join(Gate(a.base, a.ref, a.pack).asks().get(a.all, [])))
        return 0
    return 1 if check(a.base, a.ref, a.pack) else 0


if __name__ == "__main__":
    sys.exit(main())
