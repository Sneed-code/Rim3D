# Save fixes from the soak runs (branch save-fixes-kegtlq)

2026-12-22. Saves that could not be loaded again, found by simulating long colony lives.

- A colonist who left for good (or was destroyed any other way) left behind what it wore, held or had in its bag, still
  marked as its own. The save was refused. `Things::destroy` now takes those things along, and a leaver takes its bag.
- A town visited by a colonist kept that colonist's filth and beauty need after it went home. The save was refused.
  Both are now left out of saves.
- A job or a cast about a thing destroyed in that very second made the save refuse to load. It loads now.
- Games already saved with any of these problems open again; the leftovers are dropped on loading.

Tests: `SaveTests`, `OtherMapTests` (its REQUIRE macro ended tests silently, which hid the town bug), `MentalBreakTests`.
The rest of the soak fixes stay on branch `project-thread-kegtlq` (`docs/status/kegtlq.md` there).
