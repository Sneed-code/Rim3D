# The Lanterns: Thalassa's tower centre on two levels

sneed 2026-12-31: Thalassa gets a neon tower centre like the one of a well known night city, nothing that exists is taken away, the city
grows. Look: dense, layered, worn at the bottom, sleek on top, tropical concrete, greenery on terraces. No building, name or logo of
anybody else. By day it stays Thalassa.

## Where and what

- A tenth district, `lanterns`, on a tile of its own next to Crown Centre (`districts` in `Rules/CityRules.json`); joined like the others
  (`city-districts.md`).
- `tools/citygen/district/lanterns.py` writes `data/city/scenes/lanterns.json`: avenues every 120 m, nine blocks in the middle with towers,
  podiums and one open well each, a ring of middling towers round them, older houses outside. Run it again to change the plan
  (`--map picture.png` draws it).
- Three levels: the street (traffic, workshops, stalls), the raised floor at 9 m (`kRaisedZ`; bars, stalls, people, planters), and bridges,
  terraces, pads and crowns above, which are only to look at.

## The raised floor by rule

- The plan (`raised` in a scene): oblongs of floor, holes, stairs. How it looks (`raised` in a character): slabs, railings, columns, what
  hangs under it, what stands on it.
- `CityDistrictLayers.cpp`: squares of 6 m. A square goes where a tower or the railway already is. Where the floor ends there is a railing,
  except against a wall and at a stair. Columns stand off the roads. Tall things of the street below it are taken away.
- `CityGround.cpp`: the floor is level 3 of the map (`Map::layRaised`), below it the street stays walkable and is covered. A stair is a
  sloping row of cells (`Map::layStair`) joined to the floor behind it (`Map::joinRaised`). Nothing of it is saved: it comes back with the
  district. Roof collapse and building ignore it.
- `CityLayersTests.cpp`: every edge is closed, every place up there can be reached, stairs climb evenly, a person walks up without a jump.

## Signs and screens

- `signs` of a building's ring: what hangs on it, on which share of the bays, how high. `once`: one for the whole side.
- `mainSigns` (top of `districts.json`, and an amount in a scene): the same signs on the main streets of the Stacks and Harbourside,
  fewer round the corner, none after 90 m. `tidyDistrict` drops those that would hang over a window.
- Glow comes from the material. Only a small share of signs also carries a lamp (`light`), and the game lights the nearest only.
- Adverts: 16 pictures of invented brands; five are the Concord's own (Her Majesty, the guard, decree, tithe, curfew).

- Screens move without any film: `M_DistrictAdvert` (`DistrictArtAdvertCode` in `DistrictArtCommandlet.cpp`) works rain, spotlights, steam,
  bubbles, lightning and gleams out of the still pictures, a new advert every 9 s, notices of the Concord calm, the strip runs. Look at that
  very code without Unreal: `advert_view.py`. A new advert = a picture on the sheet and its row.
- Light: a lamp of kind `neon` takes a colour of the signs (`DistrictSubsystem`), the same place always the same colour.

## Towers: offices and great houses (sneed 2026-12-31: a CBD is office glass or corporate mega towers, not flats)

- Each building in `districts.json` has an outline of its own and one front from foot to top (`oneFront`, `seams` = the columns between,
  `braid` = a lattice of two halves by turns). `nc_corp_` slab, taper, round, chamfer, brace; `nc_mega_` ziggurat, head, ribs; the older
  `nc_glass`, `nc_pad`, `nc_sign` between them. `lanterns.py` deals them out of a hand of twelve, so all kinds come. A sign's `out` must be
  more than the front sticks out.
- `OFFICE` glass: whole floors of offices drawn behind the pane by the material (`Paper` 8 in `DistrictArtGlowCode`, `office_window` in
  `materials.py`): ceiling lamps, desks, screens, partitions, people, blinds; a third of the floors burn. UVs are metres from the panel's
  middle and foot, a storey each 4 m. Costs no models.
- Metals are the shared sheets without clouds (`calm_metals.py`): spread over a tower, dark clouds read as camouflage.

## Roads, in every district

`M_DistrictRoad` (`DistrictArtRoadCode`; `road()` in `materials.py`): three scans of bitumen and, by the place in the world, older cracked
stretches, mended squares, trenches with a bead of tar, long cracks and nets of cracks, wheel ruts, oil, gritty gutters, damp, few puddles.
The strip's width comes as instance number 1 (`DistrictSubsystem`). `ROADPAINT` is the same bitumen with worn paint on it: a crossing or a
dash is flat, its UVs are metres to its rim, the material frays it.

## What stands beside and beyond it

- Free plots between towers are yards (`ground:nc_yard`: coolers, pipes, stalls), never a small house squeezed in.
- `tidyDistrict` runs after the raised floor is laid; floor, columns, stairs, bridges and tower feet are fixed, signs give way to them.
- From the next districts one sees the real outlines and names: `data/city/skylines/lanterns.json`, made by
  `skyline.py TOOL lanterns`. Run it again after any change of the plan or of the tower rules.
- Another district gets all this from its scene (`raised`) and its characters, no code.

## Checks

`street_sense.py` (doors, things in each other), `plain_bays.py --models FOLDER`, `cost.py`, `CityLayersTests`, `CityTidy` tests.

## The kit

NC_ pieces by Astra, project files `vfermz/kit` (briefs, reports, contact sheets). `nc_set.py --kit FOLDER` measures them into
`district_pieces.json`; `nc_view.py` draws a picture without Unreal in a few minutes, with the city's own
surfaces when `RIM3D_SCANS` names a folder filled by `get_scans.py`. What breaks how: kinds in `data/city/breaking.json` (`breaking_check.py`);
the towers of the core stay up (`standing`), the middling ones can fall.

## Shops and halls with a face of their own

A piece whose row in `district_pieces.json` says `"fitted": 10` (written by `nc_set.py`, `FITTED`) wears wall finish 10 on every house, and a piece without a wall finish is drawn once for all houses
(`joinAlike` at the end of `build`): every finish is a set of draws of its own. On upper streets two shops of a kind never stand side by side (`estateTrade`); on the ground no two fronts do.

## Things with a reason

On a raised floor a row of `fill` may say `"by": ["NC_DeckMarket"]`: then it is set down only beside such a piece, `at` metres from its middle, on one of four sides, `share` of the time. `flat` things lie
in the floor: nothing is put on them, people walk over them. `along` is half the length of a long thing. Rows with `by` come after the rows of what they stand beside. With `"before": true` the cause is a wall
with a door: the thing goes straight before it, `at` metres out and `side` metres to its right (a mat, a board, pots, a table). A slab with `Tree` or `Hatch`
in its name is open: never at an edge, and nothing stands on it.
