# Mech_Reaper

Original Rim3D Remnant melee hunter for the tropical frontier setting. The rest pose is a forward hunch with both blades half-deployed and the digitigrade feet on the ground.

## Asset

| Property | Value |
| --- | --- |
| Rest dimensions, Blender X × Y × Z | **1.216 × 1.260 × 1.952 m**, including the blades |
| Shoulder width | **0.690 m** |
| Design mass | **100 kg** |
| Geometry | **50,908 triangles**, one skinned mesh, two materials |
| Rig | One armature, 29 joints, at most two skin weights per vertex |
| Blade length | **0.900 m** each along the curved centreline from hinge to tip |

Blender uses metres, **+Z up**, **−Y forward**, and **+X to the character’s left**. The Blender origin and `Root` head are both at ground level under the body. The default glTF export conversion is **+Y up**, **+Z forward**, with `(x, y, z)` in Blender becoming `(x, z, −y)` in the GLB. The mesh and armature have unit scale. The 1.80 m grey figure appears only in the scale preview.

`Mech_Reaper.glb` contains the skin, all nine actions and the embedded maps. `Mech_Reaper.blend` is the editable source with packed images. In Codex, select **Open in → Blender 5.3 Beta** for the source file. Its animation tracks start muted to show the bind pose. Unmute one track in the NLA Editor and play from frame 0 to inspect that clip.

## Materials and textures

Both materials use the same non-overlapping `UV0` atlas. The second material supplies the red-orange optics and chest vent emission.

| File | Size | Data |
| --- | --- | --- |
| [Mech_Reaper_BaseColor.png](Mech_Reaper_BaseColor.png) | 2048 × 2048 | sRGB surface colour, with no baked lighting, shadows or ambient occlusion |
| [Mech_Reaper_Normal.png](Mech_Reaper_Normal.png) | 2048 × 2048 | OpenGL tangent-space normal, +Y green channel |
| [Mech_Reaper_ORM.png](Mech_Reaper_ORM.png) | 2048 × 2048 | Linear packed R = occlusion, G = roughness, B = metallic |

The atlas was generated for this mesh. Painted ceramic, graphite and gunmetal use different roughness and wear distributions. The blades use a polished cutting bevel, a blue heat-treated back, fine scratches and intermittent dried residue. Mud concentrates on the feet and lower legs, with oil around the knee pivots.

## Parts and pivots

`Mech_Reaper` is the single skinned mesh. `Armature` carries the moving parts. The hard parts are rigidly weighted and the flexible cables blend across the joints. `rig.json` records every joint’s parent, head and tail in Blender-space metres, both blade hinge and tip coordinates, and foot contact markers. Each joint’s head is its pivot.

| Joint or pair | Parent | Pivot and part |
| --- | --- | --- |
| `Root` | — | Ground at (0, 0, 0) |
| `Pelvis` | `Root` | Hip block at (0, 0.112, 0.940) |
| `Spine1` | `Pelvis` | Lower articulated spine at (0, 0.045, 1.083) |
| `Spine2` | `Spine1` | Mid-spine at (0, −0.005, 1.250) |
| `Chest` | `Spine2` | Thorax and power unit at (0, −0.090, 1.430) |
| `Neck` | `Chest` | Neck base at (0, −0.164, 1.590) |
| `Head` | `Neck` | Skull base at (0, −0.354, 1.770) |
| `ShoulderL`, `ShoulderR` | `Chest` | Shoulder mounts at (±0.113, −0.132, 1.539) |
| `UpperArmL`, `UpperArmR` | Corresponding `Shoulder` | Main actuators at (±0.267, −0.123, 1.550) |
| `ForearmL`, `ForearmR` | Corresponding `UpperArm` | Elbows at (±0.399, 0.035, 1.198) |
| `BladeL`, `BladeR` | Corresponding `Forearm` | Wrist hinges at (±0.442, −0.271, 1.143) |
| `BladeTipL`, `BladeTipR` | Corresponding `Blade` | Tips at approximately (±0.477, −0.954, 0.707) for gameplay hit sweeps |
| `ClawL`, `ClawR` | Corresponding `Forearm` | Tucked manipulators at (±0.442, −0.263, 1.097) |
| `ThighL`, `ThighR` | `Pelvis` | Hip joints at (±0.112, 0.112, 0.942) |
| `ShinL`, `ShinR` | Corresponding `Thigh` | Knee pivots at (±0.180, −0.200, 0.649) |
| `AnkleL`, `AnkleR` | Corresponding `Shin` | Reverse hocks at (±0.205, 0.132, 0.251) |
| `FootL`, `FootR` | Corresponding `Ankle` | Foot blocks at (±0.227, −0.004, 0.092) |
| `ToeL`, `ToeR` | Corresponding `Foot` | Forward claws at (±0.254, −0.183, 0.034) |

For paired coordinates, positive X is `L`. The blades are rigid on their wrist bones. The additional hock and toe articulations give the leg its digitigrade shape while preserving a conventional hip-knee-ankle-foot chain for retargeting.

## Actions

All actions are authored in place at 30 fps. Times are measured from frame 0. Stride is the distance the game actor travels over one full left-right cycle at the specified speed.

| Action | Duration | Loop | Hit after start | Speed | Stride per cycle |
| --- | ---: | :---: | ---: | ---: | ---: |
| `Idle` | 4.00 s | Yes | — | — | — |
| `Walk` | 1.00 s | Yes | — | 1.60 m/s | 1.60 m |
| `Run` | 0.60 s | Yes | — | 4.70 m/s | 2.82 m |
| `Attack` | 0.60 s | — | 0.267 s, frame 8 | — | — |
| `AttackL` | 0.60 s | — | 0.267 s, frame 8 | — | — |
| `AttackStab` | 0.70 s | — | 0.367 s, frame 11 | — | — |
| `Charge` | 0.80 s | — | 0.500 s, frame 15 | — | — |
| `Hit` | 0.40 s | — | — | — | — |
| `Death` | 1.60 s | — | — | — | — |

Both diagonal slashes finish their wind-up at 0.20 s. The final death pose holds through the end of the clip. Gameplay owns the death spark burst and sensor power-off. Their 0.13 s and 0.31 s cues are in `rig.json`. The GLB carries the collapse motion, with the optics emissive throughout. Unreal import, retarget profile setup and gameplay FX wiring remain integration work.

## Previews

The six 1600 × 1200 stills and the 800 × 600 animation were rendered with Cycles on the RTX 5080 from a fresh Blender GLB re-import. The contact sheet uses a two-row, three-column grid at 2400 px wide and JPEG quality 85.

- [Contact sheet](contact_sheet.jpg)
- [Front](preview_front.png) · [Side](preview_side.png) · [Three-quarter](preview_34.png)
- [Head and chest](preview_close.png) · [Blade and hinge](preview_blades.png) · [Human scale](preview_scale.png)
- [All nine actions](preview_anim.gif)

## Review and rebuild

The first full render showed that the steel was uniformly mottled, two hardware details appeared unsupported, and the death pose balanced on a blade. The improvement pass reduced broad wear and sharpened the finish differences, seated the shoulder fasteners and cable ends, and added back cooling detail. The locomotion and combat review moved the sprint blades aft, sharpened the paired stab and overhead charge, and rebuilt the death as a braced collapse and sideways roll. The geometry audit corrected winding and removed 4,304 fully enclosed triangles. Mechanical interfaces retain the surfaces needed as joints open and close.

The final GLB re-import verified one skin, the triangle count and rest dimensions, the named joints, skin weights, all nine clip durations, matching loop endpoints, planted-foot speed and floor clearance, including between the death keys.

Run from this folder with Blender 5.3 Beta and a matching Python 3.13 with Pillow. `launch.py` uses Blender’s bundled NumPy and the installed Blender 5.3 Beta path. Set `MECH_BLENDER` to point to a different compatible Blender executable.

```powershell
python launch.py build 3
python launch.py render final
python launch.py render anim
python package.py all
python launch.py render verify
```
