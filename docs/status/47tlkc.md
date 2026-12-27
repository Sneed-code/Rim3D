# Lifelike people (2026-12-26)

sneed asked for photoreal people, many different natural faces, no bare scalp and a tick box to go back. Design:
`docs/design/photoreal-people.md`. Everybody gets it by the same rules.

- **Sim (plain C++):** `RealFaces.h` (natural random faces, presets, blending) and `LivingFace.h` (a resting face that is alive), with
  tests in `LivingFaceTests.cpp`. Numbers in `data/defs/Rules/RealFaces.json` and `LivingFace.json`.
- **Body frames:** every random person is mostly one natural frame (slender, broad, sturdy); same data file.
- **Unreal:** `LifelikePeople.h/.cpp`, the tick box "Lifelike people" in the graphics options (live; off is the look before), face
  presets, blend, strength and a random natural face in character creation, the scalp and stubble in the skin material.
- **Second round:** six scanned skins per sex, real pores and lip creases, makeup and wet lips (`FaceLooks.h`,
  `data/defs/Rules/FaceLooks.json`), and one rule that loosens every hairstyle (`tools/makehuman/hair_life.py`).
- **Third round (sneed's close look):** makeup and liner follow the lips' and lids' own lines; bare lips in each person's own colour, lipstick
  only by choice (`FaceLooks.h`); eyebrows drawn by rule in eight shapes with sliders and a colour (`BrowHairs.h`, `BrowShapes.json`); colour,
  shine and pores by area of the face; the loosened hair is the ONLY version of every style, box or no box.
- **The other races:** the same faces, skins, lips, brows, makeup and hair for all seven, each race's own features and colours on top
  (`RaceFaces.h`, `data/defs/Rules/RaceFaces.json`); clear skin instead of patches on their faces (`tools/races/skin.py`, the old sheets stay for
  the box off); face presets and a slider for how strongly the race shows. Art step: `race-parts` (horns and tusks follow the new face shapes; it
  runs after `creator-bodies` by itself) and `race-art`.
- **Drow faces (12-27, second round):** real elf ears (Impids too), four women's and four men's own head shapes (new morphs `RaceDrowFace0` to `3`),
  skin from grey-lilac to near black, muted red eyes, dark brows; random Drow are mostly one of the eight (`RaceFaces.json`, `RaceFaces.h`,
  `ASimPawnActor::SetRace`). Third round: heads fitted to measures taken off sneed's pictures, full cheeks, wider and paler irises (`irisSize`). With the lifelike box off a Drow has the new race head without the eight faces.
- **Older fault fixed:** the slider "Eyes tilt down to up" worked the wrong way round for everybody, and the Impids' eyes drooped
  (`tools/makehuman/creator.json`, `mh_races.py`); the Impids' cheekbones also bulged and are half as strong now: `creator-bodies` and `race-art` must run again.
- **Older fault fixed:** with several head sliders at their end the crown came up to 16 mm through every hairstyle (`StrandHair.cpp`, the clamp on
  the head fit).
- **Art steps:** `scan-skin-export` (four more faces), `creator-bodies` (24 new face shapes per body, wider eyebrow cards), `scan-skin-bake` (ten more
  skins, about 2 minutes each), `makehuman-bodies`, `skin-rules`, `hair-grow`, `hair-life`, `hair-grooms`. `hair-life-grooms` and
  `brow_sheet.py` are gone. `hair-grooms` stops when a loosened file is missing.
- **New credit:** Lee Perry-Smith's head scan (CC BY 3.0) must be named in the game's credits.
- **Smoke:** `newgame`, new pictures `newgame_lifelike_*_old` and `_new`.

**Checked in the cloud:** all sim tests, uecheck, the tool tests, the Unreal side against the real sim headers (simcheck), a shortened
`creator-bodies` run for both sexes, the new eyebrow cards loaded by the body maker, `loosen_hair.py` on grown styles.
**Brow bands:** the first ones dived into the head past the old card's edge (a fifth of each band under the skin, brows with a cut edge); now they step over
the skin: 28 random heads, at most 0.3 % under it, 3 % on two men. Skin, lips and makeup were judged through the picture curve "Natural".
**pack_gate:** only lesson 41 (`update.py`) is missing, because this branch starts from arcana; the later packs have it.
**Hair and skin:** 13 styles on 16 heads and bodies, small to huge: the loosened hair is in the skin less than the grown hair was on every one; short and
tied styles are clean in every pose. The 38 MetaHuman styles are only on the PC: `hair-life` writes the same numbers for each to its log
(look for TOO MUCH). Long hair on a turning head needs the `hair` smoke.

**If PR 652 (face frame) lands:** `loosen_hair.py` writes new strands, so the `groom_group_id` of the strands beside the face must be set again on them
(call `check_hair.face_frame` after `loosen`), or the hair creeps over the face as before that PR.

**Never seen in Unreal.** Look first at `newgame_lifelike_*`, the brows (a texture made while the game runs) and slicked, braided and shaved styles.
