# Parkour: climbing, vaulting, drops and rolls

sneed, 2026-11-28: "add fluid climbing parkour. Running into a surface as high as you or higher makes you climb it up to
wall height; running into a flat bench or table slides you over it. Medium falls roll you forward with the momentum, no
fall damage. Climbing and jumping drain stamina, climbing fast; at most two walls high, cliffs too; run out and you fall.
Not on trees. Fluid, natural, seamless: no clipping, nothing jarring."

## How Unreal 5 does it, and how we do

Epic's **Game Animation Sample** (GASP, which we already use for locomotion) has a traversal system: a trace in front of
the character finds an obstacle's front edge, back edge and the floor beyond, picks a montage by the obstacle's height
and depth and the character's speed (hurdle, vault, mantle, a climb onto a 2.5 m ledge), and **motion warping** bends the
clip's root path so the hands meet the real edge and the feet land on the real floor. The character's movement mode is
switched off for the clip and the clip's root motion moves it.

In Rim3D **the sim decides, Unreal shows** (CLAUDE.md), so the same idea is split in two:

- The sim (`ParkourSystem`, `Parkour.h`) looks at the map, decides the move, its timing and its points (start, the
  face, the edge, the top, the landing) and moves the pawn along them: a `Traverse` component. Deterministic, saved,
  tested, the same for AI pawns.
- Unreal (`ASimPawnActor::UpdateTraverse`) plays GASP's traversal clips **held at the sim's moment** (play rate nought,
  the clip time set from the sim's progress) and does the warping itself: the clip's root path is stretched along the
  way and up so it passes over the real obstacle and **ends exactly where the sim's move ends**, so nothing pops when
  the clip hands back to walking. The warp is a set-back on the mesh (`TraverseOffset`), like the other clips' (body-motion.md).

## The moves

| Move | When | Clip |
| --- | --- | --- |
| **Vault** | walking or running (0.8 m/s and up) into something 0.3 to 1.4 m high (a building's fill height: tables, benches, sandbags, barricades, low walls), at most 2.6 m deep, that isn't a seat, a bed or a door. AI walkers vault what their path crosses; the player what it runs at. Lands 0.45 m past, keeping its speed | GASP Hurdle (under 0.75 m) or Vault, by gait |
| **Mantle** | the player pushing straight at a face 0.6 to 1.7 m above its feet | GASP Mantle 1.0, by gait |
| **Climb** | the player pushing straight at a face 1.7 to 6.6 m up (a wall, a door, a rock face, a roof's edge, cliffs): run-up and catch (the hands reach up to 3.2 m over the feet), hand over hand at 1.1 m/s, pull over the top | GASP Climb Start 2.5 (catch, then pull over) with Mixamo "Climbing Up Wall" between |
| **Drop** | walking off an edge (a wall's top, a roof, an upper floor with nothing under it) or letting go | GASP fall loop, then a landing |
| **Land** | under 1.5 m a light landing; 1.5 to 7 m a forward roll that keeps the run going (2.2 m) or a crouch if dropped standing; higher a hard landing. **Never any damage** | GASP landing clips (roll, heavy stand) |

Tall things are walls, doors and columns at full height (a level, 3 m), rock (4 m) and roofs (a room's roof is a level
up, the mountain's roof rock height). Trees are never climbed or stood on. A climb needs open sky over the climber:
nobody climbs out from under a roof. **Two storeys is the most**: 6.6 m, so a two-level wall or a cliff, never three.

The player can **stand on top surfaces** (a wall's top, a roof, a rock top): a `Perch` component holds its height; walking
along them, up onto a higher one (another climb or mantle), or off the edge (a drop) all go through
`ParkourSystem::directMove`. AI pawns don't perch; they vault, climb the wall links they already use (climbing.md) with
the same stamina drain, and fall off when it runs out.

## Stamina

The souls stamina bar (souls-combat.md). Climbing drains `climbStaminaPerM` (15) a metre while rising, so a full bar
(100) is about two storeys with the catch; a climber that runs out **lets go and falls** (backwards off the face, landing
by the fall's height). No regen while climbing. A vault costs 5, a jump 10 (`JumpCommand`; an empty bar means no jump).

## Numbers

All in `data/defs/Rules/ParkourRules.json`: RimWorld has no parkour, so they are ours. Heights match Unreal's drawing
(TerrainDraw: walls 3 m, rock 4 m).

## On screen (Unreal)

- `UpdateTraverse` picks the clip by move, height and gait (stand under 0.6 m/s, walk under 2.6, run), and the stretch of
  it that fits: for a vault the clip's highest root point goes over the obstacle's middle and the stretch starts and ends
  as far from it as the sim's move does (so strides keep the clip's length: no foot sliding); for a mantle or a climb the
  clip's hop starts at the face. Settling at the clip's end is cut (`MotionEnd`).
- The root is warped: along the way stretched to the sim's distance, up scaled to the obstacle's height (vault) or the
  sim's rise (mantle, climb), so every part of the move starts and ends on the sim's points and the set-back is nought
  at each hand-over and at the end.
- The hand-over-hand loop plays as fast as the sim climbs (its hips rise 1.21 m a 2 s cycle for a 1.8 m body), set back
  by its hips' own climb, so hands and feet keep their holds.
- The facing follows the move (at the face, over the obstacle); a fall keeps its facing.
- The player's colonist: walking into a face the local body can't enter sends the sim the place pushed for (a step's walk
  beyond), so the sim sees the push; while a move runs the body follows the sim like a climb; on a top surface the local
  walk follows the sim's parkour columns. Space checks the snapshot's stamina and sends `JumpCommand`.
- Smoke test `parkour` (`tools\smoke.ps1 -Test parkour`): vault sandbags, climb a wall, run over it and roll off; fails on
  a hips pop over 30 cm in a frame.

## Art steps

`mixamo-climb` (tools/art_steps.json): Mixamo "Climbing Up Wall" (downloaded 2026-11-29 into
`assets/raw/mixamo/new/ClimbWall.fbx`, not in Git) through `mixamo_prep.py` and `MakeHumanArt -Clips -Only=ClimbWall`
to `/Game/Rim3D/Generated/Animations/Mixamo/Traversal/A_ClimbWall`. Without it a tall climb holds the catch pose while
rising.

## Not yet

- AI pawns don't climb plain walls to cross them (only the wall links of climbing.md), and don't stand on tops.
- Combat across levels from a top surface is limited to what levels.md allows.
- The clip choice is by height bands; a ledge grab mid-fall, wall runs and shimmying along an edge are ideas for later.
