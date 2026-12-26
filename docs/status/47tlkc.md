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
- **Art steps:** `scan-skin-export` (four more faces), `creator-bodies` (24 new face shapes per body), `scan-skin-bake` (ten more skins, about 2
  minutes each), `makehuman-bodies`, `skin-rules`, `hair-grow`, `hair-grooms`, `hair-life`, `hair-life-grooms`.
- **New credit:** Lee Perry-Smith's head scan (CC BY 3.0) must be named in the game's credits.
- **Smoke:** `newgame`, new pictures `newgame_lifelike_*_old` and `_new`.

**Checked in the cloud:** all sim tests (both rounds), `loosen_hair.py` on two grown styles, uecheck, the tool tests, and a shortened `creator-bodies` run for both sexes (all 24 shapes on
skin, brows, lashes, eyes and teeth; eyes stay round). `creator-bodies` gets 48 more Blender builds of a few seconds; clothes need none.

**Never seen in Unreal.** The Unreal code and the skin material have not been compiled there; pictures so far are cloud drawings
with the game's bodies, hairstyles and skin code.
