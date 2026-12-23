# Allowed areas

Code: `ColonySim/Areas.h`, `Private/Areas.cpp`. Tests: `Tests/AreasTests.cpp`. Save section `areas` 2 (1 had no work square: 0, the whole map).

As in RimWorld, an **area** is a named set of cells (any level), and a pawn can be **limited** to one. A limited pawn:

- takes no work whose target is outside its area (checked in `JobSystem::thinkWorkPass` for every work type);
- hauls only to a cell inside its area (`makeHaulJob`).

A pawn with no area, which is every pawn until a command says otherwise, is not limited.

| Command | Does | Fails when |
| --- | --- | --- |
| `CreateArea{name}` | a new empty area; a blank name becomes "Area <id>"; ids count 1, 2, 3 and are never reused | never |
| `PaintArea{area, rect, add}` | adds the rectangle's cells or takes them off | no such area, or no cell changed |
| `DeleteArea{area}` | deletes it; pawns limited to it are free again | no such area |
| `AssignArea{pawn, area}` | limits the pawn; area 0 frees it | no such area or pawn |

The snapshot has `areas` (`AreaView`: id, name, cells from `areaCells`) and `ThingView::area` for each pawn.

## Home (sneed 2026-12-07 "base work 2")

`kHomeArea` (0xFFFFFFFF) is the colony's **Home**: every cell within `Rules/AreaRules` `homeRadius` (10, ours) of a
building we own (any not marked Unowned) or of a growing zone, on any level. It updates itself: `Sim::refreshHomeRange`
re-stamps it every game minute (and at once after an assign or a load) while any pawn is limited to Home, and nobody pays
for it otherwise. It is derived, so it is not saved and not hashed. Before the colony has anything, Home allows anywhere.
A pawn limited to an area also strolls (recreation) only inside it. Unreal: the area chip on a selected colonist's
inspect pane is clickable (Unrestricted, Home, each painted area), and the Assign tab's combo lists Home too.

## The work square (sneed 2026-12-23)

Pawns on foot take work only inside a square round the map's middle: `Rules/AreaRules` `workHalfM` each way (250, so 500 x 500 m),
from `workHalfLeastM` (250) up to the whole map. The player resizes it on the Manage areas window (`SetWorkSquare{half}`); the overseer view shows
its edge as a dashed line. Maps too small for it (under about 530 m) and visited maps have none (`workHalf() == 0`).

- It limits what pawns pick by themselves: work, hauling, recreation. A direct order, drafting and raids ignore it.
- A pawn limited to an area the player painted goes by that area instead, so one pawn can work a far mine. Home counts with the square.
- Vehicles and rail are to widen it later (BACKLOG): `Areas::allowsWork(pawn, cell)` is the one place to ask.

## Not done (BACKLOG)

- A limited pawn that is outside its area is not walked back in, and idle wandering is not limited to it
  (RimWorld does both). Eating and sleeping ignore areas on purpose, as in RimWorld.
- Animal zones (`husbandry.md`) and the fire "home area" (`fire.md`) stay separate.
- No Unreal UI yet (an Areas tab and a paint tool are a U task).

## Parity audit (task "Check work priorities, schedules and zones")

Checked against RimWorld and found the same: work priorities 0 (off) and 1 to 4 with 1 first, work types in Work tab order,
emergency work types asked first; schedules of Anything, Work, Joy and Sleep per hour (Sleep only when tired enough,
Joy plays, Anything and Work do work); stockpile priorities Low to Critical, items hauled only to a higher priority than where they lie,
a per-def filter; bills "do X times", "do until you have X", "forever", skill range, ingredient radius, ingredient filter,
"store in this stockpile", pause and restart thresholds, reordering.
One deliberate difference stays: within one priority the nearest job wins whatever its work type, not the Work tab order
(game design doc, `jobs.md`).
Gaps left in BACKLOG: stockpile filters by quality and hit points, and "Drop on floor" versus "Best stockpile" for bill products.
