# Building parts laid by rule: pipes, beams, ceilings, lamps, old walls, a ship's skin

Why: sneed (2026-12-22) wants the detail of the pictures in the game itself. These are the parts of a room that are not
furniture. Made for the places to explore (`explore-sites.md`), meant for bases, city interiors and factories too.

## Use them somewhere else

`colony::dressSite(defs, "PipesHeavy", area, seed, sight)` returns the pieces for any ground: `area` is where to look, `sight`
says what a cell is (floor, wall, door, outside) and whether it has a roof. The name is a style from
`data/defs/Rules/SiteDressRules.json`, or a kind of place (its own list of styles and rules). Draw each piece as `USiteDressSubsystem` does:
one instanced mesh per name, `/Game/Rim3D/Generated/Buildings/<name>/SM_<name>`, yaw + 180.

| Style | What it lays |
|---|---|
| `PipesHeavy`, `PipesClean` | Pipes along whole walls at 2.2 to 2.6 m, turning into the wall where it ends; valves, joints, brackets. Clean has a cable tray, junction boxes and hanging cables |
| `BeamsRust`, `BeamsBlue`, `BeamsShip`, `BeamsStone` | A beam from wall to wall the short way across a room every 2 or 3 m, with posts or corbels. None ends over a door |
| `CeilingConcrete`, `CeilingTiles`, `CeilingShip`, `CeilingStone` | The underside of every roofed cell |
| `KickPlate` | A metal strip at the foot of the walls |
| `HullSkin` | Plating on every outer wall and a rounded roof: corners both ways, over doors, torn where a wall breaks off |

Ruins: `open` is the share of beams, and of ceiling next to the walls, still there where a room has lost its roof.

## Rules every piece keeps

- **A wall is 0.25 m thick in a cell of 1 m, and the whole cell is closed to walking.** What hangs on a wall or stands
  against it stays inside that cell (0.37 m deep), so it is never in the way and needs no shape in Solids. Anything else is higher than 2.2 m.
  Something that does stand in the way must be a building with a shape in `data/defs/Solids`. A test keeps this.
- Beams, ceilings and roofs (`overhead`) are hidden whenever the roofs are.
- Left and right pieces (`_L`, `_R`) are as one looks at the wall in the game. A Blender picture is a mirror image of the game's
  world, so `render_sites.py` swaps them.

## Walls and lamps are buildings

- `ST_Wall*` (`data/defs/Things/SiteStructure.json`): walls with a face of their own (`visual.surface` on the wall instead of on its
  stuff; `UBuildingSubsystem::GetWallSurface`). They take holes, break and hold roofs like any wall. Nobody can build them.
  Temples of granite, marble and slate keep the block-by-block walls of `wall-kits.md`.
- `ST_TubeLamp` gives light without power (radius 6), `ST_TubeLampDead` none. `lamps` in SiteKinds: how far apart and how many are
  dead. They are placed after everything else by numbers of their own, only under a roof, so no existing plan changed.

## Making the models

`python3 tools/site_pieces/structure_sheets.py <sheets> <scans>` then `python3 tools/site_pieces/structure.py -- <out> <sheets>`
(30 seconds each). 52 pieces on eight tiling sheets from Poly Haven scans, laid in real metres; pieces that lie side by side
start at different places on the sheet. The first piece in `assets/codex_art.json` that uses a sheet carries it, so keep their order.
`tools/procgen/sites/render_sites.py` shows them as the game places them, walls and roofs included.

A crashed ship and many temples have rooms with a gap in the wall. The game roofs only closed rooms, so those stand open to the sky.

## Cost (counted, not measured in Unreal)

| Place | Pieces of this kit | Kinds | Draw calls | Triangles, everything in view |
|---|---|---|---|---|
| Hidden lab | 1,535 | 13 | 34 | 600,000 |
| Bunker | 712 | 10 | 23 | 224,000 |
| Temple | 380 | 5 | 5 | 45,000 |
| Crashed ship | 683 | 29 | 57 | 454,000 |

They cast shadows. The eight sheets take roughly 60 MB of video memory, once. Before using the kit over a whole city block, give the pipe
and hull pieces simpler versions for far away.
