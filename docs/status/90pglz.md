# PR test line version 11: a retest runs only what the fix can show in (2026-12-25)

sneed asked why merges keep failing. `tools/prline/backlog.py` now keeps passes across a fix, writes each pass down at once, tells the first
fail while the test goes on, always runs a round to its end, says "every time" or "sometimes" for each fail, and wants 3 passes in a row
from a smoke that failed only sometimes. No check got looser. How and why: `docs/setup/pcqueue.md` ("A round never costs more than it
must"). Replayed on PR 730's own fixes: 18 min of smokes instead of 101 for the deer fix; everything again for the two fixes that touched
art tools or the sim bridge. **The PC installs it by itself between two PRs. It also carries version 10's look at wrong smoke names, from
PR 730.** Not run on the PC yet: the first retest of 730 is its first use.
