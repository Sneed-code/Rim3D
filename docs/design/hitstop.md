# Hitstop: both fighters stand still for a heavy blow

sneed, 2026-12-31: "a very short freeze on heavy hits ... its probably on the lower side but i let you decide like .06 sec"; also for people fighting each other;
melee only; off for quick moves like the flurry; a switch in Settings.

## The rule (sim: HitStop.h, HitStop.cpp; numbers: data/defs/Rules/HitStopRules.json)

- When a blow lands, whoever struck and whoever was struck stand still for a moment. The world, everybody else, sounds and sparks go on.
- **How long** = the weapon's seconds (bare hands and knives .015, a sword .04, a club .05, a two-handed sword .06, a great hammer .09, a big beast .08) times the
  move's factor (light .35, heavy 1, charged 1.3 ...), less on a guard or armour, never over .15 s. It is rounded to steps of 1/30 s, and under half a step is none:
  a great hammer's heavy blow stops 3 steps, a two-handed sword's 2, a one-handed weapon's 1; light attacks with two hands 1, other light attacks and knives none.
- **One stop per swing**, however many it hits. A body just stopped is free for 8 steps (`restSteps`), so a crowd can't freeze somebody.
- **Only within 25 m of the person you control** (`range`). Nobody controlled: none.
- Moves of the ability menu have their own seconds (`move.stop` in Abilities.json): leap .09, dash, whirlwind and steel wind 0. A row of quick blows should give
  only its last one a `MoveBlow::stop`.
- Executions keep their own stop, which is only in the picture (`WeaponDrawSubsystem`); the strength slider makes it shorter, never longer.
- Guns, arrows and spells never stop anybody.

## Why it is fair

It is not a trick of the picture: the two fighters' clocks stop (`Things::holdStill`, the same "stands still" the time stop uses, and `Sim::shiftOwnClock` for every
time they carry: parry window, stagger, stamina, next roll). So a parry pressed at a moment of the swing is right with hitstop on or off, and the pushed body starts
its fall after the stop. The held time is part of the save (section `hitstop`) and of the replay.

The picture of 2026-12-14 (a freeze only drawn, the sim running on) was taken out because the body then had to catch up; this one has nothing to catch up.

## In the game

`ThingView::struckStill` holds the body's clips and its walk (`ASimPawnActor`), the ragdoll of somebody killed waits for it, and your own keys wait too.
Settings, Controls: "Hitstop" and its strength (25 to 200%), `SetCombatOptionsCommand::hitStop`. Every number is on the "Spells and moves" page under Hitstop.

Tests: `HitStopTests.cpp`. Films: `build/duel --hitstop 0` against 1, drawn by `tools/melee/film.py`. Smoke `melee` notes how often each of the two stopped.
