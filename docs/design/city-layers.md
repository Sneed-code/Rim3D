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
`district_pieces.json`; `nc_view.py` draws a picture without Unreal in about four minutes. Names that can break follow `breaking.md`.
