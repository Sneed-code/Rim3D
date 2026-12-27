#!/usr/bin/env python3
"""Stops `git push` to a branch while the PC tests its last commit (docs/setup/pcqueue.md "No push while the PC tests").

The PC's line (tools/prline/backlog.py, version 13) sets the commit status `pc-test` on the commit under test: pending from the start
until the verdict, also while a passed PR waits for its merge. As git's pre-push hook this file reads the status of the commit that is
on GitHub now and refuses the push while it is pending. PR 733 passed on 2026-12-26 and couldn't merge: its thread had pushed meanwhile.

  python3 tools/push_guard.py install      put it into this clone, once
  python3 tools/push_guard.py ask <sha>    is this commit on test?

After the verdict (a fail or the merge, told on the PR) pushes go through again. Only sneed can end a running test before that.
The hook is a copy in .git/hooks, so it also holds on branches that don't have this file: keep it to the standard library."""
import datetime
import json
import subprocess
import sys
import time
from pathlib import Path

REPO = "sneed-code/rim3d"
CONTEXT = "pc-test"
STALE_H = 12  # the PC went off in the middle: nothing is running any more
MARK = "push_guard.py: stops a push"  # how install() knows its own hook


def statuses(sha):
    """The commit's statuses, newest first; asked three times, for a passing fault."""
    err = ""
    for wait in (0, 2, 5):
        time.sleep(wait)
        try:
            r = subprocess.run(["gh", "api", f"repos/{REPO}/commits/{sha}/statuses?per_page=100"], capture_output=True, text=True, timeout=40)
        except (OSError, subprocess.SubprocessError) as ex:
            err = str(ex)
            continue
        if r.returncode == 0:
            return json.loads(r.stdout)
        err = (r.stderr or r.stdout).strip()
    raise RuntimeError(err[:300])


def onTest(rows, now=None):
    """What the PC says it is doing with the commit, or "" when it isn't on test."""
    now = now or datetime.datetime.now(datetime.timezone.utc)
    row = next((r for r in rows if r.get("context") == CONTEXT), None)
    if not row or row.get("state") != "pending":
        return ""
    since = datetime.datetime.fromisoformat(row["created_at"].replace("Z", "+00:00"))
    if (now - since).total_seconds() > STALE_H * 3600:
        return ""
    return f"{row.get('description') or 'testing'} (since {since:%H:%M} UTC)"


def prePush(url, lines, ask=statuses):
    """git's pre-push: `<local ref> <local sha> <remote ref> <remote sha>` a line. Returns why not, or ""."""
    if REPO not in url.lower():
        return ""
    for ln in lines:
        part = ln.split()
        if len(part) != 4 or not part[3].strip("0"):
            continue  # a new branch
        ref, sha = part[2].replace("refs/heads/", ""), part[3]
        try:
            what = onTest(ask(sha))
        except Exception as ex:  # noqa: BLE001 - not knowing is no reason to throw a test away
            what = f"can't ask GitHub whether the PC tests it ({ex}); try again in a minute"
        if what:
            return (f"PUSH STOPPED: {ref} at {sha[:8]}: {what}.\n"
                    "A push now throws that test away: it would pass and not merge. Keep the commit here and push when the verdict is on\n"
                    "the PR (a fail or the merge). Only sneed can end a running test before that: ask, and end it on the PC, not by a push.")
    return ""


def install(folder=None):
    """Copies this file into the clone's hooks: one place for all its worktrees."""
    folder = Path(folder or Path(__file__).resolve().parent)
    r = subprocess.run(["git", "rev-parse", "--path-format=absolute", "--git-path", "hooks"], cwd=folder, capture_output=True, text=True)
    if r.returncode:
        return "no git clone: nothing installed"
    hook, text = Path(r.stdout.strip()) / "pre-push", Path(__file__).read_text(encoding="utf-8") + f"# {MARK}\n"
    old = hook.read_text(encoding="utf-8", errors="replace") if hook.exists() else ""
    if old == text:
        return "in place"
    if old and MARK not in old:
        return f"another pre-push hook is there, left alone: {hook}"
    hook.parent.mkdir(parents=True, exist_ok=True)
    hook.write_text(text, encoding="utf-8")
    hook.chmod(0o755)
    return f"installed: {hook}"


def main(argv):
    if Path(argv[0]).name == "pre-push":
        why = prePush(argv[2] if len(argv) > 2 else "", sys.stdin.read().splitlines())
        if why:
            print(why, file=sys.stderr)
        return 1 if why else 0
    if argv[1:] == ["install"]:
        print(f"push_guard: {install()}")
        return 0
    if len(argv) == 3 and argv[1] == "ask":
        print(onTest(statuses(argv[2])) or "not on test")
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
