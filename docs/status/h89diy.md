# Dungeon monsters: spiders, mimics, slimes, mindleeches (2026-12-28)

sneed (2026-12-27): "id like to see variations of fantasy world monsters ... quality fluid movements physisc etc. and dismemberment on death as a thing too like other monster. do mindflayers too".

- **Eleven bodies** made by rule: three spiders, two mimics, three slimes, three mindleeches; twelve more colours; small and grown sizes. [dungeon-monsters.md](../design/dungeon-monsters.md).
- **Rules for anybody**: `race.splits` (cut down, it gets up as smaller ones, unless it burnt), `Lurk` and `Spring` clips for what lies in wait, `jelly` (a see-through skin), `carry.melts`, robes on a net of chains.
- **Sounds**: 46 cues, 206 files. **When they come**: 14 incidents.

Built on `rjaht2` and holds the troll thread's branch `dqobqy` up to 1e9c8b7a (shared `swing.py`).

- **2026-12-28**: the elder has six whole feelers and a robe no leg comes through; mimics have proper hands; the tar is solid, wet and black with bones, swords and a helmet in it (no longer `jelly`).
- **Movement** (sneed: "movements seem rigid robotic, needs natural full body fluid motions with proper gait swings"): springs and weight in everything made by hand (`weight.py`, any monster can have it), recorded people under the mindleeches.
- **No two alike**: size, belly, jaws, tongue, feelers, lumps, colour, cuts, mould, mud and burns for all 14, and five new paint and robe colours (`recoat.py`).

- **Legs stay in the robe of a dead one**, a rule for every robe and sleeve (`LooseDrape.cpp`, test "A leg that kicks stays in the robe"): in nine falls a fifth of each leg was outside before, now about 1 percent. Mindleeches got knees and thighs under it (`thighs.py`).
- **Film**: `h89diy/den-monsters.mp4` in the project files; `no-two-alike.jpg`.
- **Online run of 38f5bfd8**: everything passed but three older tests: two in PresetBuildingsTests (hospital on a slope, wiring of the aircraft hangar and hospital), and on Windows a crash in ProcgenMapTests "a loaded game has the same rock over a tunnel dug before it was saved" (from the dug rock work). Nothing of this branch touches those.

**For the PC**: see `assets/pc_files.txt`, then the art steps `codex-models` and `animal-art` (new: `JellyArt.h` makes `M_<model>_Jelly` beside each slime). **Never compiled in Unreal yet**; `uecheck.py` is clean.

Things to look at in the game first: whether the slimes' skin is clear enough at noon and at night, the mimic opening on a slope, and a robe on stairs.
