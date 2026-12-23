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
  `Massive`, `MuscleTorso`, `MuscleArms`, `MuscleLegs`, `Petite`, `BigBoned`. The muscles are a list of some 35 lines on the body
  with a width and a height; so is the fat. Change the list and run it again: `python tools/makehuman/mh_builds.py <MakeHuman data>`
  writes `assets/mh_builds/` (in Git, 1.3 MB). `creator.json` names them as the last morphs of each base.
- **Joints.** A big body's shoulders and hips are further apart. `creator.json` "builds" says by how many metres each arm and leg
  joint moves out; the export takes that out of the shapes (`mh_build_keys.joints_carry`) and the game moves the joints
  (`FMakeHumanSuitNode`), so an arm still turns about its own shoulder. The same node sizes hands and feet and keeps hanging arms and standing
  thighs clear of a wide body.
- **Muscle lines.** `mh_muscle_map.py` bakes the same list of muscles into `muscle_normal.png` beside each body: edges, fibres. The skin
  shows it by `MuscleDefinition` (`docs/design/skin-rules.md`), under its own pores, veins and creases.

## The tick box

NEW BODY BUILDS (character screen, Settings under Graphics, the creator's body tab; `Pawns.BodyBuilds`, on by default) switches everyone
between the new and the old bodies, live. Off means `withoutBuilds`: every new shape at 0, the old slider ends, the old joints, the old cloth
folds, no muscle lines, the old outline. The body, its older shapes and every garment's older fit are the same numbers as
before (checked by fitting both sexes with and without the builds: not one point differs), so there is no second copy to
keep, build or load. Saves don't know about the box.

## The outline

sneed, 2026-12-23: jagged fingertips, toes, feet and shoulders. `tools/makehuman/mh_smooth.py` adds points only where the surface turns
sharply and puts them on its curve; shapes, weights and texture follow. About 14,000 points become 27,000. It is written as `<body>_Smooth.fbx`,
becomes the body's second level of detail, and is drawn within 7 m of the camera (`Pawns.SmoothOutlineMetres`). The first level is the
body as it was. The METAHUMAN MESH body doesn't have one yet.

## Clothes

A garment takes the skin's own move under it (as before), then `lift_off_skin` raises it wherever a big build's skin would come
through. Between the legs it takes the move of the cloth around, not of the anatomy. A big body folds deeper at the joints,
so the bend shapes count up to 1.8 times (`clothBend`).

`tools/makehuman/build_check.py` dresses the extreme bodies in every garment in 8 poses and measures the skin that shows through (cm2, only
skin the game would draw). Run it after adding a garment or changing a shape. `build_show.py` makes pictures of any people in any clothes.

Measured 2026-12-23, skin showing through one garment, mean over all garments (cm2; a palm is about 100):

| Body | Everyday poses (stand, aim, sit, run) | Worst single case |
|---|---|---|
| average | 2 to 3 | 65, hooded jacket, deep crouch |
| obese | 6 to 7 | 171, sweater, arms overhead |
| giant of muscle | 6 to 7 | 197, winter coat, arms overhead |
| giant and obese | 10 to 12 | 328, sweater, arms overhead |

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
