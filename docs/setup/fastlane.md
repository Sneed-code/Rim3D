# The fast lane for number tweaks

sneed, 2026-12-18: changing a number (stamina cost, walk speed, a gun's damage) should reach the game in about five
minutes, not wait for a full PC build and smoke test. So a PR that **only changes numbers in existing data files** takes
a fast lane. Everything else takes the normal path, unchanged.

## What counts (`tools/fastlane.py` decides, by path only)

A PR is fast when:

- it modifies at least one existing file `data/defs/<Kind>/<file>.json` or `data/tuning.json`
  (not added, removed or renamed; not `SoundCues` or `Solids`, which feed art steps), and
- every other file it changes is a doc: anything under `docs/` (your status note) or `BACKLOG.md`.

One more file of any other kind (C++, `tools/`, `assets/`, `CLAUDE.md`, a new def file) and it is normal.
Check a PR: `python3 tools/fastlane.py --pr 691` (exit 0 fast, 1 normal, 2 could not tell = normal).

**For threads:** keep a number tweak in its own PR that touches only those files. Don't fold it into a code PR, and
don't put code in a tweak PR. A number that lives in C++ is not a tweak: move it into a rules file in a normal PR first.

## What happens

1. **CI** (`.github/workflows/sim.yml`): the `changes` job asks `fastlane.py`; for a fast PR the full Linux/Windows
   build is skipped and the `fast-lane` job runs instead: `check_defs.py`, then the sim built from main's compiler cache
   (no C++ changed, so it is cache hits and a link), then only the doctest files that name a changed def or rules file
   (`fastlane.py --tests`, always plus `DefsTests.cpp`), then one day of `simrun`. `ci-ok` goes green on that, in a few
   minutes. The full CI runs on main after the merge, as the safety net.
2. **PC PR test line** (`tools/prline/backlog.py`, run as `C:\Dev\Rim3D-backlog\backlog.py add N`): before its test, it runs
   `python C:\Dev\Rim3D\tools\fastlane.py --pr N`. Exit 0: no copy, no compile, no smokes; it waits for GitHub's
   checks (`ci-ok`), merges, and queues the game update, as for any passed PR. Any other exit: the normal test.
   Still one PR at a time in the one line; the fast lane only makes a fast PR's turn short.
3. **Game update** (`tools/update.py`): it records the commit of the last good compile
   (`game/Saved/ArtSteps/build.json`). When every file changed since then is data or docs, it pulls and skips the
   compile. Art steps still run only when their inputs changed (e.g. `Things` defs feed `solid-shapes`).
   `--build` compiles anyway. sneed restarts the game to load the new numbers.

If a fast PR breaks something the short check missed, main's full CI goes red and the next normal PR's PC test shows it;
fix it with a normal PR.
