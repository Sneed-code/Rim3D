# Parkour: climbing, vaulting, drops and rolls

sneed, 2026-11-28: "add fluid climbing parkour. Running into a surface as high as you or higher makes you climb it up to
wall height; running into a flat bench or table slides you over it. Medium falls roll you forward with the momentum, no
fall damage. Climbing and jumping drain stamina, climbing fast; at most two walls high, cliffs too; run out and you fall.
Not on trees. Fluid, natural, seamless: no clipping, nothing jarring."

How high a fall hurts or kills, and what softens it, is one rule for everybody: `falls.md`.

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
| **Climb** | the player pushing straight at a face 1.7 to 6.6 m up (a wall, a door, a rock face, a roof's edge, cliffs), or T facing it: reach up from standing (the hands at 2 m over the feet, `standReachM`), hand over hand at 0.75 m/s in whole cycles of the clip (`climbCycleM` 1.2 m; a one-storey wall is one cycle), pull over the top (1.6 s) | Mixamo "Climbing Up Wall" (held at the sim's moment, whole cycles), then Mixamo "Climbing To Top"; hands and feet held on the face |
| **Drop** | walking off an edge (a wall's top, a roof, an upper floor with nothing under it) or letting go | GASP fall loop, then a landing |
| **Land** | under 1.5 m a light landing; 1.5 to 7 m a forward roll that keeps the run going (2.2 m) or a crouch if dropped standing; higher a hard landing. **Never any damage** | GASP landing clips (roll, heavy stand) |

Tall things are walls, doors and columns at full height (a level, 3 m), rock (4 m) and roofs (a room's roof is a level
up, the mountain's roof rock height). Trees are never climbed or stood on. A climb needs open sky over the climber:
nobody climbs out from under a roof. **Two storeys is the most**: 6.6 m, so a two-level wall or a cliff, never three.

The player can **stand on top surfaces** (a wall's top, a roof, a rock top): a `Perch` component holds its height; walking
along them, up onto a higher one (another climb or mantle), or off the edge (a drop) all go through
`ParkourSystem::directMove`. AI pawns don't perch; they vault, climb the wall links they already use (climbing.md) with
the same stamina drain, and fall off when it runs out.
A body on a top that nobody steers gets down (`ParkourSystem::release`): over an edge within reach, or else straight
across the roof or mountain to the nearest edge first, walking, or crawling when it is down.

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
- **The wall climb** (sneed 2026-12-09: "not a sheer climb, a messed-up ledge climb: I go inside the wall half way then
  slide to the top"; `ASimPawnActor::UpdateWallClimb`). A one-storey wall used to be all catch (the hands reached 3.2 m)
  and drew GASP's 2.5 m ledge climb stretched over it, its root driven into the wall. Now: reaching up into the climbing
  pose as the sim walks the last of the way; Mixamo's "Climbing Up Wall" held at the sim's moment for a whole number of
  cycles, the hips rising as the clip's do (its pulls and pauses, scaled so the cycles make exactly the sim's climb, so
  the hands and feet keep their holds instead of sliding); then Mixamo's "Climbing To Top", placed with the hands on the
  edge as it starts and the feet on the top as it ends. Every frame the hands and feet as the pose draws them are measured
  against the face: on the climb the deepest is put on the face (the climber holds on), reaching up and going over the
  top only keep them out of it. What one part leaves is eased out over the next (no pop between clips). Without those
  two clips the old GASP clips play. A wall with a ceiling on it (a wall link, climbing.md) is climbed this way too when
  parkour can climb it. The `parkour` smoke test measures the drawn hands, feet, head and chest against the face (fails
  past 8 cm in) and climbs a wall from standing with T (`parkour_tclimb`).
- The hand-over-hand loop (old path) plays as fast as the sim climbs (its hips rise 1.21 m a 2 s cycle for a 1.8 m body), set back
  by its hips' own climb, so hands and feet keep their holds.
- The facing follows the move (at the face, over the obstacle); a fall keeps its facing.
- The player's colonist: walking into a face the local body can't enter sends the sim the place pushed for (a step's walk
  beyond), so the sim sees the push; while a move runs the body follows the sim like a climb; on a top surface the local
  walk follows the sim's parkour columns. Space checks the snapshot's stamina and sends `JumpCommand`.
- **The jump key at a face climbs it** (sneed 2026-12-07): T facing a wall, rock face or roof edge within reach (the
  way the walk heads, or the view standing still) sends `ClimbCommand` instead of jumping; with no stairs that way the sim
  starts the same climb or mantle from standing (`ParkourSystem::climbAhead`).
- A landing (roll, crouch) is placed from its drawn pose once the bones are final (`RefreshTraverseSetBack`): the hips
  go where the fall left them and the lowest joint on the ground, however far the sample's clip draws its hips off its
  root (the roll: 7.4 m back and 8.5 m up where it starts). There is no distance limit on that placing (2026-12-08: a
  4 m limit skipped it whenever one slow frame finished the landing's blend-in, so on a busy PC the roll popped 8.9 m).
- Smoke test `parkour` (`tools\smoke.ps1 -Test parkour`): vault sandbags, climb a wall, run over it and roll off, then the
  climb back the other way at 12 fps (`parkour_slow`); fails on a hips pop: over 30 cm in a frame, or for a frame slower
  than 40 fps over what a 12 m/s body (the end of a drop off a run) covers in it. A frame is judged by the longer of it
  and the frame before (the smoke may tick before the pawns move, so a hitch's movement shows a frame late).
- A slow frame's long step off the middle of a wall's top (2026-12-22): `startDrop` looked for the ground only the shortest
  carry ahead, still over the top, and refused, so the sim's body stood stuck on the wall while the player's own ran a metre
  ahead and snapped back. It now looks from the edge the run crosses (test in `ParkourTests`).
- The end of a roll or a landing hands the hips from the placed pose back to the walk over the clip's blend-out, with the
  bones already final (`LandFadeOffset`), instead of in one frame.
- Slow frames (2026-12-08): the player's local walk is swept in 10 cm pieces, so a long frame's step goes up to a face
  (its push then climbs) instead of standing still; while the sim carries the body the local place follows the sim's, so
  the walk sent when a move ends doesn't pull it back; a finished move's fading clip is placed at the weight drawn.

## More moves (sneed, 2026-11-29)

All in `ParkourMoves.cpp`, for every pawn the sim moves the same way (the player and AI):

- **Wall run**: sprinting (at least `wallRunMinSpeed`, 5.4 m/s) at a tall face at a glance (the push at 25 to 65 degrees
  off it) runs along it for up to `wallRunLengthM` (3.6 m), rising `wallRunRiseM`, and kicks off `wallRunKickM` onto
  ground it can stand on. It runs only while the face stays tall and the way beside it clear, and needs at least half
  its length. `wallRunStamina` 12.
- **Running up a wall**: a sprint straight at a face no higher than `runUpMaxM` (3.4 m) runs up it and over in one go
  (`Traverse::runUp`).
- **Slide** (`SlideCommand`, C at a sprint): `slideDistanceM` (3.4 m) along the run, slowing evenly. `clearAhead` sweeps
  the way in 5 cm steps against walls, low obstacles, tree trunks and other bodies; anything in the way stops it short
  and it ends crouched (`bumped`), never through anything.
- **Skid**: a hard turn back (more than 120 degrees) from a sprint carries on the old way `skidDistanceM` first.
- **Hang**: walking (under `climbDownMaxSpeed`) off a high edge (a drop of at least a climb) lowers the body into a hang
  from it: braced when the face under the edge is solid, a free hang when it is open. From a hang: sideways shimmies
  along the edge at `shimmySpeed`, toward the face pulls back up, away climbs down the face to the ground (braced) or lets
  go (free); a jump lets go. Hanging drains `hangStaminaPerSecond`; out of stamina or hurt, it lets go.
- **Ladders and stairs** are the climbing.md links; the ladder def says `climb.ladder`, and the snapshot's `ladder` and
  `climbUp` let Unreal play a ladder climb or stairs clip.

On screen, Mixamo clips (art step `mixamo-motions`): Diagonal Wall Run, Running Slide (cut short where a bumped slide
stops), Change Direction (the skid), Drop To Freehang / Braced Hang To Crouch backwards (into a hang), Freehang Climb /
Braced Hang To Crouch (pulling up), Climbing Down Wall, and loops for Braced Hang, Hanging Idle, Left and Right Shimmy,
Climbing Ladder (backwards going down), Walking Up The Stairs, Running Up Stairs (at a sprint) and Descending Stairs.
Each is held at the sim's moment or played as fast as the sim moves the body, with the clip's hips travel taken out so
only the sim moves the body (no sliding, no pop at the end or at the loop).

## Hard landings and full hands (sneed 2026-12-09)

- A drop from `hardFromM` (5 m) or more lands flat: no roll, `hardLandDamage` 6 + `hardLandDamagePerM` 3 per metre over
  it as blunt wounds (legs 40% each, torso 20%), then a knock-down of `hardLandDownSeconds` (2 s) and the usual slow
  get-up clip (`Sim::hardLanding`, `ParkourSystem::setHardLanding`).
- No climbing with full hands: hauling a thing (`Carrying`) or carrying a pawn (`HandCarry`) refuses a wall or ladder
  climb ("you can't climb while carrying something", `parkourHandsFull`). While climbing, the weapon in hand is holstered
  (Unreal `WeaponDrawSubsystem`, climb, mantle, hang and ladder all count).

## Art steps

`mixamo-climb` (tools/art_steps.json): Mixamo "Climbing Up Wall" (downloaded 2026-11-29 into
`assets/raw/mixamo/new/ClimbWall.fbx`, not in Git) through `mixamo_prep.py` and `MakeHumanArt -Clips -Only=ClimbWall`
to `/Game/Rim3D/Generated/Animations/Mixamo/Traversal/A_ClimbWall`. Without it a tall climb holds the catch pose while
rising.

## Not yet

- AI pawns don't climb plain walls to cross them (only the wall links of climbing.md), and don't stand on tops.
- Combat across levels from a top surface is limited to what levels.md allows.
- The clip choice is by height bands; a ledge grab mid-fall is an idea for later. The wall run plays the same clip with
  the wall on either side (no mirrored clip yet).

## The charged jump (`TraverseKind::Leap`, sneed 2026-12-23)

With the high jump talent (`talents.md`) a held jump is flown by the sim like a jump pack's leap: a thrown body's arc from the
take-off to the landing, with every step of the way tried for walls, trees and ceilings, the body's shoulders too. Running it goes as
far as the run would carry it, shorter if it can't pass or land there; standing it looks for a top up to `leapStandReachM` ahead, else goes up on the
spot. It may peak up to `leapGrabM` higher than the jump to get over or onto an edge. It lands running, or rolls, crouches or lands hard as from
any fall; `hardFrom(pawn)` is the fall rule's safe height plus the talent's metres (`falls.md`), and deep water is soft. In Unreal: the usual jump's take-off, then the fall loop.

## The late jump and running jumps off an edge (sneed 2026-12-31, "coyote time")

- **Late jump**: for .1 s (`coyoteSeconds`, ParkourRules.json) after running over an edge, the jump key still jumps. It must be a run (`climbDownMaxSpeed` or
  faster; slower people climb down and never fall). `ParkourSystem::canLateJump`; `TraverseView::lateJump` tells the game to send the key at once.
- **A jump that crosses an edge carries on**: a running jump begun up to its own length before an edge used to become a plain drop there. Now it becomes a leap
  (`edgeLeap`): the same arc goes on over the edge and lands where it comes down, on what lies up to `edgeStepUpM` higher too; a wall in the way ends it as before.
- Settings, Controls: "Late jump". Off, only the first of the two is off.
- Tests: `LateJumpTests.cpp`.
