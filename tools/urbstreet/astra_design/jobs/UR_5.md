# UR_5 • Habitable envelope

Model the following 10 original pieces for the river approach at the Crown Centre edge of Thalassa. This is a humid, crowded sprawl world. Pale Lattice porcelain still survives over a patched market of Fray plaster and salvaged fittings. The new Reach buildings have cooler blue glass. Only Concord civic work keeps clean white stone with gold. Read the street at human height in warm work lights after a storm. Keep the metal dull at salt-exposed seams. No advertising copy, brands or neon.

Deliver one GLB per row, filename and root exactly the mesh ID plus the file extension for the filename. Dimensions are closed-state local X × Y × Z metres. Origin B is footprint centre at the bottom, X along the frontage, −Y outward, Z up. Origin T is the bottom intersection of the wall axes as specified in the row. Finished extents within 2 mm and mating faces within .5 mm. Keep the origin fixed even for moving parts. Store base pivots, moving nodes, sockets and measured bounds in the manifest. State HP is for integration. Do not bake damage into intact parts.

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Deck | 1 × 1 × .2 | B | concrete | 300 | Precast floor cell with narrow soffit reveal, terrazzo wear and a sealed perimeter. Top walk plane at .20. |
| UR_Turn | .625 × .625 × 2.8 | T | concrete | 300 | L corner with two .25 thick arms on axes from centre to +X and +Y edges. Close central square. Pivot at wall intersection, local bounds −.125 to +.5 on both axes. |
| UR_Render | 1 × .25 × 2.8 | B | block | 240 | Lime render over hollow block with peeling tint and tidemark. Plaster the return indoors. |
| UR_Repair | 1 × .25 × 2.8 | B | block | 240 | Render interrupted by salvaged service patch and plugged holes, recessed junction cover. Keep both faces flush. |
| UR_Window | 1 × .25 × 2.8 | B | block | 240 | Sash between .9 and 2.25 high, inset security bars, sliding Glass and plastered reveals. Outer drip recessed. |
| UR_Pier | 1 × .25 × 2.8 | B | concrete | 300 | Precast wall blade with rebated vertical porcelain slip, brass cramps, weep slot and polished toe. |
| UR_Curtain | 1 × .25 × 2.8 | B | glass | 300 | Bronze mullions, dark recessed unit glass, bookmatched spandrel and backing tray. Half mullions meet at seam. |
| UR_Shop | 1 × .25 × 2.8 | B | glass | 300 | Shop window above tiled .38 riser, rolled slat curtain in head box. Shutter closes vertically over Glass. |
| UR_Ashlar | 1 × .25 × 2.8 | B | stone | 300 | White honed civic facing, thin gold pinstripe 2.1 above sill datum, recessed bronze anchor discs. |
| UR_Partition | 1 × .25 × 2.8 | B | block | 240 | Replastered partition with skirting, flush switch and conduit scar. Finish both ends for free termination. |

## Assembly and review

Build and dry-fit a corner, then a four-bay storefront. Walls, doors from the interface test and posts rise from z 0 to 2.8. The deck above occupies 2.8 to 3.0, including over the wall line. Turn is an L, not a solid pier. At yaw 0 the arms run to +X and +Y. It fills the union of [−.125,.5] × [−.125,.125] and [−.125,.125] × [−.125,.5]. Snap wall centres one metre apart, with the first centre 1 m from the elbow. Keep window tracks clear, no sill outside .25 thickness. Kitchen limewash and street salt should differ across the same reveal. Match neighbours at .375 from the edge of the floor tile. Include a concealed drain sleeve for aligned Pipe locations in perimeter tile trim. Show shutter travel. Break block by courses and isolate the aluminium sash, glass and grille.

Give each listed piece its own 4–12 closed pre-fractured chunks. Reassemble via recorded transforms with no translation jump. Give cracks real internal surfaces using the shared sets. Keep intact and chunk nodes separately selectable and never draw them together. Supply a hidden `__Frame` build stage for structural modules. Export test assemblies as review images only. Include a dimensioned mating diagram and a dry and rain comparison of the re-import. For animated parts record closed and open frame numbers, axis and range. Record empty Slot sockets in local metres with sizes. Keep slot data out of collision.

## Load the approved library

Append the materials `M_UR_<Set>` and their groups from the supplied UR_1 `UR_Library.blend` and resolve its sibling `textures/`. Use Mineral, Lime, Porcelain, Trim, Glass as the primary sets for this batch. Reuse the same map identities, scale, packing and hashes. Keep the master library unchanged. Embed the used maps and include their PNGs beside the delivery. Use geometry, trim allocation and vertex masks for unique wear, without adding a texture set.

## Shared surface contract

One library, nine surface sets. Author each set once with the prefix `T_UR_<Set>_`. Use sRGB BaseColor, linear OpenGL Normal, ORM with tint in alpha, and a greyscale WetMask source. Keep source maps editable. In the cooked BC7 normal texture use RG for tangent XY, reconstruct positive Z, store fine grime in B and wet response in A. This packing happens after GLB import. The GLB uses regular normals. Preserve the loose WetMask and the packing recipe beside the GLB. Use a shared linear 2048 `T_UR_Macro.png` with independent channels for broad stain, runoff, edge breakup and rain noise, plus one 2048 `T_UR_Light_Emissive.png` strip atlas for lenses and occupied panes. Restrict light to actual lamps, sign inserts and selected lower windows. Dead glass stays dark.

| Set | Size | Layout and use |
|---|---:|---|
| Road | 4096 | 4 m tile of aggregate, tar, repairs. Local paint chips use Trim |
| Mineral | 4096 | 4 m tile of board cast concrete. Vary sand, pinholes and trowel finish by mask |
| Lime | 4096 | 4 m tile of painted stucco and limewash over repair ghosts |
| Porcelain | 4096 | 4 m tile of pale fired slip. Use the honed roughness range for civic stone |
| Trim | 4096 | Eight 512 px horizontal runs, 4 m by .5 m each. In order from bottom, dark steel, zinc, painted metal, bronze, gold, gasket, chipped enamel, polymer |
| Glass | 2048 | 2 m smoke glass, grit, fingerprints at grips, seal bloom |
| Fibre | 2048 | 2 m weave for canvas, tarpaulin and laundry, alternate yarns and sun fade |
| Grain | 2048 | 2 m longitudinal tropical timber tile with end-grain quarter strip |
| Green | 2048 | Four .5 m horizontal plant strips over 2 m for bark, frond, broadleaf and weeds |

All strips include edge gutters with mip dilation. Keep world density at least 1024 px/m by shortening the mapped repeat to the usable pixels after gutters. Long runs use metre-scaled UV1 with continuous tangent orientation. Give each part unique non-overlapping UV0 charts. Leave tint out of fixed fasteners. Preserve linear vertex RGBA for local grime accumulation, edge polish, exposure to rain and paint coverage. Multiply the two tint masks. Vertex blue is zero on glass, inside and under shelter. Multiply it by wet response and rain, darken diffuse and narrow the roughness lobe. Start dry at roughness .72 for render, .55 for enamel, .33 for worn metal and .17 for glass, with local variation. Keep bare metals metallic, their oxide and paint dielectric. Use the macro channels in world space at 9 and 31 m with a different offset per plot. Seed fine UV origins from the building seed and piece index with splitMix64, preserving direction on grain, road joints and trims. Never offset a strip across its width. Use construction and exposure masks on top of this noise to direct water down from sills and fasteners. In the preview each tint is a representative whole-box colour in linear RGB. In game apply that tint only to masked zones.

At 16 bytes per 4×4 BC7 block including a complete mip chain, one 4096 image costs about 21.333 MiB and a 2048 image 5.333 MiB. Five large sets × three maps give 320 MiB. Four small sets × three plus the two shared maps give 74.667 MiB. Budget **394.67 MiB** of unique cooked texture payload before package overhead or container compression. Deduplicate shared images on import. This excludes mesh data, source PNGs and GLB copies. No unique four-map set per prop or per fracture.
