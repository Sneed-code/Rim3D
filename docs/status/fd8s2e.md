# fd8s2e: larger breasts, heavier movement (2027-01-02)

Branch `claude/project-thread-fd8s2e` on rm1h66 `efa074a1c`. No PR of its own. For the pack that takes bodies and clothes.
Design: `docs/design/body-builds.md` "Breasts", `docs/design/soft-body.md` "Breasts".

## What changed
- **Size**: the slider goes to 2 (was 1). One new shape, `BreastsFull`, last in `CreatorFemale`. Everybody who exists and everybody random looks as before.
- **Movement**: about twice as far at today's sizes, more and slower with size (weight, `colony::soft`, tested in the sim). The cost is a few sums per person and frame.
  Skin up and down, walking: 0.5 to 1.8 cm at the middle size, 0.8 to 3.3 at slider 1, 3.4 at 2.
- **Clothes**: garments that cover the chest get a pass of their own. Skin through the knitted dress at slider 1: 29 to 11 cm2. Hard armour stays rigid.
- **Arms and guns** keep out of each breast where it is, no longer out of one ball before the breastbone. Arms of women above about 0.4 stand a little clearer than before.
  Forearm in the breast, most, today's rule to now: Pray 8.6 to 2.0 cm, ClapCheer 10.5 to 9.3 (from 55 % of frames to 9 %), at slider 2; slider 1: 2.7 to 2.0, 3.3 to 1.9.
- **Mended on the way**: PunkTop lost its obese shape (six points fewer on that body); skin through it, obese and largest: 107 to 4 cm2.

## Extra build time
Measured in the cloud on 4 cores, 7 women's garments, both levels, same garments with the old code and shapes (`efa074a1c`) and with the new: fitting
168 s before, 214 s now (5 of the 7 cover the chest), and one more body run of about 13 s. About 24 of the 44 women's garments reach the chest, so a first
run of `garments-fit` takes an estimated 5 to 8 minutes more, `creator-bodies` well under one. Women only. Steps of other packs: nothing.
The library garments could not be timed in the cloud, so the PC may differ. "Redo only what changed" (`fit_keys.py`) is another thread's.

## Look at on the PC
- Never compiled in Unreal. Smokes: `motion`; the creator people in the creator scenes.
- Breasts slider at 1, 1.5 and 2 in the new game screen, dressed: smooth from every side, even; walk, run, jump, turn and stop.
- Library garments (shirts, sweaters, jackets, coats) at 2, standing, aiming, arms up.
- A rifle held and aimed at 2; clapping (the one clip where a forearm still goes in, for 9 % of the frames).
- Log of `garments-fit`: every chest garment should say "morph BreastsFull".

## Not proven
- The finished anatomy mesh, the MetaHuman body and the library garments are only on the PC. Frame rate in crowds not measured.
- CropTee and Camisole on a very fat woman at 2: 13 and 6 cm2 of skin at the worst pose.

## Found, not from here
- `tools/clipping/check.py` fails `LeapOne` on `giantobese` (4.3 cm) and `giant` (2.1 cm): a hand in the thigh. None of this branch touches those bodies.
