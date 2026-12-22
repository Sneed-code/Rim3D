# Realistic planet map (branch claude/project-thread-5jsgwm, 2026-12-22)

Cloud only so far: no PR, no PC build until the PR line is clear.

- New planet generator (`Planet.cpp`, `WorldGen/Planet`): plates, mountain chains, island arcs, archipelagos, erosion,
  wind and rain shadows, rivers that all reach the sea. Tropical jungle and swamp 24% of the land (was 8%).
- New world map picture (`WorldPicture`), the same in the game and in `simrun --world`.
- The world's river is on the tile's own map, over the right sides at the right place, and matches the next tile.
- Settlements prefer rivers, coasts and level ground.
- Saves and replays from before keep their old planet (tested with a real save made on main).
- Watermills can stand on the new rivers (moving water was never marked before).
- Cloud: all 2,131 unit tests and 41 simulation runs pass, uecheck clean.
- NOT seen in Unreal yet. PC checks when its turn comes: `worldmap`, `horizon`, `newgame`, `othermap`, `shuttletrip`.
  Start tiles moved, so every smoke that plays on a world gets another map.
- Merging with the coast branch (zor194): both add `WorldSite::waterEdges` (same lines). Its `simCoast` turns world
  north to map +Y; roads, rivers and `OuterLand` have north at map y 0. It must drop that minus sign.
