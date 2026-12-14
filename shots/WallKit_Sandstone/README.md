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
| `Block_A` | `WallKit_Sandstone` | `0.50 × 0.25 × 0.25` | `0.4896 × 0.2546 × 0.2384` | `7,220` (`8,000`) | Classic warm honey-buff ashlar, `+7.5°` cross-bedding, crisp 3 cm drafted margins, pecked center, corner chips, fine hairline crack |
| `Block_B` | `WallKit_Sandstone` | `0.50 × 0.25 × 0.25` | `0.4907 × 0.2540 × 0.2397` | `7,220` (`8,000`) | Pale sun-bleached buff, `-4°` cross-bedding, bed-aligned honeycomb/alveolar cavities on `-Y` (subtle corner pits on `+Y`), mineral bloom |
| `Block_C` | `WallKit_Sandstone` | `0.50 × 0.25 × 0.25` | `0.4903 × 0.2542 × 0.2391` | `7,220` (`8,000`) | Warm ochre-rose sandstone, steeper `+13°` sharp iron-oxide cross-bedding bands, edge spalls, crustose lichen |
| `Block_D` | `WallKit_Sandstone` | `0.50 × 0.25 × 0.25` | `0.4903 × 0.2529 × 0.2390` | `7,220` (`8,000`) | Warm weathered taupe-buff, `-9.5°` bedding, organic multi-tiered contour-scaling exfoliation flake on `-Y` only (clean back `+Y`), hairline fracture |
| `Block_E` | `WallKit_Sandstone` | `0.50 × 0.25 × 0.25` | `0.4905 × 0.2542 × 0.2396` | `7,220` (`8,000`) | Weathered golden-amber, pronounced vertical black biofilm drips, minor alveolar pits on `-Y`, damp darkened base with olive-green algae |
| `Block_F` | `WallKit_Sandstone` | `0.50 × 0.25 × 0.25` | `0.4908 × 0.2540 × 0.2395` | `7,220` (`8,000`) | Dusty rose-taupe lower-course sandstone, heavy edge wear, secondary spall on `+Y`, strong capillary damp band and lush tropical algae/moss |
| `Half_A` | `WallKit_Sandstone` | `0.25 × 0.25 × 0.25` | `0.2407 × 0.2526 × 0.2391` | `4,484` (`5,000`) | Warm honey-buff closer/quoin, 3 cm drafted margins on all 4 vertical faces, lightly chipped arrises |
| `Half_B` | `WallKit_Sandstone` | `0.25 × 0.25 × 0.25` | `0.2404 × 0.2529 × 0.2383` | `4,484` (`5,000`) | Iron-banded ochre-pink closer/quoin, alveolar weathering pits on `+X` end face |
| `Half_C` | `WallKit_Sandstone` | `0.25 × 0.25 × 0.25` | `0.2396 × 0.2527 × 0.2389` | `4,484` (`5,000`) | Damp weathered taupe-buff base closer/quoin with biofilm streaks and green tropical algae |
| `Lintel_A` | `WallKit_Sandstone` | `1.00 × 0.25 × 0.25` | `0.9913 × 0.2547 × 0.2417` | `9,216` (`10,000`) | Massive warm golden-buff lintel (`3.4 cm` drafted margins incl. `-Z` soffit), mid-span structural tension/sag crack with soffit spall notch |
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
- **Pass 1 -> Pass 2**: Fixed a ground-plane import capture bug so all renders cast crisp shadows onto the neutral studio ground; widened `preview_pieces.png` framing to include the 1.8 m human silhouette and `Fill`; eliminated visual stamp repetition by restricting dramatic contour-scaling/honeycomb erosion to single faces (`Block_D -Y`, `Block_B -Y`, `Block_F +Y`) with organic bedding-aligned shapes; replaced regular chisel sine patterns with irregular weathered mason passes; sharpened cross-bedding laminae; warmed taupe/grey blocks into a cohesive tropical quarry palette; thinned hairline cracks; boosted damp-base tropical green algae/moss.
- **Pass 2 -> Pass 3**: Corrected Blender Sky sun azimuth so warm low raking sunlight directly grazes the `-Y` wall faces unobstructed by the T-join; increased close-up quartz sand grain, pecked center, and drafted chisel micro-normal relief for crisp 0.5 m readability; sealed the interlocking corner mortar core; tuned AgX exposure (`-1.35` to `-1.75` EV) and mid-grey studio ground to preserve full sandstone colour depth and shadow contrast.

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
