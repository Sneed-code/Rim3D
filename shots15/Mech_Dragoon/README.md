# Mech_Dragoon

The remnant dragoon is an original Rim3D quadruped with a rotating sensor turret and a trunnion-mounted needle rifle. Its reference mass is 110 kg.

## Geometry and scale

- Rest bounds are **1.192 × 2.076 × 1.554 m** (Blender X × Y × Z), including the rifle.
- The feet occupy **1.105 × 1.618 m**. The trunnion-to-muzzle barrel length is **1.308 m**.
- **37,370 triangles** and 46,746 GLB vertices after UV and normal splits. The asset uses one material and one skinned mesh named `Mech_Dragoon` with one influence per vertex.
- UV0 uses 2,748 padded, non-overlapping charts in one atlas. Main surfaces pack at approximately 358 px/m.
- Blender uses metres, +Z up and −Y forward. `Root` is between the four feet on the ground. The GLB stores +Y up and +Z forward using Blender's default exporter axis conversion.

## Textures

The four authored 2048 × 2048 PNGs are also embedded in `Mech_Dragoon.glb`.

| File | Color space and channels |
| --- | --- |
| `Mech_Dragoon_BaseColor.png` | sRGB, surface color without baked illumination or occlusion |
| `Mech_Dragoon_Normal.png` | Linear data, OpenGL tangent space (+Y) |
| `Mech_Dragoon_ORM.png` | Linear data, R occlusion, G roughness and B metallic |
| `Mech_Dragoon_Emissive.png` | sRGB, cyan main optic and coils, red emitter dot |

## Parts and pivots

`Armature` carries all moving assemblies. Each named part is the rigid vertex group of its corresponding bone. `Root` and `Muzzle` are reference bones. The body group holds the fixed bearing race, chassis, rear pack, counterweight and antenna. Leg suffixes denote front left (FL), front right (FR), back left (BL) and back right (BR), viewed in the direction of travel.

`TurretYaw` turns about Blender +Z at the centre of the race. `GunPitch` turns about the X-aligned trunnion after yaw. At rest, a negative rotation around Blender X raises the muzzle. `Magazine` is the separately controlled cassette. `rig.json` supplies the pivot data below in metres.

| Bone | Parent | Head / pivot (X, Y, Z) | Tail (X, Y, Z) |
| --- | --- | --- | --- |
| `Root` | — | (0, 0, 0) | (0, 0, 0.23) |
| `Body` | `Root` | (0, 0, 0.716) | (0, 0, 0.945) |
| `LegFL` | `Body` | (-0.268, -0.304, 0.716) | (-0.462, -0.455, 0.964) |
| `KneeFL` | `LegFL` | (-0.462, -0.455, 0.964) | (-0.4671, -0.5, 0.8067) |
| `ShinFL` | `KneeFL` | (-0.4671, -0.5, 0.8067) | (-0.489, -0.692, 0.136) |
| `FootFL` | `ShinFL` | (-0.489, -0.692, 0.136) | (-0.489, -0.812, 0.045) |
| `LegFR` | `Body` | (0.268, -0.304, 0.716) | (0.462, -0.455, 0.964) |
| `KneeFR` | `LegFR` | (0.462, -0.455, 0.964) | (0.4671, -0.5, 0.8067) |
| `ShinFR` | `KneeFR` | (0.4671, -0.5, 0.8067) | (0.489, -0.692, 0.136) |
| `FootFR` | `ShinFR` | (0.489, -0.692, 0.136) | (0.489, -0.812, 0.045) |
| `LegBL` | `Body` | (-0.268, 0.34, 0.716) | (-0.462, 0.481, 0.936) |
| `KneeBL` | `LegBL` | (-0.462, 0.481, 0.936) | (-0.4671, 0.5211, 0.784) |
| `ShinBL` | `KneeBL` | (-0.4671, 0.5211, 0.784) | (-0.489, 0.692, 0.136) |
| `FootBL` | `ShinBL` | (-0.489, 0.692, 0.136) | (-0.489, 0.812, 0.045) |
| `LegBR` | `Body` | (0.268, 0.34, 0.716) | (0.462, 0.481, 0.936) |
| `KneeBR` | `LegBR` | (0.462, 0.481, 0.936) | (0.4671, 0.5211, 0.784) |
| `ShinBR` | `KneeBR` | (0.4671, 0.5211, 0.784) | (0.489, 0.692, 0.136) |
| `FootBR` | `ShinBR` | (0.489, 0.692, 0.136) | (0.489, 0.812, 0.045) |
| `TurretYaw` | `Body` | (0, 0.025, 1.096) | (0, 0.025, 1.302) |
| `GunPitch` | `TurretYaw` | (-0.113, 0.045, 1.382) | (-0.113, -0.235, 1.382) |
| `Muzzle` | `GunPitch` | (-0.113, -1.263, 1.382) | (-0.113, -1.373, 1.382) |
| `Magazine` | `GunPitch` | (-0.283, -0.036, 1.363) | (-0.283, -0.148, 1.363) |

## Actions

All clips are in place at 30 fps. Apply the listed movement speed along the game actor's forward axis to hold the stance feet in place. Stride is ground distance for a complete cycle.

| Clip | Duration | Playback | Speed | Stride per cycle | Motion |
| --- | ---: | --- | ---: | ---: | --- |
| `Idle` | 4.00 s | Loop | — | — | Servo breathing, weight transfer and turret scan. |
| `Walk` | 1.00 s | Loop | 1.3 m/s | 1.30 m | Careful diagonal-pair walk. |
| `Run` | 0.80 s | Loop | 3.2 m/s | 2.56 m | Bounding diagonal-pair trot. |
| `Shoot` | 0.70 s | Once | — | — | Recoil along the gun axis, followed by the cassette click. |
| `Aim` | 1.00 s | Loop | — | — | Lowered, spread stance with a steady barrel. |
| `Attack` | 0.80 s | Once | — | — | Front-left leg draws up and stabs forward. |
| `Hit` | 0.40 s | Once | — | — | Torso and turret flinch and recover. |
| `Death` | 1.80 s | Once, hold | — | — | Side fall, splayed legs, gun droop and held finish. |

## Previews and verification

- `preview_34.png`, `preview_close.png`, `preview_front.png`, `preview_side.png`, `preview_scale.png` are 1600 × 1200 renders from a fresh Blender import of the delivery GLB. The scale reference is exactly 1.80 m tall.
- `preview_anim.gif` shows all eight imported clips, with labels, over 190 GIF frames at 800 × 600. `preview_turret.png` shows 90° and 180° yaw, each with the gun elevated 30°. `contact_sheet.jpg` collects the five standard views in two columns and three rows.
- Re-imported Walk and Run held the stance foot to within 0.001 mm at the 30 fps keys when compensated for travel. Loop endpoints match after import. The Death mesh was checked at 60 samples per second and stays on or above the floor to within 0.2 mm.
- The turret clears the body and legs at five-degree intervals around 360°, at both level and 30° of elevation. The mating bearing surfaces were excluded from the collision check.

## Self-critique and improvement

The first re-imported close-up showed washed-out sand plates and a too-uniform receiver. The final pass deepened the tan pigments, localized chipped paint and oil, and added a scraped dent on the turret, layered rail inserts and ceramic mounts. The shins gained a second visible piston and hose, the feet gained pointed toes and tread blocks, and the scale figure was unified into a continuous grey silhouette.

The first Death render exposed a knee folding through the studio floor. The final animation retunes the knee bend, brings the body to the floor, adds a final hold and checks clearance on the re-imported mesh. A same-group containment pass removed 9,030 fully buried triangles.

## Rebuild

Run `python build_dragoon.py` with Blender 5.x and a Python environment with NumPy and Pillow. Use `--blender PATH` to select a local Blender executable. `--pass first` rebuilds the initial review under `.dragoon-work/first` and `--pass final` publishes the reviewed package. Geometry, rigging, texture painting and preview sources are included in the Python scripts.

Delivery validation used Blender 5.3 Beta. Unreal import and in-game integration are unverified.
