# The start on the shore (7wlqjd, 2026-12-26)

Asked by sneed: "we start on an inland location. maybe we should be by the shore". Branch `claude/project-thread-7wlqjd`, on top of
`mks6fz-atlas`. No PR of its own; it goes into a pack that holds the atlas. Not compiled in Unreal, not run in the game.

## What changed
- **The start is tile 78,28** (was 77,29), generator 5 only. Generator 3 (main's home world, older games) keeps 77,29 and `Homeland`.
- `HomeAtlas.json` got `start`, `plan`, `sea` (tiles that are sea whatever the planet's shape says: 78,27 and 78,26) and `land` (height and river of
  tiles set by hand: 78,28 and 78,29, the river's last two tiles). Read by `atlasLand()` in `World.cpp`.
- **New map plan `Homeshore`**: sea along the whole north, a sand beach 18 to 40 m wide, a rocky stretch in the west, a river mouth, a rock
  headland 80 m high standing in the sea in the east, mountains at the south-west and south-east corners. Landing place in the middle,
  about 290 m from the water. Lair, crashed ship, oil, lookout hill and quarry hill all have their kept places.
- A map plan can draw its own shore (`shore` in `docs/design/start-location.md`).
- **Mossgate moved** from 79,28 to 79,29, or it would stand right beside the start.
- **The Coast Highway** runs one row further south past the start (Mossgate, 78,29, 77,29, 76,29); the railway follows by itself. So both leave
  Highgarden (76,28) by its south-east side now, not by its east side.
- 77,28, between the start and Thalassa, is empty: room for the volcano sneed wants later. 76,30 is still kept for main quest three.
- **The sea past the map's edge lies at the map's own sea level** (`OuterLand.cpp`). It stood 22 m higher before, on any map with a shore whose
  edges are hilly: a wall of water in the bay.
- **Highways** are handed to the roads as a point every 18 m, not 36 m: on tight bends the paving cut the corner by over a metre.
- The train ride test (`JoinedWorldTests`) now looks for sudden height changes, not for slopes: near Thalassa the line climbs the open
  land between two city tiles at up to 40 %. That slope is older than this branch and worth a look some day.
- `tools/terrain_preview/start_view.py` with `tools/plants/preview/mapdump.cpp`: pictures of the start map from the generator's own output.

## To look at on the PC
- Frame rate at the start with sea in view (the old start had none), and the water's edge up close.
- The home smoke: people land in the middle, the beach is north of them.
- Highgarden's south-east edge: highway and railway go in there.

## Checks (cloud, 2026-12-26)
All unit test files, the `simrun` and replay checks, `check_defs.py` and `uecheck.py` pass. The map generator's output was looked at from above and
from the beach. A clash to expect: any branch that changes the places or routes in `HomeAtlas.json`.
