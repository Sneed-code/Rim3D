# Mech_Tunneler (Remnant Breacher)

Hero AAA bipedal mining-mech breacher for **Rim3D** (Unreal Engine 5.8). Built as an original heavy industrial mining machine claimed and retrofitted by the Remnant: hunched gorilla-like silhouette, layered chamfered safety-yellow and Remnant gunmetal armor, exposed hydraulic rams, braided hose bundles, toothed slewing-bearing gear rings, articulated spine actuators, rear radiator grilles, dual soot-stained exhaust stacks, two smoke-pop launcher tubes, a detachable back shield projector unit (`ShieldUnit`) with glowing blue coils and three emitter prongs, a sunk-low armored head with a 1+3 cold blue-white sensor cluster and caged floodlamps, and two gigantic ~0.70 m three-fingered hardened-steel power claws with central 30 cm spinning helical rock-drill bits.

---

## Final Dimensions & Mesh Stats

- **Bounding Box (Rest Pose, metres)**:
  - **X (Width)**: `1.989 m` (`-0.995` to `+0.995` across outer forearms/claws; `~1.72 m` across shoulder pauldrons)
  - **Y (Depth)**: `1.456 m` (`-0.857` front visor/prow to `+0.599` rear shield emitter)
  - **Z (Height)**: `2.658 m` (`0.000` grounded feet treads to `~2.30 m` hunched upper back crest, `2.658 m` top shield emitter prong tip)
- **Mesh Topology**:
  - Single skinned mesh object (`Mech_Tunneler`) parented to `Armature` (Armature modifier, max 2 bone influences per vertex, rigid 100% skinning on armor/machinery plates and smooth 2-bone blending on flexible joint hoses)
  - **Triangles**: `47,732` (budget: `60,000`)
  - **Vertices**: `26,042` | **Polygons**: `28,654` | **N-gons**: `0`
  - Consistent outward normals, applied transforms (`Loc 0, Rot 0, Scale 1`), zero shape keys, zero runtime constraints/drivers.
- **UVs**: Clean non-overlapping `UV0` (`UVMap`) packed separately per material slot.

---

## Axis Convention

- **In Blender**: `+Z` up, **facing `-Y`**, Left = `+X`, Right = `-X`, units in metres. Origin `(0, 0, 0)` and `Root` bone rest directly on the ground plane (`Z = 0.000`) centered under the body.
- **In `Mech_Tunneler.glb` (glTF 2.0 default)**: Exported with Blender's default `+Y` up setting, which maps Blender's `-Y` front to **`+Z` forward** and `+Z` up to **`+Y` up**.

---

## Materials & Textures (2 Materials, 2048×2048 PNG, Embedded in GLB)

All PBR textures are generated procedurally from Cycles-baked geometric Ambient Occlusion, per-face-strip bevel Curvature, 3D Object-space Position, Object Normal, and PartID maps. **No baked lighting, shadows, or AO are painted into BaseColor.**

| Material | Texture File | Resolution | Color Space | Channels / Notes |
| --- | --- | --- | --- | --- |
| `M_MechTunneler_Armour` | `Mech_Tunneler_Armour_BaseColor.png` | 2048×2048 | sRGB | Faded safety-yellow, 45° hazard stripes, Remnant gunmetal & tactical orange retrofit plates, grime-black trim, bare-steel edge wear, rust drips, mud/dust, exhaust soot |
| `M_MechTunneler_Armour` | `Mech_Tunneler_Armour_Normal.png` | 2048×2048 | Linear (OpenGL `+Y`) | Panel seams, paint-chip step edges, scratches, ceramic ribs, mud grit |
| `M_MechTunneler_Armour` | `Mech_Tunneler_Armour_ORM.png` | 2048×2048 | Linear | `R` = Ambient Occlusion, `G` = Roughness, `B` = Metallic |
| `M_MechTunneler_Armour` | `Mech_Tunneler_Armour_Emissive.png` | 2048×2048 | sRGB | Cold blue-white head sensor cluster (1 big + 3 small), status LEDs, shield projector induction coils & emitter tips, warm-white floodlamps |
| `M_MechTunneler_Machinery` | `Mech_Tunneler_Machinery_BaseColor.png` | 2048×2048 | sRGB | Dark oiled gunmetal cast-iron chassis, mirror chrome hydraulic rods, forged hardened claw steel with bright worn edges, tungsten-carbide rock drills, braided black hoses, brass fittings, soot-stained exhausts |
| `M_MechTunneler_Machinery` | `Mech_Tunneler_Machinery_Normal.png` | 2048×2048 | Linear (OpenGL `+Y`) | Cast-iron micro-pitting, diamond braided hose weave, brushed grind marks, brass knurling, mud grit |
| `M_MechTunneler_Machinery` | `Mech_Tunneler_Machinery_ORM.png` | 2048×2048 | Linear | `R` = Ambient Occlusion, `G` = Roughness, `B` = Metallic |

---

## Skeleton & Pivots (28 Bones, Full Coordinates in `rig.json`)

| Bone | Parent | Head `(X, Y, Z)` m | Tail `(X, Y, Z)` m | Role |
| --- | --- | --- | --- | --- |
| `Root` | *(none)* | `(0.00, 0.00, 0.00)` | `(0.00, -0.30, 0.00)` | Ground root under body centre |
| `Pelvis` | `Root` | `(0.00, 0.12, 0.98)` | `(0.00, 0.10, 1.20)` | Armored hip chassis & waist bearing |
| `Spine1` | `Pelvis` | `(0.00, 0.10, 1.20)` | `(0.00, 0.04, 1.42)` | Lower exposed vertebra spine |
| `Spine2` | `Spine1` | `(0.00, 0.04, 1.42)` | `(0.00, -0.06, 1.66)` | Upper exposed vertebra spine |
| `Chest` | `Spine2` | `(0.00, -0.06, 1.66)` | `(0.00, -0.22, 2.02)` | Hunched mining torso, vents, exhausts, smoke launchers |
| `Neck` | `Chest` | `(0.00, -0.44, 1.78)` | `(0.00, -0.58, 1.80)` | Armored gimbal neck collar |
| `Head` | `Neck` | `(0.00, -0.58, 1.80)` | `(0.00, -0.84, 1.78)` | Sunk-low armored dome, visor, 1+3 blue sensors, floodlamps |
| `ShieldUnit` | `Chest` | `(0.00, 0.38, 2.04)` | `(0.00, 0.58, 2.42)` | Rigid detachable back shield projector (coils + 3 prongs) |
| `ShoulderL` / `ShoulderR` | `Chest` | `(±0.48, -0.10, 1.86)` | `(±0.72, -0.12, 1.82)` | 4-layer pauldrons & rotary shoulder gear rings |
| `UpperArmL` / `UpperArmR` | `ShoulderL/R` | `(±0.72, -0.12, 1.82)` | `(±0.76, -0.14, 1.24)` | Structural truss & twin bicep/tricep hydraulic rams |
| `ForearmL` / `ForearmR` | `UpperArmL/R` | `(±0.76, -0.14, 1.24)` | `(±0.74, -0.26, 0.68)` | Elbow gear drum, tapered gauntlet, wrist bearing collar |
| `ClawL` / `ClawR` | `ForearmL/R` | `(±0.74, -0.26, 0.68)` | `(±0.72, -0.34, 0.14)` | Rigid ~0.70 m 3-fingered hardened-steel power claw |
| `DrillL` / `DrillR` | `ClawL/R` | `(±0.74, -0.28, 0.56)` | `(±0.72, -0.34, 0.26)` | Central ~30 cm conical 3-flute rock drill (spins on local Y) |
| `ClawTipL` / `ClawTipR` | `ClawL/R` | `(±0.72, -0.35, 0.14)` | `(±0.72, -0.38, 0.02)` | Claw tip end bone for melee hit sweeps |
| `ThighL` / `ThighR` | `Pelvis` | `(±0.38, 0.12, 0.98)` | `(±0.43, -0.10, 0.56)` | Armored upper leg & knee drive hydraulic rams |
| `ShinL` / `ShinR` | `ThighL/R` | `(±0.43, -0.10, 0.56)` | `(±0.42, 0.08, 0.15)` | Knee gear drum, greave armor & ankle shock rams |
| `FootL` / `FootR` | `ShinL/R` | `(±0.42, 0.08, 0.15)` | `(±0.42, -0.10, 0.08)` | Armored foot sole & rear heel stabilizer spur |
| `ToeL` / `ToeR` | `FootL/R` | `(±0.42, -0.10, 0.08)` | `(±0.42, -0.32, 0.04)` | Splayed armored front ground-grip toes |

---

## Animations (9 Actions at 30 fps, NLA Tracks Embedded in GLB)

All locomotion cycles are animated **in place** (`Root` stationary at origin) with analytical 2-bone leg IK baked to pure FK keyframes so planted stance feet travel backward at exact ground speed with **zero foot sliding**. All melee and hit actions begin and end in the exact `Idle` frame 0 pose.

| Action | Frames (30 fps) | Duration | Type | Ground Speed / Stride per Cycle | Description |
| --- | --- | --- | --- | --- | --- |
| `Idle` | `0..120` | `4.00 s` | Seamless Loop | — | Heavy hydraulic breathing, servo sway, weight shift, sensor head scan |
| `Walk` | `0..48` | `1.60 s` | Seamless Loop (In-Place) | `0.90 m/s` / **`1.44 m`** | Heavy swaying industrial stomp with grounded foot plant |
| `Run` | `0..30` | `1.00 s` | Seamless Loop (In-Place) | `1.90 m/s` / **`1.90 m`** | Lumbering forward-leaning gorilla charge, claws swinging low near ground |
| `Attack` | `0..27` | `0.90 s` | One-Shot (`Idle`→`Idle`) | — | Right-claw (`R`) high overhead wind-up and downward smash |
| `AttackL` | `0..30` | `1.00 s` | One-Shot (`Idle`→`Idle`) | — | Left-claw (`L`) wide horizontal sideways rake across front arc |
| `AttackStab` | `0..39` | `1.30 s` | One-Shot (`Idle`→`Idle`) | — | Twin-claw forward drill thrust with both rock drills spinning 1440° |
| `Charge` | `0..30` | `1.00 s` | Seamless Loop (In-Place) | `2.00 m/s` / **`2.00 m`** | Low, head-down battering-ram lunging charge with drills spinning 720°/cycle |
| `Hit` | `0..12` | `0.40 s` | One-Shot (`Idle`→`Idle`) | — | Heavy metallic recoil flinch and recovery |
| `Death` | `0..45` | `1.50 s` | One-Shot (Held) | — | Power-loss stagger, knee buckle, collapse resting cleanly on `Z = 0` |

---

## Deliverables & Rebuild Instructions

- `Mech_Tunneler.glb` — Final glTF 2.0 binary (re-import tested in fresh Blender 5.2 scene)
- `rig.json` — Exact bone hierarchy and head/tail coordinates in metres
- `Mech_Tunneler_Armour_{BaseColor,Normal,ORM,Emissive}.png` & `Mech_Tunneler_Machinery_{BaseColor,Normal,ORM}.png` — 2048×2048 PBR maps
- `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, `preview_scale.png` — 1600×1200 studio renders from re-imported GLB
- `contact_sheet.jpg` — 2400×1200 2×3 studio overview (JPEG quality 85)
- `preview_anim.gif` — 800×600 labelled animation reel covering all 9 actions in sequence
- Build scripts: `build_mech.py`, `mech_rig_def.py`, `mech_geom_utils.py`, `mech_model.py`, `mech_uv_bake.py`, `mech_textures.py`, `mech_anim.py`, `render_previews.py`, `make_sheets.py`

To regenerate the entire asset from scratch:
```powershell
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup -P build_mech.py
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup -P render_previews.py
python make_sheets.py
```

---

## Status / Notes

All geometry, UVs, PBR + emissive textures, 28-bone rig, 9 animations, GLB re-import verification, studio previews, animation GIF, contact sheet, and two visual self-critique improvement passes are complete. Nothing unfinished.
