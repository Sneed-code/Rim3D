# Building the 18 preset buildings with Astra (thread hko25u, 2026-12-15)

sneed asked for all 18 Frontier Tropical preset buildings (spec: PR #654, `docs/design/preset-buildings.md`) built by
Astra 6.3 medium as Pre-made blueprints, all parts destructible with their own HP, sounds, repairs.

- Astra batches run through pcqueue's side lane, one job each (`tools/presets/run_ft.ps1`), in order FT_Shell, FT_Sounds,
  FT_Base, FT_Props_Living, FT_Props_Care, FT_Props_Work, FT_Props_Social, FT_Assembly. Each pushes a line below when done.
- `run_ft.ps1` now prints a heartbeat every 5 min (pcqueue v3 watchdog) and its suggested timeout is 360 (the side cap).

## PC notes
- PC 2026-12-15 19:20 QLD: the 8 jobs are queued (ids 20261215-1919xx-hko25u-ft_*), but the PC's installed runner is
  still v2 (no lanes), so they run one at a time behind the build queue, from 9am.

## Code in this PR (docs/design/storage-buildings.md)
- Storage buildings: `building.storeShows {slots, stores}` (the kit) or RimWorld's `storageStacksPerCell` (shelf) store
  items on their cells; groups in `Rules/StorageRules.json`; Preferred priority; hauling, gear pick-up and haul marks
  count them as storage. `Def::parents()` lets groups match by parent def.
- Snapshot `storeOn`/`storeSlot`; Unreal draws each stored stack at the model's Slot socket, scaled to fit.
- Bunk beds: `building.bunk`, snapshot `bunkTier`, Unreal `visual.sleepHeights`. make_preset.py writes both.
- Tests: `Tests/StorageBuildingTests.cpp`. All 42 ctest targets pass locally.

## Still to do in this thread
- When the Astra batches land: copy pieces.json files, install GLBs, `make_preset.py`, measure Solids, blueprints.
- Plinth and zones in blueprints (needs blueprint format 2 from #646), corrugated roof drawing (needs FT_R_* pieces).
