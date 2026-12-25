# mks6fz-world: the one connected world, on top of everything (2026-12-24)

Branch `claude/project-thread-mks6fz-world`: `mks6fz-sky` + qqbk8o `e54a4dad6` (walk from tile to tile without loading). Kept apart and last, so
that it can't hold the others up. Off by default (`-SimJoined`, or `World.Joined 1` before a new game). **Never compiled in Unreal.**

Settled while joining:

- Oil, wires, floating rocks, the lair's mouth, the railway and Thalassa stay to be seen from the next tile (`JoinedPictures::Leave`); trains are
  taken out of that picture. Wild harpy nests and cloth do not stay yet.
- A shot over the line is first stopped by a flying machine or a drum of fuel in its way.
- Raids on another map keep the colony's level and difficulty (`linkOtherMap`).

Smokes: `joinedwalk` first (new), then `othermap horizon world devtravel saves`. What to look at: `qqbk8o.md`.

## Newest pack merged in, 12-25

This branch now holds `mks6fz-more` too (race towns, economy, goods wagons, smooth ground), so it is the only one with everything; it goes last.

- A map of the joined world gets the same links to the colony as a visited one (`Sim::linkOtherMap`): prices, wagons, animals, callers, story. They are cut before it is packed away on the worker thread.
- A town of the joined world never falls asleep while its map is let in: it can be seen from the next tile. Elsewhere it still does.
- A plant that sprouts by itself is written down as a change to the seed's land. Trains keep the joined timetable and can be stopped and robbed.
- Never compiled in Unreal like this.
