"""tools/online_run.py: when a full online run of a pack may start."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import online_run  # noqa: E402


class OnlineRun(unittest.TestCase):
    def why(self, checks, runs):
        def ask(url):
            if "/pulls" in url:
                return [dict(number=7, head=dict(sha="abc"))]
            if "/check-runs" in url:
                return dict(check_runs=[dict(status=s) for s in checks])
            return dict(workflow_runs=[dict(status=s) for s in runs])
        return online_run.whyNot(ask)

    def test_a_pr_comes_first(self):
        self.assertIn("PR 7 has 1 checks", self.why(["completed", "queued"], []))
        self.assertEqual(self.why(["completed"], ["completed", "in_progress"]), "")
        self.assertEqual(self.why([], []), "")

    def test_two_at_once_at_most(self):
        self.assertIn("2 runs", self.why(["completed"], ["queued", "in_progress", "completed"]))


if __name__ == "__main__":
    unittest.main()
