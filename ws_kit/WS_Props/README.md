# WS_Props | Vehicle workshop

The 16 individual files under `pieces/` are the placement assets. `WS_Props.glb` is a separate inspection arrangement of the intact objects. It omits the fracture copies and effect markers. The review/ folder contains local working files, PDF inspection tools, render logs and validation reports. It is excluded from game import. The layout also mentions a level 2 crane, which falls outside the 16-piece prop schedule.

Each local origin is the floor centre of the scheduled footprint. Coordinates in both manifests use metres, Blender +Z up and −Y front. Blender 5.3.1 exported glTF with its default Y-up conversion, so a Blender point (x, y, z) becomes (x, z, −y). Apply the layout's rotZ in degrees around Blender +Z. The lift arms extend over the service area. The bench depth describes the top and excludes the protruding vice handle.

## Mesh inventory

346,116 intact triangles across the unique pieces, including moving objects. 167 separate fracture chunks.

| Piece | Overall XYZ in m | Tris / cap | Chunks | Broken tris |
|---|---|---:|---:|---:|
| WS_P_Forge | 0.994 × 0.952 × 3.000 | 18496 / 60000 | 12 | 18544 |
| WS_P_LiftPost | 2.554 × 1.675 × 3.200 | 17072 / 50000 | 9 | 17120 |
| WS_P_PartsRack | 1.000 × 0.600 × 2.400 | 24388 / 50000 | 12 | 24436 |
| WS_P_ToolBench | 1.000 × 0.588 × 2.300 | 37628 / 50000 | 13 | 37724 |
| WS_P_Workbench | 1.000 × 0.885 × 1.651 | 20824 / 45000 | 10 | 20872 |
| WS_P_FuelCage | 2.000 × 2.000 × 2.400 | 32552 / 60000 | 16 | 32600 |
| WS_P_Desk | 1.500 × 0.952 × 1.190 | 14904 / 40000 | 10 | 14952 |
| WS_P_SolarRow | 1.999 × 0.960 × 0.743 | 5064 / 25000 | 8 | 5160 |
| WS_P_Dish | 1.826 × 1.598 × 2.200 | 20996 / 50000 | 9 | 21348 |
| WS_P_Mast | 0.893 × 0.836 × 3.200 | 8156 / 30000 | 9 | 8204 |
| WS_P_Fan | 1.966 × 1.334 × 1.800 | 21256 / 45000 | 9 | 21304 |
| WS_P_Tank | 1.736 × 1.851 × 2.400 | 27108 / 45000 | 11 | 27876 |
| WS_P_Hvac | 3.000 × 1.999 × 2.100 | 39192 / 70000 | 12 | 39288 |
| WS_P_Manifold | 1.922 × 1.680 × 1.200 | 37376 / 50000 | 11 | 37424 |
| WS_P_PipeRun | 1.000 × 0.720 × 0.498 | 11104 / 12000 | 6 | 11152 |
| WS_P_Crate | 2.000 × 1.000 × 0.800 | 10000 / 25000 | 10 | 10096 |

## Rigid motion and breakage

Use the intact node and named parts for normal play. Disable every `__Cnn` node until fracture. A generic GLB viewer may draw both states at once. Replace the intact set with the chunks at their authored translations, without adding any second offset. There is no skeletal animation.

- `WS_P_LiftPost_Carriage` at [0, -0.186, 0.24], Z axis, slide +1.8 m.
- `WS_P_Dish_Head` at [0, 0, 0.903], Z axis, rotate 360 degrees.
- `WS_P_Fan_Rotor` at [0, -0.417, 0.91], Y axis, continuous rotation.
- `WS_P_Hvac_Fan1` at [-0.746, 0, 1.893], Z axis, continuous rotation.
- `WS_P_Hvac_Fan2` at [0.746, 0, 1.893], Z axis, continuous rotation.
- `WS_P_Forge` has a `SMOKE` marker at [-0.129, 0.141, 1.851].
- `WS_P_Manifold` has a `SMOKE` marker at [-0.5, -0.5, 1.2].

`pieces.json` contains local bounds, grid sizes, materials and per-chunk physics estimates. `rig.json` indexes rigid motions, smoke markers and fracture node names. Each chunk origin is its estimated centre of mass. Volumes are in m³ and masses in kg. The build integrates closed mesh components, using 7850 kg/m³ for steel, 2400 for masonry, 600 for wood and 2500 for glass. Nominal sheet stock is estimated from surface area and gauge for hollow equipment. `grossVolume` is the corresponding mesh volume before that allowance. Fasteners, pressed joints and fitted assemblies can interpenetrate locally. These are game physics estimates, not engineering weights or a guarantee of zero collision penetration. Closed shells are joined within each node and are not all boolean-unioned. Fractures use removable assemblies, matched torn plates, welded courses and split glazing. They have no dynamic bending simulation.

## Surface library

All textures were made procedurally for this kit. Each set uses 4096 × 4096 PNGs. Base color and emission use sRGB, normal uses OpenGL +Y, ORM uses linear red occlusion, green roughness and blue metalness. The same PNGs are embedded in the placement files. Reuse materials by name. UV0 reuses trim regions with different offsets. The lowest linear density measured across the intact triangles exceeds 1024 px/m. Cylinder sides use developed strips and narrow sloping triangles have local planar correction.

- `WS_P_Alloy` covers dark iron, worn steel, pale cladding and oxidized trim.
- `WS_P_Enamel` covers amber, oxide red, grey-green paint and rubber.
- `WS_P_Stock` covers timber, refractory or concrete, photovoltaic cells and label stock.
- `WS_P_Inside` covers fracture interfaces.
- `WS_P_Glow` adds coal, work light, screen and beacon emission.

- `textures/T_WS_P_Alloy_BaseColor.png`
- `textures/T_WS_P_Alloy_Normal.png`
- `textures/T_WS_P_Alloy_ORM.png`
- `textures/T_WS_P_Enamel_BaseColor.png`
- `textures/T_WS_P_Enamel_Normal.png`
- `textures/T_WS_P_Enamel_ORM.png`
- `textures/T_WS_P_Glow_BaseColor.png`
- `textures/T_WS_P_Glow_Emissive.png`
- `textures/T_WS_P_Glow_Normal.png`
- `textures/T_WS_P_Glow_ORM.png`
- `textures/T_WS_P_Inside_BaseColor.png`
- `textures/T_WS_P_Inside_Normal.png`
- `textures/T_WS_P_Inside_ORM.png`
- `textures/T_WS_P_Stock_BaseColor.png`
- `textures/T_WS_P_Stock_Normal.png`
- `textures/T_WS_P_Stock_ORM.png`

## Review and verification

The preview scenes were loaded from the GLBs. Cycles used CPU rendering at 1600 × 1200 with 64 adaptive samples and denoising. The first proof pass used a 2048 px texture cap on some views. The final pass removed the cap. The floor and roof use layout.json placements, grey context geometry and a 2 m ground camera for the bay. The scale reference is 1.8 m tall.

After the first complete render set I moved the dish yoke and ribs behind the bowl, added tank dome seams, backed the pegboard with mounting rails and a lamp lead, terminated the monitor cables at the desk and trimmed the cage plinth. I revised the UVs on pipes, bevels and long beams, then re-exported the set. In the presentation scenes I spaced the rows further apart, moved the lineup camera back, shifted the detail shot to the workbench, and added ceiling and light supports to the bay.


Each intact triangle has a unique match on the fractured exterior including material and UVs. The binary audit checks names, node transforms, geometry counts, material maps and embedded PNG hashes, triangle and UV degeneracy, directed edge closure after accounting for UV splits, and aggregate exterior area and volume of the two states. It does not test Unreal import, Nanite, physics or gameplay.

## Rebuild locally

Run from this folder in PowerShell. Use Python 3 with NumPy, Pillow, SciPy and OpenCV. The launcher isolates Blender's user resources in review/ and suppresses helper windows. Scripts and source references are included. Rebuilding replaces the generated files.

```powershell
python scripts/run.py version
python scripts/run.py py scripts/textures.py
python scripts/run.py build
python scripts/run.py render repeat Forge LiftPost PartsRack ToolBench Workbench FuelCage Desk SolarRow Dish Mast Fan Tank Hvac Manifold PipeRun Crate
python scripts/run.py py scripts/merge.py
python scripts/run.py render assembly shots lineup floor roof
python scripts/run.py py scripts/check.py
python scripts/run.py py scripts/surface.py
python scripts/run.py py scripts/package.py
```
