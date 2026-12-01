# TechprofSubpersonaCore

A pocket-sized research cartridge for Rim3D. A brushed-steel belt and black composite impact shell protect a removable circuit board with an amber crystal beneath a recessed optical pane. The body incorporates two over-centre catches, a textured finger notch, and a numeric serial plate.

## Geometry and orientation

- Measured Blender bounds are **0.140 × 0.100 × 0.079283 m** (X × Y × Z).
- **4,524 triangles** total. The casing uses 3,116 and the removable core uses 1,408. Both meshes use UV0 and unit object scale. The asset has three materials and no rig.
- Blender uses metres, +Z up, and −Y at the latch side. The default GLB export uses metres, +Y up, and +Z at the latch side.

| Mesh | Pivot in Blender metres (X, Y, Z) | Use |
| --- | --- | --- |
| `TechprofSubpersonaCore` | `(0, 0, 0)` | Bottom centre. Includes the casing, catches, serial plate, and window pane. |
| `Core` | `(0, 0.008, 0.0545)` | Centre of the seated cartridge base. Local +Z in Blender and +Y in glTF are the initial lift directions. |

## Textures

All three textures are original procedural 2048 × 2048 RGB PNGs. The GLB embeds them.

| File | Interpretation |
| --- | --- |
| [TechprofSubpersonaCore_BaseColor.png](TechprofSubpersonaCore_BaseColor.png) | sRGB surface colour. The crystal material also samples its amber region for emission. Wear is painted in the finish and lighting and AO are kept out of this map. |
| [TechprofSubpersonaCore_Normal.png](TechprofSubpersonaCore_Normal.png) | Linear tangent-space OpenGL normal map (+Y). |
| [TechprofSubpersonaCore_ORM.png](TechprofSubpersonaCore_ORM.png) | Linear packed map. Red is occlusion, green is roughness, blue is metallic. |

The optical pane uses a two-sided, alpha-blended material.

## Previews and verification

[Front](preview_front.png) · [Side](preview_side.png) · [Three-quarter](preview_34.png) · [Window detail](preview_close.png) · [1.8 m scale reference](preview_scale.png) · [Contact sheet](contact_sheet.jpg)

The five 1600 × 1200 previews were rendered in Cycles with OptiX from a fresh Blender 5.3 Beta import of [TechprofSubpersonaCore.glb](TechprofSubpersonaCore.glb). The human reference is 1.800 m from sole to crown and appears only in the scale render. The 2352 × 1188 contact sheet uses JPEG quality 85.

The first render showed washed-out composite, faceted casing highlights and catches hidden by the shell. Subsequent passes reduced the studio exposure, smoothed normals around the curved casing bands while retaining the chamfers, moved the catches up onto the deck, and added sloped latch levers and grip texture. The crystal was seated on a saddle and its amber emission and wear were refined in the close-up. The validator checked triangle counts, unit transforms, winding against exported normals, UV0 overlaps, embedded texture pixels, texture bindings and image sizes.

## Rebuild and remaining work

Run `python remake.py` in this folder with Python, NumPy, Pillow and Blender 5.x available. The build runs headlessly and stores its temporary logs and isolated application data in `.techprof-work`. On a different Windows installation, update the Blender executable path in `remake.py` if needed. `python verify_asset.py` validates the delivered files directly.

All brief deliverables are complete. The exported asset was verified in Blender. Unreal Engine import was not tested.

