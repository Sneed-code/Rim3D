# UR_3 • Power, shade trees and lamps

Model the following 9 original pieces for the river approach at the Crown Centre edge of Thalassa. This is a humid, crowded sprawl world. Pale Lattice porcelain still survives over a patched market of Fray plaster and salvaged fittings. The new Reach buildings have cooler blue glass. Only Concord civic work keeps clean white stone with gold. Read the street at human height in warm work lights after a storm. Keep the metal dull at salt-exposed seams. No advertising copy, brands or neon.

Deliver one GLB per row, filename and root exactly the mesh ID plus the file extension for the filename. Dimensions are closed-state local X × Y × Z metres. Origin B is footprint centre at the bottom, X along the frontage, −Y outward, Z up. Origin T is the bottom intersection of the wall axes as specified in the row. Finished extents within 2 mm and mating faces within .5 mm. Keep the origin fixed even for moving parts. Store base pivots, moving nodes, sockets and measured bounds in the manifest. State HP is for integration. Do not bake damage into intact parts.

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Pole | .24 × .24 × 6.2 | B | steel | 150 | Hollow salt-pitted mast, service hatch, conduit and cast foot. Cable pads on ±X and −Y at z 6.12. |
| UR_Wire | 13.76 × 0.12 × 0.16 | B | plastic | 60 | Parallel power and phone bundles with unequal sag. Outer clamps meet both X ends at z .08, lashing and one loose return. |
| UR_CrossWire | 0.12 × 10.76 × 0.22 | B | plastic | 60 | Across-road loom. Both Y clamps at z .14, central low saddle at z 0 for a lantern. Stay inside width. |
| UR_LampPost | .18 × .18 × 5.1 | B | steel | 150 | Tapered shaft, bolted base and recessed junction plate. Top spigot centred. |
| UR_Arm | .16 × 1.6 × .14 | B | steel | 150 | Tapered outreach with socket on underside .09 from +Y end, head pad .28 from −Y end. |
| UR_Lamp | .38 × .56 × .16 | B | glass | 60 | Warm downward full-cutoff head, cast cooling ribs and microprismatic lens. Pad centred on top. |
| UR_Pit | 1 × 1 × .12 | B | steel | 150 | Raised split tree grate above pavement. Root collar seat in centre at .12, split inward ribs, packed leaf litter. |
| UR_Trunk | .34 × .34 × 3.65 | B | timber | 100 | Ring-scarred salt palm. Basal flare tapers to top leaf boot, restrained lean returning to centre. |
| UR_Palm | 3.2 × 1.05 × 1.06 | B | timber | 100 | One fan tier. Lower fan seats on Trunk, second crosses at right angles on top of first. Rigid hub through centre. Arching pinnate fronds sprung from bottom hub, copper dead ends, torn leaflets with midribs. |

## Assembly and review

Dress a 14 m interval of roadside. Test Pole centres 14 apart along X with Wire clamps at z 6.12, and opposed centres 11 apart across Y with CrossWire at the same height. Pole local −Y faces road. The central hanger carries a .28 wide lantern from z 5.98 down to 5.67. No cable outside these slim envelopes. Give each bundle eased catenaries and distinct porcelain spacers. At a separate location put Arm above LampPost, shifted .71 toward −Y. Lamp top touches arm underside .52 further out. Test Pit at grade, Trunk at .12, Palm at 3.77 and a second Palm at 4.83 yaw 90. Keep frond hubs structurally connected. Separate snapped trunks along fibres, leaves at petioles, luminaires at clamps and power bundles at ties.

Give each listed piece its own 4–12 closed pre-fractured chunks. Reassemble via recorded transforms with no translation jump. Give cracks real internal surfaces using the shared sets. Keep intact and chunk nodes separately selectable and never draw them together. Supply a hidden `__Frame` build stage for structural modules. Export test assemblies as review images only. Include a dimensioned mating diagram and a dry and rain comparison of the re-import. For animated parts record closed and open frame numbers, axis and range. Record empty Slot sockets in local metres with sizes. Keep slot data out of collision.

## Load the approved library

Append the materials `M_UR_<Set>` and their groups from the supplied UR_1 `UR_Library.blend` and resolve its sibling `textures/`. Use Trim, Glass, Green, Grain as the primary sets for this batch. Reuse the same map identities, scale, packing and hashes. Keep the master library unchanged. Embed the used maps and include their PNGs beside the delivery. Use geometry, trim allocation and vertex masks for unique wear, without adding a texture set.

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
