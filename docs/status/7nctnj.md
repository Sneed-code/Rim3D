# 7nctnj: Build menu, roads crash, blueprint pieces (sneed's playtest, 2026-12-25)

Branch `claude/project-thread-7nctnj`, on `claude/project-thread-mks6fz-empire` (PR 730). No own PR: it goes in with the playtest pack.
Never compiled in Unreal.

**Roads crash, proven from the log** (`EXCEPTION_ACCESS_VIOLATION`, `URoadSubsystem::DrawToolContents`): picking the **Track** drew the
strip, which looked up the track's default pavement. A track has none, so it read outside the list of defs. Fixed there, and
`DefDatabase::get` now answers "nothing" with an empty def instead of reading wild memory. The `roads` smoke lays roads by command and never drew the
strip; smoke `hud` now holds every road kind with the menu open.

**Build menu** (`docs/design/build-menu.md`): height fixed at six rows of two buttons, longer lists scroll; roads and their tools in
Structure (and found by the search); benches, bins and other street things in Misc; pieces of the star port, robotics facility and workshop
only in Blueprints, by rule (`BuildPlanner::blueprintOnly`, checked by `tools/check_defs.py` and a unit test).

**Blueprints** (`docs/design/blueprints.md`): a pre-made one held over a damaged building locks onto it and plans only what is missing.
Names stand on two lines instead of being cut off; locked ones are grey.

**Icons**: 16 new (log wall, wall ladder, glass house wall, door, double door, concrete, paved tile, remove ceiling, five roads, crossing, repair,
remove road). Buildings without a painted icon keep the picture of their own model, now on a dark green sheet instead of black.

**Smokes for the PC:** `hud roads orders load`.

**Gate, by hand** (pr-lessons): 1 `ow_blueprint` pastes a saved row beside another, which must not lock on: only pre-made ones do. 2 the new phases
only open menus. 3 and 4 frames are counted "at least once", no times. 9 uecheck passes. 10 the icon stage's new sheet is a UPROPERTY. 18 smoke map: roads
and orders changes also run `hud`. Others don't apply.

**Look at on the PC:** the tile pictures (dark models on the green sheet), the menu's height at 1080p and at the interface sizes, the two-line names.

**Not done:** painted icons for the rest of the tiles that use model pictures (21 furniture, 14 ship, 8 security, 47 street things and a few more).
