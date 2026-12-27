# Wild fire: live fire, smoke and burnt ground as a kit (2026-12-27)

sneed asked for fire at the level of GTA 6 (a night picture of reeds burning beside a road), built so that other projects can use it.

- **New plugin `game/Plugins/WildFire`**, nothing of the game in it: `README.md` there says how another project uses it. Compute shaders work out
  one fire near the eye (goes round walls and people), four stock fires every other flame is taken from, one box of smoke, and a map of where the
  front is; one material draws all of it, the burnt ground too.
- **Game side**: `GameFireSubsystem` (new) hands it burning cells, fuel pools, torches, campfires, oil flames, burnt ground, walls, people,
  animals, wind and daylight. Fed by `UFireSubsystem` and `ULiveFireSubsystem::AddGroundFire`. Burning trees,
  walls, people and animals are the kit's too, and explosions use the fireball spell's live gas. `Fire.Wild 0` brings back all of the old way. The fire lights flicker without a beat now.
- Design: `docs/design/wild-fire.md`. Art step `wild-fire-art` (commandlet in the plugin; `tools/update.py` finds a plugin's commandlets now).
  `tools/uecheck.py` reads the plugin too. No sim change.
- **Never compiled or seen in Unreal.** Checked in the cloud: the shaders compile (slang, the same text as in the game), the pictures come from
  that very text run on the processor (`tools/wildfire/preview.cpp`), uecheck and simcheck pass. Frame rate not measured.

**First look on the PC**: compile the pack; run the art step; smoke `fire` (its new "wild fire" lines and numbers are only written down, they can't
fail it yet). Then look at `fire_burning`, `fire_big`, `fire_day_grass`, `fire_pawn`, `fire_tree`, `fire_incendiary` and `fire_incendiary_burning`: flames where the fire is, not shifted
or mirrored; black ground under them; brightness by day; and the frame time of `fire_big_edge` against `Fire.Wild 0`. If it is too slow:
`WildFire.Steps 80` first, then `WildFire.Near 0`.

**What it costs** (asked by sneed: it may not lag). Nothing is measured on a graphics card yet. Counted: the near fire 2.4 M cells, up to two steps
a frame; the stock 0.9 M, 30 steps a second; the smoke 0.4 M, 10 a second; then one march of up to 160 steps a pixel over the fire's part of the
screen. Against the first version of this kit, on the processor: burning bodies and walls made a step of the near fire about 10 % dearer, and
flames that end by themselves instead of along a line made the drawing about 40 % dearer. On the PC write here the frame time of
`fire_big_edge`, `fire_tree` and `fire_pawn` with `Fire.Wild 1` and `0`, and with `WildFire.Steps 80` if the first is over 4 ms dearer.

**Flame tips** (sneed saw a line where they were cut off, 2026-12-27): three caps at fixed heights were the cause, the near box's lid, the stock's
box and the height the eye looks to. `WfEnd` in `WildFireLook.ush` now lets each tongue thin out at a height of its own, everywhere. Close by
no flame gets over 5.4 m (the near box): a bigger fire looks lower there than from afar. If that shows, `WildFirePlan::Near` with 80 cells up
gives 6.8 m for a quarter more work.

Smokes to add by hand: `none` (`fire` starts by itself).

Not done: with more than five explosions at once the rest are the old ones; a crown is a rough capsule, not the tree's real leaves; shimmering hot air; fires on two storeys above each other share one map; smoke isn't held in by a roof (its cells are 2.6 m).
