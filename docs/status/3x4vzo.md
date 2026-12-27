# The volcano (branch claude/project-thread-3x4vzo, on mks6fz-people)

sneed 2026-12-26: a big volcano with flowing lava between the start and Thalassa that can erupt. Design: [volcano.md](../design/volcano.md).
No PR of its own: it goes into the last pack. **Never compiled in Unreal.**

## State
Sim, drawing, sounds, developer sliders, tests and the smoke `volcano` are written. 2026-12-27: the mountain has far more detail and is
obsidian (volcano.md "Obsidian"). Checked in the cloud: all tests of the volcano, uecheck, simcheck, shaders, check_defs. All 377 test files pass (12-27).

## Before its PC test
- Art steps, once: `terrain-materials` (the ground learned the volcano's rock: all ground is drawn with that material, so look at ordinary
  grass, sand and rock as well), then `lava-art` (also 20 rock models). No file to copy: everything is in Git.
- Smoke: `volcano` (new; it comes by itself through `smoke_map.json`). Its sim half ran in the cloud (seed 42): 183 obsidian and 36 boulders stand on it; 972 cells of lava 20 seconds after
  the start, 3,215 after 50, 251 round the crack, the crack's ground 0.52 m higher at the end; slowest step 2.8 ms.
- Smokes to add by hand: `volcano devevents load joinedwalk`
- Look at `volcano_obsidian`: black glass that mirrors, sharp blades, no fine shimmer on it, loose stones lying on the ground and not in the air.
- Look at the pictures of `volcano_erupts`, `volcano_flows` and `volcano_crack`: is the lava bright without burning out the picture (night and
  day), does the smoke stand on the crater, does the lava's edge lie on the ground.
- Another thread, "Make fire look like GTA 6", changes fire, smoke and embers. This branch has no fire of its own: what lava sets
  alight is ordinary fire.

## Clashes to expect
`Sim.cpp` (one block after `fearFire`, `stepVolcano`), `Commands.h` (the command list), `Save.cpp`, `OtherMaps.cpp`, `JoinedGround`, `OuterLand`, `Fire` (the
layer's `kMolten` bit), `SimCyclones.cpp` (`setGale` also asks the lava), `ColonyHudDevEvents.cpp`, `SpellArtCommandlet.cpp`, `art_steps.json`,
`smoke_map.json`, `Cues.json`,
`TerrainMaterialsCommandlet.cpp` and `TerrainSubsystem.cpp` (UV3), `HorizonSubsystem.cpp`, `Mineables`, `Rocks.json`, `Items.json`.
