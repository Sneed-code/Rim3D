# Animal ways (how animals look and behave)

Goal (sneed, 2026-12-22): more realistic and varied animals. Everything here is ours; the numbers are in
`data/defs/Rules/AnimalRules.json` and each animal's `race.look` / `race.activity`. Code: `Private/AnimalWays.cpp`,
`Private/AnimalLook.cpp`, the calls in `Animals.cpp` and `AnimalFights.cpp`. Tests: `Tests/AnimalWaysTests.cpp`.
Basics (feeding, sleep, leaving the map): [animal-life.md](animal-life.md). Fights: [animal-fights.md](animal-fights.md).

## Behaviour

| What | How | Keys |
| --- | --- | --- |
| Pace | Wild animals stroll at a walk (bigger ones step longer), trot only over long ways or when starving. They stand 5 to 30 real seconds between walks (it was one or two) and never stroll twice in a row. A meal takes 5 seconds, so the eating movement shows | `strollPace`, `trotBeyond`, `starvingBelow`, `idleMin`, `idleMax`, `eatSeconds` |
| Drinking | About every 10 game hours the leader looks for a bank cell within 45 m (one breadth-first search, never wading), its herd follows, each faces the water and drinks | `drinkEvery`, `drinkSeconds`, `drinkRadius`, `drinkRetry` |
| Rest | Day animals lie down round midday; fed predators most of the time | `restChance`, `restMin`, `restMax`, `restStartHour`, `restEndHour` |
| Hours | `race.activity`: `Day` (default), `Night`, `Dusk` (up at dawn and dusk, asleep at noon and deep night) | `duskNightStart` ... `duskDayEnd` |
| Herds | Each keeps its own place round the leader, the young in the middle; the herd sets off with the leader. A quarter of a wild herd (never its first two) is young | `herdRadius`, `herdPull`, `youngShare` |
| Alert | Every 15 steps awake grazers near a predator or a person look up, face it, then walk off if it keeps coming. Big or many animals are bolder; sleepers notice at 0.4 of the distance; tame ones don't mind people | `notice*`, `bolderAt`, `shyDistance`, `shySpeed`, `alertSeconds`, `alertCooldown` |
| Stalking | A hungry hunter creeps up at a slow walk, sprints from 10 m, gives up after 15 seconds. Seen early, the herd bolts together | `stalkSpeed`, `stalkSteps`, `pounceRange`, `sprintSteps` |
| Packs | Pack mates in reach join, and each adds a quarter to the size of prey they dare | `packRange`, `packPrey` |
| Gunfire | Animals run from a shot by the gun's own `noiseRadius` (at most `hearShot`), farther from blasts, away from the noise | `hearShot`, `blastScare`, `quietScare` |
| Fire | Animals run from flames within 12 m, sleepers too | `fireRadius` |

Modes added: `GoToWater`, `Drink`, `Rest`, `Alert`, `Stalk` (save section `animals` 4; older saves load).

## Looks

`AnimalLook` (in the snapshot) comes from the game seed and the animal's id alone, so it needs no save data and never
changes for one animal except with age:

- `size`: the usual spread; `male`, `female`: factor on it by sex; growth is smooth from `newborn` to 1 at the adult age.
- `coats`: named tints with weights; `light`: brightness spread; the old turn grey (`greying`).
- `variant`: a number the art uses to pick among several models (`variants` in `assets/animal_art.json`). `femaleModel`
  there gives the sexes their own model: deer are antlered stags and plain does.

Unreal multiplies the coat into the material's base colour (not eyes, teeth, horns). Imported glTF and Fab materials
have such a colour; packs with their own material (elephant, rhino, lion) may ignore it.

## Models

`assets/animal_art.json` lists each model, its maker, `licence` and `shareable`. `python tools/animals/licences.py`
prints which animals wear a **private-use only** model (non-commercial licence), to swap before the game is ever shared
or sold; `tools/tests/test_animal_licences.py` fails if a new model has no tag. No model file goes in Git.

**Prepared models**: entries with a `prep` block are cleaned by `tools/animals/wild_prep.py` (art step
`animal-wild-prep`): one mesh, 30,000 triangles at most, true size, facing one way, each movement as its own clip. Missing
movements are made there from the model's own bones: grazing (the neck bows until the muzzle is near the ground) and,
for the rat, anteater, ostrich and green lizard, the walk. The polar bear is the brown bear recoloured (its own free
model has no skeleton). It prints the walking speeds for `walkCm` and `gallopCm`.

Still stand-ins (`stand_in`): muffalo, yak and musk ox (one buffalo), husky (small wolf), cougar (lioness), squirrel
(small rat), caribou (elk), gazelle (small sable antelope), sheep (bighorn), chicken (guinea fowl), cassowary (dark
ostrich), iguana (green anole). Turned down: the free donkey (its 117 clips look copied from a paid pack), the ostrich
ripped from another game, sheep with broken feet, cartoon squirrel and hare, Komodo and Sketchfab polar bear (no bones).

New wild animals: alligator (RimWorld's numbers), giant anteater, honey badger, warthog, pheasant (ours); the tortoise is
back now that it has a model. Frogs, geckos, turtle, toucan, lovebirds, butterfly and snake are downloaded for later
background life.
