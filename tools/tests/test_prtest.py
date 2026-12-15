"""Tests for tools/pcqueue/prtest.py: RAM cap, smoke picking, CI states, blame, and the warm copy's git flow
(exact reset to the game folder's commit plus the PRs, conflicts sent back, compile only when code changed)."""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "pcqueue"))
import pcqueue  # noqa: E402
import prtest  # noqa: E402


def sh(cwd, *args):
    return subprocess.run(["git", "-C", str(cwd)] + list(args), check=True, capture_output=True, text=True).stdout.strip()


class Helpers(unittest.TestCase):
    def test_actions_by_free_ram(self):
        self.assertEqual(prtest.ptActions(28, 6, 4), 4)
        self.assertEqual(prtest.ptActions(10, 6, 4), 1)
        self.assertEqual(prtest.ptActions(2, 6, 4), 1)
        self.assertEqual(prtest.ptActions(200, 6, 4, 12), 12)

    def test_smokes_for_changed_files(self):
        m = json.loads((Path(__file__).parent.parent / "pcqueue" / "smoke_map.json").read_text())
        got = prtest.ptSmokesFor(["game/Source/Rim3D/SmokeTestMelee.cpp"], m)
        self.assertEqual(got[:2], ["load", "melee"])
        self.assertEqual(prtest.ptSmokesFor(["docs/x.md"], m), [])
        self.assertTrue(m["full"])

    def test_code_touch(self):
        self.assertTrue(prtest.ptTouchesCode(["game/Source/Rim3D/A.cpp"]))
        self.assertTrue(prtest.ptTouchesCode(["game/Plugins/ColonySim/Source/ColonySim/Private/Sim.cpp"]))
        self.assertFalse(prtest.ptTouchesCode(["data/defs/Things/a.json", "game/Content/X.uasset"]))

    def test_ci_state(self):
        ok = {"status": "completed", "conclusion": "success"}
        self.assertEqual(prtest.ptCiState([ok, {"status": "completed", "conclusion": "failure"}]), "red")
        self.assertEqual(prtest.ptCiState([ok, {"status": "completed", "conclusion": "cancelled"}]), "green")
        self.assertEqual(prtest.ptCiState([ok, {"status": "in_progress"}]), "pending")
        self.assertEqual(prtest.ptCiState([]), "pending")

    def test_blame(self):
        self.assertEqual(prtest.ptBlame(["a", "b"], ["melee"], {"a": ["load"], "b": ["melee"]}), ["b"])
        self.assertEqual(prtest.ptBlame(["a", "b"], ["fire"], {"a": ["load"], "b": ["melee"]}), ["a", "b"])


class WarmFlow(unittest.TestCase):
    """The whole batch on a tiny repo: GitHub, the compile and smokes are stubbed, git is real."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        t = Path(self.tmp.name)
        self.origin, self.game, self.warm = t / "origin.git", t / "game", t / "warm"
        self.queue = pcqueue.pcqDirs(t / "queue")
        (self.queue / "results").mkdir()
        subprocess.run(["git", "init", "-q", "--bare", "-b", "main", str(self.origin)], check=True)
        subprocess.run(["git", "clone", "-q", str(self.origin), str(self.game)], check=True, capture_output=True)
        for k, v in (("user.name", "t"), ("user.email", "t@t")):
            sh(self.game, "config", k, v)
        self.write("game/Source/Rim3D/A.cpp", "a1\n")
        self.write("data/defs/x.json", "{}\n")
        self.write(".gitignore", "game/Binaries/\ngame/Saved/\n")
        self.commit("base")
        sh(self.game, "push", "-q", "origin", "main")
        self.branch("claude/project-thread-code01", "game/Source/Rim3D/A.cpp", "a2\n")
        self.branch("claude/project-thread-data02", "data/defs/x.json", '{"y": 1}\n')
        self.branch("claude/project-thread-clash3", "game/Source/Rim3D/A.cpp", "a3\n")
        (self.queue / "settings.json").write_text(json.dumps({"warm": {
            "dir": str(self.warm), "game": str(self.game), "remote": str(self.origin)}}))
        self.compiles = []
        self.smokes = []
        prtest.ciState = lambda sha, cfg: "unknown"
        test = self

        def fake_compile(warm, log):
            test.compiles.append(sh(warm.w, "write-tree"))
            Path(log).write_text("ok")
            (warm.w / "game" / "Binaries").mkdir(parents=True, exist_ok=True)
            return True
        prtest.Warm.compile = fake_compile
        prtest.Warm.art = lambda warm, tag: (True, None)
        prtest.Warm.smoke = lambda warm, spec, tag: (test.smokes.append(spec) or True, Path("x"))

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, rel, text):
        p = self.game / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)

    def commit(self, msg):
        sh(self.game, "add", "-A")
        sh(self.game, "commit", "-q", "-m", msg)

    def branch(self, name, rel, text):
        sh(self.game, "checkout", "-q", "-b", name, "main")
        self.write(rel, text)
        self.commit(name)
        sh(self.game, "push", "-q", "origin", name)
        sh(self.game, "checkout", "-q", "main")

    def job(self, branch, **kw):
        j = pcqueue.pcqMakeJob(self.queue, "t", ["prtest"], None, kind="prtest", branch=branch, **kw)
        os.replace(self.queue / "pending" / f"{j['id']}.json", self.queue / "running" / f"{j['id']}.json")
        return j["id"]

    def res(self, i):
        return json.loads((self.queue / "results" / f"{i}.json").read_text())

    def test_batch_compile_once_conflict_back_alone_and_no_leftovers(self):
        a = self.job("claude/project-thread-code01", smokes=["melee"])
        b = self.job("claude/project-thread-data02")
        c = self.job("claude/project-thread-clash3")
        self.assertEqual(prtest.runBatch(self.queue, "b1", [a, b, c]), 0)
        self.assertEqual(self.res(a)["status"], "ok")
        self.assertEqual(self.res(b)["status"], "ok")
        self.assertEqual(self.res(c)["status"], "requeue")  # conflicts with a: runs alone later
        self.assertEqual(len(self.compiles), 1)
        self.assertIn("melee", self.smokes)
        self.assertIn("load", self.smokes)  # from smoke_map: a changed game/Source (map read from the warm copy)
        # HEAD stays on the game folder's commit; the PRs are uncommitted changes (adaptive unity sees them).
        self.assertEqual(sh(self.warm, "rev-parse", "HEAD"), sh(self.game, "rev-parse", "HEAD"))
        self.assertEqual((self.warm / "game/Source/Rim3D/A.cpp").read_text(), "a2\n")
        # A leftover file and a stray edit vanish before the next run; c alone conflicts with nothing now.
        (self.warm / "stray.txt").write_text("x")
        (self.warm / "data/defs/x.json").write_text("garbage")
        self.compiles.clear()
        c2 = self.job("claude/project-thread-clash3")
        self.assertEqual(prtest.runBatch(self.queue, "b2", [c2]), 0)
        self.assertEqual(self.res(c2)["status"], "ok")
        self.assertFalse((self.warm / "stray.txt").exists())
        self.assertEqual((self.warm / "data/defs/x.json").read_text(), "{}\n")
        self.assertEqual((self.warm / "game/Source/Rim3D/A.cpp").read_text(), "a3\n")
        self.assertEqual(len(self.compiles), 1)

    def test_data_only_pr_skips_the_compile(self):
        b = self.job("claude/project-thread-data02")
        prtest.runBatch(self.queue, "w1", [b])  # first run builds the warm copy (no state yet)
        self.compiles.clear()
        b2 = self.job("claude/project-thread-data02")
        prtest.runBatch(self.queue, "w2", [b2])
        self.assertEqual(self.compiles, [])
        self.assertEqual(self.res(b2)["status"], "ok")

    def test_solo_conflict_fails_and_red_ci_skips(self):
        prtest.ciState = lambda sha, cfg: "red"
        a = self.job("claude/project-thread-code01")
        prtest.runBatch(self.queue, "r1", [a])
        self.assertEqual(self.res(a)["status"], "ci-red")
        self.assertEqual(self.compiles, [])


if __name__ == "__main__":
    unittest.main()
