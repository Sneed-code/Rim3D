# hiry0r: robotics facility (2026-12-22)

Built in the cloud, no PR until the line is clear. Design and how to rebuild: `docs/design/robotics-facility.md`.

- Done: 86 pieces modelled, textured, animated, converted by codex_prep without errors; defs, blueprint, collision, sounds;
  the "tilt" door motion in BuildingSubsystem (uecheck clean, never compiled by Unreal).
- Contains the robots branch (tzogm3) at afb1a6f; merge with or after it. check_defs' only complaints are that branch's nine
  sound cues that nothing uses yet.
- Before the PR: copy the GLBs and `RF_Textures` to sneed's `Rim3D_Codex` (packed in the project files, `hiry0r/kit/`,
  `cat kit.tar.* | tar x`), and add a smoke that stamps the blueprint and opens a bay door. Smokes: buildings starport load.
- sneed evaluates it (Claude against Astra); see the thread for the pictures.
- Measured: 83 minutes from the first step to the last render, 86 pieces, all on a 4-core cloud machine without a GPU. Astra's star
  port kit (51 pieces): 208 minutes and 160,462 tokens, plus 5 minutes and 31,850 tokens for its sounds. The tokens of this
  run are not measured: the cloud session shows no counter.
- GitHub test run by hand: only ResearchTests' project count (86, now 89) and the unused robot cues fail; both are the robots branch's.
