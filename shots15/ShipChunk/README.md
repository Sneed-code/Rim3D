# ShipChunk

ShipChunk is a 2 × 2 cell salvage prop for Rim3D. The wreck has two peeled hull skins with exposed ribs and crushed honeycomb. A black-blue heat shield, snapped conduits, and a fractured avionics board face the salvage side. The dirt and leaf litter are part of the same prop.

## Mesh and placement

| Property | Value |
| --- | --- |
| Blender dimensions, X × Y × Z | 2.0185 × 1.9100 × 1.3053 m |
| Exported triangles | 10,426 of 12,000 |
| Mesh object | `Chunk` |
| `Chunk` origin | `(0, 0, 0)` at the footprint centre on the ground plane |
| Transform | Unit scale, with orientation and placement applied to the vertices |
| Blender axes | Right-handed, +Z up and −Y forward |
| GLB axes | Right-handed, +Y up and +Z forward, in metres |
| UVs and material | One non-overlapping UV0 atlas and one opaque PBR material |

The wreck, torn parts, and debris move as one static mesh. The file contains a single node with no rig or animation.

## Files

- [`ShipChunk.glb`](ShipChunk.glb) contains the mesh and the three embedded texture maps.
- [`ShipChunk_BaseColor.png`](ShipChunk_BaseColor.png) is 2048 × 2048, sRGB. It contains paint, surface colour, and wear. Lighting, shadows, and AO are excluded from this map.
- [`ShipChunk_Normal.png`](ShipChunk_Normal.png) is 2048 × 2048, linear tangent-space OpenGL (+Y).
- [`ShipChunk_ORM.png`](ShipChunk_ORM.png) is 2048 × 2048, linear. Red stores ambient occlusion, green stores roughness, and blue stores metallic.
- The 1600 × 1200 studio previews show the [front](preview_front.png), [right side](preview_side.png), [elevated three-quarter](preview_34.png), [salvage detail](preview_close.png), and [scale beside a 1.80 m reference](preview_scale.png). The [2340 × 1284 contact sheet](contact_sheet.jpg) presents all five in a 2 × 3 grid and uses JPEG quality 85.

## Rebuild and review

The mesh and textures are original procedural work. Run `python build_shipchunk.py` here with Python, NumPy, Pillow, and Blender 5.x installed. Use `--blender "path/to/blender.exe"` to select a specific installation. The script keeps intermediate Blender files and logs in `.shipchunk_build` and places the delivery files in this folder. `python build_shipchunk.py --stage verify` checks the existing export and previews.

The first render pass showed an unsupported rear edge, a sharp earth perimeter, and similar highlights on the torn alloy and heat shield. The revision added a folded rear ground contact, reshaped the soil berm, thinned and dirtied the torn edges, and varied the cool glaze and char across the tiles. It also rerouted exposed conduits and subdued the board traces. Fully enclosed triangles were removed before export.

The final GLB was re-imported into a fresh Blender 5.3 Beta scene and rendered in Cycles. Static checks verified the single mesh and material, triangle budget, UV0 overlap, dimensions, and embedded textures against the three PNGs. All files listed in the brief are complete. Live Unreal import remains unverified.
