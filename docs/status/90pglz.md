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

**The compile check (12-26):** `tools/simcheck/simcheck.py` compiles the game's Unreal side against the real sim headers, with stand-ins for Unreal
(docs/setup/simcheck.md). Main: nothing. Playtest pack: two lines that would have stopped the PC build and a missing include, all fixed here.

**The gate (12-26):** sneed: "you have rules and keep forgetting them". Every pre-flight rule is now in one table, `tools/gate_rules.py`: 28 were held by a
check already, 14 got one (main merged in, full online run green on this code, functions without a body, art steps nothing starts, panels no test draws,
and so on), 15 can't be judged by a script and need a written answer with proof in `docs/gate/<pack>.json`. `tools/pack_gate.py` ends with it and one
FAIL keeps the pack out. How: `docs/setup/pack-gate.md`.
GitHub starts it by itself: job `gate` in `sim.yml`, for every PR that changes the game. It comes to main with the playtest pack, so nothing on main
changes while another PR is on test, and the playtest PR is the first one it holds back.
