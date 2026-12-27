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
  a straight line to the point, stepping round trees and deep water (with something in the way within 2 m: the shortest
  way round it over the cells within 6 m; else turns of up to 115 degrees either side; after 8 s with no way on it stops
  where it got to), then stands there (`OutingLeg::Waiting`). Several selected stand 1.5 m apart
  round the spot.
- **Called back** (`OutingCommand` with a map cell; right click on the map with them selected): it walks to the edge cell
  nearest that cell, steps onto the map and walks a path to the cell, then works again.
- **Left out there** (the player let go of their colonist out there, or a game was loaded with someone out there; an
  `Outing` is not saved): it walks home by itself to the nearest edge cell and goes back to work.
- **To another side of the map** it goes round the map's corners, not through them, and it goes at its own walking pace
  (only `OutlandSystem` moves it out there; the movement system adds nothing).
- **Hungry or tired**: an undrafted colonist standing out there walks home when food falls under 0.2 or rest under 0.15.
- **In a mental break** out there it walks home first; the break goes on once it is back on the map.
- Fails for a pawn that isn't a free living colonist (the player's own, riding, in a caravan or pod, in a mental break,
  downed), a point past the reach, or one nobody can stand on.

`ThingView::outside` (off the map) and `outing` (the leg + 1, 0 for none) let Unreal show it. Unreal: picking hits the
outer land's ground within reach (`ESimPickKind::Outside`); the overseer camera may go out as far as the reach; the
protagonist's camera floor, footsteps (sand, water, stone or soil from the outer land) and rain work out there.

Not yet: raiders, animals and events stay on the map; nobody fights out there (a colonist out there is left out of
fights); a downed colonist out there can't be rescued by the AI (carry them yourself).

## Step 3: flights, vehicles and caravans over the planet (in progress)

Full detail only where you are: the home tile, or another tile's map (W5, `Sim::otherMap`), made when someone lands
there. Everything between is the horizon's drawn planet. Done in parts, one PR each:

1. **See another map.** Unreal draws one map at a time, the "viewed" one: `USimSubsystem` points `GetSim()` and the
   snapshot at that tile's sim and bumps `SimGeneration`, so every subsystem rebuilds for it as after a load. Orders go
   there through `MapCommand{tile, command}` on the colony's sim (one command stream, so replays and saves still hold).
   The view follows the player's own colonist; the world map can switch it to any map with colonists on it.
   **Done:** `MapCommand` (with `commandToText` / `commandFromText`, Replay.h; refused for a tile with no map, text
   that isn't a command, or a map command inside another), `USimSubsystem::ViewMap(tile)`, `GetSim()` (the viewed
   map), `GetColonySim()`, the viewed map's events broadcast with the colony's, `Submit` wrapping map orders (caravan,
   time, research, narrator, trade, comms and quest orders stay with the colony), following the player's colonist
   (`SetFollowProtagonist`), console `Sim.ViewMap TILE`. Smoke test `othermap`. The world map's Travel part has the buttons to
   look at a map with your people on it ([travel-screen.md](travel-screen.md)). Not yet: while another map is drawn the snapshot is that map's, so colony-wide lists (caravans, pods in flight) are
   not in it.
2. **Shuttle flights.** The VTOL shuttle as a rideable aircraft with passengers; flown out past the reach, it flies
   on over the world map to a tile (time runs as in fast travel), comes in over that tile's map (made then) and lands;
   passengers get out there. Flown home the same way.
   **Done:** `Shuttle_Flyer` (rideable, 8 passengers, drawn with the visitors' VTOL shuttle model through
   `artFolder` in assets/aircraft.json). `AircraftCommand` action `Travel` (`id` on map `map`, -1 the colony's, to world
   tile `tile`) starts a `ShuttleTrip` (Sim.h, ShuttleTrips.cpp), run by the colony's sim: the free colonists within 8 m
   board (despawned, up to `passengers`); the machine takes the new `Depart` order and flies at cruise height along the
   world heading (east-west wraps) until 300 m out, then it and its pilot leave the map (stage 1). It crosses 20 s of
   game time per tile (at least 30 s), then the tile's map is made if needed (`makeOtherMap`, shared with caravan
   visits), the pawns move there with `moveOffMapThings` (placeholders `AwayPawn` kept at home; flying home fills
   them), and the machine `arrive`s 150 m out over the edge it came from with order `Return` to the map's centre. Once
   it settles everyone gets out beside it (`ShuttleLanded`); lost on the way out or down, the riders are put down where
   it was (`ShuttleLost`). Refused with no world, for the tile it is on, a tile you can't visit, a machine that isn't
   rideable or the colony's, or with no colonist flying it. Saves (section `shuttleTrips`) and replays keep trips.
   Unreal: `Submit` sends `Travel` to the colony's sim with the viewed tile as `map`; console `Sim.FlyTo TILE` sends the
   machine a colonist rides on the viewed map. Smoke test `shuttletrip`. The trip window's Shuttle tab calls the
   shuttle and sends it off ([travel-screen.md](travel-screen.md)). Not yet: the view following the pilot to the new map
   (press Look on the world map).
3. **Ground vehicles** out past the edge, on the outer land.
4. **Caravans** walking the drawn land when they leave or come home, from the edge to the reach.
   **Done:** on a map with land past its edge (the colony's, or a tile's map), a caravan's colonists walk past the
   exit cell on out over the land, straight away from the map (walker state 4, `CaravanSystem::stepOutside`, every
   step after the outland system, moved by `OutlandSystem::walkToward`, which steps round trees and deep water), and
   are gone only `walkOutM` (150 m, CaravanRules, ours) past the edge, or after 30 steps with no way on. Coming home
   (`enterMap`), colonists are put down out there, side by side 2 m apart, each as far out (up to `walkOutM`) as a
   straight line in from the entry is clear, and the outland system walks them home; the goods are put down at the
   entry as before, and animals still come in at the edge. A member already out there (just arrived) who joins a new
   caravan walks out from where it stands. `Outing` is now saved (section `outings`), so a save while colonists walk
   in or out loads to the same game. Not yet: pack animals walking out, the goods carried out there.
