# Mech_Centroid

Original heavy armored crawler for Rim3D. The straight rest pose measures **1.502 × 5.202 × 1.752 m (X × Y × Z)** from foot pads to turret crown and muzzle to tail. The belly sits approximately 0.18 m above the ground. The GLB has **84,924 triangles, one skinned mesh, one material, one UV set, 46 bones and seven animations**.

## Files

| File | Contents |
| --- | --- |
| `Mech_Centroid.glb` | glTF 2.0 binary with the skin, animations and four embedded maps |
| `Mech_Centroid.blend` | Editable Blender 5.3 Beta source with packed textures |
| `rig.json` | Full bone hierarchy, rest heads and tails in metres, measured bounds, segment spacing and clip metadata |
| `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png` | 1600 × 1200 studio views rendered from the GLB |
| `preview_scale.png` | 1600 × 1200 view with a neutral 1.80 m mannequin |
| `preview_bend.png` | 1600 × 1200 view with seven 15° joints, turret turned 90° and gun raised 30° |
| `contact_sheet.jpg` | JPEG quality 85, six stills in two columns and three rows |
| `preview_anim.gif` | 800 × 600 labeled three-quarter playback of all seven GLB clips |
| `build_centroid.py`, `centroid_atlas.py` | Source geometry, UV layout, procedurally painted textures, rig, clips and export |
| `render_centroid.py`, `package_centroid.py`, `run_blender.py` | GLB re-import, studio rendering, preview assembly and validation |
| `Open Mech_Centroid.vbs` | Optional Windows Explorer launcher that calls the existing Blender 5.3 Beta handler on the editable source |

## Textures

All four maps are 4096 × 4096 PNGs and use UV0. The standalone maps match the embedded image pixels.

| Texture | Encoding | Contents |
| --- | --- | --- |
| `Mech_Centroid_BaseColor.png` | sRGB | Pigment and weathering, including chipped ceramic, mud, oil staining and heat tint. No baked light, shadows or AO. |
| `Mech_Centroid_Normal.png` | Linear, OpenGL +Y | Tangent-space surface relief for abrasion, impact marks and fine machining |
| `Mech_Centroid_ORM.png` | Linear RGB | Red ambient occlusion, green roughness, blue metallic |
| `Mech_Centroid_Emissive.png` | sRGB | Sensor optics, dome status slits and recessed barrel glow |

## Axes and pivots

Blender units are metres. **+X is crawler left, +Y is tailward, +Z is up, and the crawler faces −Y.** The exporter uses Blender's default glTF axis conversion, so glTF is +Y up with the crawler facing +Z. Ground is Z = 0 in Blender. The object transforms are unit scale. `Root` sits on the ground below the center of the footprint, while `Body` is on the same vertical line at chassis height.

The segment chain is `Root → Body → Seg01 → Seg02 → Seg03 → Seg04 → Seg05 → Seg06 → Seg07 → Seg08`. Each segment points toward the tail. All seven head-to-head spacings are **0.540 m**. Seg02–Seg08 have approximately 0.13–0.14 m of recessed overlap at their leading edges. Bellows blend between one pair of neighbors. Every other vertex is assigned wholly to a single bone.

| Bone | Parent | Rest pivot in Blender XYZ (m) |
| --- | --- | --- |
| `Root` | — | (0, 0, 0), ground center |
| `Body` | `Root` | (0, 0, 0.600), chassis center |
| `Seg01` | `Body` | (0, −1.760, 0.600), center of the armored head |
| `Seg02` | `Seg01` | (0, −1.220, 0.600) |
| `Seg03` | `Seg02` | (0, −0.680, 0.600) |
| `Seg04` | `Seg03` | (0, −0.140, 0.600) |
| `Seg05` | `Seg04` | (0, 0.400, 0.600) |
| `Seg06` | `Seg05` | (0, 0.940, 0.600) |
| `Seg07` | `Seg06` | (0, 1.480, 0.600) |
| `Seg08` | `Seg07` | (0, 2.020, 0.600), joint ahead of the tail cap |
| `TurretYaw` | `Seg01` | (0, −1.760, 1.286), ring center, axis +Z, 360° |
| `GunPitch` | `TurretYaw` | (0, −1.789, 1.612), trunnion, axis −X for positive elevation, range −10° to +30° |
| `Barrels` | `GunPitch` | (0, −2.035, 1.612), spin axis −Y |
| `Muzzle` | `Barrels` | (0, −2.600, 1.612), centered between the tips and pointing −Y |

Each `Leg` bone is a child of its segment at the hip. Each `Foot` bone is a child of the same-side `Leg` at the ankle. In the table, positive X is the left pivot and negative X is the right pivot.

| Hip bones | Hip pivot (m) | Ankle bones | Ankle pivot (m) |
| --- | --- | --- | --- |
| `Seg01_LegL`, `Seg01_LegR` | (±0.536, -1.978, 0.486) | `Seg01_FootL`, `Seg01_FootR` | (±0.653, -1.947, 0.116) |
| `Seg02_LegL`, `Seg02_LegR` | (±0.516, -0.913, 0.472) | `Seg02_FootL`, `Seg02_FootR` | (±0.633, -0.882, 0.116) |
| `Seg03_LegL`, `Seg03_LegR` | (±0.496, -0.373, 0.458) | `Seg03_FootL`, `Seg03_FootR` | (±0.613, -0.342, 0.116) |
| `Seg04_LegL`, `Seg04_LegR` | (±0.476, 0.167, 0.444) | `Seg04_FootL`, `Seg04_FootR` | (±0.593, 0.198, 0.116) |
| `Seg05_LegL`, `Seg05_LegR` | (±0.451, 0.707, 0.430) | `Seg05_FootL`, `Seg05_FootR` | (±0.568, 0.738, 0.116) |
| `Seg06_LegL`, `Seg06_LegR` | (±0.421, 1.247, 0.416) | `Seg06_FootL`, `Seg06_FootR` | (±0.538, 1.278, 0.116) |
| `Seg07_LegL`, `Seg07_LegR` | (±0.382, 1.787, 0.402) | `Seg07_FootL`, `Seg07_FootR` | (±0.499, 1.818, 0.116) |
| `Seg08_LegL`, `Seg08_LegR` | (±0.335, 2.327, 0.388) | `Seg08_FootL`, `Seg08_FootR` | (±0.452, 2.358, 0.116) |

## Animation

All clips are in place at **30 fps**. Frame ranges include both endpoints. Death holds the final pose. Walk and Run plant each foot against the listed forward world speed. Advance the actor along its forward axis at that speed to maintain the planted contacts. The phase advances from front to back and is staggered between the left and right legs.

| Action | Frames | Time | Speed | Travel per cycle | Motion |
| --- | --- | --- | --- | --- | --- |
| Idle | 0–120 | 4.00 s | — | — | Slow turret scan, servo settle |
| Walk | 0–30 | 1.00 s | 0.80 m/s | 0.80 m | Low ripple gait |
| Run | 0–18 | 0.60 s | 1.80 m/s | 1.08 m | Faster ripple and higher foot recovery |
| Shoot | 0–24 | 0.80 s | — | — | Spin-up, short receiver recoil, return to idle pose |
| Attack | 0–27 | 0.90 s | — | — | Forebody rears and rams down, then settles |
| Hit | 0–12 | 0.40 s | — | — | Recoil propagates down the body |
| Death | 0–54 | 1.80 s | — | — | Sequential collapse with −10° gun pitch |

## Review and verification

The first render showed pale, nearly continuous shell highlights, bright wavy metal, weak status lighting and contacts at the articulation limits. The subsequent passes separated and reshaped the armor rims, added the layered brow, toned down the metal normals, strengthened directional wear, exposed the rear grille, seated the fittings, and moved the turret skirt and gun opening clear of their travel. Concealed sliding hip guides keep the rigid limbs seated in their ankle sockets during in-place animation.

The surface-intersection sweep sampled each of the seven joints from −18° through +18° yaw at 3° spacing and −10° through +10° pitch at 2° spacing. The turret sweep sampled 360° of yaw at 5° spacing and the full 41 integer gun pitches. Four additional studio images show the combined joint limits at the first articulation. The GLB binary check measures UV0 coverage, tests skin weights and loop endpoints, and compares all embedded image pixels with the standalone textures. The re-import check samples floor clearance at 30 fps, including Death's held pose. Render and validation records are in .work.

Closed hardware modules retain buried mating faces at mechanical attachments. Unreal Engine import and project-specific procedural controllers are outside the verification done here. The local launcher uses the registered handler even if this file has no path-specific Codex mapping. The system-wide .blend association and Codex settings were outside the writable project folder.

## Rebuild

Requires Blender 5.3 Beta and Python 3.13 with NumPy and Pillow. Run from this folder in PowerShell.

```powershell
python run_blender.py build
python run_blender.py render-final --limits
python run_blender.py render-animation --animation
python package_centroid.py
```


