# FT_Props_Living (whole batch; the queue runs it as the _P1.. parts below): Frontier Tropical kit, 34 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes living furniture and fittings: beds, lockers, wardrobes, desks, chairs, kitchens, bathrooms, sofas, tables, shelves, lights, fans, plants.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch"): read them first. Where this part says more, it wins.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_CeilingLight` | 1 x 1 | steel | - | - | 15k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 11, 12, 13, 14, 15, 16, 17, 18 | Pendant industrial light: enamel shade, cage, warm LED (emissive), hangs from a 3 m ceiling. *(hangs from the ceiling: its top is the fixing plate; the import hangs it under the 2.75 m ceiling)* |
| `FT_P_CeilingFan` | 1 x 1 | steel | `FT_P_CeilingFan_Blades` | - | 15k | 01, 02, 03, 04, 05, 06, 07, 08, 09, 10, 12, 13, 14, 15, 16, 17, 18 | 1.4 m ceiling fan, 4 timber-look blades as <Piece>_Blades (spins), brushed motor. *(hangs from the ceiling: its top is the fixing plate; the import hangs it under the 2.75 m ceiling)* |
| `FT_P_WallLight` | 1 x 1 | steel | - | - | 15k | 05 | Caged bulkhead wall light (emissive). *(wall-mounted: flat back on the +Y side, at its real height above z 0; the import puts the back on the wall face)* |
| `FT_P_Extinguisher` | 1 x 1 | steel | - | - | 15k | 01, 04, 08, 09, 16 | Red extinguisher on a wall bracket with a sign plate (no text, pictogram only). *(wall-mounted: flat back on the +Y side, at its real height above z 0; the import puts the back on the wall face)* |
| `FT_P_RainTank` | 1 x 1 | steel | - | - | 15k | 01, 04, 05, 07, 10, 12, 14, 18 | Sage-green 2,000 l corrugated poly rain tank on a block stand, with a downpipe to eave height (3.4 m), tap. |
| `FT_P_Plant` | 1 x 1 | fabric | - | - | 15k | 01, 02, 03, 04, 06, 07, 12, 17, 18 | Potted tropical palm in a glazed pot. |
| `FT_P_Bollard` | 1 x 1 | steel | - | - | 15k | 01, 13 | Yellow steel bollard 1 m, concrete-filled. |
| `FT_P_DoubleBed` | 2 x 2 | timber | `FT_P_DoubleBed_Net` | - | 80k | 02, 18 | Teak double bed, linen in sage and off-white, two pillows, a folded throw; mosquito net frame as <Piece>_Net (hideable). |
| `FT_P_Bed` | 1 x 2 | steel | `FT_P_Bed_Net` | - | 40k | 03 | Single steel-frame bed, olive blanket, pillow, mosquito net on a frame as <Piece>_Net. |
| `FT_P_Bunk` | 1 x 2 | steel | `FT_P_Bunk_Net` | - | 40k | 03, 13 | Two-tier steel bunk with ladder, two mattresses, olive blankets, nets as <Piece>_Net. Sleeps two (code task). *(2 sleeping places)* |
| `FT_P_Footlocker` | 1 x 1 | steel | `FT_P_Footlocker_Lid` | 1 (Apparel, Weapons, Items) | 15k | 03, 13 | Olive steel footlocker 0.9 x 0.45 x 0.45 m; lid as <Piece>_Lid (opens); inside one slot shows the stored items. |
| `FT_P_Wardrobe` | 2 x 1 | timber | `FT_P_Wardrobe_DoorL`, `FT_P_Wardrobe_DoorR` | 6 (Apparel) | 40k | 02, 18 | Teak two-door wardrobe 2.0 m tall, doors as <Piece>_DoorL/_DoorR; hanging rail and shelves inside are slots (clothes stored are shown on the rail). |
| `FT_P_Locker` | 1 x 1 | steel | `FT_P_Locker_Door` | 2 (Apparel) | 15k | 02, 11, 13, 15 | Bank of two grey steel lockers with vents and padlocks; door <Piece>_Door; slots inside. |
| `FT_P_Desk` | 2 x 1 | timber | - | - | 40k | 01, 02, 06, 13 | Teak and steel desk with a drawer pedestal, desk lamp (emissive), a few papers. |
| `FT_P_Chair` | 1 x 1 | timber | - | - | 15k | 02, 03, 04, 11, 12, 13, 17, 18 | Teak slat chair on a steel frame. |
| `FT_P_OfficeChair` | 1 x 1 | fabric | - | - | 15k | 01, 06, 13, 17 | Grey mesh office chair on castors. |
| `FT_P_Kitchenette` | 2 x 1 | steel | - | - | 40k | 02 | Kitchenette bench: two-plate hob, small sink, teak top, sage-green cupboards, shelf above with a kettle. |
| `FT_P_KitchenBench` | 3 x 1 | steel | - | - | 40k | 18 | Family kitchen run: oven and four-plate cooker, sink, teak top, open shelves with jars above. |
| `FT_P_Fridge` | 1 x 1 | steel | `FT_P_Fridge_Door` | 3 (Food) | 15k | 02, 18 | Stainless upright fridge 1.8 m, door <Piece>_Door; three shelf slots inside show the food stored. |
| `FT_P_Shower` | 1 x 1 | glass | `FT_P_Shower_Glass` | - | 15k | 02, 03, 18 | Tiled shower corner with glass screen (<Piece>_Glass), chrome rose, drain. |
| `FT_P_Toilet` | 1 x 1 | ceramic | - | - | 15k | 02, 03, 18 | White ceramic toilet with cistern, paper holder. |
| `FT_P_Basin` | 1 x 1 | ceramic | - | - | 15k | 02, 03, 18 | Wall basin on a teak vanity, mirror and shelf above. |
| `FT_P_Sofa` | 2 x 1 | fabric | - | - | 40k | 12, 17, 18 | Teak-framed sofa with sage canvas cushions, two prints. |
| `FT_P_Armchair` | 1 x 1 | fabric | - | - | 15k | 06, 07, 12, 17 | Planter's armchair: teak frame, canvas seat. |
| `FT_P_HammockChair` | 1 x 1 | fabric | `FT_P_HammockChair_Swing` | - | 15k | 18 | Macrame hammock chair hanging from a steel stand, cushion; the chair <Piece>_Swing sways. |
| `FT_P_CoffeeTable` | 2 x 1 | timber | - | - | 40k | 12, 17 | Low teak trunk-style table. |
| `FT_P_EndTable` | 1 x 1 | timber | - | - | 15k | 12, 18 | Teak side table with a lamp. |
| `FT_P_TableSquare` | 2 x 2 | timber | - | - | 80k | 03, 04, 11, 13, 18 | Square teak table for four. |
| `FT_P_Bookcase` | 2 x 1 | timber | - | 8 (Books) | 40k | 06, 07, 17, 18 | Teak bookcase 2.0 m, four shelves as 8 slots (books stored are shown). |
| `FT_P_Shelf` | 2 x 1 | steel | - | 8 (Items) | 40k | 01, 14, 15 | Grey steel shelving 2.0 m, four levels as 8 slots (whatever is stored stands on them). |
| `FT_P_FileCabinet` | 1 x 1 | steel | - | - | 15k | 01, 06 | Four-drawer grey steel filing cabinet. |
| `FT_P_Washer` | 1 x 1 | steel | `FT_P_Washer_Drum` | - | 15k | 02 | Front-load washer with a dryer stacked on it; drum <Piece>_Drum turns. |
| `FT_P_TV` | 2 x 1 | electronics | - | - | 40k | 12 | Flat screen on a wall bracket over a low teak cabinet; screen emissive. |
| `FT_P_GardenBed` | 2 x 1 | timber | - | - | 40k | 18 | Raised hardwood veggie bed with soil (plants grown in it are drawn by the game), a bamboo trellis. |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
