# NeuralSupercharger

Neural charging chair for Rim3D’s tropical frontier. A white ceramic and graphite seat sits on a machined plinth, with a capacitor bank feeding a copper horseshoe coil behind the sitter. The halo has smoke-tinted glazing and blue emitter nodes. The armrest console uses abstract emissive glyphs.

## Mesh and placement

| Measurement | Value |
| --- | --- |
| Overall bounds in Blender X × Y × Z | 1.023 × 2.021 × 1.867 m |
| Game footprint | 1 × 2 cells, centred at the plinth |
| Triangles | 11,940 of 12,000 |
| Materials | 2, a shared PBR atlas and smoke-tinted glazing |
| UVs | One non-overlapping UV0 set, with padded islands |

All coordinates are in metres. Blender uses +Z up, the long side runs along Y, and the sitter faces −Y. The plinth rests at Z = 0. Blender’s default glTF export maps Blender `(X, Y, Z)` to glTF `(X, Z, −Y)`, so the GLB is +Y up and its front faces +Z.

| Part | Blender XYZ pivot or position (m) | Purpose |
| --- | --- | --- |
| `Body` | (0.000, 0.000, 0.000) | Static assembly at footprint centre. 8,036 triangles. |
| `Halo` | (−0.102, +0.570, 1.728) | Independent 3,904-triangle coil assembly. Rotate about local +Z at the rear swivel mount. |
| `Seat` | (−0.102, −0.277, 0.657) | Empty transform at the sitting point, facing the asset front by convention. |

## Textures

Each map is a 2048 × 2048 RGB PNG and is embedded in `NeuralSupercharger.glb`. The authored textures are procedural.

| File | Interpretation |
| --- | --- |
| `NeuralSupercharger_BaseColor.png` | sRGB pigment, wear and markings. Lighting and AO are separate. |
| `NeuralSupercharger_Normal.png` | Linear tangent-space normal, OpenGL +Y. |
| `NeuralSupercharger_ORM.png` | Linear packed map with R ambient occlusion, G roughness and B metallic. |
| `NeuralSupercharger_Emissive.png` | sRGB emission mask and colour for the halo nodes, status lights and console. |

## Review and rebuild

The five 1600 × 1200 previews were rendered with Cycles from the exported GLB re-imported into a clean Blender 5.3 Beta scene. The scale view includes a mannequin measured to 1.800 m. `contact_sheet.jpg` presents all five views in a 2-by-3 grid at JPEG quality 85.

The first render review exposed a shell intersection at the seat crease, angular cable bends, and dust that read as broad stains. The second pass reshaped the cushion junction, made the cable bends continuous, and broke the dust into finer deposits. The halo received localised heat damage, clearer glazing and a deeper blue emission colour. The close-up was reframed to include the rear mount, and the final fit check seated the fasteners and rear cable ends against their mounts.

Run `python rebuild.py` with NumPy, Pillow and Blender 5.3 Beta installed. Use `--blender PATH` to select another Blender executable or `--cpu` to render without a Cycles GPU. `build_asset.py` builds the model and exports the GLB. The scripts in `source/` generate the atlas, render the clean import and verify the exported mesh, UVs, texture contents and image dimensions.

The asset delivery is complete. Unreal Engine 5.8 import and in-game rotation or pulsing remain untested. The GLB supplies the halo mesh and pivot, the emission map and the seat marker for game integration.
