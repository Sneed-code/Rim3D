"""Tests for tools/prline/backlog.py: the line works on one PR until it is merged, and only exit 0 is the fast lane."""

import io
import os
import sys
import tempfile
import types
import unittest
from contextlib import redirect_stdout
from pathlib import Path

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "prline"))
import backlog  # noqa: E402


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
        self.end(1, code=3)  # a crash is no verdict: again at once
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

    def test_art_comes_from_the_last_merged_copy(self):
        copies = [self.home / f"pr{n}" for n in (1, 2)]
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

    def runOne(self, ci, fast=False):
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
                     git=lambda *_a, **_kw: types.SimpleNamespace(returncode=0), gitOut=lambda *_a: "base",
                     errorLines=lambda _l: [], mergePr=lambda *_a, **_kw: seen.append("merge") or (False, "red"))
        old = backlog.prtest
        self.addCleanup(setattr, backlog, "prtest", old)
        backlog.prtest = types.SimpleNamespace(**fakes)
        for k, v in dict(comment=lambda *_a: seen.append("comment"), fastLane=lambda _p: fast, Path=self.path,
                         RESULTS=self.home, mirrorExports=lambda *_a: None, relocate=lambda *_a: None,
                         waitDay=lambda *_a: None, waitQueue=lambda *_a: None, waitRam=lambda *_a: None).items():
            self.addCleanup(setattr, backlog, k, getattr(backlog, k))
            setattr(backlog, k, v)
        env = {k: os.environ.get(k) for k in ("TMP", "TEMP")}
        self.addCleanup(lambda: [os.environ.pop(k, None) if v is None else os.environ.__setitem__(k, v)
                                 for k, v in env.items()])
        backlog.writeTodo([dict(pr=1, status="running")])
        with redirect_stdout(io.StringIO()):
            backlog.one(1)
        return seen, backlog.readTodo()[0]

    def path(self, p):
        """Copies (C:\\Dev\\Rim3D-prN) land in the test's own folder."""
        return self.home / "copy" if str(p).startswith("C:\\Dev\\Rim3D-pr") else Path(p)

    def test_compiles_while_github_checks_run(self):
        self.assertEqual(self.runOne("pending")[0], ["compile", "comment"])

    def test_a_red_github_check_fails_the_pr_without_a_compile(self):
        seen, e = self.runOne("red")
        self.assertEqual((seen, e["status"], e["failedSha"]), (["comment"], "failed", "abc"))

    def test_fast_lane_still_waits_for_github(self):
        seen, e = self.runOne("pending", fast=True)
        self.assertEqual((seen, e["status"]), ([], "todo"))


if __name__ == "__main__":
    unittest.main()
