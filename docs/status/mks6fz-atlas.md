# mks6fz-atlas: the first medium pack after the big ones (2026-12-26)

Branch `claude/project-thread-mks6fz-atlas`, on the pack `world` (f06cec4ca). Three finished branches that need hardly any art step. Never compiled in Unreal.

| Holds | What it is |
|---|---|
| hdzu1q 4659e89a4 | the home world set by hand, highways, a clear world map, all nine districts of Thalassa (le650g 61eee14f) |
| vxlrzf 0535b73cf | main quest three: the call, the hidden village Bask, the chip |
| kkk71h 89d8c79f4 | the missing pictures of buildings, things, jobs, talents and spells |
| 7wlqjd 159041137 | the start on the shore: tile 78,28, map plan Homeshore; look at the frame rate there with the sea in view, and road and railway entering Highgarden |

Made to fit here:
- The village of quest three stands on the tile the home world keeps for it (`World::reservedTile("lizard village")`), and never on a place that sleeps in the connected world (`Sim::makeVillage`).
- A map let in later in the connected world learns of the village before its settlement is built (`Sim::adoptOtherMap`).

## Before its PC test
- Files: `le650g/city-district-add/` (6 parts), `vxlrzf/longnoon-models.tar.gz` into `Rim3D_Codex`. `pack_files.py` must find nothing missing.
- Art steps: `district-art` once, `codex-models` and `codex-art` for the three pieces of quest three.
- **Smokes to add by hand:** `devtravel railway joinedwalk quests scenes profile load`.
- Not asked for, no pass on main yet (pr-lessons 43): `worldmap`, `handson`. `worldmap` is the only one that draws the new map: play it once by itself on the compile copy first and look at its pictures.
- Look at: `worldmap` (borders, road plates, names), tile 77,28 (a highway), a tile of each district, frame time on Low in Crown Centre and the Stacks, `scenes_held`, `quests_call`.

## Gate (2026-12-26, only what this pack changes)
- 1, 2: every PC check it touches was played through on the game's rules in the cloud: `quests` (the call comes after 10 steps, with and without a world), `devtravel` (friendly town, enemy town, Thalassa with an open
  match), `railway` (port and city station), `joinedwalk` (walks out, boards, crosses the line). All eight other districts can be travelled to on the home world. No changed number that a check names.
- 3, 4, 5, 13: no new clock; `scenes_held` waits for the scene to play. 7: Longnoon's three models are listed; the districts' files too. 8: no new commandlet. 9: uecheck clean, sim compiles as one file. 18: no new smoke.
- 10, 11, 12, 14, 20 to 26: don't apply.
