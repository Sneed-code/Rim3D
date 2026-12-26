# Big animals: room, herds, turning and the heavy walk

Why (sneed's playtest, 12-25): elephants stood in one another and "walk like dogs". Two causes: every pawn was a circle of
0.3 m to the others, whatever its size; and a stroll over 20 m was a trot (2.9 m/s), at which the game played the run.
Everything here goes by size, weight and leg length, so a new animal needs nothing but its mass and body size.

## In the sim

| What | Rule | Where |
|---|---|---|
| Body | An oval, `ahead` and `side` metres from its middle. From the def (`race.bodyAheadM`, `bodySideM`) or by mass: 0.35 and 0.058 times the cube root of kg. Scaled with the animal's age and sex like its picture. Under 0.5 m ahead it stays the plain circle | `readBody`, `body()` in `AnimalBodies.cpp` |
| Room | Two bodies are kept apart as the ovals they are, seen from the side where the gap is widest, so two can pass flank to flank. They like 8% of their lengths more than that. Each may use half the room between them; one that sank into another gives way, and none turns its ends into a neighbour: it steps aside first. Between a person and a calm animal the whole body counts, unless they have to do with each other (handling, riding, fighting) | `pairReach`, `bodyTowards` in `MovementSystem.cpp` |
| Fences | One that turns or is pushed doesn't step over a fence or out at a gate its way doesn't lead through | `moveOverFence` |
| Gaps | Only its chest has to fit through a door or a gap; they go one behind the other | `kMoveBigChest`, `wayFits` |
| Turning | From 100 kg, 45 degrees a second at 100 kg and slower with weight, twice that when frightened. It walks the way it faces and hardly moves while it turns round | `turnSlowKg`, `turnDegrees`, `turnHurried`, `setBodyTurn` |
| Start and stop | It takes its speed up over `gatherSeconds` (longer with weight) and brakes the same way | `gather` |
| Pace | From leg length (Froude number 0.09 for a stroll, 0.25 on the way somewhere): an elephant 1.2 to 1.4 m/s, a sheep under 1. From 1500 kg it never trots | `walkPace`, `calmFroude`, `tripFroude`, `neverTrotKg` |
| Herds | `flock` in the def: `Family` (elephants: loose, the grown ones round the calves), `Tight` (sheep, musk oxen, geese, ducks), `Pack` (hunters that hunt together), `Loose` (the rest, by size). Places are given out by body size, tame flocks keep together the same way | `herdPlace`, `herdGap`, `herdReach`, `flockSpot` |
| No shoving | One that strolls to a place it can't get to for 5 seconds stays where it is | `kAnimalContentSteps` |

The body-room calls have the names of the hive insects' in branch `mks6fz-more` (`BodySpan`, `setFootprint`, `bodyTowards`),
of which this is the same system made wider. When the two meet, keep this one; the insects set `calm = false`.

Known limits: animals bite from about 1.5 m of the middle, so two big fighters overlap while they fight; a handler works about
1 m from the middle of a big animal.

## The heavy walk

`makeHeavyWalk` (`HeavyWalk.h`, plain C++, built and tested in the cloud) makes one walk cycle for any four-legged skeleton. It finds the
legs, trunk, neck, tail and ears by the skeleton's shape, not by names. Numbers are those measured on walking elephants:

- the feet one after the other: left hind, left fore, right hind, right fore; each on the ground for 72% of the cycle, so two or three
  always carry it; no moment in the air;
- the stride is what brings the hind foot into the print of the forefoot, or what the legs can reach, if that is less;
- the feet are put on their prints and the legs follow (nothing slides), landing on the heel and rolling off the toes;
- the back hardly rises; head, trunk, tail and ears sway after the feet; the tip of the trunk is carried off the ground.

The editor step `heavy-walk` (commandlet `HeavyWalk`) makes it for each model in `assets/animal_art.json` with a `heavyWalk` block, from that model's own
skeleton, into `/Game/Rim3D/Generated/HeavyWalk/`. The pack's files stay as they are. The game plays it at the rate of the ground
covered; if the asset isn't there, the pack's own walk plays. The run is still the pack's.

## Checks

`BigAnimalTests.cpp`: every kind from 60 kg, standing, grazing, strolling, fleeing; a gap in a wall; two head on; a person walking
round; turning; pace; the two herd shapes; save and load. `python3 tools/animal_paces.py` lists which movement every large animal shows
at its stroll and on its way and at what rate, and fails when the game can't play it that fast or slow (sliding feet). `HeavyWalkTests.cpp`: sliding, order of the feet, two feet down, closing.
