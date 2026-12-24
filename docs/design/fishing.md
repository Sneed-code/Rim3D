# Fishing (sneed 2026-12-24)

Fish are counted, not scenery: every lake, river and stretch of sea holds so many, and a colony can empty it.
Sim: `Fishing.h/.cpp` (the stocks), `WaterJobs.cpp` (the work). Numbers: `Rules/FishingRules.json`; kinds: `Things/Fish.json`.

## The water

- Each body of water of 30 square metres or more has its own stock, sized by its area (0.05 a square metre, at most 2,500).
- RimWorld's rules (Odyssey) for catch and growth: 1 to 6 fish in 3 hours of a fisher's time, best above 300 fish, fewer below;
  stocks grow back 2.5% a day of the most that water holds.
- **Overfishing**: below 30% of its fish a water stops growing back at the normal rate, slower the emptier it is. A few swim in from
  outside where a river or the sea crosses the map's edge; a closed pond gets almost none. In their spawning season fish breed 2.2 times as fast.
- 22 kinds, by water (fresh, salt or both), depth and season. Shoals gather for three hours at a time; fishing on one pays half as much again.
- Now and then the line brings up something else: silver, steel, copper, jade, a component. Rarely, something bites back.

## Ways to fish

| Way | Where | Notes |
|---|---|---|
| Fishing ground (Orders) | shore cells and jetties | pawns with the Fishing job; stops at half the stock unless told otherwise |
| By hand | any bank or boat, `F` at the water | cast, wait for the float to go under, pull |
| Fish trap | shallows | crabs, prawns, eels, small fish; 2.5 a day; stops at 30% of the stock |
| Set net | shallows, 5 m long | 9 a day, takes young fish too; the quickest way to empty a small lake |
| From a boat | anywhere it floats | reaches the deep kinds (tuna, grouper); the fishing boat tows a net |

Fish are cooked like meat, spoil like meat, and can be sold.

## For other threads

- Stocks belong to this system. Wild animals that eat fish use `sim.fishing().take(cell, wanted)` and `densityAt(cell)`.
- A fish item is `Things/Fish.json` with a `fish` block (`water`, `depth`, `season`, `share`, `gear`). A new one needs only that line and a model.

## Models

Every fish is a scan of a real one (CC-BY, authors in `assets/manifest.json`), made smaller with its own colour and bumps by
`tools/boats/fish_prep.py`. None is made by AI.
