# Seeing inside buildings

sneed, 2026-12-25: "i cant see the other floors on default view that hides roof", "i dont have a way to toggle visibility
for roof", "i cannot toggle to see other floors and visibility inside". All of it is only for the eye: the sim knows nothing
of it.

## In the colony view

The date box (top right) has:

- **Storey**: Ground, 1, 2, 3. Picks the storey looked at and hides everything above it: floors, roofs, walls, furniture and
  people, premade buildings too. Building and orders work on that storey. Takes the roofs off if they were on. Page Up and
  Page Down do the same.
- **Roofs on / off** (`\`, in Settings, Keys). On shows whole buildings; the house of a selected person is open all the same.
- **Low walls / Full walls**: with the roofs off, the walls of that storey are cut to 90 cm with a dark top edge, so every
  room can be seen into (on at the start). Doors and columns stay whole; what hangs on a wall goes with it. A low wall is
  clicked at the height it is drawn. Plans stay see-through at full height.

## As a colonist

In a building (its joined covered cells and the walls round them, `buildingAround`, at most 4,096 cells):

- once the camera is within 25 cm of the ceiling's height or over it, that building's ceiling, roof and upper storeys are
  off (until it is 60 cm under it again). They still shade the room.
- walls between the camera and the colonist (`wallsBetween`: lines to the head, the feet and both shoulders) sink to 90 cm
  in 0.18 s, and rise again 0.4 s after they stopped being in the way. A door leaves its sill.

## Code

Sim plugin: `RoomView.h` (which building, which walls; `Tests/RoomViewTests.cpp`). Unreal: `URoomViewSubsystem` (decides, and
draws the low walls), `ULevelsSubsystem` (`SetOpened`, `IsOpened`, `GetLowWallsLevel`), and everything that draws or picks
asks those: `UBuildingSubsystem::IsCut`, `UWallKitSubsystem`, `UWallHoleSubsystem`, `UPitchedRoofSubsystem`, `USimPawnSubsystem`,
`SimPicking`. Console: `RoomView.Enable 0`. Smoke test `levels` (phases low-walls, look-inside).

Cost: nothing while nobody is inside and no wall changes. The low walls of a storey are made once and again when a wall
changes; switching between low and full only shows and hides.

## Not yet

- Glass houses, scaffolding and animals upstairs are not opened over a colonist inside.
- Walls between the camera and a colonist who is outdoors stay.
