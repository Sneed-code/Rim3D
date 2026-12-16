# Preset buildings spec: 18 Frontier Tropical buildings ready for Astra (2026-12-15)

sneed approved the 18 concept pictures (12-15) and asked for them as Pre-made blueprints built by Astra 6.3 medium.
Everything in them is destructible, has its own hit points and sounds, and repairs fill the gaps. This PR is the prep only. **No Astra
run and no game data yet.** A separate build thread runs the batches and then `make_preset.py`.
- `docs/design/preset-buildings.md`: style, grid, plinth, sizes and rooms of all 18, the 198-piece shared kit, storage
  that shows real contents, destruction, hit points, building and repair rules, sound rules (97 cues), code tasks, pipeline, acceptance.
- `tools/presets/`:
  - `kit.py`: the kit;
  - `plans.py`: the floor plans;
  - `layout.py`: checks and writes the layouts; `--png` draws `plans/*.png`;
  - `make_preset.py`: writes defs, floors, cues, research unlocks, `data/blueprints/FT_*.json` and codex_art.
    It writes defs only for delivered pieces, and a blueprint only once all its pieces exist. `--all --out <tmp>` is the
    dry run: check_defs is clean apart from 136 "measure Solids" lines;
  - `sounds.py`: the cue list;
  - `make_briefs.py`: writes the briefs;
  - `run_ft.ps1`: the PC Astra job, run through pcqueue in the side lane, which pushes a note when done.
- Briefs in `tools/codex_assets/astra/presets/`, with the concepts copied in: FT_Shell first (it makes the material
  library), then FT_Base, FT_Props_Living/Care/Work/Social, FT_Sounds (any time), and FT_Assembly last.
- **Blueprints use format 2 (levels), which arrives with the star port PR #646.** Merge that before the first blueprint.
- Code tasks (in the doc and BACKLOG.md):
  - plinth and zones from blueprints;
  - corrugated roof style;
  - shelf storage that shows contents;
  - bunks;
  - stacked hydroponics;
  - ceiling fittings over furniture;
  - rebuild plans for destroyed parts;
  - floor surfaces;
  - moving kit parts.
