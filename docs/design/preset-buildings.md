# Preset buildings: Frontier Tropical (sneed 2026-12-15)

sneed approved 18 concept pictures (`/mnt/project-files/building-concepts/`, review page
https://claude.ai/artifact/3FnCJiervFFUxrDyPe2j1Q) and asked for them as **Pre-made blueprints** he can place and
test. All the parts, beds and tables included, come from Codex **Astra 6.3 (HIGH, final quality: `tools/astra_final_quality.md`)**. Every part can be destroyed and
has its own hit points. Destruction looks physical, repairs fill the gaps, and every part has sounds.
This doc is the spec. The Astra build thread follows it.

Precedent: the vehicle workshop (`tools/workshop/`, 5dqnoh) and the star port (`tools/starport/`, pijurp,
`docs/design/star-port.md`) follow the same path: a layout is turned into a kit, Astra builds the kit, `make_preset.py`
writes the defs and the blueprint, and the PC imports the result. This kit is bigger: 198 pieces shared by 18 buildings.

## Files

| File | What |
|---|---|
| `tools/presets/kit.py` | every kit piece: batch, kind, footprint, game def it copies (`base`), material, label, what to model, moving parts, storage slots |
| `tools/presets/plans.py` | the 21 floor plans as text grids (one per level, north at the top), rooms, furniture, roofs, roof fittings, zones |
| `tools/presets/layout.py` | checks the plans and writes `layouts/<id>.json` (every piece instance with cell, level, facing and Blender transform); `--png` draws `plans/<id>.png` and `plans/contact_sheet.jpg` |
| `tools/presets/make_preset.py` | kit + layouts + Astra's `pieces.json` → `data/defs/Things/FrontierTropical.json`, `Terrain/FrontierTropical.json`, `SoundCues/FrontierTropical.json`, research unlocks, `data/blueprints/FT_*.json`, `assets/codex_art.json` entries |
| `tools/presets/assemble.py` | puts a building together in Blender from the finished pieces for a look, stored weapons included |
| `tools/presets/sounds.py` | the sound cue list (what each sounds like, loop or not, volume, range) |
| `tools/presets/make_briefs.py` | writes the Astra briefs in `tools/codex_assets/astra/presets/` from kit.py and sounds.py |
| `tools/presets/run_ft.ps1` | PC job: one Astra batch run (pcqueue), then a note pushed to the branch |

The checks `layout.py` runs on every plan:
- every row has the right width and only known characters;
- walls join into piers at corners, tees and ends;
- each ceiling or upper floor cell is held by walls, columns or doors below it, or lies inside a ring of them (the
  game's `ceilingOverWalls` rule);
- there is no ceiling over a stair or ladder;
- every stair and ladder lands on a floor;
- furniture stays inside the plan, does not overlap, and stands on a floor;
- wall-mounted things have a wall behind them;
- every room can be reached from outside through doors, steps and stairs.

Today's result: 18 buildings with 6,273 parts in total, using 191 of the 198 kit pieces.

## Style: "Frontier Tropical Industrial" (the current tech tier)
- **Base:** a raised concrete plinth 0.5 m high on piers, with plinth steps and ramps.
- **Frame and walls:** sage-green steel portal frames. The walls are rendered off-white block on a plinth band.
- **Roof:** weathered off-white corrugated steel with deep eaves, gutters and rain tanks.
- **Openings:** teak louvres and insect-mesh verandas, roller doors on the work buildings, steel doors where security
  matters.
- **Details:** solar panels and turbine vents on the roofs, and safety-orange stencils.
- **Climate:** hot and wet, so everything is stained by rain, mould and red dust.

Later tech tiers get their own style and their own kit, built the same way.

## The grid
- One cell is 1 x 1 m and one storey is 3 m (`Map::kLevelHeightM`). Levels run 0 to 3 (`Map::kLevels` = 4).
- Walls fill their cell in the sim and are drawn 0.25 m thick on the cell's middle line, like the wall kits.
- **The plinth** is raised ground, 0.5 m high (two levelling steps of `kLevelStepM`). The rec hall stage is 0.75 m.
  Floors are terrain floors (`FT_F_*`) laid on it, so furniture stands on them as it does on any floor.
  - The plinth edge (`FT_K_Skirt`) is drawn by code along every edge where the plinth drops to the ground.
  - Steps (`FT_Steps`, 1 x 1) and ramps (`FT_Ramp`, 1 x 3) climb from the ground to the plinth.
- **Verandas and galleries** are closed rings of insect screens (`FT_W_Mesh`) or rails (`FT_W_Rail`), with screen
  doors or rail gates. Being closed rings means a ceiling and roof may sit over them.
- **Upper floors** use `FT_U_Floor` (timber) or `FT_U_Gallery` (steel grating), with steel stairs (1 x 3) or caged
  ladders (1 x 1).
- **Roofs:** every building's roof is a rectangle of ceilings (`FT_U_Ceiling`) with corrugated roof tiles (`FT_Roof`)
  on top. The roof is drawn from the `FT_R_*` pieces: sheet, ridge, eave with gutter, barge and gable louvre. Roof
  fittings stand on the slope: solar panels, tanks, turbine vents, dish and antenna.
- **Ceiling lights and fans** are placed by `layout.py` in free cells, about 5 m apart. Fans go in rooms of 16 cells
  or more.

## The 18 buildings
Each building's plan, rooms and furniture are in `plans.py`. You can see them in `tools/presets/plans/<id>.png`; on
those pictures 1 square is 1 m and the front is at the bottom.

| # | Building | Cells (x by y) | Levels | Rooms | Parts |
|---|---|---|---|---|---|
| 01 | Warehouse | 27 x 17 | 1 | Office, Storage hall (stockpile zone), loading dock | 475 |
| 02 | Apartment block | 18 x 11 | 3 | Flats 1-6 (2 per level), Laundry and lockers, outside stair and galleries | 707 |
| 03 | Barracks | 19 x 9 | 1 | Veranda, Bunk hall, Washroom | 248 |
| 04 | Mess hall and kitchen | 18 x 13 | 1 | Veranda, Dining hall, Kitchen, Pantry, Cool room | 335 |
| 05 | Cold store | 15 x 14 | 1 | Anteroom, Freezer, loading landing | 188 |
| 06 | Clinic | 20 x 13 | 1 | Waiting veranda, Hall, Treatment room, Office, Medicine store, Operating theatre, Ward | 383 |
| 07 | Research lab | 16 x 11 | 1 | Sample alcove, Lab, Server room | 247 |
| 08 | Fabrication workshop | 25 x 15 | 1 | Workshop (forge, lathe, fab bench, crane) | 430 |
| 09 | Power station | 22 x 17 | 1 | Battery room, Generator hall, fenced yard (solar, wind, fuel tank) | 206 |
| 10 | Hydroponics barn | 20 x 13 | 1 | Seed and harvest room, Grow room | 301 |
| 11 | Prison block | 22 x 13 | 1 | Cells 1-4, Corridor, Recruitment room, Guard station, Sick bay, Exercise yard (mesh roof) | 381 |
| 12 | Rec hall and bar | 18 x 12 | 1 | Deck, Rec hall (bar, stage, pool, poker, chess, piano) | 298 |
| 13 | Gatehouse and watchtower | 24 x 11 | 3 | West and East bunkers, Guard room upstairs, Lookout tower 9 m | 368 |
| 14 | Trade post and comms | 24 x 17 | 1 | Market hall, Comms room, Silver store, beacon pad, hitching shelter | 286 |
| 15 | Animal barn | 30 x 17 | 1 | Pens 1-3, Milking/coop/loft, Tack and shearing room, Aisle, paddock | 458 |
| 16 | Chemfuel refinery and brewery | 18 x 12 | 1 | Refinery hall, Brewery, Drug lab, Chemical cage | 303 |
| 17 | Colony HQ | 19 x 11 | 2 | Reception, Planning room, Armoury, Leader's office, Balcony | 436 |
| 18 | Family cottage | 15 x 12 | 1 | Living and kitchen, Bedroom, Bathroom, Hall, Deck | 223 |

## The kit (198 pieces, six Astra model batches)
All 18 buildings use the same pieces, so the style stays one style and Astra models each thing once.
`kit.py` is the list; the Astra briefs carry the full table.

| Batch | Pieces | What |
|---|---|---|
| FT_Shell | 36 | walls (block A/B, louvre, vent, glass, slit, heavy, inner, tiled, glass partition, cold panel, cage, hatch, insect screen, rail, tower lattice, lookout cabin, security wall, cooler wall), piers, fences, 12 doors and gates. **Goes first: it makes the shared material library every later batch uses.** |
| FT_Base | 31 | floor textures (concrete, tile, epoxy, timber, barn, straw, stage, deck, dock, yard, beacon pad), plinth skirt, steps, ramp, stair, ladder, upper floor, gallery, ceiling, mesh roof, roof kit (sheet, ridge, eave, barge, gable louvre), roof fittings |
| FT_Props_Living | 34 | beds (double, single, bunk), lockers, wardrobe, desk, chairs, kitchenette, fridge, shower, toilet, basin, sofa, armchairs, tables, bookcase, shelf, washer, TV, lights, fan, plants |
| FT_Props_Care | 25 | mess tables and benches, stove, butcher table, sink, pantry shelf, cold racks, carcass rail, hospital and operating beds, monitors, medicine cabinet/shelf/fridge, refinery, distillation column, drum filler/rack, brew kettle, ferment tank, barrel, drug lab |
| FT_Props_Work | 33 | pallet racking, pallets, forklift, cart, material racks, forge, anvil, lathe, drill press, fab bench, tailor bench, stonecutter, tool wall, crane beam and hoist, research benches, multi-analyser, server rack, generator, batteries, control desk, switchboard, fuel tank, solar array, wind turbine, hydroponics racks, pump, harvest table |
| FT_Props_Social | 39 | prison (cell bed, cell toilet, guard desk, CCTV, yard bench, pull-up bar), defence (sandbags, weapon rack, searchlight), trade (market counter, produce stall, comms desk, safe, beacon, antenna mast, hitching shelter, trough), rec (bar, bar shelf, kegs, stools, pool, poker, chess, piano, deck chairs), barn (animal beds, hay bin, milking stall, shearing table, nest boxes, hay loft), HQ (map table, gun rack, armour stand, ammo crate, reception desk, grand desk, flagpole) |
| FT_Sounds | 97 cues | see Sounds |
| FT_Assembly | (none) | builds all 18 from the layouts with the delivered pieces, renders them beside the concepts, lists misfits |

**Behaviour comes from the game's own defs.** Each piece's def is the child of the game def it copies, for example
`FT_P_Bunk` is a child of `Bed` and `FT_D_Roller` a child of `Door`. So the piece keeps RimWorld's numbers (cost,
work, hit points, comfort, power, research) and only its look and sounds are ours. Pieces with no game counterpart
are set dressing with our numbers by material: rain tank, toilet, forklift and so on (`make_preset.py DRESSING`).
Pieces that are made of stuff are placed by the blueprint in a fixed stuff that matches the look:
- block walls in granite blocks (RimWorld's stone hit-point factor applies);
- steel parts in steel;
- timber in wood;
- fabric in cloth.

**Customisation.** Every material has a tint mask: the ORM texture's alpha holds a paint mask. Later this lets the
player repaint trims, doors and frames (sage green, safety orange, teak) per building without new models. Wall pieces
come in A/B variants with different stains, and pieces get per-instance UV offsets so long walls never repeat.
Storage props are empty shells with `Slot` sockets, so what they show is what is in them (below).

## Storage shows what is stored
sneed: "storage props must show the items actually stored in them, not baked-in contents".
- Every storage prop's model is the **empty** rack, shelf, fridge, locker or bin. It carries sockets named
  `Slot01`, `Slot02` and so on: an empty, a point with a box size, the place where a stack sits. pieces.json lists
  them. `make_preset.py` copies them to `visual.storeSlots`.
- In the sim, these pieces store up to their slot count, using the shelf rule `storageStacksPerCell`. The kit field
  `storage.stores` gives the default filter (Food, Medicine, Apparel, Weapons and so on).
- The game draws each stored stack's own item model at its slot, scaled into the slot box. That covers food on
  pantry shelves, meat on the carcass rail, guns on the gun rack and books in the bookcase.
- Special cases:
  - **armour stand:** the stored apparel is worn by a bare mannequin;
  - **fuel tank:** a level gauge shows how full it is;
  - **hydroponics rack:** 3 tiers of 4 plants each, grown as plants (`growTiers`).
- Doors and lids on storage (fridge, locker, footlocker, wardrobe, safe) are separate parts that open while a pawn puts
  things in or takes them out, with the `open` and `close` sounds.

## Destruction, hit points, building and repair
Every part is its own thing with its own hit points, like any building.
- **Hit points:**
  - from the game def it copies, scaled by its stuff as in RimWorld (a granite block wall is sturdier than a steel
    one);
  - set dressing uses our per-cell numbers by material, for example steel 150, timber 100, glass 60;
  - timber and fabric burn (flammability 1.0), electronics a little (0.2).
- **Damage shows** on walls through the wall-holes system (`docs/design/wall-holes.md`, `WallFracture`). The kit tells
  it what each wall is made of:
  - block walls are Masonry;
  - the security wall and plinth are Concrete;
  - the steel and cold-panel walls are Sheet;
  - cages, rails and lattices are Frame.
  - Bullets chip holes, explosions blow chunks out and show rebar or studs, and repair trims the hit log back in
    proportion to the hit points restored.
- **Breaking:** when a part's hit points reach 0 it is replaced by its pre-fractured chunks (`<Piece>__Cnn`). These are
  physics bodies with real masses from pieces.json, flung by the blow that broke it, and they settle as debris that
  can be hauled away.
  - Glass parts shatter on their own (`_Glass`).
  - Door leaves have their own chunks.
  - Storage contents spill onto the floor around the part (code task).
  - **Support:** the existing structure rules decide what falls next. Ceilings need walls under them (span 5,
    ceiling support 6 cells). If half the ceiling under a roof goes, that roof falls (`Roof_Collapse`) and is
    rebuilt while repair is on. Upper floors and their furniture fall with their ceiling.
- **Building it:** a part under construction shows its `__Frame` model first:
  - walls: block courses half up on the steel post;
  - floors and steps: formwork and rebar;
  - props: the bare chassis.
  The finished part then rises round the frame as work progresses, with the build sound by material.
- **Repair:**
  - Colonists repair damaged parts to full hit points, which fills holes and chips in proportion to the hit points
    restored.
  - Destroyed parts of a placed preset leave a **rebuild plan** in the same spot, facing and stuff, the way RimWorld
    rebuilds after destruction. Repair rebuilds the whole structure that way: walls first, then ceilings, roof,
    doors and props. This is a code task.

## Sounds
Every part has the game's sound slots. `make_preset.py` fills them by material and kind; `sounds.py` lists every cue.
Astra's FT_Sounds run makes the WAVs, 1 to 4 variants a cue, played one at random.

| Slot | When | Cues |
|---|---|---|
| build | while it is being built | `FT_Build_<Material>` (Block, Concrete, Steel, Timber, Glass, Mesh, Panel, Fabric, Electronics, Ceramic) |
| hit | bullet, blow or blast hits it | `FT_Hit_<Material>`; roofs `FT_Hit_Roof` |
| break | its hit points reach 0 | `FT_Break_<Material>`; glazed walls `FT_Break_Glass`; roofs `FT_Break_Roof`; a falling roof also plays the game's `Roof_Collapse` |
| debris | its chunks land and settle | `FT_Debris_<Material>` |
| open / close | doors and gates; storage doors and lids when used | `FT_Door_<Type>_Open/Close` (Timber, Screen, Steel, Cold, Bars, Roller, Gate, FenceGate, RailGate, Paddock); `FT_Use_Fridge/Locker/Cupboard_*`, `FT_Use_Shelf_Steel/Timber` |
| loop | while it runs (power on), or ambient | machine hums (cooler, fridge, fan, washer, forge, lab, server, generator, battery, switchboard, wind turbine, hydroponics, pump, refinery, brewery, comms); `FT_Rain_Roof` under a corrugated roof while it rains; `FT_Louvre_Wind` at louvres and screens when windy |
| step | walking on it | concrete, epoxy, dock and yard floors: `Step_Stone`; tile: `Step_Tile`; timber floors: `Step_Wood`; deck and stage: `FT_Step_Deck`; gallery, stair and ladder: `FT_Step_Grate`; straw: `FT_Step_Straw` |
| work | a colonist working at it | `FT_Smith_Work`, `FT_Machine_Work`, `FT_Fab_Work`, `FT_Sew_Work`, `FT_Stone_Work`, `FT_Lab_Work` (other benches keep their game def's) |

Rules:
- Every cue has a tone fallback (`SoundCues` def), so the game plays something before the WAVs land.
- Loudness follows real life: a breaking wall is heard 80 m away, a fridge hum 15 m.
- Rain on the roof plays only under or next to a roof.
- `check_defs` keeps sounds and defs in step: every named cue must exist, and every cue must be used.

## Code tasks this kit needs
These are not in this PR. Each is a separate thread after the art lands; the build thread lists them in BACKLOG.md.
- **Blueprint plinth:** blueprint files carry `plinth` (cells and lift). Placing a preset plans the earthworks: raise
  the ground by levelling steps, then lay the floors. Steps and ramps go up it. The plinth skirt is drawn along
  exposed edges.
- **Blueprint zones:** blueprint files carry `zones`, such as the warehouse stockpile; placing makes them.
- **Corrugated roof style:** `FT_Roof` (a child of RoofGable, made of steel) is drawn from the FT_R_* pieces with deep
  eaves, gutters, barge flashing and gable louvres. Roof fittings stand on the slope.
- **Shelf storage and shown contents:** `building.storeShows`, slots, filters, stack display, mannequin, tank gauge.
  Also the storage open and close sounds, and spilling contents when the part breaks.
- **Bunk beds:** two sleeping slots (`building.sleepingSlots`).
- **Stacked hydroponics:** `growTiers`.
- **Ceiling fittings sharing a cell with furniture:** lights and fans (`hangsFromCeiling`) over a bed or table.
- **Rebuild plans for destroyed preset parts:** structure-wide repair, as above.
- **Brewery:** RimWorld has no electric brewery (beer is the fermenting barrel). `FT_P_BrewKettle` is set dressing
  until we decide; the barrels next to it do the work.
- **FT floor surfaces:** `visual.floorSurface` names the kit's floor textures.
- **Moving kit parts** (`visual.kitParts`; drawn where they rest since 12-26, nothing moves them yet): louvre blades open and shut; fans, turbine cowl, wind rotor and lathe chuck
  spin; the searchlight head sweeps; the hammock swings; the flag waves; the crane hook hangs.

## See-through and tinted pieces (12-26)
The 47 pieces of buildings 19 to 21 carry vertex colours that count, and glass, liquid and ice whose opacity differs from
piece to piece. `make_preset.py` marks them in `assets/codex_art.json`:
- `prep.tinted`: `codex_prep.py` keeps the vertex colours (white where a part has none) and gives each see-through material
  of the piece a slot of its own, `<Piece>_<material>`, with Astra's opacity in the colour map's alpha.
- `vertexTint: "FT_N_"`: GunArt multiplies the slots with this in their name by the vertex colours (parameter `VertexTint`).
- `nanite: false, kit: true, lods`: for pieces with a see-through material (`seeThrough` in `tools/presets/pieces/`).
- `visual.glassOwn`: the piece's `_Glass` part keeps its own glass instead of the windows'.
The GLBs name their pictures as `../textures/...`: copy `textures/` to `Rim3D_Codex/textures/` beside the piece folders.

## Finishes, roofs and windows (sneed 2026-12-27: too bland, no bars)
One kit, many buildings: a **finish** is the same piece in other materials, by rule, no new model. All of it is in `tools/presets/finishes.py`.
- `BUILDINGS` gives each building its wall and its roof: stores in sheet metal, homes in boards and plaster, what must hold in stone, the HQ in brick.
  A new building: one line there, then `make_preset.py`.
- `make_preset.py` writes a child def for each piece and finish in use (`FT_W_Pier_BrickDark`): `parent`, `building.sameShapeAs` (its solid shape) and
  `visual.finish` {material slot: material}. `FinishShared.h` lays it on buildings, sites, upper floors and the pieces of a wreck.
- The wall pictures are Poly Haven scans laid over 4 m as the kit's own render is (u = x / 4, v = height / 4 + 0.1), with streaks from under the
  eaves. Steel and wood are the kit's own pictures in dark grey, oxide and weathered brown. The step `preset-pieces` makes them on the PC (4K,
  needs internet). Their materials come from a sample board, `finishes.glb` (def `FT_X_Board`): a new finish needs its square on it.
- Roofs: `visual.roofSheet` of the wall under a roof picks its sheet (`roof_sheet_worn`, `_rust`, `_dark` in `assets/stuff_textures.json`); the gable
  is the wall's own material (`UPitchedRoofSubsystem::SideOf`).
- Windows: plain glass everywhere; slats only in `LOUVRES`. Pieces with `FT_Glass` are `seeThrough`, so they aren't Nanite.
- Verandas: a post at the ends and every third cell, the rail alone between (`FT_W_RailLow`, cut by `codex_prep.py` "cutAbove"). One ceiling
  lamp in 16 cells is a lamp (`...Dark` has none).

## Standing on the land
- All ground under one roof has one height (0.5 m plinth; a gatehouse with a gate under it: 0), because a storey stands 3 m over the ground under each
  cell. `make_preset.py` `ground_of`; `docs/design/earthworks.md`.
- A wall's band under the floor is a part of its own (`visual.footMesh`), drawn on the ground storey only.
- Cables under the buildings are planned with them (`conduits_of`); a power conduit lies on slopes.

## Look at one without Unreal
`tools/presets/look/built.cpp` lets the sim build a blueprint and writes where everything stands; `look/draw.py` renders that in Blender with the
finishes, roofs and glass. How to build and run them is at the top of each file. It is not the game's light.

## Pipeline (the Astra build thread)
1. **Run the batches** through pcqueue, one at a time:
   - `tools/presets/run_ft.ps1 -Batch FT_Shell`, then FT_Base, the four prop batches, FT_Sounds and FT_Assembly.
   - Each run is gpt-6.3-astra on HIGH, one batch part of about 5 pieces (`FT_<Batch>_P<k>.md`, `run_ft.ps1 -Part k`),
     iterating to final quality (sneed 2026-12-15: the medium one-pass batches were rejected as drafts).
   - The job folder is `Rim3D_Codex\_presets\<Batch>\` with the brief, `_ft_shared.md`, concepts and layouts.
2. **After each model batch:**
   - copy its `pieces.json` to `tools/presets/pieces/<Batch>.json`;
   - its GLBs and pictures go to their places by the art step `preset-pieces` (`install_pieces.py`), without safety colours;
   - run `python3 tools/presets/make_preset.py`. This writes defs only for delivered pieces, and a blueprint only
     once all its pieces exist;
   - run the art steps codex-models and codex-art, then solid-shapes;
   - measure Solids (`-run=SolidShapes -Only=FT_...`, `docs/design/solids.md`) and commit `Solids.json`.
3. **Sounds:** copy the WAVs to `game/Content/Rim3D/Sounds/cues/FT_*/` and commit them.
4. **Test:** the PR test line (`docs/setup/pcqueue.md`) with smokes `buildings`, `walls`, `holes`, and a new smoke `presets`. The `presets`
   smoke places all 18 blueprints, builds them instantly, takes pictures, then shoots and blasts one wall, one door,
   one prop and a roof edge in each.
5. **Merge and update:** auto-merge and the update job, per the standing rules.

## Acceptance
- `make_preset.py --all --out <tmp>` and `check_defs` on that copy give no problems other than the Solids measuring
  that the PC does. Today: 136 Solids lines, which go away once the pieces are measured.
- Every blueprint loads and places at all 18 sizes. Every room can be reached, as `layout.py` checks.
- In game, each building next to its concept picture reads as the same building.
- Every part takes damage, breaks into chunks with sound, and repairs.
- Storage shows what it holds.

## Buildings 19 to 21 (sneed 2026-12-26)

Ideas and pictures: `/mnt/project-files/lgi1a3/`. Same pipeline and prefix; 47 new pieces (variants included) in the batches FT_Armoury, FT_Grow
and FT_Boats at the end of `kit.py`. Briefs: `python3 tools/presets/new_briefs.py OUT_DIR` (seven jobs, `A1_racks` first: it makes
the library `FT_N_*`). For these pieces the newer rules win over the text above: no safety colours, no pre-fractured chunks.

| Plan | What is new in it |
|---|---|
| `19_growhall` | a hall two storeys high (level 1 has walls but no floor, the roof sits on level 2), catwalk cells `q` and `J` with their own rails, control room with a deck on top, wall lights because hanging lamps need a ceiling right above |
| `20_boathouse` | `Slipway` and `Jetty` come from the boats branch (`external` in kit.py): the blueprint is written only once the game has them; the front seven rows stand in the water |
| `21_armoury` | bunker walls `M`, blast door `O`, vault door `W`, blast wall `I`; `slab` = flat turfed concrete roof instead of a pitched one; earth banks are solid props outside the walls |

Player texts for these pieces are in `TELL` (kit.py). `solid`: full cover and impassable; `walk`: can be walked over.

## Hospital and aircraft hangar (sneed 2026-12-27)

Plans `22_hospital` and `23_hangar`, 84 new pieces: `FT_H_*` (hospital), `FT_A_*` (aircraft), in the batches FT_Hospital, FT_Ward, FT_Hangar and
FT_Flight of `kit.py`. Briefs: `python3 tools/presets/big_briefs.py OUT_DIR` (ten jobs, H1 and A1 first, FIX last). Models, sheets, reports:
`/mnt/project-files/8xpyfd/hh-briefs/`. The front of both plans is south in `plans.py`, north in the blueprint.

| Building | Size | What it holds |
|---|---|---|
| Hospital | 32 x 23 cells with the drive, three storeys, roof deck | ground: lobby, emergency hall behind a lifting glass door, scanner, pharmacy, one operating room; first: two operating rooms, cybernetics ward, intensive care; second: wards; roof: 16 x 16 m landing pad |
| Hangar | 44 x 37 cells with the pads, 6 m clear | two bays with a 14 x 6 m door, stand and 16 x 16 m pad each on one straight line; workshop, parts store, offices upstairs |

- **Outside (sneed 12-27: no bars on the windows, no bland walls, no all-green hangar).** `tools/presets/outside.py` lays it over Astra's pieces without
  Blender; what shows inside stays. Hospital: brick on a concrete foot, render with shadow joints and a concrete band at every floor, brick under the
  windows, plain panes with curtains or blinds, hoods on the sunny side, downpipes where the wall is plain on every storey (`PIPES`). Hangar: pale sheet on
  a dark concrete base, slate blue trim and door foot, milky upper door, bay numbers painted on the folds. Stains are vertex colour and start at a band, a sill or
  the ground. Walls come as halves of a 2 m pattern (`_A`, `_C`), so nothing repeats every metre. Materials: `outside_textures.py`. Start again from Astra's
  own files (`hh-briefs/astra-outside/` over `pieces/`), run `mend_doubles.py` on the results, then `collect_pieces.py` and `make_preset.py --big`.
- **Own walls.** `plan(own={...})`: the outer and inner walls are the building's own pieces on the bare ground (no plinth, no foot band). A wall sign may
  name a piece per storey (`("#", 0)`), corners and tees are (ground, upper) pairs. A thin `WS_F_WallBase` goes under each upstairs wall.
- **Wide roof.** `building.ceilingReach` on the hangar's walls: [structure-support.md](structure-support.md).
- **Tall door.** `building.doorHead`: [doors.md](doors.md).
- **Aircraft.** `aircraftStand` on `FT_A_Stand`: [air-traffic.md](air-traffic.md) rolls a craft from the pad to the stand and back. Pads are `building.landingPad` slabs,
  the hospital's too. Largest craft: 17 x 14 x 4.9 m. The strip between stand and pad stays free of things.
- **Repair.** `FT_A_MendBench` has `vehicleBay.reach` 34: "mend vehicle" for whatever is parked in the same room.
- **The map ends at level 3**, so nothing can be laid on level 4: the stair cabin on the hospital's roof gets the colony's ordinary roof by itself.
- **Making the data:** `python3 tools/presets/make_preset.py --big` writes only `data/defs/Things/FrontierBig.json`, the two blueprints, their research
  unlocks and lines in `assets/codex_art.json`; the first 21 buildings stay as they are.

### In towns

A town preset in `TownRules.json` may name a blueprint (`"blueprint": "FT_Hospital"`): a plot of exactly its size is then built from that blueprint,
turned to the plot's front (`raisePremade` in `SimTowns.cpp`), instead of from the preset's rooms. `modern_town_a` has both. Thalassa places them itself.

Tests: `Tests/BigBuildingTests.cpp`.
