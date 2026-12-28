# Troll, lich, wraith and the walking dead (2026-12-27)

sneed (2026-12-27): "id like to see variations of fantasy world monsters ... a troll would be good, a lich, a wraith", "id go for a skeletal lich btw no flesh. but with lich attire", "quality fluid movements physisc
etc. and dismemberment on death as a thing too like other monster". Also for the fantasy game that will be copied from this one.

- **Six bodies** made by rule: troll (two sizes, five hides), lich, wraith, skeleton, dead guard, dead knight (four looks each). [troll.md](../design/troll.md), [undead.md](../design/undead.md).
- **Rules for anybody**: `race.raises` (one that calls others up, who fall when it does), `gaze.hands` (rays from a hand), `madeOf` bone and shroud, `carry.sits` and `carry.hides`, heaps of bones that get up (`Lurk`, `Spring`).
- **Sounds**: 39 cues, 139 files, by Astra. **When they come**: 7 incidents, days 5 to 28.
- **Shared tools changed**: arms keep their length when led by the elbow (`rig.py`), a check for it (`moves.py`), glow sheets (`body.py`), worn cloth comes to rest for good 2.5 s after the body under it (`LooseDrape.cpp`).

- **12-28**: two trolls in Astra's iron and river gear; no two alike (size, build, colour, scars); all move by recorded people, the wraith by a wave through body and cloth.

Holds all of `h89diy` (dungeon monsters, 38f5bfd8) and `oci0ou` (golems, elementals, recorded movement, marks in the game, f9ac0926): this one branch is every new monster.

**For the PC**: `dqobqy/*.tar.xz` in the project files (listed in `assets/pc_files.txt`; `tar -xf` opens them; models into `Rim3D_Codex`, `Marks.tar.xz` into `assets/raw/`), then the art steps `codex-models`, `animal-art`, `monster-marks`
and the sounds. **Never compiled in Unreal yet.**

Things to look at in the game first: the lich's bolt leaving its hand, skeletons rising round it and falling with it, the troll's loincloth on slopes, the wraith's rags at low frame rates.

Tests 12-28 (cloud, commit 7707ad15): 4128 of 4130 unit tests and all 50 simulated games pass; uecheck and check_defs clean. The two failures are the ready-made hospital (3 pieces refused on a slope) and aircraft hangar (856 cells out of
reach) in `PresetBuildingsTests`; the golem thread saw the same two on the branch underneath. Nothing here touches them.
