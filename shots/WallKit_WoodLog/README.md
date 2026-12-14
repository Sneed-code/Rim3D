# WallKit_WoodLog — Hand-Hewn Log Cabin Modular Wall Kit (Rim3D)

Photoreal modular log cabin wall kit built for Rim3D (Unreal Engine 5.8, Nanite-ready), depicting hand-built tropical frontier peeled logs with weathered lime chinking. All geometry and PBR textures are generated procedurally inside this folder with zero external downloads.

## Kit Metrics (`kit.json`)
- **Course height**: `0.25 m` (12 courses per `3.00 m` storey)
- **Wall thickness**: `0.25 m`
- **Corner overhang**: `0.20 m` (crossed saddle-notched log ends)
- **Axes**: `X` = along wall (length), `Y` = through wall (thickness), `Z` = up in Blender (`+Y` up in exported glTF)
- **Origins & transforms**: Every piece has its origin at the centre of its nominal box, scale `(1, 1, 1)`, rotation `(0, 0, 0)`, zero n-gons, watertight outward normals, and non-overlapping per-piece `UV0`.

## Piece List

| Piece | Nominal (X × Y × Z m) | Actual Bounds (X × Y × Z m) | Tris | Max Tris | Notes |
|---|---|---|---|---|---|
| `Log_A` | `1.00 × 0.25 × 0.25` | `1.0022 × 0.2616 × 0.2688` | 6,840 | 8,000 | Warm honey-brown peeled cedar/hardwood, 4 cm end-grain cap rings, deep checks, knots, narrow bark strips |
| `Log_B` | `1.00 × 0.25 × 0.25` | `1.0021 × 0.2736 × 0.2659` | 6,920 | 8,000 | Sun-bleached silver-grey weathered timber, crustose lichen, deep splits, 1 forged rusty iron spike |
| `Log_C` | `1.00 × 0.25 × 0.25` | `1.0020 × 0.2824 × 0.2571` | 6,840 | 8,000 | Damp mossy & tropical black-mould lower-course log, insect bore pinholes, heavy bark hollows |
| `Log_D` | `1.00 × 0.25 × 0.25` | `1.0021 × 0.2734 × 0.2627` | 6,920 | 8,000 | Weathered tawny-grey drawknife-scarred timber, pronounced knots, 1 rusty iron spike on `+Y` face |
| `Log_E` | `1.00 × 0.25 × 0.25` | `1.0019 × 0.2720 × 0.2683` | 7,000 | 8,000 | Reversed warm honey-silver variant, stronger crook & taper, 2 forged rusty iron spikes (`-Y` and `+Y`) |
| `Log_F` | `1.00 × 0.25 × 0.25` | `1.0021 × 0.2774 × 0.2631` | 6,920 | 8,000 | Reversed weathered tawny variant, opposite taper & crook, deep checks, 1 rusty iron spike |
| `HalfLog_A` | `1.00 × 0.25 × 0.125` | `1.0014 × 0.2608 × 0.1329` | 3,724 | 5,000 | Split lengthwise sill/plate log (flat rough-sawn bottom with 4.5 mm chamfer, semicircular end grain) |
| `HalfLog_B` | `1.00 × 0.25 × 0.125` | `1.0016 × 0.2683 × 0.1323` | 3,724 | 5,000 | Damp mossy ground-contact sill half-log with weathered mud-stained rough-sawn bottom |
| `Fill` | `1.00 × 0.20 × 1.00` | `1.0000 × 0.2000 × 1.0000` | 12 | 12 | Chinking core box, material `WallKit_WoodLog_Fill`, world-space UVs in metres (`1.0 m = 1.0 UV`) |

## Materials & Textures (2 Shared Materials, Embedded in `WallKit_WoodLog.glb`)

All textures are also saved under `textures/` for inspection and rebuilding:

1. **`WallKit_WoodLog`** (`4096 × 4096` atlas — `~1,860–2,040 px/m` overall, `2,016 px/m` along log length):
   - `textures/WallKit_WoodLog_BaseColor.png` — sRGB albedo (no baked directional lighting/shadows)
   - `textures/WallKit_WoodLog_Normal.png` — OpenGL `+Y` tangent-space normal map
   - `textures/WallKit_WoodLog_ORM.png` — Linear packed ORM (`R` = cavity AO, `G` = roughness, `B` = metallic)
   - Contains 4 seamless periodic peeled log shaft bands (`2016 × 1544` each), 6 unique end-grain discs (`492 × 492` each), 1 forged rusty iron patch (`1016 × 492`), and 2 rough-sawn flat bottom planks (`2000 × 452` each), with 6 px edge-extruded padding on every island.
2. **`WallKit_WoodLog_Fill`** (`2048 × 2048` seamless `1.0 m × 1.0 m` tiling — `2,048 px/m`):
   - `textures/WallKit_WoodLog_Fill_BaseColor.png` — sRGB weathered grey lime-sand chinking
   - `textures/WallKit_WoodLog_Fill_Normal.png` — OpenGL `+Y` tangent-space normal map
   - `textures/WallKit_WoodLog_Fill_ORM.png` — Linear packed ORM (`R` = AO, `G` = roughness, `B` = metallic = 0)

## How Detail Was Made

- **Registered Texture-to-3D Geometry Pipeline**: `generate_textures.py` synthesizes multi-octave periodic FBM, Worley facets, anisotropic wood fibres, organic grain-swirling knots, narrow ragged weathered bark strips, and needle-tapered deep radial checks, writing exact `(u, v)` feature coordinates to `textures/atlas_layout.json`. `build_kit.py` reads those coordinates in Blender `bmesh` to sculpt millimeter-registered 3D V-grooved seasoning checks (`8–14 mm` deep), protruding branch knots, raised rough bark remnants, hand-hewn drawknife facets, scribed top/bottom seating flats, organic taper/crook, and 3D concentric end-grain radial splits—all on a single seamless cylindrical UV wrap with zero quad-stepped texture seams.
- **Unstretchable 4 cm End-Grain Cap Rings**: Every `Log_*` and `HalfLog_*` piece has explicit ring topology at `x = ±0.460`, `±0.480`, `±0.4955`, and `±0.500` so runtime stretching (`0.6x`–`4.0x` along `X`) leaves the 4 cm saw-cut end caps and chamfered rims undistorted.
- **Forged Rusty Iron Spikes**: Hand-forged square-section rose-head iron spikes protruding `8–12 mm` from `Log_B`, `Log_D`, `Log_E`, and `Log_F`, with genuine metalness contrast (`0.04` thick rust crust vs `0.84` worn forged iron).
- **Physically Motivated Tropical Weathering**: Gravity-aligned circumference mapping puts sun-bleached silvered raised grain on top crowns, downward rain-wash streaks along flanks, damp darkened wood with velvet green moss/algae and black mildew along bottom contact seams, sparse ragged crustose lichen patches, wood-boring insect pinhole clusters, and cracked/spalled lime chinking with efflorescence.

## Self-Critique Improvement Pass Summary

After inspecting the first full render pass, six visual issues were identified and corrected in Pass 2:
1. **Eliminated quad-stepped UV seams** on checks/bark/knots by integrating feathered features directly into the 4K shafts and registering 3D displacement via `atlas_layout.json`.
2. **Corrected log-to-chinking proportion & free-end flare**: thickened the hand-hewn superellipse cross-section (`p = 2.92`) and recessed `Fill` `3.2 cm` inside cut ends, reducing chinking gaps from ~9–10 cm down to a realistic ~4.5 cm and removing the end-flare illusion.
3. **Removed sinusoidal chatter artifacts** seen in Pass 1 close-ups, replacing them with multi-scale stretched wood fibres and broad subtle drawknife shave planes.
4. **Reshaped bark remnants** from overly dark oval patches into narrow, ragged, elongated weathered grey-brown ribbons clinging to hollows.
5. **Broke up radial symmetry** on knot cores and end-grain checks so cracks read as natural asymmetric timber seasoning splits rather than uniform radial spokes.
6. **Balanced outdoor lighting & camera framing**: replaced overexposed `MULTIPLE_SCATTERING` sky luminance with a balanced tropical sky gradient + warm low raking sun and tightened `preview_pieces.png` and `preview_close.png` compositions.

## Deliverables & Previews
- `WallKit_WoodLog.glb` — Final binary glTF with all 9 named pieces and embedded textures
- `kit.json` — Nominal/actual bounds, triangle counts, `course: 0.25`, `overhang: 0.20`
- `preview_pieces.png` — All 9 pieces lined up with a 1.8 m neutral-grey human silhouette
- `preview_wall.png` / `preview_wall_34.png` — Demo assembly (L-wall 4 m + 3 m with saddle-notched corner & 0.20 m overhangs, T-join, free end, lone 1 m wall, 3.0 m high)
- `preview_close.png` — 0.6 m wide close-up under raking sunlight
- `preview_end.png` — Close-up of square-cut free end and saddle-notched corner
- `preview_detail.png` — Close-up of the 4 m run's saw-cut free end and end-grain caps
- `contact_sheet.jpg` — 2 × 3 contact sheet (`2400 × 1200`, JPEG quality 85)

## How to Rebuild
```powershell
python generate_textures.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P build_kit.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py
python make_contact_sheet.py
```

## Known Notes / Trade-offs
- Because all 8 timber variants (`6.68 m²`+ of surface area after thickening) share a single `4096 × 4096` atlas with non-overlapping per-piece `UV0`, average texel density measures `2,016 px/m` along log length and `1,859–2,040 px/m` across full surface area (`2,048 px/m` on `Fill`). `Log_E` and `Log_F` mirror and flip two of the four 4K shaft bands while pairing them with unique crook/taper geometry, unique end-grain caps, and distinct forged iron spike placements.
