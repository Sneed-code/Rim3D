# Mech_HunterDrone

Game-ready, photorealistic, rigged & animated **Remnant hunter-killer kamikaze quadcopter drone** for Rim3D (Unreal Engine 5.8). Built from rugged industrial and scavenged spacer components: angular dark-grey composite core with bolted faded-sand armour plates, four X-arms with external phase cables and brushless copper-wound motor pods, four two-blade twisted carbon-fiber rotors inside thin circular prop guards, four braced landing skid feet, a gimballed nose optical sensor ball with a crimson red eye and blinking status LED, a top-strapped battery pack, two stubby antennas, and an under-slung taped IED high-explosive warhead with detonator box, blinking red LED, routed wires, and forward-down contact fuse probe.

---

## Dimensions & Mesh Stats (Verified from Re-imported GLB)

- **Overall Size (X, Y, Z)**: `0.7843 m × 0.7505 m × 0.3040 m` (outer prop-guard bumpers & antenna tip)
- **Rotor-Tip Span**: `0.7460 m` across rotor tips (`0.310 m` diameter per two-blade rotor)
- **Rest Bounds (Blender)**: `min = (-0.3921, -0.3753, 0.0000) m`, `max = (+0.3921, +0.3753, +0.3040) m`
- **Triangle Count**: **17,622 tris** (budget: 18,000 tris)
- **N-gons**: `0`
- **Mesh Object**: `Mech_HunterDrone` (single skinned mesh parented to `Armature`, max 1 bone influence per vertex, applied transforms, scale `1.0`, clean non-overlapping UV0)
- **Materials**: `1` (`M_Mech_HunterDrone`)

---

## Axis Convention

- **Blender Authoring Space**: Right-handed, **+Z up**, **-Y forward** (nose sensor turret & IED contact fuse probe face `-Y`), **+X left**, **-X right**. Units in **metres**.
- **Origin & Rest Pose**: Origin `(0, 0, 0)` and `Root` bone sit on the ground plane (`z = 0.000 m`) directly under the drone's centre. In the rest pose, all four landing skid pads rest flat on `z = 0.000 m` (the game lifts the drone into flight).
- **glTF 2.0 Export (`Mech_HunterDrone.glb`)**: Exported with Blender's default glTF settings (`+Y up` enabled), which maps Blender `-Y` forward to glTF `+Z` forward, with all textures embedded and all 6 actions exported as glTF animations via NLA tracks.

---

## Textures (2048 × 2048, Embedded in GLB & Delivered Separately)

All textures are procedurally synthesized in 2048×2048 using 32-bit float Cycles geometry utility bakes and seamless 3D volumetric weathering (no downloaded textures, no baked lighting/shadows/AO in BaseColor).

| File | Resolution | Color Space | Channels / Notes |
|---|---|---|---|
| `Mech_HunterDrone_BaseColor.png` | 2048×2048 | sRGB | Pure unlit albedo (dark composite, chipped faded sand paint, gunmetal steel, rust, copper/brass, woven carbon, olive warhead, silvery-grey duct tape, mud splashes, oil grime, hazard stripes) |
| `Mech_HunterDrone_Normal.png` | 2048×2048 | Non-Color (Linear) | Tangent-space OpenGL (`+Y`) micro-detail normal map (panel grooves, paint-chip ledges, carbon 2×2 twill weave, duct-tape cloth mesh & wrinkles, nylon weave, copper coil grooves, brushed metal, mud crust) |
| `Mech_HunterDrone_ORM.png` | 2048×2048 | Non-Color (Linear) | Packed PBR: **R** = Raytraced Ambient Occlusion, **G** = Roughness, **B** = Metallic |
| `Mech_HunterDrone_Emissive.png` | 2048×2048 | sRGB | Crimson-red emissive mask for the nose optical sensor eye, brow/rear status LEDs, and IED detonator LED |

---

## Rig Hierarchy & Bone Pivots

Single `Armature` with 8 bones. Every bone is oriented with its local axes aligned to world XYZ (`+Z` up), so spinning `Rotor1`..`Rotor4` about their own local Z axis spins each propeller cleanly around its vertical motor shaft. No shape keys, constraints, or drivers remain in the export.

| Bone | Parent | Pivot in Blender `(X, Y, Z)` (m) | Role / Weighting |
|---|---|---|---|
| `Root` | *(none)* | `(0.0000, 0.0000, 0.0000)` | Ground root under drone centre; static in-place during all actions |
| `Body` | `Root` | `(0.0000, 0.0000, 0.1600)` | Central chassis, armour plates, X-arms, motors, prop guards, skids, battery, antennas, gimbal shroud, belly IED clamp (rigid 100%) |
| `Rotor1` | `Body` | `(-0.2180, -0.2020, 0.1980)` | Front-Right two-blade carbon rotor, CW spin around local Z (rigid 100%) |
| `Rotor2` | `Body` | `(+0.2180, -0.2020, 0.1980)` | Front-Left two-blade carbon rotor, CCW spin around local Z (rigid 100%) |
| `Rotor3` | `Body` | `(+0.2180, +0.2020, 0.1980)` | Rear-Left two-blade carbon rotor, CW spin around local Z (rigid 100%) |
| `Rotor4` | `Body` | `(-0.2180, +0.2020, 0.1980)` | Rear-Right two-blade carbon rotor, CCW spin around local Z (rigid 100%) |
| `Eye` | `Body` | `(0.0000, -0.1550, 0.1480)` | Nose optical sensor turret ball with crimson red eye (rigid 100%) |
| `Charge` | `Body` | `(0.0000, +0.0050, 0.0720)` | Under-slung taped IED warhead, detonator box, wires, and contact fuse probe (rigid 100%; detaches cleanly on death) |

---

## Animations (30 fps, In-Place, Exported in GLB)

- **Cruise (`Walk`) Flight Speed**: `6 m/s`
- **Pursuit (`Run`) Flight Speed**: `12 m/s`

| Action | Frames (30 fps) | Length | Loop | Description |
|---|---|---|---|---|
| `Idle` | `0–60` | `2.0 s` | Seamless | Gentle hover bob and drift, `Eye` scanning, rotors spin 6 full turns |
| `Walk` | `0–30` | `1.0 s` | Seamless | Forward cruise tilted nose-down `10°`, `Eye` level-compensated, rotors spin 5 full turns |
| `Run` | `0–30` | `1.0 s` | Seamless | High-speed pursuit tilted nose-down `25°`, rotors spin 8 full turns |
| `Attack` | `0–24` | `0.8 s` | One-shot (starts/ends in Idle) | Terminal kamikaze dive: surges, pitches nose-down `60°`, plunges forward-down, recovers to Idle |
| `Hit` | `0–12` | `0.4 s` | One-shot (starts/ends in Idle) | Ballistic knockback recoil wobble with rotor stutter and damped recovery |
| `Death` | `0–45` | `1.5 s` | Held on last frame | Motors fail and rotors stop, chassis tumbles and crashes onto `z = 0.0` (verified `min_z >= 0.0` on all frames), held still on frames `34–45` |

---

## Delivered Files & Reproduction

- **Asset**: `Mech_HunterDrone.glb`
- **Textures**: `Mech_HunterDrone_BaseColor.png`, `Mech_HunterDrone_Normal.png`, `Mech_HunterDrone_ORM.png`, `Mech_HunterDrone_Emissive.png`
- **Previews (rendered from fresh GLB re-import)**: `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, `preview_scale.png`, `preview_blur.png`, `contact_sheet.jpg`, `preview_anim.gif`
- **Reproducible Build Scripts**: `build_all.py` (master runner invoking `build_mesh.py`, `generate_textures.py`, `rig_and_export.py`, `render_previews.py`, `assemble_media.py`). Run `python build_all.py` in this folder to regenerate every deliverable from scratch using Blender 5.x in background mode (`blender -b --factory-startup -P ...`).

---

## Unfinished Items

None — all geometry, UVs, 2K PBR + Emissive textures, 8-bone rig, 6 actions, GLB export/re-import verification, studio previews, motion-blurred rotor render, animation GIF, contact sheet, and self-critique improvement passes are complete.
