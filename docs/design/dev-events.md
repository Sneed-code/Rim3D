# Developer events: make any event happen now

sneed, 2026-12-23: "add a dev option to spawn events by the way so i can test them later in game". A testing tool, ours. It
sits in the Developer options next to [dev-travel.md](dev-travel.md).

## For the player

F10, Developer options, **Spawn an event**:

- A list of every event in the game with a search box, grouped: attacks, small dangers, traders and visitors, weather and
  luck, sickness, side quests, story chapters, remnant commanders. One the game can't make yet, or not again, is greyed out
  and says why.
- For the one picked, only what makes sense for it: **who** (the factions that can do it), **how** (on foot, landers, drop
  pods, siege, sappers, thieves, kidnappers, out of the sky...), **how big** (from what the colony is worth now, or a size you
  set, with about how many people that is), **where** (any side, a chosen edge, or in front of you at a chosen distance). A
  side quest can be offered as usual or begin at once.
- **Make it happen now**, or the same **and go watch**: closes the menu.
- Below: what you made that is still about, each with **Clear**, then **Clear everything you spawned** and **Remove every
  enemy on this map** (those the game sent by itself too).
- If it can't happen, it says why in plain words and nothing is left behind.

The old Events window (L) uses the same path, so what it makes can be cleared as well, and has a button to this page.

Events happen on the colony's map, whichever map you look at.

## What clearing does

It takes away everybody and everything the event brought, now and later: people still inside a lander or a drop pod, the
craft, a siege's mortars and shells in the air, a cluster's buildings, a mound's brood, corpses, dropped weapons, the quest
and its people. Weather and disasters end, blight, bloomed plants and the sickness it gave go, animals it drove mad calm down.

It does **not** undo what happened meanwhile: wounds, deaths, burnt or broken walls, goodwill, letters, a prison break, a short
circuit. An item in a stockpile, worn or carried by the colony stays the colony's. What a raider stole and carries is dropped,
not deleted. A person who joined the colony through the event leaves with it, except the one you play. A story chapter that has
begun stays begun. A quest cleared this way costs no goodwill.

## In the sim

- `DevEventCommand` (`Fire`, `Clear`, `ClearEnemies`), text key `incident:X`, `quest:X`, `story:X` or `boss:X`. It is an ordinary
  command: saved in replays, and the same game gives the same result. `Private/DevEvents.cpp`, `Public/ColonySim/DevEvents.h`.
- `Sim::devEventList()` reads the data files (`Incidents`, `Quests`, `BossRules`), so **a new incident, quest or commander is in
  the menu by itself**.
- An incident goes through `NarratorSystem::fire`, the same code the storyteller uses, with the usual odds and waiting times
  skipped. `SpawnWish` carries who, how and where; the raid, visit, animal, nature, cluster and disaster code ask for it while
  the event is being made, and it is gone after that. Without a wish they draw exactly the random numbers they did before.
- What was made carries `DevSpawned{event}`; `followDevEvents` (every 30 steps) tags whoever turns up later. Records are saved
  ("devEvents" in the save file). An older save without them loads.

### Storms

Twister and Cyclone have sliders of their own under the usual choices (`DrawDevStorms`, [cyclone.md](cyclone.md)); so have the volcano and lava from
the ground (`DrawDevLava`, [volcano.md](volcano.md)).

### A new incident with choices

Add `choose` to its line in `data/defs/Incidents/Incidents.json`; without it the menu only offers the size:

```json
"choose": {"faction": "canRaid", "way": ["Assault", "Landers"], "edge": true, "spot": true}
```

`faction`: the flag in a Factions def that says who can. `way`: names known to `devWayLabel` (add yours there). `edge` and
`spot`: only if the worker honours `NarratorSystem::wish()`. A worker that makes something later than the call, or not as a
thing, a squad, a visit, a quest, a cluster or a condition, must tell `Sim::tagDevSpawned` about it to be clearable.
`DevEvents: every incident that can happen here does` in `Tests/DevEventTests.cpp` fires and clears each one, new ones too.
