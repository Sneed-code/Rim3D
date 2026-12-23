# ud3xgp: insects that think, planted feet, caves (12-23)

On top of `claude/project-thread-mks6fz-empire`. Cloud only, NO PR until the coordinator says the line is clear.

- Insects path round walls, hear drilling and noise, send scouts; "Destroy nest" order (`docs/design/monsters.md`).
- Feet planted by rule, new shells, stalker from a real tarantula (`docs/design/insect-motion.md`).
- Cave kit, smooth cave walls, rough ceilings and floors (`docs/design/cave-kit.md`). Fixed: cave pieces were drawn several
  times too big in the game.

Unproven: no Unreal code here has been compiled. New art steps `insect-shells`, `cave-kit-models`, `cave-kit-art` never ran on
the PC; `insect-shells` needs a C++ compiler only for `stalker.py`, so copy the finished GLBs from project files
`ud3xgp/insects/` to `assets/raw/insects/` first. Raw tarantula: `assets/raw/sketchfab/goliath-birdeater/`.
Check on the PC: insects' feet up close, frame rate in a cave, cave walls facing the right way.
