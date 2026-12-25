# Ruins & Wrecks Procedural Rules (`colony::ruins`, Pass 2)

_CRASHLANDED — tropical fray world, lore year 6650._

## 1. Goal & Design Philosophy

Ruins and wrecks should tell a physical story at a glance rather than look like random checkerboards or isolated spiky pillars. When a player approaches a site on a 512 m map, its **silhouette, coherent broken wall runs, readable window/door openings, volumetric talus rubble, multi-storey cutaways, crash gouges, and tropical regrowth** should immediately read as:
- *Who built or flew it* (**Era** & **Material**),
- *What broke it* (**Damage epicentres**, blast/fire direction, crash approach vector, artillery barrages), and
- *How long ago it fell* (**Decay age**, load-path collapse, roof cave-in, north-face moss, climbing vines, roots heaving flagstones, and palms bursting through floors).

Everything is data-driven ([RuinRules.json](file:///work/neon3/RW/out/data/RuinRules.json) v2, [ruin_textures.json](file:///work/neon3/RW/out/data/ruin_textures.json), [ruin_props.json](file:///work/neon3/RW/out/data/ruin_props.json)), deterministic per seed via independent `colony::Rng` streams per pass, and built to **keep what exists**: `MapFeatures.cpp`'s original 68%-standing `AncientWall` outline is preserved as `legacy_ruin`, RimWorld's exact hit-point numbers and defNames remain the baseline, and existing vehicle/aircraft/shuttle/ship/Remnant-mech models are reused directly with a `damaged`/`burnt` material flag.

---

## 2. The Eleven Archetypes

Every full map scatter preserves at least one `legacy_ruin` and mixes across all 11 archetypes by weighted selection. Every architectural archetype rotates across `0°/90°/180°/270°` and rolls distinct plan shapes (`variantTag`) and decay states per seed:

1. **Legacy Stone Ruin (`legacy_ruin`)** — Keeps `MapFeatures.cpp`'s classic rectangular `AncientWall` outline (`7-13 x 6-10 m`, ~68% standing, 2 doorway gaps of 2 cells, optional partition, 200 HP, `Unowned`), enhanced with masonry rubble at fallen cells and an optional `RuinStash` hook.
2. **Collapsed Colony House (`colony_house`)** — Early Fray frontier dwelling (`10-15 x 8-12 m`) with 4 plan shapes (`rect_cabin`, `l_homestead`, `porch_cottage`, `t_wing`), long coherent stepped wall runs, legible door & window openings (`sill 0.92 m`, `lintel 2.18 m`), 1–2 standing triangular gable ends (`Ruin_GableTriangle_A`), collapsed roof timbers/rafters and corrugated iron sheets fallen **inside** the rooms, volumetric talus rubble cones matched to missing wall volume at every break, RimWorld furniture (`Bed`, `Table1x2`), hearth soot, and `RuinStash` loot.
3. **Pre-War Concrete Bunker (`prewar_bunker`)** — Lattice-era (`4300-6312`) **1–2 storey** reinforced concrete fortification (`12-16 x 10-14 m`, `2f_command_bunker` / `2f_l_bastion` / `1f_pillbox_bunker`) with collapsed `UpperFloor` slabs, broken concrete `Stairs`, hanging floor slabs suspended on bent rusty rebar (`Ruin_HangingSlab_Rebar`), rebar bristles on broken tops, jammed blast door, exterior concrete barriers, and a 42% chance of an intact **sealed Ancient Danger vault** with `CryptosleepCasket`s.
4. **Overgrown Stone Temple (`overgrown_temple`)** — Ancient Pre-Lattice sanctuary (`12-17 x 11-15 m`, `colonnade_sanctum` / `stepped_shrine` / `cloister_court`) with flanking `Column`s and toppled pillars, broken temple altar, climbing tropical vines, north-face moss, gnarled jungle roots visibly lifting & tilting broken flagstones (`8–22°`), and tropical palms (`Plant_TreePalm`, `Alexandra Palm`, `Tropical Palm`) bursting through unroofed floors.
5. **Derelict Industrial Yard (`industrial_yard`)** — **1–2 storey** factory/warehouse shell (`13-18 x 11-15 m`, `2f_factory_bay` / `1f_warehouse_yard`) with upper concrete mezzanine/walls, broken stairs, hanging upper slab on rebar, collapsed roof sheets inside, dead `ChemfuelGenerator` & `Battery`, open fenced yard with rusted drums, concrete pipes, scaffolding, pallets, and `SupplyCache` loot.
6. **Derelict Frontier Outpost (`derelict_outpost`)** — Recent Reach guardhouse (`11-16 x 10-14 m`, `checkpoint_outpost` / `perimeter_guardhouse`) with window slits, broken `Sandbags` & steel `Barricade`s, burnt `Turret_Mini`, military crates, and `SupplyCache` loot.
7. **Crashed Shuttle / Hull Section (`crash_site`)** — Reuses `Shuttle_VTOL`, `Gunship_Kestrel`, or `TitleWreckHull` + `TitleWreckEngine` (`28-36 x 16-20 m`, oriented along N/E/S/W ±18°) with a **deep 1.55–2.85 m carved gouge trench**, prominent **ploughed soil berms (0.55–1.15 m)** along both flanks plus a **0.95 m pushed dirt prow mound** ahead of the nose, **hull broken into 2–3 distinct sections** along the track (nose hull, torn rib-exposed mid-fuselage `Wreck_FuselageSection_Mid`, detached tail/engine), a wide **scorched ground fan**, **5–9 uprooted & snapped trees/palm trunks** pushed outward at the entry, power-law **debris thinning with distance**, and `CargoPod` loot.
8. **Burnt-Out Vehicle Wreck (`vehicle_wreck`)** — Reuses `Vehicle_Technical`, `Vehicle_Buggy`, `Vehicle_QuadBike`, or `Vehicle_Motorcycle` (`9-14 x 8-11 m`) tilted or rolled (`burnt` flag), soot blast ring, detached tires, slag steel, and windward sand/mud drift.
9. **Downed Remnant Mech (`mech_wreck`)** — Reuses heavy (`Mech_Centroid`, `Mech_Juggernaut`, `Mech_Centurion`) or light (`Mech_Reaper`, `Mech_Lancer`, `Mech_Dragoon`, `Mech_Disruptor`) Remnant war machines (`10-14 x 10-14 m`), half-buried in a carved impact hollow (`sink = 16–34%`), pitched/rolled, scorched, with optional downed escort and tropical ferns/moss reclaiming the frame.
10. **Battlefield Leftovers (`battlefield_remnant`)** — Dense military combat scar (`18-25 x 16-22 m`) featuring a **carved zigzag infantry trench** (`1.25 m` deep with parapet berms & corner revetments), **2–4 circular foxholes** with sandbag lips, continuous **sandbag walls**, **4–8 concertina barbed wire coils** forward of the trench, **2–3 overlapping artillery crater clusters** (7–12 craters with muddy puddles), an integrated **destroyed concrete pillbox bunker** with rebar & burnt turret, a **burnt-out vehicle** in no-man's-land, **6–11 spent brass casings decals**, and **age-driven tropical overgrowth** (raw mud/scorch when young → jungle-choked palms, ferns & vines when old).
11. **Thalassa Outskirts Tenement Shell (`tenement_shell`)** — **NEW in Pass 2**: Lattice-era **3–4 storey urban apartment shell** (`12-17 x 10-14 m`, `slab_tenement` / `l_tenement` / `u_courtyard`) with regular rhythmic facade windows on every storey, interior apartment partitions, corner stairwell with concrete `Stairs` / `Ruin_BrokenStairs_A/B`, dramatic cutaway upper-floor collapse (`UpperFloor`), broken slabs hanging at 30–52° on bent rebar, massive ground-level talus rubble cones, climbing vines, and tropical saplings reclaiming open rooms.

---

## 3. Coherent Load-Path Collapse, Volumetric Rubble & `BuildingHoles`

1. **Coherent wall runs (no isolated spiky pillars)**: Wall survival combines a low-frequency perimeter stability wave with localized blast/fire epicentres, corner (`+0.42`) and T-junction (`+0.34`) stiffness bonuses, followed by **2 neighbour smoothing passes** (`wallStepMaxDeltaM = 0.75 m`) and strong isolated-pillar elimination (`isolatedPenalty = 0.75`). Walls break into long continuous runs that step gradually down in `0.25 m` courses toward breaches.
2. **Legible openings & gables**: Exterior wall runs carry framed doorways (kept walkable via `keepClear`) and window cutouts (`sill 0.92 m`, `lintel 2.18 m`). Surviving short-axis end walls of `colony_house` retain standing triangular gable ends (`Ruin_GableTriangle_A`).
3. **Volumetric talus rubble cones**: Every missing metre of wall height across all storeys (`missingWallH`) accumulates masonry volume (`~0.48 m³` per metre including bulking). Break zones emit `Ruin_RubbleCone_A` talus scree mounds (~33° angle of repose, height & radius computed directly from `V = (1/3)πr²h`) banked snugly at the foot of wall breaks, skirted by material-matched masonry chunks.
4. **Multi-storey load continuity**: Upper-storey walls (`storey >= 1`) stand only where the load-bearing wall directly beneath stands at full `3.0 m` height (zero air gaps). Collapsed upper-floor edges sprout `Ruin_HangingSlab_Rebar` slabs dangling at `30–52°` on bent rebar.
5. **Map-gen `BuildingHoles` seeding**: Every truncated non-sealed wall (`heightM < 2.80 m`) emits 1–3 `WallHoleSeed` records matching `colony::HoleHit` (`ColonySim/Holes.h`) so `UWallHoleSubsystem` draws fractured tops and exposed rebar immediately on load.

---

## 4. Tropical Overgrowth & Micro-Climate

- **North-shaded moss bias**: Walls open to the shaded north face (`+Y`) receive `+0.42` `northMoss` boost and clustered moss cushions along their north base.
- **Vines up walls**: Multi-strand `Overgrowth_Ivy_A/B`, `Overgrowth_HangingVine_A`, and `Overgrowth_GreenVine_A` climb and drape flush on standing walls across all storeys.
- **Roots lifting slabs**: Gnarled roots (`Overgrowth_TempleRoots_A`, `Overgrowth_ForestRoots_A`) heave surrounding unroofed flagstones (`liftM` up to `0.16 m`, `tiltPitchDeg`/`tiltRollDeg` `8–22°`).
- **Palms & saplings through floors**: Tropical palm saplings (`Alexandra Palm`, `Tropical Palm`) sprout from `effectiveAge >= 0.44`, followed by mature `Plant_TreePalm` / `Plant_TreeCecropia` / `Plant_TreeOak` bursting through broken unroofed floors at `>= 0.62`.
- **Soot, windward drifts & puddles**: Fire epicentres and burnt wrecks leave feathered soot decals; prevailing wind (`235°`) banks sand/mud wedges on windward wall bases; wet unroofed floors and shell craters hold reflective rainwater puddles.

---

## 5. Placement & Surface Guarantees

- **Roads first**: `placeMapRoads` executes before `placeMapFeatures`; no site or prop ever lands on `waterMask`, `roadMask`, `cliffMask`, or slopes `> 18°`.
- **Surface texture variety**: [ruin_textures.json](file:///work/neon3/RW/out/data/ruin_textures.json) provides **78 verified photo-scanned sets** (47 Poly Haven CC0, 28 Quixel Megascans, 3 ambientCG CC0) across **7 `variantGroups`** blended over **18 m world patches** (every single variant `<= 25%` share).
- **Walkability**: Ground-storey 4-neighbour BFS guarantees every non-sealed `LootHook` is reachable from outside the site.
