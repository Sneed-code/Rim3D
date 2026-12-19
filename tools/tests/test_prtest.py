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

    def test_smoke_map_stays_narrow(self):
        """Only game code and a few data files pick smokes; never a play mode (sneed 2026-12-19)."""
        m = prtest.ptSmokeMap(Path(__file__).parent.parent / "pcqueue" / "smoke_map.json")  # with smoke_map.d
        for f in ["game/Content/Rim3D/Sounds/cues/Tank_Climb/1.wav", "game/Content/Rim3D/Sounds/cues/SP_Hit_Concrete/a.wav",
                  "docs/design/aircraft.md", "tools/astra_combat/hits.md", "game/Plugins/ColonySim/Tests/LevelsTests.cpp",
                  "data/defs/Things/Buildings.json"]:
            self.assertEqual(prtest.ptSmokesFor([f], m), [], f)
        for f in ["game/Plugins/ColonySim/Source/ColonySim/Private/Combat.cpp", "game/Plugins/ColonySim/Source/ColonySim/Private/Save.cpp"]:
            self.assertEqual(prtest.ptSmokesFor([f], m), ["load"], f)
        got = prtest.ptSmokesFor(["game/Source/Rim3D/SmokeTestGunRange.cpp", "game/Source/Rim3D/SmokeTestBattle.cpp"], m)
        self.assertIn("gunrange -GunRangeScript", got)
        self.assertIn("battle -BattleMinutes=3", got)
        play = {"gunrange", "battle", "creator", "showcase", "duel"}
        for spec in [s for r in m["rules"] for s in r["smokes"]] + m["full"]:
            words = spec.split()
            self.assertFalse(words[0] in play and len(words) == 1, spec)

    def test_smoke_map_folder_adds_rules(self):
        """smoke_map.d/*.json add rules after the main file's, so PRs don't all edit one file (2026-12-19)."""
        base = {"rules": [{"paths": ["game/Source/Rim3D/*Melee*"], "smokes": ["melee"]}], "full": ["load"]}
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            (t / "smoke_map.json").write_text(json.dumps(base))
            self.assertEqual(prtest.ptSmokeMap(t / "smoke_map.json"), base)  # no folder: exactly the old map
            d = t / "smoke_map.d"
            d.mkdir()
            self.assertEqual(prtest.ptSmokeMap(t / "smoke_map.json"), base)  # empty folder: the same
            (d / "b-holes.json").write_text(json.dumps({"rules": [{"paths": ["game/Source/Rim3D/*WallHole*"], "smokes": ["holes"]}],
                                                        "full": ["holes", "load"]}))
            (d / "a-melee2.json").write_text(json.dumps({"rules": [{"paths": ["game/Source/Rim3D/*Melee*"], "smokes": ["melee", "jump"]}]}))
            (d / "c-broken.json").write_text("{not json")
            (d / "notes.md").write_text("ignored")
            m = prtest.ptSmokeMap(t / "smoke_map.json")
            self.assertEqual([r["smokes"] for r in m["rules"]], [["melee"], ["melee", "jump"], ["holes"]])
            self.assertEqual(m["full"], ["load", "holes"])
            self.assertEqual(base["rules"][0]["smokes"], ["melee"])  # the loaded map isn't changed in place
            self.assertEqual(prtest.ptSmokesFor(["game/Source/Rim3D/MeleeX.cpp", "game/Source/Rim3D/WallHoleY.cpp"], m),
                             ["melee", "jump", "holes"])

    def test_smoke_map_folder_files_are_valid(self):
        """Every file in tools/pcqueue/smoke_map.d reads and has the main file's shape (a bad one would be skipped on the PC)."""
        for f in sorted((Path(__file__).parent.parent / "pcqueue" / "smoke_map.d").glob("*.json")):
            x = json.loads(f.read_text(encoding="utf-8-sig"))
            self.assertIsInstance(x, dict, f.name)
            self.assertTrue(set(x) <= {"about", "rules", "full"}, f.name)
            for r in x.get("rules", []):
                self.assertTrue(r.get("paths") and r.get("smokes"), f.name)
                self.assertTrue(all(isinstance(v, str) for v in r["paths"] + r["smokes"]), f.name)
            self.assertTrue(all(isinstance(v, str) for v in x.get("full", [])), f.name)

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

    def test_gate_files_error_files_and_build_blame(self):
        changed = ["game/Source/Rim3D/A.cpp", "game/Source/Rim3D/A.h", "docs/x.md", "data/defs/x.json"]
        inc = {"game/Source/Rim3D/A.h": ["game/Source/Rim3D/B.cpp", "game/Source/Rim3D/A.cpp"]}
        self.assertEqual(prtest.ptGateFiles(changed, inc),
                         ["game/Source/Rim3D/A.cpp", "game/Source/Rim3D/A.h", "game/Source/Rim3D/B.cpp"])
        self.assertEqual(len(prtest.ptGateFiles(["game/Source/Rim3D/X%d.cpp" % n for n in range(60)], {})), 40)
        log = [r"  C:\Dev\Rim3D-warm\game\Source\Rim3D\B.cpp(863,44): error C2027: use of undefined type 'X'",
               r"C:\Dev\Rim3D-warm\game\Source\Rim3D\B.cpp(9): error C2065: 'Y': undeclared identifier",
               r"C:\Dev\Rim3D-warm\game\Source\Rim3D\Rim3D.Build.cs(12,3): error CS0103: no such name",
               r"C:\Dev\Rim3D-warm\game\Source\Rim3D\C.cpp(5): warning C4996: old",
               r"[3/9] Compile [x64] Module.Rim3D.1.cpp"]
        self.assertEqual(prtest.ptErrorFiles(log, r"C:\Dev\Rim3D-warm"),
                         ["game/Source/Rim3D/B.cpp", "game/Source/Rim3D/Rim3D.Build.cs"])
        own = {"a": ["game/Source/Rim3D/A.cpp"], "b": ["game/Source/Rim3D/B.cpp"]}
        self.assertEqual(prtest.ptBuildBlame(["a", "b"], own, ["game/Source/Rim3D/B.cpp"]), ["b"])
        self.assertEqual(prtest.ptBuildBlame(["a", "b"], own, ["game/Source/Rim3D/Z.cpp"]), [])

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
        self.gated = []
        self.gate_fail = set()  # files whose single-file compile fails

        def fake_compile_files(warm, files, log):
            test.gated.append(list(files))
            bad = [f for f in files if f in test.gate_fail and (warm.w / f).exists()
                   and "bad" in (warm.w / f).read_text()]
            Path(log).write_text("".join(f"{warm.w / f}(1): error C2065: 'X': undeclared identifier\n" for f in bad))
            return not bad
        prtest.Warm.compileFiles = fake_compile_files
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

    def test_one_pr_per_run_and_no_leftovers(self):
        a = self.job("claude/project-thread-code01", smokes=["melee"])
        self.assertEqual(prtest.runBatch(self.queue, "b1", [a]), 0)
        self.assertEqual(self.res(a)["status"], "ok")
        self.assertEqual(len(self.compiles), 1)
        self.assertEqual(self.gated, [])  # no compile gate any more
        self.assertIn("melee", self.smokes)
        self.assertIn("load", self.smokes)  # from smoke_map: a changed game/Source (map read from the warm copy)
        self.assertEqual(sh(self.warm, "rev-parse", "HEAD"), sh(self.game, "rev-parse", "HEAD"))
        self.assertEqual((self.warm / "game/Source/Rim3D/A.cpp").read_text(), "a2\n")
        # A leftover file and a stray edit vanish before the next run.
        (self.warm / "stray.txt").write_text("x")
        (self.warm / "data/defs/x.json").write_text("garbage")
        c = self.job("claude/project-thread-clash3")
        self.assertEqual(prtest.runBatch(self.queue, "b2", [c]), 0)
        self.assertEqual(self.res(c)["status"], "ok")
        self.assertFalse((self.warm / "stray.txt").exists())
        self.assertEqual((self.warm / "data/defs/x.json").read_text(), "{}\n")
        self.assertEqual((self.warm / "game/Source/Rim3D/A.cpp").read_text(), "a3\n")

    def test_compile_failure_is_that_prs_own(self):
        self.branch("claude/project-thread-other6", "game/Source/Rim3D/C.cpp", "c\n")
        c = self.job("claude/project-thread-other6")

        def failing(warm, log):
            Path(log).write_text(f"{warm.w / 'game/Source/Rim3D/C.cpp'}(3): error C2065: 'Z': undeclared identifier\n")
            return False
        prtest.Warm.compile = failing
        self.assertEqual(prtest.runBatch(self.queue, "f1", [c]), 1)
        self.assertEqual(self.res(c)["status"], "failed")
        self.assertEqual(self.res(c)["note"], "compile failed")

    def test_uecheck_on_the_merged_copy_fails_before_the_compile(self):
        # #649: green CI from before uecheck existed; the merged copy's uecheck must stop it before a compile.
        sh(self.game, "checkout", "-q", "-b", "claude/project-thread-shad07", "main")
        self.write("game/Source/Rim3D/A.cpp", "const TCHAR* Role;\n")
        self.write("tools/uecheck.py", "print('game/Source/Rim3D/A.cpp(1): error C4458: declaration of Role "
                                       "hides class member')\nraise SystemExit(1)\n")
        self.commit("shadow")
        sh(self.game, "push", "-q", "origin", "claude/project-thread-shad07")
        sh(self.game, "checkout", "-q", "main")
        real_run = prtest.run
        prtest.run = lambda cmd, **kw: (subprocess.CompletedProcess(cmd, 0, "", "") if cmd[:2] == [sys.executable, "-c"]
                                       else real_run(cmd, **kw))  # the parser counts as installed
        try:
            s = self.job("claude/project-thread-shad07")
            self.assertEqual(prtest.runBatch(self.queue, "u1", [s]), 1)
        finally:
            prtest.run = real_run
        self.assertEqual(self.res(s)["status"], "failed")
        self.assertIn("uecheck found 1", self.res(s)["note"])
        self.assertIn("C4458", self.res(s)["errors"][0])
        self.assertEqual(self.compiles, [])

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

    def test_merge_job_reads_its_own_record(self):
        # A light PR's test job is finished at once; its merge job must still find the PR and commit (12-17: every
        # merge job failed with "no PR number or commit" because it read running/<test id>).
        sha = sh(self.game, "rev-parse", "claude/project-thread-data02")
        test = self.job("claude/project-thread-data02", pr=7, sha=sha)
        os.replace(self.queue / "running" / f"{test}.json", self.queue / "done" / f"{test}.json")
        mid = prtest.queueMerge(self.queue, pcqueue.pcqRead(self.queue / "done" / f"{test}.json"), light=True)
        os.replace(self.queue / "pending" / f"{mid}.json", self.queue / "running" / f"{mid}.json")
        cfg = json.loads((self.queue / "settings.json").read_text())
        cfg["warm"]["merge"] = str(Path(self.tmp.name) / "merge")
        (self.queue / "settings.json").write_text(json.dumps(cfg))
        old_gh, old_ci, old_sleep = prtest.ghJson, prtest.ciState, prtest.time.sleep

        def merged():  # GitHub shows the PR merged once its commit is on main
            return subprocess.run(["git", "-C", str(self.origin), "merge-base", "--is-ancestor", sha, "main"]
                                  ).returncode == 0
        prtest.ghJson = lambda url, c: {"state": "open", "merged": merged(), "head": {"sha": sha}}
        prtest.ciState = lambda s, c: "green"
        prtest.time.sleep = lambda s: None
        os.environ["PCQUEUE_JOB"] = mid
        line, old_line = Path(self.tmp.name) / "line", prtest.PR_LINE_HOME
        line.mkdir()
        prtest.PR_LINE_HOME = line

        def updates():
            return [p for p in (self.queue / "pending").glob("*.json")
                    if (pcqueue.pcqRead(p) or {}).get("kind") == "game-update"]
        try:
            (line / "todo.json").write_text('[{"pr": 1, "status": "merged"}, {"pr": 2, "status": "todo"}]')
            self.assertEqual(prtest.mergeWhenGreen(self.queue, test), 0)
            self.assertEqual(updates(), [])  # the line has PRs: it runs one update when it is empty
            self.assertTrue((line / "update.due").exists())
            (line / "settings.json").write_text('{"updateAfterEachMerge": true}')
            self.assertFalse(prtest.prLineBusy())
            (line / "settings.json").unlink()
            (line / "todo.json").write_text('[{"pr": 2, "status": "failed"}]')
            self.assertFalse(prtest.prLineBusy())  # a failed PR waits on its fix: it doesn't hold back the update
            (line / "todo.json").write_text('[{"pr": 1, "status": "merged"}]')
            self.assertEqual(prtest.mergeWhenGreen(self.queue, test), 0)
        finally:
            prtest.PR_LINE_HOME = old_line
            prtest.ghJson, prtest.ciState, prtest.time.sleep = old_gh, old_ci, old_sleep
            del os.environ["PCQUEUE_JOB"]
        self.assertTrue(subprocess.run(["git", "-C", str(self.origin), "merge-base", "--is-ancestor", sha, "main"]
                                       ).returncode == 0)
        self.assertTrue(any((pcqueue.pcqRead(p) or {}).get("kind") == "game-update"
                            for p in (self.queue / "pending").glob("*.json")))

    def test_passed_pr_that_cannot_merge_fails_loudly(self):
        sha = sh(self.game, "rev-parse", "claude/project-thread-data02")
        a = self.job("claude/project-thread-data02", pr=9, merge=True)
        old = prtest.ghJson, prtest.ciState, prtest.ghPost
        prtest.ghJson = lambda url, c: {"state": "open", "merged": False, "head": {"sha": sha}}
        calls = []
        prtest.ciState = lambda s, c: calls.append(s) or ("unknown" if len(calls) == 1 else "red")  # red after the test
        prtest.ghPost = lambda url, c, body: self.fail("a PC test result comments through the runner, not here")
        try:
            prtest.runBatch(self.queue, "x1", [a])
        finally:
            prtest.ghJson, prtest.ciState, prtest.ghPost = old
        r = self.res(a)
        self.assertEqual(r["status"], "failed")
        self.assertIn("NOT MERGED", r["note"])
        self.assertIn("PASSED BUT NOT MERGED: PR 9", (self.queue / "problems.log").read_text())

    def test_night_pause_resumes_from_the_next_part(self):
        """22:45: the test stops after the smoke it is on; at 09:00 it goes on from the next part on the same warm copy
        (the art it imported is kept, the compile and art steps are not redone)."""
        art = []
        pause = [False]

        def fake_art(warm, tag):
            art.append(tag)
            (warm.w / "game" / "Content").mkdir(parents=True, exist_ok=True)
            (warm.w / "game" / "Content" / "Imported.uasset").write_text("import")
            return True, None

        def fake_smoke(warm, spec, tag):
            self.smokes.append(spec)
            pause[0] = True  # the night pause begins while this smoke runs
            return True, Path("x")
        prtest.Warm.art = fake_art
        prtest.Warm.smoke = fake_smoke
        old = pcqueue.pcqPauseDue
        pcqueue.pcqPauseDue = lambda *a, **k: pause[0]
        try:
            a = self.job("claude/project-thread-code01", smokes=["melee"])
            self.assertEqual(prtest.runBatch(self.queue, "n1", [a]), pcqueue.PAUSE_EXIT)
            self.assertEqual(self.res(a)["status"], "paused")
            self.assertEqual(self.res(a)["pausedAfter"], 4)  # setup, compile, art, the first smoke
            self.assertEqual(self.smokes, ["melee"])
            pause[0] = False
            prtest.Warm.smoke = lambda warm, spec, tag: (self.smokes.append(spec) or True, Path("x"))
            self.assertEqual(prtest.runBatch(self.queue, "n1", [a]), 0)
        finally:
            pcqueue.pcqPauseDue = old
        self.assertEqual(self.res(a)["status"], "ok")
        self.assertEqual(self.smokes, ["melee", "load"])
        self.assertEqual(len(self.compiles), 1)
        self.assertEqual(art, ["n1"])
        self.assertTrue((self.warm / "game" / "Content" / "Imported.uasset").exists())

    def test_blender_outputs_mirrored_into_warm_copy(self):
        steps = {"steps": [
            {"name": "hair-grow", "needs": ["blender"], "makes": ["game/Saved/Grooms/A"],
             "cacheDirs": ["game/Saved/Grooms/A"], "run": [{"blender": ["-b"]}]},
            {"name": "bodies", "run": [{"blender": ["-b"]}], "makes": ["game/Saved/MakeHuman/b.fbx"]},
            {"name": "grooms", "run": [{"commandlet": "HairGrooms"}], "makes": ["game/Content/Rim3D/G"]}]}
        self.write("tools/art_steps.json", json.dumps(steps))
        self.write("game/Saved/Grooms/A/Hair_S_1.abc", "x")
        self.write("game/Saved/MakeHuman/b.fbx", "fbx")
        seen = []
        old = prtest.mirror
        prtest.mirror = lambda src, dst: seen.append((Path(src), Path(dst))) or True
        try:
            prtest.Warm(self.queue, prtest.warmCfg(self.queue)).mirrorBlenderOutputs()
        finally:
            prtest.mirror = old
        self.assertEqual(seen, [(self.game / "game/Saved/Grooms/A", self.warm / "game/Saved/Grooms/A")])
        self.assertEqual((self.warm / "game/Saved/MakeHuman/b.fbx").read_text(), "fbx")


class MainHealth(unittest.TestCase):
    """main-health.json: last/lastGood, a failure bisected over the merges since the last good main."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        t = Path(self.tmp.name)
        self.origin = t / "origin"
        sh(t, "init", "--quiet", "-b", "main", str(self.origin))
        self.commits = []
        for i in range(6):
            (self.origin / "f.txt").write_text(str(i))
            sh(self.origin, "add", "-A")
            sh(self.origin, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "--quiet", "-m", f"Merge #{i}")
            self.commits.append(sh(self.origin, "rev-parse", "HEAD"))
        self.w = t / "warm"
        sh(t, "clone", "--quiet", str(self.origin), str(self.w))
        self.queue = pcqueue.pcqDirs(t / "q")
        (self.queue / "settings.json").write_text(json.dumps({"warm": {"game": str(self.w)}}))

        class W:
            pass
        self.warm = W()
        self.warm.w = self.w

    def tearDown(self):
        self.tmp.cleanup()

    def health(self):
        return pcqueue.pcqRead(self.queue / "main-health.json") or {}

    def pending(self):
        return [pcqueue.pcqRead(p) for p in sorted((self.queue / "pending").glob("*.json"))]

    def test_bisect_finds_the_breaking_merge(self):
        c = self.commits
        prtest.mainResult(self.queue, self.warm, {"id": "n1"}, c[0], True, "ok")
        self.assertEqual(self.health()["lastGood"], c[0])
        prtest.mainResult(self.queue, self.warm, {"id": "n2"}, c[5], False, "smoke failed")
        self.assertFalse(self.health()["last"]["ok"])
        broken = 3  # merges 1..2 good, 3..5 bad
        for _ in range(5):
            jobs = [j for j in self.pending() if j.get("bisect")]
            if not jobs:
                break
            j = jobs[-1]
            (self.queue / "pending" / f"{j['id']}.json").unlink()
            prtest.mainResult(self.queue, self.warm, j, j["sha"], c.index(j["sha"]) < broken, "x")
        h = self.health()
        self.assertEqual(h["culprit"]["sha"], c[broken])
        self.assertIn("Merge #3", h["culprit"]["subject"])
        self.assertIn("main broke at", (self.queue / "problems.log").read_text())
        self.assertFalse(h["last"]["ok"])  # bisect steps never change "last"
        # An older main checked later (the nightly on the game folder) doesn't hide the failure.
        prtest.mainResult(self.queue, self.warm, {"id": "n3"}, c[1], True, "ok")
        self.assertEqual(self.health()["last"]["sha"], c[5])
        # A newer good main clears it and queues the game update the failure held back.
        (self.origin / "f.txt").write_text("fixed")
        sh(self.origin, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "--quiet", "-am", "fix")
        fixed = sh(self.origin, "rev-parse", "HEAD")
        prtest.mainResult(self.queue, self.warm, {"id": "n4"}, fixed, True, "ok")
        self.assertTrue(self.health()["last"]["ok"])
        self.assertTrue(any(j.get("kind") == "game-update" for j in self.pending()))


if __name__ == "__main__":
    unittest.main()
