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
- **Lying about:** what ruins, wrecks and other sites hold counts as a way to come by a thing, but not as a supply: a
  recipe still needs a real source for each ingredient.
- **Shelved:** `"shelved": "<why>"` on a thing, recipe or project hides it everywhere (menus, benches, research screen,
  traders) until the part of the game it needs is built. The def stays, so old saves load. To bring one back: take the
  field out and put `designationCategory` and `researchPrerequisite` back.
- **Doesn't see:** things only C++ spawns (hence the exceptions for jelly, organs and pods), and how rare a source is.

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

## Honest recipes (2026-12-31)

sneed asked for everything on the recipe page's "what looks wrong" list to be fixed. `tools/check_recipes.py`, run by
`check_defs.py` too, fails on each of those kinds, so they can't come back:

| It fails when | The rule |
| --- | --- |
| research says yes while the bench, or a part only a recipe makes, needs another project | `researchPrerequisite` lists every project that isn't an ancestor of one already there, and each of them `unlocks` it. The research screen then says what a project opens at once and what still waits (`ResearchSystem::missing`) |
| an item can be had and nothing uses it, a worn bonus or a facility block is read by nothing | give it a use or shelve it |
| something shelved is sold, found, made, on the build menu or before another project | take the source away |
| a project unlocks nothing that can be had | shelve it |
| something takes components, plasteel, plastic or power and needs no research | give it one; `FREE_MODERN` has the exceptions with the reason |
| what a recipe makes is worth less than 70% of its materials | RimWorld's value first, else what the materials cost |
| building or crafting work is RimWorld's own number (or half of it, from an older wiki page) | x 1.44, our game seconds (`tools/rimworld_work.json` holds the wiki's table) |

What was chosen: shelved are the lift ship (three projects, its parts, voidstone chunks), hemogen packs, the orbital
beam targeter, the resurrector serum and the broadshield pack. Resonance lances, the pulser and the foil helmet come with
exotic traders. The infinite chemreactor, resonance emanator and megascreen television can be built very late, like the
vanometric cell. Muskoxen live in tundra and cold bog, lions in dry shrubland and desert, both rare. Plant fibre is
stripped from wood. The Concord's envoy carries its pistol and the cataphract captain the saber.
