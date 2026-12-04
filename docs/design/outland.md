# Out past the edge

sneed (2026-12-04): the 500 m map is the home tile, where building and events happen, but the land round it should be
there and walkable: walk, run or ride out yourself, order colonists out, and later fly a shuttle or drive over the
planet (step 3, below). The far land is drawn by the horizon (`UHorizonSubsystem`, thread "Show planet horizon, clouds
and sky", docs/design/outer-land.md); this page is about standing and walking on it.

Code: `Public/ColonySim/Outland.h`, `Private/Outland.cpp` (`OutlandSystem`, `Outing`, `OutingCommand`), `Map`
(`setOuterLand`, `inOuterReach`, `outsideOpen`, `heightAt` off the map), `swimmerFitsAt` (Water.cpp). Rules:
`data/defs/Rules/OutlandRules.json`. Tests: `Tests/OutlandTests.cpp`.

## The land

The Sim owns one `OuterLand` (`Sim::outerLand()`), on generated maps of 192 m or more (null on test maps and flat
maps), set up once in the Sim's constructor from the freshly generated map and plants, the start tile and the tile's map
seed, before any scenario or save touches them: a loaded game has exactly the same land, and the horizon draws that same
object. `Map::setOuterLand` attaches it with the reach (`reachM`, 3 km past the edge).

- `Map::heightAt` off the map is the outer land's ground (on the map nothing changed). The snapshot's `z`, the flying
  machines' ground and Unreal's `SimToWorld` all go through it, so people stand on the drawn ground out there.
- `Map::outsideOpen(x, y)` says whether a cell off the map can be stood in: within reach, no water deeper than 1.1 m
  (nobody swims out there), and no tree trunk (`OuterLand::treeAt`, the same rule the horizon plants its trees by, one
  candidate per 3 m block, so trees are 3 m apart at least and always passable between).
- `swimmerFitsAt` (the walking test of the player's colonist, in the sim's DirectMove and in Unreal) treats such cells
  as open, so **the player's colonist simply walks, runs or sprints across the edge** and on, as far as the reach. A
  flying machine has no edge at all; its ground out there is the outer land's.

## People out there

A pawn out there keeps its `Position`, off the map. Every system that reads cells checks the map's bounds (tested by
holding colonists, one hostile, off the map through raids and a mech cluster with bounds-checked containers: no read
outside a layer). Saves keep such a pawn (a pawn within reach may be off the map; anything else still may not).

- **The job system and the fighters leave a colonist off the map alone**: work, needs jobs and fights are home-tile
  things. Needs still fall.
- **Sent out** (`OutingCommand{pawn, x, y}` with a point off the map; right click on the land out there with colonists
  selected, drafted or not): the colonist walks a path to the edge cell nearest that way, steps off the map and walks in
  a straight line to the point, stepping round trees and deep water (turns of up to 115 degrees either side; after 8 s
  with no way on it stops where it got to), then stands there (`OutingLeg::Waiting`). Several selected stand 1.5 m apart
  round the spot.
- **Called back** (`OutingCommand` with a map cell; right click on the map with them selected): it walks to the edge cell
  nearest that cell, steps onto the map and walks a path to the cell, then works again.
- **Left out there** (the player let go of their colonist out there, or a game was loaded with someone out there; an
  `Outing` is not saved): it walks home by itself to the nearest edge cell and goes back to work.
- **Hungry or tired**: an undrafted colonist standing out there walks home when food falls under 0.2 or rest under 0.15.
- Fails for a pawn that isn't a free living colonist (the player's own, riding, in a caravan or pod, in a mental break,
  downed), a point past the reach, or one nobody can stand on.

`ThingView::outside` (off the map) and `outing` (the leg + 1, 0 for none) let Unreal show it. Unreal: picking hits the
outer land's ground within reach (`ESimPickKind::Outside`); the overseer camera may go out as far as the reach; the
protagonist's camera floor, footsteps (sand, water, stone or soil from the outer land) and rain work out there.

Not yet: raiders, animals and events stay on the map; nobody fights out there (a colonist out there is left out of
fights); a downed colonist out there can't be rescued by the AI (carry them yourself).

## Step 3 (next)

Shuttle and ship flights over the planet with full detail loaded only where you land, ground vehicles, and caravans
walking the land (building on `CaravanSystem`, W4, and other maps, W5).
