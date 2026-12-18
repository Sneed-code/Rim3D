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

        fakes = dict(HOME=self.home, GAME=self.home / "game", TODO=self.home / "todo.json",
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


if __name__ == "__main__":
    unittest.main()
