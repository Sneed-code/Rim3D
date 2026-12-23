# Run WS_Props (letter P): workshop equipment and roof equipment

Material names `WS_P_...`. Props sit on the floor of their level (z = 0 at the floor), front facing -Y, origin at the
footprint centre. Sizes are footprints in cells (X x Y in the piece's own frame). Budgets are intact triangles.

| Piece | Size | Budget | What it is |
| --- | --- | --- | --- |
| `WS_P_Forge` | 1 x 1 | 60k | Small forge: refractory brick furnace on a steel stand, glowing coal bed (emissive `WS_P_Glow`), steel hood and an exhaust flue rising to z 3.0 (to the deck above), tongs and an anvil on a stump beside it inside the cell. Empty `SMOKE` at the hood. |
| `WS_P_LiftPost` | 1 x 1 | 50k | One post of a two-post vehicle lift: 3.2 m tall steel post with a carriage, hydraulic cylinder, safety lock rack, and two swing arms with screw pads that reach towards -Y (into the space between the posts, 1.4 m long, folded at 45 degrees). Part `WS_P_LiftPost_Carriage` (carriage + arms) slides up the post 1.8 m. Power unit box on the post. Yellow-grey paint, oil. |
| `WS_P_PartsRack` | 1 x 1 | 50k | Steel shelving module 0.6 m deep x 1 m wide x 2.4 m tall, five shelves loaded with real parts: tyres, boxes, brake discs, filters, jerry cans, coiled hoses, crates; labels as blank cards. |
| `WS_P_ToolBench` | 1 x 1 | 50k | 0.5 m deep steel bench, worn wood top at 0.9 m, pegboard above to 2.3 m with tools hung (wrenches, hammers, grinder, cable reels), a vise, drawers under. |
| `WS_P_Workbench` | 1 x 1 | 45k | Heavy workbench 1 m long, 0.8 m deep: thick scarred wood top, steel frame, a bench vise, an engine part being worked on, rags, a work lamp (emissive), a drawer unit. |
| `WS_P_FuelCage` | 2 x 2 | 60k | Steel-mesh storage cage 2.4 m tall on a concrete plinth, a mesh door, inside: battery packs on a rack and 6 fuel drums (dented, hazard bands), a spill tray. |
| `WS_P_Desk` | 2 x 1 | 40k | Office / crane-booth desk 1.5 x 0.5 m with a console of screens (emissive, dim UI glow, no text), a chair, papers, mug, a radio. |
| `WS_P_SolarRow` | 2 x 1 | 25k | A row of two tilted solar panels (each 1 x 0.9 m, tilted 25 degrees facing -Y) on a galvanised rack bolted to the roof; dusty glass, junction boxes, cables to a tray. |
| `WS_P_Dish` | 2 x 2 | 50k | Satellite dish 1.8 m on a tripod mount, top z 2.2, feed arm, cables, rust. Part `WS_P_Dish_Head` (dish + feed) turns about Z. |
| `WS_P_Mast` | 1 x 1 | 30k | Lattice antenna mast to z 3.2 on a base plate with guy anchors inside the cell, two radio panels and a whip, a red obstruction lamp at the top (emissive). |
| `WS_P_Fan` | 2 x 2 | 45k | Roof exhaust fan unit: a box housing 1.8 m tall with a **front-facing circular fan** (1.4 m) behind a guard grille. Part `WS_P_Fan_Rotor` spins about local Y (its axis), origin at the hub. |
| `WS_P_Tank` | 2 x 2 | 45k | Vertical cylindrical tank 1.7 m diameter, 2.4 m tall with a dome, ladder, gauge, pipe stubs, saddle legs, stained. |
| `WS_P_Hvac` | 3 x 2 | 70k | Louvred HVAC unit 3 x 2 x 2.1 m: front louvres, two top fan grilles, service panels, ducts into the roof. Parts `WS_P_Hvac_Fan1`, `WS_P_Hvac_Fan2` spin about Z. |
| `WS_P_Manifold` | 2 x 2 | 50k | Pipe manifold: valves, gauges, flanges and the forge's exhaust stack rising to z 1.2 with a rain cap (empty `SMOKE` at its top). |
| `WS_P_PipeRun` | 1 x 1 | 12k | One metre of a horizontal pipe pair (0.2 and 0.12 m) on a saddle support, running along X from x -0.5 to +0.5 exactly (seven in a row make one run), centre at z 0.35. |
| `WS_P_Crate` | 2 x 1 | 25k | Weathered wood-and-steel service crate 2 x 1 x 0.8 m with stencils, straps, a tarp corner. |

Fracture: props break into their real sub-parts plus torn/split pieces (racks fold and spill boxes as chunks, the tank
splits along a weld, the dish snaps off its mount, solar glass shatters into a few panes).

Previews: each piece as in the shared brief, plus `previews/props_lineup.png` (all props in a row with a 1.8 m grey
human), `previews/assembly_floor.png` (layout.json's level 0 props in place inside grey walls, camera 2 m up in the
main bay, warm light), `previews/assembly_roof_props.png` (level 3 props on a grey 20 x 16 m roof at z 9, from above).
