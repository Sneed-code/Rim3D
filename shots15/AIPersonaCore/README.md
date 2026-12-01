# AIPersonaCore

A hand-carried archotech mind core for Rim3D. Three curved, milled alloy ribs protect a faceted milky-blue crystal. The front connector is cut into the base and contains eight gold contacts.

## Mesh and axes

| Measure | Value |
|---|---|
| Blender size (X × Y × Z) | 0.196829 × 0.192185 × 0.154830 m |
| Triangle count | 7,518 of 8,000 |
| UV and material | One shared UV0 atlas, 176 padded charts, one PBR material |
| Source units | Metres, with unit scale on both objects |
| Preview scale reference | 1.800 m from sole to crown |

| Mesh | Triangles | Blender pivot (X, Y, Z) | Function |
|---|---:|---|---|
| `Core` | 7,358 | (0, 0, 0) m | Bottom-centre placement pivot. Cage, collars, socket, contacts and fasteners form one watertight shell. |
| `Crystal` | 160 | (0, 0, 0.085) m | Crystal-centre pivot. Independent mesh for a runtime emissive pulse. |

Blender uses **+Z up** and **−Y front**, with the port on the front. The default Blender glTF export converts this to **+Y up** and **+Z front**. The `Core` origin is at floor height, and the `Crystal` pivot is (0, 0.085, 0) m in glTF coordinates.

## Textures

All four maps are original procedural 2048 × 2048 PNGs. The GLB embeds the same pixel data.

| File | Encoding and use |
|---|---|
| `AIPersonaCore_BaseColor.png` | sRGB surface colour. Lighting and AO are independent of this map. |
| `AIPersonaCore_Normal.png` | Linear tangent-space normal, OpenGL +Y. |
| `AIPersonaCore_ORM.png` | Linear packed map. Red is ambient occlusion, green is roughness, and blue is metallic. |
| `AIPersonaCore_Emissive.png` | sRGB emission mask with a black cage and concentrated cyan light along the crystal fractures. |

The GLB stores the emissive map with a static glTF emissive strength of 5.8. In Unreal, assign a dynamic material instance to `Crystal` and drive the emissive multiplier over time for the slow pulse. When importing the PNG normal directly into a DirectX-style Unreal normal setup, invert its green channel. Unreal import and in-game pulse wiring remain to be verified in the target project.

## Previews and review

- `preview_front.png` and `preview_side.png` show the connector and side profile.
- `preview_34.png` shows the crown, crystal and cage from above-front.
- `preview_close.png` shows the recessed connector, cradle and fracture detail.
- `preview_scale.png` shows the asset beside a 1.800 m neutral-grey human silhouette.
- `contact_sheet.jpg` collects the five 1600 × 1200 renders in a two-column, three-row grid. It is 2304 × 2766 px, saved at JPEG quality 85.

All five deliverable views were rendered from a fresh GLB import in Blender 5.3 Beta, using Cycles on the RTX 5080. The preview scene supplies the grey studio, lights and scale figure.

The first preview set exposed a gap under the crystal, bright collars, overly uniform brushing and weak fracture light. The revision seats the crystal on a shaped bearing, mills a recessed channel into each rib, darkens and varies the alloy patina, and gives the branched fractures a clearer emission profile. The cage fittings were joined to remove buried interface faces. The revised GLB was re-imported and rendered again, and the exported UV0 was checked for overlap.

## Rebuild

Use Python 3.13 with Pillow and Blender 5.x. Blender supplies NumPy. From this folder, run:

```powershell
python build_asset.py
```

The launcher selects the installed Blender 5.3 Beta first and runs exports and renders headlessly. Use `--blender <path>` to pick a different Blender 5.x binary. `--stage export` regenerates the model and maps, `--stage preview` renders the existing GLB, and `--draft` rebuilds the baseline in a local scratch folder. The build modules beside the launcher contain the procedural geometry, atlas generation, glTF export checks and studio setup.
