# uecheck: names only another function declares (branch claude/uecheck-undeclared-1797911561)

- New uecheck rule C2065: a name a function or lambda uses that no enclosing scope declares, but another function or
  lambda of the same file declares as a local. It is what broke PR 667's PC compile (a merge moved `Asset` and `Mesh`
  into `OnFrame` while `Verify` still used them); the rule flags both on that old file.
- Quiet on main and on PRs 640 647 652 716 665 648 644 638 650 and 667 (each branch, and merged with main where the
  merge is clean: all but 665 648 644).
- Tools only (no game code). Test: tools/tests/test_uecheck.py.
