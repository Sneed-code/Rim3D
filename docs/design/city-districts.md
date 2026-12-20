# City districts (sneed 2026-12-20)

The one city in the world fills its whole 1 km map tile (towns plan, `towns/plan/README.md` section 5). This doc
says how the city is laid out: the street grid, the six districts, the block templates that fill each block, the
landmark blocks, the elevated highway corridors that stay free, and the street dressing. The buildings themselves
and their kit are in `docs/design/city-buildings.md`; the Astra jobs in `docs/plans/city-art-jobs.md`.

It builds on:
- the towns plan (layout files, seeded variation, world placement, AI phases T0 to T9) and its draft
  `the_city.json` (street grid, districts, corridors, pillar spots);
- the city roads PR 647 (`docs/design/city-roads.md` on its branch): road kinds, pavements, kerbs, junctions,
  crossings, street furniture `RD_*`, road sounds;
- the 18 Frontier Tropical presets and the town hall (`preset-buildings.md`, `town-hall.md`), which the city
  reuses for its houses, warehouses and civic core.

The look follows city roads: a gritty, lived-in tropical city, worn and rain-stained, not neon everywhere, nothing
copied from any game or film.

![City blocks, seed 42](img/city_blocks_seed42.png)

*Seed 42 from the check script: dark grey = buildings, light grey = yards and plazas, green = parks, gardens and
fields, yellow = landmark blocks, pink = the two elevated highway corridors (reserved, not built), blue = water.*

## The grid (1 m cells, 1000 x 1000)

| Thing | Rule |
|---|---|
| Water | harbour or river along the south edge, y 0 to 58; docks strip y 58 to 70 (concrete quay, bollards, cranes) |
| Avenues | x and y = 200, 500, 800. 24 m reserve: 3 m pavement, 7 m carriageway, 4 m planted median, 7 m carriageway, 3 m pavement |
| Streets | x and y = 100, 300, 400, 600, 700, 900. 16 m reserve: 3 m pavement, 10 m carriageway (`Road`), 3 m pavement |
| Blocks | the 100 m squares between centre lines; net lot about 72 to 80 m square after reserves and a 2 m setback |
| Lot used by templates | 72 x 72 m, centred in the net lot; spare edge strips become planting or parking |
| Corridor blocks | lots beside an avenue under a highway corridor (x 800, y 800) shift 2 m further from it, so the 28 m deck clears every building |
| Crossings | zebra at every street junction on all arms; at avenues on two arms |
| Alleys | 6 m service alleys (`Street` kind, no kerbs) cut through industry and port blocks where a template has a yard behind |

Road kinds: streets use the existing `Road` kind (10 m). Avenues need one new road kind, `Boulevard` (two 7 m
carriageways and a 4 m median strip with kerbs, palms and the highway pillar spots). That is a data def plus a
median strip in `planRoadFloors` (code task, city step 14).

## Districts

District is decided by the block centre (same rule as `the_city.json`, cx and cy are the block centre in metres):

| District | Where | Feel | Height | Main buildings |
|---|---|---|---|---|
| Downtown | within 200 m of the centre (500, 500) | dense, towers, offices, shops, civic core | up to 66 m (shells) | high-rise, office, shop row, car park; city hall, police, hospital |
| Suburbs | the middle ring not covered below | quiet streets, gardens, corner shops | up to 9 m | cottage (18), apartment block (02), corner shop |
| Slums | west edge, x below 200 and y 300 to 500 | crowded, patched, market lanes, washing lines | up to 15 m | tenement, shack row, market lanes |
| Industry | south-west, y below 300 and x below 500 | yards, chimneys, trucks, fences | up to 12 m (chimneys 40 m) | factory, warehouse (01), refinery (16), workshop (08), power station (09); city power plant |
| Port | south-east, y below 300 and x 500 up | containers, cranes, cold stores, the star port | up to 12 m (cranes 35 m) | container yard, warehouse, cold store (05); star port (PR 646) |
| Outskirts | the map's outer ring (x below 200 or above 800, or y above 800), except slums | fields, scrub, smallholdings, shacks | up to 9 m | cottage, barn (15), hydroponics (10), shack row, empty fields |

Every district has its own street dressing, ground grime and people (below).

## Block templates

Each ordinary block gets one template, picked by weight for its district, and mirrored left to right at random.
The template's south edge faces the block's south street. Templates are listed as `(preset, x, y, facing)` on the
72 x 72 m lot, origin south-west; the building's footprint comes from its preset (E and W turn it). Zones are
`(kind, x, y, w, h)`.

Rules the check script holds for every template:
- every building inside the 72 x 72 lot;
- at least 3 m between buildings (fire and walking gap), except shop rows, which may join end to end (terrace);
- zones never under a building.

Result: 16 templates, 0 problems. With the landmark blocks, a city has **about 250 to 270 structures** (seeds 42,
7, 99, 1234 gave 263, 270, 261, 271). The towns plan guessed 200 to 240; the generator's budget is **260**: past it,
outskirts blocks turn into empty fields (`OS_C`) until the count fits. Raise or lower the budget in the city's
layout file if the drawing-speed work (city step 15) says so.

| Template | District | Weight | Buildings | What it looks like |
|---|---|---|---|---|
| DT_A | downtown | 3 | 2 high-rises, shop row, office | twin towers on opposite corners, plaza between, shops on the front street |
| DT_B | downtown | 2 | 4 offices | office block round a shared car park |
| DT_C | downtown | 2 | 4 shop rows, high-rise | shopping street both sides, tower in the middle, side plazas |
| DT_D | downtown | 1 | 2 car parks, shop row, warehouse | low block (breaks up the skyline; good near the interchange) |
| SB_A | suburb | 4 | 5 cottages | cottages front and back, shared back gardens (growth plots) |
| SB_B | suburb | 3 | 4 apartment blocks, corner shop | apartments front and back, park in the middle |
| SB_C | suburb | 2 | corner shop, 3 cottages, apartment block | mixed street |
| SL_A | slums | 3 | 5 tenements, 2 shack rows | tenement court round a market lane |
| SL_B | slums | 2 | 4 shack rows, 2 tenements | shanty lanes and a long market |
| IN_A | industry | 3 | factory, refinery, 2 warehouses | factory at the front, yard and warehouses behind |
| IN_B | industry | 2 | 4 warehouses | warehouse rows round a truck yard |
| IN_C | industry | 2 | workshop, refinery, power station, factory | small works along the front, factory behind |
| PT_A | port | 3 | container yard, 2 cold stores, 2 warehouses | container stacks, cold stores, sheds |
| PT_B | port | 2 | 2 container yards, warehouse, cold store | mostly containers |
| OS_A | outskirts | 3 | cottage, barn | smallholding with a big field |
| OS_B | outskirts | 2 | 2 shack rows, hydroponics barn | squatter edge with scrub |
| OS_C | outskirts | 5 | none | open field or scrub |

The data (paste into the city layout file's `templates`; `town_a.py`-style tools read it):

```python
B = {  # building footprints incl. steps/yards (m)
 "CT_HighRise": (30, 30), "CT_Office": (30, 20), "CT_ShopRow": (36, 14), "CT_CornerShop": (14, 12),
 "CT_Tenement": (20, 14), "CT_ShackRow": (24, 8), "CT_Factory": (44, 30), "CT_ContainerYard": (40, 30),
 "CT_CarPark": (30, 20),
 "01_warehouse": (27, 17), "02_apartments": (18, 11), "05_coldstore": (15, 14), "08_workshop": (25, 15),
 "09_power": (22, 17), "10_hydroponics": (20, 13), "15_barn": (30, 17), "16_refinery": (18, 12), "18_cottage": (15, 12),
}
T = {
 "DT_A": dict(d="downtown", w=3, b=[("CT_HighRise", 2, 2, "S"), ("CT_ShopRow", 36, 2, "S"), ("CT_Office", 2, 50, "N"),
     ("CT_HighRise", 40, 40, "N")], z=[("plaza", 34, 19, 36, 18)]),
 "DT_B": dict(d="downtown", w=2, b=[("CT_Office", 2, 2, "S"), ("CT_Office", 40, 2, "S"), ("CT_Office", 2, 50, "N"),
     ("CT_Office", 40, 50, "N")], z=[("carpark", 2, 26, 68, 20)]),
 "DT_C": dict(d="downtown", w=2, b=[("CT_ShopRow", 0, 2, "S"), ("CT_ShopRow", 36, 2, "S"), ("CT_HighRise", 21, 21, "E"),
     ("CT_ShopRow", 0, 56, "N"), ("CT_ShopRow", 36, 56, "N")], z=[("plaza", 2, 20, 16, 32), ("plaza", 54, 20, 16, 32)]),
 "SB_A": dict(d="suburb", w=4, b=[("18_cottage", 2, 2, "S"), ("18_cottage", 29, 2, "S"), ("18_cottage", 55, 2, "S"),
     ("18_cottage", 15, 58, "N"), ("18_cottage", 42, 58, "N")], z=[("yards", 2, 18, 68, 36)]),
 "SB_B": dict(d="suburb", w=3, b=[("02_apartments", 4, 2, "S"), ("02_apartments", 50, 2, "S"), ("CT_CornerShop", 29, 2, "S"),
     ("02_apartments", 4, 59, "N"), ("02_apartments", 50, 59, "N")], z=[("park", 8, 20, 56, 34)]),
 "SB_C": dict(d="suburb", w=2, b=[("CT_CornerShop", 0, 0, "S"), ("18_cottage", 20, 2, "S"), ("18_cottage", 41, 2, "S"),
     ("02_apartments", 4, 59, "N"), ("18_cottage", 40, 58, "N")], z=[("yards", 2, 18, 68, 36)]),
 "SL_A": dict(d="slums", w=3, b=[("CT_Tenement", 0, 0, "S"), ("CT_Tenement", 26, 0, "S"), ("CT_Tenement", 52, 0, "S"),
     ("CT_ShackRow", 2, 30, "E"), ("CT_ShackRow", 46, 30, "W"), ("CT_Tenement", 0, 58, "N"), ("CT_Tenement", 52, 58, "N")],
     z=[("market", 20, 22, 22, 30)]),
 "SL_B": dict(d="slums", w=2, b=[("CT_ShackRow", 0, 2, "S"), ("CT_ShackRow", 30, 2, "S"),
     ("CT_Tenement", 4, 28, "W"), ("CT_Tenement", 48, 28, "E"), ("CT_ShackRow", 10, 62, "N"), ("CT_ShackRow", 40, 62, "N")],
     z=[("market", 26, 16, 20, 40)]),
 "IN_A": dict(d="industry", w=3, b=[("CT_Factory", 2, 2, "S"), ("16_refinery", 52, 4, "S"), ("01_warehouse", 2, 53, "N"),
     ("01_warehouse", 40, 53, "N")], z=[("yard", 50, 20, 20, 30)]),
 "IN_B": dict(d="industry", w=2, b=[("01_warehouse", 2, 2, "S"), ("01_warehouse", 40, 2, "S"), ("01_warehouse", 2, 53, "N"),
     ("01_warehouse", 40, 53, "N")], z=[("yard", 2, 22, 68, 28)]),
 "IN_C": dict(d="industry", w=2, b=[("08_workshop", 0, 2, "S"), ("16_refinery", 28, 2, "S"), ("09_power", 50, 2, "S"),
     ("CT_Factory", 14, 40, "N")], z=[("yard", 2, 22, 68, 14)]),
 "PT_A": dict(d="port", w=3, b=[("CT_ContainerYard", 0, 0, "S"), ("05_coldstore", 46, 2, "S"), ("05_coldstore", 46, 20, "E"),
     ("01_warehouse", 2, 53, "N"), ("01_warehouse", 40, 53, "N")], z=[]),
 "PT_B": dict(d="port", w=2, b=[("CT_ContainerYard", 0, 0, "S"), ("01_warehouse", 44, 2, "S"), ("CT_ContainerYard", 32, 40, "N"),
     ("05_coldstore", 4, 40, "N")], z=[]),
 "OS_A": dict(d="outskirts", w=3, b=[("18_cottage", 4, 4, "S"), ("15_barn", 30, 4, "S")], z=[("field", 4, 28, 64, 40)]),
 "OS_B": dict(d="outskirts", w=2, b=[("CT_ShackRow", 4, 4, "S"), ("CT_ShackRow", 40, 4, "S"), ("10_hydroponics", 4, 54, "N")],
     z=[("scrub", 30, 30, 40, 40)]),
 "OS_C": dict(d="outskirts", w=5, b=[], z=[("field", 2, 2, 68, 68)]),
 "DT_D": dict(d="downtown", w=1, b=[("CT_CarPark", 2, 2, "S"), ("CT_ShopRow", 36, 2, "S"), ("01_warehouse", 2, 53, "N"),
     ("CT_CarPark", 40, 50, "N")], z=[]),
}
```

## Landmark blocks (fixed, not picked)

| Block centre | Landmark | Plot on the lot | Notes |
|---|---|---|---|
| 450, 450 | City hall | town hall preset `19_townhall` (30 x 20) at the back of the lot, its plaza (72 x 46) in front with fountain, monument, 3 flagpoles, bandstand, benches, palms | the city's seat; same building as every town's hall, the plaza makes it civic |
| 550, 450 | Police station and clinic | `CT_Police` (40 x 30) and `06_clinic` (20 x 13) | police yard at the back with 2 patrol car wrecks as props |
| 550, 550 | Hospital | `CT_Hospital` (60 x 40) | ambulance bay facing the avenue |
| 450, 550 | Central plaza | zone: paved square, trees, kiosk props, statue (`TH_P_Monument`) | the "meet in the middle" spot; market on market days |
| 650, 650 | Megastructure (reserved) | empty, fenced building site: hoardings, site cabins, cranes | later phase (towns plan step 18) |
| 650, 150 | Star port | star port preset (70 x 60, PR 646) | reached from the docks |
| 350, 150 | Power plant | `CT_PowerPlant` (60 x 40) | 2 chimneys 40 m, transformer yard |
| 250, 650 and 350, 850 | Parks | zone: grass, paths, palms, pond, playground props, public toilet block (`CT_P_ToiletBlock`), kiosk (`CT_P_Kiosk`), playground (`CT_P_Playground`) | |
| 150, 850 | City gate | gatehouse preset 13 (24 x 11) across the main road in | where the world road enters |
| 770 to 830 | Interchange (reserved) | the 60 x 60 m where the two corridors cross; car parks only | |

## Elevated highways (reserved now, built later)

From the towns plan: the city is built at street level first. Two corridors run above the avenues x = 800 (deck
18 m) and y = 800 (deck 12 m), 28 m wide, with pillar spots every 40 m in the avenue median (49 spots in
`the_city.json`). Rules that keep them buildable later:
- nothing is placed in the median except planting at pillar spots (palms come out when the pillar goes in);
- lots beside a corridor sit 2 m further back (the grid rule above), so a 28 m deck over a 24 m avenue clears every
  building by at least 2 m;
- no landmark next to the interchange; its 60 x 60 m holds only car parks.

## Street dressing by district

All from the city roads kit (`RD_K_*`, `RD_S_*`, `RD_F_*`) plus the city props in `city-buildings.md`. Densities
are per 100 m of pavement, placed on the pavement's outer metre, never on a crossing or in front of a door.

| District | Lamps | Trees and planters | Bins and benches | Other |
|---|---|---|---|---|
| Downtown | 6 | 4 palms in grates | 4 bins, 2 benches | bus shelters every 200 m, kiosks, bike racks, bollards at plazas, a few lit shop signs (no brand names), CT_P_Billboard on some roofs |
| Suburbs | 4 | 6 street trees | 2 bins | letter boxes, low fences and hedges along lots, parked car wrecks 1 per 50 m |
| Slums | 2 (half broken) | 0 to 1 | burn barrels, crates | cable tangles between buildings (`CT_P_CableSpan`), washing lines, tarps, graffiti and posters (decals, later PCG) |
| Industry | 3 | 0 | skips | chain-link fences with gates round yards, pallets, drums, truck wrecks, pipe racks over alleys |
| Port | 3 | 0 | skips | container stacks spill onto the quay, bollards and fenders on the quay, quay cranes |
| Outskirts | 0 to 1 | roadside palms and scrub | none | farm fences, water tanks, a bus stop sign |

Ground grime (PCG later, towns plan step 19): cracks and puddles everywhere; oil stains in industry and port;
litter and posters in slums and downtown.

## People (background and full)

The city keeps 300 to 500 people (towns plan T7): full detail within about 150 m of the player, light background
mode elsewhere. Where they live and work, from the beds and work spots the templates bring:

| District | Lives here | Works here |
|---|---|---|
| Downtown | high-rise shells count 0 (no walkable flats in v1) | office workers, shop keepers, police, hospital staff, city hall |
| Suburbs | cottages 2 each, apartments 12 each | corner shops |
| Slums | tenements 16 each (4 walkable floors), shack rows 8 each | market traders |
| Industry and port | a few watchmen | factory, warehouse, dock and star port workers |
| Outskirts | cottages and shacks | farmers |

Background people walk the pavements between home and work (no pathing inside shells), and show at shop counters,
market stalls and the plazas.

## How the generator places it (city step 14)

1. Read the city layout file: grid, districts, templates, landmarks, corridors, budget, seed.
2. For each block: landmark if listed, else pick a template for its district (seeded), mirror at random, shift
   corridor-side lots 2 m back.
3. Count structures; past the budget, turn the outermost outskirts blocks into `OS_C`.
4. Lay roads (Boulevard and Road kinds), crossings and alleys with the city roads planner; dress the pavements by
   district.
5. Stamp each preset blueprint at its plot with its facing; make the zones (yards, plazas, parks, fields, markets).
6. Hand the plots to the town brain (T0 owner: the city's faction; T3 standing orders per district).

The check script used for this doc (`/mnt/project-files/city-specs/tools/`, not in the repo) does steps 1 to 3 and
draws the PNG; step 14 turns it into sim C++ with tests.
