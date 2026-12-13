# Helicopter_Heron

Original nine-place frontier utility transport for Rim3D. The flight asset is **Helicopter_Heron.glb**. Open **contact_sheet.jpg** for the six exterior and cabin views or **preview_anim.gif** for a short motion review. The flight asset contains no preview cameras, human models or lights.

## Dimensions and coordinates

- **12.9765 × 16.7477 × 4.5555 m** in Blender X, Y, Z. These are the measured bounds with wheels down, blades level at their indexed angles, and the blur disc hidden. The tail rotor tip sets the height. Spinning rotors sweep different bounds.
- The nose skin to tail hub measures 13.00 m. Cabin width is approximately 2.60 m over the skin, with 2.15 m clear between the wall pads. Floor datum is 0.75 m. The clear cabin is approximately 2.4 m long and 1.45 m high. Main hub Z is 3.679 m, with the cap at about 3.91 m. Main and tail swept diameters are 14.6 m and 2.6 m. Nominal gameplay mass is 5,200 kg.
- **68,728 triangles** including the hidden disc, 18 rigid mesh nodes, 23 attachment nodes, one UV set, no skeleton. Model units are metres. Blender origin is on the ground beneath cabin centre, +Z up, nose −Y, port −X, starboard +X. The GLB uses glTF +Y up. Blender (x, y, z) maps to glTF (x, z, −y).
- **rig.json** records world coordinates in the reference pose and parent relationships. The GLB stores local transforms. Angles are degrees in the JSON. Positive rotations use the right-hand rule. Doors travel **+1.30 m on Blender Y**. The brief calls for rearward motion and also says −Y. Rearward follows +Y on this airframe.

## Parts

Pivots below are Blender world coordinates in metres, rounded to 1 mm. See the JSON for full precision and travel ranges.

| Mesh | Parent | Pivot X, Y, Z | Motion |
|---|---|---|---|
| Body | scene | 0, 0, 0 | root and fixed fittings |
| TailBoom | Body | 0, 2.967, 1.801 | break joint |
| TailRotorHub | TailBoom | −0.407, 9.020, 3.316 | spin about X |
| MainRotor | Body | 0, 0, 3.679 | spin about Z |
| Blade1 | MainRotor | 0.724, 0.401, 3.679 | flap about tangent |
| Blade2 | MainRotor | −0.401, 0.724, 3.679 | flap about tangent |
| Blade3 | MainRotor | −0.724, −0.401, 3.679 | flap about tangent |
| Blade4 | MainRotor | 0.401, −0.724, 3.679 | flap about tangent |
| MainRotorBlur | MainRotor | 0, 0, 3.679 | transparent high-speed disc |
| DoorL | Body | −1.368, 0, 1.490 | port slider |
| DoorR | Body | 1.368, 0, 1.490 | starboard slider |
| GearL | Body | −1.617, 0.865, 0.822 | X +48° |
| GearR | Body | 1.617, 0.865, 0.822 | X +48° |
| GearNose | Body | 0, −2.014, 0.676 | X −43.264° |
| GearDoorNose | Body | −0.168, −2.489, 0.442 | Y +102° |
| GunMount | Body | −1.653, 0, 0.847 | yaw |
| Gun | GunMount | −1.799, 0, 1.506 | pitch |
| Searchlight | Body | 0, −3.388, 0.431 | yaw and pitch |

The default pose is doors closed and gear down. MainRotorBlur uses zero scale to hide it because glTF has no standard per-node visibility switch. Restore unit scale to show the disc and hide the four solid blades as appropriate for the game. All other nodes use unit scale. SEAT_1 through SEAT_3 form the forward bench, facing aft. SEAT_4 through SEAT_6 face forward on the aft bench. The door station occupies the port end of the centre aisle.

## Surface maps

Each PNG is 2048 × 2048. The four runtime maps are embedded and supplied loose. The three base materials share an atlas, with a fourth material for illuminated surfaces. Acrylic and rotor disc use alpha blending. The hull uses opaque shading.

| File | Interpretation |
|---|---|
| T_Helicopter_Heron_BaseColor.png | sRGB colour, linear alpha for glazing and disc |
| T_Helicopter_Heron_Normal.png | tangent-space OpenGL +Y, linear data |
| T_Helicopter_Heron_ORM.png | linear R occlusion, G roughness, B metallic |
| T_Helicopter_Heron_Emissive.png | sRGB emission mask and colour |
| T_Helicopter_Heron_BaseColor_Burnt.png | replacement colour for the wreck |
| T_Helicopter_Heron_ORM_Burnt.png | replacement packed channels for the wreck |

For the wreck, swap both replacement textures on the shared UV set and disable emission. Retain the normal map. For a DirectX normal convention, invert the normal green channel once at import if the importer has not already converted it.

## Motion and review

| Clip | Duration | Content |
|---|---:|---|
| RotorSpin | 1 s | continuous loop, 5 main and 25 tail revolutions |
| StartUp | 6 s | acceleration, 3.4° droop easing to level |
| GearUp / GearDown | 2.5 s each | sequenced nose hatch and three hinged struts |
| DoorsOpen / DoorsClose | 1.5 s each | paired sliders |
| GunTraverse | 3 s | rigid two-axis animation |
| Crash | 3 s | 25° tail drop, twist, four blade deflections, blades 1 and 3 displaced |

The timeline is 30 fps. The tail rotation includes four subframe samples per frame to preserve the direction of its fast spin under quaternion interpolation. The GIF samples the imported actions at a reduced rate, so the rotor can appear to slow or reverse. The character and scale views use plain figures proportioned from a 1.8 m standing reference. The riders view cuts away the canopy, roof and upper walls for visibility. The wreck view tilts the whole airframe for ground contact at the end of Crash.

## Rebuild and checks

Run `python run.py all` in this folder on Windows. The launcher specifies the installed Blender 5.3 Beta executable. It uses headless Cycles with OptiX on the RTX 5080. System Python needs NumPy, SciPy, OpenCV and Pillow. The labels use Segoe UI.

1. `model.py` and `atlas.py` generate geometry, UVs, procedural surfaces and the rig manifest. `audit.py` checks UV triangle orientation and dimensions.
2. `scene.py` builds the Blender objects and materials and uses Blender's standard glTF binary export. `clips.py` adds the eight rigid motion tracks to that export, retaining the exporter’s Y-up mesh and materials.
3. `render.py` imports the completed binary into an empty scene for the stills and animation. `finish.py` assembles the comparison, contact sheet and GIF. `verify.py final` checks the generated mesh data, packed maps, transforms, UV bounds, rotor revolutions and preview dimensions.

The review pass corrected the vertical atlas convention, added canopy hardware, intake fasteners, vents and tyre detail, adjusted wheel contact and reframed the cabin and gear views. The exported mesh passed the triangle, pivot and non-overlapping island checks. The preview images were inspected after re-import.

**Scope and limitations.** This is a rigid game asset. Small fittings use intersecting shells and some occluded contact surfaces remain. The landing bays are simplified, and the crash uses rigid animation with no fracture simulation. The rider view is a visual fit test. Unreal Engine import, collision, gameplay attachment logic and live physics were not tested here.
