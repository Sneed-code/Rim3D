# Stop PR batches failing on build errors (2026-12-17)

sneed (2026-12-17): about 1 in 3 game PRs failed their first PC build, so nearly every batch of 4 failed and split
into solo runs. He wants certainty, not dice rolls. What last night's failures really were: **4 of the 6 "PR" build
failures were main's own fault**: `SmokeTestBuildings.cpp` used `Sim->things()` without including
`ColonySim/Things.h` and only compiled because its unity blob happened to include it; any PR that added a `.cpp`
reshuffled the blobs and "failed". The rest: shadowed names (C4456, C4458 on an Unreal base member `Role`), sim types
used without their header, one syntax slip, one missing Unreal include.

What changed (scripts and one include, no sim or game behaviour):
- `tools/uecheck.py` (new, CI step in the `data` job, tests `tools/tests/test_uecheck.py`): reads `game/Source` with a
  C++ parser and reports, in MSVC's words, C4456/C4458/C4459 shadowing (members of Unreal base classes from
  `tools/uecheck_ue_members.json`, made from the engine headers with `--make-ue-members`), sim types used without their
  header (also `x.things().` style accessors), file-local names clashing across a module's files (unity), unbalanced
  braces. Zero findings on main after the include fix; on last night's failed commits it reports 5 of the 7 distinct
  errors. **Run it before pushing any `game/Source` change** (CLAUDE.md).
- PC queue runner v14 (`tools/pcqueue`, docs/setup/pcqueue.md "PR tests"): **compile gate** before a batch (each PR
  merged alone on main, its changed files compiled alone with UBT `-SingleFile`; a failing PR fails for good and never
  joins the batch; errors only in main's files are checked on main and don't blame the PR); a batch that still fails
  to compile blames PRs by the files in the build log (guilty run alone, others re-batch); build-rule PRs and branches
  with a smoke failure in the last 48 h run alone.
- `SmokeTestBuildings.cpp` includes `ColonySim/Things.h`.

**Not caught in the cloud yet**: Unreal types used without their Unreal include, and plain undeclared names; the PC
gate catches those before a batch.

**Follow-up (runner v15, same day, sneed):** batches capped at 4 (`batchCap`, also over an older settings.json asking
for 8); any PR test failure of a branch in the last 48 h (not only smokes) makes its next test run alone; passing
`tools/uecheck.py` is a must before a game PR (CLAUDE.md, docs/setup/pcqueue.md); CI's `data` job runs it and red CI
never reaches the PC.
