# hdzu1q: the home world set by hand, highways, a clear world map (2026-12-25)

Built in the cloud, **no PR until the line is clear, never compiled in Unreal**. Design: [home-atlas.md](../design/home-atlas.md).

- **122 places by hand** instead of by rule: every town, village and camp, each people's own land, four highways, eight named paved roads, seven railway stops, names for seas and ranges. New generator 5; games saved
  on the first home world (3) keep it. Start stays 77,29; 76,30 is kept for the lizard-kin village (`World::reservedTile`).
- **Highways are real roads** on every tile they cross: 14 m, four lanes, long curves, at most 5 % steep, bridges, a junction where three meet, past towns with a paved road in.
- **World map**: lands in each people's colour with borders, roads by kind, places by size, names that never overlap, road plates; the tile box says whose land it is and which road. Same data in the game and in `simrun --world`.
- Towns on the home world are as big as the map says (`kind`), no longer by chance.

Look at on the PC: the world screen (smoke `worldmap`), a highway map (Debug travel to tile 77,28), paving over a highway bridge.
