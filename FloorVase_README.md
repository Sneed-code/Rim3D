# FloorVase — Rim3D Game Asset

Photoreal, game-ready decorative corner **floor vase with dried pampas grass, bleached dried fan palm leaves, and dried bunny-tail grass heads** built for Rim3D (Unreal Engine 5.8).

## Final Dimensions (Metres)
- **Overall Bounding Box (X × Y × Z)**: **0.660 m × 0.393 m × 1.479 m**
  - X range: `-0.345 m` to `+0.316 m`
  - Y range: `-0.184 m` to `+0.210 m`
  - Z range: `0.000 m` to `+1.479 m` (bottom rests flush at `z = 0.000 m`)
- **Ceramic Amphora Vase Body**: ~`0.342 m` maximum belly diameter × `0.621 m` height (narrow neck ~`0.113 m` diameter, flared rolled lip ~`0.141 m` diameter).
- **Dried Botanicals**: 6 pampas plumes rising to `~1.48 m` apex, 2 solid accordion-pleated bleached fan palm leaves (`~0.95 m` and `~1.12 m` reach), and 7 fuzzy bunny-tail grass heads (`~0.76 m` to `~1.05 m`), all stalks seated deep inside the vase neck throat (`z = 0.42 m`).

## Geometry & Budget
- **Total Triangle Count**: **34,760 tris** (budget: `40,000 tris`)
  - Amphora vase, recessed foot, inner throat & pulled clay loop handles: `6,992 tris`
  - Dried botanicals (6 plush pampas plumes with 2,070 3D feathery wisps, 2 manifold pleated fan palms, 7 bristled bunny-tail grass heads, 15 stalks): `27,768 tris`
- **Mesh Integrity**: 100% opaque closed/manifold geometry (zero alpha masks or transparency), zero n-gons, consistent outward normals, applied transforms (`scale = (1, 1, 1)`), clean non-overlapping UV0 across all faces.

## Object Names & Pivots
- **`FloorVase`** (single static mesh object containing 2 material slots: `M_FloorVase_Ceramic` and `M_FloorVase_Botanicals`)
  - **Origin / Pivot**: `(0.0, 0.0, 0.0)` — bottom centre of the vase foot, resting flush at `z = 0.000 m`.
  - No moving/swappable sub-parts were specified in the brief, so all static geometry is joined into the main `FloorVase` mesh object per brief guidelines.

## Axis Convention
- **Blender Source Convention (Building / Prop)**: `+Z` up, front hero view facing `-Y`, footprint centred on `(0, 0)`, bottom at `z = 0`.
- **glTF Export (`FloorVase.glb`)**: Exported with Blender's glTF 2.0 exporter at default settings (`export_yup=True`, metres, textures embedded). Re-importing `FloorVase.glb` into Blender restores `+Z` up, `-Y` front, `(1, 1, 1)` scale, and `z = [0.000, 1.479]` m.

## Materials & Textures (2 Materials, 2048×2048 PNG, Embedded in GLB)
All textures are 100% procedurally generated/painted with pure unlit albedo in BaseColor (no baked lighting/shadows/AO in BaseColor), OpenGL `+Y` tangent-space Normal maps, and Cycles GPU raytraced Ambient Occlusion packed into ORM Red.

| Material | Texture File | Resolution | Color Space | Channel Layout / Contents |
| :--- | :--- | :---: | :---: | :--- |
| `M_FloorVase_Ceramic` | `FloorVase_Ceramic_BaseColor.png` | 2048×2048 | sRGB | Aged matte white kaolin slip, hand-painted burnt-umber geometric band, exposed raw terracotta foot & scalloped lip chips, settled dust & floor grime |
| `M_FloorVase_Ceramic` | `FloorVase_Ceramic_Normal.png` | 2048×2048 | Non-Color | OpenGL (+Y) wheel-throwing striations, slip thickness ridges, fine clay grog pits, hairline crazing, fractured rim chip edges |
| `M_FloorVase_Ceramic` | `FloorVase_Ceramic_ORM.png` | 2048×2048 | Non-Color | **R**: Cycles-baked AO × micro-AO, **G**: Roughness (`0.56–0.98`), **B**: Metallic (`0.0`) |
| `M_FloorVase_Botanicals` | `FloorVase_Botanicals_BaseColor.png` | 2048×2048 | sRGB | Bleached straw fan palm blades with woody hastula & toasted tips, silky cream-beige pampas fronds, velvety bunny-tail heads, tan reed stalks with woody nodes |
| `M_FloorVase_Botanicals` | `FloorVase_Botanicals_Normal.png` | 2048×2048 | Non-Color | OpenGL (+Y) parallel palm leaf veins & midribs, feathery pampas barbs, fuzzy glume grain, vertical stalk fibers & nodes |
| `M_FloorVase_Botanicals` | `FloorVase_Botanicals_ORM.png` | 2048×2048 | Non-Color | **R**: Cycles-baked AO (soft floor for airy plumes) × micro-AO, **G**: Roughness (`0.52–0.96`), **B**: Metallic (`0.0`) |

## Deliverables Included
- `FloorVase.glb` — Final glTF 2.0 binary asset with embedded PBR textures (`12.25 MB`)
- `FloorVase_Ceramic_{BaseColor,Normal,ORM}.png` & `FloorVase_Botanicals_{BaseColor,Normal,ORM}.png` — 2048×2048 PBR texture sets
- `preview_front.png`, `preview_side.png`, `preview_34.png`, `preview_close.png`, `preview_scale.png` — 1600×1200 Cycles OPTIX studio renders from the re-imported GLB
- `contact_sheet.jpg` — 2×3 studio contact sheet (`2400×1200`, JPEG quality 85)
- `preview_anim.gif` — 36-frame smooth 360° turntable loop from the re-imported GLB (`640×480`)
- `build_floorvase.py` & `render_previews.py` — Fully reproducible headless Blender 5.3 build and preview scripts

## Rebuilding from Scratch
```powershell
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P build_floorvase.py
& "C:\Program Files\Blender Foundation\Blender 5.3\blender.exe" -b --factory-startup -P render_previews.py -- --anim
```

## Self-Critique & Improvement Passes
- **Pass 1 → Pass 2**:
  - Fixed a 180° frame-flip twist pinch on both clay amphora handles using continuous parallel-transport framing.
  - Reshaped lip chips from tall vertical wedges into shallow, scalloped horizontal rim fractures with rich iron-oxide terracotta clay and a pale fractured slip edge halo.
  - Upgraded ceramic textures to domain-warped seamless FBM (eliminating subtle grid regularity), deepened throwing-ring relief, added hairline crazing, colonial dust patina, and richer hand-brushed umber geometry.
  - Reallocated ~5k vase triangles into 345 softer, denser, upward-sweeping feathery wisps per pampas plume (2,070 total) with natural S-curve sway and a softer botanical AO interior floor.
  - Replaced the flat studio floor disk with a seamless 360° curved cyclorama and adjusted camera distances so the entire asset and 1.80 m scale figure frame cleanly with no cropping.
- **Pass 2 → Final Micro-Polish**:
  - Softened repetitive horizontal slip-wear dashes on the upper shoulder using a broad warped wear mask.
  - Eliminated stray dark AO-margin speckles on tightly packed botanical wisp UV cells.
  - Refined `preview_close.png` framing to showcase the painted geometric band, handles, throwing rings, chipped terracotta lip, stalks, bunny-tail grass, and pleated fan palm together.

## Unfinished Items
- None — all asset geometry, 2048×2048 PBR textures, Cycles AO baking, glTF export verification, studio previews, 360° turntable GIF, contact sheet, and documentation are complete.
