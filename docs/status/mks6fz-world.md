# mks6fz-world: the one connected world, on top of everything (2026-12-24)

Branch `claude/project-thread-mks6fz-world`: `mks6fz-sky` + qqbk8o `e54a4dad6` (walk from tile to tile without loading). Kept apart and last, so
that it can't hold the others up. Off by default (`-SimJoined`, or `World.Joined 1` before a new game). **Never compiled in Unreal.**

Settled while joining:

- Oil, wires, floating rocks, the lair's mouth, the railway and Thalassa stay to be seen from the next tile (`JoinedPictures::Leave`); trains are
  taken out of that picture. Wild harpy nests and cloth do not stay yet.
- A shot over the line is first stopped by a flying machine or a drum of fuel in its way.
- Raids on another map keep the colony's level and difficulty (`linkOtherMap`).

**Smokes to add by hand:** `joinedwalk horizon devtravel saves railway levels`. What to look at: `qqbk8o.md`. (`othermap` and `world` have no pass on main yet: not asked for, pr-lessons 43.)

`joinedwalk` is the one test of a thing that is off by default and has never run: play it once by itself on the compile copy before the pack's slot. It
stands still for up to about two minutes when it goes to the city (a train comes every three game hours, 10,800 steps): that is no crash.

## Newest pack merged in, 12-25

This branch now holds `mks6fz-more` too (race towns, economy, goods wagons, smooth ground), so it is the only one with everything; it goes last.

- A map of the joined world gets the same links to the colony as a visited one (`Sim::linkOtherMap`): prices, wagons, animals, callers, story. They are cut before it is packed away on the worker thread.
- A town of the joined world never falls asleep while its map is let in: it can be seen from the next tile. Elsewhere it still does.
- A plant that sprouts by itself is written down as a change to the seed's land. Trains keep the joined timetable and can be stopped and robbed.
- Never compiled in Unreal like this.

## The gate before its PC slot, 12-25 (`tools/pack_gate.py`, against `mks6fz-more`; lessons: project memory pr-lessons.md)

- One new smoke, `joinedwalk`. Its sim half ran in the cloud: seed 42 has a clear way over the eastern line, the friend is there, a train out of Thalassa can be
  boarded and crosses the line. **Found and fixed:** the train went on while the city was still loading, so on a slow PC it could be over the line before the test
  looked; the game waits there now.
- Clock check: the longest picture at a line may take 400 ms, and only the second one that long, or our own ground work, fails it. Nothing else new in this pack:
  no changed numbers that a test names, no new art steps.

## The train part of `joinedwalk` waits for the frontier pack (12-31)

Its sim half, run again in the cloud with this pack's data: the lane over the eastern line and the friend are there, but no train ever leaves
Thalassa outward within the test's time. City buildings stand on the railway in two places (55 cells of the bed), so each train stops short of
them, waits 8 hours for the line to be cleared and goes back. The world on main has the same layout. The frontier pack lays the line on a
viaduct through the city (h2nkh6, esyscu). So the two train phases are out of the smoke here and come back with that pack; running over the
line and back stays, which is what this pack brings.
