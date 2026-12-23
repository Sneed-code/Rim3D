# ud3xgp: insects that think, planted feet, caves (12-23)

On top of `claude/project-thread-mks6fz-empire`. Cloud only, NO PR until the coordinator says the line is clear.

- Insects path round walls, hear drilling and noise, send scouts; "Destroy nest" order (`docs/design/monsters.md`).
- Feet planted by rule, new shells, stalker from a real tarantula (`docs/design/insect-motion.md`).
- Cave kit, smooth cave walls, rough ceilings and floors (`docs/design/cave-kit.md`). Fixed: cave pieces were drawn several
  times too big in the game, and the floor pieces lay under the ground.

Unproven: no Unreal code here has been compiled. New art steps `insect-shells`, `cave-kit-models`, `cave-kit-art` never ran on
the PC (no compiler needed: the stalker's movements are in `tools/insects/stalker_clips.npz`). They need the raw tarantula at
`assets/raw/sketchfab/goliath-birdeater/` (it is on the PC). Finished insects: project files `ud3xgp/insects/`.
Check on the PC: insects' feet up close, frame rate in a cave, cave walls facing the right way.
