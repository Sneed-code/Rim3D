# PR test line compiles while GitHub's checks run (2026-12-19)

sneed (2026-12-19): the PC sat idle while the PR test line waited for GitHub's checks. `tools/prline/backlog.py` (version 7) now
compiles and tests at once. **The merge rule is unchanged: only with a passed PC test and green GitHub checks.** A GitHub check
that fails ends the PC test like a failed smoke (looked at before the compile, after it and before each smoke) and is
commented on the PR. Number-tweak PRs (fast lane) have no PC part and still wait for GitHub. Details: `docs/setup/pcqueue.md`.
