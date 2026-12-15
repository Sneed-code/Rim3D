"""Tests for tools/pcqueue/pcqueue.py: jobs run in order, results and logs land in done/, waits and cancels work."""

import io
import json
import os
import sys
import tempfile
import unittest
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
        # No real lock files or quiet hours in tests.
        (self.root / "settings.json").write_text(json.dumps(
            {"lockFiles": [str(self.root / "update.lock")], "quietStart": "00:00", "quietEnd": "00:00",
             "pollSeconds": 0.2}))

    def tearDown(self):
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

    def test_quiet_hours(self):
        cfg = {"quietStart": "23:30", "quietEnd": "10:00"}
        self.assertTrue(pcqueue.pcqInQuietHours(cfg, datetime(2026, 12, 9, 23, 45)))
        self.assertTrue(pcqueue.pcqInQuietHours(cfg, datetime(2026, 12, 9, 3, 0)))
        self.assertFalse(pcqueue.pcqInQuietHours(cfg, datetime(2026, 12, 9, 10, 0)))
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
        script.write_text("agy.exe run; python tools\\update.py")
        self.assertEqual(pcqueue.pcqLane({"cmd": ["powershell", "-File", str(script)], "id": "c"}), "build")
        self.assertEqual(pcqueue.pcqLane({"kind": "prtest", "id": "d"}), "build")

    def test_same_thread_side_job_finishes_before_its_test(self):
        neon = self.add("neon", "import time; time.sleep(1)", lane="side", tag="abc123")
        test = self.add("test", "print('t')", tag="abc123")
        self.run_once()
        self.assertGreaterEqual(self.result(test)["started"], self.result(neon)["finished"])

    def test_pr_tests_are_batched_and_requeued_alone(self):
        # A fake prtest.py: the first PR passes, the second is sent back to run alone, then fails alone.
        fake = self.root / "fake_prtest.py"
        fake.write_text(
            "import json, sys, pathlib\n"
            "a = sys.argv; q = pathlib.Path(a[a.index('--queue') + 1]); ids = a[a.index('--batch') + 2:]\n"
            "for i in ids:\n"
            "    st = 'ok' if i.endswith('one') else ('failed' if len(ids) == 1 else 'requeue')\n"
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
        self.assertEqual((r1["status"], r1["note"]), ("ok", "2"))  # tested in a batch of two
        self.assertEqual((r2["status"], r2["note"]), ("failed", "1"))  # then alone
        self.assertTrue(r2["solo"])
        self.assertEqual(r2["smokes"], ["melee", "load"])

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
        self.assertEqual(r["status"], "ended")
        self.assertNotIn("never run again", r["logTail"])
        self.assertGreaterEqual(self.result(other)["started"], r["finished"])


if __name__ == "__main__":
    unittest.main()
