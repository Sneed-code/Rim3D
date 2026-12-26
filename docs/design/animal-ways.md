# Animal ways (how animals look and behave)

Goal (sneed, 2026-12-22): more realistic and varied animals. Everything here is ours; the numbers are in
`data/defs/Rules/AnimalRules.json` and each animal's `race.look` / `race.activity`. Code: `Private/AnimalWays.cpp`,
`Private/AnimalLook.cpp`, the calls in `Animals.cpp` and `AnimalFights.cpp`. Tests: `Tests/AnimalWaysTests.cpp`.
Basics (feeding, sleep, leaving the map): [animal-life.md](animal-life.md). Fights: [animal-fights.md](animal-fights.md).

## Behaviour

| What | How | Keys |
| --- | --- | --- |
| Pace | (Speeds, turning, room and herd shapes by size: `big-animals.md`, which wins.) Wild animals stroll at a walk (bigger ones step longer), trot only over long ways or when starving. They stand 5 to 30 real seconds between walks (it was one or two) and never stroll twice in a row. A meal takes 5 seconds, so the eating movement shows | `strollPace`, `trotBeyond`, `starvingBelow`, `idleMin`, `idleMax`, `eatSeconds` |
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

## Being petted

RimWorld's nuzzling. A tame dog or cat (`race.nuzzleMtbHours`, 12 hours on average, RimWorld's number) that is fed and has
nothing better to do walks to the nearest colonist within `nuzzleRange` (40 m, as far as it strays from home) who is awake, on their feet and not drafted
(`AnimalMode::Nuzzle`), stands by them and is petted for `pettedSeconds` (`Petted`), and gives up after `nuzzleWalkSeconds`.
The person gets the thought "nuzzled" (+4 for a day), psychopaths don't. RimWorld lets three of them stack; our memories
keep one of each kind and start its day over, so more visits only make it last. Event `AnimalNuzzled`. Mode 20 is kept free
for the riding branch's Roar. It stops right before, behind or beside them if it can (not at a corner) and
turns its side to them. Someone with nothing to do stays for it (their waiting is made as long) and goes down on a knee to stroke its back
(mocap-clips.md, `PetIt`); someone at work or on a chair works on, and only the animal shows it. `pettedSeconds` is 300, 10 seconds at 1x, the
length of the clip (ours; it was 150).

**Where pets come from**: traders don't sell animals yet and nobody lands with one, so the event `StrayPet` (ours) now and
then sends a tame dog or cat in from the map edge, whose home is the middle of the colony.

## Models

`assets/animal_art.json` lists each model, its maker, `licence` and `shareable`. `python tools/animals/licences.py`
prints which animals wear a **private-use only** model (non-commercial licence), to swap before the game is ever shared
or sold; `tools/tests/test_animal_licences.py` fails if a new model has no tag. No model file goes in Git.

**Prepared models**: entries with a `prep` block are cleaned by `tools/animals/wild_prep.py` (art step
`animal-wild-prep`): one mesh, 30,000 triangles at most, true size, facing one way, each movement as its own clip. Missing
movements are made there from the model's own bones: grazing (the neck bows until the muzzle is near the ground) and,
for the rat, anteater, ostrich and green lizard, the walk. The polar bear is the brown bear recoloured (its own free
model has no skeleton). It prints the walking speeds for `walkCm` and `gallopCm`.

No animal wears another's body any more: the eleven that did have their own ("Bodies made by rule" below).

New wild animals: alligator (RimWorld's numbers), giant anteater, honey badger, warthog, pheasant (ours); the tortoise is
back now that it has a model. Frogs, geckos, turtle, toucan, lovebirds, butterfly and snake are downloaded for later
background life.

## Dogs and cats

| Animal | Model | Fur |
|---|---|---|
| Husky | HuskyDog: the German shepherd's body, its coat painted by `pet_prep.py` | hair strands |
| German shepherd (ours) | GermanShepherd | hair strands, the best one |
| Labrador retriever (RimWorld's numbers) | Labrador | smooth, painted |
| Shiba inu (ours) | ShibaDog | painted, a bit round |
| Cat | TabbyCat, GreyTabbyCat or TuxedoCat (`variants`), one body in three coats | photo-like, no strands |

`tools/animals/pet_prep.py` (art step `animal-pet-prep`, entries with a `pet` block) puts one 35-bone skeleton in every body
and carries the same hand-made movements over: Idle, Walk, Gallop, Sit, Rest, Sleep, Eating, Attack, Death, Petted.
`tools/animals/pet_rigs.json` says which bone is which joint, so another dog or cat needs one entry there and one in
`animal_art.json`. The movements are FeralMotion's free Labrador (Fab Standard License; its AI-made body is not used), the
curled sleep is the shepherd's own, and being petted, eating and the cat's swipe are made in the script. Cats use the dog's
walk and run.

In the game an idle pet with a `Sit` clip sits down for a while and gets up again (cosmetic, `PetSits` in AnimalActor.cpp).

Turned down: the hairless sphynx cat we had (marked AI-made), a husky that looks AI-made, a pit bull and a black and
white cat whose skin tears when they sit, a ragged long-haired cat, a plastic-looking malamute, a border collie with no bones.

## Bodies made by rule (2026-12-24)

Muffalo, yak, musk ox, caribou, sheep, gazelle, cougar, cassowary, chicken (hen and rooster), iguana and squirrel used to wear
another animal's body. `tools/animals/kind.py` makes each its own, from a free model of a close relative (or of the animal
itself), without Blender or Unreal and without any image AI:

1. The skin moves with a table of joint places and girths, so the proportions are the real animal's, in metres.
2. New bones and weights, one skeleton each for four-legged animals, birds and lizards.
3. A new 4K coat: colour patches by place, single hairs that lie the way the bones run, relief, wet nose, hoofs. Eyes with a
   real pupil (slot or round), set in the lids. Horns and antlers as tubes along measured lines.
4. Hair, wool and feathers as thousands of small cards laid along the skin.
5. Movements: the Elk's own, carried over with the feet planted, for hoofed animals (`carried`); the cougar walks and runs as the
   Leopard does and the squirrel bounds as a raccoon does (`followed`); the rest, birds and the lizard by rule. Standing feet do
   not slide; `walkCm` and `gallopCm` are measured from the standing feet.
6. Skin over moving shoulders and hips, for every four-legged one, all in `kind_rig.py`: the bones' shares run softly into each
   other over trunk, shoulders and haunches (`loose`), a bone that turns only half as far sits between trunk and upper leg
   (`halfway`), and the shoulder blades rise as their leg takes the weight (`blades`). Muscles are raised from the bones' places
   (`flesh` in `kinds_hoofed.py`).
7. Even steps (`evened`): right does what left does half a cycle later, every swinging foot lifts, every standing one touches the
   ground. Without it the oxen dragged their front feet, hidden under the long hair. A hind foot waits until the
   forefoot ahead of it is out of its way. Check each foot's height and the gaps between legs per frame, not only pictures.

| Files | What |
|---|---|
| `kind.py` | the command, moving the skin to the new joints |
| `kind_kit.py`, `kind_coat.py`, `kind_rig.py`, `kind_move.py` | shared: noise and pictures; coat, eyes, horns, hair; bones and GLB; movements |
| `kinds_hoofed.py`, `kinds_birds.py`, `kinds_small.py` | one function per animal, mostly numbers |
| `kind_extract.py` | reads a downloaded model with Blender into plain arrays |

**A further animal** = one function: joints, girths, coat colours, eyes, horns, hair. Build it with
`python3 tools/animals/kind.py <Animal> --from <extracted models> --out <folder> --donors <folder with Elk.glb, Leopard.glb, Raccoon.glb>` (about 70 s;
`--fast` for a quarter-size look), then add it to `assets/animal_art.json`. The finished GLBs are not in Git: they are in the
project files (`ise5x4/animals/`) and listed in `assets/pc_files.txt`. They are no art step, because the sources are not all on the PC.

A body reshaped from a model for private use only stays private (`shareable: false`): muffalo, yak, musk ox, sheep, cassowary. So does one that moves by a private-use clip: cougar, squirrel.
