# The cave and mine kit

`tools/cavekit/cavekit.py` models 40 pieces by rule from a seed and paints them with photo scans (Poly Haven, ambientCG, CC0).
Metres, front to -Y, origin at the bottom centre. Art steps `cave-kit-models`, `cave-kit-art`; list `assets/cave_kit_art.json`.
Plain rock pieces go on `M_RockPBR`, so they take the map's rock colour (`means` in the list).

`CaveGen` lays them (`CaveRules.json`):

- **Walls** (`wallDressing`, `caveGenLineWalls`): faces follow the wall's smooth line, where half of what is round a place is
  rock, not the steps of the cells. A face is as wide as it can be without a side sticking out into the cave. A corner of
  rock that sticks out gets a half column.
- **Ceilings and floors** (`roughing`, `caveGenRoughen`): a skin of overlapping rock every 2 m, never lower than 3 m over the
  floor; floors a few cm high. Straws, fallen blocks and rimstone dams beside pools. Its own stream of chance.
- **Loose stones**: what has crumbled off lies along the walls (`Cave_Foot_*`, `footChance`); pebbles lie thick in some
  stretches and hardly at all in others (`Cave_Pebbles_*`, `pebbleChance`).
- Floor pieces have their zero at the ground: put them at the ground's height, not under it.
- `CavePiece` sizes are metres; `Procgen.cpp` turns them into times the model's own size. (Before, a 4 m wall was drawn 16 m.)

Preview: `simrun --seed 777 --size 512 --days 0 --dress-json land.json`, then `tools/cavekit/cave_scene.py` in Blender.

Everything here breaks (`insect-lair.md`, "Everything breaks"): dripstone columns are rock of their own (`Rock_CaveColumn`), wall faces,
ledges and spikes go with the rock cell that holds them.

Not made yet: the `MS_*` Megascans pieces in the list (stains, limestone rocks) have no import step; the game skips them.
