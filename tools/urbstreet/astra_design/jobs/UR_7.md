# UR_7 • Shop shades and upper galleries

Model the following 9 original pieces for the river approach at the Crown Centre edge of Thalassa. This is a humid, crowded sprawl world. Pale Lattice porcelain still survives over a patched market of Fray plaster and salvaged fittings. The new Reach buildings have cooler blue glass. Only Concord civic work keeps clean white stone with gold. Read the street at human height in warm work lights after a storm. Keep the metal dull at salt-exposed seams. No advertising copy, brands or neon.

Deliver one GLB per row, filename and root exactly the mesh ID plus the file extension for the filename. Dimensions are closed-state local X × Y × Z metres. Origin B is footprint centre at the bottom, X along the frontage, −Y outward, Z up. Origin T is the bottom intersection of the wall axes as specified in the row. Finished extents within 2 mm and mating faces within .5 mm. Keep the origin fixed even for moving parts. Store base pivots, moving nodes, sockets and measured bounds in the manifest. State HP is for integration. Do not bake damage into intact parts.

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Shade | 3 × 1.55 × .34 | B | cloth | 60 | Three-bay rain awning with cantilever scissor arms. Head rail at +Y, dripping hem at −Y. |
| UR_Fascia | 3 × .12 × .46 | B | steel | 150 | Blank enamel sign band with exposed rails, paper ghosts and failed lamp trough. Bolt through +Y. |
| UR_Blade | .18 × 1.14 × 1.65 | B | steel | 150 | Projecting cabinet sign with amber translucent inset, hinged access, wall cleats at +Y. No lettering. |
| UR_Banner | .82 × .16 × 2.3 | B | cloth | 60 | Concord blue pennon on gilt bracket. Original sunburst encircled by seven stars, water-weighted fringe. |
| UR_Balcony | 3 × 1.08 × .18 | B | concrete | 300 | Shallow cantilever drying gallery. +Y shear plate, scupper exits at −Y, three recessed edge anchors. |
| UR_Rail | 3 × .1 × 1.05 | B | steel | 150 | Gallery guard with paired end posts and perforated sheet. Bolt line centred on base. |
| UR_Laundry | 2.6 × .5 × 1.54 | B | cloth | 60 | Twin footed uprights with lines and wind-clung wet linen. Feet on slab, slack unequal spans. |
| UR_AC | .85 × .46 × .62 | B | steel | 150 | Split condenser on rusted angle irons, Fan behind guard, hose trapped into +Y mounting face. |
| UR_Pipe | .16 × .23 × 2.8 | B | steel | 150 | Vertical storm leader with rubber coupling and wall clips. Drain via integral deck sleeves, wall at +Y. |

## Assembly and review

Mock up three 1 m glazed wall cells, with a .25 thick wall centred at y .5, outer face .375. Align +Y backs of projections there. Shade spans the shop at z 2.41 to 2.75. Give its underside a lamp seat x +1.15, y −.51 in shade space. Use a .28 square test lamp hanging .31 below. The Balcony is at the upper walk plane. Place Rail .49 toward −Y from slab centre atop slab and Laundry .055 toward −Y atop slab. This is a maintenance drying shelf with a front guard, no pawn path. Weather the top of the awning, keep the underside dry apart from edge wicking. Show how Pipe couples across the .2 deck and how AC drains. Tear canvas on the bias, release brackets, shatter the slab around anchors.

Give each listed piece its own 4–12 closed pre-fractured chunks. Reassemble via recorded transforms with no translation jump. Give cracks real internal surfaces using the shared sets. Keep intact and chunk nodes separately selectable and never draw them together. Supply a hidden `__Frame` build stage for structural modules. Export test assemblies as review images only. Include a dimensioned mating diagram and a dry and rain comparison of the re-import. For animated parts record closed and open frame numbers, axis and range. Record empty Slot sockets in local metres with sizes. Keep slot data out of collision.

## Load the approved library

Append the materials `M_UR_<Set>` and their groups from the supplied UR_1 `UR_Library.blend` and resolve its sibling `textures/`. Use Fibre, Trim, Mineral, Glass as the primary sets for this batch. Reuse the same map identities, scale, packing and hashes. Keep the master library unchanged. Embed the used maps and include their PNGs beside the delivery. Use geometry, trim allocation and vertex masks for unique wear, without adding a texture set.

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
