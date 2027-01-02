#!/usr/bin/env python3
"""Mistakes that already failed a PC test once, looked for in the Unreal-side C++ (game/Source). Plain text search, no
packages needed. tools/uecheck.py runs it too, and tools/tests/test_check_lessons.py runs it over the whole game.

  shared-pool      work handed to the engine's shared worker pool. Unreal's distance field builds hold it for 15 s and more:
                   use RimWork::Run (WorkPool.h).
  const-sim        USimSubsystem::GetSim() gives a const Sim; a plain reference or pointer to it doesn't compile.
  merge-marker     a line of Git's left over from a merge (<<<<<<<, |||||||, =======, >>>>>>>): doesn't compile (12-26, a pack).
  long-text        a text in one piece longer than Windows' compiler takes (16,380 characters; shaders in R"HLSL(...)HLSL"): split it in two.
  world-subsystem  a world subsystem asked of the game instance (or the other way round): doesn't compile.
  new-include      an engine header nobody has compiled yet: it may not exist in our Unreal. Look for it in the engine
                   folder on the PC, then add it to tools/known_includes.txt.
  no-api           a sim function called from Unreal code without COLONY_API: doesn't link.
  short-phase      a PC test with a phase under 4 s that one frozen frame can use up: set MaxPhaseStep = 0.1f, or say in a
                   comment with the word MaxPhaseStep why not.
  smoke-name       a def, scenario or raid strategy named by a PC test that data/defs doesn't have.
  smoke-map        a PC test that nothing starts: its Build...Phases isn't called, or tools/pcqueue/smoke_map.json lacks it.
  control-at-start a PC test that starts a game and takes control of somebody in the same Setup: the player's own view takes
                   that for a loaded game and answers for the keys too (nobody presses any). Take control a phase later.
  menu-at-start    a PC test that starts a game and picks something from the build menu in the same Setup: the menu reads a new
                   game's list in its own tick, so the pick is refused (wires_line, 2026-12-28). Pick it a phase later.
  hidden-eye       a post process on a plain actor without KeepWithLair: looking into the insect lair hides plain actors, and
                   the camera's exposure or picture goes with them (the lair stood black, 2026-12-31).
  twice-member     a member declared twice in one struct, private-member: one read from outside its struct in the same file,
  folded-max       the biggest double cast to float after a loop that may not run: all three only the PC's compiler saw
                   (more, 2026-12-31).
  const-base       GetBaseMaterial() called on a const material: doesn't compile (h25p5u, 2026-12-31).
  live-list        a panel's loop over the sim's own list with an order inside: the order steps a paused sim, which changes
                   the list under the loop. Loop over a copy.
  bare-pawn        a smoke makes a pawn with things().spawn and gives it a lineage: such a pawn has no looks, the command
                   fails and nothing flies (`flight`, found in the cloud 2026-12-26). Give it PawnLooks first.
  stale-sim        a remembered sim (BuiltSim, LastSim) only asked whether it is null. After a new game or a loaded save it is
                   freed memory until this part's own next tick: compare it with the bridge's GetSim() (BuiltSimIsShown).
  step-edge        what a body began to do told from Before, the sim one STEP back. A slow or frozen frame runs several steps,
                   so the beginning is missed (a mech's blow with no clip of its own); a fast one runs none and begins it
                   again. Compare with the view it was last drawn from (Since, AnimalActor.cpp).
  wrong-frame      a PC test that judges how far something moved by this frame's length (or its sim steps). What it sees was
                   drawn in the frame before, so after one long frame a sound move counts as a jump. Allow for the longer of
                   the two: FMath::Max(Passed, State->LastPassed). Tests on main by 12-24 stay as they are.
  slow-physics     MaxPhysicsDeltaTime missing in DefaultEngine.ini, or not the number in PhysicsClock.h: on a slow PC falling
                   things run in slow motion while our clocks run on (dead machines "still standing").
  lost-include     a file works with an engine class (Into->DrawLine) whose header neither it nor a header of ours includes: it
                   compiles beside a neighbour that does and fails alone (OrdersSubsystem.cpp, ULineBatchComponent, 2026-12-27).
  clip-rate        a clip's frame rate set from a number worked out: the engine takes only a multiple or a factor of the rate the
                   clip has (43 a second was refused, art step heavy-walk, 2026-12-27). Keep its rate, set RateScale.
  early-package    a package made, then the same function calls itself (recompiling a material collects garbage), then the package is used: nothing holds
                   an empty package, so it may be gone by then (crash in art step cloth-art, 2026-12-30). Make it right
                   before what goes into it.
  paused-order     a smoke that pauses the sim (SetSpeed(0)), never lets it run again and gives it orders without a StepOnce: they
                   wait for ever (the hut of skyrocks_tops never stood, 2026-12-30).
  def-count        a PC test that wants a list of the game's data to have exactly so many entries: the next branch with one more
                   fails it on the PC (`hud`, the highway, 2027-01-02). Name what the test tries and compare with that.
  road-strip       a road kind in data/defs/Roads that SmokeTestHud.cpp (HudRoadKinds) doesn't hold in hand once.

Usage: python3 tools/check_lessons.py    # exit 1 on any finding
"""

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# Base classes that the header of nearly every engine class brings along.
ALWAYS_THERE = set("""Object Actor SceneComponent PrimitiveComponent MeshComponent SkinnedMeshComponent MaterialInterface MaterialInstance
MaterialExpression Texture Skeleton SkeletalMeshComponent""".split())
STRATEGIES = {"Assault", "Sappers", "DropPods", "Thieves", "Kidnappers", "Paratroopers", "Auto"}
SHORT_PHASE_S = 4.0
# The PC tests on main by 12-24: they pass, their phases stay as they are, and some of them run only by hand. Don't add to this list.
OLD_TESTS = set("""Aircraft Animals Battle Bodies Breakage Buildings Carry Clothes Compare Creator Duel DuelRecord Faces Feel Fights
Finishers Fire Flood FreeHand GlassHouse Gore GunRange HandsOn Holes Holsters Horizon Hud Hurt Idle Inventory Jump Levels Look Looks
Mechs Melee Motion Mountains Moves NewGame Orders OrdersWorld OtherMap Outland Panels Parkour Perf Power Protagonist Quests Roads Ship
Shuttle ShuttleTrip Sky Sound StarPort Trade Walls Water Workshop World WorldMap""".split())


def blankComments(text, strings=False):
    """Comments (and strings, if asked) turned into spaces; line numbers and offsets stay the same."""
    pattern = r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"'
    return re.sub(pattern, lambda m: m.group(0) if m.group(0)[0] == '"' and not strings else re.sub(r"[^\n]", " ", m.group(0)),
                  text, flags=re.S)


def lineOf(text, at):
    return text.count("\n", 0, at) + 1


KNOWN_TYPE = re.compile(r"\b[UAFETIS][A-Z][A-Za-z0-9]*[a-z][A-Za-z0-9]*\b")


def bodyEnd(code, at):
    """Where the { } block that opens at or after `at` ends."""
    start = code.find("{", at)
    depth = 0
    for i in range(start, len(code)) if start >= 0 else ():
        depth += {"{": 1, "}": -1}.get(code[i], 0)
        if depth == 0:
            return i
    return len(code)


class Lessons:
    def __init__(self, root=ROOT):
        self.root = Path(root)
        self.src = self.root / "game" / "Source"
        self.files = {p: p.read_text(encoding="utf-8", errors="replace")
                      for p in sorted(self.src.rglob("*")) if p.suffix in (".cpp", ".h")}
        self.code = {p: blankComments(t, strings=True) for p, t in self.files.items()}
        self.found = []

    def report(self, path, line, code, msg):
        self.found.append((str(path.relative_to(self.root)).replace("\\", "/"), line, code, msg))

    def run(self):
        for path in self.files:
            self.mergeMarker(path)
            self.longText(path)
            self.sharedPool(path)
            self.constSim(path)
            self.liveList(path)
            self.staleSim(path)
            self.stepEdge(path)
            self.wrongFrame(path)
            self.oldImGui(path)
            self.droppedResult(path)
            self.weakInHeader(path)
            self.deafLook(path)
            self.viewReset(path)
            self.hiddenEye(path)
            self.memberFaults(path)
            self.foldedMax(path)
            self.constBase(path)
        self.worldSubsystem()
        self.unknownType()
        self.newInclude()
        self.lostInclude()
        self.clipRate()
        self.earlyPackage()
        self.noApi()
        self.slowPhysics()
        self.smokes()
        return sorted(set(self.found))

    def mergeMarker(self, path):
        for m in re.finditer(r"^(?:<{7} |\|{7}(?: |$)|={7}$|>{7} )", self.files[path], re.M):
            self.report(path, lineOf(self.files[path], m.start()), "merge-marker", "a line left over from a merge")

    def longText(self, path):
        for m in re.finditer(r'R"(\w*)\((.*?)\)\1"', self.files[path], re.S):
            if len(m[2]) > 16000:
                self.report(path, lineOf(self.files[path], m.start()), "long-text",
                            f"{len(m[2])} characters in one text, Windows takes 16,380: end it and go on in a second one")

    def sharedPool(self, path):
        if "Rim3DEditor" in path.parts:
            return  # art steps run alone
        for m in re.finditer(r"EAsyncExecution::(ThreadPool|LargeThreadPool)\b|\bGThreadPool\b|AsyncTask\s*\(\s*ENamedThreads::Any\w+",
                             self.code[path]):
            self.report(path, lineOf(self.code[path], m.start()), "shared-pool",
                        "the engine's shared pool can be busy for many seconds; use RimWork::Run (WorkPool.h)")

    def constSim(self, path):
        for m in re.finditer(r"(\bconst\s+)?\b(?:colony::)?Sim\s*[&*]\s*(?:const\s+)?\w+\s*=\s*([^;{]*?GetSim\(\))\s*;", self.code[path]):
            if not m.group(1) and "const_cast" not in m.group(2):
                self.report(path, lineOf(self.code[path], m.start()), "const-sim", "GetSim() gives a const Sim; write `const colony::Sim`")

    def oldImGui(self, path):
        """Our ImGui takes the thickness before the flags and deletes the old order (town, 2026-12-30)."""
        code = self.code[path]
        for m in re.finditer(r"(?:->|\.)\s*(AddRect|PathStroke|AddPolyline)\s*\(", code):
            args, depth, at = [], 0, m.end()
            for i in range(m.end(), len(code)):
                c = code[i]
                if c in "([{":
                    depth += 1
                elif c in ")]}":
                    if depth == 0:
                        args.append(code[at:i].strip())
                        break
                    depth -= 1
                elif c == "," and depth == 0:
                    args.append(code[at:i].strip())
                    at = i + 1
            flags = args[{"AddRect": 4, "PathStroke": 1, "AddPolyline": 3}[m.group(1)]:]
            if len(flags) == 2 and re.fullmatch(r"0|false|true|ImDrawFlags_\w+.*", flags[0]):
                self.report(path, lineOf(code, m.start()), "imgui-order", f"{m.group(1)}: the thickness comes before the flags in our ImGui")

    def droppedResult(self, path):
        for m in re.finditer(r"^[ \t]*((?!return\b|\(void\))[\w>.()-]*(?:\.|->)(?:get_or_emplace|try_get|all_of|any_of|valid)(?:<[^;=]*?>)?\([^;=]*\))\s*;", self.code[path], re.M):
            if self.code[path][:m.start()].rstrip()[-1:] in ("", ";", "{", "}"):
                self.report(path, lineOf(self.code[path], m.start(1)), "dropped-result", "the result may not be thrown away: put (void) in front")

    def deafLook(self, path):
        """A smoke that turns the player with SetControlRotation: AProtagonistPawn keeps its own Yaw and Pitch and never looks there."""
        if not path.name.startswith("SmokeTest") or path.name in ("SmokeTestAllies.cpp", "SmokeTestClusters.cpp"):  # those two passed on the PC
            return
        for m in re.finditer(r"->SetControlRotation\(", self.code[path]):
            self.report(path, lineOf(self.code[path], m.start()), "deaf-look", "the player's body ignores the controller's rotation: turn it with GetBody()->Look(yaw by, pitch by)")

    def viewReset(self, path):
        """r.ResetViewState with the renderer still drawing from what it frees: an engine assertion (insectlair, 2026-12-31)."""
        code = self.code[path]
        for m in re.finditer(r'ConsoleCommand\(\s*TEXT\("r\.ResetViewState', self.files[path]):
            if "FlushRenderingCommands();" not in code[max(0, m.start() - 200):m.start()]:
                self.report(path, lineOf(code, m.start()), "view-reset", "FlushRenderingCommands() right before it, or the game can crash")

    def hiddenEye(self, path):
        """A post process on a plain actor: the insect lair hides those, and a hidden actor's post process is switched off (a black lair, 2026-12-31)."""
        code = self.code[path]
        if "KeepWithLair(" in code or "AActor::StaticClass()" not in code:
            return
        for m in re.finditer(r"NewObject<UPostProcessComponent>\(\s*(?!this\b)", code):
            self.report(path, lineOf(code, m.start()), "hidden-eye", "UInsectLairSubsystem::KeepWithLair(its actor), or it stops while the overseer looks into the lair")

    def memberFaults(self, path):
        """Two compile faults only the PC saw (more, 2026-12-31): a member declared twice in one struct after a merge, and a
        private member of a struct read from outside it in the same file."""
        code = self.code[path]
        for m in re.finditer(r"^(\t*)(?:struct|class)\s+(?:\w+_API\s+)?(\w+)[^;{()]*\{", code, re.M):
            end = bodyEnd(code, m.end() - 1)
            if not end:
                continue
            inside, tabs = code[m.end():end], m.group(1) + "\t"
            seen, hidden, private = {}, set(), False
            at = m.end()
            for line in inside.split("\n"):
                access = re.match(r"\s*(public|private|protected)\s*:", line)
                if access and line.startswith(m.group(1)) and not line.startswith(tabs):
                    private = access.group(1) != "public"
                one = re.match(re.escape(tabs) + r"(?!using|friend|typedef|return|static_assert|else|case)(?:mutable |static |const )*[\w:]+(?:<[^;()=]*>)?[ *&]+(\w+)(?:\[\w*\])?\s*(?:=[^;]*|\{[^;]*\})?;", line)
                if one:
                    if one.group(1) in seen:
                        self.report(path, lineOf(code, at), "twice-member", f"{one.group(1)} is declared twice in {m.group(2)} (both sides of a merge?)")
                    seen[one.group(1)] = True
                    if private:
                        hidden.add(one.group(1))
                at += len(line) + 1
            if not hidden or path.suffix != ".cpp":
                continue
            outside = code[:m.start()] + re.sub(r"[^\n]", " ", code[m.start():end]) + code[end:]
            outside = re.sub(r"^[^\n]*\b%s::.*?^\}" % m.group(2), lambda f: re.sub(r"[^\n]", " ", f.group(0)), outside, flags=re.M | re.S)
            for name in set(re.findall(r"\b%s\s*[&*]?\s*(\w+)\s*[;,)=]" % m.group(2), outside)):
                for use in re.finditer(r"(?<![\w.>])%s(?:\.|->)(\w+)\b" % name, outside):
                    if use.group(1) in hidden:
                        self.report(path, lineOf(code, use.start()), "private-member", f"{use.group(1)} is private in {m.group(2)}")

    def constBase(self, path):
        """GetBaseMaterial() of a const material: the engine has it non-const only (C2662, SmokeTestNewGame.cpp, 2026-12-31)."""
        code = self.code[path]
        for m in re.finditer(r"\bconst UMaterialInterface\s*\*\s*(?:const\s+)?(\w+)\b", code):
            for use in re.finditer(r"\b%s->GetBaseMaterial\(\)" % m.group(1), code[m.end():m.end() + 1500]):
                self.report(path, lineOf(code, m.end() + use.start()), "const-base", "GetBaseMaterial() isn't const: take the const off, or GetMaterial()")

    def foldedMax(self, path):
        """The biggest double cast to float where a loop might not run: MSVC works it out and refuses (C4756, PawnRest.cpp, 2026-12-31)."""
        code = self.code[path]
        for m in re.finditer(r"\bdouble\s+(\w+)\s*=\s*(?:TNumericLimits<double>::Max\(\)|DBL_MAX|std::numeric_limits<double>::max\(\))\s*;", code):
            if re.search(r"static_cast<float>\(\s*%s\s*\)" % m.group(1), code[m.end():m.end() + 1500]):
                self.report(path, lineOf(code, m.start()), "folded-max", f"{m.group(1)} is cast to float later: start from the biggest float")

    def weakInHeader(self, path):
        """TWeakObjectPtr<UFoo> made from a UFoo* inside a header that only declares UFoo ahead."""
        if path.suffix != ".h":
            return
        code = self.code[path]
        for name in re.findall(r"^\s*class\s+([UA]\w+)\s*;", code, re.M):
            weak = set(re.findall(r"TWeakObjectPtr<\s*(?:const\s+)?%s\s*>\s*(\w+)" % name, code))
            if not weak:
                continue
            for m in re.finditer(r"\(([^()]*\b%s\s*\*\s*(\w+)[^()]*)\)\s*(?:const\s*)?\{([^{}]*(?:\{[^{}]*\}[^{}]*)*)\}" % name, code):
                arg, body = m.group(2), m.group(3)
                if re.search(r"(?:Add|Emplace|Push)\(\s*\{[^{}]*\b%s\b" % arg, body) or re.search(r"\b(?:%s)\s*=\s*%s\b" % ("|".join(weak), arg), body):
                    self.report(path, lineOf(code, m.start()), "weak-in-header", f"{name} is only declared ahead here: write this function in the .cpp, or include its header")

    def unknownType(self):
        """A type's name nobody declares and no compiled file ever used (UPawnSubsystem for USimPawnSubsystem)."""
        known = self.root / "tools" / "known_types.txt"
        if not known.exists():
            return
        names = set(known.read_text(encoding="utf-8").split())
        declared = set()
        texts = list(self.code.values())
        for p in sorted((self.root / "game" / "Plugins").rglob("*")):
            if p.suffix in (".h", ".cpp") and "ColonySim" not in p.parts:
                texts.append(blankComments(p.read_text(encoding="utf-8", errors="replace"), strings=True))
        for code in texts:
            for m in re.finditer(r"\b(?:class|struct|enum(?:\s+class)?|union)\s+(?:alignas\([^)]*\)\s*)?(?:\w+_API\s+)?(\w+)\s*(?:final\s*)?[:{]|"
                                 r"\busing\s+(\w+)\s*=|\btypedef\b[^;]*\b(\w+)\s*;|#\s*define\s+(\w+)|\bnamespace\s+(\w+)|"
                                 r"\b(?:typename|class)\s+(\w+)\s*[,>]", code):
                declared.update(g for g in m.groups() if g)
            for m in re.finditer(r"\bDECLARE_\w+\(([^)]*)\)", code):
                declared.update(re.findall(r"\w+", m.group(1)))
        for path, code in self.code.items():
            for m in KNOWN_TYPE.finditer(code):
                if m.group() not in names and m.group() not in declared:
                    self.report(path, lineOf(code, m.start()), "unknown-type",
                                f"nobody declares {m.group()} and nothing that was compiled used it: is it a real engine type? then add it to tools/known_types.txt")

    def worldSubsystem(self):
        kinds = {}
        for text in self.code.values():
            for m in re.finditer(r"\bclass\s+(?:\w+_API\s+)?(U\w+)\s*(?:final\s*)?:\s*public\s+(U\w*Subsystem)\b", text):
                kinds[m.group(1)] = m.group(2)

        def world(name):
            while name in kinds:
                name = kinds[name]
            return name in ("UWorldSubsystem", "UTickableWorldSubsystem")

        for path, code in self.code.items():
            for m in re.finditer(r"(\w*GameInstance\w*(?:\(\))?)\s*(?:->|\.)\s*GetSubsystem<\s*(U\w+)\s*>", code):
                if world(m.group(2)):
                    self.report(path, lineOf(code, m.start()), "world-subsystem",
                                f"{m.group(2)} belongs to the world: World->GetSubsystem<{m.group(2)}>()")
            for m in re.finditer(r"(\bWorld|GetWorld\(\))\s*(?:->|\.)\s*GetSubsystem<\s*(U\w+)\s*>", code):
                if m.group(2) in kinds and not world(m.group(2)):
                    self.report(path, lineOf(code, m.start()), "world-subsystem", f"{m.group(2)} is not a world subsystem")

    def newInclude(self):
        known = self.root / "tools" / "known_includes.txt"
        if not known.exists():
            return
        names = set(known.read_text(encoding="utf-8").split())
        own = {p.name for p in (self.root / "game").rglob("*.h")}
        for path, text in self.files.items():
            for m in re.finditer(r'^\s*#\s*include\s*"([^"]+)"', blankComments(text), re.M):
                inc = m.group(1)
                if inc not in names and inc.split("/")[-1] not in own and not inc.endswith(".generated.h"):
                    self.report(path, lineOf(text, m.start(1)), "new-include",
                                f'"{inc}" was never compiled here: find it in the engine folder, then add it to tools/known_includes.txt')

    def lostInclude(self):
        known = self.root / "tools" / "known_includes.txt"
        if not known.exists():
            return
        engine = {Path(n).stem: n for n in known.read_text(encoding="utf-8").split() if n.endswith(".h")}
        includes = {p: re.findall(r'^\s*#\s*include\s*["<]([^">]+)', t, re.M) for p, t in self.files.items()}
        own = {p.name: p for p in self.files}

        def reached(path, seen):
            for inc in includes[path]:
                name = inc.split("/")[-1]
                if name not in seen:
                    seen.add(name)
                    if name in own:
                        reached(own[name], seen)
            return seen

        for path, code in self.code.items():
            if path.suffix != ".cpp":
                continue
            there = None
            for name in set(re.findall(r"\b[UA]([A-Z]\w+)\b", code)) & (engine.keys() - ALWAYS_THERE):
                there = there or reached(path, {path.name})
                if engine[name].split("/")[-1] in there:
                    continue
                m = re.search(rf"\b[UA]{name}::|\b(?:NewObject|Cast|CreateDefaultSubobject|LoadObject|TActorIterator|GetSubsystem|FindComponentByClass)<[UA]{name}>", code)
                for v in re.finditer(rf"\b[UA]{name}\s*\*\s*(?:const\s+)?(\w+)", code):
                    m = m or re.search(rf"\b{v.group(1)}\s*->", code[v.end():]) and v
                if m:
                    self.report(path, lineOf(code, m.start()), "lost-include", f'it needs #include "{engine[name]}"')

    def clipRate(self):
        for path, code in self.code.items():
            for m in re.finditer(r"(?:\.|->)SetFrameRate\(\s*FFrameRate\(\s*(?!\d)", code):
                self.report(path, lineOf(code, m.start()), "clip-rate", "the engine takes only a multiple or a factor of the clip's own rate: keep that, set RateScale")

    def earlyPackage(self):
        for path, code in self.code.items():
            for m in re.finditer(r"^\t(?:static )?[\w:<>]+[*&]* ?(\w+)\([^;{}]*\)\n\t\{\n(.*?)^\t\}\n", code, re.M | re.S):
                name, body = m.group(1), m.group(2)
                for made in re.finditer(r"(\w+) = CreatePackage\(", body):
                    again = re.search(r"\b%s\(" % name, body[made.end():])
                    if again and re.search(r"\b%s\b" % made.group(1), body[made.end() + again.end():]):
                        self.report(path, lineOf(code, m.start(2) + made.start()), "early-package", "%s() calls itself before %s is used: an empty package may be cleared away by then" % (name, made.group(1)))

    def noApi(self):
        """Free functions, and member functions whose name only one sim class has, that are declared without COLONY_API,
        have their body in a .cpp, and are called from game/Source."""
        public = self.root / "game" / "Plugins" / "ColonySim" / "Source" / "ColonySim" / "Public" / "ColonySim"
        private = public.parent.parent / "Private"
        if not public.exists():
            return
        bodies = "\n".join(blankComments(p.read_text(encoding="utf-8", errors="replace"), strings=True) for p in private.rglob("*.cpp"))
        defined = set(re.findall(r"\b(\w+)::(~?\w+)\s*\([^;{}]*\)[^;{}]*\{", bodies))
        free = set(re.findall(r"^[\w:<>,&*\s\[\]]*?[\s&*](\w+)\s*\([^;{}]*\)\s*(?:const\s*)?(?:noexcept\s*)?\{", bodies, re.M))
        members, count = {}, {}
        frees = {}
        for header in sorted(public.glob("*.h")):
            text = blankComments(header.read_text(encoding="utf-8", errors="replace"), strings=True)
            inside = []
            for m in re.finditer(r"\b(class|struct)\s+(COLONY_API\s+)?(?:alignas\([^)]*\)\s*)?([A-Z]\w*)\s*(?:final\s*)?(?::[^;{]*)?\{", text):
                end = bodyEnd(text, m.end() - 1)
                inside.append((m.start(), end))
                for d in re.finditer(r"(?:^|(?<=[;{}])|(?<=[^:]:)(?!:))\s*((?:\[\[\w+\]\]\s*)?[\w:<>,&*\s]*?[\s&*])(\w+)\s*\([^;{}]*\)[^;{}()]*;", text[m.end():end]):
                    name = d.group(2)
                    count.setdefault(name, set()).add(m.group(3))
                    if not m.group(2) and "COLONY_API" not in d.group(1) and (m.group(3), name) in defined:
                        members.setdefault(name, (m.group(3), header.name))
                for d in re.finditer(r"[\w>&*\]]\s*[\s&*](\w+)\s*\(", text[m.end():end]):
                    count.setdefault(d.group(1), set()).add(m.group(3))
            for d in re.finditer(r"^((?:\[\[\w+\]\]\s*)?(?:COLONY_API\s+)?[\w:<>,&*][\w:<>,&* ]*[\s&*])(\w+)\s*\([^;{}]*\)\s*(?:noexcept\s*)?;", text, re.M):
                if not any(a < d.start() < b for a, b in inside):
                    if "COLONY_API" in d.group(1):
                        frees[d.group(2)] = None
                    elif d.group(2) in free and frees.get(d.group(2), 1):
                        frees[d.group(2)] = header.name
        for path, code in self.code.items():
            for m in re.finditer(r"\bcolony::(\w+)\s*\(", code):
                if frees.get(m.group(1)):
                    self.report(path, lineOf(code, m.start()), "no-api",
                                f"colony::{m.group(1)} ({frees[m.group(1)]}) has no COLONY_API: it won't link")
            for m in re.finditer(r"(?:\.|->)([a-z]\w*)\s*\(", code):
                hit = members.get(m.group(1))
                if hit and len(count.get(m.group(1), ())) == 1:
                    self.report(path, lineOf(code, m.start()), "no-api",
                                f"{hit[0]}::{m.group(1)} ({hit[1]}) has no COLONY_API: it won't link")
            for m in re.finditer(r"\bcolony::([A-Z]\w*)::(\w+)\s*\(", code):
                hit = members.get(m.group(2))
                if hit and hit[0] == m.group(1):
                    self.report(path, lineOf(code, m.start()), "no-api", f"{hit[0]}::{m.group(2)} ({hit[1]}) has no COLONY_API: it won't link")

    def liveList(self, path):
        code = self.code[path]
        if "ImGui::" not in code:
            return
        for m in re.finditer(r"\bfor\s*\(\s*(?:const\s+)?(?:auto|[\w:<>, ]+?)\s*[&*]+\s*(?:\w+|\[[^\]]*\])\s*:\s*([^;{]*)\)\s*\{", code):
            source = self.fromSim(code[:m.start()], m.group(1))
            if not source or re.search(r"defs\(\)|recipes\(\)|rules\(\)|kinds\(\)|GetCurrentSnapshot|\(\w[^()]*\)\s*$", source):
                continue
            body = code[m.end():bodyEnd(code, m.end() - 1)]
            order = re.search(r"\b(?:Submit|Order|Send\w*)\s*\([^;]*;(?P<after>[^}]*)", body)
            if order and not re.search(r"\b(break|return)\b", order.group("after")):
                self.report(path, lineOf(code, m.start()), "live-list",
                            f"the loop over {m.group(1).strip()} gives an order inside; loop over a copy, or leave the loop after it")

    @staticmethod
    def fromSim(before, source):
        """What a loop runs over, with references followed back to the sim; "" for a copy or anything else."""
        for _ in range(4):
            root = re.match(r"[\s*(]*(\w+)", source)
            if not root:
                return ""
            if re.search(r"^Sim$|GetSim$|GetColonySim$", root.group(1)) or "GetSim()" in source:
                return source if "." in source or "->" in source else ""
            names = list(re.finditer(r"([&*]?)\s*\b" + root.group(1) + r"\s*=\s*([^;{]+);", before))
            if not names or not names[-1].group(1):
                return ""
            source = names[-1].group(2) + source[root.end():]
        return ""

    def staleSim(self, path):
        for m in re.finditer(r"!\s*(BuiltSim|LastSim)\b(?!\s*(?:->|\())|\b(BuiltSim|LastSim)\s*==\s*nullptr", self.code[path]):
            line = self.code[path].splitlines()[lineOf(self.code[path], m.start()) - 1]
            if not re.search(r"GetSim\(\)\s*[!=]=", line):
                self.report(path, lineOf(self.code[path], m.start()), "stale-sim",
                            "a remembered sim may be freed: compare it with the bridge's GetSim(), not with null")

    def stepEdge(self, path):
        if path.name.startswith("SmokeTest"):
            return
        for m in re.finditer(r"!\s*Before->\w+|\bBefore->\w+\s*!=|!=\s*Before->|(?<!!)\bBefore->\w+\.empty\(\)", self.code[path]):
            self.report(path, lineOf(self.code[path], m.start()), "step-edge",
                        "Before is one step back, a frame may be several or none: compare with the view last drawn")

    def wrongFrame(self, path):
        test = re.fullmatch(r"SmokeTest(\w+)\.cpp", path.name)
        if not test or test.group(1) in OLD_TESTS:
            return
        code = self.code[path]
        # Names that hold this frame's length, and those that hold the sim's steps since the last look.
        lengths = set(re.findall(r"\b(\w+)\s*=\s*(?:FMath::\w+\()?(?:GetWorld\(\)->)?GetDeltaSeconds\(\)", code))
        length = r"(?:GetWorld\(\)->GetDeltaSeconds\(\)|(?<![\w>.])(?:" + "|".join(sorted(lengths) or ["$^"]) + r")\b)"
        steps = r"(?:static_cast<\w+>\()?\(*\w+\s*-\s*\w+->\w*Steps?\b"
        way = re.compile(r"(?:Dist\w*|Distance)\(|\.Size(?:2D)?\(\)|AngularDistance")
        for m in re.finditer(r"[^;{}]+", code):
            text = m.group(0)
            limit = re.search(r"\d\.?\d*f?\s*\*\s*" + length, text)
            judged = re.search(r"\b(?:Allowed|Limit|Worst\w*|\w*Jump\w*)\s*=", text) or re.search(r"\bif\s*\([^;]*[<>]", text)
            pace = way.search(text) and re.search(r"/\s*(?:FMath::Max\([\d.f]+,\s*)?(?:" + length + "|" + steps + ")", text)
            hit = pace or (limit if judged else None)
            if hit:
                self.report(path, lineOf(code, m.start() + hit.start()), "wrong-frame",
                            "what a test sees was drawn in the frame before: measure by the longer of this frame and the last")

    def slowPhysics(self):
        clock = next((p for p in self.files if p.name == "PhysicsClock.h"), None)
        ini = self.root / "game" / "Config" / "DefaultEngine.ini"
        if clock is None or not ini.exists():
            return
        ours = re.search(r"MaxFrameSeconds\s*=\s*([\d.]+)f", self.code[clock])
        text = ini.read_text(encoding="utf-8", errors="replace")
        section = re.search(r"^\[/Script/Engine\.PhysicsSettings\][^\n]*\n(.*?)(?=^\[|\Z)", text, re.M | re.S)
        have = {k: float(v) for k, v in re.findall(r"^(Max\w+)=([\d.]+)", section.group(1) if section else "", re.M)}
        limit, substeps = have.get("MaxPhysicsDeltaTime", 1 / 30), have.get("MaxSubsteps", 6) * have.get("MaxSubstepDeltaTime", 1 / 60)
        if ours is None or abs(limit - float(ours.group(1))) > 1e-4 or limit > substeps + 1e-4:
            self.report(clock, 1, "slow-physics", f"MaxPhysicsDeltaTime is {limit:.3f} s in DefaultEngine.ini (nothing written: 0.033): "
                        f"it must be MaxFrameSeconds and at most MaxSubsteps of a substep ({substeps:.3f} s)")

    def defNames(self):
        names = {}
        for folder in (self.root / "data" / "defs").glob("*"):
            for file in folder.glob("*.json"):
                try:
                    entries = json.loads(file.read_text(encoding="utf-8"))
                except ValueError:
                    continue  # check_defs.py says so
                for entry in entries if isinstance(entries, list) else [entries]:
                    if isinstance(entry, dict) and "defName" in entry:
                        names.setdefault(folder.name, set()).add(entry["defName"])
        return names

    def smokes(self):
        defs = self.defNames()
        everything = "\n".join(self.code.values())
        map_file = self.root / "tools" / "pcqueue" / "smoke_map.json"
        mapped = map_file.read_text(encoding="utf-8") if map_file.exists() else None
        hub = next((t for p, t in self.files.items() if p.name == "SmokeTest.cpp"), "")
        for path, text in self.files.items():
            if not re.fullmatch(r"SmokeTest\w+\.cpp", path.name):
                continue
            code = blankComments(text)
            old = path.stem[len("SmokeTest"):] in OLD_TESTS

            def miss(kind, name, at):
                if kind in defs and name not in defs[kind]:
                    self.report(path, lineOf(code, at), "smoke-name", f"data/defs/{kind} has no '{name}'")

            for m in re.finditer(r'\bScenario\s*=\s*TEXT\("(\w+)"\)', code):
                miss("Scenarios", m.group(1), m.start())
            for m in re.finditer(r'\b(?:idOf|find)\("(\w+)",\s*"(\w+)"\)', code):
                miss(m.group(1), m.group(2), m.start())
            for m in re.finditer(r'\b(?:things\(\)\.spawn\w*\(|SpawnThingCommand\{)"(\w+)"', code):
                miss("Things", m.group(1), m.start())
            for m in re.finditer(r'\b(?:StartRaidCommand|StartStrategyRaidCommand|StartVisitCommand|AdjustGoodwillCommand)\{"(\w+)"', code):
                miss("Factions", m.group(1), m.start())
            for m in re.finditer(r'\bStartStrategyRaidCommand\{"\w+",[^,}]*,[^,}]*,\s*"(\w+)"', code):
                if m.group(1) not in STRATEGIES:
                    self.report(path, lineOf(code, m.start()), "smoke-name", f"there is no raid strategy '{m.group(1)}'")
            for m in re.finditer(r"\bSetLineageCommand\{\s*([\w>.-]+)\s*,", code):
                if re.search(re.escape(m.group(1)) + r"\s*=[^;=]*\bspawn\(", code[:m.start()]) and "PawnLooks" not in code:
                    self.report(path, lineOf(code, m.start()), "bare-pawn",
                                "a pawn made with things().spawn has no looks, so it can't become another people: give it PawnLooks first")
            for m in re.finditer(r"void\s+USmokeTestSubsystem::(Build(\w+)Phases)\s*\(", code):
                if len(re.findall(r"(?<!::)\b" + m.group(1) + r"\s*\(\s*\)\s*;", everything)) < 2:
                    self.report(path, lineOf(code, m.start()), "smoke-map", f"{m.group(1)} is declared but never called")
                called = re.search(r'TEXT\("(\w+)"\)[^{}]*\{\s*' + m.group(1) + r"\(\)", hub)
                if mapped is not None and called and not old and f'"{called.group(1)}' not in mapped:
                    self.report(path, lineOf(code, m.start()), "smoke-map", f"tools/pcqueue/smoke_map.json never names '{called.group(1)}'")
            for m in re.finditer(r"\.Setup\s*=\s*\[", code):
                body = code[m.start():bodyEnd(code, code.find("()", m.end()))]
                take = re.search(r"ControlPawnCommand\{\s*[^\s}]", body)
                if take and "StartSim(" in body[:take.start()]:
                    self.report(path, lineOf(code, m.start() + take.start()), "control-at-start",
                                "take control in a later phase than StartSim, or the player's view takes the pawn over")
                pick = re.search(r"SelectBuilding\(", body)
                if pick and "StartSim(" in body[:pick.start()]:
                    self.report(path, lineOf(code, m.start() + pick.start()), "menu-at-start",
                                "pick from the build menu in a later phase than StartSim: it reads the new game's list in its own tick")
                tab = re.search(r"OpenTab\(\s*EHudTab::(?!None)", body)
                if tab and "StartSim(" in body[:tab.start()]:
                    self.report(path, lineOf(code, m.start() + tab.start()), "menu-at-start",
                                "open the tab in a later phase than StartSim: the hud closes every window in its first frame with a new game")
            for m in re.finditer(r"\b(?:kinds|all|defs)\(\)\s*\.size\(\)\s*[!=]=\s*[1-9]", code):
                self.report(path, lineOf(code, m.start()), "def-count", "a fixed number of data entries: the next new one fails this test on the PC")
            tried = re.search(r"HudRoadKinds\[\]\s*=\s*\{([^}]*)\}", code)
            roads = self.root / "data" / "defs" / "Roads"
            if tried and roads.is_dir():
                names = set(re.findall(r'TEXT\("(\w+)"\)', tried.group(1)))
                kinds = {d["defName"] for f in roads.glob("*.json") for d in json.loads(f.read_text(encoding="utf-8")) if d.get("type") == "kind"}
                if names != kinds:
                    self.report(path, lineOf(code, tried.start()), "road-strip", f"differs from data/defs/Roads: {', '.join(sorted(names ^ kinds))}")
            stop = re.search(r"SetSpeed\(\s*0\s*\)", code)
            order = re.search(r"\bSubmit\(", code[stop.end():]) if stop else None
            if order and not re.search(r"\bStepOnce\(|\bSetSpeed\(\s*[^0\s]", code):
                self.report(path, lineOf(code, stop.end() + order.start()), "paused-order",
                            "the sim is paused and never steps: this order waits for ever; StepOnce() after it")
            if not old and "MaxPhaseStep" not in text:
                for m in re.finditer(r"\.WarmupSeconds\s*=\s*([\d.]+)f?\s*;(?:(?!\.WarmupSeconds).)*?\.MeasureSeconds\s*=\s*([\d.]+)f?\s*;", code, re.S):
                    if float(m.group(1)) + float(m.group(2)) < SHORT_PHASE_S:
                        self.report(path, lineOf(code, m.start()), "short-phase",
                                    "one frozen frame can use up this phase; set MaxPhaseStep = 0.1f at the top of the test")
                        break


def main():
    found = Lessons().run()
    for path, line, code, msg in found:
        print(f"{path}({line}): error {code}: {msg}")
    print(f"check_lessons: {len(found)} problem(s)")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
