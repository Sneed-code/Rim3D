# Body motion: clips that really move the body

sneed (2026-11-16): "when an animation occurs it restores the pawn's location before it started ... it is critical
this does not happen. When an animation occurs it physically moves its body in real time with real collisions, so it
can't clip stuff and it actually moves." This is the system for that, for every pawn and animal.

Code: `ColonySim/BodyMotion.h`, `Private/BodyMotion.cpp` (the system, owned by `CombatSystem::motion()` and stepped
with combat). Tests: `Tests/BodyMotionTests.cpp`. Data: `data/defs/MotionClips/` (one def per clip, made on the PC),
`Rules/MotionRules.json`, the style lists in `Rules/MeleeRules.json`.

## Why bodies snapped back

The sim decides where a pawn is; Unreal draws it there and plays animations on top with root motion dropped
([pawns.md](pawns.md)). Our Mixamo clips carry their travel in the hips, not in a root bone. So a stagger or a roll
moved the drawn body away from the pawn, and when the clip blended out the body came back to the pawn, which had
never moved. The creator's fight demo did the same with its own offsets.

## The rule

**The sim moves the body along the clip's own path. Nothing remembers where the clip started.**

1. **The path is data.** A `MotionClips` def holds a clip's root path: at 30 samples a second, how far the body has
   gone forward and to its right (metres, for a 1.80 m man) and how far it has turned right (degrees), all in the
   frame the body faced when the clip began. `hitSeconds` marks an attack's blow, `keepWhenDown` lets a knockdown go
   on while the pawn is down. The `MotionClips` commandlet on the PC measures this from the very animation Unreal
   plays (pelvis travel on the ground, moved into the root bone so the clip plays in place) and writes the def.
2. **A pawn in a clip has a `BodyMotion`.** Each step the system takes the next stretch of the path, scales it by
   the body's height, turns it into the world by the facing the clip began with, and **sweeps** the body along it.
3. **The sweep** (`BodyMotionSystem::sweep`) moves in pieces of 5 cm:
   - **Ground it can't stand on** (walls, rock, cliffs, deep water, the map's edge): the piece is tried whole, then
     along each axis (sliding along the wall), else the body stops. Between walls a body is as wide as the pathfinder
     thinks (0.3 m radius), so a clip can never leave a body where no path gets it out.
   - **Other standing bodies**: a body's radius is 0.25 m times the root of its body size (a man 0.25, an elephant
     0.5). Where two overlap, the other is shoved out by the share its weight allows
     (`mine / (mine + theirs)`, by body size) as far as its own ground lets it, and the mover is pushed back by the
     rest. So a man shoves a man half way, bounces off an elephant, and an elephant walks a man backwards. Bodies on
     the ground (downed, knocked down, prone) are stepped over.
   - Motion lost against something is **lost**: the body doesn't catch up later.
4. **When the clip ends the component is removed.** The body is where the sweep left it.
5. While a clip has the body, steering and the player's walking are ignored (`MovementSystem`, `DirectMoveCommand`),
   except for the player's own swings, which leave the feet free (below).

Unreal reads `motionClip`, `motionTime` and `motionRate` from the snapshot and plays that clip at
that time, root motion dropped. The actor follows the sim, which follows the same path, so feet stay planted. Where the sim
carries a fighter further or less far than its clip walks, the feet hold and step (`melee-feet.md`). If the
sim was stopped by a wall the body stops there and the clip plays on against it.

## What uses it

| Move | Clip (MotionRules) | Without a clip def |
| --- | --- | --- |
| Dodge roll (`CombatSystem::dodgeRoll`) | `rollClip`, stretched over start-up + roll + recovery | a push of `dodgeRoll.distance` over the rolling steps |
| Sidestep (`MeleeSystem::sidestep`) | `sidestepClip.left/right` | a push of `sidestepMetres` (0.7) over `sidestepSteps` (9) |
| Stagger by a blow by hand (`CombatSystem::stagger`, `HitFrom::blow`) | `staggerClip.back/forward/left/right`, by the way the blow throws the body seen from the body (the measured ones stumble about 0.9 to 1.2 m) | a push of `staggerMetres` (0.5) away from it |
| Stagger by a bullet | `flinchClip.*`: the stagger animations cut to their first 0.3 s, about 0.35 to 0.45 m (sneed 2026-11-27: shot people, head shots most of all, reel; the stance arms stay on the gun, `UpperArmsKept`) | nothing |
| Knockdown by poise (`CombatSystem::jolt`) | `knockdownClip.*` | a push of `knockdownMetres` (1.0) |
| Getting up after a knockdown or a blast (`CombatSystem::step`) | `getUpClip` over `getUpSeconds` (4.2), starting when the time down **and** the fall's clip are both over, the body turned by `getUpTurn.<side>` (the way it fell: the get-up clip starts lying head ahead of its facing, the knockdowns end with the head behind, ahead, left and right, measured by `-run=MotionClips -Pose=`, so back 180, left -90, right 90); still `KnockedDown` (`gettingUp`) until the clip ends, so it can't act, but no longer drawn lying (sneed 2026-11-27: they snapped back up) | stands at once |
| Blast (`CombatSystem::explode`) | a person: the knockdown clip for the way it is thrown, its path stretched (up to 4x) to land `knockbackMetres` (3) x share away (sneed 2026-11-22, `blastThrow`) | a push of the blast's knockback over `blastSteps` (12) |
| Melee swing (`MeleeSystem::attack`) | one of the weapon style's attack clips (the player's: upper body, free feet) | no body movement |

Animals have no human clips: they always get the plain push, shorter the bigger they are (divided by the root of
their body size). Until the PC step has written the clip defs, people get the plain pushes too.

## Upper-body clips and the player's free feet

sneed (2026-11-18): "when I swing a melee weapon ... every fraction of a second it resets my position if I try to
move while meleeing. It's critical I can move while meleeing", and, the third time of asking, "when people are hit
and staggered they just slide in the stagger animation, their legs need to work, can you make one part of the body
do it while the other is separate?"

Why it happened: a swing's clip took the whole body, so the sim ignored the player's walking for the swing's second
or so while Unreal's own body (`AProtagonistPawn`) kept walking; once the two were a metre apart Unreal snapped back to
the sim. A stagger played the clip on the whole body while the sim's sweep (shortened by bodies and walls) carried it:
the clip's steps and the body's real travel didn't match, so it slid.

The fix splits the body at `spine_01`:

- `BodyMotion::upper`: the clip is drawn on the chest, arms and head only. Staggers and flinches (`throwBody`, not
  knockdowns) and the player's swings set it. The legs and hips are the walk's, driven by how the body really moves:
  the sim still carries a staggered body along the clip's path and reports that speed (`vx`, `vy`), so the legs step
  backwards or sideways through the stumble. The snapshot says so (`motionUpper`).
- `BodyMotion::freeFeet`: the player's own swing at someone standing (`MeleeSystem::attack`, `m.player && !m.low`).
  The clip doesn't move the body at all; `DirectMoveCommand` keeps working (`BodyMotionSystem::holdsBody` is false),
  so the player walks, strafes and backs off while the arms swing. Its blow reaches as far as the clip's step would
  have taken it (`set.lunge` added to the strike's reach), so swings land as before. A downward blow at a body on the
  ground (a stomp, an overhead smash) stays a whole-body clip. Snapshot: `motionFreeFeet`.
- Unreal: `USimPawnAnimInstance::UpperBodySlot` ("UpperBody") is a second montage slot over the default one; its node
  (`FSimPawnUpperSlotNode`) keeps the pose under it for the hips and legs, turns `spine_01` to the clip's chest
  direction in mesh space and takes every bone above. `ASimPawnActor::UpdateMotionClip` plays upper clips there with
  no set-back (the hips are the walk's). While a clip or a lock-on holds the facing, the walk's predicted trajectory
  keeps that facing (`bHoldFacing`), so motion matching picks backward and sideways steps instead of turning.
- While a clip that holds the body plays on the player (a stagger, a knockdown), Unreal's own body is put where the
  sim's is every frame, so nothing snaps back when it ends.

## Bodies block the player

sneed (2026-11-18): "enemies should have physical collision so I can't run through them." The player's walking
(both `DirectMoveCommand` and Unreal's own walking) stops against standing bodies: `BodyMotionSystem::bodiesClear`
refuses a move that brings it closer into another standing body than the two radii, slides along it as walls do, and
always allows a move out of an overlap. Bodies on the ground are stepped over. Nobody is shoved by walking.

## Fast melee

sneed: "all attacks should be fast, vicious, and sped up for higher speeds."

- A weapon has a **style** (`MeleeRules.weaponStyle`: Club, OneHand, TwoHand; fists are Unarmed) and a style has a
  list of attack clips (`styleAttacks`).
- A clip is **left out** if it is longer than `maxAttackClipSeconds` (1.6), its blow comes later than
  `maxAttackHitSeconds` (0.8), or it carries the body further than `maxAttackTravel` (0.8 m: a running charge like
  the 2.4 m sword lunge would run past the target). The six-second club flourish and the spins can never be picked in a fight.
- A swing picks one of the remaining clips (by the swing's seed) and plays it so that the clip's blow lands exactly
  on the sim's hit step (`playTimed`). The sim's wind-up already shortens with Melee skill, traits and light armour,
  so a faster fighter plays the same clip faster; the rest of the clip runs at the same rate and is over well inside
  the recovery.
- The clip's step forward moves the body through the sweep, so a lunge into a wall or a body stops there.

## How close fighters stand

sneed: "pawns need to be closer depending on size and weapon ... automatically."

`MeleeSystem::engageDistance(pawn, target)` is the distance between centres from which a swing lands:

- the weapon's reach (`weaponReach`, or the body's), scaled by the attacker's height (`reachHeightFollow` 0.5: the
  arm grows with the body, the weapon doesn't);
- plus how much a big target's body sticks out past a man's (its body radius minus a man's): a fighter stops at an
  elephant's flank, not a reach away from its middle;
- plus the least step forward its attack clips take before the blow.

`inReach` and the charging fighter's stopping distance use it. The blow itself is still a traced line (and, for
cuts and blunt blows, its arc of ±30°) from the body as it stands at the hit moment, so reach stays physical.

## Left and right

A path's "right" is the pawn's own right as the game draws it. Unreal looks down on the map with +y to the right of
+x, so the right of a facing (x, y) is (-y, x). (The gun kick's "side" in `Combat.cpp` uses the other sense.)

## A side effect fixed: two hurt sides that both backed off

Bodies thrown about changed how fights unfold, and one test fight ended with all six fighters badly hurt, all
falling back, and nobody moving again. `FighterSystem` now lets a badly hurt fighter back off only from enemies
that are pressing it (an enemy that is itself falling back doesn't count), or to patch a bad bleed.

## Deterministic

Paths are plain sums and linear interpolation. Turning uses a polynomial sine and cosine written out in the code
(`motionSinCos`), not the C library's, so Linux and Windows give the same bits. Bodies are gathered and moved in
entity order. `BodyMotion` is saved (section `motion`) and hashed.

## Settling (sneed, 2026-12-10)

sneed: "how can we fix the animation reset issue once and for all as a universal rule so no matter what happens a pawn's
animation never resets, it just has a default return to stance, natural, fluid ... what if they are in a weird position,
sitting, upside down, getting up, knocked over?" Every earlier fix mended one clip's ending. This is one layer that every
body's animation goes through, whatever plays:

- **The settle layer** (`FSimPawnSettleNode`, `PawnSettle.h`), in the animation graph between the montage slots and the
  hit layer. Whenever what plays underneath changes, the body goes on from the pose it is really in, moving as it was
  moving, and eases into what plays now: *dead blending*. The last pose is carried on by each joint's own speed, the
  speed halving every `Pawns.SettleHalfLife` (0.08 s), and faded out under the new animation on a smooth curve. The
  animation underneath is never held back or restarted, only faded in, so a blow still lands on its step.
- **What starts a settle**: any montage (whole body or upper body) ending with nothing after it, `Pawns.SettleEnd`
  0.45 s into the stance (feet planted by the hit layer's foot holds, which act on top); the actor asking (`USimPawnAnimInstance::RequestSettle`).
- **Jumps from anywhere are caught too**: a joint of the trunk, limbs or head turning more than `Pawns.SettlePopDegrees`
  (10, plus a share for slow frames) past where its own speed would take it in one frame starts a 0.3 s settle; the hips
  landing more than `Pawns.SettlePlaceCm` (4 cm plus 3 m/s of the frame's time) off their line in the world (a set-back
  dropped, a snap onto the sim's place, a landing pop) starts a `Pawns.SettlePlaceSeconds` (0.35 s) settle, so the body
  travels over instead of jumping. Teleports (over 2.5 m) and ragdolls are left alone. `Pawns.Settle 0` turns the layer
  off to compare.
- **The travel over the ground is never held**: the root's and hips' sideways and forward place always come from the
  clip, since the actor places the mesh from the clip's own hips travel (`MotionSetBack`); only height and every turn
  are eased. (PC tests 2 and 3, 2026-12-11/12: a held travel was laid on top of the new place and a roll's end threw
  the body 1.5-2 m on.) A clip starting is left to the montage's own blend in (`Pawns.SettleStart` 0; on top of it
  the jump's landing floated 18-22 cm).
- **Lying, sitting, upside down, knocked over**: a ragdoll that ends (woken, put down) keeps the pose the physics left it
  in and eases it out under the animation over 0.8 s (`StopRagdoll`, the punt's recovery made general), with the root
  carrying where the body really lay. The way it lies (on its back, front, left or right side, from the hips and spine in
  the world: `PawnLyingSide`) picks the get-up drawn: the sim's get-up is replaced by Motion_GetUpBack, Front, Left or
  Right, stretched over the sim's time (`UpdateMotionClip`). The sim now makes a pawn that comes round from being downed
  lie a step and then get up with the get-up clip (`KnockedDown`, as a knocked-down pawn does) instead of standing at
  once, so there is always a real get-up to rise through.
- **Tests**: the `motion` smoke follows the hips, head and feet of every clip (a roll, staggers, a sidestep, a dodge,
  two knockdowns, a weapon blow, three punches) for pops (`FSmokePopMeter`: how far a bone lands from where its own speed
  would take it in one frame) and fails over 8 cm in the 0.6 s after a clip ends or 15 cm during it; its new `wake` phase
  knocks the colonist out, brings it round and fails on any 10 cm pop from the moment the ragdoll ends. The `jump` smoke
  fails on an 8 cm pop in the second after the landing. Each phase notes what the settle layer caught. Sim test: "a
  downed pawn that comes round gets up with the get-up clip".

## The no-pop rule (sneed, 2026-12-14)

sneed: "the universal rule: fluid motion, no resets ... make a rule that forces this". Two halves, one in the game and
one in the tests:

- **In the game, every body** goes through the settle layer above. New: the **gap carry** (`Pawns.SettleGap`, on). When
  the hips land more than `Pawns.SettlePlaceCm` off their line in the world, the jump is taken back out at once and
  eased away over `Pawns.SettlePlaceSeconds` (0.35 s) by moving the whole body (the root), so it glides over instead of
  jumping; at most 1 m is carried (more is a teleport and shows). It stays off while the actor places the body from its
  own pose (a fall's landing, a parkour warp: `bPlacedFromPose`), which would undo it.
- **In the tests, every smoke test** (only written down until a PC round shows it good: `docs/setup/record-only-checks.md`): each frame of every phase's measuring, the controlled colonist's drawn hips, head
  and feet are checked (`USmokeTestSubsystem::PopGuardFrame`, `FSmokePopMeter`). A bone that lands further from where
  its own speed would take it than **8 cm plus what a 2.5 g change of speed gives over the frame** (8.7 cm at 60 fps,
  10.8 at 30; `FSmokePopMeter::Allowed`) fails the phase: "the no-pop rule: the controlled colonist's ... jumped". Long
  frames (a screenshot, a hitch, over 50 ms), teleports (the actor 1.5 m off in a frame) and ragdolls measure nothing.
  Every phase's result has `popWorstCm` and `popWorstShare` (over 1 is a break). A phase that moves the body on purpose
  turns it off with its reason (`FPhase::PopGuardOff`); nothing turns it off today.
- **So the rule binds every change**: any new clip, move or transition the player's colonist can do should be in a
  smoke phase, and that phase then fails on a pop without anyone writing a check for it. The `jump` smoke covers every
  landing: jumps standing, walking, running and sprinting, and falls (`ParkourSystem::runOffFrom`): light (1 m), crouched
  (3 m let go), a roll at a run (4 m/s) and a sprint (6.5 m/s), and flat from 6 m (down, the get-up).
- **Landings** (2026-12-14): a standing jump's landing clip blends in over the last `PawnJumpLandLead` (0.2 s) of the
  fall (it was 0.05 s: the fall pose snapped into the crouch); a fall's landing (roll, crouch) blends in over
  `Pawns.LandBlendIn` (0.15 s, was 0.08); a parkour move's leftover warp eases out over `Pawns.TraverseEaseOut` (0.12 s,
  was 0.06). The jump smoke had played the standing landing for its run and sprint: a colonist stood in the run line.

## Being hit while moving (2026-12-14)

An ordinary hit leaves both animation clocks running. The hit layer adds the directional lean at the waist after
settling, so it works over a swing without rotating the planted legs. The struck part still recoils separately.
A small cosmetic reaction starts easing away after 0.25 s. A shot during a swing never starts a competing
montage. The longer stagger on a poise or guard break uses the measured whole-body step. Left and right trims
start on sample 2, matching the path the commandlet measured. Previously they started half a frame early.

Walking legs also carry extra distance under an advancing cut, a running blow, the drag after a thrust and a
pull into an execution. The body stays under sim control. A handover between slots blends from the current time
even when both play the same clip. The execution hold and the pause on the blade remain deliberate.

The ragdoll side is checked once on entering a get-up. The three-second freshness limit no longer changes the
animation partway through a 4.2 s wake-up. A different get-up has a different path. From 40% to 70% through
the rise, ease into the difference between their remaining paths. The feet can finish on the selected side's
own steps. The offset reaches zero at the end, so the body finishes at the sim position.

A work pose gives way when pushed or walking. Most work and chair approaches already use the normal path
right up to arrival. Hands-on work skips walking because the player is already in reach. Hands-on sleep puts
the sim in the reserved bed immediately for the night skip. If visible, the drawn pawn walks the gap at
1.8 m/s before lying down. A carried body is already off its feet and still follows the carrier.

## What is in the hand (sneed, 2027-01-02)

"whenever someone does something a rule system exists to ensure seamless restored motion ... even if they are disturbed": for the things
people hold that is `Carried.h`, one rule for all of them, drawn by `UCarriedThingsSubsystem`. Nothing appears in a hand or vanishes from
it in sight.

- A motion names its things (`things`, `partnerThings` in Motions): which hand, from when to when in the clip, where it comes from (`source`:
  belt, goods, ground, partner) and where it goes (`end`). How each is held, lies and falls stands in WorkTools `motionTools`.
- Small things glide out of the belt or a pile and back while they grow or shrink; big ones are lifted from where they lie and set down.
- Calm end: put away. Called off in a hurry: big things are dropped, small ones put away on the run. Hit, thrown down, called to arms:
  everything falls from where it is, bounces, turns onto its side and lies there until nobody has looked for a while.
- From hand to hand (`partner`): the receiver takes it where the giver has it. Lifted by two (`shared`): it hangs between the hands of both.
  A scroll is as wide as its reader holds it (`wideCm`). Three balls fly by the throws marked in the clip.
- **Hands on heavy things** (sneed, 2027-01-02: "lifting a chest or heavy object with another"): a thing says where hands take hold of it
  (`grip` in `motionTools`: `x` or `y` to its ends, `z`, `bar` for a handle, `spread` between the two hands of one end when two share it).
  `carried::Gripper` brings both hands of everybody who carries it there, whatever the clip was filmed with and whoever plays it. A handle is
  closed round. A box without one is held near the top of its sides while bent down, and by its lower edge from there up. It eases in before the
  thing is taken up and out after it is set down. The thing hangs by the clip's own hands (`GetClipHand`), never by the drawn ones, or it would creep.
  A new heavy thing needs only its `grip` row. CarriedTests measure the gap on small to big bodies (under 2 cm); the smoke records `townHandToGripCm`.
- A flute's mouth hole sits at the lips, level to the right, and the hands follow it.
- A piece of the town that is lifted (`lifts`, the chest) is hidden where it stood and stands there again when it is set down.
- Work tools, smokes and bottles (`UWorkToolSubsystem`) come out and go away by the same rule (`TakeOut`, `LetGo`).
- `touches` with `given: true` are set by hand and kept by `find_touches.py`; when all of a motion's are, the distance (`apart`) is, too.

## What the tests guard

`BodyMotionTests.cpp`: a clip takes the body exactly along its path and for ten seconds afterwards nothing brings it
back; rolls in all eight directions end 4 m away and stay; walls stop bodies and no step ever leaves a body inside
one; bodies never pass through each other (equal bodies shoved, heavy ones stop you); staggers throw the body away
from the blow and it stays thrown; a swing plays a short clip timed to the hit and never the long one; engage
distance follows height, weapon and target size; a motion survives save and load.

## The measured clips (PC, 2026-11-17)

`assets/motion_clips.json` lists 26 Mixamo clips with their trims; `-run=MotionClips` wrote
`data/defs/MotionClips/MotionClips.json` from them (`-List` and `-Trace=A_Name` show travel and hand speed, which is
how the trims and hit times were chosen). Roll 3.6 m in 1.55 s; sidesteps about 1 m in 0.4 s; staggers 0.9 to 1.2 m;
knockdowns (death falls that end lying) about 1 m; club, one-hand and two-hand attacks of 1.0 to 1.5 s with the blow
at 0.47 to 0.63 s. Fists have three punches (Mixamo singles Lead Jab, Cross Punch and Hook Punch, category
Fighting), each trimmed to 0.8 s with the blow at 0.32 to 0.37 s and at most 0.43 m of hip travel; the jab is thrown
with the left (lead) hand, so its blow is set by hand at the left arm's full stretch.

The dodge roll's distance now comes from its clip (3.6 m for a 1.80 m body), not from `dodgeRoll.distance`, which
only the plain push uses; the clip is spread over start-up, roll and recovery, so the body leans in during start-up.

Unreal (`ASimPawnActor::UpdateMotionClip`): plays the clip as a montage at the sim's `motionTime` and sets the mesh
back by the drawn pelvis's own travel (read from the animation, times the montage's blend weight), so the hips sit on
the sim position through blend-in and blend-out. The set-back reads the montage's moment and weight as they are when
the pawns update (after the bodies' animation has moved on for the frame), which is what that frame draws. A clip that
falls behind the sim after an execution hold plays faster until it is back, so an attack's blow still lands on
its step. The actor keeps the sim's facing while a clip plays. The smoke test `motion` (`tools\smoke.ps1 -Test
motion`) reads pelvis against actor at the end of every frame, as drawn (its own tick runs before the pawns'): within
1 cm while a clip plays; in the 0.3 s after, up to about 10 cm, which is the pawn's walk pose as it turns back to its
post, not the clip.

## Next

- **PC:** weapons in the hand follow `hand_r` during a clip (now they stay in the ready pose while the arms swing)
  and holstered guns follow the spine; separate get-ups for face-up and
  face-down (`getUpTurn` per side until then); the creator's fight demo moving its people the same way.
- **World:** tree trunks as solid posts, plant and swamp slow-down, loose props shoved by weight, foliage bending.
