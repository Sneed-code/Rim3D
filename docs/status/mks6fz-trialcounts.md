# A trial counts for its PR (line version 15), 2026-12-29

sneed: "i just need it to be at least two a day". A pack was tried on the PC and its PR then did all of it again.

- `tools/prline/backlog.py`: `add <pr> [smokes] --tried <copy>` goes on in the trial's copy. How: `docs/setup/pcqueue.md`, "A trial counts for its PR".
- Changes to `tools/smoke_passes.json`, `known_fixes.json`, `gate_*.py` and `simcheck/` no longer rerun every smoke: the game never reads them.
- A trial's copy isn't deleted after the merge, only `Rim3D-pr<N>` copies are.
- `"holdGameUpdate": true` in settings.json holds the game update back (sneed plays only when all packs are in); the last tested copy stays the art source.
- Tests: `tools/tests/test_prline.py`. Not proven on the PC yet: look for "goes on in the trial's copy" and "passes kept:" in the first PR's log (bodies).
