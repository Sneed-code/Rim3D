# One set of materials for both games (2026-12-30)

sneed: grain and detail on every material, true to its kind, right the first time, one rule for this game and the later fantasy city.
Branch only, no PR yet; nothing here has been compiled or seen in Unreal.

- `assets/materials.json`: 119 materials, each with its own free scan, size, colour and gloss. `tools/materials/` makes the sheets, checks
  them and draws test plates (`docs/design/materials.md`). The sheets themselves are not in Git (project files `materials/textures`).
- `tools/check_surfaces.py --sheets <folder>` checks materials; for models it now also fails on missing or stretched texture placement,
  sunburst lids, clay-like carving and stamped ornament. **Older models have not been measured with the new tests; the packing thread does that.**
- Close-up grain: 7 layers more (granite, marble, sandstone, limestone, slate, brass, pine; about 9 MB), metal carries its marks in the shine
  and stays smooth where rubbed, every instanced copy starts elsewhere in the grain and has its own shade (`PerInstanceRandom`).
  **After merging run the micro_surfaces and WetLook art steps** (both are in `tools/art_steps.json` and notice the change by themselves).
  To look at in the game: gun metal close up, a row of equal shelves, stone walls.
