# Walk, run and sprint

sneed, 2026-11-29. Every person moves in one of three gaits, each with its own speed and its own leg animations.

Code: `ColonySim/Gait.h`, `Private/Gait.cpp` (rules), `Sim::pawnGait`, `Sim::gaitStep`, `Sim::pawnMoveFactor` (Sim.cpp),
the stamina refill in `MeleeSystem::soulsStep` (Souls.cpp). Numbers: `data/defs/Rules/GaitRules.json`. Tests:
`Tests/GaitTests.cpp`. Unreal: `ProtagonistPawn` (keys, speed), `UProtagonistSubsystem::OnBeforeStep` (sends the gait),
`FSimPawnLocomotionNode` in `PawnAnimInstance.cpp` (the legs).

## The gaits

| Gait | Speed (share of the pawn's pace, RimWorld's MoveSpeed) | Player's key | Legs |
| --- | --- | --- | --- |
| Walk | 40% (`walkFactor`) | the ` key, on / off | the sample's walk loops and stops |
| Run | 140% (`runFactor`) | the default | its run loops and stops |
| Sprint | 210% (`sprintFactor`) | Left Shift, on / off | its sprint loops and stops |

A human's pace is 4.6 m/s, so walking is about 1.8 m/s, running 6.4 m/s and sprinting 9.7 m/s, slowed as before by
the ground, slope, load, worn weight and hunger. Turning the walk on turns the sprint off and the other way round. Both
keys carry over to the next colonist you take over. Locked on with a melee weapon, holding Left Shift still sprints off
while it is held (Elden Ring style) and doesn't flip the toggle.

## Stamina and the breather

With Elden Ring style melee on (SoulsRules `enabled`):

- **Sprinting drains 10 stamina a second** (`sprintStaminaPerSecond`) while the body really moves (faster than
  `sprintMinSpeed`, 1 m/s). Standing still with the sprint on costs nothing. No stamina comes back while sprinting.
- **The breather**: when a sprint ends, no stamina comes back for 33% (`breatherShare`) of the time spent sprinting:
  5 s of sprinting, 1.66 s of breather. Then it refills as usual (`regenSeconds`). The snapshot's `breathing` says so.
- **Out of stamina** the sprint turns into a run. The player's Left Shift turns off and must be pressed again; a sprint
  can't start on an empty bar (`SetGaitCommand` fails). An AI pawn that ran out is **winded**: it runs until half its bar
  is back (`windedRecoverShare`).

With it off, sprinting costs nothing.

The sprint key also turns off when the bar is within 1% of empty (`ProtagonistSprintEmptyShare`) or the sim is already
running the player out of breath while the key still says sprint, so it never keeps asking for a sprint on a sliver of
stamina (sneed 2026-11-30: "so it doesn't perma drain it").

## AI pawns

The same gaits, chosen by what they do:

- **Sprint** (210%): fighters fleeing, falling back, pushing in or charging into melee, carrying a downed friend; colonists
  rescuing a downed colonist or beating out a fire (`Sim::pawnWantsSprint`, the old `pawnSprinting` cases in
  [controls.md](controls.md)). It drains stamina like the player's.
- **Run** (140%): a fighter that knows of an enemy.
- **Everyday** (`aiEverydayFactor`, 100%): work, hauling, going to bed, visitors and traders. This stays RimWorld's pace,
  so the colony's work speed doesn't change.

The legs walk below `aiWalkBelow` (2.6 m/s) and run above it, unless sprinting. Animals keep their own speeds.

## Shooting slows you down

sneed, 2026-12-28. A tick box on Settings > Controls, off by default, for the colonist you play, in first and third person.

- Every shot of your own gun, bow or launcher brings you down to 25% of your **running** pace (35% of the pace, a little
  under a walk). Walking and sprinting come down to the same pace, so walking is not slowed twice. Two sliders: how much
  slower (10 to 95%, 75% by default) and how long after the last shot (0.1 to 2 seconds, 0.4 by default).
- With an automatic weapon the pause between two bursts is still shooting while the trigger is held; reloading and an empty
  weapon end it. Drawing a bow without letting go doesn't slow you.
- A sprint is interrupted, not switched off: it goes on after the delay. Meanwhile no stamina is spent on it.
- Grenades, spells and the guns of what you ride don't count.

Unreal only (`AProtagonistPawn::NoteOwnShot`, `KeepShotSlow`, `Move`), since the player's pace is chosen there; the sim is
sent the walk gait meanwhile, so the legs walk. Smoke `firstperson`, phase `firstperson_shotslow` (only writes its numbers down so far).

## Footwork on screen

- **The legs follow the gait.** Motion matching searches only the gait's databases (`PawnGaitOfName`: walk, run or sprint
  loops and stops) and never keeps a clip of another gait (`PawnMotionClipBanned`). For a repeating stride, the play rate is the actual ground speed divided by the
  animation's root distance per second scaled by the pawn's height, clamped to 0.25?2.5 times. Ground speed comes from the actor's horizontal
  displacement after smoothing, divided by elapsed game time. That covers strafing, backing up and separation
  from other fighters even when the mover reports zero. Starts and stops still use motion matching. During
  a push the legs respond faster and follow the push instead of a route the pawn was following before the hit.
- **The top acts on its own.** Holding a weapon, a raised shield or block and swings play on the upper body over the
  gait's legs (docs/design/body-motion.md "Upper-body clips"), so the guard stays up through a walk and the sword stays
  down through a sprint.
- **Attack steps, dives and pushes** move the whole body in the sim with collision sweeps ([body-motion.md](body-motion.md)),
  never through anyone; a full stagger plays its own steps. Added travel uses the gait underneath the upper body.

## Crouching (C)

C crouches and stands (the sim's `SetStanceCommand`; sneed 2026-11-30: "crouch doesn't seem to do anything"): it always
changed the sim's stance (stealth, cover, footstep sound), and now the body shows it. A crouching pawn's animation gait
is **crouch (3)**: standing still it plays the sample's crouched idle loop (`M_Neutral_Crouch_Idle_Loop`, feet planted
like any idle), moving it motion-matches the sample's `PSD_Dense_Crouch_Walk_Loops` / `_Stops`. Only up to
`PawnCrouchWalkMaxSpeed` (2.6 m/s): a fighter the sim keeps crouched while it runs between covers keeps its run legs. The
player moves at the walk's share (40%) while crouched; turning the sprint on stands up first, and crouching turns the
sprint key off. At a sprint C still slides (parkour.md).

## Keys (2026-11-29)

The ` key walks / runs (it was the Unreal console key: the console moved to Insert in `DefaultInput.ini`), Left Shift
sprints, **Space dives** (the roll, was the mouse wheel click), **T jumps** (was Space), **V locks on** (was T), the wheel
click is the melee thrust (its own thread). All rebindable on Settings > Controls; a key still saved on its old default
moves to the new one.
