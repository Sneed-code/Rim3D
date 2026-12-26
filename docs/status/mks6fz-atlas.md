# mks6fz-atlas: the first medium pack after the big ones (2026-12-26)

Branch `claude/project-thread-mks6fz-atlas`, on the pack `world` (f06cec4ca). Three finished branches that need hardly any art step. Never compiled in Unreal.

| Holds | What it is |
|---|---|
| hdzu1q 4659e89a4 | the home world set by hand, highways, a clear world map, all nine districts of Thalassa (le650g 61eee14f) |
| vxlrzf 0535b73cf | main quest three: the call, the hidden village Bask, the chip |
| kkk71h 89d8c79f4 | the missing pictures of buildings, things, jobs, talents and spells |

Made to fit here:
- The village of quest three stands on the tile the home world keeps for it (`World::reservedTile("lizard village")`), and never on a place that sleeps in the connected world (`Sim::makeVillage`).
- A map let in later in the connected world learns of the village before its settlement is built (`Sim::adoptOtherMap`).

## Before its PC test
- Files: `le650g/city-district-add/` (6 parts), `vxlrzf/longnoon-models.tar.gz` into `Rim3D_Codex`. `pack_files.py` must find nothing missing.
- Art steps: `district-art` once, `codex-models` and `codex-art` for the three pieces of quest three.
- Smokes by hand: `worldmap devtravel railway joinedwalk quests scenes profile load handson`.
- Look at: `worldmap` (borders, road plates, names), tile 77,28 (a highway), a tile of each district, frame time on Low in Crown Centre and the Stacks, `scenes_held`, `quests_call`.
