# Monsters that come by themselves

Code: `Haunts.h`, `Haunts.cpp` (`HauntSystem`). Tests: `HauntTests.cpp`. All ours (sneed 2026-12-25).

Some monsters belong to nobody's raid. An `Incidents` def with a `haunt` block brings one:

- `haunt.thing`: which. `haunt.minPoints`: how big the colony must be. `haunt.seen`: the letter's button jumps to where it came in.
- `category` is `Monster`: a pot of their own, so they take nothing from raids ([narrator.md](narrator.md)).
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
| the Clatter | 8 | 250 | 12 | 20 to 4, from the edge, three to five |
| the Widow Fig | 14 | 420 | 18 | any, lies in wait among trees |
| the Tor, the Firebox, the Hogshead, the Slip | 14, 20, 9, 12 | 650, 800, 360, 480 | 18, 20, 14, 16 | any, from the edge ([golems.md](golems.md)) |
| the Gutterfiend | 10 | 340 | 14 | 18 to 6, lies in wait in the open, one to three ([gargoyles.md](gargoyles.md)) |
| the Old Growth | 24 | 1050 | 26 | any, lies in wait among trees ([old-growth.md](old-growth.md)) |
| the Slagheart, the Calving, the Fulgurite | 13, 13, 11 | 600, 600, 440 | 16, 16, 14 | by night; any; any, one or two ([elementals.md](elementals.md)) |

Spiders, mimics, slimes and mindleeches: [dungeon-monsters.md](dungeon-monsters.md).
Trolls: [troll.md](troll.md). The lich, the wraith and the walking dead, and how one monster calls up others (`race.raises`): [undead.md](undead.md).

`haunt.count` ([3, 5]) and `haunt.pointsEach`: a pack, bigger with the colony's points.

They also come up out of the ground: [void-rift.md](void-rift.md).

## Lying in wait (`race.ambush`)

`{"where": "trees" or "open", "range": 4.2, "seconds": 0.5, "room": 2, "nearest": 22, "furthest": 70, "days": 3}`

- It is put `nearest` to `furthest` metres from everyone, with `room` free cells round it, where one can walk to. `trees`: with trunks round it, the more the better.
  `open`: on firm ground (a road, a floor) if there is any, else as near as may be. With no such place it does not come.
- It stands dead still (`Lurker`; drawn as the first picture of its `Lurk` clip, or else its Idle; `Spring` as it wakes) and nobody shoots at it. Whoever comes within `range`, a raider or trader as soon as a colonist, wakes it
  after `seconds`; so does any wound. From then on it hunts as others do.
- Not found for `days`, and nobody within 45 m, it goes.
