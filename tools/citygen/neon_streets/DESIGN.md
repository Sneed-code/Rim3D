# Thalassa Street Dressing — Design & Visual Rules (Pass 2)

## Why Thalassa's streets looked too clean — and how these rules close the gap

Compare `ref/concepts/render_now_B3_street.jpg`, `render_now_C4_street.jpg`, and `render_now_market.jpg` against the guiding-star concept plates (`A1_aerial.jpg`, `A2_core_street.jpg`, `A3_night_market.jpg`):

1. **Coherent layered asphalt & frontage stone vs. uniform slabs or noisy quilts**: Today's preview lays a single uniform paver across entire blocks with a flat mirror coat. In `A2_core_street.jpg` and `A3_night_market.jpg`, carriageways read as one continuous dark asphalt surface broken by subtle ~18 m wear patches, tar cold-patches, thin longitudinal cracks, and gutter puddles — NEVER sudden colour swaps or mossy dirt patches. Pavements hold one consistent stone/slab/brick material across each building's frontage and change cleanly at plot boundaries.
2. **Real junctions vs. colliding strips**: Streets meet at unified asphalt junction patches framed by curved kerb-return corner fillets. Pavements, kerbs, and gutters stop cleanly at the crossing street's kerb line; lane centre dashes and yellow lines halt at painted stop bars; real zebra crossings with tactile paving aprons and crossing signs anchor each approach.
3. **Living clusters & straight kerb discipline vs. robotic or crooked clutter**: Bollards stand in crisp straight kerb-parallel rows 0.50 m behind the kerb face flanking corners and crossings. Market stalls (`UR_Counter`), hawker carts (`CT_P_FoodCart`), noodle bars (`CT_P_NoodleBar`), fish-crate bays (`CT_P_FishCrates`), and civic kiosks (`TC_Kiosk`) cluster organically with stools, glowing caged lanterns, barrels, and crates — dense in night markets and under viaduct spans (`A2`/`A3`) — while doorways, zebra crossings, and walking aisles remain unobstructed.
4. **Fair multi-district lighting & contrast**: Main roads carry staggered street lamps every 28–30 m; narrow alleys drop highway poles in favour of catenary lantern strings and glowing vertical blade signs; under-bridge spans glow with warm soffit lights every 18 m. Per-district budgets ensure every neighbourhood (`CC`, `HG`, `HA`, etc.) receives its full share of surfaces, decals, props, and lighting.

This system unifies **surfaces**, **decals**, and **street props** into a single deterministic extension of `colony::citygen` (`StreetDress.h/.cpp`) that reuses PR 647's 13 road kinds/surfaces (`Roads.json`), keeps all 47 PR 647 street props (`StreetProps.json`), reuses the existing `UR_`/`CT_`/`TC_` Thalassa kits, combines **Poly Haven CC0** and **Quixel Megascans 4K** photo-scanned libraries, and mirrors `ref/terrain/terrain_textures.json` so Unreal shares one texture-array and instancing pipeline.

---

## 1. Surface Rules (`out/assets/street_textures.json`)

### 158 real photo-scanned layers across 16 `variantGroups`
- **105 verified CC0 Poly Haven scans** (`ref/polyhaven_index.json`) + **48 verified 4K Quixel Megascans urban surfaces** (`review/megascans_city.json`, `source: "megascans"`) + **4 CC0 ambientCG tactile/line scans** + **1 procedural paint-wear mask**.
- **Strict Carriageway Material Hygiene**: `asphalt_carriageway` (18 scans) and `asphalt_damaged` (15 scans) contain ONLY dark-grey/charcoal asphalt and cracked/patched tarmac scans — never green moss, brown mud, or dirt tracks. `gutter_drain_grate` keeps clean stone/concrete channels and Megascans manhole covers for civic/garden streets, while rusty iron grates live in `gutter_industrial_grate` (`FU`/`NA`).
- **Coherent Street Base + Soft ~18 m Blending**: Each street draws a seeded 8-scan coherent dark-asphalt sub-pool and crossfades softly across ~18 m patches using a wide 44% smoothstep mask (`blendWeight` 0.0 -> 0.5) so roads show subtle tonal wear without rectangular swaps, while guaranteeing `<= 25%` max single-variant share on long streets.
- **Plot-Frontage Pavements**: Each street side projects nearby plot boundaries and junction corners onto street chainage and assigns **one consistent stone/paver/slab scan per plot frontage**, changing cleanly at plot boundaries.
- **Unified Junctions & Approaches**: Every 4-way and T-junction emits one unified asphalt `junction` patch, 4 `kerb_return` corner fillets, clipped approach carriageways/pavements/kerbs, exact-centered `crossing` patches, and `tactile` paving aprons on both pavements.

---

## 2. Realistic Wear, Moisture & Marking Decals (`out/assets/street_decals.json`)

25 seeded decal rules run in their own RNG stream (`kStreetDressStreamDecals = 202`) with proportional per-street budgets and realistic physical scale (zero decals `> 3.0 m`):

- **49 verified Quixel Megascans decal assets** replace Pass 1's procedural grime/stain/crack masks:
  - Oil stains (`0.35–1.10 x 0.45–1.45 m`, Megascans `sdfplbi` + 6 variants)
  - Thin road & pavement cracks (`0.18–0.38 x 0.90–2.80 m`, Megascans `sfisjpg`, `seznlkg`, `sfelnxg`, `sf2moag`, `se4otkg`)
  - Cut rectangular asphalt patch repairs (`0.75–1.55 x 1.10–2.40 m`, Megascans `uduncigcw`)
  - Leaks, rainwater runoff, viaduct rust drips, mud splashes, paper grime & tropical leaf scatter (`0.35–1.35 x 0.45–2.10 m`, Megascans `tdlodebc`, `skkvdgfc`, `ydzmbgd`, `vlpgefev`, `pfbwcop2`, `sdeovii`, `pcjne2`, `slpmfhp`)
  - Worn road markings (`paint_wear_centre_dash`, `paint_wear_yellow_edge`, structural `paint_wear_zebra_bar` and `paint_wear_stop_bar` emitted cleanly at real crossings/junctions using Megascans `vh2neie`, `rj3qrcp2`, `rj3rnap2`, `sf3nq1d`, stopping cleanly before stop bars).
- **Soft monsoon puddles**: narrow gutter streams (`0.32–0.52 x 1.40–2.80 m`), organic pavement low-spot pools (`0.65–1.65 x 0.85–2.10 m`, roughness `0.05`), and subtle wheel-rut sheen (`0.40–0.75 x 1.10–2.30 m`).

---

## 3. Street Prop & Cluster Rules (`out/assets/street_props.json`)

138 total prop kinds: **all 47 PR 647 props kept verbatim**, **36 Thalassa kit pieces**, **18 Poly Haven 3D models**, and **37 Quixel Megascans 3D urban props** (barriers, bollards, guardrails, fences, barrels, pallets, crates, cable reels, commercial trash bags/dustbins, traffic cones, cast-iron manholes, concrete pipes, broadleaf palms) using their exact real physical dimensions (`size_m`). Domestic suburban wheelie bins (`UR_Bin`, `SR_Bin*`) are explicitly forbidden in both data and C++ code.

### Five-pass placement with fair proportional budgets & exact 2D OBB invariants
`dressTileStreets` runs five deterministic passes with isolated `colony::Rng` streams (`101`–`505`) and distributes tile budgets proportionally by each street's exact clipped in-tile length (`inTileLengthM`):

1. **Pass 1 — Surfaces** (stream 101): unified junctions + kerb returns, clipped soft-blended carriageways, plot-frontage pavements, kerbs, gutters, crossings & tactile aprons.
2. **Pass 2 — Decals** (stream 202): structural zebra/stop bars at real crossings, centre dashes stopping before stop bars, and per-street wear/puddle/organic decals (`<= 2.90 m`).
3. **Pass 3 — Calibrated Infrastructure** (stream 303):
   - Storm inlets strictly IN the gutter line every 36–40 m + terrain low points, clipped out of junctions.
   - Flush manholes (4 kit/PH/MS kinds) every 65 m on Boulevard/Street carriageways.
   - Road-kind lighting: staggered main lamps 28–30 m (`Boulevard`/`Street`), hanging catenary lanterns & wall lamps in `Lane` alleys, warm soffit lamps 18 m under bridges.
   - Crossing signs strictly 1 per real crossing approach; straight kerb-parallel bollard rows (3 bollards @ 1.65 m, 0.50 m behind kerb face) at corners/crossings; junction signals/signs on corners.
4. **Pass 4 — Organic Clusters** (stream 404, reserved 30% budget, runs BEFORE Pass 5): 12 cluster templates (`market_stall_cluster`, `noodle_bar_cluster`, `under_bridge_hawker_cluster`, `kiosk_plaza_cluster`, `harbour_fish_market_cluster`, `cafe_seating_cluster`, `plaza_palm_cluster`, `scooter_bike_row`, `quay_cargo_cluster`, `industrial_utility_bay`, `checkpoint_gate_cluster`, `roadworks_repair_cluster`) — dense 11 m stall rows in night-market and under-bridge zones, 24 m regular spacing elsewhere.
5. **Pass 5 — District-Matched Furniture & Wall/Overhead Props** (stream 505): seeded Fisher-Yates deck cycling per district so `CC` (planters, benches, kiosks, banners, shelters), `HG` (harbour/cement bollards, crates, fish boxes, tarped cargo, palms, heritage lamps), and `HA` (market/harbour cargo, barrels, pallets, guardrails, standpipes) showcase the full catalogue with every kerb-side prop aligned parallel to the kerb.

### Hard geometric guarantees (2D SAT OBB + doctest verified)
- **Zero carriageway intrusion**: 9-point rotated OBB test against every street segment in the tile.
- **Zero standing overlaps**: exact 2D SAT OBB-vs-OBB test against all placed props, citygen fixtures, and building plot footprints.
- **Clear doorways, paths, crossings, piers & ramps**: strict radial/segment clearance envelopes enforced for every standing prop.
- **Grounded on terrain & byte-identical JSON**: every prop snaps to `sampleStreetGroundZ` + kerb/gutter offset, and `streetDressToJson` excludes `elapsedMs` so repeated runs compare byte-for-byte identical.
