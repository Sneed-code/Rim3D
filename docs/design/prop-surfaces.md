# Surfaces of furniture and machines

Why: sneed (2026-12-22) wants no plain steel, glass or floors in the game. Every model of `assets/codex_art.json` and
`assets/power_art.json` that is a building gets its surface from here, on top of its own painted textures.

- **Shared wear.** `tools/prop_detail.py` packs CC0 ambientCG scans into two 1024 sheets: scratches, finger marks, grime and
  chips (`T_PropWear`), dents, drips and rust grain (`T_PropGrain`). The materials lay them over every model by world
  position, so two racks side by side are never the same, and one pair of textures serves them all. Dust lies on tops,
  grime gathers low down, paint chips to metal and rust. `WearAmount` (scratches, dents, chips)
  and `DirtAmount` (dust, grime, drips, rust) turn them up or down apart (near zero by default, `condition.md`); which models are clean or old: `micro-surfaces.md`.
- **Five masters**, made by the GunArt commandlet (`game/Source/Rim3DEditor/PropMaterials.h`): `M_PropPBR` (solid),
  `M_PropPBR_Cutout` (mesh doors), `M_PropGlass` (smears, drips and scratches that catch the light), `M_PropFluid` (cloudy,
  denser in the middle, bubbles, a slight glow), `M_PropDecal` (flat marks). Guns keep `M_GunPBR`.
- **How a model says it is glass.** `tools/codex_prep.py` reads the GLB's alpha mode and writes `T_<slot>_Look.txt`:
  blend is glass, blend with "fluid" in the name is liquid, `SX_Stains` is a flat mark, mask is cutout. A building's entry
  needs `"seeThrough": true` or be a single model; the big kits' shared glass is left as it was.
- **Keep the name `M_PropPBR`.** The base wear shader (branch bff9x8) leaves its own new-build detail off materials called
  that, or the two would be laid over each other.
- **The preview pictures use the same sums** (`tools/procgen/sites/game_models.py`, node by node). Change both together.

Found on the way: glass, mesh doors and vat liquid were drawn solid in the game, because the import dropped the
transparency; and the growth vat lay on its back, because the importer guessed which way was up. `"turn": "none"` in its
entry fixes the second, and its solid shape in `data/defs/Solids` was turned to match.
