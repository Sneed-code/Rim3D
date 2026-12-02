# Apparel_ArmorHelmetMechCommander

A closed graphite command helmet for Rim3D. Its wraparound visor carries a segmented cyan HUD line. The wearer’s right temple houses a three-optic sensor cluster, and the left cheek supports the command mast. The shell includes a reinforced jaw, a louvered breather, ear cups, and a padded neck seal.

## Model and fit

| Property | Value |
| --- | --- |
| Dimensions, Blender X × Y × Z | 0.27004 × 0.28188 × 0.28993 m, including the mast |
| Mesh | `Helmet`, 8,980 triangles, one material, one non-overlapping UV set (`UV0`) |
| Origin and pivot | `(0, 0, 0)`, centered on the fitted head at ear height |
| Blender orientation | Metres, +Z up, face toward −Y, wearer’s right toward −X |
| glTF orientation | Metres, +Y up, face toward +Z, Blender exporter defaults |
| Transform | Applied rotation and unit scale. All components are fixed to `Helmet`. |
| Fit reference | 1.80 m CC0 MakeHuman base body, adjusted to a 0.57 m head section near ear height |

For inventory placement in Blender coordinates, raise the head-origin pivot by 0.12593 m to place the lowest point at floor height. The GLB contains the single wearable mesh. Equipping it and hiding hair are game-side behaviors. The brief requires no rig.

## Textures

The four 2048 × 2048 PNGs are also embedded in the GLB and packed in the editable Blender file. Their names use the `Apparel_ArmorHelmetMechCommander_` prefix.

| Suffix | Encoding and purpose |
| --- | --- |
| `BaseColor.png` | sRGB surface color with original procedural wear, dust, exposed alloy, and generic warning marks. Lighting and ambient occlusion are separate. |
| `Normal.png` | Linear tangent-space OpenGL normal map (+Y), including fine wear, knurling, and fastener recesses. |
| `ORM.png` | Linear packed ambient occlusion in red, roughness in green, and metallic in blue. |
| `Emissive.png` | sRGB emission for the visor HUD and small status accents. |

## Previews and review

The six PNGs are 1600 × 1200 Cycles renders of the GLB re-imported into a clean Blender 5.3 Beta scene. `preview_front.png`, `preview_side.png`, `preview_34.png`, and `preview_close.png` show the helmet in a neutral studio. `preview_scale.png` shows it worn on the full 1.80 m figure, and `preview_head.png` shows the head and neck fit. `contact_sheet.jpg` shows all six in two rows of three at 2400 px wide, JPEG quality 85.

The first six renders showed a shell that read too silver, overly continuous wear along the crown seams, and an optical package that looked detached from its mount. The revision darkened the graphite coating, reserved high metallic values for exposed alloy, interrupted the abrasion, keyed the optics into a temple adapter, and added finer visor markings. A geometric fit check prompted a second revision to the inner neck seal. The final re-import had no surface intersections with the fitted MakeHuman reference.

The GLB checks confirmed triangulation, non-overlapping UVs, and pixel equality between the embedded maps and the standalone PNGs. The editable Blender file reopened with the four packed maps. All requested files are complete. Unreal integration remains untested.

## Rebuild and inspection

Run `python run_asset.py all` with NumPy and Pillow installed. The launcher uses the installed Blender 5.3 Beta path when present and otherwise uses `blender` on PATH. It runs Blender in the background, writes intermediate logs under `_review`, and uses the RTX 5080 through OptiX when available. Add `--first-pass` to reproduce the original review set under `_review`. Run `python run_asset.py fit` for the reference intersection check or `python run_asset.py verify` for the file checks.

`build_asset.py` defines the mesh, UV charts, packed material, and GLB export. `paint_atlas.py` paints the original texture maps. `render_asset.py` re-imports the GLB and produces the studio views, and `verify_asset.py` assembles the contact sheet and audits the files. `makehuman_fit_reference.npz` is the reshaped preview-only MakeHuman body, derived from the CC0 MakeHuman base mesh credited to Data Collection AB, Joel Palmius, and Jonas Hauquier.

To inspect the editable `Apparel_ArmorHelmetMechCommander.blend` file interactively, choose **Blender 5.3 Beta** in Codex’s **Open** menu.
