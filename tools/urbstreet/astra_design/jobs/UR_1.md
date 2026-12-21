# UR_1 • Paving and monsoon drainage

Model the following 9 original pieces for the river approach at the Crown Centre edge of Thalassa. This is a humid, crowded sprawl world. Pale Lattice porcelain still survives over a patched market of Fray plaster and salvaged fittings. The new Reach buildings have cooler blue glass. Only Concord civic work keeps clean white stone with gold. Read the street at human height in warm work lights after a storm. Keep the metal dull at salt-exposed seams. No advertising copy, brands or neon.

Deliver one GLB per row, filename and root exactly the mesh ID plus the file extension for the filename. Dimensions are closed-state local X × Y × Z metres. Origin B is footprint centre at the bottom, X along the frontage, −Y outward, Z up. Origin T is the bottom intersection of the wall axes as specified in the row. Finished extents within 2 mm and mating faces within .5 mm. Keep the origin fixed even for moving parts. Store base pivots, moving nodes, sockets and measured bounds in the manifest. State HP is for integration. Do not bake damage into intact parts.

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Lane | 1 × 3.5 × .18 | B | concrete | 300 | Rolled basalt asphalt over a sawn base. Scuff wheel tracks at ±0.85 from centre, feather tar at joins. |
| UR_Patch | 1 × 3.5 × .18 | B | concrete | 300 | Same lane with a ragged transverse utility cut, roller seams and a darker cold patch. Keep edges continuous. |
| UR_Access | 1 × 3.5 × .18 | B | steel | 150 | Lane insert with central 660 mm ductile iron inspection lid, paired lifting keys, gasket and tar halo. Seat Lid flush. |
| UR_Channel | 1 × .5 × .18 | B | concrete | 300 | Half-metre cast gutter with 20 mm dished invert returning to grade at edges. Silt collects beside the kerb on +Y. |
| UR_Inlet | 1 × .5 × .18 | B | steel | 150 | Match Channel ends. Hinged flush grated catch basin, deep dark basket, diagonal web and trapped leaves. |
| UR_Kerb | 1 × 1 × .33 | B | concrete | 300 | 250 mm bullnose kerb on −Y, 750 mm paved verge behind. Nose rises 150 mm from lane, formwork freckles. |
| UR_Drop | 1 × 1 × .33 | B | concrete | 300 | Crossing replaces Kerb. Walking plane rises from z .18 at −Y to .33 at +Y. Integrate ochre warning studs within height. |
| UR_Paver | 1 × 1 × .2 | B | concrete | 300 | Four honed aggregate flags, tight sand seams, red grit, clipped corners and interrupted rain sheen. |
| UR_Duct | 1 × 1 × .2 | B | steel | 150 | Paver with two inset telecom trench plates. Non-slip diamonds, captive screws, wet perimeter. |

## Assembly and review

Build the road module as a wet construction joint study. Place two opposed lanes sharing the centre seam with +Y locally toward each kerb. Add a Channel and Kerb on both sides. Duplicate seven times along X, substitute an Inlet and an Access and replace three adjacent Kerbs with Drops. Meet the low traffic surface at .18 and the high paving at .33 measured from the lane bottom. The Paver base starts .13 above that datum. Keep gutter returns and joints flush, including the Drop transitions, with no diagonal trip lips on the actual crossing. Demonstrate water-darkened aggregate, silt on the quiet side, polished wheel paths and leaf blockage against the current. Fracture slabs across aggregate, release lids whole then tear grates at bar welds.

Give each listed piece its own 4–12 closed pre-fractured chunks. Reassemble via recorded transforms with no translation jump. Give cracks real internal surfaces using the shared sets. Keep intact and chunk nodes separately selectable and never draw them together. Supply a hidden `__Frame` build stage for structural modules. Export test assemblies as review images only. Include a dimensioned mating diagram and a dry and rain comparison of the re-import. For animated parts record closed and open frame numbers, axis and range. Record empty Slot sockets in local metres with sizes. Keep slot data out of collision.

## Create the library for all ten jobs

Deliver `UR_Library.blend` and `textures/` alongside this batch. Create every set below now, including those used only by later jobs. Make one fake-user material and reusable shader group per set named `M_UR_<Set>` and `NG_UR_<Set>`. Add shared exposure, linear tint, macro and rain inputs. Publish a labelled test panel for all sets at 1 m and 30 m. Use relative image paths. Reopen the file in a clean process and append each material to a new scene, test channel separation and include a list of PNG hashes. Ship the library once.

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
