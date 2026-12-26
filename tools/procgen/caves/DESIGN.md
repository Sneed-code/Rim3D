# Caves & Mines — Procedural Rules, Kit & Material Design (CV Pass 2)

_Procedural system `colony::caves` for CRASHLANDED (UE5, tropical planet, lore year 6650)._

## 1. Visual & Geological Grounding

CRASHLANDED's mountain ranges stand 4–120 m tall over rolling tropical plains, pierced by rivers, sheer 36 m cliffs, and waterfalls (`docs/design/mountains.md`). Real tropical limestone and volcanic mountain ranges are never solid featureless blocks: monsoon rainwater dissolves karst limestone into branching cave labyrinths, collapses roof pockets into turquoise **cenotes** and jungle-floored **skylights**, cuts **river caves** into valley walls, and carves **sea caves** at coastal cliffs.

Human settlement leaves its own scar on those same mountains: **abandoned and working mine adits** driven straight into cliff faces toward steel, copper, silver, and gold veins—shored every 1.5 m with rough timber sets, narrow-gauge rusty rails, ore carts, hanging lanterns, spoil heaps, and timber shaft headframes—plus stepped open-cast **quarry pits** terraced into mountain flanks.

Everything in `colony::caves` is driven by deterministic, data-only JSON rules (`out/data/CaveRules.json`, `out/data/cave_textures.json`, `out/data/cave_props.json`). The sim modifies real map cells (terrain, ground height, thick/open roof) and emits chunked cosmetic instances (`CavePiece`, 32 m chunks matching `TerrainDress`), light emitters (`CaveLight`), fog volumes (`CaveFogVolume`), and Chitinid brood mound spots (`HiveSpot`).

---

## 2. Coordinate Grid, Roof Rules & Hard Invariants

- **Grid**: 1 m cells, X east, Y north, Z up. Tunnel ceiling height is `4.0 m` (`Map::kRockBlockM`).
- **Piece origins**: bottom-centre `(x, y, z)` in world metres; front faces `-Y` at yaw 0; yaw is CCW degrees about `+Z`; optional `leanDeg` tilts around local X before yaw (exact match to `TerrainPiece` in `TerrainDress.h`).
- **RimWorld Roof Support Invariant (`6.9 m`)**: Every carved cell that keeps `Roof::Thick` (`NaturalTunnel`, `Chamber`, `RiverCave`, `SeaCave`, `MineAdit`) MUST have a solid `Rock` cell or a structural roof-support piece (`Cave_Flowstone_Column` or `Mine_TimberSet_Intact`) within `RoomRules.roofSupportRadius` (`6.9 m`). Wide chambers automatically grow a fused natural travertine column whenever their interior exceeds `safeSpanMaxRadiusM` (`5.2 m`), guaranteeing `RoofCollapse::step` never drops a newly generated cave roof on load.
- **River & Waterfall Safety**: A protected mask guards every river cell plus a `4.0 m` bank buffer and every waterfall lip and plunge pool plus a `10.0 m` (`14.0 m` for river caves) exclusion buffer. No natural tunnel, mine, cenote, or quarry ever modifies a river bed, bank, or waterfall.
- **Guaranteed Reachability**: Every cave entrance, mine adit portal, cenote rim (via horizontal passage), river cave mouth, sea cave mouth, and quarry bench (via continuous haul ramp) is BFS-verified reachable from open exterior ground. Walkable central corridors are masked so blocking props never obstruct passage.
- **Zero Living Creatures**: Chitinid brood mound spots reuse the existing static `Hive` + `Hives.json` organic prop defs; guano mounds suggest high dark ceilings without modelling bats or any living animals.

---

## 3. Six-Pass Seeded Pipeline

Each pass runs on its own independent `colony::Rng` stream derived via `colony::splitMix64(seed ^ salt)` so tuning or toggling one pass never disturbs another, and the same seed always yields byte-identical output.

### Pass 1 — Site & Geology Analysis (`kCaveGenStreamSite`)
1. Marks map edge margins (`4 m`), river buffers (`4.0 m`), and waterfall lip/pool buffers (`10.0 m`) as protected.
2. Runs 4-neighbour flood fill over `Terrain::Rock` to find connected mountain clusters meeting RimWorld's `GenStep_Caves` threshold (`minRockClusterCells = 300`).
3. Preserves rock strata (`Granite`, `Limestone`, `Sandstone`, `Slate`, `Marble`) and `Ore_*` vein masks from `Mineables` so mines target ore-rich cliffs and exposed veins sparkle with ore glints.

### Pass 2 — Natural Cave Tunnels (`kCaveGenStreamTunnels`)
Directly follows **RimWorld `GenStep_Caves`** baseline numbers (all stored in `CaveRules.json`):

| Parameter | Value | Source / Rationale |
| --- | --- | --- |
| `minRockClusterCells` | `300` | RimWorld `GenStep_Caves` minimum rock mass for caves |
| `tunnelsPerRockCells` | `3000` | RimWorld scaling: 1 root tunnel per ~3,000 rock cells (up to 3/cluster, 6/map) |
| `initialWidthMinM..MaxM` | `2.6..4.0 m` | RimWorld initial worm width |
| `minTunnelWidthM..maxTunnelWidthM` | `1.4..4.0 m` | Narrowest passable squeeze to widest main tunnel |
| `branchChancePerStep` | `0.10` | RimWorld 10% branch probability per step after `6.0 m` |
| `branchWidthFactor` | `0.78` | RimWorld child branch width multiplier |
| `maxBranchDepth` / `maxBranchesPerTunnel` | `3` / `3` | Natural tree-like karst network without turning the mountain into Swiss cheese |
| `directionChangeSpeedRad` | `0.08 rad/step` | Smooth low-frequency noise meandering |
| `minTunnelSeparationM` | `6.0 m` | Keeps rock ribs between parallel worms |
| `chamberChance` / radius | `0.35` / `3.0..4.8 m` | Widens deep nodes (>= `10 m` in) into organic chambers |

Carved cells turn into `Terrain::RoughStone` keeping `Roof::Thick`. **Cliff-foot entrance siting** (`naturalMinCliffHeightM = 5.5 m`, `entranceMaxGroundStepM = 2.2 m`) ensures natural cave mouths open at real cliff feet, river gorge walls, coastal sea cliffs, and karst sinkhole rims on `TerrainShape`-eroded mountain ranges—never on flat mesa tops. After all carving finishes, `caveGenEnforceRoofSupport` places `Cave_Flowstone_Column` pillars wherever any `Roof::Thick` span approaches `safeSpanMaxRadiusM` (`5.2 m`).

### Wall Lining & Noise Rules (Breaking the Voxel Staircase)
Grid carving on 1 m cells inherently produces 90° staircases. `wallDressing` in `CaveRules.json` eliminates the voxel look using 11 reused pieces from `assets/rock_kit.json`:
- **Face lining (`Cliff_Face_4m_A/B/C`)**: Placed across `94%` of natural cave walls (`60%` of mine drift walls between timber sets) with spatially coherent multi-scale noise (`wallNoiseSpanM = 5.5 m`, `wallNoiseJitterM = 0.24 m`), yaw perturbation (`±11°`), subtle lean (`±5°`), and scale variance (`0.88–1.18×`) while remaining strictly within the cell and `<= 4.0 m` ceiling height.
- **Corner breaking (`Cliff_Corner_Inner`, `Cliff_Corner_Outer`)**: Detects concave 90° rock pockets and convex protruding voxel steps along every tunnel/chamber wall (`95%` coverage) and chamfers/rounds them at the 45° bisector.
- **Wall toes & rims (`Cliff_Foot_A/B`, `Cliff_Lip_A/B`)**: Softens the sharp floor-to-wall crease (`58%` on non-corridor walls) and overhangs cenote and skylight rims (`78%`).

### Pass 3 — Tropical Karst Features (`kCaveGenStreamKarst`)
- **Sinkholes / Cenotes** (up to 2/map): Circular collapsed karst shafts (`4.5..7.5 m` radius) inside solid mountain rock with `Roof::None` overhead. The centre drops `2.2 m` below the water table (`Terrain::Water`), ringed by a `1.6 m` `ShallowWater` shelf and a `1.8 m` walkable `Mud`/`RoughStone` rim dressed with ferns (`SM_BostonFern_01`, `SM_SilverLadyFern_01`), moss (`SM_CustomMoss_01`), and `Pool_Rim_A/B`. A horizontal connecting cave passage links the cenote rim to the exterior or nearest cave so colonists can always walk to it.
- **River Caves** (up to 2/map): Branch off rock cliffs bordering a river gorge (strictly outside the `14.0 m` waterfall exclusion zone and never modifying original river cells). Carves a meandering `2.4..3.6 m` wide, `16..34 m` long gallery with a `ShallowWater` stream down the centre and damp `Mud` banks under `Roof::Thick`.
- **Sea Caves** (up to 2/map): Carved into coastal cliffs (`rockHeight >= 8 m`) bordering sea/shore water. Wide wave-cut mouths (`3.0..5.2 m` wide, `9..18 m` deep) tapering inward with `ShallowWater` across the outer 65% and a dry `Sand` pocket at the rear under `Roof::Thick`.
- **Skylights** (up to 4/map): Where `rockHeight <= 14.0 m` over a natural cave at least `7.0 m` from entrances, opens a `1.4..2.4 m` radius `Roof::None` hole to the sky, spawning a bright `SkylightShaft` light volume and a tropical fern/moss/root oasis directly under the sunbeam.
- **Collapsed Entrances** (30% of natural mouths): Flanks cave portals with `Rock_Boulder_S`, `MS_Limestone_Rubble_A`, and `Scree_Pile_B` while preserving a guaranteed `>= 1.5 m` passable opening.

### Pass 4 — Abandoned/Working Mines & Quarry Pits (`kCaveGenStreamMines`)
- **Mine Adits** (up to 2/map, 35% working / 65% abandoned): Driven straight into sheer cliffs (`rockHeight >= 6 m`) with preference for ore-bearing rock:
  - Straight `3.0 m` wide × `4.0 m` high drift (`18..42 m` long) under `Roof::Thick`, plus a 65% chance of an orthogonal `8..16 m` cross-cut branch with `Mine_Rail_Curve`.
  - **Timber sets every `1.5 m`**: `Mine_TimberSet_Intact` (92% in working mines) or leaning `Mine_TimberSet_Damaged` (48% in abandoned mines). Intact sets also register as roof support.
  - **Narrow-gauge rails & rail spurs**: `Mine_Rail_Straight` every `1.5 m` from `7.5 m` outside the portal to the drift face (`Mine_Rail_End`), with `Mine_Rail_Switch` + `Mine_Rail_Curve` turnouts feeding both **interior cross-cut rail spurs** and an **exterior dump rail spur** (`4.5–8.5 m`, 85% chance) curving out toward the spoil heap with a bumper stop and ore cart (`Mine_Cart_Intact` or tilted `Mine_Cart_Derailed`).
  - **Lamps**: `WallLamp` and `Mine_Lantern_Hanging` every `6.0 m` (90% lit) in working mines, or every `13.5 m` (20% lit) in abandoned mines (strictly skipped under open ventilation shafts).
  - **Collapsed sections with rubble cone**: 70% of abandoned mines suffer a cave-in `5 m` short of the face (`CaveZone::MineCollapse`), plugged by a steep `2.4–3.3 m` conical roof-fall mound (`Mine_Collapse_RubbleCone`) with flanking `Rock_Boulder_S` debris and splintered leaning `Mine_TimberSet_Damaged` timbers.
  - **Ventilation shafts**: Mines `>= 16 m` long (`85%` chance) punch a `1.15 m` radius vertical air shaft (`CaveZone::MineVentShaft`, `Roof::None`) from the deep drift up through the mountain overburden, capped on top of the eroded mountain slope with a timber-cribbed `Mine_VentShaft_Collar` (`PropAnchor::RockTop`), an interior `WoodenLadder`, and a cool daylight `SkylightShaft` down-beam.
  - **Volume-sized spoil heaps & exterior apron**: Each mine computes its actual excavated rock volume (`excavatedVolumeM3 = carvedCells * driftHeightM`), applies a `1.35×` swell factor and `30%` local dump retention, and solves the `32°` angle-of-repose cone equation (`R = cbrt(3V / (π tan 32°))`, clamped to `2.2–6.2 m`) to raise a genuine graded crushed-rock mound (`Terrain::RoughStone`, `CaveSurface::CaveRubble`) capped with scaled `MS_Rubble_Pile_A` and `5` rock-matched `Chunk*` stones per `100 m³` excavated. Opposite the spoil heap sit barrels, crates, pallets, cable reels, tools, and a 55% chance of a `4.2 × 4.2 × 7.8 m` timber `Mine_Headframe`.
- **Quarry Pits with Benches** (up to 1/map): Open-cast stepped amphitheatre (`10..15 m` radius, `Roof::None`) cut into a mountain flank (`38–86%` rock), terraced into `2..3` concentric horizontal benches (`3.5 m` wide) linked from the exterior down to the pit floor by a continuous `3.0 m` wide sloped haul ramp. Perimeter walls are dressed with downloaded Megascans `MS_Quarry_Cliff_A/B/C` faces, cut `ChunkLimestone`/`ChunkGranite`, crates, barrels, and shovels.

### Pass 5 — Cave Dressing, Chitinid Brood Mounds & Texture Blending (`kCaveGenStreamDress`)
- **Stalactites** (`Cave_Stalactite_S/M/L`): Placed strictly on `Roof::Thick` natural cave cells, top anchored flush at `groundHeight + 4.0 m`, scaled so the tip always clears the floor by at least `1.85 m` (never under skylights or cenotes!).
- **Stalagmites** (`Cave_Stalagmite_S/M/L`): Seated on damp natural cave floors along rock walls, strictly outside the walkable central corridor mask (`corridorMask == 0`).
- **Flowstone, Wet Walls & Rubble**: `Cave_Flowstone_Drapery`, reused `Fall_Face_A/B`, `MS_Leakage_Decal_A`, `Scree_Stone_A/B`, `Pebble_Cluster_A`, and `MS_Limestone_Rocks_A` along wall toes.
- **Pools & Guano**: Shallow chamber floor pools (`ShallowWater` + `Pool_Bed` + `MS_Mud_Stain_A`) and dark-chamber organic guano heaps (`Cave_Guano_Mound`, >= `10 m` from entrances).
- **Exposed Ore & Crystal Glints**: `Cave_Ore_Glint` placed flush on every exposed `Ore_*` rock face (tinted per ore kind: steel, copper, silver, gold, jade, uranium, plasteel) in both natural caves and mines, plus `Cave_Crystal_Cluster` in deep pockets.
- **Chitinid Brood Mound Spots (`Hive`)**: Up to 3 per map in dark chambers (`>= 12 m` from entrances), placing the existing `Hive` def plus 4 props from `Hives.json` (`HiveGlowPodCluster`, `HiveJellyComb`, `HiveEggCluster`, `HiveSpire`, `HiveResinArch`, `HiveNestPillar`, `HiveResinNode`, `HiveSporeVent`) within `4.5 m`.
- **Player Mining Reuse (`dressMinedCell`)**: When a colonist mines a solid rock cell into `RoughStone`, `dressMinedCell` deterministically places exposed `Cave_Ore_Glint` on adjacent ore faces, `MS_Leakage_Decal_A` on damp walls, and `Scree_Stone_A` at the toe, incrementing the affected 32 m chunk's version.

---

## 4. Unreal Engine Lighting, Darkness & Fog Rules (`kCaveGenStreamLighting`)

| Rule / Emitter | Colour / Temp | Radius / Falloff | Intensity / Density | Shadows | Notes |
| --- | --- | --- | --- | --- | --- |
| **Deep Cave Darkness** | Sky occlusion mask (`darkness_` R8) | `8.0 m` entrance falloff | `0.0` ambient deep | — | `0` under open sky (`Cenote`, `Skylight`, `Quarry`), ramps linearly to `255` over `8 m` under `Roof::Thick` |
| **Mine Lamp** (`WallLamp`, `Mine_Lantern_Hanging`) | Warm amber `[1.0, 0.72, 0.34]`, `2400 K` | `8.5 m` | `2.6` | Yes | Spaced `6 m` (working, 90% lit) or `13.5 m` (abandoned, 20% lit) |
| **Torch** (`TorchLamp`) | Fire orange `[1.0, 0.54, 0.18]`, `2000 K` | `7.0 m` | `2.2` | Yes | Optional player/expedition lighting |
| **Hive Glow Pod** (`HiveGlowPodCluster`) | Bioluminescent green `[0.42, 0.90, 0.36]`, `5200 K` | `5.5 m` | `1.35` | No | Signals Chitinid brood mounds in pitch-black chambers |
| **Crystal Glint** (`Cave_Crystal_Cluster`) | Cool cyan `[0.48, 0.82, 0.95]`, `7500 K` | `2.2 m` | `0.35` | No | Subtle specular bounce catchlight |
| **Skylight Shaft** (`SkylightShaft`) | Daylight `[0.95, 0.98, 1.0]`, `6200 K` | `5.5 m` | `3.4` | Yes | Directional sun spot + volumetric light-shaft cone from `Roof::None` opening |
| **Deep Cave Fog** (`DeepCave`) | Cool dark `[0.03, 0.04, 0.05]` | Feature AABB | `0.032` | — | Local volumetric fog volume suppressing distance visibility in dark caves |
| **Wet Mist Fog** (`WetMist`) | Damp slate-teal `[0.16, 0.22, 0.23]` | Feature AABB | `0.048` | — | River caves & sea caves |
| **Mine Dust Fog** (`MineDust`) | Warm ochre `[0.18, 0.14, 0.10]` | Feature AABB | `0.026` | — | Dusty air in working/abandoned mine adits |
| **Cenote Mist Fog** (`CenoteMist`) | Humid green-teal `[0.22, 0.32, 0.30]` | Feature AABB | `0.038` | — | Tropical humid mist over cenote water |

---

## 5. Photo-Scanned Texture Library (`out/data/cave_textures.json`)

Follows the exact `assets/terrain_textures.json` schema (`layers`, `variantGroups`, `variantPools`) so the existing `TerrainMaterials` commandlet packs them into one shared colour + normal texture array with `~18 m` macro pools and `5.5–7.0 m` cave-scale patch blending (guaranteeing **no single scan ever exceeds 25%** of any large cave area).

**60 total verified photo-scanned layers across 8 surface groups** (11 reused from `assets/terrain_textures.json`, 49 newly wired: 33 Poly Haven CC0 + 16 downloaded Quixel Megascans; **0 procedural textures needed**):

| Surface Group | Scans | Reused | New PH CC0 | New Megascans | Primary Role |
| --- | --- | --- | --- | --- | --- |
| `cave_mud` | 8 | 3 (`mud`, `mud_02`, `mud_03`) | 2 (`brown_mud_02`, `mud_forest`) | 3 (`sjymgll`, `se4n2xl`, `peDhZ0`) | Damp cave floor mud, cenote banks, river cave margins |
| `wet_limestone` | 8 | 3 (`limestone`, `rock`, `cliff_rock_02`) | 2 (`rock_wall_04`, `rock_pitted_mossy`) | 3 (`ueknfaclw`, `uebmddyn`, `ueijag3ew`) | Karst cave walls & mined limestone faces |
| `flowstone` | 7 | 0 | 6 (`marble_cliff_01..04`, `marble_rock_01/03`) | 1 (`wj0jbjxv`) | Banded calcite travertine, dripstone aprons, cenote shelves |
| `cave_basalt` | 7 | 3 (`basalt`, `wet_rock_02`, `wet_rock_03`) | 1 (`rock_wall_08`) | 3 (`vlzheg0n`, `ukohaj0mw`, `ve4kbgeg`) | Sea caves, deep granite/slate caves, dark wet basalt |
| `guano` | 8 | 1 (`dirt_02`) | 4 (`burned_ground_01`, `brown_mud_leaves_01`, `excavated_soil_wall`, `forest_ground_04`) | 3 (`peDhI20`, `sb0oaalp`, `shqnchva`) | Dark chamber floor guano & organic detritus |
| `mine_timber` | 7 | 0 | 7 (`rough_wood`, `dark_wood`, `weathered_brown_planks`, `old_planks_02`, `wood_planks_dirt`, `beam_wall_01`, `moss_wood`) | 0 | Damp shoring posts, cap beams, lagging, headframe timber |
| `rusty_rails` | 7 | 0 | 5 (`rusty_metal`, `rusty_metal_02..04`, `rust_coarse_01`) | 2 (`teckfepq`, `teendf3q`) | Narrow-gauge rails, ore carts, rusted mine hardware |
| `cave_rubble` | 8 | 3 (`scree`, `scree_02`, `scree_04`) | 3 (`rocks_ground_03/05`, `rock_boulder_cracked`) | 2 (`tinjdj1bw`, `xdhicg3`) | Collapsed sections, spoil heaps, quarry benches & ramps |

---

## 6. Prop Register Summary (`out/data/cave_props.json`)

**88 total prop kinds** (exact `assets/terrain_props.json` schema):
- **50 reused existing Rim3D meshes**: 19 `rock_kit.json` pieces (`Cliff_Face_4m_A/B/C`, `Cliff_Face_1m_A/B`, `Cliff_Corner_Outer/Inner`, `Cliff_Foot_A/B`, `Cliff_Lip_A/B`, `Rock_Boulder_S/M/L`, `Fall_Face_A/B`, `Pool_Rim_A/B`, `Pool_Bed`), 11 `terrain_props.json` pieces (`Scree_Stone_A/B`, `Scree_Pile_A/B`, `Pebble_Cluster_A/B`, `SM_BostonFern_01`, `SM_SilverLadyFern_01`, `SM_CustomMoss_01/02`, `Tree_Root_A`), 9 `Hives.json`/`codex_art.json` brood mound pieces (`Hive` + 8 hive props), 11 `codex_art.json` lamps, rock chunks, tools & ladder (`WallLamp`, `CeilingLamp`, `TorchLamp`, `ChunkGranite/Limestone/Sandstone/Slate/Marble`, `Mineaxe_Steel`, `Tool_Shovel`, `WoodenLadder`).
- **15 newly wired locally downloaded Quixel Megascans 3D models** (quarry cliffs, limestone rubble/rocks, barrels, crates, pallet, cable reel, rubble pile, leakage/mud decals).
- **23 new bespoke pieces** to model later (11 speleothems/formations + 12 mine timber/rail/switch/collapse/vent/headframe pieces; listed in `out/NEW_PIECES.md`, 0 living creatures).

---

## 7. Real `simrun --dress-json` & `TerrainShape` Compatibility

- `colony::caves::loadDressJson(path, seed, outInput)` directly parses `simrun --dress-json` region exports (`x, y, w, h, table, cells [groundZ, rockTop, terrain, ...], falls`) and can be invoked via `cavegen_cli <seed> <out.json> --dress-json <export.json>`.
- Standalone CLI scenarios port `Map.cpp` (`mapGenMountainField`, `raiseMountains`) + `TerrainShape.cpp` (`shapeTerrain` D8 drainage runoff, buttress ribs, ridge convexity, spur folds, channel cuts, talus aprons, crest smoothing) so all tests and previews run on authentic eroded tropical mountain ranges (6–60 m relief).
- **15 locally downloaded Quixel Megascans 3D models**: `MS_Limestone_Rubble_A`, `MS_Limestone_Rocks_A`, `MS_Quarry_Cliff_A/B/C`, `MS_Rusty_Barrel_A/B`, `MS_Wooden_Barrel_A`, `MS_Wooden_Crate_A/B`, `MS_Wooden_Pallet_A`, `MS_Cable_Reel_A`, `MS_Rubble_Pile_A`, `MS_Leakage_Decal_A`, `MS_Mud_Stain_A`.
- **20 new bespoke cave & mine pieces** detailed with sizes and modelling briefs in [NEW_PIECES.md](file:///work/neon3/CV/out/NEW_PIECES.md).
