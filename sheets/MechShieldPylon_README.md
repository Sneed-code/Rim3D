# MechShieldPylon (Rim3D / Unreal Engine 5.8)

Photoreal, game-ready **MechShieldPylon** asset for Rim3D — the hostile mechanoid cluster low-shield generator that projects a bullet-stopping energy dome over the cluster. Machine-made alien-industrial design featuring dark gunmetal and charcoal armoured plating with machined panel seams, bolted splayed anchor feet with frontier dust and drop scorch, recessed maintenance hatch, louvered vent grilles, glowing cyan-white energy conduits, heat-blued titanium emitter hardware, warning chevrons, a spinning emitter crown with three unfolding curved emitter vanes, and a pulsing plasma core.

---

## Specifications

| Property | Value |
| --- | --- |
| **Asset Name** | `MechShieldPylon` |
| **Final Size (X × Y × Z)** | **0.944 m × 0.958 m × 2.449 m** (fits cleanly inside 1 × 1 m cell footprint, ~2.4 m tall) |
| **Bounding Box (Blender +Z up)** | `min = (-0.472, -0.435, 0.000)` m, `max = (+0.472, +0.523, +2.449)` m |
| **Total Triangle Count** | **17,994 tris** (budget: 18,000 tris; 0 n-gons; consistent outward normals; scale `(1, 1, 1)`) |
| **Materials** | **1** (`M_MechShieldPylon`, single-sided, backface culling enabled) |
| **UV Layout** | Single shared non-overlapping **UV0** atlas across all 6 mesh parts |
| **GLB Export** | `MechShieldPylon.glb` (7.83 MB, Blender 5.2 default glTF 2.0 binary exporter, `+Y` up, textures & animations embedded) |

### Per-Object Breakdown, Hierarchy & Pivots (Blender Space, Metres)

| Object Name | Type | Parent | Triangles | Pivot / Origin `(X, Y, Z)` m | Role |
| --- | --- | --- | ---: | --- | --- |
| `Base` | Mesh | *(root)* | 8,898 | `(0.000, 0.000, 0.000)` | Hexagonal armoured plinth, 6 splayed bolted anchor feet, 3-tier tapering spine, front `-Y` maintenance hatch, louver vents, 3 cyan conduits, rotary bearing collar |
| `Crown` | Mesh | *(root)* | 4,176 | `(0.000, 0.000, 1.660)` | Rotary emitter ring hub, heat-blued inner emitter bowl, 3 clevis hinge mounts, 3 magnetic containment prongs, capacitor pods (spins about vertical Z axis) |
| `Vane1` | Mesh | `Crown` | 992 | `(0.206, -0.119, 1.730)` *(local `(0.206, -0.119, 0.070)`)* | Front-right (`-30°`) curved emitter vane; pivot at clevis hinge pin (folds about local Y) |
| `Vane2` | Mesh | `Crown` | 992 | `(0.000, 0.238, 1.730)` *(local `(0.000, 0.238, 0.070)`)* | Rear (`+90°`) curved emitter vane; pivot at clevis hinge pin (folds about local Y) |
| `Vane3` | Mesh | `Crown` | 992 | `(-0.206, -0.119, 1.730)` *(local `(-0.206, -0.119, 0.070)`)* | Front-left (`-150°`) curved emitter vane; pivot at clevis hinge pin (folds about local Y) |
| `Core` | Mesh | *(root)* | 1,944 | `(0.000, 0.000, 2.040)` | Glowing cyan-white plasma sphere with machined heat-blued equatorial & meridian containment rings |
| `ShieldOrigin` | Empty | *(root)* | — | `(0.000, 0.000, 2.040)` | Exact Core centre anchor where UE5 spawns/projects the bullet-stopping shield dome |

---

## Textures (2048 × 2048, Embedded in GLB & Standalone PNGs)

| File | Resolution | Colour Space | Contents |
| --- | --- | --- | --- |
| `MechShieldPylon_BaseColor.png` | 2048 × 2048 | sRGB | Pure PBR albedo (no baked lighting, shadows, or AO): charcoal armour plates, dark gunmetal, bare steel fasteners, heat-blued titanium temper gradient, weathered warning chevrons, frontier ochre dust & drop scorch at base |
| `MechShieldPylon_Normal.png` | 2048 × 2048 | Linear (Non-Color) | Tangent-space **OpenGL (`+Y`)** normal map: precision dual-axis panel seams, recessed fasteners, CNC brushed grain, conduit ribs, core containment lattice |
| `MechShieldPylon_ORM.png` | 2048 × 2048 | Linear (Non-Color) | Packed PBR map: **R** = Cycles-baked Ambient Occlusion, **G** = Roughness, **B** = Metallic (shared `occlusionTexture` + `metallicRoughnessTexture` in glTF) |
| `MechShieldPylon_Emissive.png` | 2048 × 2048 | sRGB | Electric cyan-white glowing spine energy conduits, vane inner plasma strips, crown emitter aperture & status slits, hatch indicator LED, and swirling Core plasma (`emissiveStrength = 2.6`) |

---

## Axis Convention

- **Building convention** per `BRIEF.md`:
  - **Blender authoring space**: `+Z` up, metres, footprint centred on `(0, 0, 0)`, bottom resting flush at `Z = 0.000 m`, front (**maintenance hatch**) facing **`-Y`**.
  - **glTF 2.0 binary (`MechShieldPylon.glb`)**: exported with Blender's default glTF exporter (`export_yup=True`), writing standard **`+Y` up** glTF coordinates for direct Unreal Engine 5.8 import.

---

## Animations (30 fps, NLA Tracks Embedded in GLB)

All three actions are authored as multi-object Blender 5.2 Slotted Actions pushed to NLA tracks and verified upon GLB re-import:

| Action Name | Length | Frames (30 fps) | Playback | Description |
| --- | ---: | ---: | --- | --- |
| `Idle` | **8.0 s** | `0 – 240` | Seamless loop | `Crown` rotates a continuous linear `360°` about its vertical axis (`0°, 90°, 180°, 270°, 360°` for constant-speed quaternion SLERP); `Core` pulses smoothly `1.0 → 1.08 → 1.0` every `2.0 s` (4 cycles); `Vane1..3` held open at `0°`. |
| `PowerUp` | **2.5 s** | `0 – 75` | Plays once | `Vane1..3` fold out mechanically from folded-in stowed pose (`-27°`, pointing up tightly along the spine) to open (`0°`); `Crown` spins up smoothly from `0°/s` to `45°/s` matching `Idle`; `Core` grows from `0.2` to `1.0` scale. |
| `Overload` | **3.0 s** | `0 – 90` | Plays once | `Core` flickers rapidly (`1.0 / 1.25 / 0.7` jitter); `Crown` surges fast then violently shudders to a stop; `Vane1..3` sag and droop `+25°` outward/downward with damped mechanical bounce. |

---

## Delivered Previews & Media

All renders were generated by **re-importing `MechShieldPylon.glb` into a fresh Blender 5.2 Cycles scene** (neutral grey studio, soft 3-point key/fill/rim + HDRI-ish studio sky dome):

- `preview_front.png` — Front (`-Y` maintenance hatch) view, 1600 × 1200
- `preview_side.png` — Side (`+X`) profile view, 1600 × 1200
- `preview_34.png` — Three-quarter hero view from above-front, 1600 × 1200
- `preview_close.png` — Detail close-up on Crown, heat-blued metal, focusing fins, and Core, 1600 × 1200
- `preview_scale.png` — Real-world scale check alongside a plain 1.80 m grey human silhouette, 1600 × 1200
- `contact_sheet.jpg` — 2 × 3 grid combining all five previews + spec card (2400 × 1200, JPEG quality 85)
- `preview_anim.gif` — Looping 800 × 600 three-quarter animation showing `PowerUp` (2.5 s) transitioning seamlessly into 4.0 s of `Idle` (33 frames at 0.2 s/frame)

---

## Reproducible Build Pipeline

All build scripts are retained in this folder so the asset can be remade from scratch via `python build_all.py` (using Blender 5.2 in background mode `blender -b --factory-startup -P <script>.py` and Python with `numpy` / `Pillow`):

1. `build_geometry.py` — Parametric `bmesh` modelling, Weighted Normals, shared non-overlapping UV0 packing, topology validation
2. `bake_utility_maps.py` — Cycles GPU baking of 2K position, world normal, material zone ID, curvature/AO, and OpenGL `+Y` tangent-space normal map
3. `generate_textures.py` — Vectorized 3D seamless PBR synthesis of BaseColor, ORM, Emissive, and finalized Normal maps
4. `assemble_and_export.py` — Single-material node graph with `glTF Material Output` ORM packing, 30 fps NLA animation authoring, default GLB export & header validation
5. `render_previews.py` & `render_anim.py` — Fresh-scene GLB re-import studio renders (stills + animation frames)
6. `make_contact_and_gif.py` — Contact sheet & animated GIF assembly + playback verification

---

## Status / Unfinished Items

None — every mesh, texture, animation, preview, contact sheet, and animated GIF specified in `BRIEF.md` is complete, verified against the re-imported GLB, and refined through a full art-director self-critique improvement pass (upgrading vane spline & crown ring smoothness, calibrating PBR gunmetal/charcoal albedos and cyan AgX emissive saturation, fixing normal-map buffer extraction and micro-bump smoothness, and perfecting studio framing).
