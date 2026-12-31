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

## Dug rock

What a player digs out under a mountain (tunnels, rooms) and the generated old mines get the same rough ceiling and floor, by one
rule (`DugRock.cpp`, numbers under `dug` in `CaveRules.json`). Walls there are the scanned cliffs' (`natural-cliffs.md`), natural
caves have `caveGenRoughen`, the insect lair is one grown surface of its own.

- One ceiling and one floor piece for every 2 x 2 cells with something dug in them, in the middle of what is dug, laid along the
  floor's slope; crumbled stone along the walls, a few pebbles. The look of a spot depends only on the spot: digging on next door
  changes nothing.
- **Head room**: rock never hangs lower than `headM` (3.25 m) over the floor, `mineHeadM` (3.65 m) over an old mine's timber. A piece that
  doesn't fit is made flatter, then smaller, then left out. It stays inside the mountain and at most 0.15 m out of a mouth.
- **Feet**: floor pieces are 3 to 6 cm high. None beside rails, under a building or a built floor. The ceiling stays over a finished room.
- Looks only: nothing is saved, nothing blocks. `ProcDress` lays a chunk again when the map's terrain changed there.
- In Unreal (`UProcDressSubsystem`): rock pieces get the map's rock colour with every piece; cave ceilings and dripstone hide with the
  roofs in the colony view (their shadow stays); digging redraws only the rock kinds of that region; the player's camera stays 3.05 m
  over the floor at most while both it and the colonist are under a mountain.
- Cost: 25 to 31 ceiling pieces (14,600 faces each) and as many floor pieces (10,000 to 15,000) for 100 m2 of dug floor, plus some 45 small ones where walls are near. All Nanite
  and instanced: 6 kinds, so up to 6 more draws for a 128 m region that has any. No new textures or models.

Preview of a tunnel: `simrun ... --dress-json dug.json --region X,Y,W,H --dig X,Y,W,H` (more than one `--dig` is fine).

Preview: `simrun --seed 777 --size 512 --days 0 --dress-json land.json`, then `tools/cavekit/cave_scene.py` in Blender.

Everything here breaks (`insect-lair.md`, "Everything breaks"): dripstone columns are rock of their own (`Rock_CaveColumn`), wall faces,
ledges and spikes go with the rock cell that holds them.

Not made yet: the `MS_*` Megascans pieces in the list (stains, limestone rocks) have no import step; the game skips them.
