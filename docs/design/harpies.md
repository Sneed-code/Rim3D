# Harpies

sneed, 2026-12-23: "the harpy basically takes the pawn then modifies it"; no special rules, no bespoke work; "harpies are
FEMALE only". Feathers only on the wings, bird shins and talons on human-shaped longer legs (so motion capture still fits), long
ears swept back, never shoes. How they fly and fight from the air is a rule any creature can have: [flight.md](flight.md).

## What a harpy is

A woman pawn with four additions. Everything else (body, face, age, weight, hair, clothes, gear, health, motions) is the pawn's
own code and data, so a change to pawns is a change to harpies.

| Part | How it stays with the pawn |
|---|---|
| Bird legs | An artificial limb (`Limb_HarpyLeg_L/R` in `assets/makehuman_limbs.json`): fitted to the body and every body slider, posed by its skeleton |
| Wings | One skeletal mesh on `spine_03`. `UHarpyWingSeats` holds how far each body slider moves the skin of the back, so the root stays on it |
| Scales and the clothing rule | One height, the scale line: skin above it breaks into scales, skin below it is not drawn, and nothing worn is drawn below it, with a torn hem. Read by every garment, armour and suit material (`HarpyMaterials::AddWornCut`), so no item has a rule of its own |
| Ears | The body slider `HarpyEars` (`tools/makehuman/mh_long_ears.py`): 0 a normal ear, 1 the harpy's, larger than an elf's, drawn up and back along the head and hardly out to the sides. Headgear tucks it in as it does the elf's |

An artificial leg replaces the bird leg as it would any leg.

## Women only

`womenOnly` on the `Harpy` lineage. The sim keeps it (`generateLooks`, `setLineage`): a man who would be one is a Baseline human.
The character screens offer the harpy to women only, and a look's `harpy=1` does nothing on a man.

## Settings

`HarpyArt.h` lists every slider and colour once (`HarpySliders`, `HarpyColours`); both character screens, the saved look text
(`CreatorPeople.h`: `harpy=1;harpyTalon=0.4;...`) and `HarpyRandomLook` read that list. Scale height, shin length, foot size, flat or raised
ankle, talon length, toes, wing size, feather length and width, bars, spots, dark ends, gloss, raggedness, ears; colours of feathers, tips,
markings, scales and talons. Every person's seed has a harpy of its own ready.

**Feathers and hair** (`HarpyFeathersLikeHair`): 72 of 100 have feathers in the colour of their hair, a little off it, ends paler, markings
darker (on black hair now and then pale). The others have one of seven natural colourings. **Markings** (`HarpyRollPattern`): plain, bars, spots, dark
ends, pointed bars, pale edges, mottled, eye marks, dark shoulders; a third have a second one lightly over it. Buteos are mostly barred,
mottled or edged. The buttons "Feathers like the hair" and "Another pattern" roll them on both character screens.
A marking is placed by the feather's own shaft: the sheet has eight feathers side by side, so across one feather is `frac(UV.x * 8)`.

**Size**: the wings hang on the chest bone, so they grow with the body's height, and their root goes out with the back's flesh. "Wing size"
comes on top. No slider changes a wing's shape beyond that, so folding and flight stay as they are.

Leg and arm length (`legLength`, `armLength`) are new sliders for **every** pawn; the shin length is the harpy's own on top.

## Toes

Each toe is a chain of joints with a knuckle, a pad and a narrow waist between (`TOES` in `tools/harpy/legs.py`). They bend at those
joints through three shapes for each toe: `HarpyToeMiddleOpen` (flat, spread), `...Grip` (half closed), `...Curl` (closed), and the same for
`Inner`, `Outer` and `Hind`. In the game a foot's toes close as it leaves the ground and open as it lands, whatever clip moves the leg
(`UpdateHarpy`); in the air, taking off and landing the flight pose has each toe by itself (`FlightPose::toe`, `flight.md` "Fluid flight").

## Three kinds of foot

`harpyAnkle` goes from 0, flat on the ground, to 1, the foot of a bird of prey: the heel off the ground and a slim shank down to the
toes. With the heel up, `harpyClawHeel` picks the back claw: 0 behind the foot (`HarpyAnkleRaised`, 11.5 cm up), 1 straight down under
the ankle, holding it up like a high heel (`HarpyClawHeel`, 16.8 cm; sneed 2026-12-23). Random harpies have the three kinds equally
often. They are shapes of the same leg (`raise_ankle` and `prop_heel` in `legs.py`), not more models. The pawn stands higher through
`SuitBody::sole` (`FHarpyLook::HeelCm`).

## Walking with motion capture

Every clip is a human's, with a short flat foot. One rule in the animation (`FMakeHumanSuitNode::FitLegs`) fits it to longer legs and to
these feet, for every clip and slider, and for plain pawns with a leg slider:

- The foot lands where the clip puts it; the heel's height and the longer shin go above that. The hips go as high as both legs reach
  and the knees take up the rest, bending the way the clip bends them.
- The back claw is longer than a heel, so the foot comes down no steeper than the claw allows; the front toes stay along the ground
  until the foot is high enough for them to hang.
- It fades out as the hips come down to sit or lie.

Measured on a recorded walk (CMU motion capture database, subject 7, used for the test only, not in the game): without the rule all
three feet went 20 to 25 cm into the ground and slid 16 to 48 cm a step; with it at most 3 cm and 6 to 11 cm, the same as the human
foot of that clip. Not yet measured: running, stairs, crouching.

## Feral harpies

sneed, 2026-12-23: "feral and so they are primitive ... they may raid and abduct males ... scraps with crude weapons ... harpies are still
intelligent and can use weapons". The faction `HarpyFeral` (`Factions.json`) lives in the rainforest only, is always hostile and has no towns.
Its people (`PawnKinds.json`): `HarpySpear` and `HarpyBow`, all adult women of the `Harpy` lineage with crude weapons; both carry stones to drop. They raid like any other
faction, by RimWorld's rules, but fly there. They take grown men only (`takes: men`), to dig ore and work at
the nest or for ransom, and carry them off through the air.

**Carrying off** (sneed 2026-12-23): only somebody who is down, stunned or whose balance is broken (`FlightSystem::open`); one who gets his feet
back before she arrives is kicked instead. She stays over him for a second, then climbs away at half speed until she has her height or ten
seconds have passed (flight.md "Grab"). One of a raid who snatches up such a man in the fight keeps him and makes for the nest (`RaidSystem::abduct`).
**Rescue:** whoever fights on his side goes for her before all others (`rescueMetres`), and armed colonists within 45 m (`rescueRange`) drop
their work and join in, unless told to flee, to ignore or to hold a place. Hurt badly enough she lets go. The same for a kidnapper on foot.

### Nests

`Nests.h`: a faction with a `nests` block has them, in its biomes, at the places the map offers (`SkyRocks::nests()`, the level tops of
the big floating rocks). A flock of 3 to 6 is counted there, not walking about, until one of the player's comes within 45 m; then they
are there and fight for the nest and the ore round it. The dead are made up for in time. Raids set out from the nest and go home to it.
A man they carried off is kept in it, fed, his wounds bound, until somebody comes for him: once the
flock is beaten he is freed by reaching him, or gets away by himself if none is left at home. Drawn by `UNestSubsystem`; the model is `tools/harpy/nest.py`.

### Scraps

`Apparel_HarpyScraps`: hide, sackcloth, cord, bones and feathers, worn like any garment (layers, warmth, wear, drops). Its shape is a rule, not
a model: an entry with `rule` in `assets/makehuman_garments.json` is made on each body by a script (`tools/harpy/scraps.py`, through
`make_rule_garments` in `mh_common.py`) which measures the body, lays the pieces round it and hangs the loose ends, so it fits any build. After
that it goes through the garment steps like the rest. Any other clothes fit harpies too, cut at the scale line. No power armour is planned.

She lays an egg every few days: egg-laying.md.

## Making the art

All procedural; no third-party model. Blender, in the cloud:

```
blender -b --python tools/harpy/build_leg.py -- <CreatorMale body> assets/raw/harpy     # leg and its two maps
blender -b --python tools/harpy/build_wings.py -- assets/raw/harpy                      # wings, three lighter levels, the fold
blender -b --python tools/harpy/nest.py -- <scans> assets/raw/harpy/nest                 # the nest (scans: pine_bark, bark_willow, dry_decay_leaves)
blender -b --python tools/harpy/check_follow.py -- <CreatorFemale body> assets/raw/harpy <CreatorMale body>
```

The leg is shaped on the man's body only because every artificial limb is (`limb_reference.json`); it is fitted to the woman's.
`check_follow.py` proves the carry-over: with each body slider at full, the leg must stay on the skin at the scale line and the wing
roots in the back. Then the art steps `creator-bodies` (ears), `garments-fit` and `makehuman-garments` (legs, the clothing rule),
`harpy-art` (wings, materials), `harpy-nest`, `harpy-nest-art` and `suit-art`. `assets/raw/harpy` is not in Git.

Gore comes by the shared rules ([body-health.md](body-health.md), Grown parts): scaly legs are cut and bleed like skin; a burst harpy's wings are
thrown whole. Losing a wing while alive is not in the sim.

## Taking them to another game

The leg and wings are ordinary glb/FBX files with ordinary shape keys; the scale line is one number per mesh. Outside this project
the leg needs fitting to that game's body, and that game's clothes need the one cut line in their material.
