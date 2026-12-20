# City districts: Lantern Bay (sneed 2026-12-20, second version)

The world has one city, **Lantern Bay**, a sci-fi colony city on a tropical coast. It fills its own 1 km map tile, and
the farm tiles round it make up its fringe. This doc says how it grew, what its districts are, and how the game lays it
out. The buildings and the kit are in `docs/design/city-buildings.md`; the Astra jobs are in `docs/plans/city-art-jobs.md`.

sneed, 20 December, on the first version (a square grid of 100 m blocks): *"this is rimworld and this is like a normal
city. it's a sci-fi colony and there will be farms etc outside the town and it's not a square block either or
necessarily a grid. something like night city … a city in the tropics on the ocean … think about what a rimworld city
would look like given the lore, how it develops."* This version replaces the grid. Only the old Lattice-era core is
planned on a grid; everything else grew along the coast, the river, the hill and the roads.

![Lantern Bay plan, seed 1234](img/city_plan_seed1234.png)

*Seed 1234 from the check script. Black = towers, dark grey = other buildings, yellow = landmarks. Districts by colour:
grey-violet Spires, sand Landing, brown Mouth and Stilts, pale green Old Town and Terraces, mid green Crown Heights,
blue-grey Riverport, khaki Saltmarsh Works, bright green farms. The brown line is the old Fray-era wall. Pink is the
elevated highway corridor kept free for later. North is up.*

## How Lantern Bay grew (the lore behind the map)

The map is the city's history, read from the water inwards. Every district belongs to one of four eras, and its
buildings show it.

1. **The Landing (Lattice era, about 5900).** A Lattice survey ship set down on a rocky point at the mouth of a big
   river, the best harbour on this coast. The survey crews built a landing field on the point, a relay mast, and a
   planned town of precast towers on a neat grid just inland: the **Spires**. They chose the spot because of the hill
   behind it: under it lies a buried **Sleeper** core, and the **Crown** (the hill) was the relay's heart. With the
   Lattice behind them the town was rich, clean and tall.
2. **The Hush (6312).** The Sleeper went quiet. Within a generation nobody could run the towers' lifts, air plants or
   power. People moved down into the lower floors; the upper floors were sealed, then stripped, then left to rot. That
   is why every tower today is a **shell above its third floor** (the game's shell storeys are the story, not just a
   shortcut). The vault in the Crown was sealed; people say the ground near it still hums, and attuned folk feel it.
3. **The Fray (6312 to about 6600).** The town shrank to the harbour and the old core and fed itself from the river
   valley. Refugees from the fallen inland built where they could: **stilt shacks** on the tide flats west of the
   point (**the Stilts**), packed tenements at the river mouth (**the Mouth**), terraces and row houses along the coast
   road and the north road (**Old Town**). Raids made them build a **wall** across the neck of land from the coast to the
   river, with a gate on the north road. Fields and homesteads spread up the valley **outside the wall**.
4. **The Reach (6600 to now, 6650).** Slow ships came back. The Fray Compact reopened the old landing field as a
   **star port**, and trade money flowed again: warehouses and quays on the far bank (**Riverport**), factories and a
   refinery on drained salt marsh further east (**Saltmarsh Works**), villas for the rich round the Crown's slopes
   (**Crown Heights**) and newer flats on the **Terraces** above the river. A new city hall stands in the Spires on the
   old survey plaza. The Compact plans an elevated highway down the valley and a megastructure in the core, but neither
   is built yet.

What this means on the ground: the oldest, tallest, most ruined buildings are in the middle; the poorest are on the
water; the richest are on the hill; the newest are industrial, on the far bank; the food is outside the wall.

## Geography (1 km tile, origin south-west, y north)

| Feature | Where | Notes |
|---|---|---|
| The sea | south and south-west, coast from (0, 420) round the point to (1000, 40) | the bay opens south |
| Landing Point | the rocky point at about (230, 200) | star port on its tip, the old relay mast beside it |
| The river | from the north-east corner (1000, 790) down to its mouth at (540, 70) | 28 m wide upstream, 80 m at the mouth; one bridge (Old Bridge) |
| The Crown | hill centred (420, 570), 95 m radius, about 30 m high | sealed Sleeper vault on top (a fenced ruin; later a dungeon or quest) |
| Old wall | from the west coast (0, 720) round to the river (790, 560) | Fray-era block and scrap wall with towers; North Gate on the North Road |
| Tide flats | west of the point, up to 40 m out | the Stilts stand on piles here |
| Salt marsh | east of the river, drained | flat, where the Works stand |

Levelling: the generator levels each plot as a town does (max 3 m cut), lets streets follow the ground, and keeps the
Crown as a real hill.

## Districts

| District | Era | Feel | Height | Buildings (presets) | About |
|---|---|---|---|---|---|
| **The Spires** (core) | Lattice, re-used | the dense old centre: a 100 m grid turned 20 degrees (the survey's axis), towers, arcades, plazas, the city hall | towers 36 to 66 m (shells above level 1) | high-rise, office, shop row, car park; city hall and plaza, megastructure site | 30 |
| **The Landing** | Lattice, reopened | star port, old warehouses, the relay mast ruin, docks on the point | up to 12 m | star port, warehouse, shop row, office | 5 |
| **The Mouth** | Fray | packed tenements and shacks at the river mouth, fish market on the shore | up to 21 m | tenement, shack row, shop row; fish market | 12 |
| **The Stilts** | Fray | stilt shacks on piles over the tide flats, boardwalks, boats | up to 6 m | stilt house, shack row, tenement on land | 14 |
| **Old Town** | Fray | crooked streets of row houses, flats and corner shops along the coast and north roads | up to 21 m | apartments, tenement, shop row, cottage, corner shop; police station | 60 |
| **Crown Heights** | Reach | villas and gardens on the Crown's slopes, a ring road, guards | up to 9 m | cottage (villa), apartments | 25 |
| **The Terraces** | Reach | newer flats above the river, the hospital | up to 9 m | apartments, cottage, corner shop, tenement; hospital | 13 |
| **Riverport** | Reach | quays, cranes, containers, cold stores on the far bank | up to 12 m (cranes 35 m) | warehouse, container yard, cold store | 12 |
| **Saltmarsh Works** | Reach | factories, refinery, power plant on drained marsh | up to 12 m (chimneys 40 m) | factory, warehouse, refinery, workshop; power plant | 36 |
| **The farms** (outside the wall) | all eras | paddies, plantations and homesteads up the valley | up to 9 m | cottage (homestead), barn, hydroponics barn; fields | 30 |

"About" = structures on seeds 42, 7, 99 and 1234 (232 to 246 in all). The generator's budget is **250**.

## Roads

Roads are hand-drawn polylines in the city's layout file (traced, like the town templates), not a grid:

| Road | Width (with pavements) | Runs |
|---|---|---|
| Coast Road | 16 m | west map edge along the coast to the Spires |
| North Road | 16 m | the world road in from the north, through the North Gate, down to the Spires |
| Landing Way | 20 m | the point to the Old Bridge along the old waterfront: the main street |
| Old Bridge | 14 m | across the river to Riverport |
| East Road | 16 m | Riverport through the Works to the east edge |
| Dock Road, Dock Link | 12 to 14 m | the quays |
| River Road | 14 m | up the west bank to the north-east corner |
| Crown Ring | 10 m | round the hill |
| Heights Lane, Old Town lanes, Terrace lanes, Mouth lanes, Works lanes | 8 to 12 m | the organic side streets |
| Boardwalk, Stilt Walk | 6 to 8 m | timber walkways over the flats (new road kind `Boardwalk`) |
| Spires streets | 12 m | the only grid: 100 m apart, turned 20 degrees, clipped to the Spires |
| Farm tracks | 8 m | gravel tracks out to the homesteads (`Track` kind) |

Road kinds: `Road` (10 m) and `Street` (7 m) from city roads PR 647, `Track` for farm tracks, plus two new data kinds,
`Boardwalk` (timber deck on piles, no kerbs) and `Boulevard` (Landing Way: two carriageways and a planted median).

## How the generator lays it out (city step 14)

1. **Geography** from the layout file: coast polygon, river line and widths, the Crown, the wall line, tide flats.
2. **Districts**: polygons in a fixed order (Landing, Spires, Stilts, Mouth, Riverport, Works, Heights, Terraces, Old
   Town, farms), each clipped to land and to what earlier ones took. The Stilts may reach 40 m out over the water.
3. **Roads**: lay the polylines with the city roads planner (junctions, crossings, pavements, kerbs).
4. **Landmarks** at fixed spots (table below).
5. **Frontage plots**: walk both sides of every road; at each step pick a preset by the district's weights, turn it to
   face the road, set it back by the district's setback, and keep it if it is inside its district, off roads, water
   (except stilt houses), the Crown top and the highway corridor, and at least 3 m from every other plot. Then skip
   ahead by the plot width plus the district's gap.
6. **Core fill**: in the Spires, try towers and offices on a 20 m lattice along the grid's axis inside the blocks.
7. **Budget**: past 250 structures, drop farm homesteads furthest from the wall first.
8. **Fields and yards**: what is left of the farms becomes fields (crops by biome), pens and orchards; Old Town and the
   Terraces get small yards and gardens behind plots.
9. Hand the plots to the town brain (T0 owner: Lantern Bay's faction; T3 orders per district).

| District | Preset weights | Gap along road | Setback |
|---|---|---|---|
| Spires | high-rise 6, office 3, shop row 2, car park 1 | 3-6 m | 2 m |
| Landing | shop row 4, warehouse 3, office 3 | 4-10 m | 3 m |
| Mouth | tenement 4, shack row 3, shop row 2 | 2-6 m | 2 m |
| Stilts | shack row 5, stilt house 4, tenement 2 | 2-5 m | 1 m |
| Old Town | apartments 4, tenement 3, shop row 2, cottage 2, corner shop 1 | 4-10 m | 3 m |
| Crown Heights | cottage 6, apartments 2 | 10-18 m | 6 m |
| Terraces | cottage 4, apartments 4, corner shop 1, tenement 1 | 6-14 m | 4 m |
| Riverport | warehouse 4, container yard 3, cold store 3 | 6-14 m | 4 m |
| Works | factory 4, warehouse 3, refinery 2, workshop 2 | 8-20 m | 6 m |
| Farms | cottage 4, barn 3, hydroponics 2 | 70-160 m | 10 m |

The check script that drew the picture and the counts is `/mnt/project-files/city-specs/tools/city2.py` (shapely; not in
the repo). It is the reference for step 14, which ports it to sim C++ with tests and the `Rng`.

## Landmarks

| Landmark | Preset | Centre (m) | Turn | Notes |
|---|---|---|---|---|
| Star port | star port (PR 646), 70 x 60 | 235, 230 | -15 | on Landing Point |
| Old relay mast | ruin, 12 x 12 | 180, 268 | 0 | Lattice relay mast, 40 m lattice tower, dead; climbable later |
| City hall and plaza | town hall `19_townhall` on a 60 x 46 m plaza | 455, 300 | 20 | on the old survey plaza in the Spires |
| Megastructure site | reserved, 50 x 50 | 560, 400 | 20 | fenced site: hoardings, cabins, tower crane |
| Police station | `CT_Police` | 300, 470 | 10 | Old Town edge, by the North Road |
| Hospital | `CT_Hospital` | 640, 560 | 45 | the Terraces, by the River Road |
| Power plant | `CT_PowerPlant` | 900, 260 | 8 | Saltmarsh Works |
| Fish market | market zone, 40 x 24 | 470, 120 | -20 | on the Mouth's shore, stalls and boats |
| Sleeper vault | ruin, 40 x 40 | 420, 570 | 0 | sealed, on top of the Crown |
| North Gate | gatehouse preset 13 | 258, 752 | -4 | where the North Road crosses the old wall |

## The fringe: farms round the city

Lantern Bay's own tile holds the city and the first farms outside the wall. The **8 world tiles round it** are its
fringe. When the player visits one, the map is made with fringe rules: mostly fields (rice paddies by the river,
plantations on slopes, pens), homesteads every 150 to 300 m along farm tracks (cottage, barn, hydroponics, water tank,
fences), a roadside hamlet where the world road crosses (4 to 8 buildings, a trade stall), and normal jungle beyond.
Fringe people belong to Lantern Bay's faction, so raiding a farm angers the city. Fringe tiles use the town planner
(towns step 2) with a "homestead" template; no new art.

## Elevated highway and megastructure (later)

From the towns plan: built at street level first. The Compact's highway will come down the river valley from the
north-east, on the west bank above the River Road, and stop at the Spires' edge (later it crosses into the core on a
viaduct). The corridor (28 m wide, pink) is kept free of buildings now; pillar spots every 40 m along it. The
megastructure goes on its reserved site in the Spires.

## Street dressing and people by district

All from the city roads kit (`RD_*`) and the city props (`city-buildings.md`).

| District | Dressing | People (who lives and works here) |
|---|---|---|
| Spires | lamps, palms in grates, bus shelters, kiosks, bollards at plazas, a few lit signs (no brands), billboards on roofs, Lattice-era plaques and dead info pillars | office and shop workers, city hall, guards; nobody lives in shells |
| Landing | bollards, cargo pallets, fuel bowsers, the mast's fence | star port crews, traders |
| Mouth and Stilts | cable tangles, washing lines, tarps, burn barrels, boats pulled up, nets, posters and graffiti (decals) | fishers, traders, the poor; tenements 16 beds, shacks 8, stilt houses 3 |
| Old Town | street trees, low walls, letter boxes, parked wrecks, market stalls at corners | most of the city's workers |
| Crown Heights | hedges, gates, guard posts, garden lamps | merchants and officials |
| Terraces | trees, benches, bus stop | families, hospital staff |
| Riverport and Works | chain-link, skips, pipe racks, truck wrecks, cranes, drums | dock and factory workers (few live here) |
| Farms | farm fences, water tanks, scarecrows, irrigation channels | farmers |

The city keeps 300 to 500 people (towns plan T7): full detail near the player, background mode elsewhere.
