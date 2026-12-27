# Thalassa's districts, made from lists

Harbourside keeps its own rules ([city-district-rules.md](city-district-rules.md)). The other eight districts (Crown Centre, the Stacks, Palatine, Highgarden,
the Furnace, the docks, Drowned Coast, Greenbelt; plan in [city-districts.md](city-districts.md), layout A) are data: no code knows any one of them.

| File | Holds |
|---|---|
| `data/city/scenes/<district>.json` | the ground plan: streets, plots, sea, raised road; made by `tools/citygen/district/scene.py` from the layout tiles |
| `data/city/districts.json` | what each district builds: characters, buildings, grounds, far looks, what stands under the railway |
| `data/city/district_pieces.json` | the measured model pieces (Python kits in `tools/citygen/district/*_kit.py`) |
| `data/defs/Rules/CityRules.json` | which world tile each district is, and how the world's roads and rails come in |

## A district

- A scene names its **character**. The character turns each plot type into a building (`"Office": "guild_office"`) or an open ground (`"Park":
  "ground:parterre"`), names the houses that close the rows between, and lists the `things` along its streets, its cars, its road stone and its base ground.
- A **building** is a stack of rings: `high` metres a course, how many `courses`, the wall pieces (`faces`) by weight, rims, set backs, roofs, corners. It grows out
  to its streets. `front` keeps a forecourt before it, `leastStoreys` and `roofMost` bound it, `afloat` lets it stand in the sea.
- A **ground** has a floor, things that are `set` at a place, along the `edge`, in `rows` (fields) or as `fill`.
- A **thing** is one piece or one of several, `every` so many metres, `at` so far from the kerb or wall, with the `room` it needs, its lamp and its people.
  Things of less than 0.2 m room lie under everything (grass, quays). `on` keeps it on land or on water.
- **Shores**: the edge of the scene's sea gets the character's `shore` list. Streets over water are boardwalks and can be walked.

A new district: a plan with `scene.py`, a character in the list, a line in CityRules, then one look at eye level. New pieces only for what gives it its face.

## At the edge: the world's highway and railway (CityDistrictLinks.cpp)

`stampCity` gets the tile's `WorldSite` and asks for what comes over the sides (`roadEdges`, `roadCross`, `railWays`, `railCross`).

- **Roads** run in from the edge to the nearest good street: 14 m for a highway, 9 m for others. Where a street already leaves at that place nothing is added. In the Drowned
  Coast, which has only boardwalks, the highway goes right through on a causeway with walls, lamps and cars.
- **Railways** go over the city on a viaduct, 9 m up, higher where a raised road or the monorail is in the way (at most 4 % steep). Of about 150 smooth bows the
  one is taken that costs the fewest buildings: round every tower of 60 storeys, and rather not through a place with a hall or a great machine on it. Two lines over one side share their way in and part at a switch.
- **Nothing stands in a train's way.** What a piece measures (`district_pieces.json`, carried in `Links::sizes`) decides: whatever would reach into the room a train takes is left out,
  whichever rule put it there; houses past the map's edge keep clear for 40 m more. A tower goes too if the line leaves the map right at its foot, so keep crossings off towers.
- Towers one can walk up to keep their foot on their own plot and are slimmer for it (`spireScale`); those seen only from afar stay broad.
- Plots under it become open ground, trees and lamps that would reach it go, and `underRail` puts stalls, cafés, planters, benches and scooters under it.
- Its piers are solid; nothing else of it is on the ground. `railTrack` lays bridge pieces on those same piers. From the station in Harbourside the lines climb on a ramp in their boulevard (`linkFromStation`, `kLinkRampM`: lower than that nobody goes under).
- Unreal adds the very links the sim made (`CityGround::links`) before it builds the scene.
- Numbers: `railHighM`, `railOverM`, `railSlope`, `highwayM`, `roadM` in CityRules.

## Cost (2026-12-25, `cost.py`, all round the middle, nothing hidden)

| District | Triangles Low / Ultra | Draws |
|---|---|---|
| Crown Centre | 19.3 / 20.2 M | 1,120 to 1,170 |
| The Stacks | 17.8 / 18.8 M | 1,900 |
| Palatine | 7.5 / 8.1 M | 500 |
| Highgarden | 6.1 / 6.7 M | 840 to 880 |
| The Furnace | 3.8 / 4.4 M | 330 to 350 |
| The docks | 5.1 / 5.4 M | 390 to 405 |
| Drowned Coast | 3.3 / 3.4 M | 330 to 345 |
| Greenbelt | 2.7 / 3.6 M | 110 to 140 |

Harbourside: 15.5 / 34.6 M, 2,290 to 2,540 draws. Crown Centre and the Stacks are 2 to 3 M over the 16 M wish for Low, with far fewer draws; look there first if Low is slow.
Plants of the library are not counted. Only one district is drawn in full; of the ones beside it there is a backdrop (`city-seams.md`).

Models: 202 pieces and 11 scans in one add-on pack of 131 MB for all of them.

## Not done

- Every building but a few is a closed block. The few: `city-rooms.md`.
- The raised road of the plan ends over the boulevard at the map's edge.

Done since: the streets run on from one district to the next (`city-seams.md`).
