# Boats (sneed 2026-12-24)

Three boats that float on the game's own water, can be steered by the player, and go out by themselves with a crew.
Sim: a boat's hull is an `Aircraft` with an `aircraft.boat` block (`AircraftBoats.cpp`); its hold, orders and trips are
`Boats.h/.cpp`; loading and unloading are `WaterJobs.cpp`. Unreal: `BoatSubsystem`.

| Boat | Built from | Speed | Draws | Hold | Crew |
|---|---|---|---|---|---|
| Dugout canoe | 80 wood, no research | 2.6 m/s, paddled | 0.28 m | 90 kg | 2 |
| Fishing boat | 220 wood, 120 steel, 6 components | 7 m/s, chemfuel | 0.75 m | 900 kg, tows a net | 4 |
| Coaster | 620 steel, 120 wood, 14 components | 6 m/s, chemfuel | 1.1 m | 6 tonnes | 7 |

The last two need Boatbuilding. All are built and mended on a **slipway**, whose foot must be at water deep enough for them.

## The rules

- **Floating**: the hull rides the water's real height with the same waves the picture shows, heels in a turn, drifts with the
  current and the wind (at anchor when nobody steers, or a crew is fishing), and runs aground where it draws more than there is. In a flood it goes where the water goes.
- **Damage**: a badly damaged hull takes in water, faster the worse it is, and sits lower until it goes under. A crew aboard bails and keeps
  a small leak in check. A sunk boat takes its hold with it; the people swim for the shore. The slipway mends and pumps dry.
- **Work trips**: a boat with "fish with this boat" on goes out with one or two fishers to the best ground it can reach, fishes until
  the hold is full, the day ends, danger comes or the crew is hungry, sails home and puts the catch ashore.
- **By hand**: get in as into any vehicle, WASD to steer, `F` to fish when it lies nearly still, `E` to get off.
- **Voyages**: a boat that reaches the map's edge by water can sail to any town with a shore (Saltreach is the port), and back.
- **Jetty**: planks on piles, over water up to 5 m deep. Walk on it, fish from it, moor along it.

## Models

`tools/boats/`: `hulls.py` and `gear.py` build them, `make_textures.py` the surfaces (Poly Haven and ambientCG, CC0), `export_boats.py`
writes the files, `wire.py` puts them into `assets/codex_art.json`, `assets/aircraft.json` and `Solids.json`, `look.py` draws previews.
A boat's zero height is its waterline, bow to +X. Moving parts (paddle, rudder, propeller, helm) and the glass are parts of their own.
