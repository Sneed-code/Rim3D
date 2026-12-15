# WallKit_Slate — Modular Coursed Split-Slate Wall Kit

Photorealistic, game-ready modular stacked slate wall kit built for **Rim3D** (Unreal Engine 5.8, tropical frontier colony setting). Every slab is individually modelled with real cleft-face cleavage geometry, irregular broken laminated ends, wedge-shaped thickness variation, and worn chipped arrises, backed by a deeply recessed dark slate-dust mortar core.

- **Course height (`H`)**: `0.10 m` (30 courses per 3.00 m storey)
- **Wall thickness**: `0.25 m` (all slate pieces span through the wall with finished `-Y` and `+Y` faces)
- **Joint width**: `0.010 m` (nominal minus ~8–12 mm actual size in X and Z, creating deep dark shadow gaps)
- **Fill recess**: `0.025 m` from each nominal wall face (`Fill` thickness `0.20 m`)
- **Orientation**: Blender `+Z` up, real-world metres; exported via Blender 5.3 glTF 2.0 binary (`WallKit_Slate.glb`, Y-up, textures embedded, transforms applied, each piece origin at its nominal box centre)

---

## Piece List

All meshes are manifold, all-triangle, outward-normal verified, strictly bounded inside their nominal boxes, and UV-unwrapped with zero overlap at **2090–2185 px/m** across the shared 4096×4096 atlas (`Fill` uses world-space metre UVs on a 2048×2048 seamless tiling mortar material).

| Piece | Nominal (X × Y × Z m) | Actual Bounds (X × Y × Z m) | Triangles | Budget | Texel Density | Character / Variant Notes |
|---|---|---|---:|---:|---:|---|
| `Block_A` | `0.50 × 0.25 × 0.10` | `0.4916 × 0.2496 × 0.0924` | 4,568 | 5,000 | 2,130 px/m | Deep blue-grey slate, leftward wedge taper, pale crustose lichen colonies, salt bloom |
| `Block_B` | `0.50 × 0.25 × 0.10` | `0.4909 × 0.2496 × 0.0924` | 4,568 | 5,000 | 2,129 px/m | Muted green-grey slate, fractured milky quartz veins, lichen & crevice moss |
| `Block_C` | `0.50 × 0.25 × 0.10` | `0.4916 × 0.2496 × 0.0924` | 4,568 | 5,000 | 2,136 px/m | Heather purple-grey slate, embedded 3D pyrite cubes + downward iron-oxide rust drips |
| `Block_D` | `0.50 × 0.25 × 0.10` | `0.4916 × 0.2496 × 0.0875` | 4,568 | 5,000 | 2,139 px/m | Water-darkened dark-blue thinner slab, lower-course dampness, splash-back silt & joint moss |
| `Block_E` | `0.50 × 0.25 × 0.10` | `0.4916 × 0.2496 × 0.0894` | 4,568 | 5,000 | 2,130 px/m | Damp blue-green slate with pronounced horizontal cleavage fissure, quartz veins & moss |
| `Block_F` | `0.50 × 0.25 × 0.10` | `0.4916 × 0.2496 × 0.0907` | 4,568 | 5,000 | 2,092 px/m | Deep charcoal-plum slate, strong wedge taper, 3D pyrite cubes + rust streaks & quartz |
| `Half_A` | `0.25 × 0.25 × 0.10` | `0.2416 × 0.2496 × 0.0924` | 3,376 | 5,000 | 2,149 px/m | Blue-grey half/corner closer with stepped cleavage & lichen |
| `Half_B` | `0.25 × 0.25 × 0.10` | `0.2416 × 0.2496 × 0.0908` | 3,376 | 5,000 | 2,185 px/m | Thinner damp green-grey half closer with quartz vein & mossy crevices |
| `Half_C` | `0.25 × 0.25 × 0.10` | `0.2414 × 0.2496 × 0.0918` | 3,376 | 5,000 | 2,157 px/m | Purple-grey half closer with embedded 3D pyrite cubes & rust drips |
| `Lintel_A` | `1.00 × 0.25 × 0.10` | `0.9916 × 0.2496 × 0.0924` | 8,816 | 10,000 | 2,090 px/m | Heavy 1 m window lintel slab with subtle midspan sag, hairline stress crack, quartz & pyrite |
| `Fill` | `1.00 × 0.20 × 1.00` | `1.0000 × 0.2000 × 1.0000` | 12 | 12 | 2,048 px/m | Recessed mortar core (plain box, UVs in world metres, tiles every 1.0 m) |

---

## Materials & Textures

Two materials are shared across the entire kit, all textures generated procedurally / baked from high-poly geometry (zero external assets) and embedded inside `WallKit_Slate.glb` as well as saved in `textures/`:

### 1. `WallKit_Slate` (4096 × 4096 shared atlas — 60 non-overlapping islands, 12 px gutter)
- `textures/WallKit_Slate_BaseColor.png` — 4096×4096 sRGB albedo (no baked lighting or AO)
- `textures/WallKit_Slate_Normal.png` — 4096×4096 OpenGL (`+Y`) tangent-space normal map
- `textures/WallKit_Slate_ORM.png` — 4096×4096 linear packed ORM (`R` = Ambient Occlusion, `G` = Roughness, `B` = Metallic)

### 2. `WallKit_Slate_Fill` (2048 × 2048 seamless 1.0 m world-space tiling dark slate-dust mortar)
- `textures/WallKit_Slate_Fill_BaseColor.png` — 2048×2048 sRGB dark charcoal slate-dust mortar with coarse sand grit & damp moss pockets
- `textures/WallKit_Slate_Fill_Normal.png` — 2048×2048 OpenGL (`+Y`) seamless normal map with trowel bedding marks, aggregate grit & crumbly pits
- `textures/WallKit_Slate_Fill_ORM.png` — 2048×2048 linear packed ORM (`R` = AO, `G` = Roughness, `B` = Metallic)

---

## How the Detail Was Built

1. **Procedural High-Poly & Low-Poly Slate Geometry (`slate_geo.py`, `build_and_bake.py`)**:
   - Each slab is built from a structured dense manifold mesh displaced by a deterministic 3D geological field: wedge thickness taper, subtle natural camber, tilted cleavage planes, independent horizontal/cross-fracture cleavage steps on `-Y` and `+Y` faces, quantized thin horizontal slate wafers on broken ends, top/bottom delamination flakes, chipped arris spalls, organic arris rounding, a subtle midspan sag + stress fracture on `Lintel_A`, and real 3D embedded pyrite cubes/pits on `Block_C`, `Block_F`, `Half_C`, and `Lintel_A`.
   - High-poly meshes (~170k–300k tris per piece) are baked onto the game-ready low-poly meshes via Cycles GPU into five 4096×4096 float32 maps: tangent-space normal, raytraced ambient occlusion, local 3D position, object-space normal, and piece/pyrite metadata.
2. **Seamless 3D PBR Texture Synthesis (`generate_textures.py`)**:
   - Using the baked local 3D position and object normal maps ensures 100% seamless mineral strata, cleavage wafers, and weathering across every UV seam while giving `-Y` and `+Y` faces distinct weathering patterns so 180° flips never repeat.
   - Multi-scale micro-detail (quantized 1.5–4 mm micro-cleavage wafers, anisotropic cleavage hackle striae, crystalline phyllite tooth, micro-pitting, hairline delamination cracks) is blended onto the high-poly tangent normal using Reoriented Normal Mapping (RNM).
   - Physically motivated tropical weathering includes downward rain streaks, lower-course water darkening and soil splash-back silt, pale mineral efflorescence seeping from ledges and crevices, bruised/worn arrises, sun-bleaching on upward faces, jagged fractured milky quartz veins, scalloped crustose lichen colonies with dark prothallus rims, dark velvety crevice/joint moss, and metallic brassy pyrite cubes with downward burnt-sienna iron-oxide drips.
3. **Self-Critique & Improvement Pass**:
   - After inspecting the initial six Cycles renders from the re-imported GLB, a full improvement pass was performed:
     - **Repaired baked edge normal artifacts**: Fixed 24,673 inverted/grazing baked normal pixels (`z < 0`) along sharp corner seams by dilating neighboring valid normals and enforcing outward tangent Z, eliminating all black edge speckling in close-ups.
     - **Fixed inverted descending `smoothstep()` masks**: Corrected descending-edge handling in `smoothstep()` so crevice moss, underside shading, damp lower bands, and splash-back silt anchor strictly in recessed crevices and lower joints rather than bleeding onto exposed flat faces.
     - **Recalibrated dark slate albedo & roughness**: Deepened the six slate palettes and dark slate-dust `Fill` mortar from overly pale tones to physically calibrated dark blue-grey, green-grey, purple-grey, and charcoal-plum stone with realistic matte-to-satin stone roughness (`0.64–0.88`, damp streaks `0.46–0.56`, pyrite `0.22–0.34`, lichen/moss/efflorescence `0.94–0.96`).
     - **Added finer close-up geological detail**: Upgraded quartz veins to jagged multi-scale crystalline stringers with distinct `-Y`/`+Y` patterns, replaced smooth lichen spots with ruffled multi-lobed colonies, added crisp micro-cleavage wafers and mineral grit to the RNM normal map, and replaced coarse mortar flecks with fine angular sand grit.
     - **Refined lighting, framing, and demo assembly**: Calibrated Blender 5.3 `MULTIPLE_SCATTERING` sky strength and aerosol density for natural warm tropical afternoon sunlight without highlight clipping or orange cast; fixed `preview_pieces.png` and `preview_wall_34.png` framing so the 1.8 m human figure, all 11 pieces, and the lone 1 m wall fit completely in frame; recessed `Fill` deeper inside toothed free ends; and added horizontal + vertical anti-repeat placement across the 30-course demo wall.

---

## Rebuilding & Deliverables

All scripts remain in this folder to reproduce the kit end-to-end:
1. `blender -b --factory-startup -P build_and_bake.py` — Builds low-poly + high-poly meshes, verifies topology/UVs, saves `_bake/_work_lp.blend`, and bakes 5× 4096×4096 float32 Cycles maps into `_bake/`.
2. `python generate_textures.py` — Synthesizes the 4096×4096 `WallKit_Slate` PBR atlas and 2048×2048 `WallKit_Slate_Fill` seamless mortar textures in `textures/`.
3. `blender -b --factory-startup -P export_glb.py` — Assigns PBR materials, writes `kit.json`, and exports `WallKit_Slate.glb`.
4. `blender -b --factory-startup -P render_previews.py` — Re-imports `WallKit_Slate.glb` into a fresh scene and renders all 6 Cycles AgX 1600×1200 previews (`preview_pieces.png`, `preview_wall.png`, `preview_wall_34.png`, `preview_close.png`, `preview_end.png`, `preview_corner.png`).
5. `python make_contact_sheet.py` — Combines all 6 previews into `contact_sheet.jpg` (2400×1264, JPEG quality 85).

### Status / Anything Not Finished
All deliverables specified in `BRIEF.md` are complete and verified from the re-imported GLB. No unfinished items remain.
