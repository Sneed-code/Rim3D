# qqbk8o: one connected world, trial

- **Done (sim only):** `world.joined` games have all tiles in one frame. A colonist walks into the next tile and home with no loading;
  tiles are cut from the land the horizon draws, made ahead on another core, sleep when nobody is near and wake as they were. The colony
  always runs at full rate. Off by default. Doc: `docs/design/joined-world.md` (numbers, limits, cheaper way).
- **Also:** a lake or sea at the map's edge no longer has a bar of sand across it where the edge band ends (`OuterLand::at`); a small patch at a corner remains.
- **Not done:** the Unreal half (tile offset in `SimToWorld`, picture swap without a rebuild, same actor over the line).
- **Clashes:** bn7uf0 `outlook.tileSpanM` must equal `tileMetres`; 3nrc2z owns `WorldTravelRules.tileMetres` (read here, 1000 without it);
  7wu4mf (rail) already gives matching points on both sides of a tile edge (`WorldSite::railCross`); p8gwn4 changes `HorizonSubsystem`. Save: section `world` v4, `maps` v2.
- **Checks:** `JoinedWorldTests.cpp`, ctest `simrun_joined`.
