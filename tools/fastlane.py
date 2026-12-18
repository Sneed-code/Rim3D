#!/usr/bin/env python3
"""The fast lane for number tweaks (sneed 2026-12-18, docs/setup/fastlane.md).

A PR that only changes numbers in existing data files skips the PC build and smoke test: a short CI job checks the
defs and runs the sim tests that name what changed, the PR merges on that, and the game update just pulls (no compile).
The full CI still runs on main after the merge. Everything else takes the normal path.

What counts as a fast PR is decided here, by path only, and nowhere else (CI, the PC's PR test line and update.py all
ask this file):
  - at least one existing def file under data/defs/<Kind>/ or data/tuning.json is modified (not added, removed or
    renamed), and the kind is not SoundCues (downloads sounds) or Solids (measured model shapes);
  - every other changed file is a doc: anything under docs/, or BACKLOG.md.

  python tools/fastlane.py --pr 691              fast or normal for a GitHub PR (exit 0 fast, 1 normal, 2 could not tell)
  python tools/fastlane.py --git BASE HEAD       the same for two git commits
  git diff --name-status A B | python tools/fastlane.py --files -    the same for a file list (status TAB path)
  python tools/fastlane.py --tests BASE HEAD     the doctest --source-file filter for the tests that name what changed
"""

import fnmatch
import json
import os
import re
import subprocess
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REPO = "sneed-code/rim3d"
TESTS_DIR = ROOT / "game" / "Plugins" / "ColonySim" / "Tests"

# Data files a fast PR may modify (isFastData): data/defs/<Kind>/<file>.json and data/tuning.json. The sim reads them
# when the game starts (no compile).
# Def kinds that feed an art step with more than numbers in them (tools/art_steps.json): normal path.
SLOW_KINDS = {"SoundCues", "Solids"}
# Files that may ride along in a fast PR (the thread's status note, BACKLOG.md).
FAST_DOCS = ["docs/*", "BACKLOG.md"]
# Tests that always run in the fast lane: def loading, tuning multipliers, check_defs' rules.
ALWAYS_TESTS = ["DefsTests.cpp"]

# Files that never go into the Unreal build (update.py skips the compile when only these changed since the last build).
NO_COMPILE = ["data/*", "docs/*", "*.md"]

# git --name-status letters and GitHub's pull file statuses, as one word.
STATUS = {"M": "modified", "A": "added", "D": "removed", "R": "renamed", "C": "copied", "T": "changed"}


def fastlaneMatch(path, patterns):
    return any(fnmatch.fnmatchcase(path, p) for p in patterns)


def isFastData(path):
    """An existing-number file: data/tuning.json or data/defs/<Kind>/<file>.json, the kind not in SLOW_KINDS."""
    kind = fastlaneDataKind(path)
    return kind is not None and path.endswith(".json") and kind not in SLOW_KINDS


def fastlaneDataKind(path):
    """The def kind of a data/defs file ('Tuning' for data/tuning.json), or None."""
    if path == "data/tuning.json":
        return "Tuning"
    parts = path.split("/")
    return parts[2] if len(parts) == 4 and parts[:2] == ["data", "defs"] else None


def classify(changes):
    """changes: [(status, path)], status as in STATUS. Returns ("fast" | "normal", [reasons])."""
    reasons, data = [], 0
    if not changes:
        return "normal", ["no changed files"]
    for status, path in changes:
        if isFastData(path):
            if status != "modified":
                reasons.append(f"{path}: {status} (only changes to existing data files are fast)")
            else:
                data += 1
        elif fastlaneMatch(path, FAST_DOCS):
            continue
        else:
            reasons.append(f"{path}: not a number file or a doc")
    if not data and not reasons:
        reasons.append("no data file changed (docs only)")
    return ("normal", reasons) if reasons else ("fast", [f"{data} data file(s) changed, nothing else but docs"])


def compileNeeded(paths):
    """True when one of the paths can change what the Unreal build compiles."""
    return any(not fastlaneMatch(p, NO_COMPILE) for p in paths)


def fastlaneGit(*args, cwd=ROOT):
    r = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    return r.stdout if r.returncode == 0 else None


def parseNameStatus(text):
    """`git diff --name-status` lines (or 'status<TAB>path' lines with GitHub's words) -> [(status, path)].
    A rename counts as its new path, status renamed."""
    out = []
    for line in text.splitlines():
        bits = line.rstrip("\r").split("\t")
        if len(bits) < 2 or not bits[0]:
            continue
        status = STATUS.get(bits[0][0], bits[0]) if bits[0][0].isupper() and len(bits[0]) <= 4 else bits[0]
        out.append((status, bits[-1]))
    return out


def gitChanges(base, head, cwd=ROOT):
    text = fastlaneGit("diff", "--name-status", "-M", base, head, cwd=cwd)
    return None if text is None else parseNameStatus(text)


def prChanges(pr, repo=REPO):
    """The PR's changed files from GitHub (token from GH_TOKEN/GITHUB_TOKEN if set; the repo is public)."""
    out, page = [], 1
    token = os.environ.get("GH_TOKEN") or os.environ.get("GITHUB_TOKEN")
    while True:
        req = urllib.request.Request(f"https://api.github.com/repos/{repo}/pulls/{pr}/files?per_page=100&page={page}",
                                     headers={"Accept": "application/vnd.github+json", "User-Agent": "rim3d-fastlane"})
        if token:
            req.add_header("Authorization", f"Bearer {token}")
        with urllib.request.urlopen(req, timeout=30) as r:
            items = json.load(r)
        out += [(i["status"], i["filename"]) for i in items]
        if len(items) < 100:
            return out
        page += 1


# --- which tests to run -------------------------------------------------------------------------------------------

def fastlaneLoad(text):
    try:
        return json.loads(text) if text is not None else None
    except ValueError:
        return None


def changedNames(path, old, new):
    """Search words for what changed in one data file: the defNames whose entries differ (def files) or the tuned
    def names and kinds (tuning.json), plus the file's own name."""
    names = {Path(path).stem}
    if path == "data/tuning.json":
        olds, news = (old or {}).get("defs", {}), (new or {}).get("defs", {})
        for key in set(olds) | set(news):
            if olds.get(key) != news.get(key):
                names.update(k for k in key.split("/") if k)
        return names
    byName = lambda doc: {d.get("defName"): d for d in doc if isinstance(d, dict)} if isinstance(doc, list) else {}
    o, n = byName(old), byName(new)
    names.update(k for k in set(o) | set(n) if k and o.get(k) != n.get(k))
    return names


def testFiles(words, tests_dir=TESTS_DIR):
    """Test sources that name one of the words (as a whole word), plus ALWAYS_TESTS."""
    pat = re.compile(r"\b(" + "|".join(sorted(map(re.escape, words))) + r")\b") if words else None
    hits = set(ALWAYS_TESTS)
    for f in sorted(tests_dir.glob("*.cpp")):
        if pat and pat.search(f.read_text(encoding="utf-8", errors="replace")):
            hits.add(f.name)
    return sorted(hits)


def relevantTests(base, head, cwd=ROOT):
    words = set()
    for status, path in gitChanges(base, head, cwd) or []:
        if isFastData(path):
            old = fastlaneLoad(fastlaneGit("show", f"{base}:{path}", cwd=cwd))
            new = fastlaneLoad(fastlaneGit("show", f"{head}:{path}", cwd=cwd))
            words |= changedNames(path, old, new)
    return testFiles(words, Path(cwd) / TESTS_DIR.relative_to(ROOT))


def main(argv=None):
    args = list(sys.argv[1:] if argv is None else argv)
    try:
        if args[:1] == ["--tests"] and len(args) == 3:
            files = relevantTests(args[1], args[2])
            print("--source-file=" + ",".join("*" + f for f in files))
            return 0
        if args[:1] == ["--pr"] and len(args) == 2:
            changes = prChanges(args[1])
        elif args[:1] == ["--git"] and len(args) == 3:
            changes = gitChanges(args[1], args[2])
        elif args[:1] == ["--files"] and len(args) == 2:
            changes = parseNameStatus(sys.stdin.read() if args[1] == "-" else Path(args[1]).read_text(encoding="utf-8"))
        else:
            print(__doc__)
            return 2
    except (OSError, ValueError) as e:  # network, GitHub or file trouble: say so, and let the caller take the normal path
        print(f"normal (could not read the changed files: {e})")
        return 2
    if changes is None:
        print("normal (git could not compare those commits)")
        return 2
    lane, reasons = classify(changes)
    print(lane)
    for r in reasons:
        print("  " + r)
    return 0 if lane == "fast" else 1


if __name__ == "__main__":
    sys.exit(main())
