# PR test line version 11: a retest runs only what the fix can show in (2026-12-25)

sneed asked why merges keep failing. `tools/prline/backlog.py` now keeps passes across a fix, writes each pass down at once, tells the first
fail while the test goes on, always runs a round to its end, says "every time" or "sometimes" for each fail, and wants 3 passes in a row
from a smoke that failed only sometimes. No check got looser. How and why: `docs/setup/pcqueue.md` ("A round never costs more than it
must"). Replayed on PR 730's own fixes: 18 min of smokes instead of 101 for the deer fix; everything again for the two fixes that touched
art tools or the sim bridge. **The PC installs it by itself between two PRs. It also carries version 10's look at wrong smoke names, from
PR 730.**

**Version 12 (12-26):** 730's retest under version 11 kept neither copy nor passes, because the line merged main into the old commit before the fix,
and both had changed `backlog.py`. The fix had that clash solved already. Now the fix is merged first, main after it, and the log says why a
copy can't be kept.
An art step that failed is now tried again in the next test: `update.py` passes over a step that failed on the same inputs and still ends well, so a
fix that only changed the steps' order (730, 12-26) would have been tested without that art. In a kept copy a step that
now comes after more steps than before is made again too. A failed art step is told at once, not after all
the others. No pass is kept from a test with a failed art step: nothing records which art a smoke looks at, and a missing broken-building model is
replaced by plain cubes without a word.

**Version 13 (12-27):** a push to a PR while the PC tests it is refused by git itself, in every clone that ran `python3 tools/push_guard.py install`
once. The line tells GitHub when a test starts and ends (status `pc-test`), and opens the branch at once when an art step fails, since that fix
shouldn't wait. A fast lane PR is never shut. After 12 hours without a verdict the block opens by itself. `tools/online_run.py` starts the packs'
online runs only when no open PR waits for its checks. What the block can't catch: `docs/setup/pcqueue.md` ("No push while the PC tests").
