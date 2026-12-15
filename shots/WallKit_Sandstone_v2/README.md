# WallKit_Sandstone

Photoreal, game-ready modular dressed sandstone ashlar wall kit for **Rim3D** (Unreal Engine 5.8, tropical frontier colonial fort / mission masonry).

## Kit Parameters (`kit.json`)

| Parameter | Value | Notes |
|---|---|---|
| Course height (`course`) | `0.25 m` | 12 courses = `3.00 m` storey |
| Block length (`blockLength`) | `0.50 m` | Running bond shifts `0.25 m` per course |
| Wall thickness (`wallThickness`) | `0.25 m` | Full-through double-faced blocks |
| Mortar joint width (`joint`) | `0.012 m` | `12 mm` horizontal and vertical joints |
| Mortar recess (`fillRecess`) | `0.012 m` | `Fill` core thickness `0.226 m` (`12 mm` recess from each `±0.125 m` face) |

---

## Pieces (`WallKit_Sandstone.glb`)

All 11 pieces are exported as separate mesh objects in `WallKit_Sandstone.glb` (glTF 2.0, Y-up, metres, scale `(1, 1, 1)`, rotation `(0, 0, 0)`, each piece's local origin at the center of its nominal box, watertight manifold pure triangles, consistent outward normals, non-overlapping `UV0`, textures embedded).

| Name | Material | Nominal (X × Y × Z m) | Actual Bounds (X × Y × Z m) | Tris (Max) | Character / Weathering |
|---|---|---:|---:|---:|---|
| `Block_A` | `WallKit_Sandstone` | `0.50 × 0.25 × 0.25` | `0.4889 × 0.2539 × 0.2383` | `7,220` (`8,000`) | Warm cream / pale honey-buff ashlar, `+2.2°` horizontal bedding laminations, crumbly eroded arrises, subtle weathered drafted margins, hairline crack |
| `Block_B` | `WallKit_Sandstone` | `0.50 × 0.25 × 0.25` | `0.4902 × 0.2534 × 0.2398` | `7,220` (`8,000`) | Pale sun-bleached cream-sand, `-1.8°` horizontal bedding; `-Y` rain-beaten upper-edge porous honeycomb weathering, `+Y` top-course/under-ledge rain streaks & algae |
| `Block_C` | `WallKit_Sandstone` | `0.50 × 0.25 × 0.25` | `0.4899 × 0.2538 × 0.2394` | `7,220` (`8,000`) | Rich golden-ochre sandstone with pronounced iron-oxide horizontal colour banding on both faces, crumbly arrises, subtle crustose lichen |
| `Block_D` | `WallKit_Sandstone` | `0.50 × 0.25 × 0.25` | `0.4901 × 0.2524 × 0.2390` | `7,220` (`8,000`) | Pale dusty pink / rose-cream iron-tinted sandstone, `-2.8°` horizontal laminations, crumbly arrises, hairline fracture (`+Y` rain-streaked upper course) |
| `Block_E` | `WallKit_Sandstone` | `0.50 × 0.25 × 0.25` | `0.4900 × 0.2536 × 0.2400` | `7,220` (`8,000`) | Weathered golden-ochre; `-Y` bold vertical rain streaks, under-ledge algae & subtle upper-edge honeycomb, `+Y` heavy ground-course capillary dampness & green algae |
| `Block_F` | `WallKit_Sandstone` | `0.50 × 0.25 × 0.25` | `0.4903 × 0.2539 × 0.2396` | `7,220` (`8,000`) | Warm buff-rose ground-course sandstone; `-Y` heavy dark damp capillary band, splash-back & lush green algae, `+Y` rising-damp transition for Course 1 (30–40 cm) |
| `Half_A` | `WallKit_Sandstone` | `0.25 × 0.25 × 0.25` | `0.2402 × 0.2523 × 0.2395` | `4,484` (`5,000`) | Clean warm cream-buff closer/quoin on both faces, horizontal laminations, crumbly eroded arrises |
| `Half_B` | `WallKit_Sandstone` | `0.25 × 0.25 × 0.25` | `0.2392 × 0.2524 × 0.2383` | `4,484` (`5,000`) | Pale pink / golden-ochre iron-banded closer/quoin (`+Y` rain-streaked/under-ledge, `+X` subtle edge honeycomb) |
| `Half_C` | `WallKit_Sandstone` | `0.25 × 0.25 × 0.25` | `0.2393 × 0.2529 × 0.2389` | `4,484` (`5,000`) | Damp weathered buff-ochre base closer/quoin (`-Y` heavy Course 0 damp & green algae, `+Y` Course 1 rising damp) |
| `Lintel_A` | `WallKit_Sandstone` | `1.00 × 0.25 × 0.25` | `0.9908 × 0.2544 × 0.2419` | `9,216` (`10,000`) | Massive warm cream-to-ochre horizontally laminated lintel, top rain streaks, damp mossy `-Z` soffit, mid-span hairline tension crack with small soffit notch |
| `Fill` | `WallKit_Sandstone_Fill` | `1.00 × 0.226 × 1.00` | `1.0000 × 0.2260 × 1.0000` | `12` (`12`) | Recessed pale sandy lime mortar core, world-space UVs in metres (`1.0 m = 1.0 UV`) |

---

## Textures & Materials

Two materials shared across the entire kit, all 100% procedurally generated (zero downloaded assets) and embedded inside `WallKit_Sandstone.glb` (with ORM channels properly packed onto a single texture per material for both `occlusionTexture` and `metallicRoughnessTexture`):

1. **`WallKit_Sandstone` (4096 × 4096 UV Atlas — 60 non-overlapping islands, 91.0% packing utilization, `2000–2021 px/m` on all 40 vertical faces and `712–904 px/m` on horizontal bed faces):**
   - `WallKit_Sandstone_BaseColor.png` — sRGB albedo (no baked lighting/shadows)
   - `WallKit_Sandstone_Normal.png` — OpenGL (`+Y` up) tangent-space normal map
   - `WallKit_Sandstone_ORM.png` — Linear packed (`R` = Ambient Occlusion, `G` = Roughness, `B` = Metallic `0.0`)
2. **`WallKit_Sandstone_Fill` (2048 × 2048 seamlessly tiling every `1.0 m × 1.0 m`):**
   - `WallKit_Sandstone_Fill_BaseColor.png` — sRGB pale sandy lime mortar with multi-tone sand aggregate, white unslaked lime flecks, and micro-moss mottling
   - `WallKit_Sandstone_Fill_Normal.png` — OpenGL (`+Y` up) seamless tangent-space normal map (sand grains, jointer striations, crumbled pits)
   - `WallKit_Sandstone_Fill_ORM.png` — Linear packed (`R` = AO, `G` = Roughness, `B` = Metallic `0.0`)

---

## How the Detail Was Made (Reproducible Pipeline)

All source build scripts are preserved in this folder so the entire kit can be regenerated deterministically from scratch:

1. **`stone_geology.py`** — Shared 3D analytical + procedural geology library (vectorized deterministic 3D quintic value noise, fBm, and Worley cellular fields):
   - True 3D curved cross-bedding sedimentary planes passing continuously around 90° corners from `-Y`/`+Y` faces onto `±X` ends and `±Z` beds.
   - Irregular hand-boasted `3 cm` drafted chisel borders (varying mason angle between vertical/horizontal edges, hand jitter, uneven weathered erosion) framing a slightly proud hand-pecked central panel.
   - True 3D edge wear, mechanical conchoidal arris chips, bed-aligned honeycomb/alveolar weathering cavities, multi-tiered jagged contour-scaling exfoliation flakes, and razor-thin hairline fractures (including `Lintel_A`'s mid-span tension crack).
2. **`build_meshes.py`** (`blender -b --factory-startup -P build_meshes.py`) — Generates watertight, edge-biased 6-face subdivided meshes projected onto an exact $C^1$ fold-over-free rounded box (`q + r * normalize(p - q)`) and displaced by the 3D geological/sculpting fields so every bevel, undulation (`2–4 mm`), chip, honeycomb cavity, contour-scaling step, and sag crack exists in real silhouette geometry. Assigns the exact distortion-free `>2000 px/m` UV0 atlas and verifies zero n-gons, manifold topology, and outward volume.
3. **`build_textures.py`** (`python build_textures.py`) — 8-core procedural PBR synthesizer evaluating the exact same 3D geology at `0.5 mm/px` resolution across all 60 UV islands:
   - Computes exact analytical high-to-low residual OpenGL tangent normals (subtracting low-frequency displacement already in the 3D mesh and smoothly tapering at shared $C^1$ bevel seams so there are zero cage artifacts or UV edge seams) layered with sub-millimetre quartz sand grain, chisel flute, and bedding micro-relief.
   - Computes multi-scale horizon/cavity ambient occlusion (`2.5 mm`, `8.5 mm`, `22 mm` physical radii) and physically motivated roughness (rubbed worn arrises, dry granular sandstone, powdery spall interiors, glossy capillary dampness, matte velvety algae/biofilm).
   - Dilates all 60 UV islands into gutters via Euclidean distance transform for spotless mipmapping.
   - Synthesizes the `2048 × 2048` mathematically seamless `1.0 m` lime mortar maps.
4. **`export_glb.py`** (`blender -b --factory-startup -P export_glb.py`) — Attaches the two ORM-packed PBR materials (wiring `R` to `glTF Material Output.Occlusion`, `G` to `Roughness`, `B` to `Metallic`), arranges all 11 pieces side by side with clean transforms, verifies GLB node names, budgets, and ORM texture sharing, and writes `WallKit_Sandstone.glb` and `kit.json`.
5. **`render_previews.py`** & **`make_contact_sheet.py`** — Re-imports `WallKit_Sandstone.glb` unmodified into a fresh Blender 5.3 scene (Cycles OptiX, AgX, neutral grey studio ground, warm low sun + sky), builds the full modular masonry demo assembly (4 m + 3 m interlocking L-corner, interlocking T-join, 0.75 m window spanned by `Lintel_A`, toothed free end, separate lone 1 m double-toothed wall, recessed `Fill` mortar core) and the 1.80 m human scale lineup, renders all six `1600 × 1200` previews, and composes `contact_sheet.jpg` (`2400 × 1200`, JPEG quality 85).

### Self-Critique Improvement Passes Performed
- **Pass 1 -> Pass 2**: Fixed a ground-plane import capture bug so all renders cast crisp shadows onto the neutral studio ground; widened `preview_pieces.png` framing to include the 1.8 m human silhouette and `Fill`; replaced regular chisel sine patterns with irregular weathered mason passes; warmed taupe/grey blocks into a cohesive tropical quarry palette; thinned hairline cracks; boosted damp-base tropical green algae/moss.
- **Pass 2 -> Pass 3**: Corrected Blender Sky sun azimuth so warm low raking sunlight directly grazes the `-Y` wall faces unobstructed by the T-join; increased close-up quartz sand grain, pecked center, and drafted chisel micro-normal relief for crisp 0.5 m readability; sealed the interlocking corner mortar core; tuned AgX exposure (`-1.35` to `-1.75` EV) and mid-grey studio ground to preserve full sandstone colour depth and shadow contrast.

## Improvement pass

Based on owner review of the contact sheet, a targeted two-iteration improvement pass was performed on `stone_geology.py`, `build_textures.py`, and `render_previews.py` while keeping all piece names, nominal dimensions, origins, axes, material names, triangle budgets, file names, toothed ends, interlocking corner, and mortar (`Fill` / `WallKit_Sandstone_Fill`) unchanged:

1. **Eliminated all repeated stamped features**: Removed every centered alveolar dimple/pit cluster (`alveolar_zones` on `Block_B`, `Block_E`, `Lintel_A`) and every closed oval contour-scaling outline (`flake_zones` on `Block_D`, `Block_F`). Replaced them with rare, randomly scattered, per-face uniquely seeded micro-pits, shell flecks, and small iron-oxide spots so no stamped motif repeats across blocks or faces.
2. **Horizontal sedimentary bedding & iron-oxide colour banding**: Re-oriented the 3D stratigraphy predominantly horizontally (`-3.2°` to `+3.4°` gentle dip wrapping continuously around corners and ends) with organic, varied-thickness darker and lighter laminations (tuned in a second polish pass so close-up relief reads as natural sand-grained strata rather than uniform combed grooves) and richer per-block iron-oxide colour banding across cream, honey-buff, golden ochre, and pale dusty pink.
3. **Crumbly eroded arrises & rain-beaten honeycomb weathering**: Added continuous multi-scale granular arris crumbling strongest along rain-beaten upper edges and corners, and replaced centered pit clusters with edge-hugging, bed-following porous honeycomb weathering (smoothly recessed in the 3D mesh and detailed at 0.5 mm/px in the normal/AO maps to avoid low-poly faceting).
4. **Physically grounded dampness, algae, and top-course rain streaks**: Split weathering into per-face `(front -Y, back +Y)` profiles and matched demo-assembly course placement so the bottom 30–40 cm shows a continuous darker damp capillary band and green algae near the ground, blocks directly beneath the window sill and the lintel soffit show under-ledge dampness and green algae, and the upper courses show dark vertical rain streaks cascading below the top course—with zero stray ground algae or rain streaks on dry mid-wall courses.

---

## Previews

- `preview_pieces.png` — All 11 pieces laid out in a row beside a 1.80 m grey human silhouette.
- `preview_wall.png` — Front view of the 3.0 m tall modular masonry demo assembly and lone 1.0 m double-toothed wall.
- `preview_wall_34.png` — Three-quarter elevated view of the L-wall, T-join, window + lintel, toothed ends, and lone 1.0 m wall.
- `preview_close.png` — 0.6 m wide macro close-up under 14° grazing raking sunlight.
- `preview_end.png` — Close-up of the interlocking L-corner and stepped toothed free end.
- `preview_detail.png` — Close-up of `Lintel_A` spanning the window opening, toothed free end, and damp mossy lower courses.
- `contact_sheet.jpg` — 2 × 3 grid combining all six previews (`2400 × 1200`, quality 85).

## Notes / Anything Not Finished

- Everything requested by `BRIEF.md` is complete and verified.
- Note on `Fill` thickness: per the shared masonry specification ("recessed so the joints read as real recessed mortar joints about 10–15 mm deep" and "pale lime mortar, slightly recessed"), `Fill` is built at `1.00 × 0.226 × 1.00 m` (`fillRecess = 0.012 m`, i.e., `12 mm` recess from each `±0.125 m` wall face) and reported consistently in `kit.json`.
