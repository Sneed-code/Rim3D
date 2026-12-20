# PR test line compiles while GitHub's checks run (2026-12-19)

sneed (2026-12-19): the PC sat idle while the PR test line waited for GitHub's checks. `tools/prline/backlog.py` (version 7) now
compiles and tests at once. **The merge rule is unchanged: only with a passed PC test and green GitHub checks.** A GitHub check
that fails ends the PC test like a failed smoke (looked at before the compile, after it and before each smoke) and is
commented on the PR. Number-tweak PRs (fast lane) have no PC part and still wait for GitHub. Details: `docs/setup/pcqueue.md`.

**Smoke map (2026-12-19):** gun files (and the nightly set) now run `gunrange -GunRangeScript`. Plain `gunrange` is a 4-hour scene to
play that checks nothing, so it always ran out of time in a PR test. The same goes for `creator`, `showcase` and `duel` without options:
never ask for them in a PR test.

**Light PR merges (2026-12-19):** the PC queue's light PR sweep no longer starts a game update while the PR test line has PRs. It leaves
`update.due`, so the line runs one update when it is empty (PC queue runner version 22).

**Codex art memory (2026-12-19):** the `GunArt` commandlet now frees finished models every 20 models. A full `codex-art` run kept all 700 in
memory (22.5 GB in a PR test) and starved the PC. The two master materials are held on purpose; every model is saved before it is freed.
Changing this file re-runs `codex-art` and `power-art` once.
