# NS — Thalassa Street Rules (Pass 2) Report

## Pass 2 Changes (All 9 Review Defects + Megascans + Makefile Fixed)

| # | Review Finding | What Pass 2 Changed |
|---|---|---|
| 0 | **Makefile exceptions for doctest** | Split `CXXFLAGS` (`-fno-exceptions -fno-rtti`) and `TEST_CXXFLAGS` (with exceptions enabled) in `out/code/citygen_patched/Makefile` so `StreetDressTests.o` compiles with exceptions while all library objects remain `-fno-exceptions -fno-rtti`. |
| 1 | **Tile caps starved district HG** | Replaced first-come tile-cap exhaustion with Liang-Barsky in-tile street length weighting (`inTileLengthM / totalInTileLengthM`) across decals, infra, clusters, furniture, and per-district lit-prop quotas, plus a guaranteed coverage fallback for every street `> 30 m`. Added doctest verifying every district (`CC`, `HG`) and every street `> 30 m` gets both props and decals. |
| 2 | **Clusters never placed (`clusters = 0`)** | Moved Pass 4 (clusters) BEFORE general furniture with a dedicated 30% tile budget, upgraded clearance from circular bounding-radius to exact 2D SAT OBB checks so kerb-aligned stalls fit pavements cleanly, expanded recipes from 8 -> **12** (actively placing `CT_P_FoodCart`, `CT_P_NoodleBar`, `CT_P_FishCrates`, `TC_Kiosk`, `UR_Counter`, `CT_P_LanternString`), and set dense 11 m stall pitch in market and under-bridge corridors. Added doctest checking `clusters > 0` on both C3 and C4 and market/hawker cluster emission. |
| 3 | **Absurd counts (961 inlets, 291 crossing signs, 416 lamp arms)** | Moved `StreetSignCrossing` to `crossing_approach` (excluded from random furniture; emitted strictly 1 per real crossing approach). Changed `ThalassaStormInlet` to continuous chainage spacing (36 m per gutter on Boulevards/Streets, 40 m staggered on Lanes, plus terrain low points), strictly IN the gutter line and clipped out of junctions/cross-streets. Separated lighting cleanly by road kind: main road lamps 28–30 m staggered, alleys hanging lanterns/blade signs (no highway poles), under-bridge soffit lamps 18 m. |
| 4 | **Bollard zig-zag & prop yaw** | Removed bollards from random mid-block furniture; emitted dedicated straight kerb-parallel rows (3 bollards, exact 1.65 m pitch, **0.50 m behind kerb face**, confined to straight segments) flanking corners and crossings. Aligned all kerb-side prop yaws parallel to the kerb (`seg.yawDeg` / `+180°`; only projecting blade signs at `±90°`). |
| 5 | **Overlapping junctions** | Added clustered `StreetDressJunctionNode` detection (4-way and T-junctions): emits **one** unified `zone = "junction"` surface patch + 4 `kerb_return` corner fillets; clips intersecting street carriageways, pavements, kerbs, and gutters cleanly at junction kerb lines (`streetDressInOtherStreetCorridor`); stops centre dashes and yellow lines cleanly before stop bars; emits exact-centered `crossing` patches + `tactile` paving aprons + zebra bars + stop bars at qualifying approaches. |
| 6 | **Patchwork seams & green moss / mud on roads** | Removed `deck_concrete_moss`, muddy tracks, and brown dirt from all carriageway pools (kept strictly dark-asphalt/concrete families; moved rusty grates to `gutter_industrial_grate` for `FU`/`NA`). Each street draws a coherent 8-scan dark-asphalt sub-pool with wide 44% smoothstep soft-mask crossfades across ~18 m patches (`blendWeight` 0.0 -> 0.5). Pavements compute plot-boundary frontage breaks per street side and keep one consistent paving scan per frontage, changing cleanly at plot boundaries. |
| 7 | **Oversized decals (> 3 m)** | Rescaled all 25 decal rules realistically (`maxL <= 2.90 m`, `maxW <= 2.0 m`): oil stains 0.35–1.45 m, thin cracks 0.18–0.38 x 1.2–2.8 m, cut asphalt patches 0.75–1.55 x 1.1–2.4 m, soft gutter/low-spot puddles 0.32–1.65 x 0.85–2.8 m. Replaced procedural masks with 49 verified Quixel Megascans decal textures where photo scans fit. Added doctest asserting zero decals exceed 3.05 m. |
| 8 | **Low catalogue variety on C3+C4** | Added deterministic per-district deck cycling across `verge`, `outer`, `inner`, `quay_edge`, `wall_mount`, and `overhead_span` props, plus district-matched harbour/garden/core distributions (`HG`: bollards, mooring bollards, crates, fish boxes, tarped cargo, palms, heritage lamps; `CC`: planters, benches, kiosks, banners, shelters; `HA`: market stalls, food carts, noodle bars, fish crates, barrels, pallets, lantern strings). Added C3+C4 variety test (`>= 55` unique prop kinds, `>= 60` unique layers). |
| 9 | **Determinism (`stats.elapsedMs`)** | Removed `elapsedMs` from `streetDressToJson` (retained on C++ `StreetDressStats` for test assertions and printed to `stderr` in `city_cli.cpp`) so saved JSON outputs compare byte-for-byte identical without stripping. |
| + | **Quixel Megascans integration** | Added **48** Megascans 4K urban surface layers, **49** Megascans decal textures (across 19 of 25 decal rules), and **37** Megascans 3D urban props using real `size_m` footprints and `"source": "megascans"`, all verified against `review/megascans_city.json` while keeping all 105 Poly Haven sets and all 47 PR 647 props. |

---

## Asset Catalogue Counts

| Catalogue | Pass 1 | Pass 2 | Breakdown |
|---|---:|---:|---|
| Texture layers (`street_textures.json`) | 110 | **158** | 105 Poly Haven (CC0) + **48 Quixel Megascans (4K)** + 4 ambientCG (CC0) + 1 procedural paint wear |
| Variant groups | 15 | **16** | Added `gutter_industrial_grate`; removed moss/mud from carriageway groups |
| Road kinds preserved (PR 647) | 13 / 13 | **13 / 13** | All 5 kinds + 8 surfaces preserved verbatim + 11 `citygenRoadKinds` |
| Decal rules (`street_decals.json`) | 22 | **25** | 19 rules backed by **49 verified Megascans decal assets** + 2 Poly Haven + 4 procedural water/stencil |
| Street props (`street_props.json`) | 101 | **138** | **47 / 47 PR 647 kept** + 36 Thalassa kit + 18 Poly Haven 3D + **37 Quixel Megascans 3D** |
| Organic cluster templates | 8 | **12** | Added `noodle_bar_cluster`, `kiosk_plaza_cluster`, `harbour_fish_market_cluster`, `roadworks_repair_cluster` |
| Forbidden wheelie bins (`UR_Bin`, `SR_Bin*`) | 0 | **0** | Hard-blocked in asset loader, emitter, and doctest |

---

## Calibrated Target Densities (Per km of Street)

Measured in-tile street network: **C3 = 18.82 km** (`CC` 13.00 km, `HG` 5.82 km; Boulevard 2.80 km, Street 10.01 km, Lane 6.01 km), **C4 = 16.12 km** (`CC` 3.62 km, `HA` 11.28 km, `HG` 1.22 km).

### Props per km by Kind (C3 / C4 Target Budget)

| Prop Category / Kind | Spacing / Rule | Target / km (Both Sides) | Est. C3 (18.8 km) |
|---|---|---:|---:|
| Storm inlets (`ThalassaStormInlet`) | 36 m/gutter (Blvd/St), 40 m staggered (Lane) + low points, clipped at junctions | ~28–38 / km | ~530–680 |
| Inspection manholes (4 kinds: kit/PH/MS) | 65 m on Blvd/Street carriageways outside junctions | ~10–12 / km | ~190–225 |
| Main street lamps (`LampArm`/`Single`/`Heritage`/`Old`) | 30 m staggered (Blvd), 28 m staggered (Street) | ~24–28 / km | ~450–520 |
| Alley & underpass lighting (`LanternString`/`HangingLantern`/`UnderLight`/`BladeSign`) | 20–26 m on Lanes, 18 m under viaducts, 38 m blade signs | ~12–18 / km | ~220–320 |
| Crossing signs (`StreetSignCrossing`) | Strictly 1 per real crossing approach | ~6–9 / km | ~110–170 |
| Straight kerb bollard rows (8 kinds: kit/MS) | 3 bollards @ 1.65 m, 0.50 m behind kerb face at corners & crossings | ~20–28 / km | ~380–520 |
| Junction signals & corner signs | 2–3 per junction corner outside carriageways | ~5–8 / km | ~95–150 |
| Organic clusters (12 recipes: stalls, carts, noodle bars, kiosks, cafes, palms, cargo) | 11 m dense rows in market/under-bridge, 24 m regular (anchor + 3–5 satellites) | ~45–75 / km (~12–20 clusters/km) | ~850–1,350 |
| District-matched pavement furniture & wall mounts (deck-cycled) | 15–19 m pitch, proportional per street | ~45–65 / km | ~850–1,200 |
| **Total Props** | Distributed proportionally across all districts (`maxPropsPerTile = 5200`) | **~200–255 / km** | **~3,700–4,800** |

### Decals per km by Kind (C3 / C4 Target Budget)

| Decal Category / Kind | Rule / Size Bounds | Target / km | Est. C3 (18.8 km) |
|---|---|---:|---:|
| Structural crossing zebra bars & stop bars | 4–7 bars + 1–2 stop bars per real crossing (`<= 2.85 m`) | ~22–32 / km | ~420–600 |
| Centre dashes (`paint_wear_centre_dash`) | 8.5 m pitch on Blvd/Street, stopped before stop bars (`<= 2.50 m`) | ~55–70 / km | ~1,050–1,300 |
| Puddles (`puddle_low_spot`, `puddle_gutter_stream`, `puddle_carriageway_rut`) | Soft puddles in gutters/low spots (`0.32–1.65 x 0.85–2.80 m`) | ~35–50 / km | ~660–940 |
| Road wear & repairs (`oil_stain_dark`, `cold_patch_repair`, `utility_trench_cut`, `tyre_skid_pair`, cracks) | Megascans stains/cracks/patches (`0.18–1.55 x 0.45–2.80 m`) | ~55–75 / km | ~1,050–1,400 |
| Organic, grime & weathering (leaves, fronds, moss, paper litter, washdown, rust drips, leaks, mud, salt, yellow edge) | Megascans organic/grime/leakage (`0.12–1.35 x 0.45–2.80 m`) | ~60–90 / km | ~1,130–1,700 |
| **Total Decals** | Proportional per street, zero decals `> 3.0 m` (`maxDecalsPerTile = 7000`) | **~230–315 / km** | **~4,300–5,900** |

---

## Deliverables Verified (Static Audit — No Local Compiler Run)

- `out/assets/street_textures.json`: 158 layers, 16 variant groups, all 105 Poly Haven & 48 Megascans IDs verified against reference catalogues, zero moss/mud in carriageway groups.
- `out/assets/street_decals.json`: 25 rules, 49 Megascans decal assets verified, every rule `maxL <= 2.90 m`, `maxW <= 2.0 m`.
- `out/assets/street_props.json`: 138 props (47 PR 647 kept + 37 Megascans 3D verified with real `size_m` footprints), 12 cluster templates, 0 forbidden wheelie bins.
- `out/code/StreetDress.h`, `out/code/StreetDress.cpp`: balanced syntax, zero shadows, zero unused locals, zero exceptions/RTTI, zero UE forbidden macros, 100% `streetDress`/`StreetDress` unity-build prefixed.
- `out/code/StreetDressTests.cpp`: 7 doctest suites covering assets/Megascans, byte-identical determinism, OBB spatial/decal/junction invariants, fair district + `> 30 m` street coverage, C3+C4 clusters & market/under-bridge stall rows, surface cleanliness & `< 25%` variety, and `< 300 ms` performance budget.
- `out/code/citygen_patched/{CityGen.h,CityGen.cpp,city_cli.cpp,Makefile}` & `out/code/integration.md`: updated Makefile with separate `TEST_CXXFLAGS` (exceptions enabled for doctest).
