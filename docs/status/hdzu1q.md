# hdzu1q: the home world set by hand, highways, a clear world map (2026-12-25)

Built in the cloud, **no PR until the line is clear, never compiled in Unreal**. Design: [home-atlas.md](../design/home-atlas.md).

- **123 places by hand** instead of by rule: every town, village and camp, each people's own land, four highways, eight named paved roads, seven railway stops, names for seas and ranges. New generator 5; games saved
  on the first home world (3) keep it. Start stays 77,29; 76,30 is kept for the lizard-kin village (`World::reservedTile`).
- **Highways are real roads** on every tile they cross: 14 m, four lanes, long curves, at most 5 % steep, bridges, a junction where three meet, past towns with a paved road in.
- **World map**: lands in each people's colour with borders, roads by kind, places by size, names that never overlap, road plates; the tile box says whose land it is and which road. Same data in the game and in `simrun --world`.
- Towns on the home world are as big as the map says (`kind`), no longer by chance.

Look at on the PC: the world screen (smoke `worldmap`), a highway map (Debug travel to tile 77,28), paving over a highway bridge.

- **Thalassa moved to 75,27**, three tiles from the start (sneed: the capital nearish). Saltreach 73,26, Mossgate 79,28, Verhaven 72,23; new town Sestos on the old harbour 84,27. City districts on the tiles round it
  (le650g, merged here) work on visited maps and in the connected world.
- Fixed on the way: bridges on railways stood 0.75 m proud of their banks; the railway looped round small maps to turn; a town could be put on top of a road.
- Holds mks6fz-world 00e94667c and le650g 61eee14f (all nine districts of Thalassa, the viaduct clear of towers and halls).

Checked in the cloud 2026-12-25: 3,568 unit tests, all 49 other ctest checks, check_defs, uecheck.

Pack gate, for the hand lines of pr-lessons: 1 smokes that name places (`railway`, `devtravel`, `joinedwalk`) ask `cityTile`, no tile numbers; 2 no new smoke; 7, 8, 18 no new model, art step or smoke; 9 uecheck clean, only headers
used elsewhere already; 10, 11, 12 don't apply. Weak: `worldmap` has never drawn the new lines on a PC.
Towns stand two tiles or more apart, so in the connected world (sleep at 300 m) no two are awake together.

After taking in 61eee14f (2026-12-26): the 269 world, city, railway, joined world, trade and save unit tests and 20 matching ctest checks pass; the other unit tests were last run whole on 4ef9b72d9.
