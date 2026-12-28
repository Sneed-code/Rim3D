# Wide doors, door orders

Asked by sneed 2026-12-25 ("fix the shutter doors ... not in segmented teeth"). Code: `ColonySim/Doors.h`,
`Private/Doors.cpp`, `MovementSystem::updateDoors` and `doorRow`, the wiring in `Sim.cpp` (`setDoorDrive` and the calls after
it); drawing in `BuildingSubsystem::AnimateDoors`, `WideDoor.h`, `SoundSubsystem`; buttons in `OrdersSubsystem`. Tests:
`Tests/WideDoorTests.cpp`. Smoke: `workshop` (phase shutter). The plain door's numbers are in [rooms.md](rooms.md).

## One door of several cells

**Doors of one def that stand side by side in a row are one door**, along x or along y (whichever run is longer). There is
nothing to set up: garage, hangar and hall doors, two plain doors side by side, doors the player builds. Every `Door` of the
row always has the same state (`progress`, `hold`, `open`, `order`): the movement system works it out once for the row and
writes it to all, so what one cell is asked, the whole door does. The rows are found again whenever a building comes or goes.
A door joined to a row takes the row's order; two different kinds of door side by side stay two doors.

`ThingView::doorFirst` and `doorCount` name the row for Unreal: the sound is played once, from the middle, and the daylight
through an open door is one light as wide as the door.

## By itself

- It opens for whoever comes up to it (as plain doors always did) and stays open until the last one is through.
- **With a motor** (`door.motor` on the def: the workshop's and star port's roller doors, the robotics hall's tilting door,
  the glass double door; the autodoor while it has power) it starts to open 4 m ahead for friends, for the pawn you play too,
  and for vehicles further off the faster they come (1.5 s of driving). It shuts slowly (`DoorRules.autoCloseSteps`).
- `door.openSpeedFactor`: times a plain door's speed, fractions allowed (0.75 for the big shutters). `door.closeDelayTicks`:
  how long it stays open after the last one, if not the plain door's 110.
- **It never shuts on anybody or anything**: before it starts to shut, and at every step while it does, it looks for anyone in
  the doorway (standing, lying, dead), any body wide enough to reach into it (a mounted animal, a machine), any part of a
  vehicle (its `hitSpheres`), any item. Something there: it waits, or opens again.

## Orders

Select any cell of it: **Stay open** or **Stay shut**; the same button again gives it back to itself. `ThingMarkCommand` with
`DoorStayOpen`, `DoorStayShut` or `DoorAuto`; the whole row obeys. Only the colony's own doors.

- *Stay open*: opens now and stays.
- *Stay shut*: shuts once it is clear and is then as good as a wall (`Passage::Blocked`): paths go another way, or there is
  none; raiders have to break it. Rooms, warmth and roofs stay as they were.

Saved with the door (section `doors`, version 2) and part of the state hash. After a load a door told to stay shut is a wall
again before the first path is asked for.

## Vehicles

Wheels and tracks used to roll on the highest thing under the sky, so a roof stopped them like a wall and none could drive
into a building. `AircraftSystem::setRollGround`: a machine about on the ground rolls on the floor inside, whatever is over
it. Walls stop it, and so does a door that is not open yet.

## Drawing

A shutter's cells are drawn one by one, always at the same height, so they read as one sheet. It goes up behind the wall of the
storey over it; with no wall there (the one-storey hangar), or with that storey cut away in the colony view, it rolls up
under its own top edge instead of standing out in the air.


### Doors two storeys high

A def with `building.doorHead` (the upper half of the hangar's door) is a wall to the sim: it holds the ceiling and stands on the door under it. It has no state
of its own: `ThingView::doorOpen` of a head is the one of the door below. In Unreal both leaves go up together and gather under the top of the head
(`visual.doorLeaf.gatherZ`, metres above the piece's own foot).
