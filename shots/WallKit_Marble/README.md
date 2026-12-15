# WallKit_Marble — Modular Weathered Marble Ashlar Wall Kit

Photorealistic, game-ready modular honed marble ashlar wall kit built for **Rim3D** (Unreal Engine 5.8, tropical frontier colony setting). Every mesh, high-poly sculpt, Cycles bake, 4K/2K PBR texture, and preview render was generated procedurally inside this folder using Blender 5.3 (headless) and Python (NumPy + Pillow).

## Kit Parameters (`kit.json`)

| Parameter | Value | Notes |
|---|---|---|
| Kit Name | `WallKit_Marble` | 11 named mesh objects in `WallKit_Marble.glb` |
| Course Height (`course`) | `0.25 m` | 12 courses = exact `3.00 m` storey |
| Block Length (`blockLength`) | `0.50 m` | Running bond offset `0.25 m` |
| Wall Thickness (`wallThickness`) | `0.25 m` | Both `-Y` and `+Y` faces finished |
| Mortar Joint (`joint`) | `0.008 m` | Thin 8 mm honed ashlar joints (`actual = nominal - joint` in X and Z) |
| Fill Recess (`fillRecess`) | `0.011 m` | `Fill` core thickness `0.228 m` (11 mm recessed mortar bed on both faces) |

## Pieces (`WallKit_Marble.glb`)

All pieces have their origin at the centre of their nominal box, unit scale `(1, 1, 1)`, zero rotation, outward-consistent normals, zero n-gons, zero hidden internal faces, and non-overlapping `UV0` (`X` = along wall, `Y` = through wall, `Z` = up in Blender; exported Y-up per glTF 2.0).

| Piece | Nominal (X × Y × Z, m) | Actual Bounds (X × Y × Z, m) | Triangles | Budget | Material | Character & Quarry Cut |
|---|---:|---:|---:|---:|---|---|
| `Block_A` | `0.50 × 0.25 × 0.25` | `0.4928 × 0.2510 × 0.2428` | 6,480 | 8,000 | `WallKit_Marble` | Cool Carrara white with diagonal blue-grey feathery veins, chipped arrises, hairline crack |
| `Block_B` | `0.50 × 0.25 × 0.25` | `0.4927 × 0.2508 × 0.2428` | 6,480 | 8,000 | `WallKit_Marble` | Calacatta white with taupe-grey & warm gold-ochre veins, sugaring, corner spall & crack |
| `Block_C` | `0.50 × 0.25 × 0.25` | `0.4926 × 0.2509 × 0.2429` | 6,480 | 8,000 | `WallKit_Marble` | Cool dove-grey Bardiglio marble with dark slate & pale calcite veins, moderate base splash |
| `Block_D` | `0.50 × 0.25 × 0.25` | `0.4926 × 0.2508 × 0.2426` | 6,480 | 8,000 | `WallKit_Marble` | Bright Statuario white with cool grey & celadon-green veins, subtle corroded iron-fixing rust weep on `-Y` |
| `Block_E` | `0.50 × 0.25 × 0.25` | `0.4927 × 0.2509 × 0.2429` | 6,480 | 8,000 | `WallKit_Marble` | Heavily weathered lower-course stone: strong sucrosic sugaring, damp splash-back dirt & moss |
| `Block_F` | `0.50 × 0.25 × 0.25` | `0.4928 × 0.2505 × 0.2428` | 6,480 | 8,000 | `WallKit_Marble` | Pale silver-grey brecciated marble with steep charcoal veins & heavy upper black rain crust |
| `Half_A` | `0.25 × 0.25 × 0.25` | `0.2431 × 0.2511 × 0.2426` | 4,332 | 5,000 | `WallKit_Marble` | Cool Carrara white half-block / corner closer with chipped corners |
| `Half_B` | `0.25 × 0.25 × 0.25` | `0.2424 × 0.2506 × 0.2425` | 4,332 | 5,000 | `WallKit_Marble` | Warm Calacatta gold lower-course half-block with basal splash-back, moss & hairline crack |
| `Half_C` | `0.25 × 0.25 × 0.25` | `0.2425 × 0.2506 × 0.2426` | 4,332 | 5,000 | `WallKit_Marble` | Dove-grey half-block with celadon-green mineral tint and prominent corner chip |
| `Lintel_A` | `1.00 × 0.25 × 0.25` | `0.9926 × 0.2510 × 0.2430` | 8,448 | 10,000 | `WallKit_Marble` | 1.0 m spanning stone over window openings, mid-span flexural hairline crack, soffit drip crust & rust pin |
| `Fill` | `1.00 × 0.20 × 1.00` | `1.0000 × 0.2280 × 1.0000` | 12 | 12 | `WallKit_Marble_Fill` | Plain mortar core box with world-space metre UVs (recessed 11 mm behind both wall faces) |

Total geometry across all 11 prototype meshes: **60,336 triangles**.

## Materials & Textures

Embedded directly inside `WallKit_Marble.glb` (and saved under `textures/`):

| Material | Texture File | Resolution | Color Space / Channels | Notes |
|---|---|---:|---|---|
| `WallKit_Marble` | `textures/WallKit_Marble_BaseColor.png` | `4096 × 4096` | sRGB (RGB) | Albedo only — no baked lighting or shadows |
| `WallKit_Marble` | `textures/WallKit_Marble_Normal.png` | `4096 × 4096` | Non-Color (OpenGL `+Y`) | RNM-blended Cycles high-poly sculpt + 4K micro-relief |
| `WallKit_Marble` | `textures/WallKit_Marble_ORM.png` | `4096 × 4096` | Non-Color (R=AO, G=Rough, B=Metal) | Shared `occlusionTexture` + `metallicRoughnessTexture` in glTF |
| `WallKit_Marble_Fill` | `textures/WallKit_Marble_Fill_BaseColor.png` | `2048 × 2048` | sRGB (RGB) | Seamless 1.0 m × 1.0 m aged white lime-sand mortar |
| `WallKit_Marble_Fill` | `textures/WallKit_Marble_Fill_Normal.png` | `2048 × 2048` | Non-Color (OpenGL `+Y`) | Coarse sand grains, trowel marks & crumbling pores |
| `WallKit_Marble_Fill` | `textures/WallKit_Marble_Fill_ORM.png` | `2048 × 2048` | Non-Color (R=AO, G=Rough, B=Metal) | Shared ORM packing in glTF |

UV Atlas packing (`compute_uv_atlas_layout()` in `marble_config.py`) places all 60 faces of the 10 stone pieces with zero overlaps and `>= 2,016 px/m` texel density across all 40 vertical wall and end faces (exceeding the `2,000 px/m` minimum).

## How the Detail Was Built

1. **Low-Poly & High-Poly 3D Sculpting (`marble_geometry.py`)**:
   - Each stone piece is built as a clean edge-focused subdivided box (low-poly within Nanite budget; paired with a 49k–120k-triangle high-poly sculpt).
   - Real geometry models organic 2.4–4.0 mm hand-honed chamfered arrises, subtle hand-dressed face undulation, conchoidal corner spalls and edge chips, arris micro-nicks, and subtle vein-aligned depressions.
   - Cycles GPU (`OPTIX`) bakes six 4096 × 4096 maps from high-poly to low-poly (`bakes/`): exact piece IDs, tangent-space normals, short-range cavity AO, 3D local surface positions, 3D local surface normals, and sculpted chip/edge masks.
2. **True 3D Volumetric Marble & Tropical Weathering (`marble_math.py`, `generate_textures.py`)**:
   - Using the baked 3D local surface positions, every stone piece is cut from its own 3D metamorphic foliation field (`eval_marble_veins_3d`) so veins, feathery grey clouds, jagged stylolites, gold/celadon mineral streaks, and bright calcite healing veinlets wrap continuously across front, back, top, bottom, and end faces.
   - Analytical 3D hairline cracks (`eval_cracks_3d`) are evaluated at full 4K texel precision with subtle chalky calcite efflorescence along the fissure rims.
   - Physically motivated tropical weathering layers: sucrosic/sugaring micro-granular roughness contrast (satin `0.24` honed stone vs. matte `0.87` weathered patches), vertical rainwater runoff streaks, grey-black gypsum/cyanobacteria crust under ledges and lintel soffits, rare corroded iron-fixing rust weeps (`Block_D`, `Lintel_A`), damp reddish-brown splash-back soil and algae/moss biofilm on lower courses, organic crustose lichen colonies, and freshly fractured crystalline white marble exposed inside chipped arrises.
   - Micro-height relief is converted to OpenGL `+Y` tangent normals per UV island and RNM-blended with the Cycles high-poly normal bake, then edge-dilated 12 pixels across UV gutters.
3. **GLB Packaging & Verification (`export_glb.py`)**:
   - Attaches the two glTF-compliant Principled BSDF materials (wiring ORM red channel via `glTF Material Output` so `occlusionTexture` and `metallicRoughnessTexture` reference the same packed image), exports `WallKit_Marble.glb` with embedded textures, validates the GLB JSON chunk directly, and runs a clean round-trip re-import check.
4. **Previews & Contact Sheet (`render_previews.py`, `make_contact_sheet.py`)**:
   - Re-imports `WallKit_Marble.glb` into a fresh factory-startup Blender scene and renders six 1600 × 1200 Cycles GPU (`AgX`) views with physical sky + warm low sunlight over a neutral grey ground:
     - `preview_pieces.png` — all 11 pieces lined up next to a 1.8 m human silhouette.
     - `preview_wall.png` & `preview_wall_34.png` — demo masonry assembly (4 m + 3 m L-wall, interlocking corner, middle T-join, window + `Lintel_A`, toothed free end, and lone 1 m wall toothed on both ends).
     - `preview_close.png` — 0.6 m wide close-up under raking sunlight.
     - `preview_end.png` — close-up of the toothed free end showing 3D vein continuity across faces and ends.
     - `preview_corner_lintel.png` — close-up of the interlocking corner and `Lintel_A` window span.
   - `contact_sheet.jpg` — 2 × 3 grid (`2400 × 1200`, JPEG quality 85).

## Self-Critique & Improvement Passes

- **Pass 1 -> Pass 2**:
  - Replaced vertex-level crack carving (which broke into dotted dashes on the close-up) with continuous 4K analytical 3D fissure evaluation (`eval_cracks_3d`).
  - Rewrote marble veining from isotropic rings into an anisotropic metamorphic bedding frame with feathery Carrara/Calacatta vein bundles and crisp stylolites.
  - Expanded piece-to-piece tonal variety, added 2D anti-repeat block placement with 180° Z-flips in the demo assembly, fixed framing on `preview_pieces.png` so the 1.8 m silhouette fits cleanly, and shifted the sun to illuminate the front face at a raking angle.
- **Pass 2 -> Pass 3**:
  - Eliminated square lattice-grid artifacts in base splash-back spatter and sugaring micro-grain by introducing orthogonal 3D octave rotation in `fbm_3d`/`ridged_fbm_3d` and domain-warped `isotropic_grain_3d`.
  - Sanitized grazing/inverted high-poly bake normals (`n_z < 0.35`) and floored cavity AO at `0.42` to remove pitch-black slivers on deep corner chips.
  - Boosted white/pale-grey/gold/celadon marble veining contrast, reduced uniform warm beige sugaring tint so the wall unmistakably reads as weathered white & grey honed marble, softened crustose lichen edges, and balanced sunlight aerosol warmth.

## Rebuilding the Kit

```powershell
# 1. Build low-poly + high-poly geometry, UV atlas, kit.json, work_meshes.blend, and 4K Cycles bakes
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P marble_geometry.py

# 2. Synthesize 4K marble atlas + 2K seamless lime mortar PBR textures
python -u generate_textures.py

# 3. Export and verify WallKit_Marble.glb
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P export_glb.py

# 4. Render all 6 Cycles previews from the re-imported GLB and assemble contact_sheet.jpg
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py
python -u make_contact_sheet.py
```

## Notes / Unfinished Items

Nothing unfinished — every deliverable specified in `BRIEF.md` is built, verified on GLB round-trip re-import, visually inspected across all six renders, and refined through multiple self-critique passes. Intermediate build artifacts (`work_meshes.blend`, `bakes/`, `textures/`) and all generation scripts are retained in this folder for full reproducibility.
