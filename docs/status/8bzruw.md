# 8bzruw: one physics rule for loose things

On top of `mks6fz-more`. Rule and limits: `docs/design/loose-things.md`. **No PR until the line is clear. Never compiled in Unreal.**

Second round (12-24): real joints for limbs, animals and machine parts, limp bodies under vehicles, wheels that climb, cars that rock.

Done: the rule and its tests, `ULooseSubsystem`, and body parts, items, rubble, glass, plates, cases, shots, blows, blasts, feet and
vehicles joined to it. The look of cuts and what a burst leaves are untouched (branch 65ojmo). No save change, no art step, no PC files.

Clash to expect: 65ojmo (`SeveredPieceActor`, `GoreGibActor`, `GoreOrgans`), 3gj9u7 / PR 650 (`Solids.json` shapes; more shapes make this better).

## What the PC test should measure

Smokes: gore, melee, fire, gunrange, buildings, mechs. `Loose.Stats 1` shows counts and ms, now and worst.

1. **Cost**: ms a frame at 0, 24 and 64 awake, and with 10 people burst at once. Aim: under 0.5 ms on average, no frame over 3 ms.
   `Loose.Enable 0` against 1 in the same fight, fps side by side.
2. **The spike when a head comes off**: its shape is measured then (8 a frame, a skinned piece counts as 4). Any hitch over 2 ms?
3. **Rest**: 20 heads and 20 arms on flat ground, a slope, stairs, an upper floor, a bridge: none on an edge, in the air or in the ground.
4. **Items keep their place**: blast a stockpile, save, load. Every item in its own cell, still drawn once, still picked up from there.
   A chunk redrawn beside a knocked item must not snap it back.
5. **Feet**: a colonist hauling through a full stockpile for a day. Nothing shivers, nothing keeps the ms up.
6. **Vehicles**: drive through debris and heads at 10 m/s; nothing goes through the body or is thrown over 14 m/s.
7. **Joints**: elbows, wrists, knees and necks bend the right way on every build, also on a severed left arm; sleeves, armour and
   gloves stay on their part; skin does not twist into a string. A lizard-kin tail, a harpy wing and a mech arm too.
   Cost with 60 jointed pieces thrown at once: aim under 1 ms on average.
8. `gore` with 50 bodies: pieces past the limit of 900 stay lying where they are, none jump or vanish.
9. **Driven over**: a dead person, a dead animal and a mech wreck, at 2, 7 and 15 m/s, with the lightest and heaviest vehicle. The
   body is taken over without a jump, handed back without a jump, and lies where the sim has it (within 1.6 m). Looting and burying still work.
10. **Wheels and ride**: each ground vehicle's wheels are found (`GetWheels`; without any, four corners are guessed), climb and come
    down again, never hang in the air when parked; riders and mounted guns rock along. Craft in flight are untouched.

Cloud (0960c609): clean full build; all 48 replay, save and `simrun` checks and all unit tests but one pass. The one is a speed check of
the ground from the branches below (`Terrain rules: dry plots`, seed 7): 1% over its limit, 2.30 s against 2.29 s, also when run alone.
It uses nothing of this rule. The base alone was not measured.
