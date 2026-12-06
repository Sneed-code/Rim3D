# Orders: the architect menu, marks and fighting orders

> 2026-11-17: placement replaced by the bottom tab bar layout, see [ui-layout.md](ui-layout.md) "As built". The Build menu and the Work tab changed with it.

Code: `game/Source/Rim3D/OrdersSubsystem.*`, small hooks in `OverseerPawn.*`, `OverseerSubsystem.cpp`,
`SimPicking.*` (`PickGroundFromRay`) and `BuildingSubsystem.*` (`GetWholeMesh`, `GetPlacedTransform`).
Smoke test: `orders` (`tools/smoke.ps1 -Test orders`). Task U7. Unreal side only; the sim is untouched,
every order is an existing command ([bridge.md](bridge.md), [construction.md](construction.md),
[mining.md](mining.md), [fighters.md](fighters.md)).

## What it is

`UOrdersSubsystem` (one per game world) is the player's hand in the overseer view ([overseer.md](overseer.md)).
It holds a **tool**, turns clicks and drags on the ground into commands, draws the sim's marks, and sends
the draft, move and attack orders. It works only while the overseer view is the one in use; in direct mode
([protagonist.md](protagonist.md)) a tool in hand is put down.

Orders given while the game is **paused** make the sim step once, so a plan or mark shows at once
(commands are applied by the next step, and a paused game has none). Running games are not touched.

## The bar at the bottom

Buttons for **Orders**, **Zones** and one for each architect category the defs name
(`designationCategory`: Structure, Furniture, Production...). A category opens its row of tools:

| Category | Tools | What the drag does |
| --- | --- | --- |
| Orders | Mine, Chop trees, Harvest | `DesignateCommand` for the dragged rectangle (rock, trees and plants, plants that give something) |
| Orders | Deconstruct | `DeconstructCommand` for every finished building touching the rectangle |
| Orders | Cancel | `CancelDesignationsCommand` for the rectangle, and `CancelBuildCommand` for every plan, frame and deconstruct mark touching it |
| Zones | Stockpile | `CreateStockpileCommand`: a zone of the free cells in the rectangle |
| Zones | Remove zone | `RemoveZoneCellsCommand` |
| a building category | one button for each building def with a `designationCategory` and `stats.workToBuild` | see below |

**Clicks go to the tool before ImGui** (sneed's playtest, 2026-11-14): the ImGui plugin keeps every mouse press while it thinks it wants the mouse, and can stay stuck that way after a missed release, so with a tool in hand a press over the world is taken first unless an ImGui panel or open dropdown is under the cursor (`Orders.ClickFirst 0`: the old way). A click that hits no ground says *Click on the ground*; every press and release is logged (`LogOrders`). Smoke test `orders_world` covers it with real Slate events on the rainforest world start.

Click a tool to pick it, click it again, press Esc or right click to put it down. With a tool in hand the left
button does the tool's job instead of selecting. The bar also shows what the last order did ("Planned 6 x Wall").

**Building.** Picking a building shows a *Made of* list (the stuffs that fit, with how many the map holds; the
one with the most is chosen) and what it costs. Move the cursor: a **ghost** of the building follows it, snapped
to the cell grid, **green where it can be planned and red where it can't** (off the map, water, rock, a building or
another plan). R turns it (the same turn as `Rot4`: north, east, south, west). A click plans it; a 1 x 1 building
(wall, stool) can be **dragged along a line** (the longer way) to plan one on each cell, and the cells that are
blocked are skipped. A building of several cells is centred on the cursor's cell. The sim re-checks everything
(`PlaceBlueprintCommand`); the ghost's check is the same rule for the sim's walkable ground, buildings and plans.

The ghost is the same mesh the building will have, drawn with the see-through `M_BuildingGhost` material
([building-draw.md](building-draw.md)) in green or red (two dynamic instances of it). Without the generated
material there is no ghost, only the outline of the footprints.

## The marks

The sim's designations, stockpile cells and deconstruct marks are drawn from the snapshot, one instanced mesh
component for each kind (and each plant height), rebuilt only when a signature of the marks changes:

| Mark | Looks like |
| --- | --- |
| Mine | orange ring and post, on top of the rock block ([terrain.md](terrain.md)) |
| Cut (trees, plants) | green ring on the ground, a thin post and a plate above the plant's top, so a crown doesn't hide it |
| Harvest | the same in yellow |
| Deconstruct | red ring and plate on top of the building |
| Stockpile cell | blue see-through tile (a blue ring if the ghost material is missing) |

`Orders.Marks 0` hides them. While you drag, the rectangle is outlined in the tool's colour (lines on the ground
following the terrain). **Numbers while the drag is held** (sneed 2026-12-05, `DrawDragCounts`), white on a dark plate on
the ground, gone once the drag ends: a zone or any other rectangle tool (and a filled build such as floors) shows its
width on the middle of one side, its depth on the middle of the other and its cells (12 x 10 = 120) in the middle; a
room's walls show the same with the number of walls in the middle; a line of walls shows only how many. Marks, ghosts and outlines are all ordinary static meshes and debug lines: no custom
render passes, no dithering, no world-position offset, so DLSS stays possible
([terrain.md](terrain.md), [building-draw.md](building-draw.md)).

## Draft, move, attack

| Input | Does |
| --- | --- |
| R, no tool in hand, a colonist selected | `DraftCommand`: draft, or send back to work if drafted. (R with the Build tool turns the ghost instead.) The inspect panel has the same as a button |
| right click on ground, a drafted colonist selected | `MoveOrderCommand` to that cell (the colonist holds in the best cover within 2 m) |
| right click on a pawn of another side | `AttackOrderCommand` |
| Alarm button (top right) | drafts every colonist who isn't; when all are, the button says *Stand down* and sends all back |

Drafted colonists get a **red ring** at their feet, a yellow line to the cell they hold and a red line to the pawn
they shoot at.

**The alarm is a placeholder.** F6 brings defence plans (Defender, Shelter, Keep working roles) and a real
alarm command; until then the button drafts everyone. Swap it for F6's command then.

## Zone settings (sneed 2026-11-30)

"When I'm in build mode and I click a zone it's selected, the zone's settings pop up with icons": with the Build menu
open, a click on a zone (anything on it but people and animals) picks it; without the menu a **shift click** does.
**Since 2026-12-04 a plain click picks zones too, menu or not, and clicks on one spot go round what is there**
(`UOverseerSubsystem::SelectCycleAt`): people and animals, then other things (items, built buildings, plants), then the
zone, then plans and frames, then the tile, then back to the first. Clicking another spot starts again at the top; a
shift click still adds or takes off things (on bare ground it picks the zone). Zones are drawn nearly see-through (5% per
face of the thin tile, about 90% see-through) with a mild dim outline unless selected; the selected zone shows in full
colour (`ZoneFaintMaterial`, `DrawAllZoneOutlines`). The
zone's outline lights up on the ground (green growing, blue stockpile, tan animal zone) and its panel
(`OrdersZonePanel.cpp`) sits right on top of the Build menu, or above the bar with the menu closed. Esc, the panel's x or
picking anything else closes it.

- **Growing zone**: how many cells are sown and ready, then every crop as a picture of what it gives (its harvest's
  model), the zone's crop lit, crops research hasn't opened dimmed. Resting the cursor on a crop shows its details at the
  cursor: picture, what it gives, description, days to grow, yield, sowing skill, how much soil matters, temperatures,
  frost, research needed. A click sets the crop (`SetGrowingZoneCropCommand`) and the Grow tool's crop.
- **Stockpile**: priority (Low to Critical), a search box, Allow all / Clear all, and every item in groups (meals, raw
  food, medicine, drugs, textiles, materials, chunks, weapons, apparel, body parts, weapon parts, other), each group with
  a box for all of it and each item with its picture, box and a description on hover (`SetStockpileAllowedCommand`).
- **Animal zone**: pen or not, and whether the animals in it may breed.
- **Delete zone**, pressed twice, takes all its cells out.

## Not here yet

- Home area and other area tools.
- Dragging a rectangle of walls or floors (lines only), and selecting several colonists at once (the selection is one thing).
- Right-click menus for jobs on a thing (prioritise, take, haul to a zone): only the commands above.
- Work-type and stuff preferences per bill (bills themselves are in the U8 panels, [panels.md](panels.md)).
- The alarm roles of F6, which also decides what a colonist does when the alarm sounds.

## Smoke test `orders` (about 20 s)

Driven by calls and by screen positions, as the mouse does. Phases:

1. `orders_setup`: the menu offers all eight buildings and nothing else (steel is refused); a wall gets a stuff.
2. `orders_architect`: a line of six walls shows six green ghosts and sends six commands; a bed turned east
   has a two by one blueprint; a ghost on a plan is red and sends nothing; a door, a table and the stove
   (no stuff) are planned; ten blueprints stand and the sim refused nothing. A bed ghost hovers for the picture.
3. `orders_marks`: four rock cells are marked by a real press and release at their screen positions; a tree
   and a bush are chopped and harvested; a stockpile is dragged out; the overlay has one instance for each mark
   and each zone cell.
4. `orders_cancel`: a wall is marked for deconstruction (a red mark shows), then Cancel takes off the wall and
   door plans, the deconstruct mark and the mine marks, and leaves the marks outside the dragged rectangles.
3b. `orders_zones`: a growing zone is dragged out; with the Build menu open clicks on the stockpile pick it; with the
   menu closed clicks on one growing zone cell go round the zone and the tile, and a shift click picks the growing zone; the growing zone's panel stands on
   the Build menu's top for the picture; clearing the selection drops it.
5. `orders_fight`: R drafts a colonist; a right click on the ground holds it near that cell; a right click on a
   pawn that was put on another side is an attack order; the alarm drafts the rest and, pressed again, sends all
   back; R drafts once more for the picture.

Not covered (needs a person): the buttons themselves, the keyboard binding of R and Esc, how the ghost feels
under a moving mouse.

## Selection rings and double click (sneed 2026-12-05)

Selection rings are half as thick as before. A building marked to be taken down has no ring of its own: its selection ring
turns red while it is selected. Drafted pawns have no red ring. A double click on a thing in the overseer view selects
every thing of the same kind on screen: plans pick plans of that building (blueprints and frames), built ones built ones,
people and animals those of the same side.

## Drafted menu, Allow, Haul things and Prioritize (sneed 2026-12-06)

- **The drafted right-click menu stays open** until the player right clicks elsewhere, presses Esc, left clicks
  something else or the pawn is undrafted. It no longer closes on the click that opened it (ImGui sees Unreal's click a
  frame late, so the menu only "arms" once both mouse buttons have been seen up). A target that walks off keeps its line.
- **Allow** (`ThingMarkCommand` Forbid, sim `Forbidden`): items and bodies that can be hauled show an Allow tile (hand
  icon, `assets/ui/icons/order_allow.png`, from game-icons.net "hand" by Lorc, CC BY 3.0) when selected. Everything is
  allowed by default. A forbidden thing gets a small red X over it, drawn in the overseer view only, and colonists
  leave it alone (work givers skip it through `avoiding()`; other factions ignore the mark). Kept in saves.
- **Haul things** (`ThingMarkCommand` Haul, sim `HaulMarked`): chunks (stone, slag: `designateHaulable` on ChunkBase)
  are left where they lie, as in RimWorld, until marked. A marked chunk has a blue ring (overseer view only) and goes
  to a stockpile that takes it, then the mark goes. Chunks can't be forbidden. Carried one at a time, in the hands.
- **Prioritize** with undrafted colonists selected: a right click lists one "Prioritize <task> <thing>" line per job
  there (`JobSystem::workHereOptions`: blueprints, plans, repairs, sowing, hauling, ...), and picking one sends
  `PrioritizeWorkCommand` with that task. With one line only it still shows the menu.
- A build drag that is all red now says why ("Can't: ...") where the plan count was.
