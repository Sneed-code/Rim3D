# Interior Procedural Generation Design (`colony::interiors`)

## Purpose and scope

`colony::interiors` fills **any walkable building footprint** — preset buildings, Thalassa city plots (`astra_tcr`), `ShopRow` tenements, town buildings, and standalone ruins — with believable rooms, interior walls, doors, exterior windows, multi-storey stairs, blended photo-scanned wall/floor surfaces, real RimWorld furniture things, stocked storage items, tabletop clutter, lighting, wear/filth overlays, and RimWorld room statistics.

The city thread (`astra_tcr`) owns streets, elevated decks, shell stacks, and outer building envelopes. `colony::interiors` owns everything **inside the walls** across walkable storeys 0–3 (up to 4 levels, 1 m cell grid, 3 m storey height).

## Why the layouts read as real buildings

Real buildings are not random Voronoi cells stuffed with props. Every building obeys four architectural laws encoded in `out/data/InteriorRules.json`:

1. **Public-to-private circulation gradient.** The street entrance (`-Y` facade by default) always opens into a public threshold (`entry`, `corridor`, `living`, `sales_*`, `bar_floor`, `guard_room`, or `nave`), never directly into a bathroom, vault, holding cell, or bedroom. Private rooms sit at the rear or along flanking wings and act as leaf nodes in the room adjacency tree.
2. **Five structural floor-plan grammars** matched to building typology:
   - `residential_suite` (`family_house`): day/social band at the front (`living`, `dining`, `kitchen`), quiet/private band at the rear (`master_bedroom`, `bedroom`, `bathroom`), plus optional logical kitchen–dining loop door.
   - `double_loaded_corridor` (`tenement_flat`, `hotel`, `school`, `office`): a 2 m wide central spine running from the entrance with rooms arrayed cleanly along both flanks (`3–5 m` deep), every room opening directly onto the corridor.
   - `front_back_commercial` (`shop_general`, `shop_apothecary`, `shop_arms`, `shop_tailor`, `bar_noodle`): 56–65% open front trading/bar floor behind glazed street windows, separated by a partition from back-of-house rooms (`kitchen`, `dispensary`, `workshop_bay`, `storage`, `bathroom`). Upper storeys automatically transition to flats or guest rooms.
   - `open_hall_with_ancillary` (`workshop`, `warehouse`, `barracks`, `lab`, `temple`, `market_hall`, `factory_floor`): one dominant open hall occupying ~70% of the floorplate, flanked by a 3–5 m support strip (`private_office`, `storage`, `server_room`, `bathroom`). Halls spanning >= 12 m automatically insert structural `Column`s on a 6 m grid so every cell remains within RimWorld's **6.9 m roof support radius** (`RoomRules.roofSupportRadius`).
   - `civic_monumental` (`clinic`, `police_post`, `palace_court`): full-width front foyer/guard desk facing the street, symmetrical left/right support wings (`exam_room`/`dispensary`, `holding_cell`/`evidence_room`, `archive`/`vault`), and a central ceremonial or care hall (`ward`, `court_hall`, `evidence_room`).
3. **Functional furniture relationships and guaranteed clearances.**
   - Wall-hugging pieces (beds, dressers, shelves, workbenches, counters, stoves, toilets, basins, cabinets) align their back flush against interior walls, face inward into the room, and avoid covering windows when blank wall runs exist.
   - Paired furniture attaches relationally: chairs and stools spawn around `dining_table`, `desk`, `bar_counter`, `student_desk`, and `bench` facing their host; `EndTable` and `VitalsMonitor` spawn beside beds; `CoffeeTable` spawns with 1 m legroom in front of `Couch`.
   - Narrow rooms step down gracefully (e.g., `Table2x2` automatically steps down to `Table1x2` in a 3 m wide dining room so chairs remain reachable).
   - **Hard BFS reachability gate:** before committing *any* floor piece, the solver verifies (a) every footprint cell is inside the room and outside 1-cell door keepouts and prior interaction spots, (b) the piece's own interaction cell (or seating access cell for chairs/stools/sofas) is free and inside the room, and (c) a local room BFS still connects every door and every interaction spot in the room. Every room, door, bed, chair, workbench, and shelf is mathematically guaranteed reachable.
4. **Layered realism: lighting, clutter, stored stock, wealth, era, faction, and decay.**
   - **Lighting:** every room receives ceiling lamps, chandeliers (rich/Concord), or floor torches (Clan) spaced by `lightSpacingM` (4–6 m).
   - **Real storage contents:** storage furniture with `storageSlots > 0` (`Shelf`, `FT_P_PalletRack`, `CT_P_Gondola`, `CT_P_DisplayFridge`, `TC_Evidence`, `TC_Dispensary`, `TC_ArmRack`, `TC_Archive`, `TH_P_VaultShelf`, `Dresser`, `Bookcase`, `FT_P_Fridge`) is populated with real RimWorld item stacks (`MealSimple`, `RawRice`, `Beer`, `MedicineIndustrial`, `MedicineLumen`, `Steel`, `ComponentIndustrial`, `Cloth`, `Silver`, `Jade`, `Apparel_*`, `Gun_*`) matching the room's domain.
   - **Tabletop & wall dressing:** tables, desks, counters, and dressers receive small tabletop clutter (`Clutter_DishSet`, `Clutter_NoodleBowls`, `Clutter_Bottles`, `Clutter_PaperFiles`, `Clutter_MedTray`, `Clutter_CashTill`, `Clutter_TeaSet`, `Clutter_DeskLamp`) strictly resting at `storeyZ + clutterTopZ`. Walls receive framed art, mirrors, clocks, notice boards, chalkboards, faction banners, and window curtains.
   - **Wealth (`poor` / `middle` / `rich`):** drives prop substitutions (`CT_P_Mattress` <-> `Bed` <-> `DoubleBed` <-> `RoyalBed`, `Stool` <-> `DiningChair` <-> `Armchair`, `CeilingLamp` <-> `Chandelier`, `FueledStove` <-> `ElectricStove`), floor/wall material pools (worn plaster & bare planks -> clean paint & timber -> oak panelling, parquet & marble/terrazzo), clutter density, stock fullness, and quality factor on RimWorld room stats.
   - **Era (`Lattice` / `Fray` / `Reach` / `Concord`) & Faction (`FrayCompact` / `Concord` / `FreeHold` / `Clan` / `Pirate`):** set paint palettes, grime bias, autodoor preference, and faction-specific furnishings (e.g., Concord white stone/gold, chandeliers, and `TC_BenchSeat`; Clan bedrolls, fueled stoves, and torches).
   - **State (`tidy` / `lived_in` / `abandoned` / `looted`):** feeds directly into ruins and worn city quarters. `lived_in` keeps anchor furniture intact while adding light yaw jitter (`±4°`), minor wear, and occasional dirt. `abandoned` and `looted` strip 25–42% of furniture, drain storage stock to 8–25%, tear off 25–45% of door leaves (`missingLeaf: true`), damage remaining pieces down to 25–45% HP, and scatter `Dirt`/`Ash`/`Blood` filth piles, Megascans rubble/trash-bag debris, and crack/leak/graffiti decals without breaking walkability.

## Six deterministic passes (`colony::Rng`)

Each pass initializes its own `colony::Rng` from `splitMix64(spec.seed ^ kSalt)` so editing a later pass never reshuffles earlier passes:

1. `interiorGenPassPartition`: footprint mask (rectangular or arbitrary L-shape/courtyard `cellMask`), perimeter `OuterWall`s, room rectangles per layout pattern, 4-connected flood-fill into `RoomRecord`s.
2. `interiorGenPassOpenings`: street-facing main entrance door, Kruskal MST + logical loop interior doors, rhythmic exterior windows (omitting party walls, corners, and windowless rooms like vaults/cells/bathrooms), and multi-storey `Stairs` shafts.
3. `interiorGenPassSurfaces`: assigns RimWorld floor defs (`WoodFloor`, `StoneTile`, `Carpet`, `SterileTile`, `SmoothedStone`, `Flagstone`) and selects primary + secondary blended scans from `out/data/interior_textures.json` (`106` verified CC0 Poly Haven + Quixel Megascans layers across `12` variantGroups of 8–10 scans each, ensuring no scan dominates >25% of a large building or block).
4. `interiorGenPassFurniture`: structural columns for wide halls, priority-ordered furniture placement with hard door-keepout + interaction-spot + BFS connectivity verification, rugs, wall decor, and room lighting.
5. `interiorGenPassClutterAndStock`: real stored item stacks in storage slots and tabletop clutter strictly supported on host furniture tops.
6. `interiorGenPassStateAndStats`: applies `Tidy`/`LivedIn`/`Abandoned`/`Looted` wear/filth/ruin debris/decals and computes exact RimWorld room stats (`beauty`, `space`, `wealth`, `cleanliness`, `impressiveness` + stage label) using `RoomStatRules.json` formulas.

## Building types (20) and Thalassa (`astra_tcr`) integration

All 20 building types are data-defined in `InteriorRules.json`: `family_house`, `tenement_flat`, `barracks`, `clinic`, `workshop`, `shop_general`, `shop_apothecary`, `shop_arms`, `shop_tailor`, `bar_noodle`, `warehouse`, `office`, `lab`, `police_post`, `temple`, `school`, `hotel`, `market_hall`, `factory_floor`, `palace_court`.

`footprintFromThalassaPlot()` consumes `astra_tcr/data/cities/thalassa.json` plot records directly via `thalassaPlotMapping` (35 Thalassa plot types mapped to building types, wealth, era, faction, and walkable footprint bounds), preserving world `(x, y, z, yaw)` metadata for seamless tile placement.

All 6 Astra job **TC_18** meshes (`TC_Evidence`, `TC_ArmRack`, `TC_Exam`, `TC_Dispensary`, `TC_Archive`, `TC_BenchSeat`) are wired into clinic, Watch post, guild office, and Tithe Court room rules by exact ID and tagged `"pending TC_18"` in `interior_props.json` and `NEW_PIECES.md`.
