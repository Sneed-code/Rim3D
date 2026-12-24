"""Tests for tools/pcqueue/pcqueue.py: jobs run in order, results and logs land in done/, waits and cancels work."""

import io
import json
import os
import sys
import tempfile
import unittest
from unittest import mock
from contextlib import redirect_stdout
from datetime import datetime
from pathlib import Path

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "pcqueue"))
import pcqueue  # noqa: E402

PY = sys.executable


class PcQueueTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = pcqueue.pcqDirs(self.tmp.name)
        self.notified = []  # PR comments a failed PR test would post
        self._notify = pcqueue.pcqNotifyFailure
        pcqueue.pcqNotifyFailure = lambda root, job: self.notified.append(job)
        # No real lock files or quiet hours in tests.
        (self.root / "settings.json").write_text(json.dumps(
            {"lockFiles": [str(self.root / "update.lock")], "quietStart": "00:00", "quietEnd": "00:00",
             "pollSeconds": 0.2, "busyProcesses": []}))

    def tearDown(self):
        pcqueue.pcqNotifyFailure = self._notify
        self.tmp.cleanup()

    def add(self, name, code, **opts):
        job = pcqueue.pcqMakeJob(self.root, name, [PY, "-c", code], str(self.root), **opts)
        os.utime(self.root / "pending" / f"{job['id']}.json", (0, 0))  # not "just written"
        return job

    def run_once(self):
        with redirect_stdout(io.StringIO()) as out:
            pcqueue.Runner(self.root, once=True).loop()
        return out.getvalue()

    def result(self, job):
        return json.loads((self.root / "done" / f"{job['id']}.json").read_text())

    def test_pr_test_goes_to_the_pr_line(self):
        fake = self.root / "line.py"
        fake.write_text("import pathlib, sys\npathlib.Path(__file__).with_suffix('.txt').write_text('|'.join(sys.argv[1:]))\n")
        old = pcqueue.PR_LINE, pcqueue.DEFAULT_DIR
        pcqueue.PR_LINE, pcqueue.DEFAULT_DIR = str(fake), str(self.root)
        try:
            with redirect_stdout(io.StringIO()), self.assertRaises(SystemExit) as e:
                pcqueue.main(["--dir", str(self.root), "test", "--branch", "b", "--pr", "650", "--merge",
                              "--smokes", "melee;newgame -TimeoutSeconds 480"])
        finally:
            pcqueue.PR_LINE, pcqueue.DEFAULT_DIR = old
        self.assertEqual(e.exception.code, 0)
        self.assertEqual((self.root / "line.txt").read_text(), "add|650|melee|newgame -TimeoutSeconds 480")
        self.assertEqual(list((self.root / "pending").glob("*.json")), [])

    def test_runs_jobs_in_order_and_keeps_logs(self):
        a = self.add("first", "print('hello from a')")
        b = self.add("second", "import sys; print('b fails'); sys.exit(3)")
        self.run_once()
        ra, rb = self.result(a), self.result(b)
        self.assertEqual(ra["status"], "ok")
        self.assertEqual(ra["exitCode"], 0)
        self.assertIn("hello from a", ra["logTail"])
        self.assertEqual(rb["status"], "failed")
        self.assertEqual(rb["exitCode"], 3)
        self.assertLessEqual(ra["finished"], rb["started"])
        self.assertEqual(list((self.root / "pending").glob("*.json")), [])
        self.assertEqual(list((self.root / "running").glob("*.json")), [])
        self.assertFalse((self.root / "runner.lock").exists())

    def test_waits_for_held_update_lock(self):
        (self.root / "update.lock").write_text(f"{os.getpid()} now\n")  # a live process holds it
        job = self.add("update", "print('x')")
        out = self.run_once()
        self.assertIn("update.lock held", out)
        pending = json.loads((self.root / "pending" / f"{job['id']}.json").read_text())
        self.assertEqual(pending["status"], "waiting")
        # A light job is not held back, a dead holder doesn't count.
        (self.root / "update.lock").write_text("999999 then\n")
        self.run_once()
        self.assertEqual(self.result(job)["status"], "ok")

    def test_cancel_pending_and_timeout(self):
        a = self.add("dropped", "print('never')")
        (self.root / "cancel" / a["id"]).write_text("x")
        b = self.add("slow", "import time; time.sleep(30)", timeoutMin=0.02)
        self.run_once()
        self.assertEqual(self.result(a)["status"], "cancelled")
        self.assertEqual(self.result(b)["status"], "timeout")

    def test_recovers_jobs_from_a_dead_runner(self):
        job = self.add("interrupted", "print('again')")
        src = self.root / "pending" / f"{job['id']}.json"
        data = json.loads(src.read_text())
        data["attempts"] = 1
        (self.root / "running" / src.name).write_text(json.dumps(data))
        src.unlink()
        self.run_once()
        r = self.result(job)
        self.assertEqual(r["status"], "ok")
        self.assertEqual(r["attempts"], 2)
        self.assertIn("requeued", r)

    def test_bad_json_is_set_aside(self):
        bad = self.root / "pending" / "20260101-000000-bad.json"
        bad.write_text("{not json")
        os.utime(bad, (0, 0))
        self.run_once()
        self.assertTrue(bad.with_suffix(".bad").exists())

    def test_one_runner_at_a_time(self):
        # Another live process (our parent) holds the runner lock: a second runner stands down.
        (self.root / "runner.lock").write_text(f"{os.getppid()} x\n")
        self.assertFalse(pcqueue.Runner(self.root, once=True).takeLock())

    def test_reads_job_with_bom(self):
        # PowerShell's Set-Content/Out-File write UTF-8 with a byte order mark.
        path = self.root / "bom.json"
        path.write_bytes(b"\xef\xbb\xbf" + json.dumps({"id": "x"}).encode())
        self.assertEqual(pcqueue.pcqRead(path), {"id": "x"})

    def test_quiet_hours(self):
        cfg = dict(pcqueue.DEFAULTS)  # 23:30 to 09:00
        self.assertTrue(pcqueue.pcqInQuietHours(cfg, datetime(2026, 12, 9, 23, 45)))
        self.assertTrue(pcqueue.pcqInQuietHours(cfg, datetime(2026, 12, 9, 3, 0)))
        self.assertFalse(pcqueue.pcqInQuietHours(cfg, datetime(2026, 12, 9, 9, 0)))
        self.assertTrue(pcqueue.pcqInQuietHours(cfg, datetime(2026, 12, 9, 8, 59)))
        self.assertFalse(pcqueue.pcqInQuietHours(cfg, datetime(2026, 12, 9, 15, 0)))

    def test_cli_add_status_wait(self):
        with redirect_stdout(io.StringIO()) as out:
            pcqueue.main(["--dir", str(self.root), "add", "--name", "cli job", "--light", "--", PY, "-c", "print(42)"])
        job_id = out.getvalue().strip()
        self.assertTrue(job_id.endswith("cli-job"))
        os.utime(self.root / "pending" / f"{job_id}.json", (0, 0))
        self.run_once()
        with redirect_stdout(io.StringIO()) as out:
            pcqueue.main(["--dir", str(self.root), "status"])
        self.assertIn(job_id, out.getvalue())
        with redirect_stdout(io.StringIO()) as out, self.assertRaises(SystemExit) as ex:
            pcqueue.main(["--dir", str(self.root), "wait", job_id[:15]])
        self.assertEqual(ex.exception.code, 0)
        self.assertIn("42", out.getvalue())

    def test_every_retry_keeps_its_place_in_line(self):
        self.assertEqual(pcqueue.pcqRetryStamp("20261216-210506-vd8uyh-test"), "20261216-210506")
        self.assertEqual(pcqueue.pcqRetryStamp("20261216-210506-vd8uyh-test-retry"), "20261216-210506")
        self.assertEqual(pcqueue.pcqRetryStamp("20261216-210506-vd8uyh-test-retry-2"), "20261216-210506")
        self.assertIsNone(pcqueue.pcqRetryStamp("vd8uyh-test"))
        old = "20261216-210506-vd8uyh-test"
        pcqueue.pcqWrite(self.root / "done" / f"{old}.json", {"id": old, "status": "failed"})
        pcqueue.pcqMakeJob(self.root, "later-test", ["prtest"], None)
        with redirect_stdout(io.StringIO()) as out:
            pcqueue.main(["--dir", str(self.root), "test", "--branch", "claude/project-thread-vd8uyh", "--retry-of", old])
        retry = out.getvalue().strip()
        self.assertEqual(retry, old + "-retry")
        order = [p.stem for p in sorted((self.root / "pending").glob("*.json"))]
        self.assertEqual(order[0], retry)  # ahead of the job queued after the failed one
        self.assertEqual(pcqueue.pcqRead(self.root / "pending" / f"{retry}.json")["retryOf"], old)
        self.assertEqual(pcqueue.pcqFind(self.root, old)[0], "done")  # the old id still finds the old job
        with redirect_stdout(io.StringIO()) as out:
            pcqueue.main(["--dir", str(self.root), "test", "--branch", "claude/project-thread-vd8uyh", "--retry-of", retry])
        self.assertEqual(out.getvalue().strip(), old + "-retry-2")  # a second retry keeps the original place too

    def test_side_lane_runs_beside_the_build_lane(self):
        # A Neon/Astra job (only waits on the cloud) runs at the same time as a build job.
        stamp = "import time, pathlib; pathlib.Path(r'%s').write_text(str(time.time())); time.sleep(1.5)"
        a = self.add("build-thing", stamp % (self.root / "a.txt"))
        b = self.add("neon-thing", stamp % (self.root / "b.txt"), lane="side")
        self.run_once()
        ra, rb = self.result(a), self.result(b)
        self.assertEqual((ra["status"], rb["status"]), ("ok", "ok"))
        self.assertLess(abs(float((self.root / "a.txt").read_text()) - float((self.root / "b.txt").read_text())), 1.0)

    def test_lane_guess(self):
        self.assertEqual(pcqueue.pcqLane({"cmd": ["powershell", "-File", "x.ps1"], "id": "a"}), "build")
        script = self.root / "neon.ps1"
        script.write_text("& $env:LOCALAPPDATA\\agy\\bin\\agy.exe run")
        self.assertEqual(pcqueue.pcqLane({"cmd": ["powershell", "-File", str(script)], "id": "b"}), "side")
        # Art that ends with update.py is still side (update.py waits for the build lane itself, 2026-12-16) ...
        script.write_text("agy.exe run; python tools\\update.py")
        self.assertEqual(pcqueue.pcqLane({"cmd": ["powershell", "-File", str(script)], "id": "c"}), "side")
        self.assertEqual(pcqueue.pcqLane({"cmd": ["powershell", "-File", str(script)], "id": "c2"}, art_side=False),
                         "build")
        # ... even when the job says "build"; Blender-only art too; art that runs Unreal directly stays build.
        self.assertEqual(pcqueue.pcqLane({"cmd": ["powershell", "-File", str(script)], "id": "c3", "lane": "build"}),
                         "side")
        self.assertEqual(pcqueue.pcqLane({"cmd": ["blender", "-b", "-P", "make.py"], "id": "e"}), "side")
        script.write_text("agy.exe run; UnrealEditor-Cmd.exe Rim3D.uproject -run=ImportThings")
        self.assertEqual(pcqueue.pcqLane({"cmd": ["powershell", "-File", str(script)], "id": "f"}), "build")
        self.assertEqual(pcqueue.pcqLane({"kind": "prtest", "id": "d"}), "build")
        self.assertEqual(pcqueue.pcqLane({"kind": "game-update", "id": "g", "cmd": ["astra"]}), "build")

    def test_light_pr_skip_and_heavy_weight(self):
        globs = pcqueue.DEFAULTS["lightSkipGlobs"]
        self.assertTrue(pcqueue.pcqPrSkippable(["docs/status/abc.md", "BACKLOG.md", "tools/pcqueue/pcqueue.py",
                                                "0k35e8/astra/Brief.BRIEF.md"], globs))
        self.assertFalse(pcqueue.pcqPrSkippable([], globs))
        self.assertFalse(pcqueue.pcqPrSkippable(["docs/a.md", "game/Source/Rim3D/X.cpp"], globs))
        self.assertFalse(pcqueue.pcqPrSkippable(["tools/update.py"], globs))
        self.assertFalse(pcqueue.pcqPrSkippable(["data/defs/Things/Gun.json"], globs))
        self.assertFalse(pcqueue.pcqPrSkippable(["docs/x.md", "tools/makehuman/hair.md"], globs))  # heavy input
        for f in ("tools/makehuman/grow.py", "assets/mh_faceshapes/a.json", "game/Source/Rim3DEditor/HairX.cpp",
                  "game/Source/Rim3D/MetaHumanBody.cpp"):
            self.assertEqual(pcqueue.pcqPrWeight([f]), "heavy", f)

    def test_bisect_next(self):
        self.assertIsNone(pcqueue.pcqBisectNext(["bad"]))
        self.assertEqual(pcqueue.pcqBisectNext(["a", "bad"]), "a")
        self.assertEqual(pcqueue.pcqBisectNext(["a", "b", "c", "d", "bad"]), "c")

    def test_light_pr_test_passes_without_running(self):
        job = pcqueue.pcqMakeJob(self.root, "abc123-test", ["prtest"], None, kind="prtest", branch="claude/x-abc123",
                                 weight="light", skippable=True, sha="f" * 40)
        os.utime(self.root / "pending" / f"{job['id']}.json", (0, 0))
        self.run_once()
        r = self.result(job)
        self.assertEqual((r["status"], r.get("skipped")), ("ok", "light"))
        # Switched off: the same job is tested on the PC (here: the batch script, which can't run, fails it).
        cfg = json.loads((self.root / "settings.json").read_text())
        cfg.update(lightPrSkipTest=False, prtestScript=str(self.root / "fake_prtest.py"))
        (self.root / "settings.json").write_text(json.dumps(cfg))
        (self.root / "fake_prtest.py").write_text("print('tested')")
        job2 = pcqueue.pcqMakeJob(self.root, "abc124-test", ["prtest"], None, kind="prtest", branch="claude/x-abc124",
                                  weight="light", skippable=True, sha="f" * 40)
        os.utime(self.root / "pending" / f"{job2['id']}.json", (0, 0))
        self.run_once()
        self.assertNotEqual(self.result(job2).get("skipped"), "light")

    def test_light_pr_sweep_queues_merge_jobs_once(self):
        prs = [
            {"number": 1, "title": "docs", "head": {"sha": "a" * 40, "ref": "claude/a", "repo": {"full_name": "Sneed-code/Rim3D"}}},
            {"number": 2, "title": "code", "head": {"sha": "b" * 40, "ref": "claude/b", "repo": {"full_name": "Sneed-code/Rim3D"}}},
            {"number": 3, "title": "draft", "draft": True,
             "head": {"sha": "c" * 40, "ref": "claude/c", "repo": {"full_name": "Sneed-code/Rim3D"}}},
            {"number": 4, "title": "fork", "head": {"sha": "d" * 40, "ref": "x", "repo": {"full_name": "other/Rim3D"}}}]
        files = {"claude/a": ["docs/x.md", "tools/pcqueue/pcqueue.py"], "claude/b": ["game/Source/Rim3D/A.cpp"]}
        last = {}
        saved = (pcqueue.pcqOpenPrs, pcqueue.pcqPrChanged, pcqueue.pcqPrHead, pcqueue.pcqHeavyInputs)
        pcqueue.pcqOpenPrs = lambda cfg: prs
        pcqueue.pcqPrChanged = lambda repo, ref: (last.__setitem__("ref", ref), files.get(ref))[1]
        pcqueue.pcqPrHead = lambda repo: {"claude/a": "a" * 40, "claude/b": "b" * 40}[last["ref"]]
        pcqueue.pcqHeavyInputs = lambda repo: ()
        try:
            r = pcqueue.Runner(self.root, once=True)
            r.cfg = pcqueue.pcqSettings(self.root)
            queued = r.lightSweep(force=True)
            self.assertEqual(len(queued), 1)
            job = pcqueue.pcqRead(self.root / "pending" / f"{queued[0]}.json")
            self.assertEqual((job["pr"], job["sha"], job["lane"], job.get("light")), (1, "a" * 40, "side", True))
            self.assertIn("--merge-when-green", job["cmd"])
            # Same heads again: nothing new (PR 1 has its job, PR 2 was looked at and is code).
            self.assertEqual(r.lightSweep(force=True), [])
            # Off switch.
            r.cfg["autoSweepLight"] = False
            prs[1]["head"]["sha"] = "e" * 40
            self.assertEqual(r.lightSweep(force=True), [])
        finally:
            pcqueue.pcqOpenPrs, pcqueue.pcqPrChanged, pcqueue.pcqPrHead, pcqueue.pcqHeavyInputs = saved

    def test_game_update_runs_before_the_next_pr_test(self):
        # test, merge, update, next: a merged PR's game update goes ahead of the PR tests waiting behind it.
        self.assertLess(pcqueue.pcqBuildRank({"kind": "game-update"}, None), pcqueue.pcqBuildRank({"kind": "prtest"}, None))

    def test_cancelled_pr_test_posts_no_comment(self):
        runner = pcqueue.Runner(self.root, once=True)
        job = pcqueue.pcqMakeJob(self.root, "t", ["prtest"], None, kind="prtest", pr=5)
        src = self.root / "pending" / f"{job['id']}.json"
        slot = pcqueue.Slot({"id": job["id"] + "-run"}, None, [(job, src)])
        runner.finishBatch(slot, "cancelled", None)
        self.assertEqual(json.loads((self.root / "done" / f"{job['id']}.json").read_text())["status"], "cancelled")
        self.assertEqual(self.notified, [])

    def test_pr_tests_run_one_at_a_time(self):
        # sneed 2026-12-17 (runner v16): no batches; with 9 PR tests waiting, one runs.
        runner = pcqueue.Runner(self.root, once=True)
        for i in range(9):
            pcqueue.pcqMakeJob(self.root, f"t-{i}", ["prtest"], None, kind="prtest", weight="light")
        _, _, members = runner.pick("build", runner.pendingJobs())
        self.assertEqual(len(members), 1)

    def test_same_thread_side_job_finishes_before_its_test(self):
        neon = self.add("neon", "import time; time.sleep(1)", lane="side", tag="abc123")
        test = self.add("test", "print('t')", tag="abc123")
        self.run_once()
        self.assertGreaterEqual(self.result(test)["started"], self.result(neon)["finished"])

    def test_pr_tests_run_alone_and_a_failure_is_never_rerun(self):
        # A fake prtest.py: each run gets one PR; the second PR's "requeue" (old batch wording) is its own failure.
        fake = self.root / "fake_prtest.py"
        fake.write_text(
            "import json, sys, pathlib\n"
            "a = sys.argv; q = pathlib.Path(a[a.index('--queue') + 1]); ids = a[a.index('--batch') + 2:]\n"
            "for i in ids:\n"
            "    st = 'ok' if i.endswith('one') else 'requeue'\n"
            "    (q / 'results' / (i + '.json')).write_text(json.dumps({'status': st, 'note': str(len(ids))}))\n")
        cfg = json.loads((self.root / "settings.json").read_text())
        cfg["prtestScript"] = str(fake)
        (self.root / "settings.json").write_text(json.dumps(cfg))
        with redirect_stdout(io.StringIO()) as out:
            pcqueue.main(["--dir", str(self.root), "test", "--branch", "claude/project-thread-aaaaa1", "--name", "one"])
            pcqueue.main(["--dir", str(self.root), "test", "--branch", "claude/project-thread-bbbbb2", "--name", "two",
                          "--smokes", "melee,load"])
        one, two = out.getvalue().split()
        for i in (one, two):
            os.utime(self.root / "pending" / f"{i}.json", (0, 0))
        self.run_once()
        r1, r2 = (json.loads((self.root / "done" / f"{i}.json").read_text()) for i in (one, two))
        self.assertEqual((r1["status"], r1["note"]), ("ok", "1"))  # alone
        self.assertEqual((r2["status"], r2["note"]), ("failed", "1"))  # alone, and not run again
        self.assertEqual(r2["smokes"], ["melee", "load"])
        self.assertEqual(r2.get("attempts", 1), 1)
        self.assertEqual([j["id"] for j in self.notified], [two])  # the failed one's PR hears about it, once
        text = pcqueue.pcqFailureText(dict(r2, errors=["C.cpp(3): error C2065"]))
        self.assertIn("PC test failed", text)
        self.assertIn("C2065", text)

    def test_alone_reasons(self):
        self.assertEqual(pcqueue.pcqAloneReason(["game/Source/Rim3D/Rim3D.Build.cs"], []), "changes build rules")
        self.assertEqual(pcqueue.pcqAloneReason(["game/Source/Rim3D/A.cpp"], ["compile failed"]),
                         "its PR test failed in the last 48 hours")
        self.assertIsNone(pcqueue.pcqAloneReason(["game/Source/Rim3D/A.cpp"], []))

    def test_expired_and_daily(self):
        job = self.add("late", "print('x')", expires="2000-01-01 00:00:00")
        self.run_once()
        self.assertEqual(self.result(job)["status"], "expired")
        cfg = {"daily": [{"name": "warm-main", "at": "22:20", "windowMin": 60, "job": {"kind": "warm-main"}}]}
        due = pcqueue.pcqDailyDue(cfg, {}, datetime(2026, 12, 15, 22, 30))
        self.assertEqual(len(due), 1)
        self.assertEqual(due[0][1], "2026-12-15 23:20:00")
        self.assertEqual(pcqueue.pcqDailyDue(cfg, {"warm-main": "2026-12-15"}, datetime(2026, 12, 15, 22, 30)), [])
        self.assertEqual(pcqueue.pcqDailyDue(cfg, {}, datetime(2026, 12, 15, 23, 25)), [])
        self.assertEqual(pcqueue.pcqDailyDue(cfg, {}, datetime(2026, 12, 15, 9, 0)), [])

    def test_restart_flag_stops_an_idle_runner(self):
        job = self.add("after-restart", "print('x')")
        runner = pcqueue.Runner(self.root, once=True)
        with redirect_stdout(io.StringIO()):
            pcqueue.main(["--dir", str(self.root), "restart"])
        os.utime(self.root / "restart", (runner.born + 1, runner.born + 1))
        runner.loop()
        self.assertFalse((self.root / "restart").exists())
        self.assertTrue((self.root / "pending" / f"{job['id']}.json").exists())  # stopped before starting it
        # A flag from before a runner started is stale: removed, and the job runs.
        (self.root / "restart").write_text("old")
        os.utime(self.root / "restart", (0, 0))
        self.run_once()
        self.assertEqual(self.result(job)["status"], "ok")
    def test_adopts_a_job_still_running_from_the_old_runner(self):
        import subprocess as sp
        import threading
        proc = sp.Popen([PY, "-c", "import time; time.sleep(1.5)"])
        threading.Thread(target=proc.wait, daemon=True).start()  # reaped when it ends, as on Windows
        job = self.add("hair", "print('never run again')")
        src = self.root / "pending" / f"{job['id']}.json"
        data = json.loads(src.read_text())
        data.update(attempts=1, adoptPid=proc.pid)
        (self.root / "running" / src.name).write_text(json.dumps(data))
        src.unlink()
        other = self.add("next", "print('after')")
        self.run_once()
        r = self.result(job)
        self.assertEqual(r["status"], "ok" if pcqueue.IS_WIN else "ended")  # Windows can read its exit code
        self.assertNotIn("never run again", r["logTail"])
        self.assertGreaterEqual(self.result(other)["started"], r["finished"])

    def test_adopted_job_keeps_its_exit_code(self):
        """2026-12-24: the runner updated itself during a game update that worked; it was noted as "ended" and the PR
        line took that for a failure."""
        import subprocess as sp
        import threading
        procs = {}

        class Watch:  # what Windows gives through the process handle (the runner's selftest checks the real one)
            def __init__(self, pid):
                self.pid = pid

            def code(self):
                return procs[self.pid].wait()

            def close(self):
                procs[self.pid].closed = True

        for want, status in ((0, "ok"), (3, "failed")):
            proc = sp.Popen([PY, "-c", f"import sys, time; time.sleep(1); sys.exit({want})"])
            procs[proc.pid] = proc
            threading.Thread(target=proc.wait, daemon=True).start()
            job = self.add(f"update{want}", "print('never run again')")
            src = self.root / "pending" / f"{job['id']}.json"
            data = json.loads(src.read_text())
            data.update(attempts=1, adoptPid=proc.pid)
            (self.root / "running" / src.name).write_text(json.dumps(data))
            src.unlink()
            with mock.patch.object(pcqueue, "PcqExitWatch", Watch):
                self.run_once()
            r = self.result(job)
            self.assertEqual((r["status"], r["exitCode"]), (status, want))
            self.assertTrue(proc.closed)


    # ---- watchdog (2026-12-15: one job held the queue for 9.5 hours)

    def fast(self, **extra):
        cfg = json.loads((self.root / "settings.json").read_text())
        cfg.update({"watchSeconds": 0.3, "stallMin": {"build": 0.05, "side": 0.05}, "retryDelayMin": 0}, **extra)
        (self.root / "settings.json").write_text(json.dumps(cfg))

    def test_selftest_passes_here(self):
        self.assertEqual(pcqueue.pcqSelftest(say=lambda m: None), [])

    def test_stuck_job_is_stopped_retried_once_and_explained(self):
        self.fast()
        job = self.add("silent", "import time; time.sleep(60)")
        after = self.add("next", "print('runs after')")
        self.run_once()
        r = self.result(job)
        self.assertEqual(r["status"], "stalled")
        self.assertEqual(r["attempts"], 2)
        self.assertIn("no new log output", r["reason"])
        self.assertEqual(len(r["problems"]), 1)
        self.assertEqual(self.result(after)["status"], "ok")
        with redirect_stdout(io.StringIO()) as out:
            pcqueue.main(["--dir", str(self.root), "status"])
        self.assertIn("watchdog, last 24 h", out.getvalue())
        self.assertIn("WHY:", out.getvalue())

    def test_busy_job_with_output_is_not_stalled(self):
        self.fast()
        job = self.add("chatty", "import time\nfor i in range(12):\n print(i, flush=True); time.sleep(0.4)")
        self.run_once()
        self.assertEqual(self.result(job)["status"], "ok")

    def test_busy_cpu_without_output_is_not_stalled(self):
        self.fast()
        job = self.add("crunch", "import time\nt = time.time()\nwhile time.time() - t < 5: pass")
        self.run_once()
        self.assertEqual(self.result(job)["status"], "ok")

    def test_ram_starved_job_waits_for_ram_before_its_retry(self):
        self.fast(ramLowGb=10 ** 6, ramStarveMin=0.02, ramStartGb=10 ** 6, ramWaitMaxMin=30, maxAttempts=2)
        job = self.add("compile", "import time\nfor i in range(100):\n print(i, flush=True); time.sleep(0.2)")
        self.run_once()
        pending = json.loads((self.root / "pending" / f"{job['id']}.json").read_text())
        self.assertTrue(pending["ramWait"])
        self.assertIn("ram-starved", pending["lastProblem"])
        self.assertIn("waiting for free RAM", pending["waiting"])

    def test_timeout_is_capped_per_lane(self):
        r = pcqueue.Runner(self.root, once=True)
        self.assertEqual(r.timeoutFor({"timeoutMin": 900}, "build"), 240)
        self.assertEqual(r.timeoutFor({"timeoutMin": 60}, "build"), 60)
        self.assertEqual(r.timeoutFor({}, "side"), 240)
        self.assertEqual(r.timeoutFor({"timeoutMin": 900}, "side"), 360)

    def test_hung_runner_is_replaced(self):
        import subprocess as sp
        hung = sp.Popen([PY, "-c", "import time; time.sleep(60)"])
        try:
            (self.root / "runner.lock").write_text(f"{hung.pid} x\n")
            (self.root / "runner.json").write_text(json.dumps({"pid": hung.pid}))
            runner = pcqueue.Runner(self.root, once=True)
            self.assertFalse(runner.takeLock())  # heartbeat fresh: a live runner, stand down
            os.utime(self.root / "runner.json", (0, 0))
            self.assertTrue(runner.takeLock())  # heartbeat 15+ min old: hung, replaced
            hung.wait(timeout=10)
            runner.releaseLock()
        finally:
            hung.kill()
            hung.wait()

    def test_quick_failures_pause_the_build_lane(self):
        r = pcqueue.Runner(self.root, once=True)
        with redirect_stdout(io.StringIO()):
            r.noteQuickFail("failed", 5)
            r.noteQuickFail("failed", 5)
            self.assertEqual(r.build_hold_until, 0.0)
            r.noteQuickFail("failed", 5)
            first = r.build_hold_until - pcqueue.time.time()
            self.assertTrue(100 < first <= 120, first)
            r.noteQuickFail("failed", 5)
            self.assertTrue(r.build_hold_until - pcqueue.time.time() > 200)
            for _ in range(10):
                r.noteQuickFail("failed", 5)
            self.assertLessEqual(r.build_hold_until - pcqueue.time.time(), 30 * 60)
            r.noteQuickFail("failed", 900)  # a real (long) failure resets the backoff
            self.assertEqual((r.quick_fails, r.build_hold_until), (0, 0.0))
            r.noteQuickFail("failed", 5)
            r.noteQuickFail("ok", 5)
            self.assertEqual(r.quick_fails, 0)

    @unittest.skipUnless(os.name == "nt", "console windows are a Windows thing")
    def test_children_start_without_a_console_window(self):
        import subprocess
        self.assertTrue(getattr(subprocess.Popen, "pcqHidden", False))
        p = subprocess.Popen([PY, "-c", "pass"])
        p.wait()
        self.assertEqual(p.returncode, 0)
        # A child that asks for its own console (or none) keeps that choice.
        p = subprocess.Popen([PY, "-c", "pass"], creationflags=0x00000008)
        p.wait()
        self.assertEqual(p.returncode, 0)


    def test_art_consoles_are_matched_by_program(self):
        names = pcqueue.DEFAULTS["hideConsoles"]
        self.assertIn("blender.exe", names)
        m = pcqueue.pcqHideMatch
        bl = r"C:\Program Files\Blender Foundation\Blender 5.3\blender.exe"
        self.assertTrue(m("anything", bl, names))
        self.assertTrue(m(bl, "", names))  # owner unreadable: the console's default title names the program
        self.assertTrue(m(bl, r"C:\Windows\System32\conhost.exe", names))
        self.assertTrue(m('"' + bl.upper() + '"', "", names))
        self.assertFalse(m(r"C:\Windows\System32\cmd.exe", r"C:\Windows\System32\cmd.exe", names))
        self.assertFalse(m("blender.exe notes - Notepad", "", names))
        self.assertFalse(m(bl, bl, []))
        self.assertEqual(pcqueue.pcqHideConsolesNow([]), 0)

    def test_usercustomize_installs_once_and_spares_foreign_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(pcqueue.pcqInstallUserCustomize(tmp), "installed")
            self.assertEqual(pcqueue.pcqInstallUserCustomize(tmp), "same")
            dest = Path(tmp) / "usercustomize.py"
            dest.write_text("# rim3d-usercustomize-marker older copy\n", encoding="utf-8")
            self.assertEqual(pcqueue.pcqInstallUserCustomize(tmp), "installed")
            dest.write_text("print('someone else')\n", encoding="utf-8")
            self.assertEqual(pcqueue.pcqInstallUserCustomize(tmp), "foreign")
            self.assertEqual(dest.read_text(encoding="utf-8"), "print('someone else')\n")
        compile(pcqueue.PCQ_USERCUSTOMIZE, "usercustomize.py", "exec")
        self.assertIn("0x08000000", pcqueue.PCQ_USERCUSTOMIZE)

if __name__ == "__main__":
    unittest.main()
