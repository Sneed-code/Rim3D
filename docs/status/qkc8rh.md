# Lab and grave art: real models for the last borrowed shapes (2026-12-22)

Finished in the cloud. NO PR until the line is clear. sneed: "do all 4" (leftover art). Contains `bv1513` and `nndwmp`: merge after
them, and best with or after `80c2db` (see-through glass): **until that is in, the vat's glass and the serums' glass are drawn solid and
the growing body can't be seen.** How it all works: [lab-grave-art.md](../design/lab-grave-art.md).

- 36 models: bodies growing in the vat in four stages (three sizes), the three finished bodies on cradles, three serums, brood ichor,
  mass grave (open, filled), pyre (whole, burning), four wrapped bodies (clean, burnt). Found on the way and done too: the three
  subcores (were grey blocks), binder link and resonant seed (borrowed relics).
- Sim: `InsideView` says which model lies where; unit tests. Unreal: `UInsideViewSubsystem` draws it. `BuildingSubsystem` is not touched.
- GunArt: `"lods"` (far versions for models with glass). Solids measured for the mass grave and the pyre.
- `tools/worker_mechs/paint.py` learned soft blends, wood grain and visible relief; the worker mechs' own files are not remade.

- Cloud checks 12-22: full build, all 2,185 unit tests, the other 41 test programs, 293 tool tests, `check_defs.py`, `uecheck.py`.

**Before the PR's slot:** copy project files `qkc8rh/models/<Name>/` to `Rim3D_Codex\<Name>\` on the PC (60 folders, nothing there is replaced), not while another PR tests.

## Only the PC can prove

**Never compiled or run in Unreal.** The compile; import of 36 models; the growing body sitting inside the glass (its place was measured
from the vat's file); how the earth, embers and glass look in the game's light; flames at the right height on the pyre; far versions of the
serums; frame rate beside a full mass grave (12 bodies of 45,000 triangles, Nanite). Smokes: `load`, `binders`.

## Warning stripes (12-23)

- 24 lab buildings repainted without stripes and safety yellow (`docs/design/lab-grave-art.md`, "No safety colours").
- Project files `qkc8rh/models/` now holds **60** folders: 36 new models and 24 with only a `<Name>_NoStripes.glb`, which goes beside the
  original in `Rim3D_Codex\<Name>\`. Nothing is replaced. Not on the PC yet; until then the import uses the old, striped files.
- `codex_prep.py` and `codex_art.json` changed, so the codex-models step runs again. The import of four of them was run in the cloud.
