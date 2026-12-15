# WallKit_Granite — Rock-Faced Granite Ashlar Modular Wall Kit

Photoreal modular masonry wall kit for **Rim3D** (Unreal Engine 5.8, Nanite-ready): heavy quarry-built **rock-faced (pitch-faced) granite ashlar** blocks weathered by a hot, humid tropical frontier climate. Every block features a hand-chiselled **drafted margin** (~2.3–2.6 cm wide at `Y = ±0.115 m`) framing a bold, angular **cleavage-faceted pitched rock boss** protruding **3.0–4.0 cm** on both `-Y` and `+Y` faces, coarse interlocking crystalline granite grain (feldspar, smoky quartz, black biotite), and physically motivated tropical weathering.

## Kit Metrics (`kit.json`)

| Parameter | Value | Notes |
|---|---|---|
| Kit Name | `WallKit_Granite` | Single GLB with 11 named mesh objects |
| Course Height (`course`) | `0.25 m` | 12 courses per `3.00 m` storey |
| Block Length (`blockLength`) | `0.50 m` | Running bond offset `0.25 m` |
| Wall Thickness (`wallThickness`) | `0.25 m` | Drafted margins at `±0.115 m` (`0.230 m`); rock bosses project `3.0–4.0 cm` proud |
| Joint Width (`joint`) | `0.012 m` | Actual X and Z are nominal minus `12 mm` |
| Fill Recess (`fillRecess`) | `0.015 m` | `Fill` (`0.20 m` thick, `±0.100 m`) sits `15 mm` recessed behind drafted margins |

## Piece Inventory

All pieces are watertight, manifold, all-triangle meshes with consistent outward normals, applied transforms (`scale = 1`, `rotation = 0`), and origins centred on their nominal boxes (`X` along wall, `Y` through wall thickness, `Z` up).

| Name | Nominal `[X, Y, Z]` (m) | Actual `[X, Y, Z]` (m) | Tris | Budget | Visual Character & Features |
|---|---|---|---:|---:|---|
| `Block_A` | `0.50 × 0.25 × 0.25` | `0.4865 × 0.3023 × 0.2369` | 11,264 | 12,000 | Pale silver-grey granite, bold pitched cleavage facets, grey-green & subtle orange crustose lichen rosettes (front) |
| `Block_B` | `0.50 × 0.25 × 0.25` | `0.4869 × 0.2962 × 0.2371` | 11,264 | 12,000 | Warm dusty pink-grey orthoclase granite, **feather-and-wedge drill half-holes** along top edges with fine rust trickles |
| `Block_C` | `0.50 × 0.25 × 0.25` | `0.4868 × 0.2985 × 0.2370` | 11,264 | 12,000 | Dark biotite-rich grey granite, rain streaks, damp foot & shaded joint moss |
| `Block_D` | `0.50 × 0.25 × 0.25` | `0.4866 × 0.2918 × 0.2371` | 11,264 | 12,000 | Darker weathered damp granite, subtle hairline weathering fissure, vertical rain streaks & heavy lower-joint moss |
| `Block_E` | `0.50 × 0.25 × 0.25` | `0.4867 × 0.3100 × 0.2371` | 11,264 | 12,000 | High-contrast salt-and-pepper granite, **feather-and-wedge drill half-holes** along bottom edges, orange & grey-green lichen rosettes (front) |
| `Block_F` | `0.50 × 0.25 × 0.25` | `0.4866 × 0.3066 × 0.2370` | 11,264 | 12,000 | Deeply pitched rosy-grey granite, darker damp lower band, rain streaks & mossy shaded joints |
| `Half_A` | `0.25 × 0.25 × 0.25` | `0.2365 × 0.2918 × 0.2369` | 4,480 | 5,000 | Cool grey closer/quoin block with single top drill half-hole and a **single rare sinuous pinching-out quartz veinlet** (front face only) |
| `Half_B` | `0.25 × 0.25 × 0.25` | `0.2364 × 0.2998 × 0.2372` | 4,480 | 5,000 | Warm muted pink-grey closer with grey-green & orange crustose lichen rosettes (front) |
| `Half_C` | `0.25 × 0.25 × 0.25` | `0.2365 × 0.2917 × 0.2372` | 4,480 | 5,000 | Dark biotite damp closer with heavy moss along bed margins |
| `Lintel_A` | `1.00 × 0.25 × 0.25` | `0.9867 × 0.3008 × 0.2371` | 9,712 | 10,000 | Heavy 1 m window lintel with wider dressed bearing ends, top drill half-holes, grey-green/orange lichen rosettes, and a **modelled mid-span structural sag crack** |
| `Fill` | `1.00 × 0.20 × 1.00` | `1.0000 × 0.2000 × 1.0000` | 12 | 12 | Recessed mortar core box with exact world-space metre UVs (`1.0 m` seamless tile) |

**Total geometry**: 90,748 triangles across all 11 kit pieces (`WallKit_Granite.glb`, 103.4 MB with all 6 embedded PNG textures).

## Materials & Textures

Exactly **two materials** are shared across the entire kit, both embedded in `WallKit_Granite.glb` (with single shared ORM textures bound to both `metallicRoughnessTexture` and `occlusionTexture`) and saved alongside in `textures/`:

| Material | Texture File | Resolution | Color Space | Details |
|---|---|---:|---|---|
| `WallKit_Granite` | `textures/WallKit_Granite_BaseColor.png` | 4096 × 4096 | sRGB | Pure albedo (no baked lighting/shadows), 60 non-overlapping rectangular UV islands with 6 px gutter bleed |
| `WallKit_Granite` | `textures/WallKit_Granite_Normal.png` | 4096 × 4096 | Linear (OpenGL `+Y`) | Crystal cleavage facets, grain boundaries, micro-spall grit, hand-chisel drove marks, drill percussion rings, cracks |
| `WallKit_Granite` | `textures/WallKit_Granite_ORM.png` | 4096 × 4096 | Linear | `R` = Cycles raytraced geometric AO × micro-cavity AO; `G` = physical Roughness (`0.34–0.96`); `B` = Metallic (`0.0`) |
| `WallKit_Granite_Fill` | `textures/WallKit_Granite_Fill_BaseColor.png` | 2048 × 2048 | sRGB | 100% seamless `1.0 × 1.0 m` tile; aged cement-lime mortar, coarse river sand, cooler repointed patches, mossy damp mottling |
| `WallKit_Granite_Fill` | `textures/WallKit_Granite_Fill_Normal.png` | 2048 × 2048 | Linear (OpenGL `+Y`) | Seamless coarse sand grains, trowel drag marks, crumbling erosion pockets, hairline shrinkage cracks |
| `WallKit_Granite_Fill` | `textures/WallKit_Granite_Fill_ORM.png` | 2048 × 2048 | Linear | `R` = pit/crack AO; `G` = sandy matte roughness with subtle quartz-sand specular variation; `B` = Metallic (`0.0`) |

**Texel density on `WallKit_Granite` (4096 × 4096 atlas)**:
- All main wall faces (`-Y` and `+Y`): **2,050–2,101 px/m** (meets and exceeds the `2000 px/m` requirement)
- All exposed corner / free-end faces (`-X` and `+X`): **~2,035 px/m**
- Top / bottom bed faces (`+Z` and `-Z`): **~930–1,020 px/m**

## How the Detail Was Made

1. **Parametric Rock-Faced Geometry (`granite_geo.py`)**:
   - Each granite piece is generated from an edge-concentrated manifold 3D boundary grid so vertex resolution is extra-dense across the drafted margin step and outer arrises.
   - Both `-Y` and `+Y` faces are independently sculpted using intersecting tilted cleavage planes (`smooth-min` with crisp `k = 0.0014` ridges), shallow stepped quarry flake breakouts, scalloped pitch-chisel shoulder notches, organic arris bevels and corner chips, carved semicircular **feather-and-wedge drill half-holes**, and a real modelled mid-span sag crack on `Lintel_A`.
   - Exposed `±X` end faces and `±Z` bed faces are quarry-split strictly inward of the joint bounds (`<= nominal - 12 mm`) so adjacent blocks and interlocking corners never clip.
   - Separable 1D arc-length blended UV mapping allocates extra texel space across steep pitched shoulders while maintaining exact 1-to-1 pixel-to-3D-mesh registration.
2. **3D-Space Procedural PBR Synthesis & AO Baking (`granite_tex.py`, `build_kit.py`)**:
   - Every texel in the 4096 × 4096 atlas is evaluated directly at its exact interpolated 3D surface point `(x, y, z)` on the displaced mesh — guaranteeing zero UV seams.
   - Three interlocking 3D Worley/Voronoi crystal scales (`4.6 mm`, `2.2 mm`, `1.0 mm`) classify each grain into feldspar, smoky quartz, or dark biotite/hornblende with per-grain albedo, physical roughness, and **per-crystal random cleavage normal tilt** so fractured crystals catch subtle micro-glints in raking sunlight.
   - Drafted margins receive organic hand-chiselled drove lines and lighter bruised-granite powder contrast; tropical weathering layers add gravity-aligned black rain streaks/biofilm, deep olive joint moss, damp lower margins, subtle efflorescence, iron staining, and irregular crusty crustose lichen colonies.
   - Real Cycles OPTIX raytraced geometric Ambient Occlusion is baked onto the atlas and combined with analytical micro-cavity crystal AO in `ORM.R`.
3. **Preview Verification from Re-Imported GLB (`render_previews.py`)**:
   - All previews (`preview_pieces.png`, `preview_wall.png`, `preview_wall_34.png`, `preview_close.png`, `preview_end.png`, `preview_lintel.png`, and `contact_sheet.jpg`) are rendered in Cycles (AgX, warm low physical sky sun, neutral grey ground, 1600 × 1200) strictly from `WallKit_Granite.glb` re-imported into a fresh Blender 5.3 scene.

## Self-Critique Improvement Passes

- **v1 → v2**: Fixed overexposed physical sky lighting and rotated the sun onto the front wall faces for true raking light; fixed `preview_pieces.png` framing to include all 11 pieces and the full 1.8 m human silhouette; darkened chalky granite albedos to authentic quarry grey with finer, sharper crystals; restricted quartz veins to `Block_C` only (eliminating wall-wide diagonal stripe repetition); replaced round mint-green lichen spots with irregular fractal crustose colonies on 4 variants; eliminated periodic grid noise in the 2048 mortar texture; kept the T-join through-wall unbroken on the front face; inset `Fill` mortar cleanly from window jambs.
- **v2 → v3**: Replaced deep concave spall pits with shallower stepped fracture planes so raking sun emphasizes convex broken granite facets; softened drafted-margin chisel drove lines from corduroy-like ribs to organic hand-chiselled stone; lifted crustose lichen contrast slightly so colonies read naturally on weathered faces; softened repointed patch edges on `Fill`.

## Improvement Pass

Addressed the owner review feedback while keeping all piece names, nominal/actual dimensions, origins, axes, triangle counts, material names, and file names unchanged:

1. **Eliminated repeated white quartz vein**: Removed the repeating diagonal milky-white vein from `Block_C` (and all full blocks). Restricted quartz veining to a single subtle, sinuous, pinching-out translucent smoky-milky veinlet with a fine fork on `Half_A`'s front face only, eliminating copy-paste diagonal stripes across the wall.
2. **Photoreal 0.6 m granite crystals & variant tone balance**: Replaced soft blended noise with discrete, jagged-edged interlocking 3D Worley crystals (~2–8 mm across coarse phenocrysts, medium matrix, and fine biotite/interstitial flecks) combining white plagioclase feldspar, muted dusty pink orthoclase, cool translucent smoky-grey quartz, and jet-black biotite specks. Added intra-crystal micro-fracture variation, calibrated unpolished stone roughness (no plastic/terrazzo sheen), distinct point-chiselled bruising on the drafted margins, and individualized per-variant mineral mixes and quarry tones.
3. **Physically motivated tropical weathering (zero smudgy dark blotches)**: Removed broad painted-looking dark smears on rock faces and replaced them with crisp, gravity-aligned vertical rain streaks running down from top joints and ledges, organic capillary damp-foot darkening along lower margins (strongest on lower-course variants), velvety dark-olive moss tucked strictly into shaded joints and concave crevices, subtle rust trickles from top drill half-holes, and crisp scalloped grey-green and warm orange crustose lichen rosettes on a few designated faces (`Block_A`, `Block_E`, `Half_B`, `Lintel_A` front; `Block_D` back).

## Rebuilding from Scripts

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P build_kit.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py
```

## Status / Unfinished Items

None — every required deliverable (`WallKit_Granite.glb`, `kit.json`, all 6 previews, `contact_sheet.jpg`, source textures, build/render scripts, and `README.md`) is complete and visually verified from the re-imported GLB.
