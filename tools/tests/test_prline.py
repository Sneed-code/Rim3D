"""Tests for tools/prline/backlog.py: the line works on one PR until it is merged, and only exit 0 is the fast lane."""

import importlib.util
import io
import json
import os
import subprocess
import sys
import tempfile
import time
import types
import unittest
from contextlib import redirect_stdout
from pathlib import Path

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "prline"))
import backlog  # noqa: E402

REAL_REQUEUE = backlog.requeueChanged


class PrLineTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.home = Path(tmp.name)
        (self.home / "logs").mkdir()
        self.started = started = []

        class Proc:
            def __init__(self, cmd, stdout=None, **_kw):
                started.append(int(cmd[-1]))
                stdout.close()
                self.returncode = None

            def poll(self):
                return self.returncode

        fakes = dict(HOME=self.home, GAME=self.home / "game", MERGE=self.home / "none", TODO=self.home / "todo.json",
                     EVENTS=self.home / "events.log", night=lambda: False, requeueChanged=lambda: None,
                     subprocess=types.SimpleNamespace(Popen=Proc, STDOUT=None))
        for k, v in fakes.items():
            self.addCleanup(setattr, backlog, k, getattr(backlog, k))
            setattr(backlog, k, v)
        self.procs, self.state = {}, dict(start=0.0, look=0.0)

    def step(self):
        with redirect_stdout(io.StringIO()):
            return backlog.schedStep(self.procs, backlog.HangCheck(), self.state)

    def end(self, pr, status=None, code=0):
        self.procs[pr].returncode = code
        if status:
            backlog.setStatus(pr, status)

    def test_the_biggest_files_side_by_side_leave_a_gigabyte(self):
        """cl.exe's peaks on this PC, biggest first (GB, 2026-12-27): whatever is free, at least 1 GB stays free with two jobs or more."""
        peaks = [9.1, 5.7, 3.9, 3.9]
        for tenths in range(20, 320):
            free = tenths / 10
            n = backlog.prtest.ptActions(free, backlog.JOB_GB, backlog.KEEP_GB, backlog.ACTIONS)
            if n > 1:
                self.assertGreater(free - sum(peaks[:n]), 1.0, (free, n))

    def test_one_pr_until_it_is_merged(self):
        backlog.writeTodo([dict(pr=1, status="todo"), dict(pr=2, status="todo")])
        self.step()
        self.step()
        self.assertEqual(self.started, [1])
        self.end(1, "failed")
        self.step()
        self.step()
        self.assertEqual(self.started, [1])  # a failed PR holds the line
        backlog.editTodo(1, status="todo")  # its fix was pushed
        self.step()
        self.end(1, code=3)  # a crash is no verdict: again, but 10 min later (fix 1)
        self.step()
        self.assertEqual(self.started, [1, 1])
        self.assertGreater(backlog.readTodo()[0]["notBefore"], backlog.time.time() + 500)
        backlog.editTodo(1, notBefore=0)
        self.step()
        self.assertEqual(self.started, [1, 1, 1])
        self.end(1, "merged")
        self.step()
        self.assertEqual(self.started, [1, 1, 1, 2])
        self.end(2, "merged")
        self.assertTrue(self.step())

    def updates(self):
        done = []
        self.addCleanup(setattr, backlog, "gameUpdate", backlog.gameUpdate)
        backlog.gameUpdate = lambda _tag: (done.append(len(self.started)), (True, ""))[1]
        return done

    def test_one_game_update_when_the_line_is_empty(self):
        done = self.updates()
        backlog.writeTodo([dict(pr=1, status="todo"), dict(pr=2, status="todo")])
        for pr in (1, 2):
            self.step()
            self.end(pr, "merged")
            (self.home / "update.due").write_text("x")
        self.assertFalse(self.step())
        self.assertEqual(done, [2])  # once, after the second PR
        self.assertTrue(self.step())
        self.assertEqual(done, [2])

    def test_setting_updates_after_each_merge(self):
        done = self.updates()
        backlog.writeTodo([dict(pr=1, status="todo"), dict(pr=2, status="todo")])
        self.step()
        self.end(1, "merged")
        (self.home / "update.due").write_text("1")
        (self.home / "settings.json").write_text('{"updateAfterEachMerge": true}')  # flipped while the line runs
        self.step()
        self.assertEqual((done, self.started), ([1], [1]))  # the update first, then the next PR
        self.step()
        self.assertEqual(self.started, [1, 2])

    def test_a_held_update_waits_and_keeps_the_art_source(self):
        done = self.updates()
        backlog.writeTodo([])
        copy = self.home / "Rim3D-base"
        (copy / ".git").mkdir(parents=True)
        (copy / "game" / "Content").mkdir(parents=True)
        backlog.setArtSource(copy)
        (self.home / "update.due").write_text("1")
        (self.home / "settings.json").write_text('{"holdGameUpdate": true}')
        self.assertTrue(self.step())  # nothing to do: the line ends
        self.assertEqual((done, backlog.artSource()), ([], copy))
        (self.home / "settings.json").write_text("{}")
        self.step()
        self.assertEqual(len(done), 1)

    def test_art_comes_from_the_last_merged_copy(self):
        copies = [self.home / f"Rim3D-pr{n}" for n in (1, 2)]
        for c in copies:
            (c / ".git").mkdir(parents=True)
            (c / "game" / "Content").mkdir(parents=True)
        gone = []
        self.addCleanup(setattr, backlog, "safeDelete", backlog.safeDelete)
        self.addCleanup(setattr, backlog, "shutil", backlog.shutil)
        backlog.safeDelete = gone.append
        backlog.shutil = types.SimpleNamespace(disk_usage=lambda _p: types.SimpleNamespace(free=0))
        with redirect_stdout(io.StringIO()):
            self.assertEqual(backlog.artSource(), backlog.GAME)
            backlog.setArtSource(copies[0])
            self.assertEqual((backlog.artSource(), gone), (copies[0], []))
            backlog.setArtSource(copies[1])
            self.assertEqual((backlog.artSource(), gone), (copies[1], [copies[0]]))
            backlog.setArtSource(None)
        self.assertEqual((backlog.artSource(), gone), (backlog.GAME, copies))
        trial = self.home / "Rim3D-base"  # a trial's copy is the next pack's: never deleted
        (trial / ".git").mkdir(parents=True)
        (trial / "game" / "Content").mkdir(parents=True)
        with redirect_stdout(io.StringIO()):
            backlog.setArtSource(trial)
            backlog.setArtSource(None)
        self.assertEqual(gone, copies)

    def test_materials_point_at_the_new_copy(self):
        f = self.home / "Rim3D-pr700" / "game" / "Saved" / "MakeHuman" / "A" / "materials.json"
        f.parent.mkdir(parents=True)
        f.write_bytes(b'{"c": "C:\\\\Dev\\\\Rim3D-pr634\\\\game/Saved/x.png", "d": "C:\\\\Dev\\\\Rim3D\\\\game/Saved/x.png"}')
        os.utime(f, (1000, 1000))
        backlog.relocate(self.home / "Rim3D-pr700")
        self.assertEqual(f.read_bytes(),
                         b'{"c": "C:\\\\Dev\\\\Rim3D-pr700\\\\game/Saved/x.png", "d": "C:\\\\Dev\\\\Rim3D\\\\game/Saved/x.png"}')
        self.assertEqual(f.stat().st_mtime, 1000)

    def test_fast_lane_only_on_exit_0(self):
        self.assertFalse(backlog.fastLane(7))  # no fastlane.py there
        script = self.home / "game" / "tools" / "fastlane.py"
        script.parent.mkdir(parents=True)
        import subprocess
        backlog.subprocess = subprocess
        self.addCleanup(setattr, backlog, "NOWIN", backlog.NOWIN)
        if sys.platform != "win32":
            backlog.NOWIN = 0
        for code, fast in ((0, True), (1, False), (2, False)):
            script.write_text(f"import sys\nsys.exit({code} if sys.argv[1:] == ['--pr', '7'] else 9)\n")
            with redirect_stdout(io.StringIO()):
                self.assertEqual(backlog.fastLane(7), fast)

    def runOne(self, ci, fast=False, missing=(), smokes=()):
        """one() up to the compile, with GitHub's checks in state `ci`; returns (what happened, the PR's entry)."""
        seen = []
        gh = dict(state="open", head=dict(ref="b", sha="abc"))

        class Warm:
            def __init__(self, _queue, cfg):
                self.w, self.game = Path(cfg["dir"]), Path(cfg["game"])

            def ensure(self):
                pass

            def reset(self, *_a, **_kw):
                pass

            def build(self, _tag):
                seen.append("compile")
                return False, "no.log"

        fakes = dict(warmCfg=lambda _q: dict(repo="r", game=str(self.home / "game")), Warm=Warm,
                     ghJson=lambda *_a: gh, ciState=lambda *_a: ci, noChecks=lambda *_a: False,
                     git=lambda *_a, **_kw: types.SimpleNamespace(returncode=0, stdout=""), gitOut=lambda *_a: "base",
                     ptBadSmokes=lambda specs, _hub: [x for x in specs if x == "sites"],
                     errorLines=lambda _l: [], mergePr=lambda *_a, **_kw: seen.append("merge") or (False, "red"))
        old = backlog.prtest
        self.addCleanup(setattr, backlog, "prtest", old)
        backlog.prtest = types.SimpleNamespace(**fakes)
        for k, v in dict(comment=lambda *_a: seen.append("comment"), fastLane=lambda _p: fast, Path=self.path,
                         RESULTS=self.home, mirrorExports=lambda *_a: None, relocate=lambda *_a: None,
                         missingFiles=lambda *_a: list(missing), waitDay=lambda *_a: None, waitQueue=lambda *_a: None, waitRam=lambda *_a: None).items():
            self.addCleanup(setattr, backlog, k, getattr(backlog, k))
            setattr(backlog, k, v)
        env = {k: os.environ.get(k) for k in ("TMP", "TEMP")}
        self.addCleanup(lambda: [os.environ.pop(k, None) if v is None else os.environ.__setitem__(k, v)
                                 for k, v in env.items()])
        backlog.writeTodo([dict(pr=1, status="running", smokes=list(smokes))])
        with redirect_stdout(io.StringIO()):
            backlog.one(1)
        return seen, backlog.readTodo()[0]

    FROZE = ("LogEngine: Ignoring very large delta of 40.0 seconds in calls\n"  # loading: doesn't count
             "LogSmoke: Display: Phase 1/3 'a'\nLogEngine: Ignoring very large delta of 3.1 seconds in calls\n"
             "LogEngine: Ignoring very large delta of 31.5 seconds in calls\n")

    def finishWith(self, specs, results, entry=None, ulog="", free=20.0, programs=(), touched=None, moved=False, **kw):
        """finish() with made-up smokes: results = {name: [(passed, log text), ...]}, what the fix touched (None: everything).
        Returns (order run, end, entry); self.told = the comments sent while the test went on."""
        ran, copy, end = [], self.home / "copy", []
        logs = copy / "game" / "Saved" / "Logs"
        logs.mkdir(parents=True, exist_ok=True)
        self.told, self.failed = [], {}
        warm = types.SimpleNamespace(w=copy, changed=lambda *_a: [])

        def smoke(spec, _tag):
            name = spec.split()[0]
            ran.append(name)
            (logs / "Rim3D.log").write_text(ulog)
            good, text = results.get(name, [(True, "")]).pop(0)
            out = self.home / f"{name}.log"
            out.write_text(text)
            return good, out

        warm.smoke = smoke
        old = backlog.prtest, backlog.pcqueue
        self.addCleanup(lambda: (setattr(backlog, "prtest", old[0]), setattr(backlog, "pcqueue", old[1])))
        backlog.prtest = types.SimpleNamespace(ptSmokeMap=lambda _p: {}, ptSmokesFor=lambda *_a: [],
                                               ptSmokeName=lambda s: s.split()[0], ciState=lambda *_a: "green",
                                               freeRamGb=lambda: free, gitOut=lambda *_a: "new",
                                               ghJson=lambda *_a: dict(head=dict(sha="other" if moved else "abc")),
                                               git=lambda *_a, **_kw: types.SimpleNamespace(returncode=0, stdout="x\n"))
        backlog.pcqueue = types.SimpleNamespace(pcqSnapshot=lambda: {i: (0, 0, 0, 0, n) for i, n in enumerate(programs)})
        for k, v in dict(waitDay=lambda *_a: None, waitQueue=lambda *_a: None, touchedSmokes=lambda *_a: touched,
                         earlyComment=lambda _pr, _cfg, _sha, note, *_a: self.told.append(note),
                         mergeAndUpdate=lambda *a: end.append(("pass", a[-1]))).items():
            self.addCleanup(setattr, backlog, k, getattr(backlog, k))
            setattr(backlog, k, v)
        e = dict(pr=1, status="running", smokes=specs, **(entry or {}))
        backlog.writeTodo([e])
        with redirect_stdout(io.StringIO()):
            backlog.finish(1, e, "pr1", dict(repo="r"), copy, warm, "b", "abc", "base",
                           lambda note, **extra: (self.failed.update(extra), end.append(("fail", note))), **kw)
        return ran, end[0], backlog.readTodo()[0]

    def test_a_smoke_the_pc_froze_in_runs_once_more(self):
        ran, end, _ = self.finishWith(["a", "b"], {"a": [(False, "blow missed"), (True, "")]}, ulog=self.FROZE)
        self.assertEqual(ran, ["a", "a", "b"])
        self.assertEqual(end, ("pass", "a, b; ran twice: a (the PC froze for 32 s)"))
        self.assertEqual((self.home / "a-first.log").read_text(), "blow missed")

    def test_failing_twice_in_frozen_runs_is_a_fail(self):
        ran, end, _ = self.finishWith(["a"], {"a": [(False, "x"), (False, "x")]}, ulog=self.FROZE)
        self.assertEqual((ran, end), (["a", "a"], ("fail", "smoke failed: a (every time)")))

    def test_a_fail_without_a_freeze_and_a_crash_stay_fails(self):
        """The second run only says how it fails; passing it changes nothing."""
        ran, end, _ = self.finishWith(["a", "b"], {"a": [(False, "blow missed"), (True, "")]})
        self.assertEqual((ran, end), (["a", "a", "b"], ("fail", "smoke failed: a (sometimes)")))
        self.assertEqual(Path(self.failed["logs"]["a"]).read_text(), "blow missed")  # the log of the fail, not of the pass

    def test_a_crash_in_a_frozen_run_is_a_fail(self):
        ran, end, _ = self.finishWith(["a"], {"a": [(False, "CRASH: access violation"), (True, "")]}, ulog=self.FROZE)
        self.assertEqual((ran, end), (["a", "a"], ("fail", "smoke failed: a (sometimes)")))

    def test_too_little_memory_runs_once_more(self):
        ran, end, _ = self.finishWith(["a"], {"a": [(False, "x"), (True, "")]}, free=1.0)
        self.assertEqual((ran, end[0]), (["a", "a"], "pass"))  # and doesn't wait: none of the programs is ours

    def test_what_failed_last_time_runs_first(self):
        last = dict(failedSmokes=["c"], failKinds={"c": "every time"})
        ran, end, e = self.finishWith(["a", "b", "c"], {}, last)
        self.assertEqual((ran, end[0], e["failedSmokes"]), (["c", "a", "b"], "pass", []))

    def test_a_round_goes_to_its_end_and_tells_the_first_fail_at_once(self):
        """Failing again used to end the round: the next fault showed only a round later."""
        bad = {"d": [(False, "x"), (False, "x")], "b": [(False, "y"), (False, "y")]}
        ran, end, _ = self.finishWith(["a", "b", "c", "d", "e", "f"], bad, dict(failedSmokes=["d"]))
        self.assertEqual((ran, end), (["d", "d", "a", "b", "b", "c", "e", "f"], ("fail", "smoke failed: d (every time), b (every time)")))
        self.assertEqual((self.told, self.failed["kinds"]), (["smoke failed: d (every time)"], {"d": "every time", "b": "every time"}))

    def test_no_early_word_when_the_test_is_nearly_done(self):
        self.finishWith(["a", "b"], {"a": [(False, "x"), (False, "x")]})
        self.assertEqual(self.told, [])

    PASSED = {n: dict(head="old", spec=n) for n in ("load", "a", "b", "c")}

    def test_passes_the_fix_does_not_touch_are_kept(self):
        last = dict(failedSmokes=["c"], failKinds={"c": "every time"}, passes=self.PASSED)
        ran, end, e = self.finishWith(["load", "a", "b", "c", "d"], {}, last, touched={"b"})
        self.assertEqual(ran, ["c", "load", "b", "d"])  # d never ran before; load and what failed always run
        self.assertEqual(end, ("pass", "c, load, b, d, a; passes kept from the last test: a"))
        self.assertEqual((e["passes"]["a"]["head"], e["passes"]["b"]["head"]), ("old", "new"))

    def test_a_change_that_may_touch_anything_runs_everything(self):
        ran, _, _ = self.finishWith(["load", "a", "b"], {}, dict(passes=self.PASSED), touched=None)
        self.assertEqual(sorted(ran), ["a", "b", "load"])

    def test_a_smoke_with_other_options_runs_again(self):
        ran, _, _ = self.finishWith(["a -X", "b"], {}, dict(passes=self.PASSED), touched=set())
        self.assertEqual(ran, ["a"])

    def test_a_pass_is_kept_at_once_and_a_fail_never(self):
        _, _, e = self.finishWith(["a", "b"], {"b": [(False, "x"), (True, "")]})
        self.assertEqual(e["passes"], {"a": dict(head="new", spec="a")})

    def test_a_fail_stands_when_the_pc_goes_off_in_the_middle(self):
        """The fail came before the shutdown; the test goes on the next morning with the same commit."""
        _, _, e = self.finishWith(["a", "b"], {"a": [(False, "x"), (True, "")]})
        self.assertEqual(e["roundFails"]["abc"]["a"][0], "sometimes")
        ran, end, _ = self.finishWith(["a", "b", "c"], {}, dict(roundFails=e["roundFails"], passes=e["passes"]), touched=set())
        self.assertEqual((ran, end), (["c"], ("fail", "smoke failed: a (sometimes)")))
        ran, end, _ = self.finishWith(["a"], {}, dict(roundFails={"an older commit": e["roundFails"]["abc"]}))
        self.assertEqual((ran, end[0]), (["a"], "pass"))

    def test_a_fault_that_comes_and_goes_must_pass_three_times(self):
        ran, end, _ = self.finishWith(["a"], {"a": [(True, "")] * 3}, dict(failedSmokes=["a"], failKinds={"a": "sometimes"}))
        self.assertEqual((ran, end[0]), (["a"] * 3, "pass"))
        ran, end, _ = self.finishWith(["a"], {"a": [(True, ""), (False, "x"), (False, "x")]}, dict(failedSmokes=["a"]))
        self.assertEqual((ran, end), (["a"] * 3, ("fail", "smoke failed: a (sometimes)")))

    def test_after_a_failed_art_step_the_smokes_still_tell(self):
        ran, end, e = self.finishWith(["a", "b"], {"b": [(False, "x"), (False, "x")]}, badArt=True)
        self.assertEqual((ran, end, e.get("passes")), (["a", "b", "b"], ("fail", "smoke failed: b (every time)"), None))
        ran, end, _ = self.finishWith(["a", "b"], {}, badArt=True, moved=True)
        self.assertEqual((ran, end), ([], ("fail", "no smoke failed")))  # its fix was pushed: on to the new test

    STEP = dict(name="late", run=[], after=["other"], makes=["made.txt"])

    def test_a_failed_art_step_is_tried_again_after_a_fix_outside_its_inputs(self):
        """730, 12-26: only the order of the steps changed. update.py skips such a step and ends with 0."""
        spec = importlib.util.spec_from_file_location("upd730", Path(backlog.__file__).resolve().parents[1] / "update.py")
        update = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(update)
        copy = self.home / "copy"
        f = copy / "game" / "Saved" / "ArtSteps" / "stamps.json"
        f.parent.mkdir(parents=True)
        f.write_text(json.dumps({"late": dict(failed="same", failedBy=update.OWN_TAG), "other": dict(done="x")}))

        def decision():
            return update.plan([self.STEP], json.loads(f.read_text()), {"late": "same"}, root=copy)[0][1]
        self.assertEqual(decision(), "failed")  # passed over
        with redirect_stdout(io.StringIO()):
            self.assertEqual(backlog.tryFailedStepsAgain(copy), ["late"])
            self.assertEqual(backlog.tryFailedStepsAgain(copy), [])
            self.assertEqual(backlog.tryFailedStepsAgain(self.home / "none"), [])
        self.assertEqual((decision(), json.loads(f.read_text())["other"]), ("run", dict(done="x")))

    def test_a_failed_art_step_is_told_while_the_others_run(self):
        """And once only, with the steps' own exit code."""
        log_file, said = self.home / "art.log", []

        def steps(root, args, logf):
            Path(logf).write_text("[update] + a: x (first run here)\n[update]   a FAILED, log: a-1.log\n")
            for _ in range(200):
                if said:
                    break
                time.sleep(0.02)
            said.append("end")
            return 1
        for k, v in dict(runUpd=steps, ART_LOOK_S=0.01).items():
            self.addCleanup(setattr, backlog, k, getattr(backlog, k))
            setattr(backlog, k, v)
        self.assertEqual(backlog.runArt(self.home, log_file, lambda: said.append("told")), (1, True))
        self.assertEqual(said, ["told", "end"])
        backlog.runUpd = lambda root, args, logf: Path(logf).write_text("[update]   a done in 3 s\n") and 0
        self.assertEqual(backlog.runArt(self.home, log_file, lambda: said.append("told")), (0, False))

    def test_what_a_change_touches(self):
        game = self.home / "copy" / "game" / "Source" / "Rim3D"
        game.mkdir(parents=True)
        files = {"SmokeTest.cpp": 'if (TestName == TEXT("load"))\n{\n Load();\n}\nelse if (TestName == TEXT("mechs"))\n{\n Mechs();\n}\n'
                                  'else if (TestName == TEXT("riding"))\n{\n Riding();\n}\nvoid USmokeTestSubsystem::Load()',
                 "SmokeTestMechs.cpp": '#include "AnimalActor.h"\nvoid USmokeTestSubsystem::Mechs()',
                 "SmokeTestRiding.cpp": '#include "RideDraw.h"\nvoid USmokeTestSubsystem::Riding()', "RideDraw.h": '#include "AnimalActor.h"',
                 "AnimalActor.h": "", "AnimalActor.cpp": "", "Lonely.h": "", "Shared.h": "", "RideDraw.cpp": "",
                 **{f"User{n}.cpp": '#include "Shared.h"' for n in range(40)}}
        for name, text in files.items():
            (game / name).write_text(text)
        smap = dict(rules=[dict(paths=["game/Source/*"], smokes=["load"]), dict(paths=["*Animal*"], smokes=["animals -X"])])

        def touched(*names):
            return backlog.touchedSmokes(names, self.home / "copy", smap)
        src = "game/Source/Rim3D/"
        self.assertEqual(touched("docs/a.md", "tools/tests/x.py", "assets/pc_files.txt"), set())
        self.assertEqual(touched(src + "AnimalActor.cpp"), {"mechs", "riding", "animals"})
        self.assertEqual(touched(src + "RideDraw.cpp", "docs/a.md"), {"riding"})
        self.assertEqual(touched(src + "SmokeTestMechs.cpp"), {"mechs"})
        for f in (src + "SmokeTest.cpp", src + "SmokeTestHelp.cpp", src + "Lonely.h", src + "Shared.h", src + "AnimalActorParts.cpp",
                  "game/Plugins/ColonySim/Source/ColonySim/Private/Sim.cpp", "game/Source/Rim3DEditor/AnimalArt.cpp", "data/defs/a.json",
                  "tools/art_steps.json", "tools/smoke.ps1", "assets/x.json"):
            self.assertIsNone(touched(src + "AnimalActor.cpp", f), f)

    def test_passes_of_an_older_version_come_from_its_log(self):
        (self.home / "logs" / "pr1.log").write_text(
            "PR 1 b 11111111 in C:\\x\n10:00:00 smoke a: pass\nPR 1 b 22222222 in C:\\x\n10:00:00 smoke b: pass\n"
            "10:00:00 smoke c: FAIL (exit 1)\n10:00:00 smoke d: FAIL (exit 1)\n10:00:00 smoke d: pass\nsmoke d: memory free 9 GB\n")
        self.assertEqual(backlog.passesFromLog(1, "2222222233", "h"), {"b": dict(head="h"), "d": dict(head="h")})
        self.assertEqual((backlog.passesFromLog(1, "33333333", "h"), backlog.passesFromLog(2, "2222222233", "h")), ({}, {}))

    def test_never_passed_smokes_run_before_proven_ones(self):
        backlog.EVENTS.write_text("PR 5 MERGED (passed with load, a, c; ran twice: b (the PC froze for 9 s))\n")
        ran, _, _ = self.finishWith(["a", "b", "c", "load", "d"], {})
        self.assertEqual(ran, ["load", "b", "d", "a", "c"])

    def repoPair(self, steps='{"steps": [{"name": "x", "makes": ["game/Content/X"]}]}'):
        """GitHub (origin) with main and a PR branch, and the PR's copy on the PC as its first test left it."""
        def sh(cwd, *a):
            return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", *a], cwd=str(cwd),
                                  check=True, capture_output=True, text=True).stdout.strip()
        up, copy = self.home / "up", self.home / "copy"
        up.mkdir()
        sh(up, "init", "-q", "-b", "main")

        def put(name, text, branch="pr"):
            sh(up, "checkout", "-q", branch)
            (up / name).parent.mkdir(parents=True, exist_ok=True)
            (up / name).write_text(text)
            sh(up, "add", "-A")
            sh(up, "commit", "-qm", name)
            return sh(up, "rev-parse", "HEAD")

        (up / "tools").mkdir()
        (up / "tools" / "art_steps.json").write_text(steps)
        (up / "a.txt").write_text("1\n")
        sh(up, "add", "-A")
        sh(up, "commit", "-qm", "start")
        sh(up, "branch", "pr")
        old = put("b.txt", "1\n")
        sh(self.home, "clone", "-q", "-b", "main", str(up), str(copy))
        sh(copy, "checkout", "-q", "-B", "warm", "origin/main")
        sh(copy, "merge", "-q", "--no-ff", "--no-edit", old)
        prtest = backlog.prtest
        warm = types.SimpleNamespace(w=copy, clean=lambda: prtest.Warm.clean(warm))
        return put, warm, old

    def keep(self, warm, old, new):
        with redirect_stdout(io.StringIO()):
            return backlog.keepCopy(warm, old, new, "pr")

    def test_a_fixed_pr_keeps_its_copy(self):
        put, warm, old = self.repoPair()
        new = put("b.txt", "2\n")
        put("c.txt", "main moved\n", "main")
        same = (warm.w / "a.txt").stat().st_mtime_ns
        self.assertTrue(self.keep(warm, old, new))
        self.assertEqual(((warm.w / "b.txt").read_text(), (warm.w / "c.txt").exists()), ("2\n", True))
        self.assertEqual((warm.w / "a.txt").stat().st_mtime_ns, same)  # untouched: not compiled again

    def test_a_trial_counts_for_its_pr(self):
        put, warm, old = self.repoPair()
        head = backlog.prtest.gitOut(warm.w, "rev-parse", "HEAD")
        saved = warm.w / "game" / "Saved"
        (saved / "Warm").mkdir(parents=True)
        (saved / "ArtSteps").mkdir()
        stamps = saved / "ArtSteps" / "stamps.json"
        stamps.write_text("{}")
        os.utime(stamps, (2000, 2000))
        passes = {}
        for name, at in (("flight", 3000), ("sky", 1000)):
            log = self.home / f"{name}.log"
            log.write_text("ok")
            os.utime(log, (at, at))
            passes[name] = dict(spec=name, log=str(log))
        passes["gore"] = dict(spec="gore", log=str(self.home / "no.log"))
        self.assertIn("no finished trial", backlog.trialOf(warm.w, old)[2])
        trial = saved / "Warm" / "trial.json"
        trial.write_text(json.dumps(dict(sha=old, head=head, passes=passes)))
        new = put("docs/x.md", "gate\n")
        self.assertEqual(backlog.trialOf(warm.w, new), (old, dict(flight=dict(head=head, spec="flight")), ""))  # sky passed before the last art
        self.assertIn("does not hold", backlog.trialOf(warm.w, put("docs/z.md", "elsewhere\n", "main"))[2])
        self.assertTrue(self.keep(warm, old, new))  # what add writes in setup.txt lets the test go on here
        with redirect_stdout(io.StringIO()):
            kept = backlog.keptPasses(warm, dict(passes={"flight": dict(head=head, spec="flight")}), {"flight": "flight", "sky": "sky"}, [])
        self.assertEqual(list(kept), ["flight"])
        for d in (trial.parent, stamps.parent):  # the clean-up took them here: this little repo ignores nothing
            d.mkdir(parents=True, exist_ok=True)
        stamps.write_text("{}")
        trial.write_text(json.dumps(dict(sha=old, head=head, passes={})))
        self.assertIn("no longer on", backlog.trialOf(warm.w, new)[2])

    def test_a_new_copy_when_history_was_rewritten_or_an_output_dropped(self):
        put, warm, old = self.repoPair()
        self.assertFalse(self.keep(warm, "", old))
        self.assertFalse(self.keep(warm, old, put("z.txt", "elsewhere\n", "main")))  # old commit isn't in it
        self.assertFalse(self.keep(warm, old, put("tools/art_steps.json", '{"steps": []}')))

    def test_a_step_that_now_comes_after_another_is_made_again(self):
        """730, 12-26: the ships' step moved before the two that read its models; in the kept copy all three counted as done."""
        def steps(*rows):
            return json.dumps(dict(steps=[dict(name=n, after=a, makes=[n]) for n, a in rows]))
        put, warm, old = self.repoPair(steps(("base", []), ("solids", ["base"]), ("other", ["base", "ships"]), ("ships", [])))
        f = warm.w / "game" / "Saved" / "ArtSteps" / "stamps.json"
        f.parent.mkdir(parents=True)
        (warm.w / ".git" / "info" / "exclude").write_text("game/Saved/\n")  # as the repo's .gitignore does
        done = {n: dict(done="x") for n in ("base", "solids", "other", "ships")}
        f.write_text(json.dumps(done))
        same = put("b.txt", "2\n")
        self.assertTrue(self.keep(warm, old, same))
        self.assertEqual(json.loads(f.read_text()), done)
        moved = put("tools/art_steps.json", steps(("ships", []), ("base", []), ("solids", ["base", "ships"]), ("other", ["base", "ships"])))
        self.assertTrue(self.keep(warm, same, moved))
        self.assertEqual(sorted(json.loads(f.read_text())), ["base", "ships"])  # "other" named it before, but it came too late

    def test_a_fix_that_solved_a_clash_with_main_keeps_its_copy(self):
        """730, 12-26: main and the tested commit had changed the same file, the new commit had main merged in and the clash solved."""
        put, warm, _ = self.repoPair()
        old = put("a.txt", "pr\n")
        for a in (["fetch", "-q", "origin", "pr"], ["-c", "user.name=t", "-c", "user.email=t@example.com", "merge", "-q", "--no-edit", old]):
            subprocess.run(["git", *a], cwd=str(warm.w), check=True, capture_output=True)
        put("a.txt", "main\n", "main")
        up = self.home / "up"
        git = ["git", "-c", "user.name=t", "-c", "user.email=t@example.com"]
        subprocess.run(["git", "checkout", "-q", "pr"], cwd=str(up), check=True)
        self.assertNotEqual(subprocess.run([*git, "merge", "-q", "main"], cwd=str(up), capture_output=True).returncode, 0)  # the clash
        (up / "a.txt").write_text("both\n")
        subprocess.run([*git, "commit", "-qam", "solved"], cwd=str(up), check=True)
        self.assertTrue(self.keep(warm, old, put("d.txt", "the fix\n")))
        self.assertEqual(((warm.w / "a.txt").read_text(), (warm.w / "d.txt").exists()), ("both\n", True))

    def test_a_new_copy_when_main_conflicts(self):
        put, warm, old = self.repoPair()
        put("a.txt", "main\n", "main")
        self.assertFalse(self.keep(warm, old, put("a.txt", "pr\n")))

    def test_waits_only_for_our_own_programs(self):
        naps = []
        old, now = backlog.time, [0.0]
        self.addCleanup(setattr, backlog, "time", old)
        backlog.time = types.SimpleNamespace(time=lambda: now[0], strftime=old.strftime,
                                             sleep=lambda s: (naps.append(s), now.__setitem__(0, now[0] + s)))
        self.addCleanup(setattr, backlog, "prtest", backlog.prtest)
        self.addCleanup(setattr, backlog, "pcqueue", backlog.pcqueue)
        backlog.prtest = types.SimpleNamespace(freeRamGb=lambda: 5.0)
        for names, waited in ((["chrome.exe"], 0), (["chrome.exe", "Blender.exe"], 240)):
            naps.clear()
            backlog.pcqueue = types.SimpleNamespace(pcqSnapshot=lambda n=names: {i: (0, 0, 0, 0, x) for i, x in enumerate(n)})
            with redirect_stdout(io.StringIO()):
                backlog.waitSmokeRam()
            self.assertEqual(sum(naps), waited)

    def path(self, p):
        """Copies (C:\\Dev\\Rim3D-prN) land in the test's own folder."""
        return self.home / "copy" if str(p).startswith("C:\\Dev\\Rim3D-pr") else Path(p)

    def test_compiles_while_github_checks_run(self):
        self.assertEqual(self.runOne("pending")[0], ["compile", "comment"])

    def test_an_older_prtest_without_the_name_check_does_no_harm(self):
        old = backlog.prtest
        self.addCleanup(setattr, backlog, "prtest", old)
        backlog.prtest = types.SimpleNamespace()
        self.assertEqual(backlog.badSmokes(["sites"], "abc"), [])

    def test_missing_files_stop_a_pr_before_anything_is_built(self):
        seen, e = self.runOne("green", missing=["MISSING: assets/raw/kin/a.fbx: not there (from kin_pack.zip)"])
        self.assertEqual((seen, e["status"], e["failedSha"]), (["comment"], "failed", "abc"))
        self.assertIn("files missing", e["note"])

    def test_missing_files_asks_the_commits_own_tool(self):
        tool = ("import sys\nprint('MISSING: old one main lacks too')\nif 'origin/main' in sys.argv:\n    sys.exit(1)\nprint('MISSING: x: not there (from p)')\nprint('made by y: z')\nprint('1 missing')\nsys.exit(1)\n")
        files = {"tools/pack_files.py": tool, "tools/update.py": ""}

        def git(_root, *args, **_kw):
            name = args[1].split(":", 1)[1] if args[0] == "show" else ""
            return types.SimpleNamespace(returncode=0 if args[0] != "show" or name in files else 1, stdout=files.get(name, ""), stderr="")

        old = backlog.prtest
        self.addCleanup(setattr, backlog, "prtest", old)
        backlog.prtest = types.SimpleNamespace(git=git)
        self.addCleanup(setattr, backlog, "subprocess", backlog.subprocess)
        backlog.subprocess = subprocess
        nowin = backlog.NOWIN
        self.addCleanup(setattr, backlog, "NOWIN", nowin)
        backlog.NOWIN = nowin if os.name == "nt" else 0
        self.assertEqual(backlog.missingFiles("abc", "b", self.home, "pr1"), ["MISSING: x: not there (from p)"])
        files.pop("tools/pack_files.py")
        self.assertEqual(backlog.missingFiles("abc", "b", self.home, "pr1"), [])

    def test_a_wrong_smoke_name_fails_before_the_compile(self):
        seen, e = self.runOne("green", smokes=["sites"])
        self.assertEqual((seen, e["status"]), (["comment"], "failed"))

    def test_a_red_github_check_fails_the_pr_without_a_compile(self):
        seen, e = self.runOne("red")
        self.assertEqual((seen, e["status"], e["failedSha"]), (["comment"], "failed", "abc"))

    def test_fast_lane_still_waits_for_github(self):
        seen, e = self.runOne("pending", fast=True)
        self.assertEqual((seen, e["status"]), ([], "todo"))

    # ---- line fixes of 2026-12-19 ----

    def gh(self, sha="abc"):
        """prtest's GitHub and config calls, faked; returns the comments posted."""
        posted = []
        old = backlog.prtest
        self.addCleanup(setattr, backlog, "prtest", old)
        backlog.prtest = types.SimpleNamespace(
            warmCfg=lambda _q: dict(repo="r"), ghJson=lambda *_a: dict(head=dict(sha=sha), state="open"),
            ghPost=lambda url, _cfg, body: posted.append((url, body)))
        return posted

    def told(self, entry, oneRound):
        """The states of `pc-test` GitHub is told in one round."""
        posted = self.gh()
        self.addCleanup(setattr, backlog, "oneRound", backlog.oneRound)
        backlog.oneRound = oneRound
        backlog.writeTodo([dict(dict(pr=1, status="running", sha="abc", told="abc"), **entry)])
        with redirect_stdout(io.StringIO()):
            try:
                backlog.one(1)
            except RuntimeError:
                pass
        return [b["state"] for u, b in posted if u.endswith("/statuses/abc") and b["context"] == "pc-test"]

    def test_github_is_told_when_the_branch_is_free(self):
        def broken(_pr):
            raise RuntimeError("worker broke")
        self.assertEqual(self.told({}, lambda pr: backlog.setStatus(pr, "merged")), ["success"])
        self.assertEqual(self.told({}, lambda pr: backlog.setStatus(pr, "failed")), ["failure"])
        self.assertEqual(self.told({}, broken), ["success"])
        self.assertEqual(self.told({}, lambda pr: backlog.editTodo(pr, status="todo", passedSha="abc")), [])  # waits for its merge: stays shut
        self.assertEqual(self.told(dict(told=""), lambda pr: backlog.setStatus(pr, "merged")), [])  # a fast lane or an art fail: it was open already

    def test_an_art_fail_lets_the_fix_through_at_once(self):
        """Its comment asks for the fix during the test, so the push block has to open then, not at the end."""
        import inspect
        body = inspect.getsource(backlog.oneRound)
        early = body[body.index("def artFailed"):body.index("with ArtSlot()")]
        self.assertIn('"failure"', early)
        self.assertIn('told=""', early)
        self.assertLess(body.index("if fastLane(pr)"), body.index('"pending", "the PC tests'))  # looks at GitHub every minute
        self.assertLess(body.index("return mergeAndUpdate"), body.index('"pending", "the PC tests'))

    def test_a_status_github_refuses_becomes_a_comment(self):
        posted = self.gh()

        def post(url, _cfg, body):
            if "/statuses/" in url:
                raise OSError("403")
            posted.append((url, body))
        backlog.prtest.ghPost = post
        with redirect_stdout(io.StringIO()):
            backlog.tellTest(dict(repo="r"), 1, "abc", "pending", "the PC tests this commit")
            backlog.tellTest(dict(repo="r"), 1, "abc", "failure", "failed")
        self.assertEqual(len(posted), 1)
        self.assertIn("Don't push", posted[0][1]["body"])

    def test_third_crash_comments_and_a_new_commit_requeues(self):
        posted = self.gh(sha="new")
        backlog.writeTodo([dict(pr=1, status="running", sha="old", told="old", crashes=2)])
        with redirect_stdout(io.StringIO()):
            backlog.crashed(1, "worker ended")
        e = backlog.readTodo()[0]
        self.assertEqual((e["status"], e["failedSha"]), ("failed", "old"))  # the commit that was under test
        self.assertEqual(len(posted), 2)
        self.assertIn("crashed 3 times", posted[0][1]["body"])
        self.assertEqual((posted[1][0].rsplit("/", 1)[-1], posted[1][1]["state"]), ("old", "failure"))  # the branch is free again
        with redirect_stdout(io.StringIO()):
            REAL_REQUEUE()  # the real one (setUp fakes it for the scheduler)
        e = backlog.readTodo()[0]
        self.assertEqual((e["status"], e["crashes"]), ("todo", 0))

    def test_crash_with_github_away_still_requeues_later(self):
        self.gh(sha="now")
        backlog.prtest.ghPost = lambda *_a: (_ for _ in ()).throw(OSError("offline"))
        backlog.writeTodo([dict(pr=1, status="running", crashes=2)])
        old_json = backlog.prtest.ghJson
        backlog.prtest.ghJson = lambda *_a: (_ for _ in ()).throw(OSError("offline"))
        with redirect_stdout(io.StringIO()):
            backlog.crashed(1, "worker ended")
        self.assertEqual(backlog.readTodo()[0]["failedSha"], "unknown")
        backlog.prtest.ghJson = old_json
        with redirect_stdout(io.StringIO()):
            REAL_REQUEUE()
        self.assertEqual(backlog.readTodo()[0]["failedSha"], "now")  # GitHub back: now a new push requeues it

    def test_a_failed_pr_does_not_hold_back_the_game_update(self):
        done = self.updates()
        backlog.writeTodo([dict(pr=1, status="merged"), dict(pr=2, status="failed")])
        (self.home / "update.due").write_text("1")
        self.step()
        self.assertEqual(done, [0])
        self.assertFalse((self.home / "update.due").exists())

    def test_a_failed_game_update_is_tried_again_in_30_minutes(self):
        calls = []
        self.addCleanup(setattr, backlog, "gameUpdate", backlog.gameUpdate)
        backlog.gameUpdate = lambda _tag: (calls.append(1), (len(calls) > 1, "u.log"))[1]
        backlog.writeTodo([dict(pr=1, status="merged")])
        (self.home / "update.due").write_text("1")
        self.assertFalse(self.step())  # fails (Unreal open)
        self.assertTrue((self.home / "update.due").exists())  # kept, not dropped
        self.assertFalse(self.step())  # the line doesn't end while an update is due
        self.assertEqual(len(calls), 1)  # not before 30 min
        (self.home / "update.failed").write_text("0")
        self.step()
        self.assertEqual(len(calls), 2)
        self.assertFalse((self.home / "update.due").exists())
        self.assertFalse((self.home / "update.failed").exists())
        self.assertTrue(self.step())

    def test_game_update_counts_only_unreal_of_the_game_folder(self):
        q = self.home / "queue"
        self.addCleanup(setattr, backlog, "QUEUE", backlog.QUEUE)
        backlog.QUEUE = str(q)
        jid = backlog.queueGameUpdate()
        j = json.loads((q / "pending" / f"{jid}.json").read_text())
        self.assertEqual((j["kind"], j["cmd"][1:]), ("game-update", [str(self.home / "upd.py"), str(backlog.GAME)]))
        self.assertEqual(backlog.queueGameUpdate(), jid)  # a pending one is reused

    def mergeOnce(self, why, tries):
        fails = []
        backlog.writeTodo([dict(pr=1, status="running", passedSha="abc", mergeTries=tries)])
        old = backlog.prtest
        self.addCleanup(setattr, backlog, "prtest", old)
        backlog.prtest = types.SimpleNamespace(noChecks=lambda *_a: False, mergePr=lambda *_a, **_kw: (False, why))
        with redirect_stdout(io.StringIO()):
            backlog.mergeAndUpdate(1, "pr1", {}, self.home, "b", "abc", {}, lambda n, **_kw: fails.append(n), "melee")
        return fails, backlog.readTodo()[0]

    def test_a_pass_is_kept_while_github_checks_are_slow(self):
        fails, e = self.mergeOnce("GitHub's checks still running after 1 min", 60)  # past the first hour
        self.assertEqual((fails, e["status"], e["passedSha"]), ([], "todo", "abc"))
        self.assertGreater(e["notBefore"], backlog.time.time() + 500)  # every 10 min now
        fails, e = self.mergeOnce("GitHub's checks still running after 1 min", 96)  # 7 h: failed, pass still kept
        self.assertEqual((len(fails), e["passedSha"]), (1, "abc"))
        fails, e = self.mergeOnce("merge conflict with main: merge main into the branch", 0)
        self.assertEqual((len(fails), e["passedSha"]), (1, ""))  # a conflict needs a new commit: tested afresh

    def test_git_calls_time_out(self):
        import subprocess
        seen = []

        def slow(cmd, cwd=None, check=False, quiet=False, **kw):
            seen.append(kw.get("timeout"))
            raise subprocess.TimeoutExpired(cmd, kw.get("timeout"))
        self.addCleanup(setattr, backlog, "_prtestRun", backlog._prtestRun)
        self.addCleanup(setattr, backlog, "subprocess", backlog.subprocess)
        backlog._prtestRun, backlog.subprocess = slow, subprocess
        with redirect_stdout(io.StringIO()):
            r = backlog.runWithTimeout(["git", "fetch"])
            self.assertEqual((r.returncode, seen), (124, [backlog.GIT_TIMEOUT_S]))
            with self.assertRaises(RuntimeError):
                backlog.runWithTimeout(["git", "fetch"], check=True)

    def fakeSched(self, alive):
        killed, started = [], []
        (self.home / "sched.pid").write_text("4242")
        fakes = dict(schedAlive=lambda: alive[0], startSched=lambda: (started.append(1), alive.__setitem__(0, True)),
                     pcqueue=types.SimpleNamespace(pcqSnapshot=lambda: {4242: (1, 7, 0, 0, "pythonw.exe")},
                                                   pcqKillPids=lambda pids, _s=None: killed.append(pids),
                                                   pcqRead=backlog.pcqueue.pcqRead, pcqWrite=backlog.pcqueue.pcqWrite),
                     BEAT=self.home / "sched.beat")
        for k, v in fakes.items():
            self.addCleanup(setattr, backlog, k, getattr(backlog, k))
            setattr(backlog, k, v)
        self.addCleanup(setattr, backlog.time, "sleep", backlog.time.sleep)
        backlog.time.sleep = lambda _s: None
        return killed, started

    def test_ensure_restarts_a_silent_scheduler_only(self):
        alive = [True]
        killed, started = self.fakeSched(alive)
        backlog.writeTodo([dict(pr=1, status="running")])
        with redirect_stdout(io.StringIO()):
            backlog.ensure()  # no heartbeat file: a version-7 scheduler, left alone
            backlog.beat()
            backlog.ensure()  # beating: left alone
            self.assertEqual((killed, started), ([], []))
            old = backlog.time.time() - 20 * 60
            os.utime(backlog.BEAT, (old, old))
            backlog.ensure()
        self.assertEqual((killed, started), ([{4242: 7}], [1]))  # only the scheduler: the PR's worker keeps going
        alive[0] = False
        backlog.writeTodo([dict(pr=1, status="merged")])
        (self.home / "update.due").write_text("1")
        with redirect_stdout(io.StringIO()):
            backlog.ensure()  # nothing to test, but an update is due
        self.assertEqual(started, [1, 1])

    def test_one_alert_per_problem_and_one_when_fixed(self):
        alive = [True]
        self.fakeSched(alive)
        sent = []
        self.addCleanup(setattr, backlog, "sendAlert", backlog.sendAlert)
        backlog.sendAlert = lambda text: sent.append(text) or True
        backlog.beat()
        backlog.writeTodo([dict(pr=5, status="failed", note="smoke failed: holes",
                                failedAt=backlog.time.time() - 40 * 60), dict(pr=6, status="todo")])
        with redirect_stdout(io.StringIO()):
            backlog.watch()
            backlog.watch()  # still held: no second alert
        self.assertEqual(len(sent), 1)
        self.assertIn("PR 5 failed", sent[0])
        backlog.writeTodo([dict(pr=5, status="running"), dict(pr=6, status="todo")])
        with redirect_stdout(io.StringIO()):
            backlog.watch()
            backlog.watch()
        self.assertEqual(len(sent), 2)
        self.assertIn("recovered", sent[1])
        backlog.writeTodo([dict(pr=5, status="failed", failedAt=backlog.time.time() - 5 * 60)])
        with redirect_stdout(io.StringIO()):
            backlog.watch()  # failed 5 min ago: its thread is on it, no alert yet
        self.assertEqual(len(sent), 2)

    def test_no_alerts_at_night(self):
        self.addCleanup(setattr, backlog, "night", backlog.night)
        backlog.night = lambda: True
        backlog.writeTodo([dict(pr=1, status="merged")])
        (self.home / "update.failed").write_text("0")
        self.assertIsNone(backlog.lineProblem())
        backlog.night = lambda: False
        self.assertIn("game update", backlog.lineProblem())


if __name__ == "__main__":
    unittest.main()
