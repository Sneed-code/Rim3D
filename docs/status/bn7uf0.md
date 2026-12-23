# The fixed tropical start location, 1 km start map, work square (2026-12-23)

Branch `claude/project-thread-bn7uf0`, on top of `mks6fz-empire`. No PR until the line is clear. Never compiled in Unreal.
Design: `docs/design/start-location.md`, work square in `docs/design/areas.md`, far land in `docs/design/outer-land.md`.

**In it**

- Every new game starts on the same world (`Homeworld.json`): a supercontinent with archipelagos, Thalassa on its ocean coast at tile 84,27, the start
  tile 77,29 in tropical rainforest one tile from the shore, the big range to the south. "Random world" is a tick box under *Map size and world*.
- The start map (`Homeland.json`): middle 500 m planned by hand (landing meadow, fields, glades, lakes, quarry hill, lookout), the rest by rules.
  Kept free: `lair` (345,350), `ship` (800,640), `oil` (560,705). Soft hills, green rock tops, clearings with few trees.
- Default map size 1000 m; 500 m can still be picked and holds the same plan at half scale.
- Work square round the map centre (`SetWorkSquareCommand`), 500 m by default, up to the whole map; colonists on foot take no jobs outside.
- Old saves keep the world and the map they were made on.

**What 1 km costs against 500 m** (cloud machine, one core, `simrun`)

| | 500 m | 1000 m |
| --- | --- | --- |
| Making the start map | 2.1 s | 6.8 s |
| Memory, whole sim | 101 MB | 252 MB |
| Save file | 3.0 MB | 12.1 MB |
| Writing the save | 17 ms | 45 ms |
| One step, new colony | 0.17 ms | 0.21 ms |
| One step, 30 colonists + 300 tame animals (512 / 1024 m) | 1.5 ms | 2.4 ms |
| Sim time per frame at 3x speed, same colony | 2.2 ms | 3.6 ms |
| Slowest step after the first | 8 ms | 10 ms |

The two 30-colonist rows are the `--perf` map (temperate, no work square). Nothing here needed fixing.

Cloud tests: all pass (`unit` in three parts, `check_defs`, `uecheck`, all sim files compiled as one). `simrun_visit` takes 5 minutes by itself.

**Only the PC can prove**

- That the Unreal side compiles: new game menu, work square buttons and its line on the ground.
- Frame rate and load time on the 1 km map (about 460,000 plants and trees on it, 84,000 trees round it), and video memory.
- The river past the map edge: in the previews its far stretch shows as broken patches (the preview grid is coarse there); check it in the game.
- The look: far mountains and coast (`outlook`), green rock tops, clearings from eye level and from above.

**For who comes next**

- Before the first build with this reaches sneed's PC the plan may still change freely. After that it is frozen (see the design doc).
- `outlook.tileSpanM` (3500) only spreads the far land in view. If tiles get joined (branch qqbk8o) it must equal the real tile width, and the outlook tuned again.
- Floating rocks (7hxvjo): stay off `map.plan()->keepClear`, use the tile's `mapSeed`. Railway (7wu4mf): towns and tiles above won't move.
