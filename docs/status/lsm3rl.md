# God mode: crops full grown at once (branch lsm3rl, 2026-12-25)

- With god mode on, every growing zone cell (planters included) holds its chosen crop fully grown, sown or not. A new crop
  replaces the old, a harvested cell fills again, wild plants and trees in the zone go. Season, temperature, light, power
  and poor soil don't matter, and frost takes nothing. Off: grown plants stay and ordinary rules are back.
- At most 1,000 cells a step (30,000 a real second at 1x). Painting a huge zone no longer compares every cell with every other.
- Growers keep harvesting while it is on, because the field is always ripe.
- `Private/GodMode.cpp` (`godModeCrops`), tests in `GodModeTests.cpp`. Sim only, not seen in Unreal yet.
