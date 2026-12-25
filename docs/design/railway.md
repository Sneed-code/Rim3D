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

## Trains

`Trains.h`. The timetable is worked out from the world and the clock alone, so a train is where it should be whether anybody
looks or not. Right-hand running on two tracks. On a map a moving train throws whoever is on the line, people wait for it, and a standing one
is solid. A blocked line (a bridge down, a wall across the track) stops all trains there. For riding later:
`travelSteps(from, to)` says how long a trip takes, `near()` which train is at a stop, `TrainView::s` where its cars are.

## Riding

In one connected world (`joined-world.md`) only; `SimTrainRide.cpp`. E beside a train that stands at a stop gets on, E gets off at the next stop
(never while it moves). Drafted colonists within 30 m get on with the player's own, walking to it if they must (whoever is still
on their way when it leaves jumps on), and get off with them. Free, no tickets.

- A passenger is a `Rider` whose `craft` is the train (`kTrainCraft`, line and number), seat 1 up, 12 to a carriage. The timetable is the same on every
  tile, so the same seat is in the same place on both sides of a line.
- The next tile is made while the train is within 700 m of its line. Each passenger goes over as their own seat passes it (`crossTrains`).
- The line is level for 14 m on both sides of a tile's edge (`kRailLevelM`), so no carriage tips over it. In high hills it climbs up to 28 %.
- If the line breaks over there, they get out where they are. Nobody shoots or gets hurt by riding.
- On screen the camera stands outside, over the carriages: there is no inside to a carriage yet.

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

Carriages from the inside, tickets, sounds of the train, strangers getting on and off, colonists taking trains by themselves, driving on the roads across maps.
