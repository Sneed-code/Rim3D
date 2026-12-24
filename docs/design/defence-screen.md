# Defence screen

Mortars, rocket launchers and what everyone does when the alarm sounds. Code: `UDefensePanelSubsystem` (Unreal), rules in
[artillery.md](artillery.md) and [raids.md](raids.md). Smoke test `screens`, sim tests `Tests/DefensePanelTests.cpp`.

## Gun tiles (a mortar or rocket launcher selected)

| Tile | Does |
|---|---|
| Man it / Change crew | list of colonists with their Shooting and the miss radius; those who can't are greyed with why |
| Aim | click an enemy or a place. The circles are the closest it can fire, its range, and where shells may land |
| Stop aiming | back to picking its own targets |
| Hold fire | crew stays, no shell leaves |
| Stand down | the crew leaves |

The box over the tiles shows shells loaded, range, crew, target, and in plain words why it isn't firing
(`ArtillerySystem::whyQuiet`). With several guns selected the tiles order them all; Man takes one gun.

A refused click says why and keeps the picker open; right click or Escape ends it. Picks go through
`EOrderTool::PanelPick`: `UOrdersSubsystem` hands the click to `HandlePick`.

## Defence window (Assign tab, Defence)

- **Shelter**: pick a roofed room, or clear it (then people run to any room under a roof).
- **When the alarm sounds**: a role for each colonist (the sim's `DefenseRole`s) and a post to stand at. "Fight if armed"
  is what the sim does with someone who has no plan yet.
- **Mortars and rocket launchers**: each gun, why it is quiet, and Show to go to it.

Drafting and the Attack, Flee and Ignore choices are untouched and win over the role. Squad orders belong to the RTS
squad branch.
