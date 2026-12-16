# DeskComputer — Rim3D Game-Ready 3D Asset

Photoreal, worn frontier-industrial colonist computer desk built for **Rim3D** (Unreal Engine 5.8, tropical frontier colony setting, year 6650). Fully procedural geometry and 2048x2048 PBR + emissive textures authored via Python (NumPy/Pillow) and Blender 5.3.1 background mode.

## Final Dimensions & Scale
- **Overall bounding box**: **1.680 m (X) × 0.765 m (Y) × 1.257 m (Z)**
  - **Desk footprint**: `1.600 m (X) × 0.750 m (Y)`, tabletop top surface at **`Z = 0.760 m`** (36 mm thick beveled laminated wood slab; X extends to `-0.880 m` due to the over-ear comms headset hanging on the left edge hook, Y extends to `+0.390 m` at the rear C-clamp spine).
  - Real-world metric scale verified against a 1.80 m reference human silhouette in `preview_scale.png`.

## Geometry & Topology
- **Triangle count**: **25,034 triangles** (budget: 50,000 tris)
- **Polygons**: 14,080 (quads + tris, **0 n-gons**)
- **Vertices**: 13,341
- **UVs**: Clean, non-overlapping `UV0` (`UVMap`) across all three 2048x2048 material atlases, `0` unmapped faces, consistent outward normals, applied transforms (scale `1.0`, rotation `0°`).

## Scene Hierarchy, Parts & Pivots
| Object Name | Type | Origin / Pivot (Blender +Z up) | Notes |
| :--- | :--- | :--- | :--- |
| `DeskComputer` | Mesh | `(0.000, 0.000, 0.000)` | Main joined static prop (bottom resting flush at `Z = 0.000`). Includes laminated wood tabletop with coffee rings & grommet, powder-coated steel frame & legs with leveling feet, 3-drawer right pedestal with brushed steel handles & lock, under-desk cable tray + power strip, dual slim monitors (0.60 m & 0.55 m) on articulated dual arm stand, mid-tower PC case under left with perforated front intake & glowing fans/power LED, TKL mechanical keyboard with 87 individually modeled keycaps & faint underglow, sculpted mouse on rounded stitched mouse pad, desktop USB hub, over-ear comms headset on left-edge hook, articulated desk lamp, stained ceramic coffee mug, perforated pen cup with pens/pencil/stylus/screwdriver, fanned stack of technical papers, curled sticky note on left bezel, and neatly routed cables into the tray and down to the floor. |
| `SEAT` | Empty | `(0.000, -0.375, 0.000)` | Colonist chair placement marker at front edge center, `Z = 0`. |

## Axis Conventions
- **Blender source / build space**: `+Z` up, `-Y` front (colonist sits at `-Y` facing `+Y`), `+X` right, bottom center at `(0, 0, 0)`.
- **Exported `DeskComputer.glb`**: Standard glTF 2.0 binary exported with Blender's default glTF exporter (`export_yup=True`, Y-up right-handed glTF convention, all PBR & emissive textures embedded).

## Materials & PBR Textures (2048 × 2048, PNG)
All textures are procedurally generated (no external/downloaded assets). BaseColor maps are pure sRGB albedo with no baked lighting or shadows; 3D Cycles-baked contact ambient occlusion is combined with procedural crevice AO into the ORM Red channel. Normal maps use OpenGL (`+Y`) tangent space.

1. **`M_DeskStructure`** (laminated wood tabletop, edges, steel frame, 3-drawer pedestal, handles, cable tray, leveling feet)
   - `textures/T_DeskStructure_BaseColor.png` (sRGB)
   - `textures/T_DeskStructure_Normal.png` (Linear, OpenGL +Y)
   - `textures/T_DeskStructure_ORM.png` (Linear: R = AO, G = Roughness, B = Metallic)
2. **`M_TechPeripherals`** (PC mid-tower & front hex mesh, monitor housings & dual arm stand, mechanical keyboard & keycaps, mouse & stitched mouse pad, USB hub, headset & hook, desk lamp, ceramic mug, pen cup & tools, papers, sticky note, cables)
   - `textures/T_TechPeripherals_BaseColor.png` (sRGB)
   - `textures/T_TechPeripherals_Normal.png` (Linear, OpenGL +Y)
   - `textures/T_TechPeripherals_ORM.png` (Linear: R = AO, G = Roughness, B = Metallic)
3. **`M_ScreensEmissive`** (dual dark-blue frontier OS screens with generic UI windows & green non-text terminal lines, PC power/HDD LEDs, faint intake fan glow, faint keyboard underglow, monitor status LEDs, warm desk lamp bulb)
   - `textures/T_ScreensEmissive_BaseColor.png` (sRGB)
   - `textures/T_ScreensEmissive_Normal.png` (Linear, OpenGL +Y)
   - `textures/T_ScreensEmissive_ORM.png` (Linear: R = AO, G = Roughness, B = Metallic)
   - `textures/T_ScreensEmissive_Emissive.png` (sRGB, `KHR_materials_emissive_strength = 2.2`)

## Deliverables & Reproducible Build Scripts
- `DeskComputer.glb` — Final game-ready glTF 2.0 binary (textures embedded)
- `DeskComputer.blend` — Source Blender 5.3 scene
- `textures/` — All 10 standalone 2048x2048 PBR + Emissive PNG maps
- `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, `preview_scale.png` — 1600×1200 Cycles studio previews rendered from the re-imported GLB
- `contact_sheet.jpg` — 2×3 preview grid (2400 px wide, JPEG Q85)
- `preview_anim.gif` — 360° turntable preview animation (36 frames)
- `atlas_layout.py`, `generate_textures.py`, `build_desk_computer.py`, `render_previews.py`, `make_deliverables.py` — Full reproducible pipeline

### Rebuild Commands
```powershell
python generate_textures.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P build_desk_computer.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py -- --anim
python make_deliverables.py
```

## Notes / Unfinished Items
- None — all required geometry, emissive elements, `SEAT` empty, PBR textures, previews, turntable GIF, contact sheet, and self-critique polish passes are complete.
