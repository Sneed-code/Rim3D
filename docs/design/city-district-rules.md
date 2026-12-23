# City districts at street level

How a layout tile (streets, plots, elevated roads) becomes a street you can stand in. Code:
`tools/citygen/district/` (plain C++20, same inputs and seed give the same district). Signs come from
`shop-fronts.md`, elevated roads from the highways module, tiles from the city layout generator.

## Rules

1. **Street wall.** Both sides of every street are packed with lots 6 to 13 m wide that touch their neighbours. A
   gap (alley) appears about once in ten lots. Nothing stands on a street, a commons, water or under a deck.
2. **Fill the middle.** Space left inside a block gets back lots, so no block shows bare ground behind its fronts.
3. **Fronts.** A lot is a Market house, a Frame block, a Walk-up or, away from the focus, a Far shell. Each front is
   composed from pieces bay by bay (loggia, balcony, window, louvre, shutter, sheet), with the choice drawn per lot,
   then gets pipes, aircon units, washing, vines, cables and people on balconies.
4. **Market lane.** A night market plot turns into a 6 m walk between two rows of stalls with a service gap behind.
   Stalls carry tarps, lamps and goods by trade (fish, fruit, food bar, cloth). Blade signs, lanterns and cables
   cross above.
5. **Commons.** The lane opens onto a square, 42 m wide, that runs under the raised road and out the other side. Stalls
   gather in the shade of the deck, palms and lamps stand in the open, and the old market hall with its clock tower
   closes the far end.
6. **Vista.** The lane frames the skyline: buildings in line with it stay low (2 storeys within 160 m, 4 within 700 m),
   and the two spires nearest its line of sight move onto it, 150 m at most.
7. **Skyline.** Plots of 60 storeys or more become flared, overgrown, unfinished towers. Plots of 16 to 59 storeys are
   tenement slabs.

Numbers are in `Rules` (`District.h`). Tests: `DistrictTests.cpp` (no overlaps, nothing on streets, commons or under
decks, same seed same result, walkway kept clear).

## The square under the highway (ringway commons)

- Found, not drawn: a bend of the raised road of about 98 degrees near a night market, with at least two spires in view from
  below it. One walks out onto it 19 m before a pier, 8.6 m in from the deck's middle.
- The market hall stands across the square, as far out as the road leaves room for its 49 m. Stalls stand in the road's
  shade and along the building line; guards, a barrier and light panels at the way in; strollers and a crowd between.
- Its own piers replace the highway's (within 5.5 m), ribs hang under the spans, and ramps that would land on it are closed.
- Roofs on the far side stay under 7.7 degrees (inner side) and 10.5 degrees (outer side) up, so the spires' feet show.
- A spire's storey is 3.55 m, so 130 storeys make a 460 m spire.

## For the game

- `ColonySim/CityDistrict.h` in the sim holds the rules; same input and seed give the same district on every machine.
- `readScene` and `placeHighway` load a scene file; `applyDetail`, `viewDistance` and `lightBudget` are the four graphics
  settings (table in `art-playbook.md`); `placedSolids` gives the measured solid shapes near a point.
- The output is a list of placements (piece, position, turn, scale, seed), cables, lights, ground ribbons and shop
  frontages. `UDistrictSubsystem` draws the pieces as instanced meshes with real lamps only near the camera.
- The people in the list are only places and actions; in the game live pawns fill them.
- Not done: districts as part of a colony map (ground, paths, solids in the way of pawns), live pawns in the crowd places,
  shop signs in the Unreal view, water.

## On a tile's map

`ColonySim/CityGround.h`; numbers in `data/defs/Rules/CityRules.json` (all ours).

- One town of every world is **Thalassa**: `cityTile` takes the best-fitting settlement (on the coast 8 points, tropical biome 4, the
  Concord's 2, flat 1; never a permanent enemy's or a faction with no townspeople). The world itself is not changed, so old saves
  load; only the name shown is (`Sim::placeName`).
- A caravan or developer travel to that tile gets a flat 384 m map that `stampCity` turns into the district, its focus in the middle.
  Every building's floor plan and every piece's measured shape is solid (`SolidLayer`, owner `kCitySolids`: nothing topples or breaks
  it yet). Cells nobody fits in, water and closed yards are blocked for paths and sight. All other ground can be reached.
- Nothing of it is saved: the map is stamped again when a game loads (about 2.4 s in the cloud, once per visit or load).
  A town map saved before this stays the old small base (it was not made flat).
- `people` (60) of its people are living pawns. They start in the crowd places within 80 m of the square and walk from one to the next.
- Arrival is where the square opens under the raised road. Unreal draws the same scene over the map (`UDistrictSubsystem::FollowMap`).
- Not done: going into buildings, water, breaking things, people sitting or serving in their places, streets past the map's edge.

## Big single places

Stadium, garrison and the like stand on their own ground inside the district: `city-venues.md`.
