# Troll, lich, wraith and the walking dead (2026-12-27)

sneed (2026-12-27): "id like to see variations of fantasy world monsters ... a troll would be good, a lich, a wraith", "id go for a skeletal lich btw no flesh. but with lich attire", "quality fluid movements physisc
etc. and dismemberment on death as a thing too like other monster". Also for the fantasy game that will be copied from this one.

- **Six bodies** made by rule: troll (two sizes, five hides), lich, wraith, skeleton, dead guard, dead knight (four looks each). [troll.md](../design/troll.md), [undead.md](../design/undead.md).
- **Rules for anybody**: `race.raises` (one that calls others up, who fall when it does), `gaze.hands` (rays from a hand), `madeOf` bone and shroud, `carry.sits` and `carry.hides`, heaps of bones that get up (`Lurk`, `Spring`).
- **Sounds**: 39 cues, 139 files, by Astra. **When they come**: 7 incidents, days 5 to 28.
- **Shared tools changed**: arms keep their length when led by the elbow (`rig.py`), a check for it (`moves.py`), glow sheets (`body.py`), worn cloth comes to rest for good 2.5 s after the body under it (`LooseDrape.cpp`).

Holds all of `h89diy` (dungeon monsters) up to 36cfd076, and with it `rjaht2`, `kk0xs1`, `vkx5yl`.

**For the PC**: see `assets/pc_files.txt`, then the art steps `codex-models` and `animal-art`. **Never compiled in Unreal yet.**

Things to look at in the game first: the lich's bolt leaving its hand, skeletons rising round it and falling with it, the troll's loincloth on slopes, the wraith's rags at low frame rates.

## Merging with oci0ou (golems, elementals)

A trial merge there (12-27) conflicts in 19 files. Most are lists where both sides add rows (keep both). By hand: Sim.cpp, Haunts.h, Snapshot.h, AnimalActor.cpp, HardBreak.cpp/.h and body.py, moves.py, pack.py in
`tools/monsters`. Take this branch's side for `rig.py`, `LooseDrape.cpp` and the glow sheets in `body.py`; from theirs keep the second look at patches the bake missed, `STIFF`, `off_the_ground()`, `LIVE`, `LAMP`.
