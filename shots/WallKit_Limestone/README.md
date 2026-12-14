# WallKit_Limestone — Sawn Limestone Ashlar Modular Wall Kit

Photoreal, game-ready modular sawn limestone ashlar wall kit for **Rim3D** (Unreal Engine 5.8, Nanite-friendly), styled after weathered colonial tropical stone masonry (pale cream to warm dove-grey bioclastic limestone with marine fossil fragments, occasional stylolite compression seams, open karst vugs, subtle saw-cut striations, humid-climate gypsum crust, dissolution weathering, and recessed off-white colonial lime mortar).

## Kit Parameters (`kit.json`)

- **Course height (`course`)**: `0.25 m` (12 courses = `3.00 m` storey)
- **Block length (`blockLength`)**: `0.50 m`
- **Wall thickness**: `0.25 m`
- **Mortar joint (`joint`)**: `0.009 m` (`9 mm`, fine ashlar joint)
- **Mortar recess (`fillRecess`)**: `0.012 m` (`12 mm` recess from each wall face to `Fill`)
- **Axes**: `X` = along wall (length), `Y` = through wall (thickness), `Z` = up; every piece origin at the centre of its nominal box, transforms applied, both `-Y` and `+Y` faces (and all end/bed faces) uniquely sculpted and textured.

## Pieces (`WallKit_Limestone.glb`)

| Piece | Nominal (X × Y × Z m) | Actual Bounds (X × Y × Z m) | Triangles | Budget | Material |
|---|---:|---:|---:|---:|---|
| `Block_A` | 0.50 × 0.25 × 0.25 | 0.4893 × 0.2484 × 0.2392 | 7,220 | 8,000 | `WallKit_Limestone` |
| `Block_B` | 0.50 × 0.25 × 0.25 | 0.4889 × 0.2478 × 0.2396 | 7,220 | 8,000 | `WallKit_Limestone` |
| `Block_C` | 0.50 × 0.25 × 0.25 | 0.4890 × 0.2480 × 0.2391 | 7,220 | 8,000 | `WallKit_Limestone` |
| `Block_D` | 0.50 × 0.25 × 0.25 | 0.4883 × 0.2473 × 0.2385 | 7,220 | 8,000 | `WallKit_Limestone` |
| `Block_E` | 0.50 × 0.25 × 0.25 | 0.4889 × 0.2481 × 0.2388 | 7,220 | 8,000 | `WallKit_Limestone` |
| `Block_F` | 0.50 × 0.25 × 0.25 | 0.4891 × 0.2480 × 0.2392 | 7,220 | 8,000 | `WallKit_Limestone` |
| `Half_A` | 0.25 × 0.25 × 0.25 | 0.2393 × 0.2481 × 0.2393 | 4,800 | 5,000 | `WallKit_Limestone` |
| `Half_B` | 0.25 × 0.25 × 0.25 | 0.2386 × 0.2477 × 0.2386 | 4,800 | 5,000 | `WallKit_Limestone` |
| `Half_C` | 0.25 × 0.25 × 0.25 | 0.2388 × 0.2477 × 0.2386 | 4,800 | 5,000 | `WallKit_Limestone` |
| `Lintel_A` | 1.00 × 0.25 × 0.25 | 0.9892 × 0.2480 × 0.2394 | 9,648 | 10,000 | `WallKit_Limestone` |
| `Fill` | 1.00 × 0.20 × 1.00 | 1.0000 × 0.2260 × 1.0000 | 12 | 12 | `WallKit_Limestone_Fill` |

All stone pieces are 100% triangulated, watertight, zero n-gons, verified outward normals, clean non-overlapping UV0, with **2,054–2,079 px/m** isotropic texel density across all exposed front, back, and end faces (`-Y`, `+Y`, `-X`, `+X`). Because every piece has distinct `-Y` and `+Y` faces, rotating blocks 180° around Z yields 12 unique full-block faces and 6 unique half-block faces with no visible repetition.

## Materials & Textures (Embedded in GLB + saved under `textures/`)

Two core glTF 2.0 PBR materials (6 embedded PNG maps total):

1. **`WallKit_Limestone`** (`4096 × 4096` shared atlas for all 10 stone pieces; ≥2,050 px/m on all exposed faces):
   - `textures/WallKit_Limestone_BaseColor.png` — 8-bit sRGB pure reflectance albedo (no baked shadows/lighting).
   - `textures/WallKit_Limestone_Normal.png` — 8-bit OpenGL (`+Y`) tangent-space normal map (Reoriented Normal Map blend of Cycles high-poly bake + 4K geological micro-relief).
   - `textures/WallKit_Limestone_ORM.png` — 8-bit linear packed map (`R` = Ambient Occlusion combining Cycles HP crevice AO + micro-cavity AO, `G` = physical Roughness `0.35–0.97`, `B` = Metallic `0`).
2. **`WallKit_Limestone_Fill`** (`2048 × 2048` seamless 1.0 m × 1.0 m world-space tiling colonial lime mortar):
   - `textures/WallKit_Limestone_Fill_BaseColor.png` — sRGB off-white lime mortar with multi-size quartz/calcite/iron sand aggregate, crumbly voids, and damp algae flecks.
   - `textures/WallKit_Limestone_Fill_Normal.png` — OpenGL (`+Y`) periodic normal map with sand grains, jointer tooling striations, and porous crumbling pockets.
   - `textures/WallKit_Limestone_Fill_ORM.png` — linear packed `R` = AO, `G` = Roughness, `B` = Metallic (`0`).

## How the Geometry & Detail Were Built

1. **Dual High-Poly / Low-Poly Sculpting (`build_meshes.py`)**:
   - Every stone piece is generated both as a clean edge-clustered Low-Poly mesh (within triangle budget, dense loops along arrises for smooth silhouette rounding) and a ~77k–154k triangle High-Poly sculpt.
   - Real modelled geometry (>2–3 mm) includes spatially varying weathered/sugary rounded arrises, subtle sawn-face undulation, stepped conchoidal corner/edge spalls (depth-clamped so recessed `Fill` mortar never pokes through), horizontally elongated karst dissolution vugs, stylolite grooves (`Block_B`, `Block_F`, `Lintel_A`), and a tapered vertical flexural sag crack rising from the soffit of `Lintel_A`.
   - Custom rectilinear 6-face atlas UV packing achieves isotropic 1:1 texels with positive tangent winding (`+V = +Z` on all vertical faces) and ≥2,050 px/m on every exposed face.
2. **Cycles High-Poly to Low-Poly Baking (`bake_maps.py`)**:
   - Single-pass 4K Cycles OPTIX baking extracts tangent-space HP→LP normals, local 5.5 cm crevice AO, exact per-piece local 3D coordinates, and local 3D normals.
3. **3D-Continuous Procedural Limestone & Weathering Synthesis (`generate_textures.py`)**:
   - Evaluates continuous 3D sedimentary bedding, fine micritic/oolitic grain, subtle warm iron-oxide mottling, delicate frame-saw cut striations, vector-drawn bioclastic marine fossils (curved bivalve/brachiopod shell sections, segmented crinoid stems, ossicle rings, dissolved shell casts, shell hash), continuous jagged stylolite seams, micro-dissolution pitting, black gypsum crust & soot drip streaks in sheltered zones, rain-washed bleached channels, chalky white salt efflorescence, stippled muted ochre-grey crustose lichen rosettes, and damp olive-green algae along lower joint lips.
   - Micro-height relief is converted to OpenGL tangent normals and RNM-blended onto the Cycles HP normal map.
4. **Clean glTF 2.0 Export & Re-Imported Cycles Verification (`export_glb.py`, `render_previews.py`, `make_contact_sheet.py`)**:
   - Exports `WallKit_Limestone.glb` at Blender default glTF settings (`Y`-up, embedded textures) and writes `kit.json`.
   - Re-imports `WallKit_Limestone.glb` into a fresh Blender scene to build the demo assembly (4 m + 3 m interlocking L-wall, bonded T-join, 0.75 m window opening spanned by `Lintel_A`, toothed free ends, and separate lone 1 m wall toothed at both ends) and renders all 6 previews at `1600 × 1200` (Cycles, AgX, warm low tropical sun + sky, neutral grey ground) plus `contact_sheet.jpg` (`2400 × 1200`, 2×3 grid, JPEG quality 85).

## Self-Critique & Improvement Passes

After inspecting all 6 first-pass renders critically, two targeted refinement passes were executed:
- **Pass 2**: Fixed discontinuous `np.sign` jumps in stylolite seams using continuous sharpened multi-frequency noise and restricted stylolites to `Block_B`, `Block_F`, and `Lintel_A`; replaced oversaturated orange lichen blobs with realistic stippled, muted ochre-grey crustose rosettes on select faces only; replaced FBM worm-like mortar cracks with multi-size coarse sand aggregate and porous crumbling air voids; fixed backlit sun azimuths and AgX exposure; widened `preview_pieces.png` and `preview_wall_34.png` framing so the 1.8 m scale figure, `Fill`, and lone 1 m wall sit completely uncropped; aligned perpendicular corner/T-join end blocks plumb-flush.
- **Pass 3**: Slightly reduced fine-grain/saw-cut micro-normal amplitude (~35%) so the faces read cleanly as smooth sawn micritic limestone ashlar while allowing embedded bivalve shell & crinoid fossil cross-sections to stand out clearly in `preview_close.png`; widened quarry tone variation between pale cream and cool warm-grey blocks and deepened gypsum/algae contrast under direct sunlight.

## Deliverables & Rebuild Commands

All build scripts are kept in this folder to reproduce the entire kit from scratch:

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P build_meshes.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P bake_maps.py
python -u generate_textures.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P export_glb.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py
python make_contact_sheet.py
```

### Status / Notes
- Everything specified in `BRIEF.md` is complete and verified from the re-imported GLB. Intermediate build caches (`work_kit.blend`, `piece_meta.json`, `baked/*.npy`, `textures/*.png`) remain in the folder alongside the build scripts so the kit can be iterated or rebuilt quickly.
