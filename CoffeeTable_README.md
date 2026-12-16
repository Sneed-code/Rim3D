# CoffeeTable — Rim3D Colony Living Room Prop

Game-ready, photorealistic 3D coffee table prop with lived-in tabletop clutter and lower-shelf storage for **Rim3D** (Unreal Engine 5.8, tropical frontier setting, year 6650).

## Final Dimensions & Mesh Stats
- **Overall Bounding Box (X × Y × Z):** `1.200 m × 0.604 m × 0.692 m`
  - **Tabletop Footprint & Height:** `1.200 m (X) × 0.600 m (Y) × 0.440 m (Z)` (2 × 1 footprint cells; clutter rises to `0.692 m` at the candle wick tip)
  - **Bottom Resting Plane:** `Z = 0.000 m` (adjustable leveling feet grounded at `Z = 0`)
- **Triangle Count:** `35,944` tris (budget: `≤ 40,000` tris)
- **Vertices / Polygons:** `18,547` verts / `19,134` polys (`0` n-gons, consistent outward normals, applied transforms)
- **UV Channels:** `UVMap` (UV0 only — clean, non-overlapping packed islands per material)

## Object Hierarchy & Pivots
- **`CoffeeTable`** (single joined static mesh object with 3 material slots; no moving/swapped sub-parts specified in brief)
  - **Origin / Pivot:** `(0.000, 0.000, 0.000)` — bottom centre on the floor plane
  - **Applied Transform:** Location `(0, 0, 0)`, Rotation `(0, 0, 0)`, Scale `(1, 1, 1)`

## Axis Convention
- **Blender Source Convention (Building / Big Prop):** `+Z` up, front facing `-Y`, long side along `X`, footprint centred on `(0, 0, 0)`, bottom at `Z = 0`.
- **glTF Binary (`CoffeeTable.glb`):** Exported using Blender 5.3's default glTF 2.0 exporter (`export_yup=True`, writing standard glTF `+Y` up in metres with embedded PBR textures and tangents).

## Materials & Textures (3 Materials, 2048×2048)
All BaseColor maps are pure unlit sRGB albedo (zero baked lighting, shadows, or AO). Normal maps are tangent-space OpenGL (`+X, +Y, +Z`). ORM maps are linear packed (`R = Ambient Occlusion`, `G = Roughness`, `B = Metallic`).

1. **`M_CoffeeTable_Furniture`** — Reclaimed two-plank timber tabletop (seam, bowtie repair inlays, knots, saw marks, water rings, burn mark), matte/satin black welded steel box-frame legs with gussets, hex bolts & light rust, lower slatted timber shelf, folded wool throw blanket with layered folds & cream fringe tassels, and lower woven wicker storage basket:
   - `T_CoffeeTable_Furniture_BaseColor.png` (2048×2048, sRGB)
   - `T_CoffeeTable_Furniture_Normal.png` (2048×2048, OpenGL +Y)
   - `T_CoffeeTable_Furniture_ORM.png` (2048×2048, Linear ORM)
2. **`M_CoffeeTable_Clutter`** — Stack of 3 hardcover books (rounded spines, raised bands, recessed pages, bookmark ribbon), fanned multi-sheet magazine (abstract art covers, no readable text), speckled stoneware ceramic mug with dark coffee & stainless steel teaspoon, woven rattan tray with handles, raw cast concrete pot with soil & 28-leaf Echeveria succulent rosette, melted beeswax candle stub with charred wick & 3D cascading wax drips, tortoise-shell reading glasses frame, frontier TV/media remote with raised buttons, and open playing card tuck box with 12 spilled cards:
   - `T_CoffeeTable_Clutter_BaseColor.png` (2048×2048, sRGB)
   - `T_CoffeeTable_Clutter_Normal.png` (2048×2048, OpenGL +Y)
   - `T_CoffeeTable_Clutter_ORM.png` (2048×2048, Linear ORM)
3. **`M_CoffeeTable_Glass`** — Recycled olive-emerald tinted glass bottle & reading glasses lenses (glTF `KHR_materials_transmission`, `Transmission = 0.88`, `IOR = 1.51`):
   - `T_CoffeeTable_Glass_BaseColor.png` (2048×2048, sRGB)
   - `T_CoffeeTable_Glass_Normal.png` (2048×2048, OpenGL +Y)
   - `T_CoffeeTable_Glass_ORM.png` (2048×2048, Linear ORM)

## Deliverables & Scripts
- **Asset:** `CoffeeTable.glb`
- **Build Pipeline Scripts (reproducible via Blender 5.x CLI):**
  - `build_coffee_table.py` — Full geometry build, UV packing, Cycles OptiX PBR baking, validation, and GLB export
  - `geom_furniture.py` — Table structure, steel box frame, slats, folded blanket, and wicker basket builders
  - `geom_clutter.py` — All tabletop clutter builders
  - `tex_gen.py` — Deterministic procedural/graphic source texture generator (NumPy/Pillow)
  - `render_previews.py` — Re-imports `CoffeeTable.glb` into a fresh Blender scene to render all studio previews, turntable GIF, and contact sheet
- **Previews:**
  - `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, `preview_scale.png` (1600×1200)
  - `preview_anim.gif` (36-frame 360° turntable)
  - `contact_sheet.jpg` (2×3 grid, 2400×1200, JPEG quality 85)

### How to Rebuild
```powershell
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P build_coffee_table.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py
```

## Notes / Unfinished Items
- None — all required geometry, PBR textures, GLB export, studio previews, scale check, turntable GIF, contact sheet, and iterative critique improvement passes are complete.
