# UR_4 • Market apron

Model the following 9 original pieces for the river approach at the Crown Centre edge of Thalassa. This is a humid, crowded sprawl world. Pale Lattice porcelain still survives over a patched market of Fray plaster and salvaged fittings. The new Reach buildings have cooler blue glass. Only Concord civic work keeps clean white stone with gold. Read the street at human height in warm work lights after a storm. Keep the metal dull at salt-exposed seams. No advertising copy, brands or neon.

Deliver one GLB per row, filename and root exactly the mesh ID plus the file extension for the filename. Dimensions are closed-state local X × Y × Z metres. Origin B is footprint centre at the bottom, X along the frontage, −Y outward, Z up. Origin T is the bottom intersection of the wall axes as specified in the row. Finished extents within 2 mm and mating faces within .5 mm. Keep the origin fixed even for moving parts. Store base pivots, moving nodes, sockets and measured bounds in the manifest. State HP is for integration. Do not bake damage into intact parts.

| Mesh | XYZ (m) | Origin | Primary material | HP | Construction |
|---|---|---|---|---:|---|
| UR_Counter | 2.8 × 1.35 × .92 | B | timber | 100 | Reclaimed timber trestle stall counter, six empty trade sockets Slot01–06 in two rows on deck, brass balance hook. |
| UR_Tent | 0.065 × 0.065 × 1.38 | B | steel | 150 | One socketed upright, four per stall inset .06 from edges of Counter. Pinned top clevis. |
| UR_Fly | 3 × 1.8 × .32 | B | cloth | 60 | Stretched rain fly seated on Tent, tied corners and crossbars integral to fly, alternating patched gores, bowed valance and low runoff corner. |
| UR_Lantern | 0.28 × 0.28 × 0.31 | B | glass | 60 | Caged amber globe with wire guard and top eye at z .31, hung from low saddle or shop bracket. |
| UR_Crates | .66 × .54 × .81 | B | plastic | 60 | Scuffed stack of empty vented fish crates, nesting lips and broken handles. Salt crystals in hollows. |
| UR_Pots | .78 × .63 × .92 | B | concrete | 300 | Terracotta herb pots in a cement trough, chipped drain feet, wet soil and glossy curled leaves. |
| UR_Bags | .81 × .65 × .58 | B | plastic | 60 | Knotted refuse bags slumped into each other on damp folded carton. Stretch pale stress lines at knots. |
| UR_Bench | 1.8 × .65 × .88 | B | timber | 100 | Three reclaimed seat slats with scooped back, two cast shoes, patched mortise and polished front edge. |
| UR_Pillar | .66 × .46 × 2.45 | B | steel | 150 | Dead public terminal with ceramic shroud, cracked smoked touch plate, coin slot and torn paper backing. |

## Assembly and review

Build a vendor bay viewed from the shopper side. Z levels for Counter, Tent and Fly are 0, .92 and 2.30. Four Tent uprights at local ±1.34, ±.615. Give the cloth realistic ridge tension between recessed crossbars inside the Fly. Provide left and right eyelets at x ±.83, y −.52 on the underside. Hang one Lantern with top at 2.30. Keep six .65 × .44 × .35 slot boxes clear of frame and lantern, centres at x −.78, 0, .78 and y ±.25 with bases on the counter. Reuse Lantern with a top loop fitting either a bracket or a cable saddle. Arrange Crates and Pots just outside the counter, study compressed refuse knots and real water stains, then render the terminal beside the bench. Split planks with the grain and pull fly seam tape past the eyelets. Separate ceramic pots from stems.

Give each listed piece its own 4–12 closed pre-fractured chunks. Reassemble via recorded transforms with no translation jump. Give cracks real internal surfaces using the shared sets. Keep intact and chunk nodes separately selectable and never draw them together. Supply a hidden `__Frame` build stage for structural modules. Export test assemblies as review images only. Include a dimensioned mating diagram and a dry and rain comparison of the re-import. For animated parts record closed and open frame numbers, axis and range. Record empty Slot sockets in local metres with sizes. Keep slot data out of collision.

## Load the approved library

Append the materials `M_UR_<Set>` and their groups from the supplied UR_1 `UR_Library.blend` and resolve its sibling `textures/`. Use Grain, Trim, Fibre, Green, Mineral, Glass, Porcelain as the primary sets for this batch. Reuse the same map identities, scale, packing and hashes. Keep the master library unchanged. Embed the used maps and include their PNGs beside the delivery. Use geometry, trim allocation and vertex masks for unique wear, without adding a texture set.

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
