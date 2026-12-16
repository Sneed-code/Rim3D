# FT_Props_Work (whole batch; the queue runs it as the _P1.. parts below): Frontier Tropical kit, 33 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes work and power: racking, forklift, workshop machines, research benches, generator, batteries, solar, wind, tanks, hydroponics.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch"): read them first. Where this part says more, it wins.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_PalletRack` | 3 x 1 | steel | - | 6 (Items) | 40k | 01 | Heavy pallet racking 3 m long, 2.8 m tall (under the 3 m ceiling), orange beams, sage uprights, three levels of two pallet bays = 6 slots, each a pallet the stored items stand on. |
| `FT_P_PalletStack` | 1 x 1 | timber | - | 1 (Items) | 15k | 01, 05, 08, 14 | A timber pallet on the floor (one slot, stored items stacked on it). |
| `FT_P_Forklift` | 1 x 2 | steel | - | - | 40k | 01 | Small electric forklift (cream and grey), forks lowered; set dressing. |
| `FT_P_HandCart` | 1 x 1 | steel | - | - | 15k | 01 | Two-wheel hand truck leaning on a stack. |
| `FT_P_MaterialRack` | 3 x 1 | steel | - | 6 (Resources) | 40k | 08 | Cantilever steel rack for bar, pipe and planks, three arms levels = 6 slots. |
| `FT_P_Forge` | 3 x 1 | steel | - | - | 40k | 08 | Brick forge with a steel hood and flue, coal bed glowing (emissive, flickers), tongs, quench tank at one end. |
| `FT_P_Anvil` | 1 x 1 | steel | - | - | 15k | 08 | Anvil on a hardwood stump with a hammer. |
| `FT_P_Lathe` | 3 x 1 | steel | `FT_P_Lathe_Chuck` | - | 40k | 08 | Metal lathe on a bench with a chuck (<Piece>_Chuck spins), swarf, tool rack. |
| `FT_P_DrillPress` | 1 x 1 | steel | - | - | 15k | 08 | Floor drill press, green paint. |
| `FT_P_FabBench` | 5 x 2 | steel | - | - | 120k | 08 | Fabrication bench 5 x 1 m with a robot arm, magnifier lamp, parts bins, screen (emissive). |
| `FT_P_TailorBench` | 3 x 1 | timber | - | - | 40k | 08 | Sewing bench with an electric sewing machine, cutting mat, fabric rolls on a rack. |
| `FT_P_Stonecutter` | 3 x 1 | steel | `FT_P_Stonecutter_Blade` | - | 40k | 08 | Wet saw table with a diamond blade (<Piece>_Blade), water tray, stone blocks. |
| `FT_P_ToolWall` | 2 x 1 | steel | - | - | 40k | 08 | Pegboard tool wall over a red roller cabinet (tools hang in outline). *(wall-mounted: flat back on the +Y side, at its real height above z 0; the import puts the back on the wall face)* |
| `FT_P_CraneBeam` | 1 x 1 | steel | - | - | 15k | 08 | 1 m segment of a yellow overhead gantry beam hung at 2.9 m; FT_P_CraneHoist is the hoist segment. *(hangs from the ceiling: its top is the fixing plate; the import hangs it under the 2.75 m ceiling)* |
| `FT_P_CraneHoist` | 1 x 1 | steel | `FT_P_CraneHoist_Hook` | - | 15k | 08 | Beam segment with the chain hoist, hook <Piece>_Hook (swings). *(hangs from the ceiling: its top is the fixing plate; the import hangs it under the 2.75 m ceiling)* |
| `FT_P_ResearchBench` | 3 x 2 | steel | - | - | 80k | 07 | Lab bench 3 x 1 m: microscope, sample racks, a terminal (emissive), stools tucked under; 2nd metre is the work space. |
| `FT_P_HiTechBench` | 5 x 2 | electronics | - | - | 120k | 07 | Long lab bench with screens, a robot arm, sealed sample cabinet, fume hood at one end. |
| `FT_P_MultiAnalyzer` | 2 x 2 | electronics | `FT_P_MultiAnalyzer_Glass` | - | 80k | 07 | Analyzer cabinet with a glass sample chamber (<Piece>_Glass) and status lights. |
| `FT_P_ServerRack` | 1 x 1 | electronics | - | - | 15k | 07, 14 | 19-inch rack 2.1 m with blinking LEDs (emissive), cable bundles. |
| `FT_P_Whiteboard` | 1 x 1 | steel | - | - | 15k | 07, 17 | Wall whiteboard 1.8 m with marker scribbles (diagrams only, no words). *(wall-mounted: flat back on the +Y side, at its real height above z 0; the import puts the back on the wall face)* |
| `FT_P_PlantRack` | 2 x 1 | steel | - | 6 (Plants, Items) | 40k | 07, 10 | Three-level steel rack with grow strips (emissive), 6 slots show stored plants and seeds. |
| `FT_P_StandingLamp` | 1 x 1 | steel | - | - | 15k | 07 | Brass reading lamp. |
| `FT_P_Generator` | 2 x 2 | steel | `FT_P_Generator_Fan` | - | 80k | 09 | Olive-green diesel genset on a skid: engine, alternator, radiator fan (<Piece>_Fan), exhaust up through the roof. |
| `FT_P_BatteryBank` | 1 x 2 | electronics | - | - | 40k | 09 | Rack of grey battery modules with charge LEDs and cabling. |
| `FT_P_ControlDesk` | 2 x 1 | electronics | - | - | 40k | 09 | Power control desk: switch panel, two screens with grid diagrams (emissive), phone. |
| `FT_P_Switchboard` | 1 x 1 | electronics | - | - | 15k | 09 | Grey electrical switchboard cabinet with hazard stickers (pictograms). *(wall-mounted: flat back on the +Y side, at its real height above z 0; the import puts the back on the wall face)* |
| `FT_P_FuelTank` | 4 x 3 | steel | - | tank gauge | 120k | 09 | Horizontal 10,000 l fuel tank on saddles inside a low concrete bund, gauge, pump, hazard diamond pictogram. |
| `FT_P_SolarArray` | 4 x 4 | glass | - | - | 120k | 09 | Ground-mount solar array: 8 PV modules on a tilted steel frame. |
| `FT_P_WindTurbine` | 5 x 2 | steel | `FT_P_WindTurbine_Rotor` | - | 120k | 09 | Small lattice-mast wind turbine 9 m, three-blade rotor <Piece>_Rotor (spins), tail vane. |
| `FT_P_HydroRack` | 4 x 1 | steel | - | 12 plant spots | 80k | 10 | Three-tier hydroponic rack 4 m: white trays, purple-white grow lights (emissive) on each tier, pipes; each tier's plants are the game's (12 plant slots). |
| `FT_P_NutrientTank` | 1 x 1 | steel | - | - | 15k | 10 | Translucent 500 l tank with level line, dosing pump and pipes. |
| `FT_P_Pump` | 1 x 1 | steel | - | - | 15k | 10 | Blue pump on a skid with valves. |
| `FT_P_HarvestTable` | 2 x 1 | steel | - | - | 40k | 10 | Stainless table with crates and scales. |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
