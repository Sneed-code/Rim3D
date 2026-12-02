# MechRecharger

MechRecharger is a Rim3D industrial charging station with two pivoting arms, a raised steel grate, a cyan charge display, and a three-drum wastepack rack.

## Geometry

The re-imported GLB measures **2.000 × 1.000 × 1.600 m** in Blender X, Y, Z and fits a 2 × 1 cell footprint. The footprint is centered at the origin, the base sits at Z = 0, and the working face points toward −Y. Blender uses +Z up. The standard glTF export is in metres with +Y up and the working face toward +Z.

| Mesh | Triangles | Blender pivot in metres (X, Y, Z) | Function |
| --- | ---: | --- | --- |
| `Body` | 11,308 | (0.000, 0.000, 0.000) | Station, grate, controls, waste rack, and power feeds |
| `ArmL` | 3,248 | (−0.485, 0.014, 1.411) | Left shoulder pin |
| `ArmR` | 3,248 | (0.405, 0.014, 1.411) | Right shoulder pin |
| **Total** | **17,804 / 18,000** | | |

Left and right are named from the operating side. Each arm is a separate mesh with a shoulder rotation axis along Blender X. The supplied pose uses unit scale on all three meshes.

## Textures

One material uses non-overlapping UV0 islands. All four 2048 × 2048 PNGs ship as separate files and are embedded in `MechRecharger.glb`.

| File | Encoding | Content |
| --- | --- | --- |
| `MechRecharger_BaseColor.png` | sRGB | Procedural surface colour without lighting, shadows, or ambient occlusion |
| `MechRecharger_Normal.png` | Linear | OpenGL (+Y) tangent-space normal |
| `MechRecharger_ORM.png` | Linear | Red occlusion, green roughness, blue metallic |
| `MechRecharger_Emissive.png` | sRGB | Charge bar, display marks, and clamp indicators |

## Previews and review

`preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, and `preview_scale.png` were rendered from a fresh GLB import in Blender Cycles at 1600 × 1200. The scale view uses a plain 1.80 m grey figure. `contact_sheet.jpg` presents the five images and the asset specifications in two rows of three.

The first render pass exposed overly bright teal, repeated service panels, an ambiguous screen cable termination, and tight framing. The revised asset has a muted finish, a dedicated center disconnect, a recessed raceway, hose bands, and more defined edge wear and oil staining. The final review also corrected the floor socket connections, separated the top ribs from the gantry surface, and widened the three-quarter composition.

All brief deliverables are complete. Verification used Blender 5.3 Beta and direct inspection of the GLB. Unreal Engine import remains untested.

## Rebuild

Run these commands in this folder. The launcher uses Blender 5.3 Beta headlessly. The final validation and contact sheet step uses Python with NumPy and Pillow.

```powershell
python run_headless.py .mech_work/build.log build_mechrecharger.py
python run_headless.py .mech_work/render.log render_mechrecharger.py
python finish_mechrecharger.py
```
