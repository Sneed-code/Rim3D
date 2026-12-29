# Fast travel between visited places, caravans in real time (2026-12-23)

sneed (2026-12-23): fast travel out of combat between the base and every place visited; caravans go in real time; world tiles
1 km, easy to change. Sim, Unreal side, data (`WorldTravelRules`), tests: `docs/design/fast-travel.md`. New save section
`fastTravel`, new command `TravelToPoint`, new event `TravelPointFound`. On top of `mks6fz-empire`.

**Never compiled or run in Unreal.** Only the PC can prove: that it compiles; the look of the Fast travel list on the world
map; the view after a jump on the same map (home base while already at home); the hitch when a dropped town map is made again.
Smokes: `devtravel` (two new phases), `screens`; the changed files also bring load, hud, saves.

**Clashes to expect:** `DevTravel.cpp` (its finder of the main character and the dismount moved to `FastTravel.cpp`),
`TravelPanelSubsystem.cpp` `DrawSection`, `Caravans.cpp` `stepSeconds` (rail thread: feed rail speed through the road lookup).

**For later:** maps once visited run and are saved for good, as before; with fast travel players will collect more of them, so
many towns at once will want sleeping maps. Trains and driving: "Room for later" in the design doc.
