# qqbk8o: one connected world

Merged with the world pack (PR 743). Doc: `docs/design/joined-world.md`. Off by default (`World.Joined 1` before a new game).

## After the merge (2027-01-02, on mks6fz-next `3441a3edf`): no 2 second freeze at a tile's edge

- **Cause:** the land's vines, logs and rubble (`UProcDressSubsystem`) were all drawn in one frame, 1.8 s, once for the tile ahead and once after
  walking over. Now 4 ms a frame, nearest first; the picture from before stays until the new drawing is whole (`JoinedPictures::EKind`).
- A new game and a loaded one are drawn in one go as before, by the same code.
- The tile ahead now picks its vines by its own climate and ground (`UTerrainSubsystem::FindPlantSites`), not by the ones of the map you stand on, so
  nothing changes its looks when you cross.
- **No clothes in the test's pictures was the test:** seed 42's main character is rolled a nudist and lands bare. The smoke dresses it now and fails if the
  clothes don't come over the line.
- **Smoke:** `joinedwalk` notes the three longest frames of every phase and how long the dressing took. Then `world`, `horizon`, `load`.
  Look at: the two pictures of `joinedwalk` (clothes, forest floor there), and "at most in one go" in the notes: over 50 ms means one kind is still too heavy.
- **Never compiled in Unreal.** uecheck and simcheck are clean. New here: `LoadPackageAsync`. No sim code, no data, no art step changed.

## Traps for other branches

- A drawing system with an actor of its own hands it to `JoinedPictures::Leave` where it would destroy it. Something kept for each pawn: `TBeyondBodies`.
- Save: section `world` v5, `maps` v2, `LandPlace.z`. Checks: `JoinedWorldTests.cpp`, ctest `simrun_joined`.
