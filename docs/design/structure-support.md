# Structure support

sneed, 2026-12-13: "if something or a part of the wall ain't connected it will fall and break; we'll be generous and make
it so it is stable if it's connected to something, but with limits so we don't get silly structures. This applies game
wide to structure walls etc."

## The rule

- On the ground everything stands. Upstairs (levels 1 to 3), a **holder** (any building with `building.holdsRoof`: walls,
  doors, columns, the workshop kit's walls) is held when it stands on a held holder on the level below (**span 0**), or
  hangs off a held holder beside it (4-way), one more span per cell along the chain of holders.
- A holder whose span is more than **`structureSpanCells` (5, Rules)** falls: it is destroyed, comes down on the level
  below (`RoofCollapse` kind "structure", hurting what is there like a falling floor) and breaks apart in Unreal
  (`BuildingWrecked`, `UWreckSubsystem`). So a wall upstairs can reach 5 cells out from the wall it hangs off, and a row
  tied at both ends spans 11.
- A ceiling (upper floor) reaches `ceilingSupportCells` (6) from a holder on the level below as before, but less from one
  that hangs: `6 - span`. A blast that takes out a wall can therefore drop the walls hanging off it, then the floors they
  held, then what stood on those, in a chain, all in one step.
- **`building.ceilingReach`** on a holder's def takes the place of `ceilingSupportCells` for the ceilings it holds (the hangar's walls: 10, so a hall 19 m
  deep needs no column). Same rule otherwise: less by the span, and the roof falls with its walls. Tests: `BigBuildingTests.cpp`.
- A wall, door or column **planned** upstairs waits (builders bring nothing) until it would be held
  (`Construction::waitingForSupport`).

## Code

`Rooms::holderSpan`, `unsupportedStructures`, `plannedSpan` (cached on building and floor changes; a bucket Dijkstra per
level from the bottom), `RoofCollapse::dropStructures` (before the floors each pass), `RoofCollapse::setBeforeDestroy`
(Sim wires it to `noteWreck`, so every building lost to a collapse breaks visibly). Tests: `StructureSupportTests.cpp`.
