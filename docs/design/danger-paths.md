# Danger-aware paths

Code: `ColonySim/DangerMap.h`, `Private/DangerMap.cpp`, `Private/FighterDanger.cpp`, the danger cost in
`Private/Pathfinder.cpp`. Tests: `Tests/DangerPathTests.cpp`.

Open since 2026-12-03 (the 30 v 30 battle): a fighter walked to its spot by the shortest path, even straight across
open ground under enemy fire. sneed (2026-12-21) wants hundreds of pawns in RTS battles, so this must stay cheap at
that size: **one shared map per side, never a check per pawn.**

## What it does

A gunman's walk to its spot (`FighterSystem::walkToSpot` and its repaths) asks the pathfinder to go round its side's
danger. When a covered way is near (behind a wall line, through a building, along a hedge of sandbags) it takes it,
even if it is longer; where every way is open it takes the one with the fewest open metres. A melee charge still runs
straight in (RimWorld's melee does too), and paths of pawns that aren't fighting are unchanged.

## The danger map (one per side)

Every `kDangerRebuildSteps` (60 game seconds = 2 real seconds at 1x), after the fighters' step, `rebuildDanger`:

1. Gathers what each side knows: the `known` lists of all its fighters, keeping the latest sighting of each enemy. It
   is what the side knows, not where enemies really are, so a raider unseen behind a hill adds nothing.
2. Keeps the enemies that can shoot: not dead or downed, with a gun (`weaponRange`), or a turret (`turretRange`).
3. Groups them by `kDangerBlock` (4 m) block: guns in one block share one sight check, from the first of them.
4. For each group, every 4 m block whose middle is within range and in sight (`Cover::lineOfSight`, standing eyes at
   both ends, so walls, rocks, hills and smoke all count) gets `kDangerPerSource` (45) for each gun, stopping at 255.

The numbers are RimWorld's avoid grid (what a smart raid uses to keep out of turret fire): 45 per turret on every cell
it sees, and a path pays 8 ticks for each point over the 13 ticks of a 1 m step, so one gun's ground costs about
28 m extra a metre. `Pathfinder::kDefaultDangerCost` is 8/13; tune with `dangerPathCost` in `data/tuning.json`
(default 1; 0 turns it off). The 4 m block, the 60-step rebuild and using standing eyes are ours.

Level 0 only; upper floors have no danger yet.

## The path cost

`Pathfinder::request(start, goal, avoid)` takes the side whose danger the path goes round (0 for none). In the cell
pass every cell entered costs `dangerCost x danger` extra metres. The region route doesn't see danger, so the covered
way must lie inside the corridor (the route's regions and the ring next to them): local detours of a few tens of
metres, which is what a fight needs. A half-done search that pays for danger starts again when the maps change,
as one does when the regions change.

## Cost (cloud, Release)

- Rebuild: 200 guns over a 120 x 40 m front on a 256 m map with scattered walls, **1.3 ms** for one side, about 6,100
  sight checks; every 60 steps that is about 0.02 ms a step. The 30 v 30 and 200 v 200 fight cost is in the per-pawn
  plans, not here.
- Paths: a path of about 100 m into ground the enemy covers expands about 3,800 cells against 230 without danger (it
  searches its whole corridor). That is about 1.3 ms of the shared path budget, spread over two steps by the queue.
  The walks to a spot in a firefight are short (the spot is within 10 m), so most cost far less.

- A whole fight, before and after (cloud, the 30 colonists against 40 raiders field of `FighterTests.cpp`, 900 steps,
  scratch run): 1.59 against 1.61 ms a step, no path waits over one step. Walking pawn-steps under fire went from
  57% to 56%: on that field almost all the ground near the enemy is in sight (sandbags don't hide a walking pawn) and
  fighters already hop from cover to cover, so the gain shows on longer walks past walls, buildings and hills.

## Saves and hash

Section `danger` (1): the change count and each side's non-zero blocks. Section `paths` 3 adds each request's
`avoid`. Both are in `Sim::stateHash`. A loaded game redoes a half-done search on the saved maps, so a fight goes on
exactly as it would have.

## Not done yet

- The region route ignores danger, so a long way round (another street, the far side of a hill 100 m off) isn't found.
- Spots: a fighter still picks its spot by its own cover score; the map could also steer spot choice and fallback
  lines ("where is the safe side of the base"), which `ThreatMap` was kept for.
- A fighter in Seize, Shelter or Flee mode forgets the enemies it knew (`planGoal`), so a side whose every fighter is
  in those modes has no map and walks the shortest way; while any of its fighters still fights, the map stays.
- Raids' approach walks and squad move orders (the RTS layer) can pass `avoidFor` when they request paths.
- Grenades, artillery and fire as danger; danger from enemies heard but not seen.
