# BiosculpterPod — Rim3D Game Asset

Photoreal, game-ready **BiosculpterPod** asset crafted for **Rim3D** (Unreal Engine 5.8, tropical frontier setting, year 6650). Features a sculpted off-white ceramic and pale grey-green composite reclining seed-bathtub hull, heavy machined steel base with recessed cooling louvers, anti-slip front step with chipped hazard trim, armored cable trunks, field-repaired riveted flank panel, curved smoky green-tinted glass canopy with subtle fingerprints, padded reclining couch with head cradle, misty amber-green nutrient fluid floor glow, six articulated nanite emitter arms, cantilevered curved glowing touch panel (abstract glyphs only, no readable text), and a rear pressurized nutrient tank with visible fluid level sight window and three thick corrugated hoses.

---

## Final Dimensions & Axis Convention
- **Final Size (closed rest pose)**: `1.880 m (X) × 2.897 m (Y) × 1.475 m (Z)` (2 × 3 cell footprint, ~1.9 × 2.9 m, ~1.5 m tall)
- **Bounding Box (Blender metres)**:
  - Min: `(-0.965, -1.456, 0.000)`
  - Max: `(+0.915, +1.441, +1.475)`
- **Axis Convention**: Building convention
  - Footprint centred on the origin `(0, 0, 0)` with feet grounded cleanly at `z = 0.000 m`
  - Long axis along **Y**; **head / rear nutrient tank** toward **+Y**; **front access step** toward **-Y**
  - Authored in Blender with **+Z up**, metres, applied transforms (`scale = 1.0`), exported to `BiosculpterPod.glb` with Blender 5.2's glTF 2.0 exporter at **default settings** (`export_yup = True`, standard glTF +Y up).

---

## Geometry & Triangle Count
- **Total Triangles**: **21,850 tris** (budget: 25,000 tris)
- **N-gons**: `0` (strictly quads & triangles, consistent outward normals, non-overlapping UV0)
- **Materials**: `2` (`M_BiosculpterPod_Main` opaque PBR + Emissive; `M_BiosculpterPod_Glass` alpha-blended smoky glass + emissive nutrient fluid & sight window)

### Separate Parts & Pivots (Blender World Coordinates, Metres)
| Object Name | Type | Triangles | Pivot / Origin `(X, Y, Z)` | Role / Movement |
|---|---|---:|---|---|
| `Body` | Mesh | 15,010 | `(0.000, 0.000, 0.000)` | Machined base, cooling louvers, front step, cable trunks, sculpted ceramic/sage hull, riveted repair panel, padded couch & head cradle, rear tank & sight window, 3 hoses, control column pedestal |
| `Canopy` | Mesh | 3,118 | `(0.000, +0.880, +0.960)` | Smoky green-tinted glass dome, perimeter frame, arch ribs, front latch handle, forged rear hinge forks; hinges upward `~70°` (`-70°` around local X) cleanly clearing rear tank |
| `Arms` | Empty | — | `(0.000, 0.000, 0.000)` | Parent group for the six emitter arms |
| `Arm1` | Mesh | 408 | `(-0.520, +0.480, +0.870)` | Head-left articulated nanite emitter arm (shoulder rim hinge) |
| `Arm2` | Mesh | 408 | `(-0.560, +0.020, +0.850)` | Torso-left articulated nanite emitter arm (shoulder rim hinge) |
| `Arm3` | Mesh | 408 | `(-0.470, -0.440, +0.820)` | Legs-left articulated nanite emitter arm (shoulder rim hinge) |
| `Arm4` | Mesh | 408 | `(+0.520, +0.480, +0.870)` | Head-right articulated nanite emitter arm (shoulder rim hinge) |
| `Arm5` | Mesh | 408 | `(+0.560, +0.020, +0.850)` | Torso-right articulated nanite emitter arm (shoulder rim hinge) |
| `Arm6` | Mesh | 408 | `(+0.470, -0.440, +0.820)` | Legs-right articulated nanite emitter arm (shoulder rim hinge) |
| `Glow` | Mesh | 240 | `(0.000, -0.030, +0.500)` | Misty amber-green nutrient fluid glow strip along tub floor |
| `Panel` | Mesh | 1,034 | `(-0.780, -0.520, +1.060)` | Curved medical touch console with abstract glowing glyphs, bevelled buttons, status LEDs, grab bar (pivots at swivel neck joint) |
| `Sleep` | Empty | — | `(0.000, 0.000, +0.560)` | Colonist lying spot on the reclining couch |

---

## Animations (Embedded in `BiosculpterPod.glb`, 30 fps)
| Action Name | Duration | Frames (30 fps) | Behavior |
|---|---:|---:|---|
| `Idle` | 6.0 s (loop) | `0–180` | Canopy closed, `Glow` breathes slowly, `Arm1`–`Arm6` rest tucked with gentle micro-hover |
| `Working` | 6.0 s (loop) | `0–180` | Canopy closed, `Arm1`–`Arm6` sweep back and forth over the couch in a phase-shifted travelling wave, `Glow` rises & pulses rhythmically |
| `Open` | 2.0 s (one-shot) | `0–60` | `Canopy` swings smoothly up `70°`, `Arm1`–`Arm6` fold neatly outward along the rim, `Glow` settles to standby |
| `Close` | 2.0 s (one-shot) | `0–60` | Exact smooth reverse of `Open` |

---

## PBR Texture List (2048 × 2048, Embedded in GLB & Saved in Folder)
All textures are 100% procedurally authored via Python (`numpy` / `Pillow`), with Cycles-baked geometric Ambient Occlusion combined into `Main_ORM` (Red channel). `BaseColor` contains **unlit albedo only** (no baked lighting or AO). Normal maps are **OpenGL (+Y)**.

1. **`M_BiosculpterPod_Main`** (Opaque PBR + Emissive)
   - `BiosculpterPod_Main_BaseColor.png` — 2048×2048 sRGB unlit albedo
   - `BiosculpterPod_Main_Normal.png` — 2048×2048 OpenGL (+Y) tangent-space normal
   - `BiosculpterPod_Main_ORM.png` — 2048×2048 linear packed (`R` = Cycles geo + micro AO, `G` = Roughness, `B` = Metallic)
   - `BiosculpterPod_Main_Emissive.png` — 2048×2048 sRGB (touch panel abstract glyphs, emitter tips, status LEDs, subtle dial backlight)
2. **`M_BiosculpterPod_Glass`** (Alpha-blended smoky glass + glowing nutrient fluid)
   - `BiosculpterPod_Glass_BaseColor.png` — 2048×2048 sRGB RGBA (smoky green canopy glass + fingerprints, nutrient fluid, tank sight window with meniscus & ticks)
   - `BiosculpterPod_Glass_Normal.png` — 2048×2048 OpenGL (+Y) tangent-space normal
   - `BiosculpterPod_Glass_ORM.png` — 2048×2048 linear packed (`R` = AO, `G` = Roughness with oily finger smudges & edge haze, `B` = Metallic)
   - `BiosculpterPod_Glass_Emissive.png` — 2048×2048 sRGB (black on canopy glass; luminous misty amber-green on `Glow` fluid strip & rear tank fluid column)

---

## Previews & Media
- `preview_front.png` (1600×1200) — Front view (`-Y`) from re-imported GLB
- `preview_side.png` (1600×1200) — Side view (`+X`, showing riveted repaired patch panel, louvers, hose, rear tank)
- `preview_34.png` (1600×1200) — Hero three-quarter above-front view
- `preview_open.png` (1600×1200) — Canopy open `~70°` with emitter arms folded away
- `preview_close.png` (1600×1200) — Detail close-up on curved touch panel, canopy glass, emitter arms & fluid glow
- `preview_scale.png` (1600×1200) — Scale reference beside a plain `1.80 m` grey human silhouette
- `contact_sheet.jpg` (2388×1206, JPEG Q85) — All six previews in a labelled 2×3 grid
- `preview_anim.gif` (800×600) — Labelled playback of `Idle`, `Working`, `Open`, and `Close`

---

## Rebuilding from Scratch
```powershell
python generate_textures.py
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup -P build_biosculpter_pod.py
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup -P render_previews.py
python compose_media.py
```

---

## Status / Notes
- All required deliverables, animations, previews, contact sheet, and self-critique polish pass are complete; nothing is unfinished.
- To ensure 100% compatibility with Unreal Engine 5.8 and standard glTF 2.0 default export settings (without relying on `KHR_animation_pointer`), `Glow` breathing/pulsing in `Idle` and `Working` is authored via smooth transform/scale breathing on the `Glow` mesh; UE5 material instances can optionally drive additional scalar emissive pulsing on `M_BiosculpterPod_Glass`.
