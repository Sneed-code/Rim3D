# Lifelike people (2026-12-26)

sneed asked for photoreal people, many different natural faces, no bare scalp and a tick box to go back. Design:
`docs/design/photoreal-people.md`. Everybody gets it by the same rules.

- **Sim (plain C++):** `RealFaces.h` (natural random faces, presets, blending) and `LivingFace.h` (a resting face that is alive), with
  tests in `LivingFaceTests.cpp`. Numbers in `data/defs/Rules/RealFaces.json` and `LivingFace.json`.
- **Body frames:** every random person is mostly one natural frame (slender, broad, sturdy); same data file.
- **Unreal:** `LifelikePeople.h/.cpp`, the tick box "Lifelike people" in the graphics options (live; off is the look before), face
  presets, blend, strength and a random natural face in character creation, the scalp and stubble in the skin material.
- **Art steps:** `creator-bodies` (24 new face shapes per body), then `makehuman-bodies`, then `skin-rules` (scalp and brow sheets).
- **Smoke:** `newgame`, new pictures `newgame_lifelike_*_old` and `_new`.

**Checked in the cloud:** all sim tests, uecheck, the tool tests, and a shortened `creator-bodies` run for both sexes (all 24 shapes on
skin, brows, lashes, eyes and teeth; eyes stay round). `creator-bodies` gets 48 more Blender builds of a few seconds; clothes need none.

**Never seen in Unreal.** The Unreal code and the skin material have not been compiled there; pictures so far are cloud drawings
with the game's bodies, hairstyles and skin code.
