# Apparel_Bandolier

A worn leather cross-chest bandolier with a padded shoulder, eight brass-capped cartridges in woven loops, three canvas snap pouches, and a cast hip buckle. Sized for a roughly 0.95 m adult chest with a 0.052 m main strap. The scale render shows the worn fit on a 1.80 m reference figure.

| Geometry | Value |
| --- | --- |
| Blender bounds (X × Y × Z) | 0.449117 × 0.358735 × 0.615608 m |
| Triangles | 4,936 of 5,000 |
| Mesh object | `Belt`, including the mounted pouches, loops, cartridges, and hardware |
| Origin and pivot | `(0, 0, 0)` at the center of the chest at nipple height |
| Transform | Identity rotation and unit scale |
| UVs and material | One padded, non-overlapping UV0 atlas and one PBR material |

Blender uses meters, +Z up, and −Y front. The belt crosses from the wearer's left shoulder (+X) to the right hip (−X). The default Blender GLB exporter writes meters, +Y up, and +Z front. For a static face-up dropped placement in Blender coordinates, rotate the worn mesh −90° about X and raise its pivot 0.156174 m above the floor.

## Files

- `Apparel_Bandolier.glb` is the game mesh with all three 2048 × 2048 textures embedded.
- `Apparel_Bandolier.blend` is the editable Blender 5.3 source with packed textures.
- `Apparel_Bandolier_BaseColor.png` is sRGB pigment and wear, with lighting and occlusion kept in separate channels.
- `Apparel_Bandolier_Normal.png` is the linear, OpenGL (+Y) tangent-space normal map.
- `Apparel_Bandolier_ORM.png` is linear packed ambient occlusion (R), roughness (G), and metallic (B).
- `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, and `preview_scale.png` are 1600 × 1200 Cycles renders of the re-imported GLB.
- `contact_sheet.jpg` shows the five views in a two-row, three-column grid at 2388 × 1258, JPEG quality 85.

## Review and verification

The first five renders showed pale leather, uniform pouch faces, and a shoulder doubler that appeared to lift off the main strap. The second pass seated the doubler, revised the pouch proportions and stitching, added canvas creases and leather edge abrasion, and refined the buckle seating and metal wear. The final scale render uses a grey mannequin and neutral studio lighting.

The build checks the source mesh for manifold edges, degenerate faces, and triangle count. The verifier checks the exported geometry and transforms, samples UV0 for overlaps, and confirms that all three embedded textures match the standalone PNGs and that the GLB shares the ORM texture between occlusion and metallic-roughness.

## Rebuild

Run these commands from this folder with Blender 5.x and a system Python with NumPy, Pillow, and SciPy. The launcher prefers the installed Blender 5.3 Beta. Set `BANDOLIER_BLENDER` to another Blender 5.x executable if needed.

```powershell
python run_blender.py build_asset.py
python run_blender.py render_previews.py
python verify_asset.py
```

The asset is complete for the requested static deliverables. The worn and dropped placements use the same rigid mesh. In-engine import and character attachment were not tested in Unreal.
