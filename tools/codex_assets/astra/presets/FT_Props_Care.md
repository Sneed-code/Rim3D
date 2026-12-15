# FT_Props_Care (whole batch; the queue runs it as the _P1.. parts below): Frontier Tropical kit, 25 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes food, medicine and chemistry: mess tables, kitchen, cold racks, hospital, refinery, brewery, drug lab.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch"): read them first. Where this part says more, it wins.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_MessTable` | 4 x 2 | timber | - | - | 80k | 04 | Long teak mess table 4 x 1 m on sage-green steel legs (the 2nd metre of depth is the sitting space), condiments. |
| `FT_P_MessBench` | 4 x 1 | timber | - | - | 80k | 04 | Teak bench 4 m on steel legs. |
| `FT_P_Stove` | 3 x 1 | steel | - | - | 40k | 04 | Commercial range: six burners, two ovens, stainless hood with flue as one piece, pots on it. |
| `FT_P_Butcher` | 2 x 1 | steel | - | - | 40k | 04 | Stainless butcher bench with a hardwood block, knives on a magnet rail, hooks over it. |
| `FT_P_Sink` | 2 x 1 | steel | - | - | 40k | 04, 10, 15 | Double stainless sink bench with a spray tap. |
| `FT_P_PantryShelf` | 2 x 1 | steel | - | 8 (Food) | 40k | 04 | Wire pantry shelving, four levels, 8 slots (sacks, jars and tins stored are shown). |
| `FT_P_ColdRack` | 2 x 1 | steel | - | 10 (Food, Medicine) | 40k | 04, 05 | Galvanised cold-room rack 2.2 m, frosted, five levels as 10 slots. |
| `FT_P_CarcassRail` | 3 x 1 | steel | - | 6 (Meat, Corpses) | 40k | 05 | Overhead rail on posts with 6 sliding hooks; each hook a slot where stored meat or corpses hang. |
| `FT_P_ColdSuitRack` | 1 x 1 | steel | - | 3 (Apparel) | 15k | 05 | Wall hooks and a bench; 3 hook slots show stored jackets, boots below. |
| `FT_P_HospitalBed` | 1 x 2 | steel | - | - | 40k | 06, 11 | Adjustable hospital bed with rails, white linen, sage blanket, IV pole. |
| `FT_P_OpTable` | 1 x 2 | steel | - | - | 40k | 06 | Surgical table with a twin-head operating light on an arm (lights emissive), instrument tray. |
| `FT_P_Monitor` | 1 x 1 | electronics | - | - | 15k | 06, 11 | Vitals monitor on a wheeled stand, screen emissive with traces. |
| `FT_P_MedCabinet` | 1 x 1 | steel | `FT_P_MedCabinet_Glass` | 4 (Medicine) | 15k | 06, 11 | White steel cabinet with glass doors (<Piece>_Glass), 4 slots (medicine stored is shown). |
| `FT_P_MedShelf` | 2 x 1 | steel | - | 8 (Medicine, Drugs) | 40k | 06 | Locked white steel shelving, 8 slots. |
| `FT_P_MedFridge` | 1 x 1 | steel | `FT_P_MedFridge_Door` | 3 (Medicine) | 15k | 06 | Glass-door pharmacy fridge, 3 slots. |
| `FT_P_Trolley` | 1 x 1 | steel | - | - | 15k | 06 | Stainless dressing trolley, kidney dishes. |
| `FT_P_WaitingBench` | 2 x 1 | timber | - | - | 40k | 06 | Slatted teak bench, steel frame. |
| `FT_P_Refinery` | 3 x 2 | steel | - | - | 80k | 16 | Chemfuel refinery: two stainless reactor tanks, pipework, valves, a gauge panel, pump. |
| `FT_P_DistillColumn` | 1 x 1 | steel | - | - | 15k | 16 | 2.9 m stainless column with ladder rungs, insulation, gauges. |
| `FT_P_DrumFiller` | 2 x 1 | steel | - | - | 40k | 16 | Drum filling frame with a hose and nozzle, one drum on a scale. |
| `FT_P_DrumRack` | 2 x 1 | steel | - | 4 (Fuel, Items) | 40k | 16 | Two-level drum rack, 4 slots: stored chemfuel/barrels are shown as drums. |
| `FT_P_BrewKettle` | 2 x 2 | steel | - | - | 80k | 16 | Copper-clad brew kettle and mash tun on a platform with a stair, steam vent. |
| `FT_P_FermentTank` | 1 x 1 | steel | - | - | 15k | 16 | Conical stainless fermenter on legs, valve. |
| `FT_P_Barrel` | 1 x 1 | timber | - | - | 15k | 16 | Oak barrel on a cradle with a tap and airlock. |
| `FT_P_DrugLab` | 3 x 1 | steel | `FT_P_DrugLab_Glass` | - | 40k | 16 | Chemistry bench: glassware, hot plate, balance, fume hood (glass sash <Piece>_Glass). |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
