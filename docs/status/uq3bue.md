# uq3bue: Thalassa varied and logical, by rule (2026-12-31)

Built in the cloud on v36w8o `948404ad9`, for the small pack; **no PR, never compiled or seen in Unreal**. Design and all rules: [city-sense.md](../design/city-sense.md).

What changed, measured over all nine districts with `tools/citygen/district/street_sense.py` (same script on both):

| | before | now |
|---|---|---|
| neighbours that look alike | 17 % | 0.3 % |
| neighbours of the same colour / height | 18 % / 31 % | 0 % / 4 % |
| buildings without a main kind of bay (all mixed up) | 37 % | 8 % |
| bare brick patches; the same one twice on a house | 5,298; 3,135 | 21; 0 |
| things on walls over a window | 8,031 | 0 |
| large bare squares (5 m) on a visible side wall | 629 | 5 |
| things in each other: walls / roofs / ground | 12,469 / 3,071 / 449 | 0 / 0 / 105 |
| doors blocked; no way to on foot (of about 15,300) | 1,555; 92 | 0; 1 |
| houses with the river through them | 2 | 0 |
| well kept / used / worn / damaged | all stained | 57 / 30 / 10 / 3 % |

- Every building has a story (wealth, age, how it is kept, why); its colour, height, front, railings, washing and wear follow from it. Neighbours always differ. Corner houses have two fronts.
- Wear is one number per building, by the mixes of `assets/condition.json` (identical to danc43's file; keep one). Before, every wall in Harbourside was stained and patched.
- Things on walls, roofs and the ground keep clear of each other, of windows and of doors; every fenced yard has a way in.
- **Second pass** (the first was too clean and pastel): walls show how they were built (render, board-marked concrete, cast panels, brick or painted block between posts), in the tones of the concept art's layout A; the poor leave concrete and brick bare; free side walls have windows, stairs behind louvres, bathrooms, coolers, floor bands and wires; doors no way leads to became louvres.
- **Windows**: a room, curtain, blind or workshop hall behind every pane by day (before: dark panes); two checks.
- **No plain bay** (sneed's circles on a tower): the one plain sheet that closed 1,430 bays (`DX_Sheet3`) is gone, five real ways to close a bay came for it, 465 bare wall bays became windows or louvres, coolers stand on brackets, works sheds got angle iron. `plain_bays.py` checks all facade pieces: 27 of 58 were found, now 0 (17 blind on purpose, with the reason). Somewhat more coloured walls in Harbourside.
- Wall scans with holes in them are only what damaged walls show. Parked cars are different cars; only some have a cover.
- Found on the way: the borrowed walls (`SR_Wall_*`) never got their house's colour in the game, only in the previews; mended in `DistrictSubsystem.cpp`.

- Town children now pick a play place near their own door (before: 12 blind draws out of 5,400, so whole days could pass without play; the test failed by luck).

Same plan of streets and plots as before (a house across the river is gone, nothing else moves); about 5 % more pieces in Harbourside, time to build the same. Saves: nothing of this is saved, looks come from the seed.

**After merging, on the PC:** art step `district-art` once (the wall materials changed). **New files: `uq3bue/city-district-add/` in the project files, on top of v36w8o's part**. Smokes `district`, `devtravel`. Look at: walls of a well kept and of a damaged house beside each other; rooms behind glass by day; frame time.

**Left over:** the far city beyond the streets still wears photographs of the old walls (`wall_sheet.py`, needs a new bake and an art pack). No painted signs on side walls (needs a new piece). Drowned Coast's half-sunk towers stay worn or damaged on purpose.

Joining: `district_materials.json` "finishes" and `districts.json` "sense" are new or changed blocks; `part-28-0.bin` is ours (eumb53 and v36w8o both have a part 27); eumb53 also edits `materials.py` (other functions). `Instance` has two new numbers, tone and wear; `DistrictDataFloats` is 5.

Checked in the cloud: the whole test build without a warning; all 3,940 unit tests (two needed a fix, rerun after it) and the 50 other ctest checks (one old test changed: `CityEstateTests` now lets factory sheds, `FU_*`, differ in height by `vary`; the rest stay within a tenth); tool tests; `uecheck`, `check_defs`, `check_shaders`, `simcheck` on both changed Unreal files: 0 problems. No online run and no Windows build yet.

Seen while unpacking, not from this branch: `pack-2`'s part list says 8,770,220 bytes for `part-00-0`, the only copy in the project files has 8,961,656.

Found by the full test run: the open rooms could leave a kind of piece with an empty list (an old fault, seen as a rare test failure); mended in `CityDistrict.cpp`, `CityEstateTests` asks for it now.
