# Run WS_Decks (letter D): decks, roof, railings, stairs, crane and the ground slab texture

Material names `WS_D_...`. Your pieces:

| Piece | Size | What it is |
| --- | --- | --- |
| `WS_F_DeckGrate` | 1 x 1 | Mezzanine walkway tile: galvanised-then-rusted **steel bar grating** (real open grating: bars 5 mm x 30 mm at 30 mm pitch, cross rods; you can see through it) in a steel angle frame, on two steel joists underneath (z -0.3..0). Oil drips, worn shiny walking path. |
| `WS_F_DeckPlate` | 1 x 1 | Office / booth floor tile: worn **checker plate** steel with a rubber mat piece on some tiles (make one tile; the mat optional), joists below. |
| `WS_F_Roof` | 1 x 1 | Roof tile. Top (walked on, z 0): dark weathered **standing-seam / riveted steel roof sheet** with seams along X every 0.5 m, rust, puddle stains, bird mess, dust. Bottom (seen from inside the workshop 6 to 9 m below): exposed purlins (two C-sections), insulation under sheet with foil facing partly torn, a sprinkler pipe segment along X at the tile centre. Both faces matter. z -0.3..0.05. |
| `WS_F_RoofLamp` | 1 x 1 | `WS_F_Roof` plus an industrial **high-bay pendant lamp** hanging under it (aluminium reflector 0.45 m, hung on a chain/cable 1.0 m below the underside) with an emissive warm (3200 K) LED disc (`WS_D_Lamp` emissive material) and an empty `LIGHT` at the light's centre. |
| `WS_F_Skylight` | 1 x 1 | Glazed roof panel: steel glazing bars on the cell edges, a **grimy blue-grey glass** pane (closed 10 mm slab, `WS_D_Glass`: smooth, reflective, dirt and leaf debris at the lower edge, water spots) raised on a low curb (top at most z +0.15). Underside: the frame and a purlin. |
| `WS_F_WallBase` | 1 x 1 | Under walls upstairs: give it an EMPTY mesh is not allowed, so make a single tiny 1 cm hidden steel shim block at the centre (z -0.01..0); the game draws nothing for it. No chunks needed. |
| `WS_Rail` | edge | Guardrail along one open cell edge: origin at the middle of the edge at deck level, rail along local X (x -0.5..0.5), on the cell's edge line y = 0, top rail at 1.1 m, mid rail 0.55 m, 0.1 m kick plate, a post at x = -0.5 only (so a row of them has one post per metre; a half-thickness post is fine). Yellow-amber paint, chipped. Used on deck edges and round the roof edge. |
| `WS_Stairs` | 1 x 3 | One straight steel stair flight: **1 m wide, 3 m long (y -1.5..1.5), rising 3.0 m**: the BOTTOM step is at the +Y end and the TOP at the -Y end (it climbs towards -Y, its front). Two channel stringers, 15 grated treads with nosings, handrails both sides at 1.0 m, a little landing plate at the top. Must look right in pairs: layout.json places two flights (ground to +3, then +3 to +6 back the other way) side by side. |
| `WS_P_Crane` | 1 x 1 footprint | The yellow **overhead travelling bridge crane** with its runway. Origin at the centre of the west walkway cell it stands on (level 2, z 0 = that deck = 6 m). It is mostly OUTSIDE its cell: two runway rails along Y at x = +0.6 and x = +11.4, running y -6.5..+4.5, rail top at z +1.7, each rail an I-beam hung from the roof underside (z +2.7) on drop rods every 2 m; the **bridge girder** (box girder 0.5 m deep, yellow, hazard stripes at the ends, end trucks with wheels on the rails) spanning x +0.6..+11.4 at y 0; a **trolley** on it at x +6.5 with a hoist drum and the **hook block** hanging on wire ropes down to z -0.5 (a real forged hook); a pendant control on a cable. Budget 150k triangles. Parts: `WS_P_Crane_Bridge` (bridge + trolley + hook; slides along Y), origin at the bridge's centre on the west rail line. |

**Ground slab texture**: also make `textures/T_WS_D_Concrete_BaseColor/Normal/ORM.png` (4096, tileable, 4 x 4 m per
repeat): a sealed but abused **workshop concrete floor**: saw-cut control joints every 4 m (at the texture's edges, so
they land on the grid), oil and coolant stains, tyre scuffs, hairline cracks, a few patched spalls, wet sheen in places.
And a decal texture `textures/T_WS_D_ConcreteStain_BaseColor/ORM.png` (2048, with alpha) of a big oil stain.

Fracture: grating tiles bend and tear (some bars bent down), roof tiles tear the sheet and snap the purlins, glass in
3 to 6 shards, stairs break into a few lengths, the crane girder breaks in two with the hook falling.

Assembly previews (layout.json, your pieces in place, other runs' pieces as grey boxes): `previews/assembly_decks.png`
(inside the main bay at 2 m height looking at the rear decks, stairs and office front, roof on, lamps lit),
`previews/assembly_roof.png` (the roof from above-front at 25 m, with WS_Rail round the whole roof edge),
`previews/assembly_crane.png` (looking up at the crane from the bay floor), `previews/stairs_pair.png`,
`previews/concrete.png` (a 6 x 6 m patch of the slab texture with the decal, low sun, at 2 m height). For the railing
preview, put WS_Rail along every deck cell edge whose neighbour on that level has no deck and no wall.
