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

## Build stages (in progress, paused 2026-12-22 4:50pm QLD)

Rules for every building: `ColonySim/BuildStages.h` (stages, site pieces), builder spots in `Construction`/`JobSystem`, drawing in `BuildSiteSubsystem`, `BuildingSubsystem` and the BuildLook commandlet (art step build-look), kit in `tools/buildsite/` (GLBs: project files hiry0r/kit/buildsite.tar, to go in Rim3D_Codex). Never compiled in Unreal. Contains pihk7g and tzogm3.

Next: fix the 3 failed checks in the selected tests (BuildStages, Construction, WallKit, HandsOn, WorkTools, StarPort), then render the stages picture (layout from `tools/buildsite/stages_dump.cpp`), write docs/design/build-stages.md, run the GitHub tests.

```
/home/user/rim3d/game/Plugins/ColonySim/Tests/BuildStagesTests.cpp:264: ERROR: CHECK( atWall == 1 ) is NOT correct!
  values: CHECK( 0 == 1 )

/home/user/rim3d/game/Plugins/ColonySim/Tests/BuildStagesTests.cpp:274: ERROR: CHECK( (bench != kNoEntity) ) is NOT correct!
  values: CHECK( false )

0.060048 s: Builder spots: one builder at a wall, more at a big machine, each at its own place, and they walk round it
===============================================================================
/home/user/rim3d/game/Plugins/ColonySim/Tests/BuildStagesTests.cpp:305:
TEST CASE:  Builder spots: the last piece of a wall is built from outside the space it closes

0.068832 s: Builder spots: the last piece of a wall is built from outside the space it closes
--
/home/user/rim3d/game/Plugins/ColonySim/Tests/BuildStagesTests.cpp:336: ERROR: CHECK( (stagesFrame(sim, "RoboticsFacility", "", CellPos{26, 26, 0}) != kNoEntity) ) is NOT correct!
  values: CHECK( false )

0.060530 s: Builder spots: a save with several builders at one frame loads back the same
===============================================================================
/home/user/rim3d/game/Plugins/ColonySim/Tests/BuildStagesTests.cpp:349:
TEST CASE:  Build stages: the snapshot tells how far a building is taken down

0.093857 s: Build stages: the snapshot tells how far a building is taken down

```
