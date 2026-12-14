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


if __name__ == "__main__":
    unittest.main()
