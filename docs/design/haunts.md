# Monsters that come by themselves

Code: `Haunts.h`, `Haunts.cpp` (`HauntSystem`). Tests: `HauntTests.cpp`. All ours (sneed 2026-12-25).

Some monsters belong to nobody's raid. An `Incidents` def with a `haunt` block brings one:

- `haunt.thing`: which. `haunt.minPoints`: how big the colony must be. `haunt.seen`: the letter's button jumps to where it came in.
- The sim makes the worker by itself, so a new one is data only, and it is in the developer menu's "Spawn an event" at once (edge and spot can be chosen).

The monster's own def says where it lives: `race.haunt` = `{"from": "edge" or "water", "hours": [20, 4]}`. The hours run over midnight; the narrator can't bring it by
day, the developer menu can. From `water` it comes up in a lake, river or sea at least 22 m from every colonist and at most 140 m from the colony; without
water there it never comes. It hunts as any `race.hunter` does. When its hours are over, and it has been here for `race.hunter.aloneSeconds`,
it goes: to the nearest edge, or back into the nearest water and under.

They belong to the faction `Haunts` ("things in the dark"), everyone's enemy, which has no towns and sends no raids.

Nothing is saved for this: whether it should be here follows from the clock, and when it came is `Hunter.aloneSince`.

| | first day | points | days between | hours |
|---|---|---|---|---|
| the Porch Light | 9 | 350 | 12 | 20 to 4, from the edge |
| the Undertow | 12 | 400 | 12 | 21 to 5, out of the water |
