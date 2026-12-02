# Mech_Scorcher — Rim3D Codex Asset

Original game-ready, photoreal, rigged and animated mechanical creature asset for **Rim3D** (Unreal Engine 5.8).  
**Role:** Remnant Scorcher — a squat, heavy four-legged autonomous flamethrower combat robot (~60 kg) built to scuttle into close range and spray fire.

---

## Asset Summary

- **Final Rest-Pose Dimensions (metres):**
  - **Width (X):** `1.118 m` (`[-0.558, +0.560]`)
  - **Length (Y):** `1.343 m` (`[-0.841, +0.502]`)
  - **Height (Z):** `1.100 m` (`[0.000, +1.100]`, top of tank valve wheels)
- **Geometry:**
  - Single skinned mesh object (`Mech_Scorcher`) parented to `Armature` (Armature modifier).
  - **Triangle Count:** `29,788` tris (within `40,000` triangle budget).
  - **Topology:** `0` n-gons, consistent outward normals, clean non-overlapping `UV0`, applied transforms (`scale = 1.0`), max 4 bone influences per vertex (rigid 100% single-bone weights on hard-surface plates/tanks/legs; smooth 2-bone blend on flexible braided fuel hoses).
  - No shape keys, no runtime constraints, no drivers, no IK bones in export.
- **Materials:** 1 material (`M_Mech_Scorcher`), all 4 textures embedded in `Mech_Scorcher.glb`.

---

## Axis Convention & Origin

- **Blender authoring space:** Right-handed, metres, **facing `-Y`**, **`+Z` up**, **`+X` right**.
- **glTF 2.0 export (`Mech_Scorcher.glb`):** Exported with Blender's default glTF exporter (`export_yup = True`), so the GLB is **Y-up** with the mech **facing `+Z` forward** (`+Y` up, `-X` right).
- **Origin & Root Pivot:** Both the mesh origin and `Root` bone sit at `(0.0, 0.0, 0.0)` on the ground directly beneath the body centre, with all four three-toed feet resting flat on `z = 0.000`.

---

## Textures (2048 × 2048, Embedded in GLB)

| File | Color Space | Channels / Purpose |
| :--- | :--- | :--- |
| `Mech_Scorcher_BaseColor.png` | sRGB | Pure PBR albedo (no baked lighting, shadows, or AO). Soot-blackened dark olive & gunmetal armor, faded orange warning panels, hazard-striped pressurized tanks with vertical oil/fuel stains, rainbow heat-blued flamer barrel & carbon-sooted nozzle, braided steel hoses, pressure gauge dials, red valve handwheels, chipped bare metal edges, frontier mud on feet/lower shins. |
| `Mech_Scorcher_Normal.png` | Non-Color | OpenGL (`+Y`) tangent-space normal map: weld seams, blistered scorched paint, braided steel wire weave, paint-chip edge steps, rubber foot treads, cast/brushed metal micro-grain. |
| `Mech_Scorcher_ORM.png` | Non-Color | Packed `R = Ambient Occlusion` (wired via `glTF Material Output` Occlusion), `G = Roughness`, `B = Metallic`. |
| `Mech_Scorcher_Emissive.png` | sRGB | Orange-amber horizontal visor slit, glowing targeting lens optic, vivid blue-white pilot flame core, faint warm orange-red ignition coil glow. |

---

## Rig & Bone Hierarchy (20 Bones)

Full exact coordinates are also exported in `rig.json` (Blender axes, metres).

| Bone | Parent | Head (X, Y, Z) m | Tail (X, Y, Z) m | Gameplay / Role |
| :--- | :--- | :--- | :--- | :--- |
| `Root` | *(none)* | `(0.000, 0.000, 0.000)` | `(0.000, -0.250, 0.000)` | Ground root under body centre |
| `Body` | `Root` | `(0.000, 0.040, 0.540)` | `(0.000, -0.200, 0.540)` | Main armoured hull, chassis, tank cradle, roll-cage |
| `Head` | `Body` | `(0.000, -0.290, 0.650)` | `(0.000, -0.520, 0.640)` | Low armoured head, visor slit, targeting lens, antenna |
| `TurretYaw` | `Body` | `(0.000, -0.270, 0.445)` | `(0.000, -0.270, 0.345)` | Under-head flamer turret yaw swivel yoke |
| `Flamer` | `TurretYaw` | `(0.000, -0.330, 0.380)` | `(0.000, -0.820, 0.380)` | Flamethrower pitch pivot, heat-shielded barrel, coil, pilot cup |
| `Muzzle` | `Flamer` | `(0.000, -0.825, 0.380)` | `(0.000, -0.945, 0.380)` | End bone at nozzle tip pointing straight out (`-Y`) for fire VFX spawn |
| `TankL` | `Body` | `(-0.185, 0.120, 0.895)` | `(-0.185, -0.180, 0.905)` | Left pressurized fuel tank + valve wheel + gauge (rigid, detachable) |
| `TankR` | `Body` | `(0.185, 0.120, 0.895)` | `(0.185, -0.180, 0.905)` | Right pressurized fuel tank + valve wheel + gauge (rigid, detachable) |
| `ThighFL` | `Body` | `(-0.265, -0.195, 0.505)` | `(-0.375, -0.025, 0.335)` | Front-left reverse-jointed thigh |
| `ShinFL` | `ThighFL` | `(-0.375, -0.025, 0.335)` | `(-0.385, -0.295, 0.082)` | Front-left stamping shin greave |
| `FootFL` | `ShinFL` | `(-0.385, -0.295, 0.082)` | `(-0.385, -0.435, 0.030)` | Front-left wide three-toed foot |
| `ThighFR` | `Body` | `(0.265, -0.195, 0.505)` | `(0.375, -0.025, 0.335)` | Front-right reverse-jointed thigh |
| `ShinFR` | `ThighFR` | `(0.375, -0.025, 0.335)` | `(0.385, -0.295, 0.082)` | Front-right stamping shin greave |
| `FootFR` | `ShinFR` | `(0.385, -0.295, 0.082)` | `(0.385, -0.435, 0.030)` | Front-right wide three-toed foot |
| `ThighBL` | `Body` | `(-0.265, 0.220, 0.505)` | `(-0.485, 0.235, 0.435)` | Rear-left splayed thigh |
| `ShinBL` | `ThighBL` | `(-0.485, 0.235, 0.435)` | `(-0.425, 0.375, 0.082)` | Rear-left bracing shin |
| `FootBL` | `ShinBL` | `(-0.425, 0.375, 0.082)` | `(-0.455, 0.485, 0.030)` | Rear-left wide three-toed foot |
| `ThighBR` | `Body` | `(0.265, 0.220, 0.505)` | `(0.485, 0.235, 0.435)` | Rear-right splayed thigh |
| `ShinBR` | `ThighBR` | `(0.485, 0.235, 0.435)` | `(0.425, 0.375, 0.082)` | Rear-right bracing shin |
| `FootBR` | `ShinBR` | `(0.425, 0.375, 0.082)` | `(0.455, 0.485, 0.030)` | Rear-right wide three-toed foot |

---

## Animations (8 Actions, 30 fps, Baked NLA Tracks)

All actions were verified by re-importing `Mech_Scorcher.glb` into a fresh Blender scene. `Walk` and `Run` are authored **in place** (`Root` stationary) with analytical 2-bone IK foot contact velocity matched strictly to the target ground speed (zero foot sliding).

| Action | Frames (30 fps) | Duration | Loop | Speed / Stride Length | Description |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `Idle` | `0..120` | `4.000 s` | Seamless | In place | Heavy hydraulic breathing/sway, head sensor scan, subtle turret micro-tracking, tank hum |
| `Walk` | `0..14` | `0.467 s` | Seamless | **1.5 m/s** (`0.700 m` stride/cycle) | Diagonal scuttling trot (`FL+BR` / `FR+BL`, 52% stance duty factor) |
| `Run` | `0..8` | `0.267 s` | Seamless | **4.5 m/s** (`1.200 m` stride/cycle) | Fast crouched skittering charge, flamer held steady forward |
| `Aim` | `0..30` | `1.000 s` | Seamless | In place | Alert combat crouch, flamer levelled forward with crisp stepped servo micro-corrections |
| `Shoot` | `0..30` | `1.000 s` | Seamless | In place | Low braced firing stance, flamer sweeping `±16°` side-to-side with high-frequency recoil judder |
| `Attack` | `0..27` | `0.900 s` | One-shot (Idle→Idle) | In place | Rearing double stamp with both front legs while rear splayed legs anchor solidly on `z = 0` |
| `Hit` | `0..12` | `0.400 s` | One-shot (Idle→Idle) | In place | Sharp impact flinch with damped mechanical recovery |
| `Death` | `0..45` | `1.500 s` | One-shot (held) | In place | Servo-failure spasm and full collapse; legs splay outward and hull rests dead still with all vertices `z >= 0.003 m` |

---

## Delivered Files

- **Asset & Rig:** `Mech_Scorcher.glb`, `rig.json`
- **Textures (2048×2048):** `Mech_Scorcher_BaseColor.png`, `Mech_Scorcher_Normal.png`, `Mech_Scorcher_ORM.png`, `Mech_Scorcher_Emissive.png`
- **Previews & Media:** `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, `preview_scale.png`, `contact_sheet.jpg`, `preview_anim.gif`
- **Reproducible Build Pipeline Scripts:**
  1. `build_mech_scorcher.py` — procedural hard-surface mesh, rig, UV packing, `rig.json`, and 2048 geometry/AO bakes (`blender -b --factory-startup -P build_mech_scorcher.py`)
  2. `generate_textures.py` — vectorized 2048 PBR + Emissive texture synthesis (`python generate_textures.py`)
  3. `animate_and_export.py` — single glTF PBR material setup, analytical IK animation baker (8 actions), and GLB export (`blender -b --factory-startup -P animate_and_export.py`)
  4. `render_previews.py` — fresh-scene GLB re-import verification, Cycles 1600×1200 studio renders, and 800×600 animation frames (`blender -b --factory-startup -P render_previews.py`)
  5. `assemble_media.py` — builds `contact_sheet.jpg` and labelled `preview_anim.gif` (`python assemble_media.py`)

---

## Status / Unfinished Items

All brief requirements — including modeling, rigging, all 8 animations (`Idle`, `Walk`, `Run`, `Aim`, `Shoot`, `Attack`, `Hit`, `Death`), 2048 PBR + Emissive textures, `Mech_Scorcher.glb` re-import verification, `rig.json`, all five 1600×1200 studio previews, `contact_sheet.jpg`, `preview_anim.gif`, and a full self-critique visual improvement pass — are complete. Nothing is unfinished.
