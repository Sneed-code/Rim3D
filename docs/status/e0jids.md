# Hitstop, late jump, light ripples in water (2026-12-31)

sneed: "do it ... caustics should be its own setting ... it applies to npcs too ... its option in settings to turn off hit stops". Branch `claude/project-thread-e0jids` on
`mks6fz-small`, no PR of its own: goes with the pack of the new abilities.

- **Hitstop** ([hitstop.md](../design/hitstop.md)): both fighters stand still for a heavy melee blow, .06 s for a two-handed sword, about .1 s for a great hammer, none for
  knives and one-handed light attacks. Everybody within 25 m of the player's own person. The sim holds their clocks, so parries stay fair. Settings, Controls: switch, strength.
- **Late jump** ([parkour.md](../design/parkour.md), last part): .1 s after running off an edge the jump key still jumps; a running jump that crosses an edge now
  carries on instead of dropping. Settings, Controls: switch.
- **Caustics** ([water.md](../design/water.md)): the net of light on the bed of pools and shallow water. Settings, Graphics: switch, strength; no preset touches it.

**On the PC**: art step `water-art` runs again (new texture `T_Caustics`, M_Water changed). No new raw files. Smokes: `melee`, `jump`, `pool`, `water`, `flood`; the new
checks only record (`docs/setup/record-only-checks.md`). Never compiled in Unreal: uecheck and simcheck pass.

**Joining with other branches**
- Flurry (y1j3te): in `MartialHands.cpp` give `blow.stop` (seconds, about .06) only to the LAST blow (the high kick), leave the others 0; add "stop" to its move numbers.
- Save sections here: "commands" 18, "parkour" 3, new "hitstop" 1. Whoever else raised one: take the higher plus one and keep both reads.
- `Things::still(e)` is now "out of time OR struck still"; code that means only the time stop asks `outOfTime(e)`.
- Water of ofs4t2: M_Water's vertex green now means "open sky" (white was already there, so other meshes are right as they are).

**Checked in the cloud** (12-31): the whole Linux test set (233 groups), check_defs, uecheck, simcheck. No Windows build, no online run, never in Unreal. Three older tests measure steps
of a swing and now switch hitstop off first (LockOnTests, SoulsTests, TwoHandStringTests). Film: project files `e0jids/hitstop_and_pool_light.mp4`.
