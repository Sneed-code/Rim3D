# CoolerSplit — Rim3D Asset Documentation

Game-ready, photoreal PBR indoor split-system air conditioner unit with insulated steel wall sleeve, outdoor weathered cover plate & louvred weather hood, line-set cover duct, spiral-wrapped refrigerant pipes with brass flare nuts, power cable, and corrugated condensate drain hose for **Rim3D** (Unreal Engine 5.8).

## Final Dimensions & Bounds (Metres)

| Metric | X (Width) | Y (Depth) | Z (Height) |
| --- | --- | --- | --- |
| **Overall Size (Blender +Z up)** | `0.9610 m` | `0.9742 m` | `2.7359 m` |
| **World Bounds (Blender, closed)** | `-0.4805 .. +0.4805` | `-0.4742 .. +0.5000` | `+0.1400 .. +2.8759` |
| **Wall Opening Filled Exactly** | `-0.4000 .. +0.4000` (`0.80 m`) | `-0.2500 .. +0.2500` (`0.50 m`) | `+2.0000 .. +2.8500` (`0.85 m`) |
| **Indoor Head Unit (Cold `-Y`)** | `-0.4805 .. +0.4805` (`0.96 m`) | `-0.4742 .. -0.2500` (`0.22 m`) | `+2.2210 .. +2.5200` (`0.30 m`) |
| **Outdoor Line-Set Exit (Hot `+Y`)** | `+0.152 .. +0.214` | `+0.2500 .. +0.5000` | `+0.1400 .. +0.2850` |

- **Zero wall penetration**: No vertex inside the wall slab thickness (`-0.25 < y < +0.25`) extends outside the `0.80 × 0.85 m` opening (`x ∈ [-0.40, +0.40]`, `z ∈ [2.00, 2.85]`).
- **No floor plate, no wall** exported in `CoolerSplit.glb` (the reference wall and 1.80 m human silhouette exist only during `preview_scale.png` rendering).

## Geometry & Budget

| Object | Vertices | Polygons | Triangles | Scale / Transform |
| --- | --- | --- | --- | --- |
| `Body` | 10,983 | 11,805 | 20,644 | Origin `(0, 0, 0)`, scale `(1, 1, 1)` |
| `Louvre` | 196 | 228 | 372 | Origin `(0.0, -0.422, 2.230)`, scale `(1, 1, 1)` |
| **Total** | **11,179** | **12,033** | **21,016** | **Budget: 25,000 tris (within budget)** |

- **N-gons**: 0
- **UVs**: Clean, non-overlapping UV0 per material (`Mat_IndoorShell`, `Mat_HardwareOutdoor`, `Mat_Display`).
- **Normals**: Consistent outward-facing normals.

## Parts & Pivots (`rig.json`)

| Part Name | Type | Pivot (Blender `+Z` up) | Pivot (glTF `+Y` up) | Rotation Axis & Convention |
| --- | --- | --- | --- | --- |
| `Body` | Static mesh | `(0.0, 0.0, 0.0)` | `(0.0, 0.0, 0.0)` | Fixed (non-animated) |
| `Louvre` | Animated horizontal air flap (`0.856 × 0.060 m`, curved) | `(0.0, -0.422, 2.230)` | `(0.0, 2.230, +0.422)` | `+X` axis: `0°` = closed flush with shell; positive angle swings front/top edge downward and outward into cold room (`-Y` in Blender / `+Z` in glTF) |

## Animations (glTF NLA Actions — `Louvre` Only)

| Action Name | Target | FPS | Duration | Loop | Motion Curve |
| --- | --- | --- | --- | --- | --- |
| `Running` | `Louvre` (`rotation`) | 30 | `2.000 s` (frames 0–60) | Yes (seamless: frame 0 = frame 60 = `35°`) | `35 + 7 * sin(2πt / 2.0)` deg (`28°` to `42°` open) |
| `Close` | `Louvre` (`rotation`) | 30 | `1.000 s` (frames 0–30) | No | `35 * 0.5 * (1 + cos(πt / 1.0))` deg (`35°` open to `0°` closed, cosine eased) |

## Materials & PBR Textures (3 Materials, Embedded in `CoolerSplit.glb`)

All BaseColor maps contain pure physical albedo only (no baked lighting, shadows, or AO). Ambient occlusion is packed strictly in the **R** channel of the ORM textures. All normal maps are **OpenGL (+Y)** tangent space.

1. **`Mat_IndoorShell`** (Indoor head unit shell, front intake panel, top grille, interior vanes/plenum, mounting bracket, and `Louvre`):
   - `CoolerSplit_Indoor_BaseColor.png` — `2048×2048`, sRGB
   - `CoolerSplit_Indoor_Normal.png` — `2048×2048`, Linear / Non-Color (OpenGL `+Y`)
   - `CoolerSplit_Indoor_ORM.png` — `2048×2048`, Linear (`R = AO`, `G = Roughness`, `B = Metallic`)
2. **`Mat_HardwareOutdoor`** (Steel wall sleeve, foam insulation, recessed cold-side bulkhead & caution stripe, outdoor weathered cover plate, louvred weather hood, rusty screws, grey PVC trunking, saddle brackets, spiral-wrapped foam pipes, bare copper stubs, brass flare nuts, corrugated drain hose & condensation drip, power cable):
   - `CoolerSplit_Outdoor_BaseColor.png` — `2048×2048`, sRGB
   - `CoolerSplit_Outdoor_Normal.png` — `2048×2048`, Linear / Non-Color (OpenGL `+Y`)
   - `CoolerSplit_Outdoor_ORM.png` — `2048×2048`, Linear (`R = AO`, `G = Roughness`, `B = Metallic`)
3. **`Mat_Display`** (Smoked acrylic display window with cyan-teal `21°` readout, green power LED, and IR receiver dot):
   - `CoolerSplit_Display_BaseColor.png` — `512×512`, sRGB
   - `CoolerSplit_Display_ORM.png` — `512×512`, Linear (`R = AO`, `G = Roughness`, `B = Metallic`)
   - `CoolerSplit_Display_Emissive.png` — `512×512`, sRGB

## Axis Convention

- **Blender authoring space**: Building convention — `+Z` up, `+X` right, `-Y` front (cold indoor room), `+Y` back (hot outdoors), metres, origin `(0, 0, 0)` at the floor centre of the `1 m` wall cell (`z = 0` is floor).
- **glTF export (`CoolerSplit.glb`)**: Exported with Blender's default glTF 2.0 exporter settings (`+Y` up enabled, textures embedded, NLA tracks exported as named glTF animations).

## Delivered Previews & Files

- `CoolerSplit.glb` — Final glTF 2.0 binary with embedded textures and animations (`Running`, `Close`)
- `rig.json` — `Louvre` pivot, rotation axis, angle conventions, and animation metadata
- `preview_front.png` (`1600×1200`), `preview_side.png` (`1600×1200`), `preview_34.png` (`1600×1200`), `preview_close.png` (`1600×1200`), `preview_back.png` (`1600×1200`), `preview_scale.png` (`1600×1200`, with 1.8 m human silhouette and 1 × 0.5 × 3 m reference wall)
- `preview_anim.gif` (`800×600`, seamless looping `Running` animation from re-imported GLB)
- `contact_sheet.jpg` (`2400×1200`, 2×3 grid of all six static previews, JPEG quality 85)
- Build scripts: `build_all.py`, `build_geometry.py`, `generate_textures.py`, `assemble_and_export.py`, `render_previews.py`, `postprocess_previews.py`

## Rebuilding from Scratch

```powershell
python build_all.py
```

(Or invoke each step individually with `blender -b --factory-startup -P <script>.py` and `python <script>.py`.)

## Notes / Unfinished Items

None — all geometry, UVs, PBR/emissive textures, animations, `rig.json`, previews, `preview_anim.gif`, `contact_sheet.jpg`, and visual improvement passes are complete and verified from the re-imported `CoolerSplit.glb`.
