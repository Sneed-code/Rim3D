# PottedMonstera

Photorealistic, game-ready indoor **Monstera deliciosa** climbing a coir moss pole in a hand-woven seagrass basket over a black plastic nursery pot, built for **Rim3D** (Unreal Engine 5.8).

## Final Dimensions & Topology
- **Final Size (metres, X × Y × Z):** `0.920 m × 0.922 m × 1.205 m` (fits cleanly within one `1.0 m` grid cell)
  - Bounds X: `-0.459 m` to `+0.460 m`
  - Bounds Y: `-0.503 m` to `+0.419 m`
  - Bounds Z: `0.000 m` to `+1.205 m`
  - Woven seagrass basket: `~0.424 m` belly diameter × `~0.388 m` rim height (`~0.45 m` to top of arched rope handles)
- **Triangle Count:** `39,488` triangles total (budget: `50,000` tris)
  - `Pot` material: `11,646` tris
  - `Plant` material: `27,842` tris
  - Non-triangles (n-gons/quads): `0`
- **Geometry Notes:** 100% opaque solid geometry (no alpha masks or transparency). All fenestrations (marginal slits and enclosed inner oval holes) are cut cleanly in 3D geometry via Constrained Delaunay Triangulation with `1.2–1.8 mm` solid leaf thickness (and thicker protruding underside midrib), stitched perimeter/hole rims, consistent outward normals, applied transforms (`scale = 1.0`), and clean non-overlapping UV0s.

## Part Names & Pivots
- `PottedMonstera` — Single joined static mesh object (no moving or swappable sub-parts requested), pivot/origin at `(0.0, 0.0, 0.0)` (bottom centre of the woven basket, resting flush on `z = 0.0`).
  - Contains 2 material slots: `Pot` (slot 0) and `Plant` (slot 1).

## Axis Convention
- **Blender Source Convention (Building / Prop):** `+Z` up, front facing `-Y`, footprint centred on `(0, 0)` with bottom flush at `z = 0.0`, units in metres.
- **glTF Binary (`PottedMonstera.glb`):** Exported using Blender's glTF 2.0 exporter default settings (`export_yup=True`, Y-up as required by the glTF specification, textures embedded).

## PBR Materials & Texture List (2048×2048 PNG, Opaque)
All textures are procedurally synthesized (pure albedo BaseColor with no baked lighting/shadows, OpenGL `+Y` tangent-space Normals, packed ORM with `R = Ambient Occlusion`, `G = Roughness`, `B = Metallic`) and embedded in `PottedMonstera.glb`:

| Material | Texture File | Resolution | Color Space / Channels |
|---|---|---|---|
| `Pot` | `Pot_BaseColor.png` | 2048×2048 | sRGB (seagrass coils, water stains, rope handles, black HDPE nursery rim, potting soil, pine bark) |
| `Pot` | `Pot_Normal.png` | 2048×2048 | Non-Color, OpenGL (+Y) |
| `Pot` | `Pot_ORM.png` | 2048×2048 | Non-Color (`R` = AO, `G` = Roughness, `B` = Metallic) |
| `Plant` | `Plant_BaseColor.png` | 2048×2048 | sRGB (12 unique leaf tops & paler undersides, dust, torn/browned edge, coir pole, stems, roots, twine) |
| `Plant` | `Plant_Normal.png` | 2048×2048 | Non-Color, OpenGL (+Y) |
| `Plant` | `Plant_ORM.png` | 2048×2048 | Non-Color (`R` = AO, `G` = Roughness, `B` = Metallic) |

## Previews & Media (Rendered from Re-Imported GLB)
- `preview_front.png` — Front (`-Y`), 1600×1200 Cycles neutral studio
- `preview_side.png` — Side profile (`+X`), 1600×1200 Cycles neutral studio
- `preview_34.png` — Three-quarter above-front view, 1600×1200 Cycles neutral studio
- `preview_close.png` — Detail close-up (fenestrations, veins, dust, torn/browned edge, aerial roots, twine, bark chips, seagrass weave), 1600×1200
- `preview_scale.png` — Scale check beside a plain `1.80 m` grey human reference silhouette, 1600×1200
- `preview_anim.gif` — 36-frame 360° studio turntable animation
- `contact_sheet.jpg` — 2×3 summary grid (`2400×1200`, JPEG quality 85)

## Build & Reproduction Scripts
All build and preview scripts are included in this folder:
- `plant_spec.py` — Shared UV atlas layout and 12-leaf botanical geometry/fenestration specification
- `generate_textures.py` — Procedural 2048×2048 PBR texture synthesizer (`python generate_textures.py`)
- `build_asset.py` — Blender 5.x procedural geometry, UV, material, and GLB export script (`blender -b --factory-startup -P build_asset.py`)
- `render_previews.py` — Fresh-scene GLB re-import and Cycles preview/turntable renderer (`blender -b --factory-startup -P render_previews.py`)
- `assemble_media.py` — Assembles `preview_anim.gif` and `contact_sheet.jpg` (`python assemble_media.py`)

## Unfinished / Known Limitations
- None. All brief requirements, deliverables, previews, turntable GIF, contact sheet, and self-critique polish passes are complete.
