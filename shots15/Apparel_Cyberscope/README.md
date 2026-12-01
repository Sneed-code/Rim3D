# Apparel_Cyberscope

Rigid wearable targeting goggles for Rim3D. The front assembly pairs two recessed main lenses with an offset zoom optic over the wearer's right eye. A coiled cable joins the left temple to the strap-mounted power pod.

## Geometry and fit

| Measurement | Blender X × Y × Z |
| --- | --- |
| Complete asset | 0.2039 × 0.2866 × 0.0759 m |
| Rigid front and temples | 0.1896 × 0.2005 × 0.0726 m |

- **Mesh** — `Goggles`, 8,029 triangles with applied transforms, non-overlapping UV0, and two material slots sharing one atlas layout. Fully buried mounting triangles were culled.
- **Origin and orientation** — Blender metres, with the origin at the centre of the head at ear height, +Z up, and the face toward −Y. The default Blender glTF export converts to +Y up and +Z forward. The lowest mesh point is at Blender Z = −0.0216 m in its delivered orientation.
- **Zoom hinge** — The nominal pivot is (−0.0830, −0.1476, 0.0385) m in Blender coordinates. Its forward axis is (−0.2231, −0.9748, 0.0000). The swing arm, optics, strap, buckle, pod and cable are all joined to `Goggles` in the worn pose. The optional `ZoomArm` empty was omitted. The mesh is unrigged.
- **Fit reference** — The front and side fit views use the CC0 MakeHuman base body scaled to 1.800 m. The ears and exposed scalp remain clear in the reference views. The fit figure is preview-only.

## Texture files

All four PNGs are 2048 × 2048 and embedded in `Apparel_Cyberscope.glb`. The gunmetal, polymer, textiles, lens coatings, and wear are procedurally authored.

| File | Data |
| --- | --- |
| `Apparel_Cyberscope_BaseColor.png` | sRGB pigment and wear. Lighting, shadows, and AO are excluded. |
| `Apparel_Cyberscope_Normal.png` | Linear tangent-space OpenGL (+Y) normal map. |
| `Apparel_Cyberscope_ORM.png` | Linear packed AO in red, roughness in green, and metallic in blue. |
| `Apparel_Cyberscope_Emissive.png` | sRGB mask for the cyan status and reticle LEDs. |

`Cyberscope | Chassis` uses the emissive map. `Cyberscope | Coated optics` shares the base colour, normal, and ORM maps and carries glTF clear coat and transmission settings.

## Previews and rebuild

The six 1600 × 1200 PNGs were rendered in Cycles from the exported GLB re-imported into clean Blender scenes. `preview_front.png`, `preview_side.png`, `preview_34.png`, and `preview_close.png` show the asset alone. `preview_scale.png` shows it worn by the full-height reference, and `preview_head.png` pairs close front and side fit views. `contact_sheet.jpg` contains the five standard views in a 2 × 3 grid at 2400 × 1200 and JPEG quality 85.

The improvement pass restrained the studio reflections, separated the alloy and matte polymer finishes, refined the lens coatings and wear, seated the fasteners and zoom hinge, and improved the cable and pod mount. The fit views were reframed and the scale figure uses the standing base pose.

Run `python run_background.py build` followed by `python run_background.py render`. The wrapper uses Blender 5.3 Beta in background mode. Set `CYBERSCOPE_BLENDER` to use another Blender 5.x executable with NumPy and Pillow. For the fit renders, set `CYBERSCOPE_HEAD_OBJ` if the local MakeHuman base OBJ has moved. Exporting the goggles does not depend on the reference.

The requested files are complete. The package was verified with a Blender GLB round trip. Unreal project import has not been tested.
