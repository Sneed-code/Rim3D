# Wild fire: live fire, smoke and burnt ground as a kit (2026-12-27)

sneed asked for fire at the level of GTA 6 (a night picture of reeds burning beside a road), built so that other projects can use it.

- **New plugin `game/Plugins/WildFire`**, nothing of the game in it: `README.md` there says how another project uses it. Compute shaders work out
  one fire near the eye (goes round walls and people), four stock fires every other flame is taken from, one box of smoke, and a map of where the
  front is; one material draws all of it, the burnt ground too.
- **Game side**: `GameFireSubsystem` (new) hands it burning cells, fuel pools, torches, campfires, oil flames, burnt ground, walls, people,
  animals, wind and daylight. Fed by `UFireSubsystem` and `ULiveFireSubsystem::AddGroundFire`. Burning trees and bodies, bursts and fireballs
  stay Niagara. `Fire.Wild 0` brings back the old way. The fire lights flicker without a beat now.
- Design: `docs/design/wild-fire.md`. Art step `wild-fire-art` (commandlet in the plugin; `tools/update.py` finds a plugin's commandlets now).
  `tools/uecheck.py` reads the plugin too. No sim change.
- **Never compiled or seen in Unreal.** Checked in the cloud: the shaders compile (slang, the same text as in the game), the pictures come from
  that very text run on the processor (`tools/wildfire/preview.cpp`), uecheck and simcheck pass. Frame rate not measured.

**First look on the PC**: compile the pack; run the art step; smoke `fire` (its new "wild fire" lines and numbers are only written down, they can't
fail it yet). Then look at `fire_burning`, `fire_big`, `fire_day_grass` and `fire_incendiary_burning`: flames where the fire is, not shifted
or mirrored; black ground under them; brightness by day; and the frame time of `fire_big_edge` against `Fire.Wild 0`. If it is too slow:
`WildFire.Steps 80` first, then `WildFire.Near 0`.

Smokes to add by hand: `none` (`fire` starts by itself).

Not done: shimmering hot air; fires on two storeys above each other share one map; smoke isn't held in by a roof (its cells are 2.6 m).
