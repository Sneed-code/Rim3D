# qqbk8o: one connected world

- **Contains** mks6fz-empire + bn7uf0 (fixed world) + 7wu4mf (railway). Doc: `docs/design/joined-world.md`. Off by default.
- **Sim, done:** tiles in one frame laid like bricks; small saves (0.2 to 0.3 MB a visited tile); empty tiles not made at speed and dropped when
  unchanged; horses, vehicles, carried people, chasers and shots go over the line; roads and rails of neighbours meet; Thalassa
  stands level in the land. No hourly fingerprint in the game any more (it cost 86 ms once an hour).
- **Unreal, written but never compiled:** tile origins, same body over the line, ground drawn ahead, one horizon, still pictures
  of the map you left. `uecheck.py` passes.
- **PC checks:** new smoke `joinedwalk` (longest frame at the line), then `othermap`, `horizon`, `world`, `devtravel`, `saves`.
- **Clashes:** 3nrc2z owns `WorldTravelRules.tileMetres` (read here, 1000 without it). p8gwn4 (fly mode) also changes `HorizonSubsystem`: keep
  its camera, and this one's `FHorizonShape` and `GetLandGeneration`. gcu6pv, 5avmlk and any new drawing system with an actor of its own: use
  `JoinedPictures::Leave` where it destroys that actor. Save: section `world` v5, `maps` v2, `LandPlace.z`.
- **Checks:** `JoinedWorldTests.cpp`, ctest `simrun_joined`.
