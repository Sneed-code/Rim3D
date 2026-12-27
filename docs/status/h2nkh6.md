# h2nkh6: gentle slopes for every railway and highway (2026-12-27)

Asked by sneed: "fix weak spots" (a train climbed 40 % between two tiles near Thalassa). Branch `claude/project-thread-h2nkh6`, on top of mks6fz-people and
esyscu (Thalassa's joined streets). **No PR until the line is clear, never compiled or seen in Unreal.** Design: [railway.md](../design/railway.md) "Slopes".

- **One rule, no place set by hand:** heights are planned for the whole net at once, lines follow valleys and passes the land now has for them, and what is left becomes a
  cutting, a bank, a viaduct or a tunnel. All 147 railway and highway lines of the home world: at most 4 % (railway) and 6 % (highway).
- **Highways had the same fault** and follow the same rule.
- **Thalassa's station:** its two lines used to turn back on themselves through the houses once the city filled its tile. Now they climb out on a ramp and a viaduct
  over the ring road, and the houses keep clear.
- **Lines that end in a town** no longer drop at the town's edge.
- New piece `VN_RW_Portal`, a stone tunnel mouth.

Files for the PC, not in Git: `h2nkh6/city-district-add/part-24-0.bin` (0.5 MB), on top of esyscu's `part-23-0.bin`, both listed in `data/city/district_files.json` (esyscu's part
was missing from that list; added here). Then the art step `district-art` once for all.

The land in the connected world changes near lines through mountains (valleys). Start map, Thalassa and the coast do not.

New: `RouteGates.h/.cpp`, `RailSlopeTests.cpp`. Changed: Railway, Highway, OuterLand, SimRailway, SimTrainRide, RailDress, Trains, Convoys (an ambush stops the train on open
ground), CityDistrictLinks, CityGround. No save section changed. Unreal side: no code changed.

Look at on the PC: `devtravel` to 79,29 (Mossgate) and 82,29 (tunnel), ride a train through; the ramp out of Thalassa's station; the horizon in the mountains
from a tile with a line.
