# Friendly factions that fight beside you

A faction that likes the colony sends fighters: to defend it, or to join its attack on a settlement or city. Code in
`Allies.h` / `Allies.cpp` (`AllySystem`), numbers in `data/defs/Rules/AllyRules.json`, tests `Tests/AllyTests.cpp`. RimWorld's
military aid gives two of the numbers (31 goodwill, once in 24 hours); the rest is ours.

It is built on what fights already: a group ("contingent") comes as a raid squad (`Raids.h`), a big one gets a raid commander
(`commander.md`), and `FighterSystem::setAllies` makes its people count as the colony's own (`assault.md`). `AllySystem` decides who
comes, what it costs, when the fight is over, how they get home and what they think of it afterwards.

## Asking

`AllyCommand{map, "ask", faction, pay, size}`; `Sim::allyTerms` says beforehand what comes, when, and the price, or why not.

- **For goodwill** ("goodwill"): allies only. 31 goodwill for a usual group.
- **For silver** ("silver"): any faction that isn't an enemy, from goodwill 0 (`hireGoodwill`). `silverPerPoint` a raid point, down to
  three quarters of it for the best of friends.
- `size` 0, 1, 2: half, one or two times the usual strength and price. The usual strength is half the enemies on the map
  (`enemyShare`), at least 500 points and at most 6,000.
- Needed: an enemy on the map, a powered comms console (not during an attack on a settlement), a settlement of theirs still
  standing, and 24 hours since they were last asked.
- They walk in from the side their nearest settlement lies on, after 15 minutes plus 3 minutes a world tile, 1.5 hours at most. In an
  attack on a settlement they come an hour later where the colony attacked from, as before.
- **Volunteers**: when a raid of 400 points or more comes, each ally has a 35% chance of sending a smaller group unasked and free.

## While they are here

- They go for the nearest enemy. Enemies fight them; the colony's people, gun posts, mortars and traps leave them alone, and so do
  they the colony. They can't be captured, a friendly raid is always a plain attack (no thieves, sappers, kidnappers or sieges),
  their dead drop no raider loot, and no raid horn sounds for them.
- **At a glance**: `ThingView::ally`. A blue arrowhead stands over each (hollow over one lying down), with the faction's name when near.
- A click on one never attacks it at once: the menu asks, and says they came to help.

## Going home

When nobody is left to fight for 300 seconds (`quietSeconds`), or when they are sent home (`AllyCommand` "dismiss"), they stop
taking orders, each of their wounded gets the nearest free pair of hands and is carried off the map, and the rest walk out. If
the enemy comes back before that they fight on. If they lose half they run, like any raid, and an hour after the fight a few come
back once for the wounded still lying there. One who gets up later walks home alone.

## What it costs when it goes wrong

| What happened | Goodwill |
|---|---|
| Enemy beaten side by side (not when hired) | +5 |
| One of them dies | its share of 20 (of 8 when hired) |
| Half of them or more die | they send nobody for 5 days |
| Your people hit them by mistake | the first 2 times nothing, then -3 each (hits within 2 real seconds are one) |
| You order an attack on one | -6 a hit |
| Your people kill one | -15; after the 2nd they go home, at the 3rd they are at war with you, and any still here to fight turn on you |

`AllyNews` events carry a whole sentence for the player; they show as letters.

## Nobody turns hostile (`dev-travel.md`)

There is nobody to fight then, so asking is refused with that reason and groups on the map go home.

## Saving

Save section `allies` 1. `Squad::standDown` isn't saved with the raids: `AllySystem::restore` sets it again.

## Not yet

Joining a caravan on the road; letting the player steer an allied group; tending an ally in the colony's own beds beyond carrying them
there; allies against insects or wild animals alone (they don't count as enemies when asking).
