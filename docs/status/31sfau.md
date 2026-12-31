# 31sfau: smooth natural ground everywhere (12-24)

On top of `claude/project-thread-mks6fz-sky`. Cloud only, NO PR until the coordinator says the line is clear. Never compiled in Unreal.

- One rule for the ground's shape between the metre corners: open land is a curve, built, dug and floored ground stays flat and sharp,
  tall cliffs keep their foot and lip (`docs/design/smooth-ground.md`, `GroundCurve.h`).
- Everything asks the same rule: feet, plants, stones, items, snow, ash, roads, water edges, oil, shots, cliff skin.
- The game draws it in 25 cm steps near the camera, 50 cm further out, 1 m beyond; option "Smooth ground" (`Gfx.SmoothGround`).
- What the PC has to measure and look at: the last section of `smooth-ground.md`. Smokes: world sky fire water roads levels horizon.

Code that works out a ground height from the corners by itself will now be off by some centimetres on bumps: use `Map::heightAt`, or
`Map::landHeight` for the land under a bridge. Merging branches should be checked for this (`groundHeight(` used for placing things).
