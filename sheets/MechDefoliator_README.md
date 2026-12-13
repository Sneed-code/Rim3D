# MechDefoliator

Photoreal, game-ready 3D mechanoid building asset for **Rim3D** (Unreal Engine 5.8).  
Original alien-industrial mechanoid design: a squat four-legged armoured chemical defoliator mounted on a reinforced octagonal pad with dead brown plant matter tangled around its feet, twin ribbed pressure tanks with glowing sickly yellow-green armoured sight glasses, braided flexible hoses and rigid manifold pipes, a front reciprocating pump block with a sliding chrome piston, a tall ribbed central mast, and a rotating sprayer turret with four articulated atomizer nozzle arms.

---

## Final Dimensions & Scale

- **Dimensions (X × Y × Z)**: `2.007 m × 1.885 m × 2.802 m` (2 × 2 cell footprint, ~2.80 m tall)
- **World Bounds (Blender rest pose)**:
  - `min`: `(-1.004, -0.943, 0.000) m`
  - `max`: `(+1.004, +0.943, 2.802) m`
- **Scale check**: Verified alongside a 1.80 m reference human silhouette in `preview_scale.png`.

---

## Geometry & Triangle Count

- **Total Triangles**: **23,712** (budget: 24,000 tris)
- **N-gons**: `0` (all quads and triangles)
- **UVs**: Single clean, non-overlapping unified UV0 atlas (`UVMap`) shared across all mesh objects
- **Materials**: `1` unified PBR material (`M_MechDefoliator`)
- **Transforms**: Scale `(1, 1, 1)` on all objects, consistent outward-facing normals, weighted hard-surface bevel normals

| Object | Type | Parent | Triangles | Pivot / Location (Local, m) | Notes |
|---|---|---|---:|---|---|
| `Base` | Mesh | None | 17,276 | `(0.000, 0.000, 0.000)` | Reinforced pad, dead plants around feet, 4 legs, central housing, 2 ribbed tanks + sight glasses, pipes/hoses, pump block, central mast |
| `Head` | Mesh | None | 2,068 | `(0.000, 0.000, 2.240)` | Rotating sprayer turret hub; pivots about vertical Z axis through origin at head height |
| `Piston` | Mesh | None | 576 | `(0.000, -0.710, 0.680)` | Front reciprocating pump rod & crosshead; pivot at rod bottom, slides along local +Z |
| `Arm1` | Mesh | `Head` | 948 | `(0.192, -0.192, 0.240)` | Front-right (`-45°`) nozzle arm; pivot at root hinge, tilts/folds about local Y |
| `Arm2` | Mesh | `Head` | 948 | `(-0.192, -0.192, 0.240)` | Front-left (`-135°`) nozzle arm; pivot at root hinge, tilts/folds about local Y |
| `Arm3` | Mesh | `Head` | 948 | `(-0.192, +0.192, 0.240)` | Rear-left (`+135°`) nozzle arm; pivot at root hinge, tilts/folds about local Y |
| `Arm4` | Mesh | `Head` | 948 | `(+0.192, +0.192, 0.240)` | Rear-right (`+45°`) nozzle arm; pivot at root hinge, tilts/folds about local Y |
| `Nozzle1` | Empty | `Arm1` | — | `(0.720, 0.000, 0.000)` | Mist emission socket at tip of `Arm1` |
| `Nozzle2` | Empty | `Arm2` | — | `(0.720, 0.000, 0.000)` | Mist emission socket at tip of `Arm2` |
| `Nozzle3` | Empty | `Arm3` | — | `(0.720, 0.000, 0.000)` | Mist emission socket at tip of `Arm3` |
| `Nozzle4` | Empty | `Arm4` | — | `(0.720, 0.000, 0.000)` | Mist emission socket at tip of `Arm4` |

---

## Textures (2048 × 2048 PBR, Embedded in `MechDefoliator.glb`)

All textures are procedurally synthesized from lossless float32 Cycles OptiX geometric bakes (zero downloaded textures, zero baked lighting/shadows/AO in BaseColor):

- **`MechDefoliator_BaseColor.png`** (2048×2048, sRGB): Pure albedo — dark gunmetal steel, olive-grey mechanoid armour plates, worn 45° yellow/black hazard chevrons, slate-steel chemical tanks, toxic yellow-green sight-glass fluid + meniscus + graduation ticks, tarnished brass with verdigris, braided dark rubber hoses, chrome piston rod, chipped bare-steel bevel edges, vertical sickly yellow-green chemical corrosion streaks, light crevice rust, ground mud splatter, and dead brown foliage.
- **`MechDefoliator_Normal.png`** (2048×2048, Linear, OpenGL `+Y`): Tangent-space normal map with machined metal grain, recessed panel seam grooves and rivet dimples, diamond knurling on nozzle collars/vents, woven hose braid, chipped-paint height steps, pitted chemical corrosion, and fibrous dead plant bark.
- **`MechDefoliator_ORM.png`** (2048×2048, Linear): Channel-packed PBR map connected via Blender's `glTF Material Output` (`Occlusion`) + `Principled BSDF`:
  - **R** = Ambient Occlusion (group-isolated Cycles bake so moving `Head`/`Arms` and sliding `Piston` carry clean self-AO)
  - **G** = Roughness
  - **B** = Metallic
- **`MechDefoliator_Emissive.png`** (2048×2048, sRGB): Glowing sickly yellow-green sight glass fluid (with bubbles, meniscus highlight, etched ticks, and glass edge grime) plus recessed toxic-green and amber status LEDs.

---

## Axis Convention

- **Blender authoring space**: Building convention — `+Z` up, footprint centred on `(0, 0, 0)`, bottom resting strictly at `Z = 0.000 m`, front (pump block & piston) facing **`-Y`**.
- **glTF binary (`MechDefoliator.glb`)**: Exported with Blender 5.2's glTF 2.0 exporter at **default settings** (`export_yup=True`, writing Y-up per the glTF 2.0 specification with all textures and NLA animations embedded).

---

## Animations (30 fps, NLA Tracks Exported in `MechDefoliator.glb`)

All three actions animate `Head`, `Piston`, and `Arm1`..`Arm4` (with `Nozzle1`..`Nozzle4` inheriting exact arm-tip motion):

| Action | Duration | Frames (30 fps) | Looping | Motion Description |
|---|---:|---:|---|---|
| **`Idle`** | `10.0 s` | `0–300` (300 frames) | Yes (seamless) | `Head` rotates `360°` linearly about vertical Z (`key_end = key_start + 360°`). `Piston` strokes `12 cm` (`0.00 → +0.12 → 0.00 m`) smoothly for 7 exact sinusoidal cycles (`~1.43 s` per stroke, tuned from `1.5 s` so `10.0 s` loops with zero snap). `Arm1`..`Arm4` hold at `0°` rest. |
| **`Spray`** | `4.0 s` | `0–120` (120 frames) | Yes (seamless) | `Head` rotates `360°` linearly in `4.0 s`. `Piston` strokes `12 cm` up and back every `0.5 s` (exact 8 cycles in `4.0 s`). `Arm1`..`Arm4` tilt **down `15°`** about their root pivots. |
| **`Shutdown`** | `2.0 s` | `0–60` (60 frames) | No (once) | `Head` smoothly decelerates to a stop (`0° → 95°` cubic ease-out). `Piston` sinks smoothly from active mid-stroke down to its lowest mechanical stop (`-0.05 m` onto the gland bumper). `Arm1`..`Arm4` fold **up `30°`** smoothly about their root pivots. |

---

## Deliverables Included

- `MechDefoliator.glb` — Final game-ready glTF 2.0 binary with embedded textures and 3 animations
- `MechDefoliator.blend` — Final textured Blender 5.2 scene
- `MechDefoliator_BaseColor.png`, `MechDefoliator_Normal.png`, `MechDefoliator_ORM.png`, `MechDefoliator_Emissive.png` — 2048×2048 PBR texture set
- `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, `preview_scale.png` — 1600×1200 Cycles studio renders from the re-imported GLB
- `contact_sheet.jpg` — 2×3 contact sheet (`2400×1200`, JPEG quality 85)
- `preview_anim.gif` — Looping `800×600` three-quarter preview (`4 s Idle` followed by `4 s Spray`, `0.2 s` per frame / 40 frames)
- Build scripts to remake the asset from scratch:
  1. `build_mech_defoliator.py` — Parametric 3D modeling, unified UV0 unwrap/packing, 30 fps Slotted Actions + NLA tracks, and float32 Cycles OptiX utility baking
  2. `generate_textures.py` — Procedural 2048×2048 PBR texture synthesis (NumPy + Pillow)
  3. `export_and_render.py` — PBR material binding, default-settings GLB export, fresh-scene GLB re-import verification, and studio + animation rendering
  4. `make_sheets.py` — Contact sheet and looping GIF assembly

### Rebuilding from Scratch

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup -P build_mech_defoliator.py
python generate_textures.py
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup -P export_and_render.py
python make_sheets.py
```

---

## Unfinished Items / Notes

- None — all deliverables, animations, texture maps, previews, contact sheet, looping animation GIF, and self-critique refinement passes are complete and verified against the re-imported `MechDefoliator.glb`.
