# Run WS_Shell (letter S): walls and doors of the vehicle workshop

Material names `WS_S_...`. Your pieces (all 1 x 1 cell, 3 m tall, wall rules from the shared brief):

| Piece | What it is |
| --- | --- |
| `WS_W_Plain_A` | Standard outer wall: outside dark riveted steel cladding panels (1 m module, horizontal lap seam at 1.5 m, rivet rows), inside riveted lining with two horizontal girts and a cable run. Moderately weathered. |
| `WS_W_Plain_B` | Same build, heavily weathered: rust streaks from rivets and seams, a dented and patch-welded panel, wet-stained dark lower half, moss/algae line at the base outside. |
| `WS_W_Plain_C` | Same build with a structural steel **I-column** on the inside face (0.25 m flange, bolted base plate, splice plate at z 0 and 3 so stacked columns read continuous), conduit clipped to it. |
| `WS_W_Corner` | Outer corner: one wall band along local X from x -0.25 to +0.5 and one along local Y from y -0.25 to +0.5, joined as a corner (outside faces -Y and -X, a corner trim angle and a downpipe on the outside corner). It meets a straight wall at x = +0.5 and another at y = +0.5. |
| `WS_W_Tee` | Straight wall (outside -Y) with a wall band leaving its inside face towards +Y (x -0.25..0.25, y 0.25..0.5): where an interior wall meets it. |
| `WS_W_Louvre` | Outer wall with a 0.9 x 1.2 m opaque ventilation louvre (angled blades, hood, bird mesh behind) centred at z 1.8; rain streaks below it. |
| `WS_W_Pipes_L0` | Outer wall (ground storey) with the external pipe cluster: three vertical pipes (0.15, 0.1, 0.08 m) on brackets on the outside face, starting at z 0.5 from a valve/elbow group. |
| `WS_W_Pipes_L1` | The same pipes continuing straight through z 0..3, a flanged joint and a small junction box. |
| `WS_W_Pipes_L2` | The same pipes rising to z 3.0 and turning over the top with elbows onto the roof (may rise to z 3.6 above the wall top and lean 0.3 m back). |
| `WS_W_Jamb` | Outer wall beside a roller door: on BOTH end faces (x = +-0.5) a steel roller-door guide channel and a heavy door-frame column; inside, a door control box with a yellow/black striped edge. |
| `WS_W_RollerUpper` | The upper part of the 10 m main door (sits on top of a `WS_D_RollerBay`): the ribbed roller curtain (horizontal slats, 0.1 m pitch) hanging closed in its frame z 0..3, no side guides (neighbours are more of the same, ten in a row make one 10 m door; the jambs carry the guides). |
| `WS_W_RollerHeader` | Top storey above the main door: a heavy box-section lintel beam z 0..0.6 with the rolled curtain **coil drum and its hood** (diameter 0.7 m) on the inside face from z 0.6..1.4 (the drum spans the full cell so ten in a row make one drum); above that, cladding to z 3. |
| `WS_W_Divider_A` | Interior wall (both faces interior lining, no outside cladding): riveted steel sheet over a steel frame, wiring, a fire extinguisher bracket. |
| `WS_W_Divider_B` | Interior wall variant: tool hooks and a hanging chain hoist hook on one face, a cable tray. |
| `WS_W_OfficeGlazed` | Office wall facing the bay: steel frame 0.5 m thick with a 0.9 x 1.2 m window (sill z 0.9) of grimy wired glass in a rubber gasket (the glass a closed solid pane 10 mm thick, material `WS_S_Glass`: smooth, reflective, slightly blue-grey, mostly opaque-looking), steel lower panel. |
| `WS_D_RollerBay` | Main-door ground cell: frame and the **moving roller curtain** part `WS_D_RollerBay_Leaf` (ribbed slats, bottom rail with rubber seal, 1.0 m wide, z 0..3, closed). Opening = the game slides the Leaf straight up 3.0 m into the storey above (where WS_W_RollerUpper hides it). Leaf origin at its bottom centre. |
| `WS_D_RollerSmall` | Side roller door cell: 2.7 m clear height with a steel header z 2.7..3.0 that holds a small coil drum; moving part `WS_D_RollerSmall_Leaf` (curtain z 0..2.7) that slides up 2.5 m (into the header, the game clips it). |
| `WS_D_Person` | Outside personnel door in the wall: 0.74 m x 2.15 m steel door with a 0.3 x 0.8 m vision window, heavy frame, a small rain hood above, a push bar inside, kick plate; the rest of the cell is cladding wall. Moving part `WS_D_Person_Leaf` hinged on its left edge seen from outside (origin on the hinge axis at the bottom, swings inwards to +Y up to 100 degrees). |
| `WS_D_PersonInterior` | The same door in an interior wall (both faces lining), no hood. Leaf `WS_D_PersonInterior_Leaf`. |
| `WS_D_Office` | Office door: glazed steel door (glass upper half) 0.74 x 2.15 m in a 0.5 m office wall; Leaf `WS_D_Office_Leaf` hinged like WS_D_Person. |

Also in pieces.json for each door: `"door": {"leaf": "<name>", "move": "slide_z" or "hinge_z", "distance" or "angle"}`.

Assembly previews (use layout.json: place every instance of YOUR pieces with its `blender` x, y, z and rotZ; draw the
other runs' pieces as plain grey boxes so the shape reads): `previews/assembly_front.png` (from the front-left at 30 m,
like concept.png's camera), `previews/assembly_back.png` (rear-right), `previews/assembly_inside.png` (inside the main
bay looking at the front door from 2 m up, the roof left off), `previews/assembly_close.png` (close-up at 2 m of the
front wall by the person door and pipes, showing rivets/rust/wet at full texture resolution), `previews/door_open.png`
(main door and one side door with their leaves raised). Check the corners, tees, jambs and storey seams meet cleanly.
