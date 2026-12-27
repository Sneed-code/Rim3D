#!/usr/bin/env python3
"""Full online runs of branches without a PR (the packs), so that they never take GitHub's machines from a PR that wants to merge.

  python3 tools/online_run.py start <branch>   starts one; refuses while an open PR has checks to go, or two such runs are going
  python3 tools/online_run.py clear            before a PR is opened or pushed: cancels these runs and says which to start again

GitHub gives us about 20 machines, and one run asks for 12. PR 733's last check, a job of two seconds, waited 37 minutes behind four pack
runs (2026-12-27). A commit whose run was cancelled counts as red on the PC: give it a new commit before it gets a PR."""
import json
import subprocess
import sys

REPO = "repos/sneed-code/rim3d"
MOST = 2


def api(*args):
    r = subprocess.run(["gh", "api", *args], capture_output=True, text=True, timeout=60)
    if r.returncode:
        raise SystemExit(f"GitHub: {(r.stderr or r.stdout).strip()[:300]}")
    return json.loads(r.stdout) if r.stdout.strip() else None


def going(ask=api):
    """The runs started by hand that aren't finished."""
    runs = ask(f"{REPO}/actions/workflows/sim.yml/runs?event=workflow_dispatch&per_page=50")["workflow_runs"]
    return [r for r in runs if r["status"] != "completed"]


def whyNot(ask=api):
    """Why no run may start now, or ""."""
    for p in ask(f"{REPO}/pulls?state=open&per_page=100"):
        checks = ask(f"{REPO}/commits/{p['head']['sha']}/check-runs?per_page=100")["check_runs"]
        left = sum(c["status"] != "completed" for c in checks)
        if left:
            return f"PR {p['number']} has {left} checks to go"
    n = len(going(ask))
    return f"{n} runs are going already" if n >= MOST else ""


def main(argv):
    if len(argv) == 3 and argv[1] == "start":
        why = whyNot()
        if why:
            print(f"WAIT: {why}")
            return 1
        api("-X", "POST", f"{REPO}/actions/workflows/sim.yml/dispatches", "-f", f"ref={argv[2]}")
        print(f"started {argv[2]}")
        return 0
    if argv[1:] == ["clear"]:
        for r in going():
            api("-X", "POST", f"{REPO}/actions/runs/{r['id']}/cancel")
            print(f"cancelled, start it again after the PR's checks: {r['head_branch']}")
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
