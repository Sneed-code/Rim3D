# Ruins & Wrecks Procedural Rules (`colony::ruins`, Pass 1)

_CRASHLANDED — tropical fray world, lore year 6650._

## 1. Goal & Design Philosophy

Ruins and wrecks should tell a physical story at a glance rather than look like random checkerboards of disconnected walls. When a player walks up to a site on a 512 m map, its **silhouette, debris pattern, surface wear, and plant regrowth** should immediately read as:
- *Who built or flew it* (**Era** & **Material**),
- *What broke it* (**Damage epicentres**, blast/fire direction, crash approach angle), and
- *How long ago it fell* (**Decay age**, load-path collapse, roof cave-in, forest-layer overgrowth, wind drifts, and puddles).

Everything is data-driven ([RuinRules.json](file:///work/neon3/RW/out/data/RuinRules.json), [ruin_textures.json](file:///work/neon3/RW/out/data/ruin_textures.json), [ruin_props.json](file:///work/neon3/RW/out/data/ruin_props.json)), deterministic per seed via independent `colony::Rng` streams per pass, and built to **keep what exists**: `MapFeatures.cpp`'s original 68%-standing `AncientWall` outline is preserved as one archetype (`legacy_ruin`), RimWorld's exact hit-point numbers and defNames remain the baseline, and existing vehicle/aircraft/shuttle/ship/Remnant-mech models are reused directly with a `damaged`/`burnt` material flag.

---

## 2. The Ten Archetypes

Every full map scatter preserves at least one `legacy_ruin` and mixes across all ten archetypes by weighted selection:

1. **Legacy Stone Ruin (`legacy_ruin`)** — Keeps `MapFeatures.cpp`'s classic rectangular `AncientWall` outline (`7-13 x 6-10 m`, ~68% standing, 2 doorway gaps of 2 cells, optional partition, 200 HP, `Unowned`), enhanced with light masonry rubble at fallen cells and an optional `RuinStash` hook.
2. **Collapsed Colony House (`colony_house`)** — Early Fray frontier dwelling (`9-14 x 8-12 m`), rectangular or L-shaped with interior partition, wood plank or sandstone/slate walls, wood/flagstone floors, broken RimWorld furniture (`Bed`, `Table1x2`), hearth/fire soot, partial sagging corner roof, fallen roof timbers/slabs, and `RuinStash` loot.
3. **Pre-War Concrete Bunker (`prewar_bunker`)** — Lattice-era (`4300-6312`) reinforced concrete fortification (`10-16 x 9-13 m`) with thick weathered concrete walls, protruding rusty rebar on broken edges, jammed bunker blast door, exterior concrete barriers, and a 42% chance of an intact **sealed Ancient Danger vault** containing `CryptosleepCasket`s and an `AncientDanger` loot/danger hook.
4. **Overgrown Stone Temple (`overgrown_temple`)** — Ancient Pre-Lattice stone sanctuary (`11-16 x 10-15 m`) with a colonnaded courtyard (`Column`s + toppled stained pillars), stepped stone sanctum, broken temple altar, heavy moss/ivy/jungle roots, and wild trees (`Plant_TreeCecropia`, `Plant_TreeOak`, `Plant_TreePalm`) bursting straight through unroofed cracked flagstones.
5. **Derelict Industrial Yard (`industrial_yard`)** — Corrugated steel & concrete warehouse bay paired with an open `BrokenAsphalt` yard (`12-18 x 10-15 m`), dead `ChemfuelGenerator` and `Battery`, rusted drums, concrete pipes, scaffolding, tarped pallets, breached rusted iron fence, oil/soot stains, and `SupplyCache` loot.
6. **Derelict Frontier Outpost (`derelict_outpost`)** — Recent Reach guardhouse (`11-16 x 10-14 m`) ringed by broken `Sandbags` and steel `Barricade`s, a burnt `Turret_Mini` corner emplacement, military crates, and `SupplyCache` loot.
7. **Crashed Shuttle / Hull Section (`crash_site`)** — Reuses `Shuttle_VTOL`, `Gunship_Kestrel`, or `TitleWreckHull` + `TitleWreckEngine` (`22-32 x 12-16 m`) with a physically carved **parabolic gouge trench**, displaced dirt berms along both flanks, a nose-down/rolled burnt primary hull at the trench head, and a **fan-shaped debris corridor** trailing down-range (`ShipChunk`, `TitleWreckDebris`, `Wreck_HullRib_Twisted`, `LandingPod`, `CargoPodMedium`, `ChunkSlagSteel`, scorch decals) + `CargoPod` loot.
8. **Burnt-Out Vehicle Wreck (`vehicle_wreck`)** — Reuses `Vehicle_Technical`, `Vehicle_Buggy`, `Vehicle_QuadBike`, or `Vehicle_Motorcycle` (`9-14 x 8-11 m`) tilted or rolled onto its side/roof (`burnt` flag), soot blast ring, detached weathered tires, slag steel, and windward sand/mud drift banked against the chassis.
9. **Downed Remnant Mech (`mech_wreck`)** — Reuses heavy (`Mech_Centroid`, `Mech_Juggernaut`, `Mech_Centurion`) or light (`Mech_Reaper`, `Mech_Lancer`, `Mech_Dragoon`, `Mech_Disruptor`) Remnant war machines (`10-14 x 10-14 m`), half-buried in a carved impact hollow (`sink = 16-34%` of height), pitched and rolled, scorched, with optional downed escort, slag steel, moss/ferns reclaiming the frame, and `SupplyCache` salvage.
10. **Battlefield Leftovers (`battlefield_remnant`)** — Carved shell craters with raised blast rims, soot centers, and wet puddles (`14-20 x 12-16 m`), broken `Sandbags`/`Barricade` firing lines (gaps where craters struck), dead `Turret_Mini`/`Turret_Autocannon`, military crates, and an optional knocked-out light mech or vehicle on the forward side.

---

## 3. Era × Material × Decay Age Rules

Four lore-aligned eras drive initial age (`age01` in `[0, 1]`), material pool, rebar likelihood, fire/scorch probability, and overgrowth multiplier:

| Era | Lore Years | Age (`age01`) | Materials | Overgrowth Mult | Rebar Chance | Fire Chance |
| --- | --- | --- | --- | --- | --- | --- |
| `pre_lattice` | 2800–4300 | `0.76–0.98` | Marble, Limestone, Sandstone | `1.35×` | `0.00` | `0.15` |
| `lattice` | 4300–6312 | `0.48–0.78` | Granite (concrete), Steel, Slate | `1.00×` | `0.72` | `0.40` |
| `early_fray` | 6312–6580 | `0.28–0.58` | Sandstone, Steel, WoodLog, Slate | `0.75×` | `0.25` | `0.55` |
| `recent_reach` | 6580–6650 | `0.06–0.34` | Steel, WoodLog, Sandstone | `0.40×` | `0.15` | `0.68` |

All buildable walls inherit RimWorld's exact `wallBaseHp` (`300`) multiplied by the stuff's `statFactors.maxHitPoints` (`BlocksGranite 1.0 → 300`, `BlocksLimestone/Sandstone/Slate/Marble 0.8 → 240`, `Steel 1.0 → 300`, `WoodLog 0.65 → 195`; `AncientWall = 200`). Standing walls receive damaged HP scaled by remaining height and age (`18%..90%` of max HP) and are tagged `Unowned`.

---

## 4. Load-Path Collapse & Structural Physics

Why real ruins look believable:
1. **Corners stand longest**: Every planned wall cell counts its orthogonal neighbours. L-corners receive `+0.42` stiffness bonus and T-junctions `+0.34`; unsupported free ends lose `-0.18`. This naturally creates recognizable corner piers and L-shaped remnants instead of speckled dots.
2. **Walls fall away from damage**: Each building receives `1–3` damage epicentres (blast impact, fire seat, or structural failure, radius `2.4–5.2 m`). Survival falls sharply toward the epicentre.
3. **Top-down stepped collapse**: Surviving walls step down in `0.25 m` masonry courses (`0.55 m` minimum stump to `3.0 m` full height) according to their survival margin. A second cantilever relaxation pass steps down or topples isolated free-standing wall stubs whose neighbours fell.
4. **Directional rubble piles**: Every fallen wall cell has an `82%` chance to drop a material-matched rubble pile (`Concrete Rubble Pile`, `Brick Debris`, `Limestone Rubble`, `Chunk*`, or `Corrugated Sheet`) offset `0.85 m` outward **away from the nearest damage epicentre** and strictly grounded on terrain.
5. **Exposed rebar**: Truncated reinforced concrete/Lattice walls (`0.65–2.45 m` tall) sprout bent rusted rebar clusters (`Ruin_RebarStub_A/B`) along their fractured tops.
6. **Roof collapse**: Interior cells retain a roof tile only when sealed (Ancient Danger vault) or supported by at least 2 nearby tall walls (`>= 2.75 m`, including one directly adjacent within `1.5 m`) outside any epicentre blast zone. Unroofed interior cells drop fallen roof slabs or charred timber trusses onto the floor below and become exposed to rain, puddles, and vegetation.
7. **Floor breakage**: Unroofed floor cells adjacent to fallen walls have a `68% × (0.4 + 0.85 × age)` chance to shatter into `PackedDirt` + `Broken Tiles Pack` / `Asphalt Debris`.

---

## 5. Weathering, Micro-Climate & Forest-Layer Overgrowth

- **Soot & fire trails**: Fire epicentres, burnt vehicles, downed mechs, and crash trenches darken nearby walls (`soot` custom-data channel) and deposit feathered `Ruin_SootPatch_A` decals and `Ash` filth.
- **Windward sand/mud drifts**: Given the map's prevailing wind angle (`defaultWindDirDeg = 235°`), standing walls (`height >= 1.0 m`) and vehicle wrecks whose windward face is open accumulate tapered `Ruin_WindDrift_SandMud` wedges banked `0.68 m` on the windward side.
- **Interior puddles**: Unroofed interior floor cells and shell crater bottoms collect shallow reflective `Ruin_Puddle_A` puddles whenever local soil moisture `>= 0.35`.
- **Forest-layer overgrowth by age** (using `effectiveAge = age01 × era.overgrowthMult`):
  - `>= 0.18`: Moss mounds (`SM_CustomMoss_01`, `sjBby`) hugging wall bases and rubble.
  - `>= 0.32`: Tropical ferns (`SM_BostonFern_01`, `SM_SilverLadyFern_01`) sprouting in unroofed cracked floors.
  - `>= 0.46`: Climbing ivy (`rkEit`, `xfcnebhqx`) aligned flush along the actual E-W or N-S face of tall standing walls.
  - `>= 0.60`: Ancient temple/forest roots (`tjztef0fa`, `wgxjfhr`) creeping over flagstones and fallen walls.
  - `>= 0.68`: Full wild trees (`Plant_TreeCecropia`, `Plant_TreeOak`, `Plant_TreePalm`) growing through broken unroofed floors, maintaining `>= 1.5 m` clearance from standing walls.

---

## 6. Surface Variety & Placement Guarantees

- **Surface texture variety**: [ruin_textures.json](file:///work/neon3/RW/out/data/ruin_textures.json) defines **78 verified photo-scanned sets** (47 Poly Haven CC0, 28 downloaded Quixel Megascans, 3 ambientCG CC0) grouped into **7 variantGroups** (`weathered_concrete`, `broken_plaster`, `rusted_metal`, `scorched_paint`, `mossy_stone`, `cracked_tiles`, `rubble_ground` — 6 to 10 scans each) blended across **18 m world patches** with a micro detail hash so no single scan exceeds **25%** of any large area.
- **Placement safety**: No site or piece ever spawns on `waterMask`, `roadMask`, `cliffMask`, or slopes exceeding `18°`. Each footprint verifies `max(height) - min(height) <= archetype.maxRiseM`, respects `12 m` map edge margin, `45 m` central spawn clearing, and `>= 25 m` inter-site spacing.
- **Ground support & walkability**: Crash trenches, berms, mech hollows, and shell craters emit `TrenchCarve` deltas before prop placement, and every piece queries `effectiveGroundHeight(grid, carves, x, y)` so nothing floats. A final 4-neighbour BFS walkability pass guarantees every non-sealed `LootHook` is reachable from the site exterior.
