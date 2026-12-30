# People on the roads

sneed 2026-12-30: "nobody drives between towns on their own". Sim: `RoadTraffic.h/.cpp` (one per map), `SimRoadTraffic.cpp` (from map to
map, days in town), numbers `data/defs/Rules/RoadTrafficRules.json` (all ours), tests `RoadTrafficTests.cpp`.

## Who travels

- Every town that trades has `perTown` travellers. Each goes to and fro between home and one of the `nearestTowns`, for good: so many hours
  there, so many at home, all worked out from the world's seed. Where they are is a sum on the calendar (`placeOf`) and costs nothing.
- Only when one's way goes over a map that runs, and only then, are they people: 1 to 4 of their town's, in a car or truck, or on horses
  where the people have no machines. A map narrower than `mapMin` has no through traffic, and there are never more than `mostHere` at once.
- Whoever dies on the road is gone; somebody else makes that trip after `replaceDays`.
- Enemies of the colony go round its home map. On other maps they drive like anybody.

## How they drive

The same wheels, engine and steering as anybody's machine (`AircraftSystem::pilot`), so they accelerate, brake and lean with weight.

- On the right of the road (`laneM`), slower where people live (`townSpeed`), slower into bends.
- **They never run anybody over.** Before every metre the wheel asks who will stand there (`RidingSystem::roomFor`) and what machine
  (`roomAhead`), and brakes to a stand short of it. Somebody who stays in the way is driven round after 8 seconds. An enemy who drives a
  vehicle into people on purpose is the raiders' own doing (`riding.md`), not theirs.
- Stuck: back a little, at a walk (`kRoadBackMps`), then a new way. In the end they walk. Off the road they drive slowly back to it, and
  they brake before they turn hard.
- Whoever can't come right up to the car takes a long step in; if one of them can't reach it at all, they all walk.
- **They get out to fight.** Shot at, or an enemy of theirs within `sightM` / `dangerM`: they stop, get out and fight as a visit under
  arms does. After `quietSeconds` without a threat they get in and drive on. If the car is gone they walk on.
- Where they are going they park beside the road, walk about, and drive home. In their own town they go indoors.
- In the one connected world they are handed from map to map with car, people and speed (`Sim::passRoads`), if the next map has a road
  for them (`canTakeOver`); elsewhere they leave by the edge. Late or not, they stay at least `awayHoursMin` where they came to.

## The colony's own

- **Caravans drive.** If parked cars with fuel have seats for everybody and wheels have a way to the edge, the caravan takes them
  (`RoadTraffic::carsFor`, the travel window's tick box "Take the cars along"). Everybody walks to the car, gets in, it drives off the map.
  Speed on the road follows the slowest car's top speed (`caravanFactor`); the tanks burn; a dry tank means walking pace.
  Home again they drive in and park where the car stood before (`Aircraft::baseX`).
- **Days in town** (tick box "Days in town"): every `outingEveryDays` days, in the morning, two able people with nothing urgent to do
  take a car to a friendly town within `outingTiles`, stay `outingHours`, eat, enjoy themselves (thought `DayInTown`) and come home.
  Never in danger, never when fewer than `outingStayAtHome` able people stay. What they do in the town is not played out on its map:
  the drive off, the time away and the drive home are.

## Developer menu

"People on the road" under Spawn an event brings the next one whose way goes over this map.

## Not done

Colonists who take the train by themselves; petrol stops; road signs; traffic at crossings giving way by rule (they only wait for whoever
is in front of them); seeing a caravan's stay in a town while standing in that town.
