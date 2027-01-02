# Named fast travel points (2027-01-01)

sneed (2027-01-01): fast travel goes to named points: the base first, in Thalassa the train station and other landmarks, towns, special places. Each only after
the player has got there. Rules, table and how to add a landmark: `docs/design/fast-travel.md`. On top of `mks6fz-next` 3985ee710.

**Changed:** 16 landmarks (`Rules/CityLandmarks.json`, `CityLandmarks.{h,cpp}`); the city as a whole and bare land are no points any more; a town opens among its
houses, not at its tile's edge; the insect lair's hole is a point; save section `fastTravel` 2 (landmark id), older saves load; the Fast travel list is in groups.

**Two doors for other threads,** both in `FastTravel.cpp` and empty: `travelCompanions` + `companionsTravelled` (the party), `fastTravelWarning` (main quest
chapter seven, coming to Thalassa with a party).

**Tested in the cloud** (Linux, -O1, 2027-01-01): all unit tests, all 50 simulated games, `check_defs`, `uecheck`. No Windows build, no online run yet.

**Never compiled or run in Unreal.** Smokes: `devtravel` (new phases `cityhome`, `landmark`), `screens`, load, hud, saves. Look at: the list with many places in it;
that one stands before the building named, not in traffic (cars and trams are only drawn, the rules know roads and rails).

**Clashes to expect:** `FastTravel.cpp` (both threads above), `TravelPanelSubsystem.cpp` `DrawFastTravel`, the end of `stampCity`.

**From before (2026-12-23 round):** caravans in real time, tile width in one number.
