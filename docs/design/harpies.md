# Harpies

sneed, 2026-12-23: "the harpy basically takes the pawn then modifies it"; no special rules, no bespoke work; "harpies are
FEMALE only". Feathers only on the wings, bird shins and talons on human-shaped longer legs (so motion capture still fits), long
ears swept back, never shoes. Flying, foot attacks and what harpies do in the world come later.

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
markings, scales and talons. Every person's seed has a harpy of its own ready, one of seven natural colourings, varied.

Leg and arm length (`legLength`, `armLength`) are new sliders for **every** pawn; the shin length is the harpy's own on top.

## Toes

Each toe is a chain of joints with a knuckle, a pad and a narrow waist between (`TOES` in `tools/harpy/legs.py`). They bend at those
joints through three shapes: `HarpyToesOpen` (flat, spread), `HarpyToesGrip` (half closed), `HarpyToesCurl` (closed). In the game a
foot's toes close as it leaves the ground and open as it lands, whatever clip moves the leg (`UpdateHarpy`); foot attacks can use
the same three.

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

## Making the art

All procedural; no third-party model. Blender, in the cloud:

```
blender -b --python tools/harpy/build_leg.py -- <CreatorMale body> assets/raw/harpy     # leg and its two maps
blender -b --python tools/harpy/build_wings.py -- assets/raw/harpy                      # wings, three lighter levels, the fold
blender -b --python tools/harpy/check_follow.py -- <CreatorFemale body> assets/raw/harpy <CreatorMale body>
```

The leg is shaped on the man's body only because every artificial limb is (`limb_reference.json`); it is fitted to the woman's.
`check_follow.py` proves the carry-over: with each body slider at full, the leg must stay on the skin at the scale line and the wing
roots in the back. Then the art steps `creator-bodies` (ears), `garments-fit` and `makehuman-garments` (legs, the clothing rule),
`harpy-art` (wings, materials) and `suit-art`. `assets/raw/harpy` is not in Git.

## Taking them to another game

The leg and wings are ordinary glb/FBX files with ordinary shape keys; the scale line is one number per mesh. Outside this project
the leg needs fitting to that game's body, and that game's clothes need the one cut line in their material.
