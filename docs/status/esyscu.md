# esyscu: Thalassa's streets join up, and some of its buildings are open (2026-12-27)

Built in the cloud on mks6fz-people (which holds hdzu1q + fights), with the gentle slopes branch h2nkh6 in it, **no PR until the line is clear, never compiled or seen in Unreal**. Design: [city-seams.md](../design/city-seams.md), [city-rooms.md](../design/city-rooms.md), [city-furniture.md](../design/city-furniture.md).

- **Streets run on from one district to the next.** Every district fills its whole tile and a boulevard runs on each line between two of them; all streets that come to the line meet there. One can walk from
  one district into the next, and the next one is seen from there.
- **52 rooms one can go into** in seven districts: shops, bars, cookshops, clinics, tailors, furnished, lit, with people behind the counters. One rule opens and furnishes them; no room is placed by hand.
- **Places for the big hospital (Crown Centre) and the aircraft hangar (docks)** of branch 8xpyfd. They appear when `FT_Hospital.json` and `FT_AircraftHangar.json` are in `data/blueprints`; until then the city is built without them.

- **The railway** climbs from the big station onto its viaduct inside the city now, and leaves every district 9 m up. The land outside meets it at that height.
- City maps are made several times faster than before (2 to 8 s for a whole tile in the cloud, on a loaded machine).

39 new pieces for the rooms, 49 for the streets. Unreal side changed: DistrictSubsystem (backdrops by neighbour, lamps that burn by day), DistrictArtCommandlet (glow by day), JoinedAhead.h. No save section changed.

- **Astra's 24 street pieces and 23 pieces of street furniture** stand in all nine districts by rule, in the place of the older lamps, poles, walls, shelters, bollards, wall coolers and rubbish bags: traffic
  lights and signs at the crossings, double lamps on the boulevards, roadworks, posts at the market lanes, arms at the yards' gates, and benches, bins, meters, telephones and the like along the kerbs.
- No vehicle is drawn standing in another one any more (docks and foundries).

Files for the PC, not in Git: `esyscu/city-district-add/` (parts 23, 25 and 26; part 24 is h2nkh6's), on top of le650g's, dhl24z's and the railway's; listed in `data/city/district_files.json`. Then the art step `district-art` once.

Look at on the PC: `devtravel` to Thalassa, walk over a line between two districts (no hitch, no hole in the ground, no house drawn twice), into a bar and a clinic (brightness by day and at night), frame time at a line; a crossing by day and at night (the traffic lights burn by day too), the see-through prints on signs and shelters, a dug up lane; zebra crossings and stop lines (no flicker on the road), lorries at the docks (seven colours, mud), the piers of the raised road.

- **People in every district**: the docks had nobody at all (too few places near the square, and the error went unheard); the reach now grows until there are places enough. Test: "people live in every district".
- **Hospital and hangar** (branch 8xpyfd) tried in their places with their real blueprints: everything stands, all ground floor rooms can be reached, the pads are clear, and people work there (`workAt`, `workBehind` in CityRules.json).
