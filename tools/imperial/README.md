# The imperial ship's scripts

Need: `pip install bpy==5.3.1 pillow numpy`, ffmpeg. Everything is rebuilt by script; models, sheets and films are not in Git.

| Script | What it does |
|---|---|
| `islib.py`, `ornaments.py` | the kit: plates, pipes, windows, machinery; the orbit star, scrolls, sun discs, name boards |
| `guns.py`, `ship.py`, `inside.py`, `decks.py` | the guns, the outside, the rooms (`decks.py`: engine room, quarters, mess, armoury) |
| `roomkit.py` | walls, ribs, floors, ceilings, doors, crates and the list of lamps |
| `passages.py` | passages, crossings, door frames and leaves, the hangar's cradle |
| `deck_plan.py <../../data/ships/imperial_deck.json> [--look top.png]` | lays rooms and passages out as one deck and measures the solid shapes; `--views` prints the smoke test's cameras |
| `furniture.py` | what stands in the rooms: command cradle, desks, seats, chart table, racks; `inside.py --room trial --view 1..6` shows it by itself |
| `make_screens.py <out>` | the sheet with twelve screen pictures and the chart table's city |
| `make_sheets.py <scans> <out>` | tiling 2K sheets from ambientCG scans (CC0): Metal007, 021, 022, 046A, 048C, MetalPlates013, PaintedMetal011, DiamondPlate008C, Scratches003, 005, Fabric030, Leather026 |
| `emblem.py <tex> <out>` | the Concord's emblem: shape, sheets and mesh, the one source for all of it (`docs/design/imperial-style.md`, "Emblems") |
| `flat_emblem.py <out> [assets/ui/icons]` | the emblem as see-through pictures for signs, and the three faction icons |
| `new_emblem.py <pieces> <emblem sheets> <out> <piece> ...` | puts it on finished armour, weapons and robots without repainting; run it after `run_paint.sh` |
| `suit_emblem.py` | carries it from there into the skinned suits (no body or new rig needed) and compares every bone and corner |
| `make_micro.py <scans> <out>` | close-up sheets for small parts: cast, brushed, paint, weave, leather (Metal009, 027, 046A, 021, PaintedMetal011, Fabric061, Leather026) |
| `close_up.py` | the same sheets on painted suits and weapons in preview pictures |
| `clean_cloth.py <folder> <piece>` | clean crimson, gold thread and stitches on finished suits, without painting again |
| `smooth_sash.py <pieces> <suits> <new suits> <model>` | soft shading on belt and shoulder sashes, in the pieces and the skinned suits; run after `clean_cloth.py` |
| `make_detail.py` | the shared plate detail and wear sheets |
| `make_defs.py` | writes `data/defs/ShipGuns` and `data/defs/Ships` from the model, so guns sit where they are drawn |
| `make_sounds.py` | the six sounds, from CC0 freesound recordings (list inside) |
| `scene.py` | pictures of the outside; `--city` lays it at true size for the Thalassa views, `--save` keeps the .blend |
| `inside.py <sheets> <out.png> --room hangar\|corridor\|bridge\|engine\|quarters\|mess\|armoury [--view 2] [--suits <v4wpke models/legion>]` | pictures of the rooms; `--room deck --view <name in deck_plan.VIEWS>` shows them joined |
| `export_models.py <out>`, then `--join` | game models: every piece, gun part and room as GLB at full detail (Nanite thins it out), the whole ship for far away in 3 levels, `ship.json` with every place (copy it to `data/ships/imperial_cruiser.json`) |
| `film_dump.cpp`, `film.py`, `film_fx.py` | the film: the sim plays the fight, Blender draws what moves, fire and sound are laid on |

Engine fire frames: `tools/fire_sim_preview.cpp` writes `jet.rgba`.

Finished models and sheets (2026-12-22): project files `bhmdtz/kit/imperial_ship_kit.tar.xz` (`models/`, `tex/`). Before the PR's PC test unpack it into
`Rim3D_Codex\ImperialShip`; the art step `imperial-art` (commandlet `ImperialArt`) makes the game's meshes and materials from it.
