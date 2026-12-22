# Photoreal wall kits

Big bases (only walls in line with a change are laid again; bounced light sees plain boxes): `big-bases.md`.

sneed, 2026-12-14: "use neon to make the wood and stone walls of different types ... use astra for steel walls. i want
good weathering looks on all, fine grain hyper realism", "25cm walls for wood, stone", "steel is 2cm with support frames
for the riveted areas", "those frames are thin ... 5cm probably", and Astra-made sounds for steel walls breaking and
being hit. Earlier spec: wood walls of cut planks (or logs), stone walls of bricks whose lone ends are uneven until
something is built beside them, steel walls of riveted sheet whose look depends on the run's width.

## What it is

A finished wall whose def and stuff are listed in `assets/wall_kits.json` "use" is no longer one stretched box. It is
laid **piece by piece** from a kit of modelled pieces, the way a builder would lay it:

| Kit | Made by | Pieces | Used for |
| --- | --- | --- | --- |
| `WallKit_Sandstone`, `_Granite`, `_Limestone`, `_Marble` | Neon high | 6 blocks 0.50 x 0.25 x 0.25, 3 half blocks, a lintel, mortar fill | `Wall` of those blocks |
| `WallKit_Slate` | Neon high | the same with 0.10 m courses (stacked slabs) | `Wall` of slate blocks |
| `WallKit_WoodPlank` | Neon high | 6 boards 1.0 x 0.025 x 0.20, stud, plate, corner board, end board | `Wall` of wood |
| `WallKit_WoodLog` | Neon high | 6 logs 1.0 x 0.25 x 0.25, 2 half logs, chinking fill | new def `LogWall` (wood) |
| `WallKit_Steel` | Codex Astra 6.3 high | 2 cm riveted sheets 1, 2 and 3 m wide (2 looks each), 5 cm posts and rails, corner angle | `Wall` of steel |

Briefs are in `tools/wallkits/` (shared rules `_wallkit.md`, stone rules `_masonry.md`, one per kit); `run_walls.ps1`
runs them on the PC (Neon through `agy`, Astra through `codex` with `gpt-6.3-astra`, high reasoning, nothing else).
Each run delivers one GLB (every piece its own object, origin at the centre of its nominal box, X along the wall,
Y through it, Z up), two materials (`<Kit>` 4096 atlas and `<Kit>_Fill` tiling every metre), `kit.json`, previews and a
contact sheet. `tools/wallkits/make_entries.py <walls folder>` adds one `codex_art.json` entry per piece
(`<Kit>_<Piece>`: codex_prep `from`/`only`/`originAt`/`keepOrigin`, shared texture slots in `WallKit_Textures`;
GunArt `sharedMaterialDir`, Nanite, `boxCollision`), so the art steps `codex-models` and `codex-art` import them as
`/Game/Rim3D/Generated/Buildings/<Kit>_<Piece>/SM_<Kit>_<Piece>`. A kit whose meshes aren't on the PC isn't used: those
walls are drawn the old way.

## Thickness

Wood and stone walls are **0.25 m** thick (`Wall` and `LogWall` `visual.link.thickness`; door frames, window frames
(`WindowLightSubsystem` half depth 12.5 cm), the sim's wall face for climbing and wall tops (`kSimWallFace` 0.405 m
from the cell centre to where a climber stands), the breakage kits' sizes). Steel walls are the same cell-wide wall in
the sim; drawn, they are a 2 cm sheet on the outdoor face over a 5 cm frame. Everything reads the def's thickness, so it
stays one number.

## Layout (`ColonySim/WallKit.h`, sim side, deterministic, tested in `WallKitTests.cpp`)

`wallkit::layout(spec, cell, query)` lays one wall cell's pieces in that cell's frame (metres, z 0 at its foot), from
what is around it (`query`: kit wall, other wall/door/rock, or open, per side, and the window opening). Each piece
belongs to exactly one cell, so the walls of a long run together give one unbroken bond.

- **Runs.** It walks along the run (up to 64 cells) to find where the run starts and ends, so joints line up over whole
  runs and are aligned to absolute map metres (a wall built later continues the bond).
- **Masonry.** Running bond, half-block offset each course. At a corner or T the courses alternate which wall's blocks
  run through (interlock). A **free end** is toothed: every other course stops a quarter block short. A **lone wall** is
  toothed on both ends; a wall against a door, rock or a plain wall ends flush. Cut pieces shorter than a sliver merge
  with the next. Mortar fill is attached to its block, so a block knocked out leaves an open hole.
- **Planks.** A stud frame (studs every 0.5 m, top and bottom plates) with boards on both faces; board joints fall on
  stud lines every 2 m, staggered course to course; corner boards at outside corners, an end board on free ends.
- **Logs.** Horizontal logs; north-south runs sit half a log higher (a half log at the foot and the top) so corners
  notch; logs run 0.2 m past a corner; joints every 4 m, staggered. Chinking fill between logs.
- **Steel.** One 2 cm sheet on the outdoor face (the side without roof; both sides open: south/west). A run up to
  1.5 m is one sheet; longer runs are split into equal sheets of about 3 m (`ceil(L/3)`), so a 1 m wall is a single 1 m
  riveted panel framed all round and a 9 m run is three 3 m panels. Behind it, 5 cm posts at sheet edges, cell edges and
  ends, rails at 0.05, 1, 2 and 2.95 m, a corner angle at outside corners.
- **Windows.** The opening's band (sill to lintel, half width 0.4 m) is cut out of every piece; fillers above and below.

## Drawing (`UWallKitSubsystem`)

`UBuildingSubsystem` works out which walls are kit walls and what is beside them (`GetKitWalls`) and stops drawing
their boxes (it still draws a window's frame and glass). `UWallKitSubsystem` lays them again when the buildings change
and draws every piece as an instance of its modelled mesh (scaled from the nominal size to the laid size), grouped in
16-cell chunks per mesh, cut at the shown level. FBX import turns Blender -Y into Unreal +Y, so pieces get +180 degrees
yaw (`WallKitImportYaw`). Pieces with a simple box block ragdolls, wrecks and thrown things. A wall being built or taken apart is laid as far as its work has got
(`laidSoFar`, [build-stages.md](build-stages.md)). Console `WallKits.Enable 0`
draws every wall the old way.

## Holes (with `wall-holes.md`)

A struck kit wall is cut along its **own laid pieces**: `wallkit::holeBoxes` turns them into `wallfx::Laid` boxes (blocks,
boards and logs with their grain, sheets, frame members), `wallfx::makeKitLaid` cracks each by its kind (blocks into 1
to 4 lumps, wood into splinters along the grain, sheet and frame into 32 cm tears) and `Kit::source` remembers which laid
piece each bit came from. Only laid pieces with something gone are drawn cut by `UWallHoleSubsystem`; they are hidden in
the kit layer (`SetHidden`, with their mortar), everything else stays the modelled piece. Dust comes from the kit
(`holeDust`).

## Sounds (steel walls)

Codex Astra 6.3 made 57 sounds (48 kHz, brief `WallSounds_Steel.md`), in `game/Content/Rim3D/Sounds/cues/<Cue>/`:
`SteelWall_Bullet` (8), `_Ricochet` (4), `_Pierce` (4), `_Blunt` (5), `_Blade` (4), `_Tear` (4), `_Collapse` (3),
`_Creak` (3), `SteelDebris_Dirt`/`_Stone`/`_Metal`/`_Wood` (4 each), `SteelDebris_Small` (6).

- Sim (`Sound.cpp`, `soundSteelWallCue`): a bullet on a steel wall clangs (`Bullet`), one in five whines off
  (`Ricochet`, by a hash of the hit), a heavy round (25+ damage) punches through (`Pierce`); arrows and pilas, and edged
  melee, screech (`Blade`); clubs, hammers and fists boom (`Blunt`). A steel wall wrecked tears (`Tear`) then crashes
  (`Collapse`). Other walls keep their sounds.
- Unreal (`UWallHoleSubsystem`): a steel chunk landing clangs on what it lands on (`SteelDebris_<Dirt|Stone|Wood|Metal>`,
  small scraps `SteelDebris_Small`, at most 3 a frame); a kit steel wall losing a whole section groans (`Creak`).

## Test

Smoke test `walls` (`SmokeTestWalls.cpp`): each kit's L corner, T, free end and lone wall; front, above, corner, lone
end and close pictures; shots and a blast into sandstone, planks, logs and steel, then their holes front and back.
