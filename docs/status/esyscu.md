# esyscu: Thalassa's streets join up, and some of its buildings are open (2026-12-27)

Built in the cloud on hdzu1q + fights, **no PR until the line is clear, never compiled or seen in Unreal**. Design: [city-seams.md](../design/city-seams.md), [city-rooms.md](../design/city-rooms.md).

- **Streets run on from one district to the next.** Every district fills its whole tile and a boulevard runs on each line between two of them; all streets that come to the line meet there. One can walk from
  one district into the next, and the next one is seen from there.
- **55 rooms one can go into** in seven districts: shops, bars, cookshops, clinics, tailors, furnished, lit, with people behind the counters. One rule opens and furnishes them; no room is placed by hand.
- **Places for the big hospital (Crown Centre) and the aircraft hangar (docks)** of branch 8xpyfd. They appear when `FT_Hospital.json` and `FT_AircraftHangar.json` are in `data/blueprints`; until then the city is built without them.

39 new pieces. Unreal side changed: DistrictSubsystem (backdrops by neighbour, lamps that burn by day), DistrictArtCommandlet (glow by day), JoinedAhead.h. No save section changed.

Files for the PC, not in Git: `esyscu/city-district-add/`, on top of le650g's, dhl24z's and the railway's; listed in `data/city/district_files.json`. Then the art step `district-art` once.

Look at on the PC: `devtravel` to Thalassa, walk over a line between two districts (no hitch, no hole in the ground, no house drawn twice), into a bar and a clinic (brightness by day and at night), frame time at a line.
