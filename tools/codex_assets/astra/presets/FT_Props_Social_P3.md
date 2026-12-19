# FT_Props_Social part 3/8: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes prison, defence, trade, recreation, barn and HQ props.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 3 of 8 of FT_Props_Social
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Social are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P3.jpg`; your notes go in `README.md` under a heading `Part 3`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_ProduceStall` | 2 x 1 | timber | - | 4 (Food, Items) | 40k | 14 | Tilted timber crate stall, 4 crate slots (stored food/goods are shown in the crates). |
| `FT_P_CommsDesk` | 3 x 2 | electronics | - | - | 80k | 14 | Comms desk: radio stack, two screens (emissive), microphone, headset, wall chart; 2nd metre is the seat space. |
| `FT_P_Safe` | 1 x 1 | steel | `FT_P_Safe_Door` | 2 (Silver, Valuables) | 15k | 14 | Heavy safe with a dial, door <Piece>_Door; 2 slots (silver and valuables stored are shown). |
| `FT_P_TradeBeacon` | 1 x 1 | electronics | - | - | 15k | 14 | Trade beacon post: sensor dome, amber beacon light (emissive, pulses), cable to the pad. |
| `FT_P_AntennaMast` | 2 x 2 | steel | - | - | 80k | 14 | 12 m lattice comms mast with dishes, panels and a red light (emissive), guy anchors. |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
