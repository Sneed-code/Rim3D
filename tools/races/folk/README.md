# Elves and dwarves

Two peoples of four women and four men each, made by rule on the shared human body. Not in any game yet (`docs/status/lhgufk.md`).

| File | What |
|---|---|
| `people.py` | all numbers: a race's bones, sliders, build, height, legs; each person's face, skin, eyes, hair, brows, beard |
| `folk.py` | puts them on: 24 ways of real scanned faces, then the race's bones as soft pushes, then the lids (`mh_eyes.py`). `stocky`: a body broader and deeper in proportion, by whose skin each point is. `check`, `export` |
| `beard.py`, `hair.json` | beards, plaits, bushy brows, fine hairs at the hairline; the combed-back styles that leave long ears free |
| `show.py`, `dress.py` | pictures without Unreal, always clothed: the shared skin and eyes, the game's garments in scanned cloth |
| `brows.cpp` | the game's own brow drawing as a small program for the pictures |
| `../../makehuman/skin_layers.py` | age folds, weathering, freckles, red cheeks, scars over the shared skin, for any race (`layers` per person, files in `assets/skin_layers`) |
| `strandcheck.py` | how deep beards, plaits and hairline hairs go into skin or cloth |
| `clay.py` | bare heads in clay, seconds |
| `export.py` | `assets/folk/`: shape files, `people.json`, beards as strands |

Rules kept: the body mesh, its points, bones and anatomy are everybody's; a head moves nothing below the neck; all are adults (a dwarf has an
aged face, heavy brow, full beard or full figure, never a big head on a small body); no copied likeness.

To make the pictures: `mh_data.py` (MakeHuman's data), `skin_rules.py`, `scalp_sheet.py`, `makeup_sheet.py` into `/tmp/skinrules`, a work folder with
`CreatorFemale.npz` and `CreatorMale.npz` (project files `uqvyde/fit`), `eye/`, `micro.png`, `defs/Rules/BrowShapes.json` and the built `brows`:

    g++ -std=c++20 -O1 -I<sim>/Public -Igame/Plugins/ColonySim/ThirdParty tools/races/folk/brows.cpp <sim>/Private/BrowHairs.cpp <sim>/Private/Defs.cpp -o <work>/brows
    python3 tools/races/folk/show.py <MH> <work> make elf:f0 dwarf:m0        # 1 to 2 min each, three at a time in 15 GB
    python3 tools/races/folk/show.py <MH> <work> face out.png elf:f0 yaw=20  # or: group out.png elf:f0 dwarf:m0 ...

Lessons: MakeHuman's old-age shape drags the lids off the eyeball (the check measures how far an eye stands open, 5.5 to 12 mm). Ears grown from
the ear-scale slider dent the skull; take the ear's own points from the ear-wing slider. Clothes hide no skin within 8 cm of a hem, or a black
gap shows in the neckline. Broad builds by sliders alone stretch a few places hard; `stocky` widens everything alike,
and the left and right limbs must blend softly over the middle or a seam tears there. Pictures at twice the size (`fine=2`), 16 to 26 samples:
without the noise cleaner hair is grainy, with it at the plain size hair is mush.
