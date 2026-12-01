# MechSerumResurrector

An upright 140 mm Rim3D ground item with a gold-anodised cage, ribbed steel injector collar and two chambers of crimson serum with gold flecks. Small caution stripes, milled fasteners and worn contact surfaces are painted into the material maps.

## Mesh and scale

The Blender bounding box is **0.0328 × 0.0331 × 0.1400 m (X, Y, Z)**. The final GLB contains **2,996 triangles** across three named meshes, two materials and one padded UV set. All three meshes have unit scale.

| Mesh | Triangles | Origin in Blender metres | Contents |
| --- | ---: | --- | --- |
| `MechSerumResurrector` | 1,692 | (0, 0, 0) | Cage, injector collar and ground-contact foot |
| `Vial` | 944 | (0, 0, 0.0665) | Two glass sleeves, ferrules and central manifold. The origin is on the insertion axis at the manifold centre. |
| `Fluid` | 360 | (0, 0, 0.0665) | Two fill volumes aligned to the vial pivot for swapping. |

Blender uses metres, +Z up and −Y toward the front. The body origin is at the centre of the base on the ground plane. The default Blender glTF exporter converts the GLB to +Y up, with the front facing +Z and the shared vial and fluid origin at (0, 0.0665, 0) m.

## Textures

All four procedural maps are 2048 × 2048 PNGs. The GLB embeds them and uses `TEXCOORD_0` throughout. The glass uses a separate transmission material.

| File | Colour space and usage |
| --- | --- |
| [MechSerumResurrector_BaseColor.png](MechSerumResurrector_BaseColor.png) | sRGB surface colour without baked lighting, shadows or AO |
| [MechSerumResurrector_Normal.png](MechSerumResurrector_Normal.png) | Linear OpenGL tangent-space normal, +Y |
| [MechSerumResurrector_ORM.png](MechSerumResurrector_ORM.png) | Linear packed occlusion (R), roughness (G) and metallic (B) |
| [MechSerumResurrector_Emissive.png](MechSerumResurrector_Emissive.png) | sRGB static emission for the serum pulse line, gold flecks and manifold indicators |

## Previews and review

The [front](preview_front.png), [side](preview_side.png), [three-quarter](preview_34.png), [detail](preview_close.png) and [scale](preview_scale.png) previews are 1600 × 1200. They were rendered in Cycles on an RTX 5080 after importing the exported GLB into a fresh Blender scene. The scale view places a plain 1.8 m silhouette next to the prop. [contact_sheet.jpg](contact_sheet.jpg) shows all five views in a two-row, three-column grid at 2384 × 1264, JPEG quality 85.

The first render showed coarse metal grain, faceting at the injector collar and glass glare that obscured the serum. The improvement pass increased the radial resolution of the collar and ampoules, replaced the coarse rail grain with shorter abrasion, rebuilt the foot as a continuous mesh and adjusted the liquid and studio reflections to reveal the menisci and the emissive line. All five previews were rerendered after the changes.

The final GLB was checked for mesh names, unit transforms, dimensions, triangle count, outward winding, degenerate triangles, UV0 overlap at atlas resolution and exact pixel matches between its embedded textures and the separate PNGs.

## Rebuild and handoff

Run `python run_asset.py final` from this folder with NumPy and Pillow installed and Blender 5.3 Beta available at the path in the launcher. The launcher runs [build_asset.py](build_asset.py) headlessly, calls [paint_textures.py](paint_textures.py) for the atlases and uses [make_contact_sheet.py](make_contact_sheet.py) for the final grid. The `first` mode renders a pre-refinement variant in `_first_review`.

The requested files are complete. There is no rig. The pulse line uses static emission. The GLB and previews were verified in Blender. Unreal Engine import and the in-engine appearance of its glass transmission remain unverified.
