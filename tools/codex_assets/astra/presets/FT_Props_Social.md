# FT_Props_Social (whole batch; the queue runs it as the _P1.. parts below): Frontier Tropical kit, 39 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes prison, defence, trade, recreation, barn and HQ props.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch"): read them first. Where this part says more, it wins.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_CellBed` | 1 x 2 | steel | - | - | 40k | 11 | Steel cell bed bolted to the wall, thin mattress. |
| `FT_P_CellToilet` | 1 x 1 | steel | - | - | 15k | 11 | Stainless toilet-basin combo. |
| `FT_P_GuardDesk` | 2 x 1 | electronics | - | - | 40k | 11 | Guard desk with three CCTV screens (emissive), radio, logbook. |
| `FT_P_CCTV` | 1 x 1 | electronics | - | - | 15k | 11 | Wall camera on a bracket, red LED. *(wall-mounted: flat back on the +Y side, at its real height above z 0; the import puts the back on the wall face)* |
| `FT_P_YardBench` | 2 x 1 | concrete | - | - | 40k | 11 | Concrete bench with a steel seat. |
| `FT_P_PullUpBar` | 1 x 1 | steel | - | - | 15k | 11 | Pull-up/dip station, worn grips. |
| `FT_P_Sandbags` | 1 x 1 | fabric | - | - | 15k | 13 | Waist-high stacked sandbags (olive/tan), sagging naturally. |
| `FT_P_WeaponRack` | 2 x 1 | steel | - | 6 (Weapons) | 40k | 03, 11, 13 | Steel rifle rack with 6 upright slots and a shelf; weapons stored are shown in them. |
| `FT_P_Searchlight` | 1 x 1 | steel | `FT_P_Searchlight_Head` | - | 15k | 13 | Searchlight on a yoke; the head <Piece>_Head turns, lens emissive. |
| `FT_P_MarketCounter` | 3 x 1 | timber | - | 3 (Items) | 40k | 14 | Timber market counter with a scale and a cash box; 3 top slots show items for sale. |
| `FT_P_ProduceStall` | 2 x 1 | timber | - | 4 (Food, Items) | 40k | 14 | Tilted timber crate stall, 4 crate slots (stored food/goods are shown in the crates). |
| `FT_P_CommsDesk` | 3 x 2 | electronics | - | - | 80k | 14 | Comms desk: radio stack, two screens (emissive), microphone, headset, wall chart; 2nd metre is the seat space. |
| `FT_P_Safe` | 1 x 1 | steel | `FT_P_Safe_Door` | 2 (Silver, Valuables) | 15k | 14 | Heavy safe with a dial, door <Piece>_Door; 2 slots (silver and valuables stored are shown). |
| `FT_P_TradeBeacon` | 1 x 1 | electronics | - | - | 15k | 14 | Trade beacon post: sensor dome, amber beacon light (emissive, pulses), cable to the pad. |
| `FT_P_AntennaMast` | 2 x 2 | steel | - | - | 80k | 14 | 12 m lattice comms mast with dishes, panels and a red light (emissive), guy anchors. |
| `FT_P_HitchShelter` | 3 x 2 | timber | - | - | 80k | 14 | Timber hitching rail with a small corrugated shade roof on four posts, rings, a feed bin. |
| `FT_P_Trough` | 2 x 1 | steel | - | - | 40k | 14, 15 | Galvanised water trough with a float valve. |
| `FT_P_Bar` | 4 x 1 | timber | - | - | 80k | 12 | Bar counter 4 m: teak top, corrugated-iron front, foot rail, beer taps. |
| `FT_P_BarShelf` | 3 x 1 | timber | - | 9 (Drinks, Drugs) | 40k | 12 | Back-bar shelving with mirror strips, 9 slots: the colony's stored beer and drinks stand on it. |
| `FT_P_Kegs` | 1 x 1 | steel | - | 2 (Drinks) | 15k | 12, 16 | Keg rack, 2 slots (stored beer shows as kegs). |
| `FT_P_BarStool` | 1 x 1 | timber | - | - | 15k | 12 | Teak bar stool with a foot ring. |
| `FT_P_PoolTable` | 2 x 4 | timber | - | - | 80k | 12 | Pool table, green cloth, teak frame, balls racked, cues on it. |
| `FT_P_PokerTable` | 2 x 2 | timber | - | - | 80k | 12 | Octagonal card table with green baize, chips and cards. |
| `FT_P_ChessTable` | 1 x 2 | timber | - | - | 40k | 12 | Teak chess table with a board set up. |
| `FT_P_Piano` | 2 x 1 | timber | `FT_P_Piano_Lid` | - | 40k | 12 | Upright piano, worn walnut, a stool; lid <Piece>_Lid. |
| `FT_P_DeckChair` | 1 x 1 | timber | - | - | 15k | 12, 17 | Teak lounger chair with a canvas cushion. |
| `FT_P_AnimalBed` | 1 x 1 | fabric | - | - | 15k | 15 | Straw bed in a low timber frame. |
| `FT_P_HayBin` | 1 x 1 | timber | - | 2 (Feed) | 15k | 15 | Hay rack and bin, 2 slots (stored hay/kibble is shown). |
| `FT_P_MilkStall` | 2 x 2 | steel | - | - | 80k | 15 | Milking stall with head bail, stainless bucket, stool. |
| `FT_P_ShearTable` | 2 x 1 | timber | - | 1 (Wool) | 40k | 15 | Shearing board with handpiece on a drop, wool bin (stored wool shows). |
| `FT_P_NestBoxes` | 2 x 1 | timber | - | 2 (Eggs) | 40k | 15 | Six-hole timber nest boxes on legs with straw; eggs laid are shown in them (2 slots). |
| `FT_P_HayLoft` | 4 x 3 | timber | - | 8 (Feed) | 120k | 15 | Timber hay loft: a platform 2.4 m up on six posts with a ladder at its front and a rail, 8 slots on top where stored hay shows as square bales; under it an open stall (the posts are the solid part). |
| `FT_P_MapTable` | 3 x 2 | timber | `FT_P_MapTable_Glass` | - | 80k | 17 | Planning table 3 x 2 m with a raised relief map under glass (<Piece>_Glass), pins, lamps over it. |
| `FT_P_GunRack` | 2 x 1 | steel | - | 8 (Weapons) | 40k | 17 | Lockable armoury gun rack: 8 upright slots and a top shelf; stored guns are shown in it. |
| `FT_P_ArmourStand` | 1 x 1 | steel | - | 1 (Apparel) | 15k | 17 | Mannequin stand; stored armour and helmet are worn by it (1 apparel set slot). |
| `FT_P_AmmoCrate` | 1 x 1 | steel | - | 2 (Ammo, Items) | 15k | 17 | Olive ammo crates stack, 2 slots (stored ammo/explosives shown). |
| `FT_P_ReceptionDesk` | 3 x 1 | timber | - | - | 40k | 17 | Teak reception counter with a terminal (emissive), bell, plant. |
| `FT_P_GrandDesk` | 3 x 1 | timber | - | - | 40k | 17 | Big carved hardwood desk with green leather top, lamp, globe. |
| `FT_P_Flagpole` | 1 x 1 | steel | `FT_P_Flagpole_Flag` | - | 15k | 17 | 8 m flagpole; flag cloth <Piece>_Flag (the game waves it, colony colours). |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
