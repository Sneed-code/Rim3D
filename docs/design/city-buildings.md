# City buildings and the city kit (sneed 2026-12-20)

The city (`docs/design/city-districts.md`) is built from three sets of buildings:
1. **Frontier Tropical presets** reused as they are: cottage 18, apartment block 02, warehouse 01, cold store 05,
   workshop 08, power station 09, hydroponics barn 10, barn 15, refinery 16, clinic 06, gatehouse 13
   (`preset-buildings.md`);
2. **the town hall** (preset 19, `town-hall.md`) as the city hall, on a bigger plaza;
3. **thirteen new city buildings** (`CT_`), made from a new city kit of 97 pieces in the "Tropic Metro" style.
   They are new preset blueprints, planned and checked exactly like the 18 (`tools/presets/plans.py` and
   `layout.py`, prefix `CT_`), and built by Astra (`docs/plans/city-art-jobs.md`, jobs CT_1 to CT_19).

The towns brief decided (D7) that high-rises are **shells**: the lower floors are walkable buildings like any
other, and the storeys above them are a solid, breakable, burnable outer shell with no inside. This doc says how
that works, then lists the thirteen buildings, then the kit.

The city is **Thalassa** (`city-districts.md`): a sprawl-world megacity built round a Sleeper core in the Lattice age,
rotted through the Fray, and since 6604 a vassal city of the **Concord**. The kit must show those eras side by side,
plus the Concord's own clean white stone and gold. Thalassa also needs the **new buildings** listed after the
thirteen (super towers, megablocks, the Concord's buildings, transport and utilities); their kit is CT_20 to CT_28.

## Style: "Tropic Metro"
A worn, crowded tropical port city that grew in layers over 750 years. Three eras show in its buildings:
- **Lattice era (Concord Core's super towers, the maglev, the Sunhouse):** the oldest and tallest. Pale ceramic-clad precast towers with fine joints,
  deep sun fins and recessed glass, built to a standard nobody can match now; their upper floors are dark, stripped
  and weed-grown (shell storeys), their lower floors patched and lived in.
- **Fray era (Harbourside, the Stacks' infill, the Drowned Coast, the wall):** whatever people could build: rendered block, salvaged tower
  panels and scrap sheet, stilts over the water, cables strung everywhere.
- **Reach era (the docks, the Furnace, Highgarden):** new money: steel, cladding, glass offices, Frontier
  Tropical presets (the same kit the colonies use), cranes.
- **Concord (the Palatine, checkpoints, the Tithe Court, the garrison):** white honed stone, gold inlay, bronze doors,
  blue-and-gold banners with the Concord's emblem (the orbit star, `imperial-style.md`), mosaic floors, domes. The only
  buildings in the city that are clean and kept up.

The materials, in short: Same climate as the Frontier Tropical kit, so the
same staining (rain streaks, black mould, red dust at the foot), but city materials:
- **Structure:** board-formed and precast concrete, grey-beige; rendered block in faded pastels (tint mask) on
  tenements and shops.
- **Openings:** aluminium windows with steel security grilles, split air-con units with drip stains, roller
  shutters on every shop.
- **Towers:** concrete frames with deep vertical sun fins and dark recessed glass; offices in blue-grey curtain
  wall with half-down blinds.
- **Industry:** ribbed steel cladding, sawtooth roofs, pipe racks, chain-link.
- **Slums:** salvaged sheet, plywood, tarps, cable tangles, washing.
- **Signs:** blank sign bands and billboard frames with decal slots for our own generic, faded signs. **No real
  brands, no logos copied from anything, not neon everywhere**: a few lit signs in Concord Core and the Night Market at night is the limit.
- Same rules as the FT kit: separate moving parts, `Slot` sockets on storage, tint masks, A/B variants and UV
  offsets so long walls never repeat, pre-fractured chunks, `__Frame` build stages.

## Shell storeys (how high-rises work)

The game's grid has 4 levels (0 to 3, 12 m). City buildings use levels 0 to 3 for everything walkable. Anything
above is a **shell stack**:

| | |
|---|---|
| Why | the lore: since the Hush nobody can run a tower's lifts, air or power, so people live only in the lower floors and the dead upper floors were stripped and sealed (`city-districts.md`) |
| What it is | one `ShellStack` thing per building (new def kind), sitting on the roof slab of the top walkable level. It knows its outline (the building's footprint), storey count, bay width 4 m, and its facade set (Office, Tower, Tenement, Hospital) |
| Drawn as | Unreal instances the facade bays (`CT_FS_<Set>`) round the outline per storey, corners (`CT_FS_<Set>Corner`) at the corners, a crown bay (`CT_FS_Crown`) on top and a flat roof with fittings. HLOD merges far stacks (city step 15) |
| Hit points | per bay per storey (a bay is 4 m x 3 m of facade): 600 for concrete sets, 300 for glass sets (our number by material, as for FT set dressing). The sim stores only damaged bays |
| Hits | bullets, rockets and blasts that hit the stack's measured solid (Solids.json) damage the bay they hit; blasts spread to neighbouring bays by distance |
| Gutted | a bay at 0 hp is swapped for its gutted model (`CT_FS_<Set>Gutted`) with a burnt floor section (`CT_FS_Floor`) behind it, drops chunks to the street (physics debris, hurts what it lands on), and may catch fire (flammability: Office 0.4, Tower 0.2, Tenement 0.5, Hospital 0.2). Fire spreads bay to bay up first |
| Collapse | none in v1: a stack never falls. When 60 % of its bays are gutted, the whole stack shows as burnt out (smoke from the top) |
| Repair | the town brain can repair gutted bays like walls (T9 rebuild); the player cannot build shells |
| Inside | none. Lights in some windows at night (emissive mask on the glass, picked per bay by seed) |
| Pathing and sight | stacks block sight and shots like walls; nobody walks on or in them |
| People | count 0 beds and 0 work spots in shells (background people "live" there in the city's light mode only) |

Storey count is set per plot by the city generator (seeded), within the range in the table below.

## The thirteen city buildings

Sizes are cells on the 1 m grid including steps and yards. "Walkable" = plan levels; "Shell" = storeys of shell
stack on top. Height = 3 m per storey plus 0.5 m plinth and parapet. Plans are drawn in `plans.py` by the build
thread from these room lists (city step 13), checked by `layout.py`, like the 18.

| Id | Building | Cells | Walkable | Shell | Height | Ground floor | Upper walkable floors | Beds / work spots |
|---|---|---|---|---|---|---|---|---|
| CT_HighRise | High-rise tower | 30 x 30 | 0-1 | 10-20 (Tower) | 36-66 m | podium: lobby (curtain wall, glass doors, front desk, sofas, lift doors as decoration), 2 shop units 8 x 10 with shopfronts and shutters, fire stair core 6 x 8, plant room | level 1: open-plan office (cubicles, meeting room, toilets) round the core | 0 / 12 |
| CT_Office | Office building | 30 x 20 | 0-2 | 2-6 (Office) | 18-30 m | lobby, cafe unit (counter, tables), post room, stair core | level 1 and 2: open office (cubicles, meeting tables, copier, water cooler), manager's glass office, toilets | 0 / 20 |
| CT_ShopRow | Shop row (terrace of 3) | 36 x 14 | 0-1 | none | 7 m | 3 shop units 12 x 10 (shopfront, shutter, counter, gondolas, display fridge, back store), 4 m covered arcade in front on CT columns | level 1: 3 flats (bedroom, living, kitchenette, bathroom) over the shops, rear stair | 6 / 3 |
| CT_CornerShop | Corner shop | 14 x 12 | 0-1 | none | 7 m | shop 10 x 8 (corner shopfronts both streets), store room, WC | level 1: one flat | 2 / 1 |
| CT_Tenement | Tenement block | 20 x 14 | 0-3 | 1-3 (Tenement) | 15-21 m | 2 small shops or workshops, stair, bin room, courtyard side | levels 1-3: 4 one-room flats per level off a CT_U_Walkway access balcony (mattress or bed, table, kitchenette, shared WC per level) | 16 / 2 |
| CT_ShackRow | Shack row | 24 x 8 | 0 | none | 3 m | 4 shacks 6 x 6 (CT_W_Sheet walls, CT_D_Scrap door, CT_F_Dirt floor, lean-to roof), 2 m strip in front with tarps | none | 8 / 0 |
| CT_Factory | Factory | 44 x 30 | 0 (+ steel gallery at level 1) | none | 9 m bay, sawtooth roof | production hall 40 x 22 (presses, CNC, conveyors, overhead crane beam), loading dock with 2 sectional doors, office and toilets on a steel gallery | level 1: gallery office over the dock | 0 / 10 |
| CT_ContainerYard | Container yard | 40 x 30 | 0 | none | stacks to 10 m | fenced asphalt yard, 20 and 40 ft containers stacked 1-4 high in rows with 6 m lanes, 1 gantry crane, guard hut (site cabin) at the gate, floodlights | none | 0 / 2; containers store goods (slots) |
| CT_CarPark | Car park | 30 x 20 | 0-1 | none | 6 m | open ground deck on CT columns, CT_F_Asphalt bays, car wrecks, ramp, pay booth | level 1: open roof deck with parapets, more wrecks | 0 / 0 |
| CT_PowerPlant | Power plant | 60 x 40 | 0-1 | none | hall 12 m, chimneys 40 m | turbine hall 30 x 20 (3 turbine sets, control room on a gallery), boiler house, 2 chimneys, transformer yard 20 x 14 (6 transformers, grille fence), fuel tanks, pipe racks, fenced compound | level 1: control room gallery | 0 / 6; the city's power (RimWorld generator numbers per turbine set) |
| CT_Police | Police station | 40 x 30 | 0-1 | none | 8 m | front counter and waiting, 4 holding cells (FT cell beds and toilets behind CT_W_Grille), interview room, evidence room, armoury (gun racks, riot racks), sally port garage with shutter door, yard with patrol car wrecks | level 1: squad room (cubicles), chief's office, locker room, 6-bunk rest room | 6 / 10 |
| CT_Stilt | Stilt house | 12 x 10 | 0 | none | 4.5 m over the water | one room 8 x 6 (sheet walls, scrap door, mattress, stove), deck 4 x 10 with nets and a boat tied up, all on CT_K_Piling 1.5 m above high water; reached by boardwalk | none | 3 / 1 |
| CT_Hospital | Hospital | 60 x 40 | 0-2 | 2-4 (Hospital) | 18-24 m | ambulance bay and ER (6 FT hospital beds, monitors), waiting with front desk, 2 operating theatres, pharmacy (med shelves, med fridge), store | level 1 and 2: wards of 6 beds, nurses' stations, staff room | 30 patient beds / 15 |

Also from this kit: the megastructure block's building site (hoardings, site cabins, tower crane), park props
(playground, toilet block, kiosk), and street props for each district.

Notes:
- **Lifts** are decoration (doors only). Stairs connect the walkable levels.
- **Fire stairs:** every building with walkable level 2 or 3 has a second way down (an outside stair or a ladder).
- **Shop stock:** gondolas, display fridges, market stalls and kiosks are storage with slots, so a city shop shows
  what it really sells (T5 trade from real stock).
- **Hospitals and police** are not player-buildable in v1 (city-only blueprints), like shell stacks.

## Thalassa's new buildings

Same rules as the thirteen. "v1" = needed for the first three tiles (B3, C3, C4) and planned in step 13 now; "later"
= planned when its tile comes up (until then it is part of the far skyline only, as a simple massing model).

| Id | Building | Cells | Walkable | Shell | When | What is in it | Beds / work spots |
|---|---|---|---|---|---|---|---|
| CT_SuperTower | Lattice super tower | 44 x 44 | 0-3 | 60-140 (Spire) | v1 | podium of `CT_W_SpirePodium`: grand lobby (dead lift bank, guard desk), 4 shop units, food court on level 1, guild offices on levels 2-3, fire stairs both ends; above level 3 the Spire shell; storeys past 40 drawn as one far mesh | 0 / 30 |
| CT_Megablock | Megablock arcology | 100 x 60 | 0-3 | 15-40 (Block) | later (C2) | a covered market street through the middle (stalls, paste canteen, clinic, school rooms), levels 1-3 flats off walkways round two light wells, water towers and solar on the roof | 120 / 30 |
| CT_VertFarm | Vertical farm tower | 30 x 30 | 0-1 | 6-20 (Farm) | later | ground: packing hall, cold store, nutrient tanks; level 1: hydroponic racks (real growing zone, RimWorld hydroponics numbers) | 0 / 8 |
| CT_Checkpoint | Checkpoint | 30 x 16 (large 40 x 20) | 0-1 | none | v1 | 2 vehicle lanes with boom barriers, walk lane with scanner arch, guard booth, search bay, 2 holding cells, guard room with arms rack; level 1: watch room over the lanes | 4 / 6 |
| CT_Garrison | Concord garrison | 60 x 40 | 0-2 | none | v1 (edge in B3) | drill yard, armoury (arms racks), mess hall and kitchen, vehicle bay; levels 1-2: barrack rooms of troop bunks, officers' rooms, command room | 40 / 12 |
| CT_TitheCourt | Tithe Court and the Oubliette | 50 x 40 | 0-2 | 2-4 (Office, Concord stone set later) | v1 | court room (judge's bench, dock, public benches), tithe counting hall with scales and a vault (silver), the Oubliette: 8 cells round a guarded hall at the back; level 1-2: magistrates' offices and records | 8 prisoners / 10 |
| CT_MaglevStation | Maglev station | 60 x 20 | 0 and 3 | none | v1 | ground: ticket hall, stairs, kiosks, Watch post; level 3: two platforms of `CT_X_MagPlatform` under canopies | 0 / 3 |
| CT_Substation | Substation | 24 x 16 | 0 | none | v1 (one per tile) | grille-fenced yard of 4 transformers, a switch house (control panels), cable trench; powers its tile (blackout when broken) | 0 / 1 |
| CT_Villa | Guild villa | 30 x 24 | 0-1 | none | later | cottage 18 grown: walled garden, pool, guard hut, 6 rooms | 6 / 2 |
| CT_ShuttlePad | Shuttle pad | 40 x 40 | 0 | none | later (A4) | pad with landing lights, fuel post, blast fence, control booth | 0 / 2 |
| CT_Chapel | Chapel of Resonance | 40 x 30 | 0-1 | dome | later (A3) | domed nave with meditation spots (resonance focus), choir gallery, student cells | 12 / 4 |
| CT_Palace | Concord Governance | 140 x 100, several blueprints | 0-3 | sensor mast, sky guns | later (A3) | link hall (double height: the governor's command seat wired to the Sleeper, live map of the city), petition rooms, operations floor, mess, governor's quarters, vault lift to the Sleeper gate, roof gardens | 20 / 30 |
| CT_ShieldPylon | Shield pylon and sky guns | 20 x 20 | 0 | tower 35 m | later (A3) | RimWorld low-shield idea at city scale (cosmetic dome in v1) | 0 / 2 |
| CT_PasteWorks, CT_Arena, CT_Shrine, CT_Sunhouse, CT_Desal, CT_PumpStation, CT_BarrierSegment, sewage works, crematorium | utilities and services | see `city-districts.md` | | | later | skyline massing first | |

**Concord Governance (sneed 2026-12-22: spacer empire, not a medieval monarchy).** No palace: a command building. Stacked, stepped
plates of worn off-white over a dark core, corners cut at 45 degrees, tall narrow windows, a landing deck, a sensor mast, the shield
field over it. One orbit star over the entrance; crimson only as cloth panels indoors. No crowns, king's chairs, classical domes or
columns. Look: `imperial-style.md` (branch bhmdtz). The layout tools in `tools/citygen/astra_*` still call the plot type `Palace` and
put domes on it: use only its place and size, not its shape.

Transport pieces (not buildings): the expressway deck on piers (`CT_X_*`, road kind `Expressway`) and the maglev
(`CT_X_Mag*`, train `CT_P_MagTrain`), job CT_20 and CT_21.

## Behaviour and numbers
Same rule as the FT kit: every piece is a child of the game def it copies (`base` below) and keeps RimWorld's numbers;
pieces with no game counterpart are set dressing with our numbers by material. Material classes for hit points, wall
holes, chunks and sounds: `concrete` (Concrete in wall-holes), `block` (Masonry), `steel` (Sheet; cladding, shutters,
containers), `mesh` (Frame), `glass` (shatters), `timber`, `fabric` (burns), `stone`.

## The kit (97 pieces)

Jobs are Astra runs of about 5 pieces (`docs/plans/city-art-jobs.md`). CT_19 adds the water edge (piles, boardwalk, boats), the
Lattice relay mast and vault gate, and the Fray-era wall. `CT_1` goes first and makes the city material
library every later job reuses. Plan characters for the wall and door pieces are picked by the build thread when it
adds them to `kit.py` (the FT letters stay as they are).

| Piece | Job | Kind | Cells | Base def | Material | What |
|---|---|---|---|---|---|---|
| `CT_W_Concrete_A` | CT_1 | wall | 1 x 1 | Wall | concrete | Board-formed concrete wall 1 m wide x 3 m tall x 0.25 m: timber board marks, tie holes, rain streaks and black mould from the top, rust... |
| `CT_W_Concrete_B` | CT_1 | wall | 1 x 1 | Wall | concrete | As CT_W_Concrete_A with different staining, a surface conduit and junction box, an old fly-posted paper scrap (decal slot) on the outside. |
| `CT_W_Render` | CT_1 | wall | 1 x 1 | Wall | block | Rendered block wall, faded pastel paint (tint mask: the game picks the colour) peeling to grey render, hairline cracks, damp line 0.4 m... |
| `CT_W_Window` | CT_1 | wall | 1 x 1 | Wall | block | CT_W_Render with an aluminium window 0.9-2.2 m (sliding sash), pane <Piece>_Glass, a steel security grille <Piece>_Bars (game hides it... |
| `CT_W_Pier` | CT_1 | wall | 1 x 1 | Wall | concrete | Joint pier for corners, tees and ends: square concrete column 0.4 m with a cast downpipe; finished on all sides. |
| `CT_W_Shopfront` | CT_2 | wall | 1 x 1 | Wall | glass | Shopfront cell: aluminium-framed glass 0.4-2.6 m on a tiled stall riser, roller shutter box above with the slatted shutter... |
| `CT_W_Curtain` | CT_2 | wall | 1 x 1 | Wall | glass | Ground-floor lobby curtain wall: full-height glass in dark bronze mullions, dirty glass, a few cracked panes; pane <Piece>_Glass. |
| `CT_W_Inner` | CT_2 | wall | 1 x 1 | Wall | block | Interior partition: painted plaster both faces, skirting, a power point and light switch on one face. |
| `CT_W_Tile` | CT_2 | wall | 1 x 1 | Wall | block | Interior partition with white wall tiles to 2.1 m both faces (toilets, hospital, kitchens), grime in the grout. |
| `CT_W_Column` | CT_2 | wall | 1 x 1 | Wall | concrete | Free-standing round concrete column 0.5 m, 3 m, scuffed paint band at 1 m; holds a ceiling like a wall (podiums, car parks, arcades) |
| `CT_W_Cladding` | CT_3 | wall | 1 x 1 | Wall | steel | Factory wall: 1 m block dado then ribbed steel cladding to 3 m (grey-green, chalky, rust at laps and fixings), translucent roof-light... |
| `CT_W_Sheet` | CT_3 | wall | 1 x 1 | Wall | steel | Shack wall: patchwork of salvaged corrugated sheet, plywood and an old sign panel nailed to timber posts, gaps of light, rope ties |
| `CT_W_Block` | CT_3 | wall | 1 x 1 | Wall | block | Raw grey concrete block, unpainted, mortar runs, a hole knocked through for a pipe; backs of tenements, slum infill. |
| `CT_W_Grille` | CT_3 | wall | 1 x 1 | Wall | mesh | Steel security grille panel 3 m in a heavy frame: vertical bars and expanded mesh, padlock plate; see-through (police yard, cells front,... |
| `CT_W_GlassInner` | CT_3 | wall | 1 x 1 | Wall | glass | Office glazed partition: aluminium frame, frosted band at 1.2-1.5 m, pane <Piece>_Glass. |
| `CT_D_Glass` | CT_4 | door | 1 x 1 | Door | glass | Lobby sliding glass door leaf (1 m segment, two cells = a pair), aluminium frame, push bar, scratched glass; slides into the next cell. |
| `CT_D_Shutter` | CT_4 | door | 1 x 1 | Door | steel | Roller shutter door 1 m segment, galvanised slats, padlock eye at the foot, graffiti decal slot; rolls up (shops, garages). |
| `CT_D_Steel` | CT_4 | door | 1 x 1 | Door | steel | Steel fire door 0.9 x 2.1 m, painted grey, push bar, closer arm, 'EXIT' plate (no brand), dents. |
| `CT_D_Flat` | CT_4 | door | 1 x 1 | Door | timber | Apartment door: flush timber door with peephole and number plate, and a steel security gate in front <Piece>_Gate (both hinge). |
| `CT_D_Scrap` | CT_4 | door | 1 x 1 | Door | steel | Shack door: plywood and tin on a timber frame, leather strap hinges, wire loop latch. |
| `CT_D_Sectional` | CT_4 | door | 1 x 1 | Door | steel | Industrial sectional door 1 m segment, 4 m runs, insulated panels with a vision strip, slides up into the roof track. |
| `CT_F_Polished` | CT_5 | terrain | 1 x 1 | - | concrete | Floor style: polished grey concrete with saw cuts every 4 m, scuffs. |
| `CT_F_Lino` | CT_5 | terrain | 1 x 1 | - | concrete | Floor style: speckled vinyl sheet, worn paths, (offices, hospital, flats). |
| `CT_F_Asphalt` | CT_5 | terrain | 1 x 1 | - | concrete | Floor style: car-park asphalt with faded white bay lines and oil stains (marks on a 2.5 x 5 m bay module). |
| `CT_F_Industrial` | CT_5 | terrain | 1 x 1 | - | concrete | Floor style: factory epoxy, yellow walk-lane lines, tyre marks, oil. |
| `CT_F_Dirt` | CT_5 | terrain | 1 x 1 | - | concrete | Floor style: packed earth with scraps of lino and pallets, puddles (shacks, market lanes). |
| `CT_U_Slab` | CT_6 | upper | 1 x 1 | - | concrete | Upper floor: 0.2 m concrete slab cell with soffit, edge drip; top takes the floor style. |
| `CT_Stair` | CT_6 | access | 1 x 3 | Stairs | concrete | Concrete stair 1 x 3 m with steel handrails both sides, nosings, chewing-gum stains. |
| `CT_U_Walkway` | CT_6 | upper | 1 x 1 | - | concrete | Tenement access balcony: slab cell with a 1.1 m steel rail and mesh at the outer edge, plant pots, a bike (static). |
| `CT_R_Flat` | CT_6 | roof | 1 x 1 | - | concrete | Flat roof cell: bitumen membrane with a gravel patch and a puddle; one in 20 with a drain outlet. |
| `CT_R_Parapet` | CT_6 | roof | 1 x 1 | - | concrete | Roof edge: 1.0 m parapet with concrete coping, rust streaks down the face; corner and end pieces auto-made by bevel. |
| `CT_R_Sawtooth` | CT_7 | roof | 1 x 1 | - | steel | Factory sawtooth roof strip 1 m wide x 6 m bay: north glazing <Piece>_Glass on steel trusses, ribbed sheet slope; repeats along the bay. |
| `CT_R_LeanTo` | CT_7 | roof | 1 x 1 | - | steel | Shack lean-to roof cell: rusty corrugated sheet on poles, held by tyres and rocks. |
| `CT_RF_ACPlant` | CT_7 | roofFitting | 2 x 1 | - | steel | Roof AC condenser pair on a steel frame, fan <Piece>_Fan spins, pipes into the roof. |
| `CT_RF_WaterTank` | CT_7 | roofFitting | 2 x 2 | - | steel | Black poly water tank 2,000 l on a steel stand, overflow stain; tenements and shops. |
| `CT_RF_Billboard` | CT_7 | roofFitting | 4 x 1 | - | steel | Roof billboard frame 6 x 3 m on lattice legs, faded paper poster (decal slot: our own generic ads, no brands), catwalk, two lamps. |
| `CT_FS_Office` | CT_8 | facade | 4 x 1 | - | glass | Shell storey bay 4 m x 3 m: unitised curtain wall, blue-grey glass with some blinds half down, aluminium spandrel at the slab, mullion... |
| `CT_FS_OfficeCorner` | CT_8 | facade | 1 x 1 | - | glass | Office shell corner: wrap-round glazed corner column for CT_FS_Office. |
| `CT_FS_Tower` | CT_8 | facade | 4 x 1 | - | concrete | High-rise shell bay: precast concrete frame with deep vertical sun fins, recessed dark glazing, two AC units <Piece>_AC (hidden at... |
| `CT_FS_TowerB` | CT_8 | facade | 4 x 1 | - | concrete | High-rise bay variant with a 1.2 m balcony, steel rail, plants and washing; used on 1 bay in 4. |
| `CT_FS_TowerCorner` | CT_8 | facade | 1 x 1 | - | concrete | High-rise corner column for CT_FS_Tower. |
| `CT_FS_Tenement` | CT_9 | facade | 4 x 1 | - | block | Tenement shell bay: painted render (tint mask), two windows with grilles, a tiny balcony with washing and an AC unit, rust stains, a... |
| `CT_FS_TenementCorner` | CT_9 | facade | 1 x 1 | - | block | Tenement corner pier with downpipe and cable riser. |
| `CT_FS_Hospital` | CT_9 | facade | 4 x 1 | - | concrete | Hospital shell bay: white precast panels with a horizontal ribbon window, sun hood, a faded red cross panel on 1 bay in 8 (plain cross,... |
| `CT_FS_HospitalCorner` | CT_9 | facade | 1 x 1 | - | concrete | Hospital corner piece. |
| `CT_FS_Crown` | CT_9 | facade | 4 x 1 | - | concrete | Top-of-shell crown bay: parapet with a louvred plant screen, aerial, bird mess; goes on top of every shell stack. |
| `CT_FS_OfficeGutted` | CT_10 | facade | 4 x 1 | - | glass | CT_FS_Office after fire and blast: glass gone, twisted mullions, black soot plumes up the face, a hanging blind. |
| `CT_FS_TowerGutted` | CT_10 | facade | 4 x 1 | - | concrete | CT_FS_Tower burnt out: blown windows, spalled concrete, exposed rebar, soot. |
| `CT_FS_TenementGutted` | CT_10 | facade | 4 x 1 | - | block | CT_FS_Tenement burnt out: blackened render, empty frames, bent grille hanging. |
| `CT_FS_HospitalGutted` | CT_10 | facade | 4 x 1 | - | concrete | CT_FS_Hospital burnt out. |
| `CT_FS_Floor` | CT_10 | facade | 4 x 4 | - | concrete | Seen through gutted bays: 4 x 4 m slab-and-ceiling section with burnt furniture lumps, fallen ceiling tiles, ash; one per gutted bay,... |
| `CT_P_Container20` | CT_11 | prop | 6 x 3 | - | steel | 20 ft shipping container 6.06 x 2.44 x 2.59 m in 6 x 3 cells: corrugated, corner castings, lock bars, doors <Piece>_DoorL/_DoorR open;... |
| `CT_P_Container40` | CT_11 | prop | 12 x 3 | - | steel | 40 ft container 12.19 m, as the 20 ft; EMPTY: 16 slots. |
| `CT_P_GantryCrane` | CT_11 | prop | 26 x 8 | - | steel | Rubber-tyred container gantry crane 26 x 8 m base, 18 m tall: two portal legs on 8 tyres, trolley <Piece>_Trolley rides the girder,... |
| `CT_P_QuayCrane` | CT_11 | prop | 30 x 16 | - | steel | Ship-to-shore quay crane on the docks: A-frame 35 m, boom <Piece>_Boom raised, machinery house, legs on rails; faded blue and white. |
| `CT_P_Chimney` | CT_11 | prop | 3 x 3 | - | concrete | Power plant chimney 40 m, tapered concrete, red-white bands near the top, access ladder, soot crown; Unreal adds the smoke. |
| `CT_P_Transformer` | CT_12 | prop | 3 x 2 | - | steel | Substation transformer 3 x 2 m: cooling fins, bushings, oil stains, warning plates; hums (set dressing). |
| `CT_P_PipeRack` | CT_12 | prop | 1 x 4 | - | steel | Steel pipe rack module 1 x 4 m, 4 m high, 3 lagged pipes and a cable tray; joins end to end over alleys. |
| `CT_P_Silo` | CT_12 | prop | 3 x 3 | - | steel | Steel silo 3 m diameter 10 m tall on legs, cone bottom, caged ladder, chute. |
| `CT_P_TurbineSet` | CT_12 | prop | 8 x 4 | FueledGenerator | steel | Power plant turbine-generator set 8 x 4 m under acoustic housings, shaft guard <Piece>_Shaft spins, control cabinet; base is the game's... |
| `CT_P_Press` | CT_12 | prop | 3 x 3 | TableMachining | steel | Factory stamping press 3 x 3 m, 4 m tall, ram <Piece>_Ram moves, guard cage, yellow; works as a machining table. |
| `CT_P_Conveyor` | CT_13 | prop | 1 x 4 | - | steel | Roller conveyor module 1 x 4 m, belt <Piece>_Belt scrolls (UV), side guides, stop button. |
| `CT_P_CNC` | CT_13 | prop | 2 x 2 | FabricationBench | steel | CNC machine cabinet 2 x 2 m: sliding window door <Piece>_Door, control panel arm, coolant stains; works as a fabrication bench. |
| `CT_P_Skip` | CT_13 | prop | 3 x 2 | - | steel | Steel skip bin 3 x 2 m, dented, rubbish inside (static), lifting lugs. |
| `CT_P_TruckWreck` | CT_13 | prop | 8 x 3 | - | steel | Abandoned flatbed truck 8 x 3 m (generic design, no brand): flat tyres, broken glass, rust, open cab door; breakable into chunks. |
| `CT_P_CarWreck` | CT_13 | prop | 5 x 2 | - | steel | Abandoned small car 4.5 x 1.9 m (generic, no brand), faded paint (tint mask), flat tyres, dust; 3 body variants by morph or UV. |
| `CT_P_FrontDesk` | CT_14 | prop | 4 x 1 | Table1x2 | timber | Public front counter 4 x 1 m: laminate top, security glass screen to 2.2 m with a speak hole, bell, forms tray (police, hospital, city... |
| `CT_P_EvidenceLocker` | CT_14 | prop | 2 x 1 | Shelf | steel | Police evidence lockers: 2 x 1 m bank of 12 small lockers, doors <Piece>_Doors; EMPTY: 6 slots. |
| `CT_P_RiotRack` | CT_14 | prop | 2 x 1 | Shelf | steel | Wall rack for riot shields and batons; EMPTY: 6 slots (shows stored shields and melee weapons). |
| `CT_P_PatrolCarWreck` | CT_14 | prop | 5 x 2 | - | steel | Burnt-out police patrol car (generic shape, plain stripe livery, no real-world markings), light bar smashed. |
| `CT_P_AmbulanceWreck` | CT_14 | prop | 7 x 3 | - | steel | Abandoned ambulance van (generic, plain cross, no real markings), rear doors open, stretcher half out. |
| `CT_P_Cubicle` | CT_15 | prop | 2 x 2 | Desk | timber | Office cubicle 2 x 2 m: L-desk, fabric partition 1.4 m, dead monitor, paper stacks, chair tucked in (static); work spot like a desk. |
| `CT_P_MeetingTable` | CT_15 | prop | 3 x 2 | Table2x4 | timber | Meeting table 3 x 1.4 m, laminate, cable box, 6 office chairs (separate FT_P_OfficeChair placed by the plan). |
| `CT_P_WaterCooler` | CT_15 | prop | 1 x 1 | - | steel | Water cooler with a 19 l bottle, cup dispenser. |
| `CT_P_Printer` | CT_15 | prop | 1 x 1 | - | steel | Big office copier, paper tray open, toner stain. |
| `CT_P_Vending` | CT_15 | prop | 1 x 1 | - | steel | Snack vending machine, glass front <Piece>_Glass, generic packet shapes (no brands), coin slot, dented; lit when powered. |
| `CT_P_ShopCounter` | CT_16 | prop | 3 x 1 | Table1x2 | timber | Shop counter 3 x 0.8 m with a till, glass display front, lottery-style rack (no brands). |
| `CT_P_Gondola` | CT_16 | prop | 2 x 1 | Shelf | steel | Shop shelving gondola 2 x 0.9 x 1.8 m, 4 shelves each side, price strips; EMPTY: 8 slots (shows stored goods). |
| `CT_P_DisplayFridge` | CT_16 | prop | 2 x 1 | Refrigerator | steel | Glass-door drinks fridge 2 x 0.8 m, doors <Piece>_Doors, lit inside; EMPTY: 6 slots (food and drink). |
| `CT_P_Kiosk` | CT_16 | prop | 3 x 2 | - | steel | Street kiosk 3 x 2 m: steel box, serving hatch with shutter <Piece>_Shutter, awning, newspaper rack, hand-painted menu (generic). |
| `CT_P_ToiletBlock` | CT_16 | prop | 4 x 3 | - | block | Public toilet block 4 x 3 m: block walls, two doors, roof vent, tiled inside (not enterable in v1). |
| `CT_P_CableSpan` | CT_17 | prop | 1 x 8 | - | steel | Sagging bundle of 5-8 power and phone cables 8 m long between two wall brackets, with a shoe hanging; Unreal stretches it between buildings. |
| `CT_P_Tarp` | CT_17 | prop | 3 x 3 | - | fabric | Tarp awning 3 x 3 m on bamboo poles and ropes, faded blue, cloth <Piece>_Cloth sways in wind. |
| `CT_P_BurnBarrel` | CT_17 | prop | 1 x 1 | - | steel | Oil drum with holes, burning rubbish (Unreal adds the fire), scorched rim. |
| `CT_P_WashingLine` | CT_17 | prop | 4 x 1 | - | fabric | Washing line 4 m between two posts with clothes and sheets, cloth <Piece>_Cloth sways. |
| `CT_P_MarketStall` | CT_17 | prop | 3 x 2 | FT_P_ProduceStall | timber | Slum market stall: crates and planks, umbrella or tarp roof <Piece>_Cloth, scales; EMPTY: 6 slots (shows goods for sale). |
| `CT_P_Mattress` | CT_17 | prop | 1 x 2 | SleepingSpot | fabric | Stained mattress on pallets with a blanket; a sleeping spot. |
| `CT_P_Hoarding` | CT_18 | prop | 4 x 1 | - | timber | Building-site hoarding panel 4 x 2.4 m, plywood painted grey with poster scraps and a 'site' notice (generic), steel feet. |
| `CT_P_SiteCabin` | CT_18 | prop | 6 x 3 | - | steel | Site cabin 6 x 2.5 m, steel, barred windows, steps, door <Piece>_Door. |
| `CT_P_TowerCrane` | CT_18 | prop | 4 x 4 | - | steel | Idle tower crane 45 m on a concrete base, lattice mast, jib <Piece>_Jib turns slowly in wind, counterweights. |
| `CT_P_Playground` | CT_18 | prop | 6 x 6 | - | steel | Park playground set on rubber matting: slide, climbing frame, two swings <Piece>_Swing, faded paint (decoration; no children in game). |
| `CT_K_Piling` | CT_19 | access | 1 x 1 | - | timber | Stilt pile cell: a 0.3 m hardwood pile with a concrete-filled steel sleeve at the waterline, cross brace, barnacles and weed from the... |
| `CT_U_Boardwalk` | CT_19 | upper | 1 x 1 | - | timber | Boardwalk deck cell: weathered timber planks with gaps (water shows through), rope handrail posts on the edge cells, a lost sandal;... |
| `CT_P_Boat` | CT_19 | prop | 6 x 2 | - | timber | Small fishing boat 6 x 1.8 m pulled up or moored: painted planks (tint mask), outboard motor, nets and floats, bilge water; a hull of... |
| `CT_P_RelayMast` | CT_19 | prop | 12 x 12 | - | steel | The dead Lattice relay mast: 40 m triangular lattice tower of pale ceramic-clad struts on a 12 x 12 m plinth, a broken relay dish... |
| `CT_P_VaultGate` | CT_19 | prop | 8 x 6 | - | concrete | Sealed Sleeper vault entrance on the Palatine: a sloping ceramic-and-concrete portal 8 x 6 m sunk into the hilltop, a round door... |
| `CT_W_FrayWall` | CT_19 | wall | 1 x 1 | Wall | block | The old Fray-era city wall: 4 m of mixed block, salvaged tower panels and scrap steel, a timber firing step inside at 1.5 m, broken... |

Full descriptions (what Astra models) are in the job briefs. Facade pieces (`facade`) are 4 m x 3 m bays drawn by the
shell stack code, not placed in plans.

## Sounds (job CT_S)

| Cue | What | Loop | Range |
|---|---|---|---|
| `CT_Build_Concrete` / `_Glass` / `_Steel` / `_Sheet` | building in each material | no | 30 m |
| `CT_Hit_Concrete` / `_Glass` / `_Steel` / `_Sheet` / `_Container` | hits | no | 40 m |
| `CT_Break_Concrete` / `_Glass` / `_Steel` / `_Sheet` | breaks | no | 80 m |
| `CT_Shell_BayBreak` | a facade bay blowing out: glass shower, concrete chunks hitting the street | no | 150 m |
| `CT_Shell_Fire` | a burning storey roaring above | yes | 60 m |
| `CT_Door_Shutter_Open` / `_Close` | roller shutter rattle | no | 25 m |
| `CT_Door_Glass_Open` / `_Close` | sliding door hiss | no | 10 m |
| `CT_Door_Sectional_Open` / `_Close` | industrial door motor and rumble | no | 30 m |
| `CT_Door_Scrap_Open` / `_Close` | tin and plywood door slap | no | 10 m |
| `CT_Loop_AC` | AC condenser hum and fan | yes | 12 m |
| `CT_Loop_Transformer` | 50 Hz transformer hum | yes | 20 m |
| `CT_Loop_Turbine` | turbine hall whine | yes | 60 m |
| `CT_Loop_Factory` | press thumps and conveyor rattle when working | yes | 40 m |
| `CT_Loop_Fridge` | display fridge hum | yes | 6 m |
| `CT_Loop_Vending` | vending machine buzz | yes | 5 m |
| `CT_Loop_Crane` | gantry crane motors and beeps while moving | yes | 80 m |
| `CT_Amb_Spires` / `_Stilts` / `_Port` / `_Works` | district ambience beds (city hum without traffic, voices and radios, water slapping piles and gulls, ship horns, machinery) | yes | district |
| `CT_Use_Gondola` / `CT_Use_DisplayFridge` | putting stock on a shelf, fridge door | no | 8 m |

Rules as in the FT kit: every cue has a tone fallback, `check_defs` keeps cues and defs in step.

## Code tasks (each its own thread, after the art; list in BACKLOG.md)
- **ShellStack def and sim:** outline, storeys, bays, hit points per bay, gutted state, fire spread, chunks;
  saves and replay; tests.
- **ShellStack drawing:** instanced bays, corners, crown, gutted swap, night window lights; HLOD (city step 15).
- **City-only blueprints:** `buildable: false` for CT_Police, CT_Hospital, CT_PowerPlant and shells.
- **Boulevard, Boardwalk and Expressway road kinds** (`city-districts.md`); boardwalks and stilt houses on piles over
  water; expressway decks and maglev on piers (a layer above the 4 game levels: blocks sight, not walkable in v1).
- **City generator, per tile** (towns step 14): port `thalassa.py` (`city-districts.md`, How the generator lays it
  out): city layout file, tile seams, district fill, utilities pass.
- **City skyline**: far tiles as merged massing meshes from the layout file (with step 15 HLOD).
- **Concord rules in the city**: title gates (Palatine, Concord traders), checkpoints search, tithe collector,
  goodwill shared between Thalassa and the Concord.
- **Tile power**: substation powers its tile; blackout when broken.
- **Containers:** stacking snap points, climbable, storage slots, doors.
- **Cable spans:** stretch `CT_P_CableSpan` between two wall points chosen by the generator.
- **Tint masks** for render colours and car colours picked per building by seed.

## Build order (towns plan steps 13 to 17)
1. Concept pictures: the 8 Thalassa pictures in `city-districts.md` (Concept art) first, then one per v1 building
   (ChatGPT in sneed's Chrome, one style sheet, the way the 18 were done); show them to sneed, do not wait.
2. Plans for the 13 and the v1 new buildings in `plans.py`, `layout.py` passes (cloud, Sonnet medium).
3. Astra jobs CT_1 to CT_28 and CT_S, one at a time, never beside a PR test (PC queue side lane).
4. `make_preset.py` writes defs and blueprints; Solids measuring; the `presets` smoke grows a `city` phase.
5. ShellStack code, city generator (step 14), drawing speed (step 15).
