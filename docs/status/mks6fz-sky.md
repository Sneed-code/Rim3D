# mks6fz-sky: the bodies and progress groups together, with floating mountains and gliders (2026-12-24)

Branch `claude/project-thread-mks6fz-sky`. Holds `mks6fz-bodies` (body builds, no clipping, cloth, kin, moving eyes, flying harpies),
`mks6fz-progress` (levels, quests, start map, railway, reloading, wires, oil), floating rocks 7hxvjo `7b036527e` and gliders
rzdgv5 `7ba20750e` (with the patched glider, which needs the glider_pack.zip of 12-24; the factions from progress jump out of aircraft too), insects, caves and the great insect lair ud3xgp `0497669c8` (everything in the caves breaks). No PR until the coordinator says so. **Never compiled in Unreal.**

Settled while joining:

- **Rocks on the start map**: always there (`Homeland.json` `skyRocks`), the biggest over the south lake (`skyRockAt`), none over the landing,
  the lair, the ship or the oil field (`SkyRockPlan`). The map's seed is the tile's, so they are the same in every new game.
- Save section `aircraft` is version 5: 4 the fuel (oil), 5 the craft taken to work (floating rocks).
- Game menu page 4 is "Spawn an event", page 5 the gliders.
- Shots at somebody on a rock, a mount or a power pole all use `CombatSystem::liftOf` over `Map::footLevel`.
- Art steps: `solid-shapes` also waits for `cave-kit-art`; the cave and lair pieces are left out of `codex-models`' kept folders.
- `GliderCommand` is last in the `Command` list.

On the PC: the packs of both groups, then `x9nzvn/harpy_pack.zip`, `t39zkd/kin_pack.zip`, `rzdgv5/glider_pack.zip`, `gcu6pv/oil-models`,
`5avmlk/powerlines-pack`, `7wu4mf/railway-pack` (each branch's own status note says where). 

- **Smokes to add by hand:** `skyrocks gliders animals load`
  (`skyrocks` and `gliders` are new here and never ran on the PC; `flight` came with bodies, `wires oil quests` with progress. The lair has its
  own smoke, `insectlair`, only from the pack "more" on; until then look at `ud3xgp.md`'s list by eye.)

Insects and lair: finished models in project files `ud3xgp/insects/`; art steps `insect-shells`, `cave-kit-models`, `cave-kit-art`, `lair-kit-models`,
`lair-kit-art`, `lair-hide-tex`, `lair-hide-art` have never run on the PC; `python tools/sound_assets.py --freesound` once. What to look at: `ud3xgp.md`.

## The gate before its PC slot, 12-25 (`tools/pack_gate.py`, against `mks6fz-progress` and `mks6fz-bodies`; lessons: project memory pr-lessons.md)

- Test older than the rule: the insects' new bodies (`tracker`, `bodyAheadM`, `reach`) are named by `aircraft` and `animals`; both only let them stand or be shot at and
  look at whether they are drawn, no number of theirs is tested.
- The other smokes' sim halves (`gliders`, `lair`) ran in the cloud with `mks6fz-more`, which holds this pack. The scripts find nothing else new here.

## Its trial on the PC, 2026-12-30

Compiled, all 32 art steps, 12 smokes passed: gliders mechs aircraft workshop holes levels animals fire colonyview railway hud skyrocks. skyrocks failed first: its new phase put up a hut
while the sim stood paused and never let it step (fixed in the test, d3f949447).

**Seen in the pictures, no smoke fails on it, to be mended later:** the gliders `canopy` and `parachute_round` are drawn as the stiff orange wing (or the picture was taken too early);
people landing under trees at that hour are nearly black; the mist round the floating rocks is big flat white blobs. The new cave and lair pieces were in no picture.
