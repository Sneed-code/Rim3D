# PowerConduit — Rim3D Game-Ready Asset

Photoreal, game-ready modular **flexible galvanised steel power conduit** and **4-way zinc die-cast junction box** designed for Rim3D (Unreal Engine 5.8, tropical frontier colony setting, year 6650).

## Final Dimensions (Metres, Blender `+Z` Up)

| Object | Size (`X × Y × Z`) | World Bounds (`X`, `Y`, `Z`) | Notes |
|---|---|---|---|
| `Arm` | `0.4500 × 0.0520 × 0.0556 m` | `X: [0.0500, 0.5000]`<br>`Y: [-0.0260, 0.0260]`<br>`Z: [0.0000, 0.0556]` | 80 helical interlocked ribs (`0.045 m` OD, `~5.1 mm` pitch, real silhouette geometry), centre line `y = 0, z = 0.026 m`. Ends at `x = 0.500 m` in a `0.025 m` steel half-coupling ferrule (`0.052 m` OD) with set-screw boss and recessed bore; two opposing arms rotated `180°` form one complete dual-set-screw coupling at the cell edge. |
| `Body` | `0.1230 × 0.1230 × 0.0612 m` | `X: [-0.0615, 0.0615]`<br>`Y: [-0.0615, 0.0615]`<br>`Z: [0.0000, 0.0612]` | Zinc die-cast 4-way junction box (`~0.091 × 0.091 × 0.060 m` main cast housing) sitting flush on `z = 0`, dark neoprene lid gasket, screwed square lid with 4 recessed Phillips pan-head screws, embossed lightning-bolt mark, and 4 threaded conduit glands (`+X, -X, +Y, -Y`, chamfered `0.050 m` hex nut + collar + recessed neoprene weather grommet for unused ports). |
| **Combined (1 cell + 1 arm)** | `0.5615 × 0.1230 × 0.0612 m` | `X: [-0.0615, 0.5000]`<br>`Y: [-0.0615, 0.0615]`<br>`Z: [0.0000, 0.0612]` | `Arm` plugs cleanly into `Body`'s gland collar at `x = 0.050 m` with zero gap and zero Z-fighting. |

## Triangle Count & Mesh Verification

Verified on the re-imported `PowerConduit.glb`:

| Object | Triangles | Budget | N-gons | UV Layers | Material |
|---|---:|---:|---:|---|---|
| `Arm` | **5,846** | 6,000 | 0 | `UVMap` (non-overlapping UV0) | `M_PowerConduit` |
| `Body` | **3,048** | 4,000 | 0 | `UVMap` (non-overlapping UV0) | `M_PowerConduit` |
| **Total** | **8,894** | **10,000** | **0** | Shared non-overlapping UV0 | **1 Material** |

## Part Names & Pivots

- **`Arm`**: Pivot / origin at `(0.0, 0.0, 0.0)` (1 m cell centre, ground plane `z = 0`). Applied transforms (`location = (0,0,0)`, `rotation = (0,0,0)`, `scale = (1,1,1)`). Place 1–4 instances per cell rotated `0° / 90° / 180° / 270°` about `+Z`.
- **`Body`**: Pivot / origin at `(0.0, 0.0, 0.0)` (1 m cell centre, ground plane `z = 0`). Applied transforms (`location = (0,0,0)`, `rotation = (0,0,0)`, `scale = (1,1,1)`).
- No skeletal or keyframe animation (static modular pieces, per brief).

## Textures & Material

1 shared PBR material (`M_PowerConduit`), 1024×1024 textures embedded inside `PowerConduit.glb` and saved in this folder:

- `PowerConduit_BaseColor.png` — `1024×1024`, 8-bit RGB, **sRGB** (clean albedo only — no baked lighting, shadows, or AO). Features hot-dip galvanised crystalline zinc spangle on the helical conduit, dull grey pebbled die-cast zinc on the junction box, machined zinc-plated steel hex nuts and screws, dark charcoal neoprene gaskets/port seals, subtle frontier colony dust, light rust specks, and organic dried tropical clay mud spatter.
- `PowerConduit_Normal.png` — `1024×1024`, 8-bit RGB, **Non-Color**, Tangent Space **OpenGL (`+Y` up)** (2× supersampled 2048×2048 Cycles high-poly bake blended via Whiteout normal blending with fine cast-zinc grain, spangle, rolled steel grain, scratches, and dried mud crust).
- `PowerConduit_ORM.png` — `1024×1024`, 8-bit RGB, **Non-Color**, channel-packed:
  - **R**: Ambient Occlusion (Cycles high-poly bake, baked independently for `Arm` and `Body`)
  - **G**: Roughness
  - **B**: Metallic

## Axis Convention

- **Blender source space**: Metres, `+Z` up, `+X` along the conduit arm from cell centre (`x = 0.05 m`) to cell edge (`x = 0.50 m`), ground plane at `z = 0.0`, cell centre at `(0, 0, 0)`.
- **glTF export (`PowerConduit.glb`)**: Exported with Blender 5.3's glTF 2.0 exporter at default settings (`export_yup=True`, `+Y` up as required by the glTF specification, embedded textures, tangents included).

## Delivered Files

- `PowerConduit.glb` — Game-ready glTF binary (embedded 1024×1024 textures)
- `PowerConduit_BaseColor.png`, `PowerConduit_Normal.png`, `PowerConduit_ORM.png` — Standalone PBR maps
- `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, `preview_scale.png` — 1600×1200 Cycles studio previews rendered from the re-imported GLB
- `preview_run.png` — 1600×1200 4-cell L-shaped run assembled solely from copies of the re-imported `Body` and `Arm` (3.0 m overview + 0.6 m ribbing and coupling detail)
- `preview_anim.gif` — 36-frame 360° studio turntable preview rendered from the re-imported GLB
- `contact_sheet.jpg` — 2×3 preview grid (2400×1200, JPEG quality 85)
- `build_power_conduit.py`, `generate_textures.py`, `render_previews.py`, `make_composites.py` — Full reproducible build, bake, texture, export, and render pipeline

## Reproducing from Scratch

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P build_power_conduit.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py
```

## Status / Unfinished Items

- All required deliverables and self-critique refinement passes are complete. Nothing is unfinished.
