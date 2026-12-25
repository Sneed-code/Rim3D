# Job titles beside names (2026-12-24)

sneed 2026-12-24: each person's name has their job beside it (farmer, builder, miner, hauler...), from the work they do most lately;
priorities and skill decide while they have done little, and it changes slowly. Sim: `JobTitles.h`, `WorkRecord` on each person, save
section `jobTitles` (old saves load with none and get one within a minute). Data: `title` on the WorkTypes, `Rules/JobTitleRules.json`.
Unreal: `JobTitleText.h`, used by the colonist box, faces' hover text, Work, Schedule, Assign, Colony, Medical and info windows.
Detail: `docs/design/job-titles.md`. On top of `mks6fz-sky`. **Not compiled in Unreal yet**; PC smokes: hud panels.
**A new WorkTypes def needs a `title`** (or `alwaysStartActive`), or a unit test fails.
