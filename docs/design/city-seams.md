# From one district of Thalassa to the next

Asked by sneed 2026-12-27. Code: `CityDistrictSeams.cpp` (the line), `CityGround.cpp` (`cityNeighbours`), `CityLines.cpp` (walking over it), `DistrictSubsystem` (drawing).

## The rule

- A district's map is its whole tile (CityRules `mapSize` 1000 m). Two districts touch along the side; every other row of the world lies half a tile over.
- Each district is cut from its own part of the city plan, so their streets can't line up. A **boulevard** runs along every line between two of them, 14 m wide, half in each
  tile, from corner to corner. Every street that comes to the line from either side ends on that road. No row for each street, no list of crossings.
- Plots step aside from it (`clearSeams`), a raised road ends in a proper last piece over it (`endDecks`).
- `lean` (Harbourside only): of its square kilometre the old circle, the boulevards and the ways to them are built in full; the rest is the simple far city. Its lanes have four times
  the pieces of any other district. A district no wide street leads out of gets one.

## Walking over it

- In a joined world the maps lie side by side and `crossTiles` does it, as between any two tiles.
- Otherwise `Sim::stepCityLines`: whoever the player steers within 1.6 m of the line comes out at the same place of the same boulevard on the next map, 4 m in.

## The railway

- Through a district the line runs on a viaduct and crosses the line at `railHighM` (9 m), the same on every side. The land outside
  meets it there: the heights of the whole net are planned together ([railway.md](railway.md) "Slopes").
- From the big station in Harbourside (`linkFromStation`, CityDistrictLinks.cpp): its rails lie in the street for `kStationOwnM` (80 m) either way, then each line climbs a ramp in the boulevard and goes
  over the ring road, to 9 m at the side of the tile. The ramp is closed below, houses keep clear of all of it. Trains overhead run nobody down.

## Drawing

- A district is built with 20 m of the far side of the boulevard and the simple city beyond. `takeBeyond` splits off what lies on each neighbour's tile: `UDistrictSubsystem` puts that
  into a backdrop of its own and hides it as soon as that tile has its own picture. So nothing is drawn twice.
- The bare ground under everything comes in patches the same way (`groundPatches`).

## Traps

- `Links` are made once by the sim and handed to Unreal: both sides must build from the same ones or walls and pictures differ.
- Everything that stands on a line must be asked from both tiles: `cityNeighbours` is symmetric and a test holds it to that.
