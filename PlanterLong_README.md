# PlanterLong

Photoreal, game-ready decorative indoor tropical planter box for Rim3D (Unreal Engine 5.8). Built procedurally in Blender 5.3 with 2048×2048 PBR textures, solid opaque modelled foliage (1.1–3.4 mm leaf thickness, zero alpha cutouts), and strictly non-overlapping UV0.

## Final Dimensions (metres)
- **Overall bounding box (including foliage overhang):** `2.010 m (X) × 0.868 m (Y) × 1.101 m (Z)`
  - X range: `[-1.050, +0.960]` m
  - Y range: `[-0.441, +0.428]` m
  - Z range: `[0.000, +1.101]` m
- **Hardwood planter box footprint:** `1.800 m (X) × 0.450 m (Y) × 0.500 m (Z)` standing on four beveled hardwood feet with rubber floor pads (`Z = 0.000` bottom).
- **Foliage peak height:** `1.101 m` (snake plant tips).

## Mesh & Topology
- **Triangle count:** `55,960` triangles (budget: `60,000` tris)
- **N-gons:** `0` (all quads/triangles)
- **Opaque geometry only:** Every leaf is a solid closed 2-sided mesh (`1.1–3.4 mm` thick) with independent top, bottom, and perimeter rim surfaces and consistent outward normals; no alpha cards or hidden internal faces.
- **UV layout:** Single `UV0` (`UVMap`) packed strictly non-overlapping across all 3 material atlases (0 overlaps verified programmatically).

## Part Names & Pivots
- **`PlanterLong`** — single joined mesh object containing the planter box, hardware, soil/mulch/pebbles, and all five tropical plant species (no moving or swappable parts specified in the brief).
  - **Origin / Pivot:** `(0.0, 0.0, 0.0)` at bottom centre (`Z = 0.0` beneath the four rubber foot pads).
  - **Applied transforms:** Location `(0, 0, 0)`, Rotation `(0, 0, 0)`, Scale `(1, 1, 1)`.

## Axis Convention
- **Blender source scene:** Building/prop convention — `+Z` up, front facing `-Y`, long side along `X`, footprint centred on `(0, 0, 0)`, bottom resting at `Z = 0`.
  - Viewed from the front (`-Y`), plant species run left (`-X`) to right (`+X`):
    1. Bird's-nest fern (*Asplenium nidus*) with dark fibrous crown and ruffled fronds
    2. Two upright snake plants (*Dracaena trifasciata* 'Laurentii') with banded leaves and yellow margins
    3. Peace lily clump (*Spathiphyllum*) with glossy emerald leaves and two white hooded spathe flowers
    4. Trailing golden pothos (*Epipremnum aureum*) with five vines cascading over the front (`-Y`) wooden rim
    5. Small calathea (*Calathea makoyana*) with velvety matte patterned tops and deep burgundy undersides
- **Exported `PlanterLong.glb`:** Exported via Blender's glTF 2.0 exporter at default settings (`+Y` up as required by glTF, metres, textures embedded).

## Materials & Textures (3 materials, 2048×2048 PNG, embedded in GLB)
All textures are procedurally synthesized (zero downloaded images). BaseColor maps are sRGB with no baked lighting, shadows, or AO. Normal maps are OpenGL (`+Y` tangent space). ORM maps are linear packed (`R = Ambient Occlusion`, `G = Roughness`, `B = Metallic`).

1. **`M_PlanterBox`** — weathered teak slats (silvered edges, oil-darkened corners, water stains, soil spills), visible concentric end-grain, dark waterproof inner liner, rubber foot pads, galvanised steel corner brackets, top mending plates, center straps, and 56 pan-head screws:
   - `PlanterLong_Box_BaseColor.png` (2048×2048, sRGB)
   - `PlanterLong_Box_Normal.png` (2048×2048, OpenGL +Y)
   - `PlanterLong_Box_ORM.png` (2048×2048, Linear ORM)
2. **`M_SoilMulch`** — dark matte organic potting mix with humus/perlite specks, 165 sculpted 3D bark mulch chips, 14 river pebbles, and spilled rim crumbs:
   - `PlanterLong_Soil_BaseColor.png` (2048×2048, sRGB)
   - `PlanterLong_Soil_Normal.png` (2048×2048, OpenGL +Y)
   - `PlanterLong_Soil_ORM.png` (2048×2048, Linear ORM)
3. **`M_TropicalPlants`** — all five botanical species (varied gloss/satin/velvet roughness, unique per-leaf venation/variegation, occasional crisped brown tips, ivory spathes & bumpy cream spadices, stems/vines):
   - `PlanterLong_Plants_BaseColor.png` (2048×2048, sRGB)
   - `PlanterLong_Plants_Normal.png` (2048×2048, OpenGL +Y)
   - `PlanterLong_Plants_ORM.png` (2048×2048, Linear ORM)

## Delivered Previews & Scripts
- `PlanterLong.glb` — final game-ready glTF binary
- `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, `preview_scale.png` — 1600×1200 Cycles studio renders from the re-imported GLB
- `preview_anim.gif` — 36-frame 360° studio turntable animation from the re-imported GLB
- `contact_sheet.jpg` — 2×3 labeled overview sheet (`2400×1200`, quality 85)
- `build_planter_long.py`, `generate_textures.py`, `render_previews.py` — full reproducible build and preview scripts

## Rebuilding from Scratch
```powershell
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P build_planter_long.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py -- --anim --samples 80
```

## Self-Critique Improvement Pass Summary
After rendering Pass 1, visual inspection caught and resolved:
- Eliminated trailing pothos clipping against the front rim via explicit rim-clearance guards and reshaped pothos blades into plump cordate (heart) silhouettes.
- Replaced overly reflective soil shading with deep matte peat (`roughness 0.84–0.99`) and increased 3D bark mulch coverage from 72 to 165 chips plus 14 river pebbles.
- Softened peace lily pleats and roughness (`0.31–0.41`) to remove specular striping, tightened basal crowns, and added lower skirt foliage on peace lily and calathea.
- Enhanced weathered teak open-pore grain, silvered edges, oil-darkened corners, water-drip stains, soil spills, and galvanised zinc spangle contrast.
- Fixed side-view bottom framing, improved close-up composition to capture corner hardware/end-grain/mulch/foliage together, and smoothed the 1.80 m human scale silhouette.

## Unfinished Items
None — all brief requirements and preview deliverables are complete.
