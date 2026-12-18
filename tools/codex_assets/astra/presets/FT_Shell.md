# FT_Shell (whole batch; the queue runs it as the _P1.. parts below): Frontier Tropical kit, 36 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes the building shell: walls, piers, fences, doors and gates. **This batch goes first and makes the shared material library** (`textures/`) every later batch reuses, so get the materials right here.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch"): read them first. Where this part says more, it wins.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_W_Block_A` | 1 x 1 | block | - | - | 30k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 12, 13, 14, 15, 16, 17, 18 | Exterior wall: 0.5 m concrete plinth band at the foot (z -0.5 to 0, below the floor: the wall stands on the plinth, flush with the plinth face, with a drip groove), then rendered concrete block (off-white, weathered, mould streaks under sills, red-dust splash at the foot) from the floor (z 0) to 3.0 m; a sage-green steel girt at 2.4 m. Inside face painted block, light warm grey. |
| `FT_W_Block_B` | 1 x 1 | block | - | - | 30k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 12, 13, 14, 15, 16, 17, 18 | As FT_W_Block_A with different staining, a conduit run and a small vent brick; used on every other cell. |
| `FT_W_Louvre` | 1 x 1 | timber | `FT_W_Louvre_Blades` | - | 30k | 01, 02, 03, 04, 06, 07, 08, 09, 10, 12, 13, 14, 15, 16, 17, 18 | Block wall with a teak louvre window (0.9-2.2 m): sage-green steel frame, 8 angled teak blades as separate object <Piece>_Blades (pivot on the blade axis line, so the game can open/close them), insect mesh behind, safety-orange stencil tick on the frame. |
| `FT_W_Vent` | 1 x 1 | block | - | - | 30k | 01, 02, 03, 04, 06, 08, 09, 10, 11, 13, 14, 15, 16, 17, 18 | Block wall with a high teak louvre vent band (2.2-2.8 m) for cross-ventilation (as along every concept's eaves). |
| `FT_W_Glass` | 1 x 1 | glass | `FT_W_Glass_Glass` | - | 30k | 07 | Block wall with a steel-framed glass window (0.9-2.4 m), the 6 mm pane a separate object <Piece>_Glass. |
| `FT_W_Slit` | 1 x 1 | block | - | - | 30k | 13 | Thick block wall with a horizontal firing slit (1.2-1.5 m) and a sandbag sill inside, steel slit frame. |
| `FT_W_Heavy` | 1 x 1 | block | - | - | 30k | 11, 13, 14 | Reinforced block wall (prison, armoury, store): plain render, steel corner angles, no openings, both faces hard. |
| `FT_W_Pier` | 1 x 1 | block | - | - | 30k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15, 16, 17, 18 | Where walls meet (corner, tee, cross, end): a block pier with the sage-green steel portal post (0.2 m RHS) built in, downpipe clips; finishes on all four sides so any join looks right. *(placed by the game automatically)* |
| `FT_W_PierInner` | 1 x 1 | block | - | - | 30k | 02, 04, 05, 06, 07, 10, 11, 13, 14, 15, 16, 18 | Interior junction pier: painted block both ways, no plinth band showing (floors run to it). *(placed by the game automatically)* |
| `FT_W_Inner` | 1 x 1 | block | - | - | 30k | 02, 04, 09, 10, 11, 14, 15, 16, 17 | Interior partition: painted block both faces, skirting, a power outlet and switch on one face. |
| `FT_W_Tile` | 1 x 1 | block | - | - | 30k | 02, 03, 06, 18 | Interior partition faced both sides with white 100 mm glazed tiles to 2.1 m then paint (clinic, wet rooms). |
| `FT_W_GlassInner` | 1 x 1 | glass | `FT_W_GlassInner_Glass` | - | 30k | 01, 07 | Interior partition: 0.9 m block dado then steel-framed glazing to 2.7 m; pane object <Piece>_Glass. |
| `FT_W_Panel` | 1 x 1 | panel | - | - | 30k | 04, 05 | Cold-store partition: 100 mm white insulated sandwich panel, aluminium cover strips, frost at the foot. |
| `FT_W_Cage` | 1 x 1 | mesh | - | - | 30k | 11, 16, 17 | Steel weld-mesh cage panel 3 m tall in a sage-green RHS frame (armoury, chemical cage, prison yard), see-through. |
| `FT_W_Hatch` | 1 x 1 | steel | - | - | 30k | 04 | Inner wall with a 1.0 m wide serving hatch: stainless counter at 0.95 m, roller shutter box above. |
| `FT_W_Mesh` | 1 x 1 | mesh | - | - | 30k | 03, 04, 06, 12 | Veranda insect screen: teak louvre dado (0-1.0 m), fine insect mesh above to 2.7 m, sage-green steel post at the cell's middle (holds the roof), top rail. Mostly see-through. |
| `FT_W_Rail` | 1 x 1 | steel | - | - | 30k | 02, 17, 18 | Veranda/gallery/balcony edge: sage-green steel post at the outer half (holds the roof, 3 m) with a 1.1 m handrail, mid rail and mesh infill along the cell; yellow-capped where steps meet it. |
| `FT_W_Lattice` | 1 x 1 | steel | - | - | 30k | 13 | Watchtower lattice: two angle-steel legs and cross bracing filling the 1 x 3 m cell side (stacks per level). |
| `FT_W_CabinWall` | 1 x 1 | steel | - | - | 30k | 13 | Watchtower cabin side: 1.0 m steel plate half wall, open window above with a corner post to 2.4 m. |
| `FT_W_SecWall` | 1 x 1 | concrete | `FT_W_SecWall_Wire` | - | 30k | 13 | Perimeter wall: 2.4 m precast concrete panel between sage-green posts, razor wire coil on top (separate object <Piece>_Wire), safety-orange stripe at the base. |
| `FT_W_Cooler` | 1 x 1 | steel | `FT_W_Cooler_Fan`, `FT_W_Cooler_FanOut` | - | 30k | 05 | Block wall with a cold-room evaporator inside (fan as <Piece>_Fan, spins) and on the outside (-Y) a condensing unit on brackets under a small corrugated shade roof (outdoor fan <Piece>_FanOut). Outside unit may stand 0.8 m proud. |
| `FT_W_PenRail` | 1 x 1 | steel | - | - | 12k | 15 | Animal pen divider: 1.3 m galvanised tube rails on sage-green posts, kick board at the foot. |
| `FT_Fence_Mesh` | 1 x 1 | mesh | - | - | 12k | 09, 14 | Compound fence: 2.1 m chain-link on sage-green posts with a top rail and three strands of barbed wire. |
| `FT_Fence_Paddock` | 1 x 1 | timber | - | - | 12k | 15 | Paddock post-and-rail: weathered hardwood posts, three rails, galvanised wire mesh at the foot. |
| `FT_D_Timber` | 1 x 1 | timber | `FT_D_Timber_Leaf` | - | 35k (leaf included) | 01, 02, 03, 04, 06, 07, 08, 10, 12, 13, 15, 16, 17, 18 | Exterior teak door 0.9 x 2.1 m with a louvred upper panel, brass lever, caged bulkhead light over it (emissive), sage-green steel frame in the block wall. Leaf hinges, swings in. *(leaf motion hinge)* |
| `FT_D_Inner` | 1 x 1 | timber | `FT_D_Inner_Leaf` | - | 35k (leaf included) | 01, 02, 03, 04, 06, 07, 09, 10, 11, 14, 15, 16, 17, 18 | Interior flush timber door 0.82 x 2.04 m, painted frame, kick plate. *(leaf motion hinge)* |
| `FT_D_Screen` | 1 x 1 | mesh | `FT_D_Screen_Leaf` | - | 35k (leaf included) | 03, 04, 06, 12 | Veranda screen door: teak frame, insect mesh, spring closer, in the mesh-screen wall. *(leaf motion hinge)* |
| `FT_D_Steel` | 1 x 1 | steel | `FT_D_Steel_Leaf` | - | 35k (leaf included) | 05, 06, 11, 13, 14 | Security steel door 0.9 x 2.1 m: heavy frame, vision slot, deadbolt, hazard-stripe jambs. *(leaf motion hinge)* |
| `FT_D_Cold` | 1 x 1 | panel | `FT_D_Cold_Leaf`, `FT_D_Cold_Strips` | - | 35k (leaf included) | 04, 05 | Insulated cold-room door: white panel leaf with heavy chrome hinges and latch, strip curtain behind it as <Piece>_Strips (sways), frost round the seal. *(leaf motion hinge)* |
| `FT_D_Bars` | 1 x 1 | steel | `FT_D_Bars_Leaf` | - | 35k (leaf included) | 11, 16, 17 | Cell/cage gate: steel bars in a frame with a food slot and a heavy lock, slides sideways into the wall. *(leaf motion slide)* |
| `FT_D_Roller` | 1 x 1 | steel | `FT_D_Roller_Leaf` | - | 35k (leaf included) | 01, 08, 09, 10, 14, 15 | 1 m segment of a ribbed steel roller door 2.6 m tall (neighbours make one door), the curtain rolls up into a drum hood; a short cantilevered corrugated awning above the opening outside; yellow bollard at free ends. *(leaf motion lift, 2.6 m)* |
| `FT_D_Gate` | 1 x 1 | steel | `FT_D_Gate_Leaf` | - | 35k (leaf included) | 13 | 1 m segment of the gatehouse's sliding vehicle gate: sage-green steel frame with diagonal bracing and plate, hazard stripes on the leading edge, wheel at the foot; slides sideways. *(leaf motion slide)* |
| `FT_D_FenceGate` | 1 x 1 | mesh | `FT_D_FenceGate_Leaf` | - | 35k (leaf included) | 09, 14 | Chain-link gate leaf in a sage-green frame with drop bolt, matching FT_Fence_Mesh. *(leaf motion hinge)* |
| `FT_D_RailGate` | 1 x 1 | steel | `FT_D_RailGate_Leaf` | - | 35k (leaf included) | 02, 13, 18 | Low gate in a veranda rail: sage-green frame, mesh infill, self-closing hinge. *(leaf motion hinge)* |
| `FT_D_PenGate` | 1 x 1 | steel | `FT_D_PenGate_Leaf` | - | 35k (leaf included) | 15 | Galvanised tube pen gate on a sage-green post, chain latch. *(leaf motion hinge)* |
| `FT_D_PaddockGate` | 1 x 1 | timber | `FT_D_PaddockGate_Leaf` | - | 35k (leaf included) | 15 | Hardwood farm gate with diagonal brace on galvanised hinges. *(leaf motion hinge)* |

## Set previews and focus
- `previews/set_wall_run.png`: a 6 m exterior wall run on a plinth strip (pier, Block_A, Block_B, louvre, glass window, timber door, pier, vent, cooler wall) outside and inside views; `set_corners.png`: corner, tee and end piers with walls joining; `set_veranda.png`: a 4 x 3 m veranda ring of mesh screens with a screen door and rails; `set_doors.png`: every door with its leaf half open; `set_fences.png`: fences and gates on natural ground.
- Material sheet `previews/materials.png`: a sphere and a 1 m tile of every library material.
- Look hardest at concepts 01 warehouse, 03 barracks, 06 clinic, 11 prison, 13 gatehouse, 18 cottage.
