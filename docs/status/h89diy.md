# Dungeon monsters: spiders, mimics, slimes, mindleeches (2026-12-28)

sneed (2026-12-27): "id like to see variations of fantasy world monsters ... quality fluid movements physisc etc. and dismemberment on death as a thing too like other monster. do mindflayers too".

- **Eleven bodies** made by rule: three spiders, two mimics, three slimes, three mindleeches; twelve more colours; small and grown sizes. [dungeon-monsters.md](../design/dungeon-monsters.md).
- **Rules for anybody**: `race.splits` (cut down, it gets up as smaller ones, unless it burnt), `Lurk` and `Spring` clips for what lies in wait, `jelly` (a see-through skin), `carry.melts`, robes on a net of chains.
- **Sounds**: 46 cues, 206 files. **When they come**: 14 incidents.

Built on `rjaht2` and holds the troll thread's branch `dqobqy` up to 1e9c8b7a (shared `swing.py`).

- **2026-12-28**: the elder has six whole feelers and a robe no leg comes through; mimics have proper hands; the tar is solid, wet and black with bones, swords and a helmet in it (no longer `jelly`).
- **Movement** (sneed: "movements seem rigid robotic, needs natural full body fluid motions with proper gait swings"): springs and weight in everything made by hand (`weight.py`, any monster can have it), recorded people under the mindleeches.
- **No two alike**: size, belly, jaws, tongue, feelers, lumps, colour, cuts, mould, mud and burns for all 14, and five new paint and robe colours (`recoat.py`).

**For the PC**: see `assets/pc_files.txt`, then the art steps `codex-models` and `animal-art` (new: `JellyArt.h` makes `M_<model>_Jelly` beside each slime). **Never compiled in Unreal yet**; `uecheck.py` is clean.

Things to look at in the game first: whether the slimes' skin is clear enough at noon and at night, the mimic opening on a slope, and a robe on stairs.
