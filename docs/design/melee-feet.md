# Melee: feet that hold, room for the blow

Goal (sneed, 2026-12-24): melee as good as Elden Ring's: fluid, heavy, no jank. The clips themselves are real mocap and
hold up; what looked wrong came from how the sim carries a body under them. Films and numbers: `melee-film.md`.

## Planted feet

The sim moves a fighter further, less far or another way than its clip walks: the step into a blow, the push of one
taken, a foe or a wall in the way. That used to be drawn either as a glide (whole body) or as a walk cycle under a
sword blow (upper body), which takes the hips' drive out of the blow. Now the clip keeps the whole body
(`SoulsRules.plantedFootwork`) and one cosmetic rule, `ColonySim/FootPlant.h`, looks after the feet:

- A foot that is down stays where it came down. On the ball with the heel up, the ball stays and the ankle swings over.
- Once the body has gone on from it by 5 to 15% of the leg (the faster the sooner), the foot takes a real step after it:
  lifted, swung, set down a little ahead. One foot at a time, the furthest behind first.
- One foot always carries the body, unless the clip leaps (both feet over 9% of the leg up).
- The hips sink a little over a long stride (11% of the leg at most) so both legs reach.
- A knee points the way the clip has it, swung over with the leg, toward the toes when the clip's leg is straight. It
  never folds back.
- "Down" is measured from the body's own rest pose, so it holds for every size and shoe.

Unreal: `FSimPawnHitLayerNode::PlantFight` in `PawnAnimInstance.cpp`, on for attacks, dodges, sidesteps, flinches and
staggers on the ground (`bPlantFeet`); never for rolls, falls, get-ups, jumps. A running lunge (`soulsLungeCarry`) keeps
its run, the walk to a downed foe keeps its walk, and a bullet's flinch stays an upper-body clip.

## Room for the blow

Fighters stopped 0.9 m apart whatever the move, so most blows landed with the fists in the other's chest and the blade
behind them. Each attack now stops `blowRoom` (0.45 m) beyond where its clip has the hands at the hit, so the blade
meets the body. Never nearer than `fightRoom` (the thrust: `thrustRoom`), never past reach less `idealInset`. The hands
are measured from the clips: `python3 tools/melee/hands.py --write` makes `data/defs/Rules/BlowReach.json`. **Run it after
changing an attack clip or its `hitSeconds`.** A clip not listed keeps the old room.

**One rule for every blow** (second pass, same day): it holds for each blow of a string, strong attacks, running and
jumping ones, on every weapon. What counts as "the hands" is whatever is furthest forward at the hit, a stepped-out foot
or knee too. While the attacker gets up again it never walks the weapon into the body: `after` in `BlowReach.json` is how
far out the weapon still hangs low after the hit, and the attacker keeps that plus `blowRoom` (thrusts excepted, the
blade is in the body). A staggered body reels clear of it as well, in strides at most `pushClearMost` times as long.

A moveset can ask for more room (`blowRoom`: the hammer 0.7, so its head and not its handle meets the body; the spear
0.75) and for a longer shove by a string's last blow (`stringLastPush`), so a big weapon isn't left in the other's face.

**Running blows** keep the same room: they brake into it at `lungeBrake` and finish the stride they are in once their line
is fixed. Before, they slowed to a stop there and missed by a hand's width.

**Finishers** (riposte, backstab): the run-through goes in up to the hilt; it stood 0.65 m off with the fists in the body.
The fighter AI starts its blows from no nearer than its first blow's room (`firstBlowRoom`).

**Reactions**: a flinch stuns for 12 steps, but its recording is a second long. Unreal lets it play on while it fades
(`PawnMotionReactSettle`, 0.5 s); anything the body does next takes over at once.

## Fists

Bare fists have a moveset too ("Fists"): jab, cross and hook from mocap, a hook as strong attack, whole body, feet
planted. They keep the old rules' weakness, step in at a foe and stay on the spot when there is nobody. The classic punch
stays in the code only for games with the souls rules off.

## The spear

It was the last weapon on the old swing: one thrust at nearly three times its real pace, stopped dead after the hit, and
follow-ups fell short of a body the first had driven back (1 of 4 landed in the test duel). It now has a moveset: three
thrusts at a person's pace that step in and follow through, struck with the point (its own `blowRoom` 0.75), the deep
thrust as strong attack, a leaping one from a run or jump.

## Tests

`Tests/FootPlantTests.cpp` (no slide, no snap, one foot at a time, any frame rate, knees), `TwoHandStringTests.cpp`
(whole-body footwork, room, the spear's string).
