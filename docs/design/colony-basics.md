# The colony's own furniture, benches, machines, turrets and stored goods

sneed (2026-12-27): use Astra's spare allowance on the art the game still needs. The oldest and plainest models were the things the
player builds first, so 110 of them were made again by Astra, with the same scanned materials as the pre-made buildings.
A third round added 44 goods (metals, wood, cloth, parts, meals, drinks, medicine) and 14 pieces for the throne room, chapel and laboratory. A fourth added 46: the ship's parts, the gene and machine laboratories, sofa, clock, rugs, party things and the
raiders' siege machines (modelled for their 2.5 times size). A last ten: sculptures, ship chunk,
gibbet cage, Ur board, ideogram, sleeping and meditation spots, vac barrier. 224 in all.

| Where | What |
|---|---|
| project files `ro6qp7/colony_basics/` | the finished models (`pieces/`), their pictures (`textures/`), reports, and `sheets/overview_1..3*.jpg` to look at |
| `tools/colony_basics/pack.py` | lays them out for the PC and writes `tools/colony_basics/pieces.json` |
| `tools/colony_basics/wire.py` | writes `assets/colony_basics_art.json`, the defs' model lines, and takes the older models out of `assets/codex_art.json` |
| art steps `colony-basics-models`, `colony-basics-art` | read `Rim3D_Codex\_colony_basics\`, a new folder; the older models' files are not touched |

## Rules

- **Same name, same size, same place.** Each model keeps its def's name, footprint and height, seat and mattress heights, front to
  Blender -Y (the def's north), origin in the middle of its cells on the floor. Nothing in the sim changed.
- **Half built:** `<Name>__Frame` is `visual.frameMesh`, shown while the thing is being built.
- **Goods** (`"kind": "item"`) are one piece each, laid 3 to 6 times for a stack; no half-built look. The tools colonists hold name `Toolkit` as
  their def in `codex_art.json` and stay as they are.
- **Shelves** show their stacks: `visual.storeSlots` (six on the shelf, three on the small one).
- **Moving parts** keep the old names and clips (tailor bench, both smithies, wood generator, power switch, ship sensor, ship computer, keel, body pod, chemreactor, orb, loudspeaker, droner). The watermill's wheel is a
  `visual.rotor`.
- **Pictures are shared.** A material is `FT_N_<what>`, the same slot and the same picture as in the pre-made buildings, in the same Unreal
  folder. Only screens and coals are a model's own.
- **Glass and liquids** are shared slots with their opacity in the picture (`FT_N_ClearGlass`, `ClearFrosted`, `ClearAmber`, `ClearFluid`, `ThinFluid`, `RedFluid`, `DarkRedFluid`,
  `AmberFluid`).
  Those models can't be Nanite and get plain far versions; the rest are Nanite.
- **Turrets** were modelled with the barrel to +X; `pack.py` turns them to face north at rest, as the game expects.
- **Fire:** the torch and the two fire bowls have their flame and light at the new models' fuel (`FIRE` in `wire.py`).
- **Bulbs** are the lamp kit's (`lamps.md`), fitted by `pack.py`: floor lamp, floodlight, sun lamp, trade beacon, band node, toxifier, landing beacon.
- **Made of the player's material:** the delivered files mark those parts `FT_N_Stuff_<what>`; `pieces.json` lists them (`stuff`). The game
  does not tint models by material yet, so `pack.py` drops the mark. That is where to start if it ever should.

## Not done

- Still the older models, because they have many moving parts: large thruster and lift engine. Also hive things and cargo pods.
- Turrets, telescope, dishes, drill, transport pod hatch and casket lid are modelled as separate parts with their pivots (see
  `reports/pieces_*.json`), but the game draws each as one model, as before.
- The server rack stays the older model: ruined racks in old sites (`SX_Rack*`) draw with its pictures.
- The vent stays the older model: the new one is a thin plate, and our vents go right through a wall.
- Soil edges of the mines are a little jagged; the bellows' leather does not fold.

## Adding or redoing one

Put the GLB in `pieces/`, its facts in a `reports/pieces_*.json`, then `pack.py`, `wire.py`,
`python3 tools/solids_cloud.py <pieces> <Name>`, `python3 tools/check_defs.py`, and copy the pack to the PC.
