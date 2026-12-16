# PottedPalm — Rim3D Asset

A photoreal, game-ready indoor **Kentia palm (*Howea forsteriana*)** in a thick-walled, hand-thrown reactive-glazed stoneware ceramic pot for **Rim3D** (Unreal Engine 5.8).

## Final Specifications

- **Dimensions (X × Y × Z):** `0.955 m × 0.945 m × 1.850 m`
  - Bounds X: `[-0.4566, 0.4984] m`
  - Bounds Y: `[-0.4548, 0.4900] m`
  - Bounds Z: `[0.0000, 1.8500] m`
  - Pot dimensions: `~0.48 m` outer rim diameter × `0.50 m` tall (fits cleanly within a `1 m × 1 m` footprint cell).
- **Geometry:**
  - **Triangles:** `57,190` (budget `<= 60,000`)
  - **Vertices:** `52,598`
  - **N-gons:** `0`
  - **UV0:** Clean, strictly non-overlapping UV atlas (`0` out-of-bounds UVs; all 868 individual leaflets, 13 rachises, 4 trunks, 8 fibrous sheaths, pot body, foot, soil, bark chips, perlite flecks, dead leaves, and moss cushions have unique non-overlapping UV regions).
  - **Leaflets:** 13 arching pinnate fronds (31–36 pairs per frond; 868 modelled 3D leaflets total) with 1.5–2.0 mm solid thickness, reduplicate V-folded midribs, drooping ribbon tips, gentle longitudinal twist, split tips, brown-tipped variation, and one older lower yellowing frond. 100% opaque geometry (no alpha cards or transparency).
- **Parts & Pivots:**
  - `Body` — single joined static mesh containing both `Pot` and `Plant` material slots.
  - Pivot / Origin: `(0.0, 0.0, 0.0)` at bottom centre of the stoneware pot (`z = 0.0000 m`), transforms applied (`scale = 1.0`, `rotation = 0.0`).
  - No separate moving parts (per brief).

## Axis Convention

- **Blender authoring space:** Right-handed, `+Z` up, `-Y` front (building/prop convention), metres, origin at bottom centre of the pot.
- **glTF export (`PottedPalm.glb`):** Exported via Blender 5.3.1 glTF 2.0 binary exporter at default settings (`export_yup=True`, writing standard glTF `+Y` up, embedded PBR textures, tangents & normals included).

## Materials & PBR Textures (2048×2048, Strictly Opaque)

All textures were generated procedurally via `generate_textures.py` (NumPy + Pillow, no downloaded assets, no baked lighting/shadows in BaseColor) and embedded directly into `PottedPalm.glb`:

| Material | File | Resolution | Color Space / Channels | Notes |
| --- | --- | --- | --- | --- |
| `Pot` | `Pot_BaseColor.png` | 2048×2048 | sRGB (RGB) | Deep reactive teal-green stoneware glaze running organically into speckled raw tan clay, warm iron rim break, subtle crazing stain, fractured glaze chips, dusty mineral foot water ring, dark organic potting soil, pine bark mulch, perlite flecks, curled dead leaves, velvety moss |
| `Pot` | `Pot_Normal.png` | 2048×2048 | Non-Color (OpenGL +Y) | Potter's wheel throwing rings, thick glaze drip edge, fine hairline crazing grooves, stepped chip edges, raw clay grit, crumbly soil clods, fibrous bark, tufted moss |
| `Pot` | `Pot_ORM.png` | 2048×2048 | Non-Color (R=AO, G=Roughness, B=Metallic) | Glossy ceramic glaze (`0.13–0.26`), raw clay/chips/dusty ring (`0.82–0.95`), matte soil/bark/moss (`0.78–0.96`), dielectric (`B=0`) |
| `Plant` | `Plant_BaseColor.png` | 2048×2048 | sRGB (RGB) | Ringed green-brown trunks with pale leaf scars, shredded brown fibrous sheaths, petioles with Kentia brown scurf flecks, 868 individually varied leaflets (rich dark green glossy tops, paler sage-green undersides, pale midrib, crispy brown tips with yellow senescence border, yellowing lower frond) |
| `Plant` | `Plant_Normal.png` | 2048×2048 | Non-Color (OpenGL +Y) | Prominent central leaflet midrib & fine parallel palm venation, annular trunk leaf-scar ridges, multi-directional shredded coir sheath fibers |
| `Plant` | `Plant_ORM.png` | 2048×2048 | Non-Color (R=AO, G=Roughness, B=Metallic) | Glossy waxy upper leaflet cuticles (`0.21–0.32`), noticeably more matte undersides (`0.52–0.65`), matte dry brown tips & fibrous sheaths (`0.84–0.95`), dielectric (`B=0`) |

## Delivered Files

- `PottedPalm.glb` — Final game-ready glTF 2.0 binary with embedded textures.
- `Pot_BaseColor.png`, `Pot_Normal.png`, `Pot_ORM.png` — 2048×2048 PBR maps for `Pot`.
- `Plant_BaseColor.png`, `Plant_Normal.png`, `Plant_ORM.png` — 2048×2048 PBR maps for `Plant`.
- `preview_front.png` — 1600×1200 front (`-Y`) Cycles render from re-imported GLB.
- `preview_side.png` — 1600×1200 side (`+X`) Cycles render from re-imported GLB.
- `preview_34.png` — 1600×1200 three-quarter hero Cycles render from re-imported GLB.
- `preview_close.png` — 1600×1200 macro detail close-up Cycles render from re-imported GLB.
- `preview_scale.png` — 1600×1200 scale comparison render next to a plain 1.80 m grey human silhouette.
- `contact_sheet.jpg` — 2400×1215 2×3 contact sheet (JPEG quality 85) with asset summary.
- `preview_anim.gif` — 36-frame smooth 360° studio turntable animation (640×480).
- `build_potted_palm.py`, `generate_textures.py`, `render_previews.py`, `assemble_outputs.py` — Full reproducible build & preview pipeline scripts.

## How to Rebuild

From this directory (requires Blender 5.3+ and Python with NumPy + Pillow):

```powershell
# 1. Generate textures, model geometry, wire glTF PBR materials, and export PottedPalm.glb
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P build_potted_palm.py

# 2. Re-import PottedPalm.glb into a fresh scene, verify, and render all previews, contact_sheet.jpg & preview_anim.gif
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py
```

## Self-Critique Improvement Pass Summary

After the first full render pass from the re-imported GLB, all five previews were visually inspected and refined in a second pass:
1. Replaced the rotated flat cyclorama wall (which blocked the side view and showed an edge in the 3/4 view) with a seamless 360° curved studio bowl.
2. Redesigned trunk fibrous sheaths from flaring sawtooth collars into tightly clasping curved leaf-base sheaths with high-frequency shredded fiber textures, and tapered trunk crownshafts cleanly into the emerging petiole bundles.
3. Improved the palm canopy from upright spears to 13 fuller fountain-arching Kentia fronds with a lush, naturally arching older lower yellowing frond and balanced framing margins.
4. Refined the stoneware pot's reactive glaze drip boundary into painterly organic vertical runs (eliminating sawtooth regularity), tightened ceramic crazing to fine hairline crackle, sharpened glaze chips into irregular fractured stoneware flakes, and boosted crumbly potting soil & tufted moss relief.
5. Rebuilt the 1.80 m human scale silhouette as a smooth continuous neutral grey figure.

## Known Limitations / Unfinished Items

- None — all required deliverables, geometry/UV/material checks, previews, turntable GIF, contact sheet, and self-critique improvements are complete.
