# City districts: Thalassa, a vassal city of the Concord (sneed 2026-12-20, third version)

Built (2026-12-25): all nine districts of layout A, from lists: [city-estates.md](city-estates.md).

The world's big city is **Thalassa**: a sprawl-world city (RimWorld's urbworld) on a tropical coast, and one of the
**Seven Shores**, the seven vassal cities that the **Concord** (our Empire) holds on this planet. It is a megacity in
the Night City *kind* of layout: a dense tower core on the water, elevated highways looping round it and spoking out,
distinct districts each with its own look and people, a river splitting the port quarter off, rich hills, an
industrial belt, a drowned slum coast, and farms and wasteland outside the wall. Nothing is copied from any game's map,
names or art; only the kind of layout.

**sneed picked this layout (A) on 20 December.** The alternative, the city in a drowned crater
(`docs/design/city-layout-b.md`), is kept as an idea for later.

The buildings and the kit are in `docs/design/city-buildings.md`; the Astra jobs are in `docs/plans/city-art-jobs.md`;
the town hall (here the **Commons Hall**) in `docs/design/town-hall.md`.

sneed, 20 December, on the second version (Lantern Bay): *"that city isn't what I wanted. get chatgpt to do concept art
and try match night city's layout. the city should be an urbworld city, look up that kind of lore for rimworld. the
lore is that it's a vassal city among others to an interstellar imperial (spacers) ie rimworld royalty. layout then
concept art it. think carefully about all the structures etc it needs and utility etc."* This version replaces Lantern
Bay completely. Earlier, on the first version: farms outside, not a square block, tropical, on the ocean, high-rises.

![Thalassa atlas](img/thalassa_atlas.png)

*The atlas: 5 x 5 km, north up, 1 km world tiles A1 to E5 (yellow = the first three playable tiles). Orange =
elevated highways, dashed purple = maglev, brown line = outer wall, blue dots = the storm barrier's tidal turbines,
thin yellow = main power lines from the Sunhouse. Buildings shaded by height (black = 30+ storeys). Numbers are the
landmarks in the table below. Drawn by `/mnt/project-files/city-specs/thalassa/tools/thalassa.py` (shapely + PIL; not in
the repo), which is the reference for the generator.*

## The lore: what Thalassa is

**What RimWorld says** (rimworldwiki, Lore and Empire pages): urbworlds are planets covered by huge, crowded cities
(Avenna, Essalon, Euterpe and others are named; Euterpe kept an archive of the Ordo Historia). Backstories paint them as
places of street urchins, gangs, vat-grown workers and politicians, with a rich top and a vast poor bottom. The Empire
is a refugee society from the techno-feudal glitterworld Sophiamunda that fled with its fleet: a feudal ladder of
hereditary titles (freeholder up to stellarch, who governs a star system) under a distant emperor, Byzantine in flavour,
with an imperial church, attuned (psychic) nobles, grand ships and shuttles, and tribute. It trades only with people who
hold titles. Our names for all of this: **sprawl world**, **the Concord**, **resonance**, **attuned** (`naming.md`).

**Our story for Thalassa** (fits `lore.md`):
- **Lattice age.** This coast was a sprawl: seven cities, the **Seven Shores**, grew round seven buried **Sleeper**
  cores that the Lattice used as relay nodes. Thalassa's core lies under the headland now called the **Palatine**. The
  towers of the core (the **Lattice Spires**, 60 to 140 storeys) are from then: pale ceramic, a standard nobody can
  match now.
- **The Hush (6312) and the Fray.** Relays dead, the towers' lifts, air and power failed. People moved down: the upper
  floors were stripped and sealed (our shell storeys), the lower floors packed. Thalassa rotted like every sprawl world:
  gangs, guild bosses, water riots, a great flood that drowned the south-west quarter (the **Drowned Coast**). The guilds
  kept the docks, the **Sunhouse** fusion plant (half its reactors still run) and the water works going.
- **The Reach: the Concord comes (6604).** Concord ships arrived for the Sleeper cores: near a dreaming Sleeper,
  resonance is strong, and the Concord's attuned nobles draw their power from it. By treaty with the guilds and by
  force where that failed, the Concord took all seven cores in ten years. Each city became a **vassal city** under a
  **governor** who lives on top of the city's Sleeper, and the whole world answers to an **exarch** (our name
  for RimWorld's stellarch) who rules from the capital shore, **Basileia**, across the sea. Thalassa's governor is generated
  with the world (name, house and traits, like any titled pawn).
- **Thalassa now (6650).** About 2 million people. The governor and the Concord command hold the Palatine; the guilds run the
  city's business from the **Commons Hall** under the governor's charter; the **Watch** keeps order where it can. Every
  season the **tithe** goes up to the exarch: silver, goods, prisoners and attuned children for the Concord's choirs.
  The Concord brought back shields, shuttles and lumen medicine, for those with titles. The poor see the Palatine's
  domes lit over the bay and live under highways.

The other six cities (Basileia, Kyrene, Myra, Sardis, Tarsa, Phocaea; listed in `naming.md`) exist on the
world map as city sites with their own counts. They are built later by the same generator with other seeds and
weights (Basileia bigger, with the exarch's command seat); v1 shows them only on the world map and in dialogue (envoys,
caravans, tithe ships).

### What the lore means in play

| Thing | How it works in the game |
|---|---|
| Faction | Thalassa is its own faction under the Concord (`Concord` faction family): goodwill with Thalassa and with the Concord are linked (half of a change passes to the other) |
| Titles | RimWorld's royal titles (our names, `naming.md`) gate the city: anyone may enter the public districts; trading with Concord merchants, entering the Palatine and docking a shuttle need a title (RimWorld's rules: knight for caravans, baron for ships) |
| Tithe | RimWorld's royal tribute collector becomes the Concord's tithe collector: sells favour for goods; his shuttle flies from the Palatine field |
| Checkpoints | Palatine Gate and the core's checkpoints search visitors: contraband (drugs, guns in hand) is taken or fought over |
| Districts and danger | each district has a danger level for raids and ambushes: Palatine 0, Concord Core and Highgarden 1, Harbourside and Stacks 2, Furnace 2, Drowned Coast 3, Greenbelt camps 3 |
| Resonance | near the Palatine (within 1 km of the core) resonance powers gain focus faster (RimWorld anima/psychic idea, our numbers later) |
| Attacks on the city | attacking Thalassa makes the Concord hostile; the Concord answers with troopers and shuttles (RimWorld Empire raid rules) |

## Size and world tiles (changes the towns plan)

Thalassa is a **cluster of world tiles**, not one 1 km map: the city proper is about 4.3 x 4.8 km (tiles A1 to D5,
plus the wall line in column E), and the **Greenbelt** (farms, landfill, camps) fills column E and the tiles beyond.
Every tile is a normal 1 km map made by the city generator when the player visits it. From any city tile the rest of
the city shows as a **skyline** (far tiles drawn as merged low-detail meshes, HLOD), so it always reads as a megacity.

- **First playable tiles (v1):** **B3** (Palatine Gate, garrison edge, west core, Lumen Clinic, cable car), **C3**
  (heart of the core: Commons Hall on Commons Square, Guild Exchange and Central Station, Lattice Spires, the ring),
  **C4** (river mouth: Night Market, fish market, the North Bridge, edge of Harbourside). These three hold the most
  sneed wants to see: towers, the Concord, the night market, the highway, the water.
- **Later:** the other tiles in this order: D4/D5 Harbourside, B5/C5 North Arm docks, C2/C1 Stacks, A3 Palatine (needs
  the Governance set pieces), A1/A2/B1/B2 Drowned Coast, D1/D2 Furnace, D3 Highgarden, E column Greenbelt.
- **Structure budget:** up to 300 structures per tile (buildings, shells and big props; fences and road props don't
  count). Atlas counts: C3 about 160 footprints, C4 about 190, B3 about 120 (each footprint may be a preset or a shell
  tower), so every first tile fits.
- **People:** 300 to 500 simulated per tile near the player (towns plan T7 background mode for the rest).
- **Tile seams:** roads, highways, rivers and the coast cross tile edges at fixed points from the city layout file, so
  two neighbouring tiles always line up. Buildings never straddle an edge (plots crossing it are dropped).

## Geography

| Feature | Where (metres, origin south-west, y north) | Notes |
|---|---|---|
| Sapphire Sea | west and south | open ocean, coral shallows 50-120 m off the coast |
| Harbour Bay | 900-2450, 3250-4300 | the city's deep-water bay, closed by the storm barrier between the North Arm tip (900, 4100) and the Palatine headland (520, 3120) |
| Palatine headland | 380-1330, 2420-3500 | rocky hill 35 m high over the sea; the Sleeper core 120 m under it |
| Kessa River | in from the east at (5000, 2700), mouth at (2250, 3400) | 70 m wide, tidal, walled banks in the city; splits Harbourside from the core and Highgarden |
| Highgarden hills | 2600-4300, 1700-3000 | hills to 60 m; the reservoir (3600, 2150) in a valley behind a dam |
| The Lagoon | 300-2000, 300-1900 | shallow (1-3 m) lagoon behind a sand spit; the Drowned Coast stands in it |
| South coast | (1750, 620) to (5000, 150) | low, sandy; the Furnace's cooling water and the sewage outfall |
| Outer wall | (4300, 200) north to (3400, 5000) | Fray-era wall, patched by the Concord: 6 m, gates at the Landgate and Furnace Gate |

## Districts

| District | Tiles | Kind (layout role) | Built form | Heights | Who | Street grid |
|---|---|---|---|---|---|---|
| **The Palatine** | A3, B3 | the seat of power on a headland | Concord Governance: the governor's stepped command building with its link hall, roof gardens, garrison, chapel, shuttle field, shield pylon, sky guns; walls and one gate | stepped plates 3-5 storeys, sensor mast to 40 m | governor, staff, Concord troopers, attuned | formal axes, no through roads |
| **Concord Core** | B3, C3, B2, C2 | the dense tower core inside the Ring | Lattice super towers and arcologies on podiums, guild towers, Commons Square, Grand Bazaar, Tithe Court, Central Station | 12-60 storeys, 7 super towers 60-140 | guilds, clerks, shopkeepers, Watch; nobody lives in shells | 95 m blocks turned 20 degrees, broken by plazas |
| **Harbourside** | C4, D4, D5, C5 | the crowded port quarter across the river | tenement canyons, shop rows, Night Market lanes, fish market, Watch HQ, bonded warehouses on the quays | 3-16 storeys, packed | dockers, fishers, traders, gangs | 75 m blocks turned 35 degrees to the shore, alleys inside |
| **North Arm docks** | B5, C5 | the port | container port with quay cranes, the Tithe Docks, shipyard and dry dock, fuel jetty | sheds, cranes 50 m | dock crews, Concord customs | long quays, rail spurs |
| **Highgarden** | D3, D2 | the rich hills | guild villas on contour lanes, Envoys' Row (embassies of the six sister cities), botanic garden, reservoir and water works; private security | 2-4 storeys, a few 10-30 storey towers by the Ring | guild masters, envoys, Concord officials | winding lanes, gated |
| **The Stacks** | C1, C2, B2 | the housing belt | 100 x 60 m megablock arcologies, vertical farm towers, paste works, charity hospital, pit arena, shrine, schools, markets under the blocks | 15-40 storeys | most of the city's workers | 150 m superblocks turned -12 degrees |
| **The Furnace** | D1, D2, C1 | the industrial and utility belt | Sunhouse fusion plant, gas turbines and tank farm, smelter and foundry, chem works, sewage works, grid control | 1-4 storeys of sheds, stacks and towers to 80 m | shift workers, engineers | 160 m plots |
| **Drowned Coast** | A1, A2, B1, B2 | the drowned slum on the lagoon | flooded resort towers standing in the water, stilt town, canals, boat market, smugglers' wharf, broken sea wall | stilts 1 storey; towers 10-25 storeys, lower 3 flooded | the poor, outcasts, smugglers, gangs | canals and boardwalks |
| **Greenbelt** | column E and beyond | outside the wall | plantations, rice paddies by the river, farm hamlets with vertical farms, Scrap Mountain landfill, outcast camps, jungle | farms 1-2 storeys | farmers, scavengers, raiders | farm tracks |

## Transport

| Network | What | Where | Build notes |
|---|---|---|---|
| **Ring Expressway** | elevated 6-lane ring, deck 24 m wide, 10-14 m up, piers every 40 m | round Concord Core (about 1.3 x 1.5 km) | new road kind `Expressway` (deck on piers; streets run under it); interchanges where spokes meet it |
| **Coast Highway** | elevated 4-lane, 18 m | North Arm, across the storm barrier, past the Palatine, on a causeway along the lagoon, along the south coast to the Furnace Gate | on top of the storm barrier for 1.1 km |
| **Spokes** | elevated 4-lane, 18 m | East Spoke to the Landgate and the world road; South Spoke through the Stacks to the Furnace; North Bridge across the river to Harbourside and the docks; Harbour Road east to the farms | ramps down to street level every 400-600 m |
| **Maglev** | elevated twin track, 10 m deck, 12-16 m up | shuttle field to Central Station, the Stacks and the Sunhouse | stations 60 x 20 m on the deck; one train set crosses every few minutes (decoration in v1) |
| **Streets** | avenues 20 m, streets 12 m, lanes 8 m | per district table above | city roads PR 647 kinds plus `Expressway`, `Boulevard`, `Boardwalk` |
| **Cable car** | 2-cabin aerial line | Lumen Clinic to the Palatine (720 m) | nobles' route that skips the gate |
| **Water** | ferries and water taxis | bay, river, lagoon canals | boats moored at piers (props); ferry route as decoration |
| **Shuttles** | Concord shuttles | Palatine field (4 pads) | RimWorld Empire shuttle visits land here |
| **Checkpoints** | barriers, scanners, troopers | Palatine Gate; Ring ramps into the core; Landgate; Furnace Gate | gatehouse preset grown into `CT_Checkpoint` |

## Utilities and services (what the city needs to work)

Every system has a real building on the map, a line on the atlas or both, so a visitor sees how the city runs and a
raider can hit it. Systems are simulated per tile only as far as they show (see "Game effect").

| System | Buildings and lines | Where | Game effect |
|---|---|---|---|
| **Power** | Sunhouse fusion plant (Lattice, 2 of 6 reactors running); gas turbines + tank farm; tidal turbines in the storm barrier; rooftop solar on the Stacks; grid control; substations every 300-500 m; pylons along the highways; cable tangles in the slums | Furnace, barrier, every district | a substation per tile powers its buildings; break it and the tile blacks out (lights off, doors stuck, shops shut) until the city repairs it |
| **Water** | reservoir and dam in Highgarden; desalination plant on the Palatine's south shore; water works by the botanic garden; pumping stations; water towers on tenements; mains along the avenues; standpipes in the slums | Highgarden, Palatine, every district | water towers and standpipes are water sources for pawns; poisoning the reservoir is a later quest hook |
| **Sewage and storm water** | sewage works + sea outfall on the south coast; storm drains and grates on every street (monsoon); the storm barrier and sea walls against surges; pumping stations on the lagoon | Furnace coast, barrier, Drowned Coast | floods in storms on the Drowned Coast and river banks (flood PR 633 / river PR 678 rules) |
| **Waste** | Scrap Mountain landfill outside the wall; incinerator in the Furnace; skips and bin rooms; salvage yards | Greenbelt, Furnace, everywhere | scavenging spots for steel and components |
| **Food** | plantations and rice paddies (Greenbelt); vertical farm towers (Stacks, Greenbelt); paste works (RimWorld nutrient paste, vat protein); fishing fleet + fish market; Grand Bazaar and Night Market; cold stores at the docks | Greenbelt, Stacks, Harbourside | markets are real traders with real stock (towns T5) |
| **Transport** | see Transport | | |
| **Trade and logistics** | container port, quay cranes, bonded warehouses, Tithe Docks, fuel jetty, truck depots | North Arm, Harbourside | trade ships and caravans spawn here |
| **Comms** | broadcast towers on super towers; the Concord's relay mast on the Palatine (talks to Basileia and orbit); the dead Lattice relay mast in the core | Palatine, core | a quest hook for "Wake a Sleeper" (lore ending) |
| **Law and order** | Watch HQ and Watch posts (one per tile), Tithe Court and magistrates, the Oubliette (prison under the Tithe Court), checkpoints | core, Harbourside, every tile | Watch patrols react to crimes; prisoners can be bought or freed |
| **Fire** | fire stations (one per 2 tiles), hydrants, fire stairs on every tall building | every district | city firefighters put out fires (town brain T6 duty) |
| **Medical** | Lumen Clinic (lumen medicine, titled only); charity hospital (Stacks); street clinics | core, Stacks | healing for pay; the Lumen Clinic sells lumen medicine and implants to titled visitors |
| **Defence** | Concord garrison and armoury; shield pylon (low shield over the Palatine); sky guns (anti-shuttle); outer wall with towers and gates; Watch armoury | Palatine, wall | big raids on the city meet troopers; the wall stops Greenbelt raiders and Chitinid swarms |
| **Faith and learning** | Chapel of Resonance (the Concord's church and school of the attuned); Shrine of the Sleeper (the city's old creed); schools under the megablocks; the Ordo-like archive in the Guild Exchange (later) | Palatine, Stacks, core | creeds and rituals later |
| **Death** | crematorium and reclamation (bodies are rendered, as on any sprawl world); a small walled cemetery for the rich in Highgarden | Stacks edge, Highgarden | |
| **Leisure and vice** | pit arena, night market bars, bathhouses on the lagoon, gambling dens in flooded towers | Stacks, Harbourside, Drowned Coast | recreation for visiting pawns; fight quests at the arena |

## Landmarks

Positions are atlas metres; presets and set pieces are in `city-buildings.md` (new ones marked new).

| # | Landmark | Centre | Tile | Building |
|---|---|---|---|---|
| 1 | Concord Governance and Link Hall | 850, 2850 | A3 | `CT_Palace` (new set piece) |
| 2 | Sleeper Vault gate (under Governance) | 760, 2740 | A3 | `CT_P_VaultGate` |
| 3 | Concord shuttle field | 880, 3240 | A4 | 4 x `CT_ShuttlePad` (new) |
| 4 | Garrison and armoury | 1120, 2600 | B3 | `CT_Garrison` (new) |
| 5 | Chapel of Resonance | 630, 2660 | A3 | `CT_Chapel` (new) |
| 6 | Palatine Gate | 1290, 2700 | B3 | `CT_Checkpoint` (new, large) |
| 7 | Shield pylon and sky guns | 560, 2980 | A3 | `CT_ShieldPylon` (new) |
| 8 | Commons Hall on Commons Square | 1850, 2350 | B3 | `19_townhall` on a 70 x 50 m square |
| 9 | Lattice Spires (7 super towers) | 2050, 2800 | C3 | `CT_SuperTower` (new) |
| 10 | Guild Exchange and Central Station | 2000, 2560 | C3 | `CT_SuperTower` + `CT_MaglevStation` (new) |
| 11 | Tithe Court, magistrates, the Oubliette | 1580, 2150 | B3 | `CT_TitheCourt` (new) |
| 12 | Grand Bazaar | 1700, 1980 | B2 | market zone 80 x 50 under a canopy |
| 13 | Lumen Clinic | 1500, 2650 | B3 | `CT_Hospital` (lumen fit-out) + cable car station |
| 14 | Dead Lattice relay mast | 2350, 3050 | C4 | `CT_P_RelayMast` |
| 15 | Night Market | 2750, 3700 | C4 | market lanes (`CT_P_MarketStall`, tarps, cable spans) |
| 16 | Tithe Docks and bonded stores | 2420, 4050 | C5 | warehouses + `CT_ContainerYard` |
| 17 | Container port | 1800, 4330 | B5 | `CT_ContainerYard` x 4, quay cranes |
| 18 | Shipyard and dry dock | 1100, 4230 | B5 | later |
| 19 | Fish market and fleet | 2560, 3560 | C4 | market zone 40 x 24 + boats |
| 20 | Storm barrier (Coast Highway on top) | 700, 3620 | A4 | `CT_BarrierSegment` (new) |
| 21 | Desalination plant | 640, 2480 | A3 | `CT_Desal` (new, later) |
| 22 | Watch HQ | 3100, 3880 | D4 | `CT_Police` (large variant) |
| 23 | Tenement canyons | 3300, 4250 | D5 | district fill |
| 24 | Guild villas | 3300, 2600 | D3 | cottage 18 grown into `CT_Villa` (new) |
| 25 | Envoys' Row | 2850, 2280 | C3/D3 | `CT_Villa` + flags of the six cities |
| 26 | Reservoir and dam | 3600, 2150 | D3 | terrain + dam set piece (later) |
| 27 | Botanic garden and water works | 3050, 1980 | D2 | glass houses (PR 636) + `CT_PumpStation` (new) |
| 28 | Landgate | 4250, 2300 | E3 | `CT_Checkpoint` in the wall |
| 29 | Megablock arcologies | 2150, 1250 | C2 | `CT_Megablock` (new) |
| 30 | Paste works | 2450, 1350 | C2 | `CT_PasteWorks` (new) |
| 31 | Vertical farm towers | 1900, 1050 | B2/C2 | `CT_VertFarm` (new) |
| 32 | Charity hospital | 1700, 1450 | B2 | `CT_Hospital` |
| 33 | Pit arena | 2250, 800 | C1 | `CT_Arena` (new, later) |
| 34 | Shrine of the Sleeper | 1600, 1720 | B2 | `CT_Shrine` (new, later) |
| 35 | Crematorium and reclamation | 2650, 1600 | C2 | later |
| 36 | Sunhouse fusion plant | 3300, 700 | D1 | `CT_Sunhouse` (new, skyline only in v1) |
| 37 | Gas turbines and tank farm | 3800, 520 | D1 | `CT_PowerPlant` + tanks |
| 38 | Smelter and foundry | 3050, 1100 | D2 | `CT_Factory` large |
| 39 | Chem works | 3700, 1250 | D2 | refinery 16 + tanks |
| 40 | Sewage works and outfall | 2700, 520 | C1 | later |
| 41 | Grid control and substations | 3550, 1450 | D2 | `CT_Substation` (new) |
| 42 | Furnace Gate | 4280, 330 | E1 | `CT_Checkpoint` |
| 43 | Flooded resort towers | 750, 950 | A1 | `CT_HighRise` with flooded lower floors |
| 44 | Stilt town | 1250, 850 | B1 | `CT_Stilt` |
| 45 | Boat market on the canals | 1100, 1350 | B2 | market on boardwalks |
| 46 | Smugglers' wharf | 620, 600 | A1 | later |
| 47 | Broken sea wall | 1000, 1700 | B2 | `CT_W_FrayWall` + breaches |
| 48-52 | Plantations, rice paddies, Scrap Mountain, farm hamlets, outcast camps | column E | E1-E5 | fringe rules (below) |

## How the generator lays it out (towns step 14, now per tile)

1. **City layout file** (`data/cities/thalassa.json`, written in step 14 from the check script): coast, river,
   lagoon, hills (height field), district polygons, highway and maglev polylines, wall line, landmark list, tile seam
   points. One file for the whole city; a tile reads only what touches it plus a 200 m margin.
2. **Terrain**: land, water, hills, river banks walled in the city; the Palatine rock.
3. **Elevated layer first**: highway decks, ramps, maglev, piers every 40 m; nothing may be placed on a pier spot,
   and only roads, car parks, markets and shacks may go under a deck.
4. **Landmarks** at fixed spots.
5. **Streets per district**: the district's grid (spacing, turn) clipped to the district, then bent by up to 8 m per
   300 m with seeded noise so lines are never ruler-straight; Highgarden gets contour lanes; Drowned Coast gets canals
   and boardwalks; the Palatine only its axes.
6. **Block fill**: per block, place presets or shell towers by the district weights (table below), largest first,
   frontage to the street, 3 m apart, until the block's fill rate is reached; leftover becomes yards, car parks or
   courtyards.
7. **Utilities pass**: a substation and a Watch post per tile, water towers on every third tenement roof, standpipes
   in slums, hydrants every 80 m, pylons along highways, cable spans between slum buildings.
8. **Budget**: past 300 structures per tile, drop the smallest fill buildings furthest from the tile's centre.
9. **Skyline**: tiles round the visited one are drawn as merged far meshes from the same layout (no sim).
10. Hand plots to the town brain (T0 owner Thalassa; T3 orders per district).

| District | Weights (presets and shells) | Fill | Storeys (shell range) |
|---|---|---|---|
| Concord Core | super tower 1 (fixed spots), high-rise 6, office 4, shop row 2, car park 1 | 0.8 | 12-60 |
| Harbourside | tenement 6, shop row 3, corner shop 2, warehouse 1, high-rise 1 | 0.85 | 3-16 |
| North Arm docks | container yard 4, warehouse 4, cold store 2, factory 1 | 0.6 | 1-3 |
| Highgarden | villa 6, apartments 2, high-rise 1 (by the Ring only) | 0.3 | 2-30 |
| The Stacks | megablock 3, vertical farm 1, tenement 3, shop row 2, school (apartments plan) 1 | 0.7 | 15-40 |
| The Furnace | factory 4, warehouse 3, refinery 2, power plant 1, substation 1 | 0.55 | 1-4 |
| Drowned Coast | stilt house 6, shack row 4, flooded high-rise 1 | 0.5 | 1, towers 10-25 |
| Greenbelt | fringe rules | | |

## The Greenbelt (outside the wall)

The E column and the tiles beyond are the city's fringe: plantations (sugar, fruit, coffee) on slopes, rice paddies
along the river, farm hamlets of 4-8 buildings with a vertical farm tower, Scrap Mountain (a landfill hill of city
waste with scavengers), outcast camps (shacks, burn barrels; hostile or neutral) and jungle. Farm people belong to
Thalassa. Fringe tiles use the town planner with a "homestead" template, as in the earlier plan.

## Street dressing and people by district

| District | Dressing | People |
|---|---|---|
| Palatine | gravel walks, clipped hedges, fountains, Concord banners, statues of past counts, guard posts, floodlights on the domes | court, troopers in armour, attuned, servants |
| Concord Core | palms in grates, kiosks, info pillars (dead Lattice ones and new ones), lit signs at night (generic, a few), billboards on podiums, bus shelters, steam from grates, cable car pylons | guild clerks, shoppers, Watch, beggars at the Ring's feet |
| Harbourside | cable tangles, tarps, washing, shop shutters, market stalls, lanterns over the Night Market lanes, graffiti decals, fish crates, nets | dockers, fishers, stall keepers, gangs |
| North Arm | containers, quay cranes, bollards, fuel pipes, rail spurs, Concord customs posts | dock crews, customs |
| Highgarden | hedges, gates, garden lamps, security posts, flags at Envoys' Row | rich families, envoys, private guards |
| The Stacks | market under the blocks, laundry between towers, water tanks, solar on roofs, paste queues, kids' murals (decals), shrines | workers and families |
| The Furnace | pipe racks, chain-link, steam, chimneys, pylons, tank farms, trucks | shift workers |
| Drowned Coast | boardwalks, boats, nets, rafts, stilt shacks, half-sunk cars, lanterns, flooded lobbies | the poor, smugglers |

## Who lives here

sneed 2027-01-01: Thalassa is mostly human, and the other races live there too. One rule, `races` in `data/defs/Rules/CityRules.json`, read by `cityRaces` and
`cityRace` (`CityGround.cpp`) and used wherever somebody of the city is made (`TradeSystem::readTownKind`): the street crowd, those who work and live in the rooms,
the garrison, its recruits, the pit's fighters, the market's guards and the people for sale.

| District | Human | Seen more often there |
|---|---|---|
| Palatine | 92 % | |
| Highgarden | 88 % | |
| Greenbelt | 84 % | wolf-kin, Frostkin |
| Crown Centre | 80 % | |
| The square with the Night Market (`harbourside`) | 74 % | fox-kin, cat-strain |
| The Stacks | 74 % | Ashborn, Delvers |
| The Furnace | 72 % | Impids, Delvers, Ashborn |
| The Lanterns | 72 % | drow, cat-strain |
| Drowned Coast | 70 % | lizard-kin, Serpentrix |
| The docks | 66 % | Orcoids, wolf-kin |

- All ten together: about 77 % human. Each person is drawn by themselves, so a visit can be a few percent off.
- **Another race needs nothing here.** Every Lineages def that isn't the plain human is among the others with weight 1. `weights` changes one everywhere (0 keeps it
  out), `moreByDistrict` multiplies it in one district. Winged people are rarer; a harpy is the rarest, since her people live in nests.
- **Who keeps their own:** a pawn kind or a town's faction with a `lineage`, and everybody the story names. The Concord's visitors, traders and troops elsewhere
  stay human. The children are scenery and plain humans.
- **Bodies:** a race is the pawn's own body with a shape on it, so its clothes, armour, seats and beds are the ones everybody has (races.md, kin.md). Hips are laid on a
  seat by the person's own height. Most of these people draw one skinned piece more than a human (ears, tail, horns or wings).
- People of the city in an older save keep the race they had; new ones follow the rule.

## Stalls of the other races

sneed 2027-01-01. Eight stalls by Astra (`RS_Orc_`, `RS_Drow_`, `RS_Cat_`, `RS_Lizard_`) and six sets of loose goods (`RS_Goods_`), placed by lists in `data/city/districts.json`, none by hand:

| Where | Which |
|---|---|
| The docks | orc breaker's yard goods, orc smokehouse |
| The Lanterns | drow lamps and mushrooms, cat people's ropes and cloth |
| Drowned Coast | lizard-kin rice, warm stones |
| The Stacks, the Furnace | a few, mixed |
| The night market (`harbourside`) | no room at its kerbs; about one market counter in seven has another race's goods (`marketTraders`) |

- **Who keeps it**: `keepers` says for each piece its race, where its keeper stands, where its lamp hangs and its pot steams, and its hours. Any list that places the piece (`dressPut`) gets all
  that with it. Another race's stall is a model, a row there (`rs_set.py` prints it) and a line in a list.
- **The keeper is of that race**, always: `CityLife::keepers` makes up to `keepers` (8, `CityLifeRules.json`) people for the nearest stalls, on top of the city's other people. They move on to a
  stall of their own race near the player like the people of the rooms do, walk about when it is shut (1 to 8 in the morning), and a dead one is replaced the next morning.
  The older stalls stay open to anybody.
- **Nothing gives way to them**: they come last in every list and after all else in the tidy pass (`CityDistrictTidy`), so a place without room has no stall. A test compares every other piece.
- They break like the other stalls (`breaking.json`). Coloured glass is `clear_glass` with `solid`, its share of colour.

## Concept art (ChatGPT in sneed's Chrome)

Made 20 December: pictures 1, 2 and 4 below plus layout B's, side by side in `city-layout-b.md` (chat "THALASSA
Concept Art"; troopers in white armour in picture 2 read too much like a famous film's and must not be used as a
reference; the night market's blue-and-gold tithe officer is the Concord look). The rest are made with the build (towns step 13).

Made after this layout, the way the 18 presets were done (one chat, one style). Pictures go to
`/mnt/project-files/city-specs/thalassa/concepts/` and the PC's `Rim3D_Codex\_presets\_src\concepts\` for the Astra jobs.
Style line used in every prompt: *"Photoreal concept art for a sci-fi colony game set in 6650 on a tropical ocean
world. A worn megacity: pale ceramic Lattice-era super towers with dark stripped upper floors and vines, patched
concrete and scrap below, cables everywhere, palms, monsoon light; the ruling Concord's buildings are white stone and
gold with domes and banners, clean and guarded. No real brands, no text, not a copy of any existing game or film."*

1. **Aerial of the whole city** from the south-west over the sea at dusk, matching the atlas: Palatine headland with
   domes on the left, the tower core behind the Ring Expressway, the bay and port to the north, Highgarden hills to the
   east, the Stacks and the Furnace's stacks to the south, the Drowned Coast's flooded towers in the lagoon in front.
2. **Concord Core street level**: under the Ring Expressway, towers rising, Commons Square with the Commons Hall.
3. **The Palatine**: Governance, its link hall and mast, garrison, shuttle on a pad, shield shimmer, the gate checkpoint.
4. **Harbourside Night Market** at night: lanes of stalls, lanterns, cable tangles, the North Bridge above.
5. **The Stacks**: megablock arcologies with a market under them, vertical farm towers, the maglev passing.
6. **Drowned Coast**: stilt town and flooded resort towers in the lagoon, boats, the causeway highway behind.
7. **The Furnace**: Sunhouse domes, gas turbines, chimneys, pylons marching to the city.
8. **Utilities sheet**: substation, water tower, pump station, desal plant, storm barrier with turbines, checkpoint.
