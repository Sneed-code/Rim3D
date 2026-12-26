# Build menu and placing plans

Code: `ColonySim/BuildPlanner.h`, `Private/BuildPlanner.cpp`; `Construction::whyNotBlueprint`,
`whyNotFloorPlan` and `removeFloor`; the `RemoveFloor` designation, job and work giver. Defs:
`ConstructionRules` (`architectCategories`, `architectLabels`, `removeFloorWork`), the wall's
`building.dragShape`, `RemoveFloor` in the Construction work type's tasks. Tests:
`Tests/BuildPlannerTests.cpp`. Not a plan task (sneed, 2026-11-14: "I can't build anything yet").

The overseer's architect menu ([orders.md](orders.md)) and, later, placing things by hand in first
person ([handson.md](handson.md)) ask one piece of plain C++ what can be built and what a drag would
plan, so both views place things the same way and the cloud can test it. `BuildPlanner` only reads
the sim; what it plans goes in as ordinary `PlaceBlueprintCommand`s, which the sim checks again.

## The menu

`BuildPlanner::menu()` gives the categories in RimWorld's order from `ConstructionRules`
`architectCategories` (Structure, Production, Furniture, Power, Security, Misc, Floors, Joy, Ship,
Temperature), labelled by `architectLabels` (Joy says
*Recreation*), empty categories left out. Each entry is a Things building with a
`designationCategory` and `stats.workToBuild`, or a Terrain floor on the Floors menu that costs
something (smoothed stone is made by smoothing rock, so it isn't on it). An entry has its label,
footprint, whether it is made of a stuff, and **`locked`**: the research it still needs, in plain
words, so the menu can show it greyed out instead of hiding it.

**Six rows, always** (sneed 2026-12-25): the panel is as high as the search box and six rows of two category buttons
(Orders, Zone and ten categories), whatever is open; longer lists scroll inside. Don't add an eleventh category: put new
things in one there is (streets' furniture is in Misc, roads and their tools at the end of Structure).

**Pieces of pre-made buildings are only in Blueprints** (sneed 2026-12-25): a def whose `designationCategory` is not in
`architectCategories` (`BuildPlanner::blueprintOnly`: Workshop, StarPort, Robotics, the next kit's own name) never shows in the
menu or its search. "Build copy" on one that stands works, and placing the blueprint again over a damaged building brings back
what is missing ([blueprints.md](blueprints.md)). `tools/check_defs.py` fails when a kit's piece is on the menu, when a hidden
piece is in no blueprint, and when there are more than ten categories.

`stuffChoices(def)` lists the stuffs that fit with how many lie on the map (spawned stacks), the most
first; `bestStuff` is the first. `onMap(item)` counts one item.

## Dragging

Every entry has a drag shape (the player may pick another):

| Shape | Plans | Default for |
| --- | --- | --- |
| `Single` | one, where the drag ends | buildings bigger than one cell |
| `Line` | a row along the longer side of the drag | one-cell buildings |
| `Outline` | the edge of the dragged rectangle | the wall (`building.dragShape`: a room in one drag) |
| `Filled` | every cell of the rectangle | floors |

`dragCells(from, to, shape, stepX, stepY)` gives the origins; a footprint bigger than a cell steps by
its own size (as placed, after turning), so beds dragged out never overlap, and one dragged the
negative way grows back over the cursor. `preview(def, stuff, from, to, rot, shape)` checks every spot
with the sim's own rule (`whyNotBlueprint` / `whyNotFloorPlan`: map edge, water, rock, a building, a
plan, a floor already laid), refuses the whole order for an unknown def, a stuff that doesn't fit or
missing research, and adds up the cost of the spots that can be planned against what the map holds
(`affordable()`; colonists wait for more, as in RimWorld). `commands(preview, ...)` hands back one
`PlaceBlueprintCommand` per plannable spot.

Everything snaps to the 1 m grid: the sim decides walking, seats, rooms and cover by cell (sneed
agreed, 2026-11-14). A finer grid for small decor and a cosmetic nudge are in `BACKLOG.md`.

**Diagonal walls** (sneed 2026-11-30: "true diagonal, not jagged"): the shape `Diagonal` plans one cell per step along the
drag's diagonal (`max(countX, countY)` cells). The Structure tab has a **Diagonal wall** tile after Wall: the wall with that
shape. They are plain walls in the sim (paths never cut corners, so a diagonal wall still seals a room); Unreal draws them as
one smooth slanted wall ([building-draw.md](building-draw.md) "Diagonal walls").

**Floors on Structure** (sneed 2026-11-30): `ConstructionRules` `floorsAlsoIn` ("Structure") puts every floor of the Floors
menu at the end of that category too. **Icons**: a build tile shows the painted icon `build_<defname>` from
`assets/ui/icons` when there is one (`build_wall_diagonal` for the diagonal tile), else its old drawing.
Road tiles use `road_<kind>`, `road_crossing`, `road_repair`, `road_remove`. New ones are made by
`tools/ui/render_build_icons.py` (Blender, small models with scanned textures), then `tools/ui/finish_build_icons.py`. A
building without a painted icon shows a picture of its own model on a dark green sheet.

## Tools: windows

A Things def of category `BuildTool` (`buildTool`: `AddWindow`, `RemoveWindow`) is on the menu with `tool` set: one cell,
no stuff, no cost. Its preview asks the windows whether each cell can take the order, and its `PlaceBlueprintCommand` marks the
cell for a builder instead of planning a building ([windows.md](windows.md)).

## Removing a floor

`DesignateCommand{area, RemoveFloor}` marks every cell of the area with a floor (none: refused).
Construction workers (`RemoveFloor` task, after Deconstruct) walk beside the cell and work
`removeFloorWork` game seconds (RimWorld's 200 ticks, x 1.44) at construction speed times
`buildWorkPerSecond`; then the floor is gone and `deconstructRefundFactor` of the floor's fixed
`costs`, rounded at random, lies beside the cell (`Construction::removeFloor`). A floor of a stuff
(stone tiles, carpet) gives none of the stuff back: the floor layer doesn't keep what it was made of.
`CancelDesignations` takes the mark off and stops the work. The designation kind and job type are
new at the end of their lists: saves keep their numbers, no save section changes.

## Keys and counts over walls (sneed 2026-12-10)

- **Over a wall**: holding a door (or anything not a wall) over a wall, built, framed or planned, shows two numbers on the
  ground along the wall: how many cells it is from the corner (a wall cell with a wall off to the side) or the line's end,
  each way (`UOrdersSubsystem::DrawWallCounts`).
- **Esc** puts down the tool, closes the Build menu and any bar window and lets go of the picked zone in one press (the
  next press clears the selection, the one after opens the game menu). Read ahead of ImGui (`FOrdersClickProcessor`), so
  it works while a list is open; never while typing in a text box.
- **Delete** deletes the picked zone, or cancels the selected plans (blueprints and frames).
- **Ctrl+Z** puts back the last deleted zone (`RestoreZoneCommand`: its cells, a stockpile's priority and the things it
  did not allow, a field's crop) or the plans the last Delete or Cancel drag took away (`PlaceBlueprintCommand`s), up to
  20 steps.
- The crop and material lists show a small picture, as high as the text, before each name.

## Not yet

- Unreal: the bar reading `menu()`, greyed locked entries with their research, the shape key, the
  floor tool and a remove-floor order drawing the mark (U-side, needs the PC).
- Copy a building (RimWorld's copy gizmo), replace a building's stuff, reinstall (move furniture).
- Stuff kept on laid floors (for a full refund).
