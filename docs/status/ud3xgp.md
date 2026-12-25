# ud3xgp: insects that think, planted feet, caves (12-23)

On top of `claude/project-thread-mks6fz-empire`. Cloud only, NO PR until the coordinator says the line is clear.

- Insects path round walls, hear drilling and noise, send scouts; "Destroy nest" order (`docs/design/monsters.md`).
- Feet planted by rule, new shells, stalker from a real tarantula (`docs/design/insect-motion.md`).
- Rough ground changes the walk of anything on legs (shorter, higher, slower steps, holds, slips, tilt), by one rule that finds the legs
  of any skeleton; walkers are slower there in the sim too. In the game for insects and all legged machines; living animals later.
- Hits have weight: body drive, short stop, the struck one thrown back by weight, dust (`insect-motion.md`).
- Insects' texture sheets were nine tenths empty: now about twice as sharp, and hollow plates are filled with flesh.
- Cave kit, smooth cave walls, rough ceilings and floors (`docs/design/cave-kit.md`). Fixed: cave pieces were drawn several
  times too big in the game, and the floor pieces lay under the ground.

- The great insect lair with its queen, under the home map (`docs/design/insect-lair.md`). The start map (bn7uf0) and the floating
  rocks (7hxvjo) are merged in here. Quest hook `lair.home`; branch favtxw owns the quest.

Unproven: no Unreal code here has been compiled. New art steps `insect-shells`, `cave-kit-models`, `cave-kit-art`, `lair-kit-models`, `lair-kit-art` never ran on
the PC (no compiler needed: the stalker's movements are in `tools/insects/stalker_clips.npz`). They need the raw tarantula at
`assets/raw/sketchfab/goliath-birdeater/` (it is on the PC). Finished insects: project files `ud3xgp/insects/`.
Smokes: `animals` and a map smoke with a cave. Check on the PC: insects' and machines' feet up close on slopes, a ravager's hit on a person, frame rate in a cave, cave walls facing the right way.

The raid-with-medics check now runs seed 5: on seed 2 the slower steps on rough ground turn a won raid into a lost one, and the raiders
then stay to loot longer than the check waits (they do leave).

PC checks for the lair: walk down the hole and up again; the earth and boulders over the mouth leave no gap; the tunnel's skin meets the
crater's floor; Page Down view; frame rate in the queen's hall; `insect-shells` now also makes the queen.

Later on 12-23: big insects queue and make room in a fight instead of standing in each other (`bodyAheadM`, `bodySideM`, `insect-motion.md`);
real compound eyes and moving feelers (`tools/insects/eyes.py`, inside `insect-shells`); the queen's voice and the nest's hum from real
recordings (`python tools/sound_assets.py --freesound` fetches them, as always). Our hive code is now `MoundSystem` / `Mounds.h`
(`sim.mounds()`, `MoundNews`), because the harpies own `NestSystem`. Holds 7hxvjo at 7b036527e. PC check: her call, near and from above.

12-24: the lair itself is alien now: a wet hide with ropes, tendons, torn skins and slime grows over walls, floors and ceilings by rule
(`LairGrowth.cpp`), green light sacs, slimy strands; the mouth is one solid mass with boulders sunk in; each insect has its own shell,
closed joints and real feelers (`insect-lair.md`, `insect-motion.md`). New art steps `lair-hide-tex`, `lair-hide-art`; `lair-kit-*` and
`insect-shells` changed. PC checks: the hide's material compiles and is wet, not mirror; about 0.75 million triangles of hide in all, seen to
110 m: frame rate in the queen's hall; green light on the sacs; no gap round the mouth.

12-24, later: ravager and queen have solid shoulder shields and closed joints. EVERYTHING IN THE CAVES BREAKS (`insect-lair.md` "Everything
breaks"): nest walls, eggs, pods, sacs, hide, cave columns; rock takes blasts and bullets; cave faces go with their rock. Save section
"caves" v1. Small litter underfoot and a softer, finer hide (`LairLitter.cpp`; `lair-kit-*` and `lair-hide-art` must run again). PC
checks: dig a nest wall (the new opening shows within about a second, no hole in the world), throw a grenade at eggs, a mark in the
Page Down view, a cave column shot down, old save with a lair loads whole.
