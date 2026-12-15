# CoolerCompressor

Game-ready, photoreal 3D asset of a tropical-weathered outdoor split-system air conditioner condensing unit (year 6650 rugged industrial/spacer colony aesthetic) built for Rim3D (Unreal Engine 5.8).

## Final Dimensions & Bounds
- **Overall bounding box (metres, Blender +Z up)**:
  - **Width (X)**: `0.956 m` (`-0.463 m` to `+0.493 m`)
  - **Depth (Y)**: `0.724 m` (`-0.499 m` to `+0.225 m`)
  - **Height (Z)**: `0.739 m` (`0.000 m` to `+0.739 m`)
- Fits strictly within the `1 m` tile (`x ∈ [-0.50, +0.50]`, `y ∈ [-0.50, +0.50]`, height `< 0.90 m`).
- **Concrete pad**: `0.92 × 0.55 × 0.08 m` centred at `(0.0, -0.05)`, bottom at `z = 0.0`.
- **Outdoor unit cabinet**: `0.84 × 0.32 × 0.62 m` (`x ∈ [-0.46, +0.38]`, `y ∈ [-0.28, +0.04]`, `z ∈ [0.115, 0.735]`) on four rubber anti-vibration feet with galvanized mounting brackets and anchor bolts.
- **Line-set termination**: Insulated copper refrigerant pipes (with spiral white PVC tape), corrugated grey drain hose, and power/control cable route from the right-side (`+X`) brass service valves through a short grey plastic cover duct along the ground, terminating at the rear tile edge `y = -0.50`, `x ≈ +0.20` (`+0.182` & `+0.218`), `z = 0.232..0.272` in hexagonal brass/copper flare nuts.

## Axis Convention
- **Blender working space**: `+Z` up, metres, origin `(0, 0, 0)` at bottom-centre of the `1 m` tile (`z = 0` ground). Building convention: wall behind on `-Y` (wall outside face at `y = -0.75`, tile edge at `y = -0.50`), fan exhaust facing open air `+Y`, service valves & electrical disconnect box on `+X`.
- **glTF / GLB export (`CoolerCompressor.glb`)**: Exported with Blender's default glTF 2.0 exporter (`+Y` up enabled), metres, all textures embedded.

## Mesh & Topology
- **Total triangle count**: `18,192` tris (budget: `25,000` tris)
  - `Body`: `17,220` tris (`9,149` verts, `0` n-gons)
  - `Fan`: `972` tris (`517` verts, `0` n-gons)
- Clean, non-overlapping `UV0` across all 3 materials, outward-consistent normals, applied transforms (`scale = 1.0`).

## Parts & Pivots (`rig.json`)
| Object | Pivot (Blender +Z up, m) | Pivot (glTF +Y up, m) | Spin Axis | Animated |
|---|---|---|---|---|
| `Body` | `(0.000, 0.000, 0.000)` | `(0.000, 0.000, 0.000)` | — | No |
| `Fan` | `(-0.160, -0.035, 0.435)` | `(-0.160, 0.435, 0.035)` | Blender `+Y` / glTF `-Z` | Yes (`Running`, `SpinDown`) |

## Animations (glTF NLA Tracks)
Both actions animate **`Fan` rotation only** (`Body` is static):
- **`Running`**: `1.0 s` seamless loop (`30 fps`, frames `0..30`), linear rotation of `4.0` full revolutions (`48°/frame` at `30 fps`).
- **`SpinDown`**: `2.0 s` (`30 fps`, frames `0..60`), smoothly eased deceleration from `Running` angular velocity (`8π rad/s`) down to a complete stop (`0 rad/s`, coasting `4.0` full revolutions).

## Materials & PBR Textures (2048×2048, Embedded in GLB)
Three materials total; BaseColor maps contain pure physical albedo only (sRGB, no baked shadows/AO), Normal maps are tangent-space OpenGL (`+Y` up), and ORM maps are packed `R = Ambient Occlusion`, `G = Roughness`, `B = Metallic`:

1. **`M_CoolerUnit`** (Opaque — painted sheet-steel cabinet, fan shroud, spiral wire fan guard, 3-blade `Fan`, internal motor/brackets, aluminium condenser coil fins & copper return U-bends, protective wire mesh, brass service valves, riveted spec/caution plate, caught tropical leaves):
   - `CoolerCompressor_Unit_BaseColor.png` (2048×2048, sRGB)
   - `CoolerCompressor_Unit_Normal.png` (2048×2048, OpenGL +Y)
   - `CoolerCompressor_Unit_ORM.png` (2048×2048, R=AO / G=Roughness / B=Metallic)
2. **`M_CoolerAux`** (Opaque — chipped cast concrete pad, rubber anti-vibration feet, anchor bolts, spiral-taped insulated line set, drain hose, power cable, grey plastic cover duct, rear brass/copper flare nuts, grey NEMA electrical disconnect box on galvanized post with conduits):
   - `CoolerCompressor_Aux_BaseColor.png` (2048×2048, sRGB)
   - `CoolerCompressor_Aux_Normal.png` (2048×2048, OpenGL +Y)
   - `CoolerCompressor_Aux_ORM.png` (2048×2048, R=AO / G=Roughness / B=Metallic)
3. **`M_CoolerWeb`** (Alpha-blended, double-sided — old dusty corner spider webs):
   - `CoolerCompressor_Web_BaseColor.png` (2048×2048, RGBA sRGB)
   - `CoolerCompressor_Web_Normal.png` (2048×2048, OpenGL +Y)
   - `CoolerCompressor_Web_ORM.png` (2048×2048, R=AO / G=Roughness / B=Metallic)

## Previews & Deliverables
- `CoolerCompressor.glb` — Final embedded glTF 2.0 binary
- `rig.json` — `Fan` pivot, spin axis, and action metadata
- `preview_front.png`, `preview_side.png`, `preview_back.png`, `preview_34.png`, `preview_close.png`, `preview_scale.png` (1600×1200 Cycles renders from re-imported GLB)
- `preview_anim.gif` (800×600 three-quarter looping `Running` animation)
- `contact_sheet.jpg` (2400×1200, 2×3 grid, JPEG quality 85)

## Rebuild Instructions
Reproduce the entire asset from scratch using Blender 5.3+ in background mode:
```powershell
$B = "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe"
& $B -b --factory-startup -P build_model.py
& $B -b --factory-startup cooler_work.blend -P generate_textures.py
& $B -b --factory-startup cooler_work.blend -P assemble_and_export.py
& $B -b --factory-startup -P render_previews.py
```

## Status / Known Limitations
- All requested geometry, textures, animations (`Running` and `SpinDown`), `rig.json`, previews, `preview_anim.gif`, `contact_sheet.jpg`, and self-critique improvement passes are complete. No unfinished items.
