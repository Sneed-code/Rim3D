# FT_Props_Work part 4/7: Frontier Tropical kit, 5 pieces  [Codex Astra 6.3 HIGH, final quality]

This batch makes work and power: racking, forklift, workshop machines, research benches, generator, batteries, solar, wind, tanks, hydroponics.

The rules every batch follows are in the second half of this file ("Frontier Tropical kit: rules for every model batch", then "FINAL QUALITY"): read them first. Where this part says more, it wins.

## This job: part 4 of 7 of FT_Props_Work
Make ONLY the 5 pieces in the table below. The other parts of FT_Props_Work are separate jobs that run one after another in this same folder: never delete or change their files; in `pieces.json` add or replace only your own pieces' entries (keep the rest). Your previews go in `previews/` as usual and your contact sheet is `contact_sheet_P4.jpg`; your notes go in `README.md` under a heading `Part 4`.
The set previews are made by the batch's last part; you only preview your own pieces.

## Pieces
'Used in' = the building numbers (concepts/NN_*.jpg, layouts/NN_*.json) that use the piece.

| Piece | Cells x,y | Material | Separate parts | Storage slots | Tris | Used in | What to model |
|---|---|---|---|---|---|---|---|
| `FT_P_ResearchBench` | 3 x 2 | steel | - | - | 80k | 07 | Lab bench 3 x 1 m: microscope, sample racks, a terminal (emissive), stools tucked under; 2nd metre is the work space. |
| `FT_P_HiTechBench` | 5 x 2 | electronics | - | - | 120k | 07 | Long lab bench with screens, a robot arm, sealed sample cabinet, fume hood at one end. |
| `FT_P_MultiAnalyzer` | 2 x 2 | electronics | `FT_P_MultiAnalyzer_Glass` | - | 80k | 07 | Analyzer cabinet with a glass sample chamber (<Piece>_Glass) and status lights. |
| `FT_P_ServerRack` | 1 x 1 | electronics | - | - | 15k | 07, 14 | 19-inch rack 2.1 m with blinking LEDs (emissive), cable bundles. |
| `FT_P_Whiteboard` | 1 x 1 | steel | - | - | 15k | 07, 17 | Wall whiteboard 1.8 m with marker scribbles (diagrams only, no words). *(wall-mounted: flat back on the +Y side, at its real height above z 0; the import puts the back on the wall face)* |

## Set previews and focus
- Set previews: `set_rooms.png`, a grid of small room vignettes (3 x 3 m floor, two walls in plain grey) furnished with this batch's props as the plans use them; storage props shown EMPTY and once more `set_storage.png` with simple grey boxes placed at every `SlotNN` to prove the slots work.
- Look hardest at the concepts in the table's 'Used in' column (interior cutaways show the furniture).
