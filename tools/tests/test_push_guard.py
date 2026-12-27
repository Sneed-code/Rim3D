"""tools/push_guard.py: a real git push to a clone's remote, with GitHub's answer made up."""
import datetime
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import push_guard as guard  # noqa: E402


def row(state, hours=1.0, context="pc-test"):
    at = datetime.datetime.now(datetime.timezone.utc) - datetime.timedelta(hours=hours)
    return dict(context=context, state=state, created_at=at.strftime("%Y-%m-%dT%H:%M:%SZ"), description="the PC tests this commit")


class PushGuard(unittest.TestCase):
    URL = "https://github.com/Sneed-code/Rim3D"
    LINE = f"refs/heads/a {'1' * 40} refs/heads/a {'2' * 40}"

    def test_only_a_commit_on_test_stops_a_push(self):
        def why(rows, line=self.LINE, url=self.URL):
            return guard.prePush(url, [line], lambda _sha: rows)
        self.assertIn("PUSH STOPPED", why([row("pending")]))
        self.assertIn("PUSH STOPPED", why([row("pending", context="other"), row("pending")]))
        self.assertEqual(why([row("failure"), row("pending", 2)]), "")  # the verdict is newer
        self.assertIn("PUSH STOPPED", why([row("pending"), row("failure", 2)]))  # put back in line with the same commit, as 733 was
        self.assertEqual(why([]), "")
        self.assertEqual(why([row("pending", 13)]), "")  # the PC went off
        self.assertEqual(why([row("pending")], line=self.LINE[:-40] + "0" * 40), "")  # a new branch
        self.assertEqual(why([row("pending")], url="https://github.com/other/thing"), "")

    def test_no_answer_from_github_stops_it_too(self):
        def dead(_sha):
            raise RuntimeError("offline")
        self.assertIn("can't ask GitHub", guard.prePush(self.URL, [self.LINE], dead))

    @unittest.skipIf(os.name == "nt", "cloud clones only")
    def test_real_push(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            remote, clone, fake = tmp / "sneed-code" / "rim3d", tmp / "clone", tmp / "bin"
            fake.mkdir()
            answer = tmp / "answer.json"
            (fake / "gh").write_text(f"#!/bin/sh\ncat {answer}\n")
            (fake / "gh").chmod(0o755)
            env = dict(os.environ, PATH=f"{fake}:{os.environ['PATH']}", GIT_CONFIG_GLOBAL=os.devnull)

            def git(*args, cwd=clone):
                return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", *args], cwd=cwd, env=env, capture_output=True, text=True)

            def state(name):
                import json
                answer.write_text(json.dumps([row(name)] if name else []))
            git("init", "-q", "--bare", str(remote), cwd=tmp)
            git("clone", "-q", str(remote), str(clone), cwd=tmp)
            git("checkout", "-q", "-b", "a")
            self.assertIn("installed", guard.install(clone))
            self.assertEqual(guard.install(clone), "in place")
            state("")
            for n, (now, goes) in enumerate([("", True), ("pending", False), ("failure", True), ("pending", False), ("success", True)]):
                state(now)
                git("commit", "-q", "--allow-empty", "-m", str(n))
                r = git("push", "-q", "origin", "a")
                self.assertEqual(r.returncode == 0, goes, (n, now, r.stderr))
                if not goes:
                    self.assertIn("PUSH STOPPED", r.stderr)


if __name__ == "__main__":
    unittest.main()
