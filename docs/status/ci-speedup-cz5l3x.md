# CI speedup (branch project-thread-cz5l3x)

`.github/workflows/sim.yml` now:
- cancels older runs per branch (already did) and skips docs/art-only PRs (already did);
- `changes` job: a PR that touches none of `game/Plugins/`, `data/`, `.github/`, `CMakeLists.txt` skips the C++ builds, tests and replay compare (data checks still run);
- ccache (Linux) and sccache (Windows, now built with Ninja so the cache can wrap cl) reuse compiled files between runs;
- the Linux and Windows build-and-test jobs are a matrix of 5: `unit-1..4` (the doctest unit tests split by source file, `tools/ci_shard.py`, which fails if the shards ever miss a test) and `rest` (all other ctest tests, replay and save files);
- `ci-ok` is one summary check: green when everything that had to run passed, skipped counts as fine.

Check names changed: `build-and-test (unit-1)` etc. The PC queue's CI gate reads all check runs, so it needs no change.
