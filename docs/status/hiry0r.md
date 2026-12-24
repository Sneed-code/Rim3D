# hiry0r: robotics facility (2026-12-22)

Built in the cloud, no PR until the line is clear. Design and how to rebuild: `docs/design/robotics-facility.md`.

- Done: 86 pieces modelled, textured, animated, converted by codex_prep without errors; defs, blueprint, collision, sounds;
  the "tilt" door motion in BuildingSubsystem (uecheck clean, never compiled by Unreal).
- Contains the robots branch (tzogm3); merge with or after it.
- Before the PR: copy the GLBs and `RF_Textures` to sneed's `Rim3D_Codex` (packed in the project files, `hiry0r/kit/`,
  `cat kit.tar.* | tar x`), and add a smoke that stamps the blueprint and opens a bay door. Smokes: buildings starport load.
- sneed evaluates it (Claude against Astra); see the thread for the pictures.
- Measured: 83 minutes from the first step to the last render, 86 pieces, all on a 4-core cloud machine without a GPU. Astra's star
  port kit (51 pieces): 208 minutes and 160,462 tokens, plus 5 minutes and 31,850 tokens for its sounds. The tokens of this
  run are not measured: the cloud session shows no counter.

## Build stages and builder spots (2026-12-22)

Rules for every building: `docs/design/build-stages.md`. Written and tested in the cloud, picture made, **never compiled in Unreal**.
- Branch contains main of 2026-12-22 evening, pihk7g (big bases) and tzogm3 (robots): land after or with them.
- Before its PC test: copy `hiry0r/kit/buildsite.tar` (project files; tar x) to `Rim3D_Codex`, beside the robotics kit. Art steps: codex-models, codex-art,
  then `build-look` (new, after wet-look: it recompiles the materials buildings use, once).
- Smokes: buildings walls holes load bigbase starport. Look at: a wood wall, a steel wall, a roof and a machine while they are built,
  and one taken apart; if a model turns invisible or grey while being built, its `_Build` material twin is at fault (`BuildSites.Enable 0`
  turns off only the pieces round it).
