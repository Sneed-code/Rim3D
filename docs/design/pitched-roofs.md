# Ceilings and pitched roofs

sneed, 2026-12-07: "add ceilings next to floor: floors only on the ground, ceilings only on top of walls, free standing up
to 6 tiles off a wall (it won't let you build without support), so a column holds 6 tiles up, down and to the sides in a
square. Then roofs: click and drag, the roof changes with its size, built on ceilings (never the first level), trusses,
styles and materials (wood and terracotta tiles), cheap. People climb onto the flat ceiling to build the proper roof. It is
cosmetic but protects the building from ranged attacks by being sacrificial. Segmented like a wall, but slanted. If 51% of
the ceiling under a roof is destroyed the whole roof collapses; tiles can be blown out; with repair on, gaps are rebuilt
(ceiling gaps from beneath, roof tiles by pawns walking on the roof). Stairs poke a hole in the ceiling."

Code: `ColonySim/PitchedRoofs.h`, `Private/PitchedRoofs.cpp`; ceilings in `UpperFloors` and `Rooms::ceilingSupported`;
the stairwell in `Map::stairwell`; Construction tells the roofs about plans (`setPitchedRoofs`). Unreal:
`PitchedRoofSubsystem`. Data: `RoofGable`, `RoofShed` (Things/Buildings.json), `PitchedRoofRules` and
`RoomRules.ceilingSupportCells` (Rules.json), textures `assets/textures/roofs/` (made by Codex, GPT 6.2 Sol). Tests:
`Tests/PitchedRoofTests.cpp`. RimWorld has none of this: every number is ours.

## Ceilings

The old upper floor (`UpperFloor`, levels.md) is now called a **ceiling** and sits on the Structure tab right before the
floors, with the two roofs. It is dragged out like a floor.

- **On walls**: a ceiling on level L needs a wall, column or door (or rock) on level L-1 within **6 cells in a square**
  round it (`RoomRules.ceilingSupportCells`; the old 6.9 m circle fits inside it, so old floors stay up). A column alone
  holds a 13 x 13 ceiling.
- **Won't plan without support**: a ceiling plan with no holder in reach, built or planned, is refused ("nothing holds it
  up"). Planned walls count, so walls and ceiling can be planned together; builders leave the ceiling until the walls
  are up (`waitingForSupport`, as before).
- **Only over walls** (sneed 2026-12-10: "ceilings can only be applied from the top of a wall"): the cell under a
  ceiling must be a wall, column or door (built or planned) or lie inside a ring of them, rock or impassable buildings
  (`Construction::ceilingOverWalls`: a flood fill of up to 4096 cells that must not reach the map edge; answers cached
  until something is built, planned or dug). No overhangs over open ground. The landing stairs plan is exempt.
- **Add ceiling** (sneed 2026-12-10): the wall tool's tick, on by default, C toggles it while a wall is in hand. After a
  wall drag Unreal sends `AutoCeilingTool` (a BuildTool def, not on the menu) with a wall cell of the drag;
  `Construction::planCeilingsAround` plans ceilings over every closed room touching it and over the walls round it.
- **Remove ceiling** (`RemoveCeilingTool`, Structure tab, dragged Filled on the level the ceiling is on): a planned
  ceiling is cancelled at once; a built one gets a `RemoveCeiling` designation on its ground cell (designations are
  ground only; it means the column's top ceiling, `UpperFloors::ceilingToRemove`). A builder on the level under it does
  RimWorld's remove-roof work (`RoomRules.roofWork`) through the window job (`WindowWork`); nothing is refunded.
- **Floors** (the Floors menu) stay ground only.
- **Stairs poke a hole**: no ceiling over stairs or a ladder (`Map::stairwell`), and when stairs are finished the ceiling
  over them is taken up and plans for it dropped. The stairwell's open air does not make the room above outdoors.
- Ceilings still fall when their walls go (roofs.md); the collapse now uses the same square.
- **Placing them** (sneed 2026-12-09: "every ceiling cell is red"): a ceiling is the floor of the level above, so the
  tool used to aim at the ground and every cell was refused. Picking up the ceiling or a roof while the overseer looks at
  the ground now raises the view to level 1 (`UOrdersSubsystem::FollowCeilingLevel`), where they are aimed on top of the
  walls and their plans show; putting the tool away brings the view back down. Tools aim at the level looked at even
  with the roofs shown (the backslash key), not at the top level of the map.
- **Stairs bring their landing**: planning stairs plans a ceiling on each cell the climb ends on that has no floor, where
  one can go. Climbing stairs that end on open air is refused with "there is no floor at the top of the stairs yet".

## Pitched roofs

Two buildings, **Gable roof** and **Lean-to roof**, stuff wood (shingles) or any stone (terracotta tiles), 1 stuff and
60 s a cell, 60 hit points. Dragged out like a floor, on ceiling cells (so at least one level up: builders climb
onto the flat ceiling by stairs, a ladder or a wall to build it). **Dragged straight onto walls** (sneed 2026-12-09) a
roof plans the ceiling under each cell first (wherever a ceiling could be planned) and remembers the tile, which is
planned once that ceiling is built (the gap repair below); a ceiling still planned counts as there for the collapse, and
a roof that was only ever planned is dropped quietly if its ceilings' plans are cancelled.

- **One roof from many tiles**: every cell is its own roof tile building (built, damaged, repaired and clicked on its
  own). A planned tile joins every roof of the same kind on the same level that it touches; the roof's bounding box sets
  its shape, so dragging more onto a roof reshapes all of it.
- **Shape** (`PitchedRoofs::shapeAt`): a gable's two slopes rise across its shorter side at 35 degrees to a ridge along
  the longer side; a lean-to rises at 18 degrees towards the way it was turned (R). Never more than 3 m (one level):
  wide roofs are flatter. An odd width puts the ridge through the middle row.
- **Sacrificial**: a shell (mortar, cruise missile, any artillery) landing under a built roof tile bursts on the roof,
  on its level and at its surface height (`coverAt`, `ArtillerySystem::setRoofCover`): the blast hits the tiles and
  whatever is on the roof, not the room under it.
- **Collapse**: every 15 steps each roof counts its cells whose ceiling is gone; at 51% (`collapseShare`) every tile
  falls (event `RoofCollapsed`, message "pitched roof") and the roof is forgotten.
- **Gaps**: while repair is on (no tile of the roof has repair switched off with R), a cell of the roof with no tile
  and no plan gets a plan again: a ceiling first (worked from the level below, so builders "repair thin air"), then the
  tile (built standing on the ceiling, on the roof). Damaged tiles are repaired like any building. Cancelling a tile's
  plan or taking a tile down takes the cell out of the roof.
- Saved in section `roofs` 3 (`pitched`), hashed only once a roof exists.

## On screen (Unreal, `UPitchedRoofSubsystem`)

One procedural mesh per roof: each built tile is a segment of the slope 8 cm thick (a missing tile is a hole with cut
edges), eaves hanging 35 cm past the roof's low edges, timber gable boards closing the ends from the ceiling up to the
slope, a rafter and a tie beam every 2 m along the ridge with a king post under it, and a ridge cap. The tiles use the
Codex textures (one repeat per 1.5 m, courses along the ridge) on the gun material `M_GunPBR`; without it, plain colours.
The tile building itself is drawn as a thin deck on the ceiling (its plans too). Hidden with roofs (\) in the overseer view
and cut away above the level looked at.

## Not yet

- Hip roofs and other styles; a colour pick per roof.
- Bullets don't yet treat the roof as cover (they work one level at a time).
- Clicking the slope itself doesn't pick the tile (the deck on the ceiling does).
