# City districts at street level

How a layout tile (streets, plots, elevated roads) becomes a street you can stand in. Code:
`tools/citygen/district/` (plain C++20, same inputs and seed give the same district). Signs come from
`shop-fronts.md`, elevated roads from the highways module, tiles from the city layout generator.

The other eight districts are made from lists: [city-estates.md](city-estates.md). This page is Harbourside.

## Rules

1. **Street wall.** Both sides of every street are packed with lots 6 to 13 m wide that touch their neighbours. A
   gap (alley) appears about once in ten lots. Nothing stands on a street, a commons, water or under a deck.
2. **Fill the middle.** Space left inside a block gets back lots, so no block shows bare ground behind its fronts.
3. **Fronts.** A lot is a Market house, a Frame block, a Walk-up or, away from the focus, a Far house (see "The far city"). Each front is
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

## The far city (CityDistrictFar.cpp)

sneed 2026-12-23, circling plain white boxes behind the garrison: nothing in the city is a plain box, on any side of any place.

- **Whole models wearing photographs of our own walls.** `wall_sheet.py` photographs the finished fronts (three house types, a free side, a back)
  in all eight finishes; `far_kit.py` builds 45 street houses (`DX_House<bays>x<storeys>`) and 10 tenement slabs (`DX_Slab...`) that wear them, with
  real balconies, loggias, parapets, roof huts, tanks, aerials and shrubs. One material, one instance a building; `style` 0 to 7 picks the finish.
- Every lot beyond `detailRadius` takes the nearest size in bays and storeys and is stretched the rest, never so far that a window looks wrong.
- Plots of 16 to 59 storeys get slabs (a big plot a whole estate of them); 60 and more stay spires.
- Past `packRadius` the rows go on along every street, looser, out to `ringRadius` (1,500 m). A place anywhere in the city has city behind it.
- After dark one room in five is lit, the same rule as near by; by day nothing.

## Green in the streets (CityDistrictGreen.cpp)

The city is wet and warm: plants grow where there is water, soil or nobody to pull them out. All models come from the plant library (branch zpm2gg).

- **Trees somebody planted.** Concrete boxes on the pavement every 9 to 18 m with a fan palm, traveller's palm, sapling or banana and low plants
  at its foot. Roads of 11 m and wider also get flame trees, sea hibiscus and coconut palms in stone rings at the kerb, with their litter round them.
  None stands in a gate, a venue's approach, a crossing, a parked car or a lamp post, and nobody walks through one.
- **Where drain pipes end** there is moss in the corner (`DX_Moss`), often ferns; beside about every third pipe a creeper has climbed the wall.
- **Weeds in runs** in the kerb's crack and at the foot of the walls, thick in damp stretches and none in between.
- **Given up plots.** About one in fourteen low, narrow houses fell down long ago (never beside a square or the slave market, never two close
  together): broken front wall, rubble, a tree, big leaves, creepers up the neighbours' blind walls. They are listed in `Output.gardens`.
- Own dice throughout, so the streets themselves did not change. Settings: trees and planters stay on Low (seen less far), creepers, moss and hanging
  plants thin out, weeds and litter go. Numbers in `CityDistrictDetail.cpp`.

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
- A caravan or developer travel to that tile gets a flat map of a whole tile (CityRules mapSize, 1,000 m) that `stampCity` turns into the district, its focus in the middle.
  Every building's floor plan and every piece's measured shape is solid (`SolidLayer`, owner `kCitySolids`: what breaks it:
  `city-breaking.md`). Cells nobody fits in, water and closed yards are blocked for paths and sight. All other ground can be reached.
- Nothing of it is saved: the map is stamped again when a game loads (about 2.4 s in the cloud, once per visit or load).
  A town map saved before this stays the old small base (it was not made flat).
- `people` (60) of its people are living pawns. They start in the crowd places within 80 m of the square and walk from one to the next.
- Arrival is where the square opens under the raised road. Unreal draws the same scene over the map (`UDistrictSubsystem::FollowMap`).
- Breaking things: `city-breaking.md`. Not done: water. Rooms, and people serving in them: `city-rooms.md`. Streets past the map's edge: `city-seams.md`.

## Big single places

Stadium, garrison and the like stand on their own ground inside the district: `city-venues.md`.

## Windows and weather (2026-12-23)

- **A window is glass, not a lamp.** Behind every pane is a room worked out per pixel (walls, boards, cupboard, curtains or a blind). It is drawn
  as plain surfaces under the street's own light, with dust and rain marks on the pane. `roomLight()` (CityDistrictEmit.h) lights about one room in
  five after dark, softly. Use it for every new building, never a share of your own. Shops, entries and landmarks set `lit` themselves.
- **By day nothing glows.** `UDistrictSubsystem` turns the number `Night` in `MPC_District` with the sun (6 degrees over the horizon 0, 4 under it 1);
  every glowing material and every real lamp of the city is multiplied by it.
- **Weather comes from the shape.** `detail.wear()` runs when a piece is built and writes one number per corner into the alpha of its vertex colours:
  1 nothing, .8 an edge rubbed bare, .1 to .6 a wall 0 to 3 m under a sill, slab or coping. The surface material turns that into runoff, algae and
  bare edges, by world position, so no two spots are alike. It costs no texture, no extra piece and no draw. A new piece gets it for nothing if its
  sills and slabs are real shapes with an underside; give thin edges a bevel under 24 mm (`detail.bevel_box`).
- **What the years leave** is placed by `wallYears()`: brick patches where render fell off, vents, tie plates, wiring, rain heads. Low shows half the
  patches and none of the small ones.
- The player bases' ageing (`docs/design/base-wear.md`, branch bff9x8) is kept by the sim cell by cell and changes with time. The city's is fixed: it is
  old already. Both use streaks from the top edge and moss from the damp side, so they match.

