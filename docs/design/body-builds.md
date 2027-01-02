# Body builds: petite to huge

sneed, 2026-12-23: "more varied body types ... (petite build to, say, a jacked male) without clothing armor issues, to dynamically
fit, no bespoke work", an obese slider, where fat and muscle sit, and "hands etc change too with muscle size, fat, petiteness, and
feet". All bodies are adults. Everything here is one rule for all: nothing is made per person, garment or suit.

## Sliders (creator, new game)

| Slider | Range | What |
|---|---|---|
| Weight | -1 .. 2 | thin, average, heavy (1, the old end), obese (2) |
| Belly, hips and legs, chest and arms | -1 .. 1 | where the fat sits; hardly anything on a thin body, all of it on an obese one |
| Muscle | -1 .. 2 | soft, average, athletic (1, the old end), a giant (2) |
| Chest and back, arms, legs | -1 .. 1 | where the muscle sits |
| Definition | -1 .. 1 | smooth to cut: the lines between the muscles; fat covers them |
| Frame | -1 .. 1 | petite to big-boned: hands, feet, neck, jaw, shoulders, hips |

`ColonySim/BodyBuild.h` turns them into morph weights and into what the skeleton does; it is the only place with these rules, and
`BodyBuildTests.cpp` tests it. **With the new sliders at 0 and the old two within -1 .. 1 a pawn is drawn as before.**

## Who gets what

- `PawnLooks::builds` (sim) and the look key `builds=1` mark a pawn made with the whole range. An older save has 0: its people stay.
- `rollBuild`: about 1 in 14 is clearly fat, 1 in 60 very obese, 1 in 30 very muscular, 1 in 300 a giant. It draws from its own
  stream, so nothing else about a person's looks changes.

## The shapes

- `tools/makehuman/mh_builds.py` sculpts ten shapes for each sex on MakeHuman's mesh: `Obese`, `FatBelly`, `FatHips`, `FatUpper`,
  `Massive`, `MuscleTorso`, `MuscleArms`, `MuscleLegs`, `Petite`, `BigBoned`. Run `python tools/makehuman/mh_builds.py <MakeHuman
  data>` after a change: it writes `assets/mh_builds/` (in Git, 2 MB). `creator.json` names them as the last morphs of each base.
- **Muscles** (sneed, 2026-12-23: the first giant was swollen, not built): `mh_muscles.py` lists some 50 real muscles, each as the patch of
  skin between its own borders, from where it starts to where it ends, with a height and a place where it is thickest. It swells between its
  borders and stops at them, so grooves come by themselves: three heads of the shoulder, two plates of the chest, lats, serratus, six
  belly blocks, biceps apart from triceps, the four of the thigh, two heads of the calf. They sit on MakeHuman's own muscular man. At
  the fullest his shoulders are about 3.6 heads wide and his waist 1.4 (average man: 2.4 and 1.2). A woman gets 0.72 of it.
- **Fat** (`FAT`, `FOLDS`): lines where it gathers, a pull straight down for what hangs, and lines where it folds over itself: under the
  belly, at the flanks, on the back, under the chest and the seat.
- **Faces** (`FACES`): the head follows by the same sliders. Fat: full cheeks, double chin, thick neck, smaller eyes. Muscle: wide
  square jaw, heavy brow, thick neck. Petite: narrow jaw, slim neck. A woman's muscular face takes 0.45 of his. Expressions add on top.
- **Joints.** A big body's shoulders and hips are further apart. `creator.json` "builds" says by how many metres each arm and leg
  joint moves out; the export takes that out of the shapes (`mh_build_keys.joints_carry`) and the game moves the joints
  (`FMakeHumanSuitNode`), so an arm still turns about its own shoulder. The same node sizes hands and feet and keeps hanging arms and standing
  thighs clear of a wide body.
- **Muscle lines.** `mh_muscle_map.py` bakes the same list of muscles into `muscle_normal.png` beside each body: what the body's points are too coarse for, the sharp borders and the fibres. The skin
  shows it by `MuscleDefinition` (`docs/design/skin-rules.md`), under its own pores, veins and creases.

## The tick box

NEW BODY BUILDS (character screen, Settings under Graphics, the creator's body tab; `Pawns.BodyBuilds`, on by default) switches everyone
between the new and the old bodies, live. Off means `withoutBuilds`: every new shape at 0, the old slider ends, the old joints, the old cloth
folds, no muscle lines, the old outline. The body, its older shapes and every garment's older fit are the same numbers as
before (checked by fitting both sexes with and without the builds: not one point differs), so there is no second copy to
keep, build or load. Saves don't know about the box.

## The outline

sneed, 2026-12-23: jagged fingertips, toes, feet and shoulders; 2027-01-02: corners an inch apart on the breasts and the rest of the body.
The body's own faces are up to 25 mm wide (10 to 15 on most of the trunk and limbs) and meet at up to 25 to 35 degrees.

`tools/makehuman/mh_smooth.py` adds points between the body's own, on one smooth surface (Catmull and Clark's) that goes through every old
point. Rules:

- **No old point moves**, so no part of the anatomy is rounded off, covered or reshaped. (The version before, 12-23, eased sharp points inward by
  up to 5 mm on the plain body, nipples by about 1 mm. That is gone.)
- One fixed sum for every shape key and the skin weights: sliders, builds, races and faces add up as before. Texture places lie between the old ones.
- A face is cut once or twice where a flat face would show in ANY of the body's shapes: more than 6 degrees and a gap to the curve of more than
  0.3 mm (plain body, breast sizes) or 0.6 mm (builds, races). Shapes of the face don't decide.
- Folds too tight for a curve, and places where the surface would ripple (rings close together by nails and toes), are laid back flat.

About 14,000 points become 55,000 (women) and 71,000 (men; the orc and the giant ask for most). Written as `<body>_Smooth.fbx`, also for the
METAHUMAN MESH bodies, it is the body's second level of detail, drawn within 5 m of the camera (`Pawns.SmoothOutlineMetres`; 7 m before, the
mesh was lighter). The first level is the body as it was. With more than 12 people that close, only the nearest of them get it
(`PawnSmoothMost` in `PawnActor.cpp`).

**Clothes** get the same as `<garment>_Smooth.fbx` (`mh_export.py smooth_garments`; not limbs and stumps) and change level together with the body.
What differs (`smooth_body(cloth=True)`):

- Rims (necklines, hems, cuffs) become round lines, except at corners and where another piece is sewn on. Edges sharper than 65 degrees stay sharp.
- Snug cloth was laid over the body's flat faces, so its points first move out as far as the skin under them did, and 0.6 mm more (class `Skin`).
  Without that the rounder skin came through: 5 garments, big breasts, worst pose, 42 to 68 cm2 instead of 10 to 22.
- It is then lifted off whatever drawn skin still comes through at rest, in the plain body and in every shape (`Skin.lift`), except between the
  legs; and in all 8 poses on the three biggest bodies (`lift_in_poses(finer=True)`).
- Half as strict as the body (`CLOTH` 1.7): 1.1 to 3.4 times the points (a man's MuscleTee 4.7: loose cloth far out on the giant).

`lift_in_poses` (far level too) used to skip garments that hide no skin (`"cover": false`: leggings, shorts, most tops), so a very fat or giant
body came through them when it sat or crouched. Since 2027-01-02 they are in it like all others.

Measured 2027-01-02 in the cloud on MakeHuman's plain body, made-by-rule women's garments. Gap between flat faces and the curve, worst 1 %, in mm,
then skin through the cloth in the worst of 8 poses (`build_check.py`, skin the game hides not counted), cm2; before all this / now, near level:

| | Points | Gap, big breasts | Gap, obese | Skin, average | Skin, big breasts | Skin, obese | Skin, massive |
|---|---|---|---|---|---|---|---|
| Camisole | 10,878 / 21,477 | 0.81 / 0.36 | 1.64 / 0.53 | 12.8 / 4.2 | 22.4 / 5.0 | 43.9 / 6.4 | 21.6 / 14.9 |
| CropTee | 9,123 / 29,404 | 0.93 / 0.27 | 4.54 / 0.99 | 5.2 / 5.4 | 5.9 / 4.7 | 7.3 / 8.9 | 15.4 / 1.2 |
| SportsBra | 4,938 / 8,626 | 1.20 / 0.39 | 1.02 / 0.41 | 0 / 0.5 | 0 / 0.5 | 0 / 0.3 | 0 / 0 |
| Swimsuit | 2,905 / 9,752 | 1.65 / 0.47 | 2.62 / 0.65 | 0.4 / 1.0 | 0.4 / 1.0 | 2.2 / 3.5 | 23.6 / 4.1 |
| Leggings | 10,877 / 11,891 | the same | 0.74 / 0.57 | 2.0 / 2.9 | 2.0 / 2.9 | 33.0 / 11.2 | 5.2 / 0.6 |

No garment shows more than 3 cm2 more than before in any pose. The stand-in body makes the rule garments wrongly in places (leggings on the
wrists), so these numbers compare before and now, they don't say how it looks in the game.

## Breasts

sneed, 2027-01-02: a lot larger than the slider went, twice the movement, "smooth and naturally uniformly increase without extrusion".

- The slider goes from -1 to 2 (the character screen from -0.9). Up to 1 it is what it was: `BreastsSmall`, `BreastsLarge`. From 1 to 2 `BreastsFull` comes on top,
  the last shape of `CreatorFemale`. Nobody who exists changes, and random people stay between -0.9 and 0.9.
- **The shape** (`tools/makehuman/mh_breasts.py`, writes `assets/mh_builds/f_breasts_full.target.gz`): MakeHuman's change pushed further becomes a cone. So
  it is worked out as a soft skin filled further: the skin grows evenly in every direction, the filling presses more the lower it lies, the chest
  around holds it, the two lie against each other and on the ribs. About 2.7 litres more a side (1 has 0.9 more than the smallest), 20 x 19 x 22 cm,
  5 cm lower. Every spot of skin is stretched between 1.25 and 1.78 times, so nothing is pulled out of shape. The skin's own detail rides along unchanged.
- **Every race and build** on the women's body gets it, added like any other shape.
- **Movement**: soft-body.md "Breasts". **Arms and guns** keep out of a ball per breast (`breastBall`). It sat before the breastbone, so arms
  went through large ones at the sides; from about 0.4 on the slider it moves to where the breast is, and the skin lies within a centimetre of it. The no-clipping tubes are measured from the skin with all its shapes. **Hair**: `StrandHair.cpp` grows its breast shapes with it.
- **Clothes** (`CHEST`, `CHEST_LIFTS` in `mh_build_keys.py`): only garments the shape moves by more than a centimetre get a pass of their own. The cloth is
  stretched over the whole bulge, evened out, and lifted wide first and then less wide, so no small spot of skin under it shows. The same pass runs for
  `BreastsLarge`, where skin came through snug tops and dresses. No other garment and no other shape is touched.
- A garment made by a rule must get the same number of points on every body, or it has no shape for that body and nobody is told: PunkTop
  lost `Obese` that way. So every body's faces are now cut the same way, and a limb's twist bones count with the limb (`make_rule_garments`, `_arm_skin`).

Skin through the cloth in the worst of 4 poses (`build_check.py`, far level, MakeHuman's plain body), cm2:

| | slider 1, before | 1 | 1.5 | 2 | 2 and very fat |
|---|---|---|---|---|---|
| Camisole, CropTee, SportsBra | 0 | 0 | 0 | 0 | 6, 13, 0 |
| KnitDress | 29 | 11 | 11 | 8 | 7 |
| PunkTop | 0 | 0 | 0 | 0 | 4 |

## Clothes

A garment takes the skin's own move under it (as before), then `lift_off_skin` raises it wherever a big build's skin would come
through. Between the legs it takes the move of the cloth around, not of the anatomy. A big body folds deeper at the joints,
so the bend shapes count up to 1.8 times (`clothBend`).

`tools/makehuman/build_check.py` dresses the extreme bodies in every garment in 8 poses and measures the skin that shows through (cm2, only
skin the game would draw). Run it after adding a garment or changing a shape. `build_show.py` makes pictures of any people in any clothes.

Measured 2026-12-23 (`build_check.py`: 9 bodies, both sexes, 30 to 32 garments, 8 poses; only what can be seen from outside counts).
Skin showing through one garment, mean over all garments and poses, cm2 (a palm is about 100):

| Body | Men | Women | Worst single case | Gaps, men / women |
|---|---|---|---|---|
| average (the old fit, unchanged) | 1.7 | 1.8 | 43, HoodedJacket, arms_up | 1.8 / 0.5 |
| petite | 1.6 | 1.6 | 43, HoodedJacket, arms_up | 1.8 / 0.3 |
| obese | 2.9 | 2.7 | 64, SweaterFisherman, arms_up | 4.2 / 5.7 |
| giant of muscle | 2.4 | 1.0 | 77, TeeCrude, arms_up | 3.9 / 1.1 |
| giant and obese | 3.5 | 2.7 | 149, TeeCrude, arms_up | 10.5 / 5.3 |

Gaps are skin the cover mask cut away that comes into view. How: `mh_build_poses.py`, one rule for every garment. Every spot of drawn skin under a garment is followed through all the poses on all the big
bodies, and the garment's build shapes are lifted by what is missing (at most 3.5 cm). Trousers go first; what hangs over them starts from their
lift and has to clear them as well (at most 7 cm; shirts hang over the waistband the same way). It adds about a minute and a half per sex to garments-fit. Before it, the giant and obese man
in a sweater with his arms overhead showed 328 cm2; now 83. In every other pose the big bodies show about what the average one does. Closing
the raised arms fully (more lift, no easing at the end) left shirts crumpled at the shoulders in every pose, which looks worse.

Gaps, solved after that table was made: on the biggest bodies a coat or a blouse hangs open wider than on the average body, and the
skin cut away under it came into view as a hole. `mh_cover_gaps.py` (last step of `lift_in_poses`, about 40 s a sex) now draws that skin again
instead of changing any garment: every piece that comes into view on any body in any pose, unless it would poke through the cloth in any pose
on the average or petite body, or on the big ones more than a third as often as it closes a hole. The mask stays one for all bodies.

| Body (`build_check.py`) | Mean gap before / after, men | Women | Mean skin through cloth before / after, men | Women |
|---|---|---|---|---|
| Average | 1.5 / 1.2 | 0.4 / 0.1 | 1.8 / 1.8 | 1.9 / 2.0 |
| Obese | 3.4 / 1.1 | 4.3 / 0.5 | 2.8 / 2.9 | 2.5 / 2.8 |
| Giant and obese | 8.1 / 2.7 | 4.0 / 0.7 | 3.4 / 3.7 | 2.5 / 2.9 |

`build_check.py` counts a gap only where one looks at the inside of the cloth or of the body through it. Worst coat, shirt or tunic
on the giant and obese body: 70 cm2 before, 14 after (long cardigan, men, sitting). Left: trousers when men sit, run or crouch (cargo trousers up to
64 cm2, women's up to 20). Behind nearly all of it lies the inside of the trousers, and the garment material is two-sided, so it
draws as shaded cloth (seen in Blender, not yet in the game). Drawing the crotch's skin again (cover bit 31) was tried and made it worse: ragged
edges, and the body stands out past the cloth there. A better crotch needs a better garment shape, not a mask.

Seams: a sliver triangle whose corners lie on different islands of the skin map covers everything between them on the map. The
woman's crotch cut strips of skin off a forearm, the ribs and the thighs with every pair of trousers that way. `at_seam` leaves such slivers
out, both when the mask is made and when skin is given back.

Also left: a patch of about 2 cm at the hip pocket of `Trousers` on the obese man, and specks at its crotch on the giant.

## Suits of armour

`tools/makehuman/suit_builds.py` (art step `suit-builds`, about 10 s a piece) gives every finished suit piece the same ten morphs. Every layer takes one
smooth move, the skin's averaged over a hand's breadth, by limb, so plates, straps and cloth stay together and edges stay crisp; small
fittings (buckles, pouches, lamps) keep their shape and only turn, shift and grow; what stands far off the skin is averaged wider. A new suit needs
nothing of its own. Suits are made on the creator's man: on a woman they take his shapes, and her body inside is not drawn.

## What it does in play

`Rules/NeedRules` "physique" (ours; RimWorld has none). A colonist's own fat and muscle start at 0 and move a little each day to
where their food and work would settle: hard work (mining, hauling, building, felling) builds muscle and takes fat, hunger takes
both. Muscle hits up to 12 % harder and carries up to 16 % more, and eats more. Steps of a twentieth, so a day's drift is nothing. It is drawn
on top of the person's sliders (`fatNow`, `muscleNow`). How someone looks when they come has no effect.

## Cost

Ten more morphs on a body and its clothes. A morph at 0 costs nothing, and one is only worked out for people drawn as full models. The
pose work is a few additions a pawn. Memory grows with the ten shapes; the first PC build must measure how much.

## Not covered

- Vests, helmets and other gear with its own mesh outside the garments and suits keep one shape.
- Only seen in Blender so far; the first PC run should look at arms at rest on obese bodies, mounted poses, and shoulder plates with raised arms.
