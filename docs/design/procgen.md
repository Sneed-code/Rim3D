# Generated forests, ruins, caves and houses

What the map generators make and how it reaches the game. sneed asked for it on 2026-12-20 to 22 ("show me how realistic
it can get", "do it all"). The generators are plain C++ in the sim, all numbers in `data/defs/Rules`.

| Part | Code | Rules | In the game |
| --- | --- | --- | --- |
| Forests | `ForestGen` | `ForestRules.json` | yes, on maps of the biomes in `biomes` |
| Ruins and wrecks | `RuinGen` | `RuinRules.json` | yes, new games |
| Caves and mines | `CaveGen` | `CaveRules.json` | yes, on maps with mountains |
| House interiors | `InteriorGen` | `InteriorRules.json` | settlements of walled-in factions |
| Highways | `tools/procgen/highways` | there | no, goes in with the city generator |
| Gun and vehicle part kits | `tools/procgen/partkits` | there | no, waits for the remade gun and vehicle parts |

## How a map is made

`Procgen` (`Procgen.h`) runs the generators for one map, only on maps of 192 m or more a side.

1. `shapeLand` runs every time a map is made, new or loaded, from the map's seed. It carves the caves and mines out of the
   rock, plans the ruins, digs their craters and crash gouges, and replaces the scattered plants of a jungle map with the
   forest's. The forest puts vines on trunks and leaves clearings and trails.
2. `placeSolids` gives fallen trunks, wrecks and cave columns a solid body, so nobody walks or shoots through them
   (`Map::setStandingSolid`).
3. `buildRuins` runs in a new game only: walls with damage and holes, floors, upper floors, furniture, thin roofs and loot,
   all of them ordinary things that are saved like any others. Nobody owns them. Cells on a road are skipped.
4. `placeHives` puts hives in the deep caves, in a new game only.

`MapFeatures`' old ruin outlines are used only where `RuinGen` made none.

**A save from before this change has its caves and trees made anew**, so old saves of big maps may show rock or trees
where there were none. Start a new game.

## Cosmetic pieces

Vines, roots, logs, mushrooms, rubble, car wrecks, stalactites and the like are `ProcPiece`s in `ProcDress`, in chunks of 32 m.
They are not saved and not part of the state hash. Each hangs on something: the ground, a tree, a building or nothing. When
the tree is felled or the wall is gone the piece goes too: the sim looks at a few chunks a step and raises the version of a
chunk that changed.

`UProcDressSubsystem` draws them instanced, in regions of 128 m, and rebuilds a region when a chunk's version changes. A kind
whose mesh is not in the project is skipped and named once in the log (`LogProcDress`). Small pieces fade out sooner and the
smallest cast no shadow. A new game draws all of it at once; over a tile's edge it is spread (`joined-world.md`). Console: `ProcDress.Enable`, `ProcDress.CullM`,
`ProcDress.WindM` (how far vines and the like move). Forest pieces take a plant library model where one fits the spot and is held
the same way (`dressPick`, `docs/design/plant-library.md`); the others keep their own mesh.
Per-instance data: moss, wet, weather, tint (0 to 3).

## Houses in settlements

A walled-in faction's 3 x 3 base gets four long houses round the yard. The first is a barracks, the others are drawn from
`SettlementRules.houses`. `InteriorGen` plans walls, windows, doors, floors and furniture so that every room and every
work place can be reached. Only furniture the game already has is placed. Clutter on tables, wall and ceiling fittings are
in the plan but the sim has no thing for them yet. Tribes keep the simple rooms.

Cave and mine pieces: `cave-kit.md`.

## Preview renders

`tools/procgen/<part>/scene_real.py` builds a scene from the generator's own output in Blender with the free photo scans
(Megascans, Poly Haven) and renders it at eye level. The renders show what the rules lay out and which materials they ask
for. **They are not the game**: most of those meshes are not imported into Unreal yet.
