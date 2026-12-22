# Forests & Jungle Structure Beyond Ground Cover — Design (`colony::forest`)

A deterministic, rule-driven procedural forest and jungle ecosystem for **CRASHLANDED** (Rim3D), built directly on top of the terrain weathering, runoff, slope, aspect, and cover layers (`TerrainRules` / `TerrainDress`) and the grid-based sim plant layer (`Plants`).

Today a map has scattered wild plants plus flat ground tufts. This system turns the landscape into a legible, lived-in tropical forest mosaic: **emergent giants rising over layered rainforest canopy**, **dark mossy floors**, **treefall light gaps with fallen trunks and sapling flushes**, **tangled sunlit forest edges**, **clumping bamboo groves**, **leaning palm coasts**, **stilt-rooted brackish mangroves**, **river gallery thickets**, **misty montane cloud-forest**, and **warm north-facing pine ridges** carpeted in needles — all while keeping every road, clearing, and forest floor RimWorld-walkable and dressing a full **1 km (1024 × 1024) map in < 400 ms**.

---

## 1. Why Real Tropical Forests Look the Way They Do

Randomly scattering trees with uniform weights looks like a park or a noise field. Real tropical forests organize around five physical forces that are already present (or cheaply derived) on a Rim3D map:

1. **Vertical Light Competition (Stratification)**:
   A mature rainforest is not one layer of trees — it is five stacked ecological niches:
   - **Emergent layer (15–21 m)**: sparse buttressed giants (*kapok*) spaced ≥ 11.5 m apart that punch above the canopy roof and cast wide shade discs.
   - **Main canopy (6.5–12.5 m)**: interlocking *teak*, *cecropia*, *oak*, *willow*, *mangrove*, *cloud laurel*, or *pine* crowns depending on stand ecology.
   - **Sub-canopy (2.8–6.0 m)**: shade-tolerant *tree ferns*, clumping *bamboo* culms, under-story palms, and young pioneer saplings racing upward inside light gaps.
   - **Understory (0.5–1.8 m)**: broad-leaved *alocasia* (elephant ears), tropical *bushes*, *chokevine*, *brambles*, *berry bushes*, and *healroot*.
   - **Ground layer (0.05–0.45 m)**: *ferns*, *moss*, *swamp reeds*, *tall grass*, *grass*, and *dandelions*, plus a continuous forest-floor carpet of dry/wet leaf litter, mud, roots, moss, or pine needles.

2. **Canopy Shade vs. Sunlit Openings (Edges & Treefall Gaps)**:
   - Under closed canopy, deep shade suppresses sun-loving `Plant_Grass` (by up to 88%) and shifts the ground layer toward `Plant_Moss`, `Plant_Fern`, `Plant_Alocasia`, leaf litter, and damp humus.
   - Wherever closed forest meets a **clearing**, **river**, or **trail**, sunlight enters sideways and triggers a **6–10 m edge thicket** (`ForestEdge`): dense shrubs, *chokevine*, *brambles*, young *cecropia*, and climbing vines forming a lush visual wall.
   - Inside mature and old-growth stands, big trees periodically snap or uproot, creating **treefall gaps** (5–9.5 m radius): a torn mossy root-plate stump, a 7.5–14 m fallen trunk aligned with the ground slope, shattered deadfall branches around the impact zone, log-top shelf fungi and moss, and a bright sunlit **sapling flush** of young pioneer `Plant_TreeCecropia`, `Plant_Alocasia`, and `Plant_Fern` racing to fill the hole in the sky.

3. **Succession Age Patches**:
   A continuous forest is a patchwork of histories (`78 m` macro + `26 m` detail noise):
   - **Secondary regrowth** (younger stands): faster-growing pale-barked *cecropia*, *bamboo*, dense understory, very few emergents, lighter deadfall.
   - **Primary rainforest** (mature): balanced *teak* + *cecropia* canopy, moderate emergents, rich lianas, epiphytes, and leaf litter.
   - **Old-growth emergent groves** (ancient climax): 2.1× emergent *kapok* rate, massive *teak* trunks, heavy plank buttress roots, hanging lianas, bromeliad/orchid epiphytes, bracket fungi, thick mossy fallen logs, and root-webbed floors (`forest_roots_floor`).

4. **Hydrology, Salinity & Altitude Zones**:
   - **Brackish water + coastal mud/marsh** (altitude ≤ 1.8 m, brackish distance ≤ 10 m) → **`MangroveSwamp`**: stilt-rooted `Plant_TreeMangrove`, arched prop roots, upright pneumatophore breathing spikes, `Plant_SwampReed`, and `forest_mud_swamp` floor.
   - **Coastal sand** (altitude ≤ 3.5 m, water distance ≤ 14 m) → **`PalmCoast`**: leaning `Plant_TreePalm` (4°–11.5° lean), sparse coastal grass, beach roots, and sun-bleached driftwood.
   - **Freshwater rivers & inland marsh** (freshwater distance ≤ 8 m) → **`RiverGallery`**: cascading `Plant_TreeWillow`, riparian palms, bamboo clumps, `Plant_SwampReed`, `Plant_Chokevine`, and wet muddy/mossy banks.
   - **Moist fertile lower slopes & flats** (moisture ≥ 0.44, fertility ≥ 0.70, altitude ≤ 15 m, slope ≤ 0.38) → **`BambooGrove`**: tight clumping `Plant_Bamboo` (1.25 m culm spacing) that crowds out large canopy trees and carpets the ground in fallen bamboo culm debris (`bamboo_debris`) and dry leaf litter.
   - **High mountain ranges** (altitude ≥ 16 m) → **`CloudForest`**: gnarled, wind-leaning `Plant_TreeCloudLaurel`, abundant `Plant_TreeFern`, heavy moss carpets (`forest_moss_floor`), 1.85× epiphytes (bromeliads, orchids, bird's-nest ferns), and draped bearded lichen (`Forest_LichenCrust_A`).
   - **High, steeper, sun-facing range crests** (altitude ≥ 21 m, slope ≥ 0.18 or rocky, **north `+Y` sunny** in southern tropics) → **`RangePineRidge`**: montane `Plant_TreePine` over warm russet `forest_pine_needles` floor, mossy boulders, and snags.

5. **Aspect in the Southern Tropics (`+Y` North Sunny)**:
   Matching `TerrainRules.json` (`docs/design/terrain-rules.md`), positive Y is north and sunward. North-facing slopes receive positive `aspectWarmth`, drying slightly faster and favouring warmer/drier species (including exposed `RangePineRidge` pines at altitude), while south-facing slopes retain higher moisture, moss, ferns, and cloud-forest epiphytes.

---

## 2. Six-Pass Deterministic Pipeline (`colony::forest`)

Every pass derives its own independent `colony::Rng` via `colony::splitMix64(seed ^ kForestGenStream...)`, and floor dressing uses a per-chunk `32 × 32 m` seed matching `TerrainDress`. Same seed produces byte-identical output across runs and platforms. All tuning parameters live in `out/data/ForestRules.json` (zero hard-coded magic numbers).

| Pass | Stream | What It Computes | 1 km Time |
|---|---|---|---:|
| **1. Site & Ecology** | `kForestGenStreamSite` | 2 m Chamfer distances (freshwater, brackish, path, footprint), slope grade, north-sunny aspect warmth, combined moisture (runoff + cover wet + water proximity + water table - aspect drying), 4 m interpolated clearing/succession/bamboo noise calibrated to `clearingOpenShare`, and 11-way `StandKind` + edge strength grid. | ~59 ms |
| **2. Treefall Gaps** | `kForestGenStreamGaps` | Coarse `28 m` grid scan in mature/old-growth/cloud-forest; checks path/footprint/water clearances; stamps sunlit `gapMask` and trunk-corridor `gapLogMask`; emits uprooted hollow stump, slope-aligned giant fallen log, log-top fungi/moss, and 4–8 shattered crown deadfall branches. | ~2 ms |
| **3. Stratified Trees** | `Emergent` / `Canopy` / `SubCanopy` | Three ordered passes with O(1) spatial occupancy grids (`11.5 m` emergent, `3.2 m` canopy, `1.8 m` sub-canopy / `1.25 m` bamboo), enforcing `maxMapTreeShare` (≤ 0.22) and path/footprint clearances; spawns sunlit `Plant_TreeCecropia` saplings inside `gapMask`; stamps canopy shade onto a 2 m shade grid. | ~59 ms |
| **4. Understory & Ground** | `kForestGenStreamUnderstory` | Populates unoccupied fertile cells (strictly off paths & footprints) modulated by canopy shade (suppresses grass, boosts moss & ferns), edge boost (1.85×), and treefall gap boost (1.55×). | ~69 ms |
| **5. Cosmetic Dressing** | `TreeDress` / `FloorDress` | **5a** attaches buttress roots, mangrove stilt arches & pneumatophores, climbing & canopy-hanging lianas, trunk epiphytes, bracket fungi/lichen, and trunk-base moss to real parent trees. **5b** dresses each `32 × 32 m` chunk with spaced fallen logs (+ log-top mushrooms/moss), stumps, canopy boulders, bamboo culm debris, coastal drift, leaf litter decals, moss mounds, branches, and fern/taro accents — all slope-grounded and clearance-checked. | ~72 ms |
| **6. Floor Surfaces** | `kForestGenSaltSurface` | Assigns each cell one of 6 forest floor `FloorSurface` `variantGroups`; `floorSurfaceBlend()` computes smooth 6–8 scan weights using low/mid-frequency noise + slope/wet/shade biases matching `TerrainDress::surfaceBlend()`. | ~5 ms |

---

## 3. Two Outputs: Sim Plants vs. Cosmetic Dressing

### 3.1 Output A — Sim Plants (`out/data/forest_plants.json`)
- **Reused (16 existing defs, untouched)**: `Plant_TreeTeak`, `Plant_TreeCecropia`, `Plant_TreePalm`, `Plant_TreeWillow`, `Plant_TreePine`, `Plant_TreeOak`, `Plant_TreePoplar`, `Plant_Bamboo`, `Plant_Bush`, `Plant_Brambles`, `Plant_Berry`, `Plant_Healroot`, `Plant_TallGrass`, `Plant_Grass`, `Plant_Dandelion`, `Plant_Moss`.
- **Added (8 new tropical defs, RimWorld-baseline stats)**:
  - `Plant_TreeKapok` (emergent giant, scaled from `Plant_TreeTeak` — `growDays: 42`, `harvestYield: 65`, `maxHitPoints: 280`, wild-only).
  - `Plant_TreeMangrove` (brackish coastal tree, `Plant_TreeWillow` baseline — `growDays: 20`, `harvestYield: 32`, `fertilityMin: 0.0`).
  - `Plant_TreeCloudLaurel` (montane cloud-forest tree, `Plant_TreeOak`/`Pine` baseline — `growDays: 26`, `harvestYield: 42`).
  - `Plant_TreeFern` (sub-canopy tree fern, `Plant_Bush`/`Bamboo` baseline — `growDays: 10`, `harvestYield: 12`, `pathCost: 30`, non-tree).
  - `Plant_Alocasia` (RimWorld's own TropicalRainforest plant — `growDays: 5`, `beautyOutdoors: 2`, `pathCost: 14`, wired to existing Megascans Taro/Xanadu/Elephant Ear).
  - `Plant_Fern` (shade-loving forest floor fern — `growDays: 3`, `pathCost: 14`, wired to Megascans Boston/Lady/Bracken/Leather Ferns).
  - `Plant_Chokevine` (RimWorld's own TropicalSwamp thicket vine — `growDays: 6`, `pathCost: 30`, wired to Megascans Mile-a-Minute Vine / English Ivy / Rubber Bush).
  - `Plant_SwampReed` (riverbank/mangrove sedge — `growDays: 3`, `pathCost: 14`, `fertilityMin: 0.0`, wired to Megascans Toad Rush / Ribbon Grass).

### 3.2 Output B — Cosmetic Dressing (`out/data/forest_props.json`)
- Exact `assets/terrain_props.json` schema, **78 prop kinds across 14 families**:
  - **29 reused** verbatim from `assets/terrain_props.json` / `assets/tree_art.json`,
  - **36 new wired** directly to already-downloaded Quixel Megascans (`megascans_catalogue.json`),
  - **13 new specialized pieces** itemized in `out/NEW_PIECES.md` (buttress flange, mangrove arch/pneumatophores, hollow treefall stump, hanging/looped lianas, bromeliad, bird's-nest fern, orchid, bracket fungi/mushrooms, cloud-forest lichen).
- **Support guarantees**: every ground & trunk-base piece computes `forestGenGroundedZ()` across its rotated footprint corners and embeds by `sinkFrac` so nothing floats on slopes; every trunk-side piece attaches inside `parent.trunkRadius` at `[0.12..0.85] × trunkHeight`; every canopy-hanging liana anchors inside its parent crown with bottom cleared above local terrain; every log-top mushroom/moss anchors strictly onto horizontal fallen logs (`sizeZ <= 1.25 m`).

---

## 4. Textures (`out/data/forest_textures.json`)

Matches `assets/terrain_textures.json` (`layers` + `variantGroups` + `variantPoolsExtension`, 18 m patch blend):
- **6 Forest Floor `variantGroups`** (**45 layers total**: 17 reused from `terrain_textures.json` + 28 new verified CC0 Poly Haven, ambientCG, and downloaded Megascans scans; 6–8 scans per group so no single scan exceeds 25% of any surface):
  1. `forest_litter_dry` (8 scans)
  2. `forest_litter_wet` (8 scans)
  3. `forest_mud_swamp` (8 scans)
  4. `forest_moss_floor` (8 scans)
  5. `forest_roots_floor` (7 scans)
  6. `forest_pine_needles` (6 scans — under pines on exposed high ranges)
- **24 Tree Bark Scans** (`barkAtlases`, Poly Haven CC0 + ambientCG `Bark001`/`Bark013`/`Bark015`) mapped to all 11 tree/bamboo species.
- **21 Foliage, Vine & Litter Atlases** (`foliageAtlases`, Megascans + ambientCG `LeafSet004`/`024`/`029`/`030`).

---

## 5. Walkability & RimWorld Compatibility

- **Paths & building footprints**: zero plants and zero props on any `pathMask` or `footprintMask` cell; strict tree clearance (`1.6 m` from paths, `1.8 m` from footprints with exact 1 m ring check) and prop clearance (`0.8 m` / `0.9 m`), verified by BFS road connectivity tests.
- **Solid trunks**: trees remain 1-cell solid trunks (`isTree` + existing `Plants::trunkRadiusAt`), capped at `maxMapTreeShare = 0.22` (actual 1 km mixed-map density is `~0.062`, leaving > 93% of walkable land open between trunks — never denser or more blocking than RimWorld's `TropicalRainforest`).
- **Cosmetic props**: non-colliding in Unreal (`UTerrainDressSubsystem`), clearings capped at `0.15 m` height, and interior logs/boulders spaced (`5.5 m` / `4.5 m`) so clear walkable lanes always thread through the densest old-growth jungle.
