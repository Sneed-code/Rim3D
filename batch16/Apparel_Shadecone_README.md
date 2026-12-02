# Apparel_Shadecone

A handwoven palm-strip sun hat for Rim3D. Sun-faded twill, a rewrapped bamboo rim, a sweat-darkened lining and a knotted cotton cord give the hat the wear of a field repair.

## Mesh and fit

| Property | Final value |
| --- | --- |
| Blender bounds (X × Y × Z) | **0.5023 × 0.4946 × 0.3036 m**, including the hanging cord |
| Cone shell height | About **0.145 m** from crown to the lowest point of the bound rim |
| Mesh and budget | **Hat**, 2,954 triangles of 3,000 |
| Materials and UVs | One material, one non-overlapping UV0 atlas |
| Pivot and orientation | **Hat** origin at (0, 0, 0), centered on the head at ear height. Blender uses metres, +Z up and −Y forward. glTF export uses metres, +Y up and +Z forward. |
| Fit | The lining opening is approximately **0.573 m** around. The 1.80 m MakeHuman reference measures approximately **0.57 m** just below the lining lip. |
| Parts | The shell, lining, cord, knots and split strands travel together as **Hat**. The mesh has identity scale and no rig. |

Use the ear-height pivot for wear placement. For the ground item, place the mesh on its side and set floor contact from the rotated bounds. The cord holds its modeled shape in both uses.

## Files

- `Apparel_Shadecone.glb` is the asset exported with Blender's default glTF settings. The three maps are embedded.
- `Apparel_Shadecone.blend` is the editable Blender 5.3 Beta source with packed maps. Select the file in Codex and choose **Blender 5.3 Beta** to inspect it.
- `Apparel_Shadecone_BaseColor.png` is a 2048 × 2048 sRGB material-colour atlas with no baked lighting, shadow or AO.
- `Apparel_Shadecone_Normal.png` is a 2048 × 2048 OpenGL (+Y) tangent-space normal map. Flip green when using the standalone PNG in a DirectX-normal setup.
- `Apparel_Shadecone_ORM.png` is a 2048 × 2048 linear map. Red is ambient occlusion, green is roughness and blue is metallic.
- `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, `preview_scale.png` and `preview_head.png` are 1600 × 1200 Cycles renders made from a fresh GLB import. `contact_sheet.jpg` shows all six in a 2-row, 3-column grid at 2400 × 1513 and JPEG quality 85.
- `makehuman_fit_reference.npz` contains the CC0 MakeHuman base used for the two fit renders. The reference figure is preview-only.

## Rebuild and check

With Blender 5.x and a Python environment containing NumPy and Pillow, run the following in this folder. The launcher prefers the installed Blender 5.3 Beta and accepts a `SHADECONE_BLENDER` executable override.

```powershell
python run_shadecone.py build
python run_shadecone.py preview
python verify_shadecone.py
```

The build scripts generate the geometry and all texture data from scratch. The preview scripts use the included reference mesh. To rerun the first-pass geometry and material settings without overwriting the delivery, append `--first` to both launcher commands. The output goes into `work/first`.

## Review and validation

The first studio renders showed a pale, even crown and a lining that read too smooth. The improvement pass deepened leaf-to-leaf colour variation, strengthened the weave relief, added split fibres, darkened the lining at contact areas and made the rim repair visible. The second review adjusted the camera and used the MakeHuman eye inserts for a clearer head-fit image.

The final GLB was checked for triangle count, outward winding, UV coverage and agreement between the embedded and standalone texture data. The six renders and contact sheet were inspected. The fit was checked on the neutral MakeHuman figure. In-engine import and hair overlap on specific characters remain unverified.

