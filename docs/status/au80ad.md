# A few children in Thalassa (2026-12-24)

Branch `claude/project-thread-au80ad`, on top of `mks6fz-more`. No PR until the coordinator says so. **Never compiled or seen in Unreal.**

- At most four children at once in the big city, by day: they walk beside a grown-up, play hopscotch, sit by their door, go home for the
  night and run indoors when anything happens. Rules and how it works: `docs/design/town-children.md`.
- A child is not a pawn and has no Entity, so no system that acts on pawns can reach one. Every pawn is 18 or older by a floor in code
  (`kAdultAge`), whatever a data file or a save says. The models have no body under their clothes.
- New: `TownChildren` (sim), `CityGround::doors`, `Snapshot::children`, `UTownChildrenSubsystem`, `ChildArtCommandlet`, art step
  `child-art`, smoke phase `devtravel_children`, `tools/children/`.

**On the PC, before its test:** copy the four `Child_*.glb` from project files `mks6fz-children/` (the same, joined to one mesh each by `tools/children/join_parts.py`; Unreal made three of the old ones) to `assets/raw/children/`.

**Look at in the game:** that they face the way they walk, that the feet don't slide, and that the hair's edges are clean.

**Checked in the cloud (2026-12-24):** all 3,245 unit tests, the long runs and replays, `check_defs.py`, `uecheck.py`, and `check_surfaces.py` on the four
models (none plain). A child is 110,000 to 145,000 triangles with its hair and has no cheaper far version; with four at most that is fine.
