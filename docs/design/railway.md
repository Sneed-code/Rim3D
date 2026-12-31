# The railway, its towns and the port

sneed, 2026-12-23: Thalassa has a train station; a railway joins it to towns; one of those towns has a port; the world map shows the
railway and the roads joining all the towns. Later sneed wants to ride a train or drive a road all the way to a place.

## On the world map

- `WorldRoutes.cpp` lays both when a world is made. The home world names its stops in `HomeAtlas.json` ([home-atlas.md](home-atlas.md)); the first one, generator 3, in `Homeworld.json`
  ("railway": Thalassa, Saltreach with the port, Tormere, Argate, Belwick, Norburg); generated worlds choose them by rule
  (near towns first, one of them on the coast). A generated world whose city is shut off by sea or impassable
  mountains has none. `World::railStops()`, `railLines()`, `rails()`, `portTile()`.
- Roads join every town on the same land. Neither road nor rail enters the start tile (`homeTile()`).
- Each side of a tile has one place where a line crosses it, the same for both neighbours (`WorldSite::railCross`, `roadCross`), as a
  share of the side. So track and road go on from tile to tile whatever the tile's width is.
- `WorldRailMap.h` gives the curves to draw; `RailTimetable::onMap` where the trains are. The world screen draws both.

## On a map

| Step | Code | What |
|---|---|---|
| Plan | `planRailway` | smooth line from side to side by a cost search: round hills, off rivers; no bend under about 45 m; a station gets a straight stretch, room for the town beside it, and in the port town a quay on the shore |
| Shape | `shapeRailway` | embankments, cuttings, bridges; the bed is level; the quay is paved |
| Lay | `layRailway` | floors RailBallast and RailPlatform, thing RailBridge under each cell of a bridge (break one and no train runs) |
| Dress | `RailDress.cpp` | which model stands where: `railStands` (stops, signals, buffers, quay, cranes, ship), `railTrack` (panels, bridges, crossings) |
| Solid | `railSolids` | the models' measured shapes; people walk round them |

Everything is a pure function of the tile's seed, so nothing of it is saved but the step the trains were last put on the
map and whether the line was whole (section "trains"): a train at a platform is in the way from the first step after loading. Numbers: `data/defs/Rules/RailRules.json`.
Roads of a tile with a stop also go to the station and the quay (`MapRoadWays::places`).

## Slopes

One rule for every railway and highway, no place is set by hand (2026-12-27; before it a line climbed up to 40 % between two tiles).

1. **One plan for the whole net** (joined world only). `Sim::planGates` (`RouteGates.cpp`) looks at the land every 50 m along every line on the world map and
   works out a height for each point together with all the others (`planGrades`), so that no leg is too steep. Where a line goes over a tile's side its height
   is kept as a `RouteGate` in the root's `OuterLand`: both tiles ask for the same one, so they always meet. Held: Thalassa's districts (their viaduct is
   `railHighM` over the streets), the colony's own map, the sea.
2. **Lines follow valleys and passes.** The plan never lies over its land, only in it, and the land itself comes down to it (`RouteValley`,
   `OuterLand::valleyOn`): a floor 120 m wide, 360 m in a town, then slopes up to the old hills 600 m or more away, wider the deeper it is. Rivers come down with
   it. Tile maps are cut out of that land, so the horizon, the next tile and the line all show the same valley.
3. **On a tile's map** (`railHeights`, `highway`): as gentle as it may be (`grade`), up to `steepGrade` where that would take a great bank or cutting. What is left
   over is a bank or a cutting; more than `viaductM` over the land it stands on piers, more than `tunnelM` under it goes through a tunnel (railway only).
4. **Out of Thalassa's station** the lines climb on a ramp in their boulevard and leave on the viaduct (`linkFromStation`, `CityDistrictLinks.cpp`): of all places to
   turn off, the one that takes the fewest houses and is high enough over the ring road.

| | railway | highway |
|---|---|---|
| usual | 2 % | 5 % |
| most | 4 % | 6 % |

`RailRoute::deck` says how a point is carried (`RailWay`): ground, bridge, tunnel, high. A train that is not on the ground hits nobody and can't be boarded or
ambushed there. Tunnel mouths are the piece `VN_RW_Portal`. Measured over all 147 lines of the home world: none over 4 % and 6 %; tunnels on four tiles.
Worlds that are not joined have no plan: there a tile's line follows its own map, by rule 3.

## Trains

`Trains.h`. The timetable is worked out from the world and the clock alone, so a train is where it should be whether anybody
looks or not. Right-hand running on two tracks. On a map a moving train throws whoever is on the line, people wait for it, and a standing one
is solid. A blocked line (a bridge down, a wall across the track) stops all trains there. For riding later:
`travelSteps(from, to)` says how long a trip takes, `near()` which train is at a stop, `TrainView::s` where its cars are.

## Riding

In one connected world (`joined-world.md`) only; `SimTrainRide.cpp`. E beside a train that stands at a stop gets on, E gets off at the next stop
(never while it moves). Drafted colonists within 30 m get on with the player's own, walking to it if they must (whoever is still
on their way when it leaves jumps on), and get off with them. Free, no tickets.

- A passenger is a `Rider` whose `craft` is the train (`kTrainCraft`, line and number), seat 1 up, 20 to a carriage, none on the two open goods cars. The timetable is the same on every
  tile, so the same seat is in the same place on both sides of a line.
- The next tile is made while the train is within 700 m of its line. Each passenger goes over as their own seat passes it (`crossTrains`).
- The line is level for 14 m on both sides of a tile's edge (`kRailLevelM`), so no carriage tips over it. It is nowhere steeper than "Slopes" below allows.
- If the line breaks over there, they get out where they are. Nobody shoots or gets hurt by riding.

### Inside a carriage

- **The model.** `VN_RW_CarOpen` and `VN_RW_CarEndOpen` (`carriage_kit.py`) are the two carriages with clear windows and a room: ten pairs of
  armchairs face to face with a table between, luggage racks with what people brought, panelled walls, lamps, straps at the doors, benches and a
  luggage bay at the ends, a crew door in the driving car. `URailwaySubsystem` shows them within 90 m of the camera, the plain ones beyond.
  The nearest one has three real lamps.
- **Seats** stand at the same numbers in the kit and in `Trains.cpp` (`tools/tests/test_carriage.py`). `TrainSeat::looks`: half of them face
  backwards.
- **The camera** is in the carriage, over the aisle, and never goes through a wall (`IsInCarriage`). The mouse wheel turned out past 4.6 m puts
  it outside over the train as before. First person (Caps Lock) works from the seat.
- **Strangers** (`SimTrainFolk.cpp`). When a train comes to a stop with the player within `passengersNearM`, up to `passengers` (18) people of up to three friendly
  peoples sit in it, real ones with names, faces and clothes. They ride on with the player from tile to tile, up to three get off at each
  stop and walk away, and the rest are gone with the train once nobody of the colony's is aboard. Trains nobody of ours can get on stay empty.

## The station in Thalassa

A venue of the city's rules (`CityVenueStation.cpp`, type "Station", scene file `harbourside.json`): a glazed hall of 17 bays (136 m)
over the boulevard, two platforms, head house with clock, rails in the paving to both ends of the map. Models: `venue_station.py`.

## Models

`tools/citygen/district/venue_station.py` (VN_SN_*) and `rail_kit.py` (VN_RW_* line and stops, VN_PO_* port), listed in `kit.py`,
exported by `export_kit.py`, made in Unreal by the art step `district-art`. Look at one with `piece_view.py`.

## In Unreal

`URailwaySubsystem` draws stands, track and trains on the viewed map; the city station is drawn by `UDistrictSubsystem`. Smoke test
`railway`. Written in the cloud, never compiled or run yet. What to look at first: whether the drawn track lies on the drawn ground, pitch of the
panels on slopes, and that trains glide between steps.

## Freight

Trains carry goods between their towns as numbers ([economy.md](economy.md)): more than a caravan takes, sooner. One
that stops on a visited map can be met, held up and robbed; its two middle cars are open goods cars ([convoys.md](convoys.md)).
While the line is blocked on a visited map none run, and prices in the railway towns show it.

## Not done

Walking about in the carriage while it runs, strangers who get on along the way, fights inside, tickets, colonists taking trains by themselves.
