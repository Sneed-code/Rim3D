# Nothing without a source

`tools/check_sources.py`, run by `check_defs.py` (so by every PR), fails when an item, building, animal, plant, recipe
or research project can't be had in the game. It starts from what the world gives by itself (biomes, ore, traders,
raiders' gear and packs, quest rewards, incidents, scenarios) and adds what can be made from that, again and again:
harvests, butchering, eggs, crops, buildings, recipes, research with its bench. What is left over is a dead end. This
also finds circles, like a bench that costs a part only that bench makes.

- **Meant to have no source:** a line in `EXCEPTIONS` with the reason. A line that isn't needed any more fails too, so
  whoever gives the thing a source takes the line out.
- **Skipped by rule:** guns that are part of a turret, vehicle or machine, `mechOnly` weapons, hives and their props,
  remnant cluster buildings, `mapFeature` buildings, the other half of a building (`companionOf`), people.
- **Doesn't see:** things only C++ spawns (hence the exceptions for jelly, organs and pods), how rare a source is, and
  loot tables no pawn kind uses.

## What it found on 2026-12-22, and the fix

| Dead end | Now comes from |
| --- | --- |
| Sleeper shard (so no ship ending) | quest `SleeperShardCourier` once Sleeper persuasion is researched, until the colony has one; 1 exotic trader in 6 sells one |
| Resonant seed, primers | quest `SeedCourier`, exotic traders, ancient ruins |
| Binder link | quest `BinderLinkRelic`, exotic traders, ancient ruins |
| Advanced components (the bench that makes them costs 2) | bulk and exotic traders |
| Neutroamine (go-juice, wake-up, penoxycyline) | bulk and exotic traders |
| Medicine (its research unlocked nothing) | `MakeMedicine` at the drug lab |
| Helmet, rifle, launchers, monosword, jump pack, axe, warhammer... | the trader kinds that carry them in RimWorld |
| Synthread, hyperweave | bulk and exotic traders |
| Steel slag chunks | crashed cargo and refugee pods |
| Goats, sheep, yaks, ducks, geese, turkeys, cats, huskies | incident `FarmAnimalsWanderIn` |
| Tortoise | wild in both tropical biomes and the temperate swamp |
| Motorcycle, quad bike, buggy, technical | recipes at the star port's fabrication bench |

Still without a source, on purpose: the lift ship's parts, and gear whose use isn't simulated yet.
