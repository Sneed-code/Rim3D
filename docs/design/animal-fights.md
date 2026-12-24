# Animal fights (predators, prey, manhunters)

Code: `ColonySim/Animals.h`, `Private/AnimalFights.cpp` (the `AnimalSystem`'s fight half). Tests:
`Tests/AnimalFightTests.cpp`. Rules: `data/defs/Rules/AnimalRules.json` (all ours except
`meatNutrition`). Stage 2 task N5. It stands on animal life ([animal-life.md](animal-life.md)), melee
([melee.md](melee.md)) and the fighter AI ([fighters.md](fighters.md)).

## What changed in the rest of the sim

- **Animals have hitboxes** (`Hitboxes/AnimalHitboxes.json`, ours): five four-legged sizes (tiny to
  huge) and one bird, each with standing, crouching and lying shapes, picked by the animal def's
  `race.hitboxes`. Before this a bullet flew through an animal. The shapes are not scaled for babies.
- **An animal's teeth and claws** reach `animalReachBase` + `animalReachPerRoot` x the root of its body
  size from its centre (wolf 1.03 m, deer 1.09, bear 1.3; `MeleeRules`, ours). Pawns keep about a metre
  apart, so the human 0.85 m would never touch.
- **Temper.** `Animal::temper` is `Calm`, `Hunting` (a predator after a pawn), `Revenge` (fighting back
  at whoever hurt it) or `Manhunter`. Anything but Calm is an **enemy to the fighter AI** and to the
  colony alarm: drafted colonists and called-up defenders shoot it and the alarm sounds. Calm animals
  are still nobody's enemy. `AnimalSystem::hostile`, and the snapshot's `animalTemper` and `animalMode`.
  This holds for **the colony's own animals** too (C25): one gone mad counts as wild (`kWildFaction`) to the fighter
  AI and the alarm, and is not one of the colony's watchers. Before, a tamed squirrel gone mad was "on the colony's
  side": no alarm, and it bit a colonist in bed to death beside an armed friend (year run, seed 42).
- **Combat tells the animals.** `CombatSystem::setHurtHook` is called when a bullet or a blow hurts a
  pawn; `AnimalSystem::hurt(victim, attacker)` answers it at once. After each step `Sim` gives the
  step's events to `AnimalSystem::scare`.

## Hurt

`hurt` wakes the animal, and its herd mates within `herdAlert` (20 m) that are calm and not predators
run from the attacker. Then, by who hurt it:

- **An animal** (a predator's bite): prey runs. A predator bitten by another does not.
- **A tame animal** hurt by a pawn: nothing, it never turns on its people.
- **A pawn**, wild animal: it **turns manhunter** with a chance by kind: `manhunterChanceFlagged` 0.5
  for `race.manhunterOnDamage` (the boar), `manhunterChancePredator` 0.2, `manhunterChanceOther` 0.02.
  Otherwise a predator or a tusker takes **revenge**: it chases the one who hurt it for
  `revengeSteps` (300) and stops sooner if that pawn goes down or dies. Anything else **runs**.
- A manhunter stays one for `manhunterSteps` (7200, two game hours). It picks the nearest colonist it
  can see within `manhunterSight` (45 m), able ones before downed, and keeps at it until the pawn is
  dead (it does not stop at a downed pawn). With nobody in sight it goes about its day, looking again
  every few steps. It walks straight lines like every animal (N1), so a colonist in a closed
  room is safe until pathing for animals arrives.
- With something in its way (animals charge in straight lines) a manhunter runs 3 to 14 m to one side of the line and looks
  again from there (`goRound`, ours), so it gets round walls and trees.
- `AnimalSystem::enrage(animal, temper, target)` sets any of this by hand. **T3 (manhunter pack, mad
  animal) uses it**, and a failed taming (N3) can too.

## Running from a fight

Calm animals within `scareRadius` (22 m) of a **shot, a blow that hit a pawn, or an explosion** run
(`stats.scares`): 20 m straight away, trying turns of 45 degrees up to the way back if a wall is in
the way, at full speed for at most `fleeSteps` (240). Predators, animals a handler holds, hauling
animals and animals already fighting or running are left out. Tame animals run too and walk home after.

## Predators

A wild predator (`race.predator`: wolf, bear, cougar) now gets hungry like a grazer. Under
`predatorHungryBelow` (40% of its food) and not before `huntAfter`, at its next decision, it looks
within `huntRadius` (35 m) for:

- **Prey animals**: not predators, wild or tame, up to `preyMaxRatio` (1.5, ours) x the predator's
  body size, with a straight way to them. A wolf (0.9) takes deer, boar, alpaca and hare; a bear (1.8)
  takes muffalo.
- **Lone colonists**: a player pawn of such a size with no other able colonist within `loneRadius`
  (10 m). Hunting a colonist sets the temper to `Hunting`, hunting an animal leaves it Calm (the
  colony does not care).

The nearest is chased at full speed. The prey runs from it (80% of its top speed, `preyFleeSpeed`)
and its herd with it. When the predator is in reach, **the prey freezes in the jaws** (`Seized`,
90 steps, renewed while the predator keeps at it): a fleeing target would otherwise always dodge the
strike. The predator bites through melee (F8: wind-up, strike line against the new hitboxes, armor,
health). A chase that has not caught its prey within `huntChaseSteps` (1200) or has lost it by 60 m is
dropped and the predator waits `huntCooldown` (900) before looking again, or `huntLook` (300) if there
was nothing to hunt.

A kill (`stats.kills`) is walked to and eaten for `gorgeSteps` (240): it eats what it can hold (the corpse stays until 90 % is gone, [wildlife.md](wildlife.md)) and the
predator gains the meat as nutrition (`race.meatAmount` x 0.05, RimWorld's raw meat). Wild animals
still do not starve, so a hungry predator hunts again and again.

## The raptors and the T-rex

How they attack, roar, sleep and die (2026-12-22). Any animal can have the same: it is all data and clip names.

- **Roar** (`AnimalMode::Roar`): one that turns on a person more than `roarBeyond` (7 m, ours) away first stands, faces them and
  roars for `race.roarSteps` (ours: as long as the clip, 43 steps for the raptors, 81 for the T-rex), then charges. Being hurt
  again cuts it short. Not at prey, not when already chasing, not the young, never with a rider on its back.
- **Reach**: `race.reach` (ours, metres) is where the mouth is when the jaws shut, measured on the model at its size in the game:
  raptor 2.0, utahraptor 2.8, T-rex 3.6 (its body size adds about a metre more). The size rule alone had the victim standing
  under its belly. A young one's is shorter with its size.
- **Blows land with the jaw**: `strikeAt` in `assets/animal_art.json` is the second in each clip where the jaws shut or the claws
  hit; the clip is paced so that this moment comes on the sim's hit step. `strikes` picks the clip by the tool it uses: teeth
  bite, claws leap, the head rams. The T-rex has no foot attack any more (no clip for it): it bites or swings its head.
- **The spring** (`pounce` on the def, all ours; the remnant reaper's, [monsters.md](monsters.md) "Pounce"): a grown raptor in
  its chase leaps the last metres, from 3.2 to 6.5 m at 9 m/s (utahraptor 4.2 to 8 m at 10 m/s), at most every 9 s, on a clear
  straight line, never at a rider. It comes down `landAt` from its prey. A person no more than `knockdownSize` times its own size
  goes down for `knockdownSteps` (75 and 90), unless they are rolling or were knocked down in the last 10 s (souls-combat's
  rule: knockdowns can't be chained). The landing itself does no damage; the bites that follow do, at the usual numbers.
- **Several clips for one tool**: `strikes` may name more, `"Attack|AttackSnap"`; the game draws any but the last one again. The
  sim's blow is the same. Raptor teeth: a coiled bite that tears, or a run-in with two snaps; claws: a high leap with both feet,
  or a quicker raking one; head: the tackle. T-rex teeth: its own bite, or a scoop from low down that tosses its head up. Someone
  on the ground gets `Maul_Downed`. `Charge` is the spring's clip, paced to the length of the leap.
- **The grab** (T-rex): takes someone in its jaws, lifts, shakes and flings them: [thrown-bodies.md](thrown-bodies.md) "The grab".
- **Clip roles** beside the usual ones: `LieDown` and `WakeUp` before and after `Sleep` or `Rest`, `Roar`, `Drink`, and `Sniff`
  and `Call` now and then while it stands about. A model without one simply skips it. Moving off cuts them short; one hit while
  it lies doesn't flinch standing, and one that dies lying stays lying.
- **Sounds**: `sounds` in the same file plays a cue at a moment of a clip (the roar as the mouth opens).
- **Where the clips come from**: the raptor's file has them all, made by its author. The T-rex's file has only an idle, a walk, a
  run and a bite, so its roar, head swing, flinch, sleep and fall are made on its own bones by `act` in
  `tools/animals/wild_prep.py`. Better ones can replace them under the same names. The raptor's attacks are its author's clips,
  driven harder by the same script: `bold` (spine, neck and tail move further), `fore` and `drop` (the body coils back and darts
  out over planted feet), `low` (a leap's height), cut and joined.

## Numbers

Ours, to tune in `AnimalRules.json`; every one except `meatNutrition` is unverified. On a 1 km map
with 280 animals (33 wolves from the biome's list) a game day has about 100 hunts, 16 kills and a few
scares per animal; a 512 m map for two days: 13 hunts, 4 kills. The fight code costs under 0.02
ms a step more (`simrun --animals`).

## Save and hash

Section `animals` version 2: the animal part gains `temper`, `enemy`, `temperUntil`, `huntAfter` and the
stats gain `manhunters`, `revenges`, `hunts`, `kills`, `meals`, `scares`. Version 1 saves load with the
defaults. The hash covers the new fields only when one is set, so games without fights hash as before.
New `AnimalMode`s at the end: `Flee`, `Chase`, `Fight`, `Feast`, `Gorge`, `Seized`.

## Not here

Packs (wolves hunt alone), animals breaking doors, pathing round walls for chasers, a manhunter
choosing a colony to walk to, manhunters from failed taming (N3 hook is `enrage`), sound of fights
reaching farther than 22 m, animals fleeing fire, shooting a hunting animal making the whole herd
manhunter, the Unreal side (U15 draws animals; U22 swings and bites). `simrun --animals` prints the
fight counters.
