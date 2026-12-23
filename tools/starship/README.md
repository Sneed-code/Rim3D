# The colony starship's scripts

Need: `pip install bpy==5.3.1 pillow numpy`. Models, sheets and pictures are rebuilt by script and not in Git. Design: `docs/design/starship.md`.

| Script | What it does |
|---|---|
| `hull.py` | every outside piece and gun, and `layout()` that places them, each with the build section it belongs to |
| `sheets.py <scans> <out>` | thirteen tiling 2K sheets from ambientCG scans (CC0): Metal007, 021, 022, 046A, 048C, MetalPlates013, PaintedMetal006, 009, 011, 012, DiamondPlate008C, Rust006, Rock035, Scratches003, 005, Leaking003, 008, Concrete046 |
| `scene.py <sheets> <out.png> --view quarter` | quick pictures on plain ground (20 s); `--clay` for shapes only, `--only SS_Bridge` for one piece |
| `site.py` | the ship on a pad beside the robotics building with people, for judging size |
| `props.py <sheets> <out.png>` | dock slab, crane and the parts one carries; draws them to look at |
| `export_models.py` | GLB files with detail levels; `--join` writes `data/ships/starship.json` (what stands where) |
| `rooms.py` | the inside, ten rooms in the ship's own frame, on the cruiser's furniture in this ship's sheets |
| `deck_plan.py <json>` | measures the rooms and writes `data/ships/starship_deck.json`; `--look` a plan from above, `--shot <view>` a picture |
| `make_defs.py` | writes the hull's breakable pieces and guns to `data/defs/Ships`, `ShipGuns` |
| `make_items.py` | writes the parts, recipes, sections, research and dock blueprint; change numbers here, then run it |

`sheets.py` also needs `IS_Detail_*`, `IS_Wear` and `IS_Jet` from `tools/imperial/make_detail.py` in the out folder (also in the imperial kit), and the rooms `IS_Cloth_*`, `IS_Leather_*` and `IS_Display` from that kit. The modelling kit is `tools/imperial/islib.py`.
