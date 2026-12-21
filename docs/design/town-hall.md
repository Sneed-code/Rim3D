# Town hall (preset 19, sneed 2026-12-20)

Every town has one big town hall in the middle, on its square (towns brief D6: a new, bigger building, not the
19 x 11 m Colony HQ). It is the town's seat: where the leader lives and works, where the town's silver is kept,
where the council meets, and where the bell rings the shifts and the alarm. This doc is build-ready: the floor
plan below passes `tools/presets/layout.py` (checked 2026-12-20 with the additions listed here), and the art jobs
are in `docs/plans/city-art-jobs.md` (jobs TH_1 to TH_4).

It is a 19th preset in the Frontier Tropical style (`docs/design/preset-buildings.md`): the same plinth, walls,
roof, doors and props, plus 22 new `TH_` pieces that make it read as civic: arched windows, a grand door, a vault
door, terrazzo floors, a clock and bell cupola, council furniture and the square's fountain and monument. The city
hall in the city uses this same building on a bigger plaza (`docs/design/city-buildings.md`).

The trial town (`towns/plan/layouts/modern_town_a.json`) already has the plot: `townhall`, rect 105,128 30 x 20 m,
facing S onto the square (rect 92,76 56 x 46 m). Rename its preset from `town_hall_modern` to `19_townhall`.

![Town hall plan](img/townhall_plan.png)

## Size and shape

| | |
|---|---|
| Footprint | 30 x 20 cells (1 m) with steps; the building is 26 x 14 m on the 0.5 m plinth, the tower 8 x 8 m sticks out 2 m at the front |
| Levels | 0 ground, 1 first floor (3 m), 2 tower clock room (6 m) |
| Heights | eaves 6 m, main roof ridge about 8.5 m, tower walls to 9 m, tower roof and cupola to about 14.5 m |
| Roofs | three corrugated FT roofs at level 2 (west wing, east wing, centre back over the chamber), tower hipped roof at level 3 with the cupola on it |
| Parts | 981 placed pieces, 66 kinds (layout.py count) |
| Front | south: steps up to the grand double door in the tower base |

## Rooms

| Level | Room | Size (inside) | What it is for | Key furniture |
|---|---|---|---|---|
| 0 | Foyer | 6 x 6 in the tower base | entrance, reception, stair up | reception desk, notice board, founder bust, stair |
| 0 | Records office | 8 x 4 (L-shape) | town records, deeds, research notes | 2 records shelves (storage, shows stored books), desk, 2 file cabinets |
| 0 | Washroom | 2 x 2 | public toilet | toilet, basin |
| 0 | Guard room | 8 x 4 | the on-duty guards; side door to the street | guard desk, CCTV, weapon rack, 2 lockers, table and 2 chairs |
| 0 | Council chamber | 14 x 7, double height (6 m) | meetings, trials, speeches; the leader's dais | council table (6 x 2) with 12 chairs, leader's seat and lectern on a 0.25 m dais, 4 public benches, 4 banners, 2 chandeliers, portrait; rear door to the back yard |
| 0 | Treasury vault | 4 x 7, heavy walls | the town's silver and valuables (T5 trade pays from here) | 2 vault shelves (storage), 2 safes; round vault door |
| 0 | Armoury | 4 x 7, heavy walls | town guard weapons and armour | 2 gun racks, 3 armour stands, 2 ammo crates; steel door from the guard room |
| 1 | Leader's office | 8 x 4 | the leader's work spot | leader's desk, office chair, 2 bookcases, 2 armchairs, portrait, plant |
| 1 | Meeting room | 6 x 6 in the tower | small meetings; glass wall looks down into the chamber | town model table, 3 chairs, ladder up |
| 1 | Guard quarters | 8 x 4 | 3 guards sleep here (6 with bunks) | 3 bunks, 2 lockers, footlocker |
| 1 | Leader's bedroom | 4 x 3 | the leader's (and partner's) bed | double bed, wardrobe, end table |
| 1 | Leader's bathroom | 4 x 3 | | shower, basin, toilet |
| 1 | Kitchen | 4 x 7 | the household's meals | kitchenette, fridge, table and 2 chairs |
| 2 | Clock room | 6 x 6 in the tower | the clock works and a lookout | turret clock works, searchlight; 4 windows each way |

Beds: leader 2 (double), guards 6 (3 bunks). Ceiling lights and fans are placed by layout.py as usual.

## How it plays (sim notes for the town phases)

- **Seat of the town (T0).** The preset's def carries `settlement.seat: true`. The town's leader owns the double
  bed. If the hall is destroyed the town gets the "seat lost" thought, and its rebuild plan (preset-buildings
  "rebuild plans") goes first in T9.
- **Silver (T5).** The vault shelves have the stockpile filter Silver, Gold, Jade, Jewellery and are the trader's
  till. What you pay goes in here, what they pay comes from here. Raiding the vault steals the town's money.
- **Records.** The records shelves have the filter Books, Tech prints. Nothing else needs them yet.
- **Bell (T4, T6).** The cupola's bell rings at shift changes (`TH_Bell_Hour`, 6 am, noon, 6 pm by default, from
  the town's timetable) and rings fast while the town is on alarm (`TH_Bell_Alarm`), heard 300 m away. Guards
  on alarm man the clock room (searchlight) and the guard room.
- **Clock.** The four clock faces show the game time (Unreal turns the hands from the sim's time of day; nothing
  stored).
- **Council chamber.** Gathering spot for the town's social events and the leader's speeches (later). The dais is
  stage floor (`P`).
- **Defence.** Heavy walls (`h`) round the vault and armoury make them the last stand. The guard room has a side
  door to the street, so guards can get out without going through the foyer.

## The square

The hall faces its square. In the trial town that is 56 x 46 m (`modern_town_a.json` zone `square`). The town
planner (towns step 2) dresses it from this list, mirrored with the town:

| Thing | Piece | Where |
|---|---|---|
| Paving | `Flagstone` floor, RD paver edging (city roads) | whole square |
| Fountain | `TH_P_Fountain` (4 x 4) | centre of the square, on the hall's axis |
| Crash monument | `TH_P_Monument` (2 x 2) | 10 m in front of the fountain, facing the hall |
| Flagpoles | 3 x `FT_P_Flagpole` | in a row 3 m in front of the hall steps, 6 m apart |
| Bandstand | `TH_P_Bandstand` (6 x 6) | one side of the square (west if room); optional |
| Benches | street benches from the city roads kit | round the fountain, 8 |
| Lamps | street lamps from the city roads kit | every 12 m round the edge |
| Palms | game's palm trees in planters | corners, 4 to 6 |
| Market stalls | `FT_P_ProduceStall` | 4 to 8 along one side; stocked on market day (T5) |
| Notice board | `TH_P_NoticeBoard` on a post (free-standing variant) | by the hall steps |

## New pieces (add to `tools/presets/kit.py`)

All of them follow the FT kit rules: game def they copy (`base`) for behaviour, material class for hit points,
chunks and sounds, `Slot` sockets on storage, separate moving parts. `TH_F_Terrazzo` is made in the FT_Base
material library run; the rest are in the TH jobs. The square pieces (fountain, monument, bandstand) are not in the
plan; the town planner places them.

```python
# Town Hall pieces (TH_), appended to tools/presets/kit.py by the build thread. Everything else is the FT kit.
TS, TP = "TH_Shell", "TH_Props"
P("TH_W_Arch", TS, "wall", (1, 1), "Wall", "block", "arched window wall",
  "Civic version of FT_W_Block_A: same 0.5 m plinth band and render, with a tall round-arched window (0.6-2.7 m, "
  "0.9 m wide), keystone and moulded sill in pale precast concrete, sage-green steel frame with 3 x 4 glazing bars, "
  "teak louvre shutters each side hinged open (separate objects <Piece>_ShutterL/_ShutterR), pane <Piece>_Glass.",
  char="W", parts=["Glass", "ShutterL", "ShutterR"])
P("TH_D_Grand", TS, "door", (1, 1), "Door", "timber", "grand door leaf",
  "One leaf of the town hall's 2 m double front door: 1.0 x 2.6 m panelled teak leaf with brass kick plate and a "
  "long pull handle, half of a round-headed precast surround with a fanlight; two cells side by side make the pair "
  "(the east cell is mirrored). Leaf hinges at the outer jamb, swings in.", char="N", parts=["Leaf"], motion="hinge")
P("TH_D_Vault", TS, "door", (1, 1), "Door", "steel", "vault door",
  "Round 1.0 m strongroom door in a heavy square frame set in FT_W_Heavy: spoked wheel handle, dial, 6 locking bolts "
  "that slide (separate <Piece>_Bolts), hinge pin; brushed steel with paint wear.", char="J", parts=["Leaf", "Bolts"],
  motion="hinge")
P("TH_F_Terrazzo", "FT_Base", "terrain", (1, 1), None, "concrete", "terrazzo floor",
  "Floor style: polished terrazzo (cream with grey and teak-red chips), brass divider strips on a 1 m grid, worn "
  "dull paths at doors.", char="M")
P("TH_RF_Belfry", TS, "roofFitting", (4, 4), None, "timber", "clock and bell cupola",
  "Sits on the tower's hipped roof: a 4 x 4 m, 5 m tall open timber-and-steel cupola, four sage-green posts, "
  "corrugated pyramid cap with a finial and weather vane (<Piece>_Vane spins), a 1.6 m clock face on each side "
  "(white enamel, black numerals, hands <Piece>_HourN/E/S/W and _MinN/E/S/W turn), a 0.9 m bronze bell on a yoke "
  "(<Piece>_Bell swings).", parts=["Vane", "Bell", "HourN", "HourE", "HourS", "HourW", "MinN", "MinE", "MinS", "MinW"],
  loop="TH_Clock_Tick")
P("TH_P_CouncilTable", TP, "prop", (6, 2), "Table2x4", "timber", "council table",
  "6 x 2 m boat-shaped teak council table on two steel trestle bases, inlaid town map in the middle, cable grommets, "
  "water jugs and papers (static).")
P("TH_P_CouncilChair", TP, "prop", (1, 1), "DiningChair", "timber", "council chair",
  "High-backed teak chair with a woven rattan seat, armrests.")
P("TH_P_LeaderSeat", TP, "prop", (2, 1), "Armchair", "timber", "leader's seat",
  "Wide carved teak chair of office on the dais, tall back with the faction emblem panel (emblem is a decal slot), "
  "red cushion, side table built in.")
P("TH_P_Lectern", TP, "prop", (1, 1), None, "timber", "lectern",
  "Speaker's lectern: teak, slanted top, gooseneck microphone, cable.")
P("TH_P_PublicBench", TP, "prop", (3, 1), "Bench", "timber", "public bench",
  "Gallery pew: 3 m teak bench with back, steel ends, numbered brass plates.")
P("TH_P_Banner", TP, "prop", (1, 1), None, "fabric", "faction banner",
  "Wall-hung 0.9 x 2.4 m cloth banner on a teak rod, faction colours and emblem decal slot; cloth part "
  "<Piece>_Cloth sways.", wall=True, parts=["Cloth"])
P("TH_P_Chandelier", TP, "prop", (1, 1), None, "steel", "chandelier",
  "Hangs from the ceiling: industrial ring chandelier, sage-green steel ring 1.2 m with 8 caged bulbs, chains.",
  ceiling=True)
P("TH_P_RecordsShelf", TP, "prop", (2, 1), "Shelf", "steel", "records shelf",
  "Rolling archive shelving 2 x 0.6 x 2.2 m, sage-green steel, 5 shelves, crank wheel; EMPTY: 10 slots (Slot01-10) "
  "for stored books/records/items.", storage=dict(slots=10, stores="Books"))
P("TH_P_VaultShelf", TP, "prop", (2, 1), "Shelf", "steel", "vault shelf",
  "Heavy steel strongroom shelf with lockable mesh doors (<Piece>_Doors swing), EMPTY: 6 slots for silver, gold, "
  "jewels.", storage=dict(slots=6, stores="Valuables"), parts=["Doors"])
P("TH_P_NoticeBoard", TP, "prop", (2, 1), None, "timber", "notice board",
  "Wall-mounted 2 x 1.2 m cork notice board in a teak frame with a small corrugated hood, pinned papers, bounty "
  "posters and a town map.", wall=True)
P("TH_P_Portrait", TP, "prop", (1, 1), None, "timber", "portrait frame",
  "Wall-mounted 0.8 x 1.0 m framed portrait; canvas is a decal slot (leader's mugshot).", wall=True)
P("TH_P_TownModel", TP, "prop", (2, 2), "Table2x2", "timber", "town model table",
  "Glass-topped 2 x 2 m table holding a 1:200 card-and-balsa model of the town (generic blocks, roads, wall), "
  "pane <Piece>_Glass.", parts=["Glass"])
P("TH_P_ClockWorks", TP, "prop", (2, 2), None, "steel", "clock works",
  "Turret clock movement in an iron cage frame: gear train, pendulum (<Piece>_Pendulum swings), drive rods up to "
  "the cupola, oil can; ticks.", parts=["Pendulum"], loop="TH_Clock_Tick")
P("TH_P_Bust", TP, "prop", (1, 1), None, "concrete", "founder bust",
  "Stone bust of a generic founder on a 1.2 m plinth with a brass plaque (text decal slot).")
P("TH_P_Fountain", TP, "prop", (4, 4), None, "concrete", "square fountain",
  "Town square fountain 4 x 4 m: octagonal precast basin 0.5 m high, central column with three spouts; water "
  "surface <Piece>_Water (game swaps in its water material), moss and lime stains.", parts=["Water"],
  loop="TH_Fountain_Loop")
P("TH_P_Monument", TP, "prop", (2, 2), None, "concrete", "crash monument",
  "Square memorial: a 3.5 m sliver of a crashed ship hull plate set upright in a concrete plinth, rust streaks, "
  "names plaque (decal slot).")
P("TH_P_Bandstand", TP, "prop", (6, 6), None, "timber", "bandstand",
  "Open hexagonal bandstand on a 0.6 m deck with 3 steps, six sage-green posts, corrugated tent roof with fretwork "
  "eaves. Set dressing in v1 (pawns walk round it, not onto it).")
```

## Changes to `tools/presets/layout.py` and `plan_png.py`

The new characters need three one-line additions (made and tested in the check run):
- `BLOCKY = set("#wlgFhQitjpHW")` (add `W`, the arched window wall)
- `DOORS = set("DdSXCBRVGYEKNJ")` (add `N` grand door leaf, `J` vault door)
- `TERRAIN[...] "M": "TH_F_Terrazzo"`, and in `plan_png.py` a colour for `TH_F_Terrazzo` (226, 214, 190)

New plan characters: `W` arched window wall, `N` grand door leaf (two side by side make the 2 m double door; the
east one is drawn mirrored: `make_preset.py` sets `mirror` on the second cell of an `N` pair), `J` vault door,
`M` terrazzo floor.

## Floor plan (add to `tools/presets/plans.py`)

North at the top, front (south) at the bottom, one character per 1 m cell, same legend as the other 18. Checked
with layout.py on 2026-12-20: every row width right, piers at joins, ceilings held, stairs and ladders land, no
overlaps, every room reachable. Result: `19_townhall: 30 x 20, 981 pieces placed, 66 kinds`.

```python
# 19 ------------------------------------------------------------------------------------------------------------------
plan("19_townhall", "Town hall", "26 x 14 m, 2 storeys, double-height council chamber, 8 x 8 m clock tower to 9 m "
     "plus a 5 m clock and bell cupola: 30 x 20 m with steps",
     "The seat of a town: council chamber, records, treasury vault, guard room and armoury, the leader's office and "
     "home upstairs, a clock tower that rings the shifts.",
     levels={
         0: ["                              ",
             "                    ^         ",
             "  hhhhhhWW#WW#WW#WW#D#hhhhhh  ",
             "  h....hMMMMPPPPPPMMMMh....h  ",
             "  h....hMMMMPPPPPPMMMMh....h  ",
             "  h....hMMMMMMMMMMMMMMh....h  ",
             "  h....JMMMMMMMMMMMMMMh....h  ",
             "  h....hMMMMMMMMMMMMMMh....h  ",
             "  h....hMMMMMMMMMMMMMMh....h  ",
             "  h....hMMMMMMMMMMMMMMh....h  ",
             "  #hhhhh######dd######hhXhh#  ",
             "  woooootTT#MMMMMM#........w  ",
             "  #oooootTTdMMMMMM#........#  ",
             "  wooooottt#MMMMMMd........D  ",
             "  #oooooooodMMMMMM#........w  ",
             "  #WW#WW#WW#MMMMMM#WW#WW#WW#  ",
             "           #MMMMMM#           ",
             "           #W#NN#W#           ",
             "             ^^^^             ",
             "                              "],
         1: ["                              ",
             "                              ",
             "  #wwww#ll#ll#ll#ll#ll#wwww#  ",
             "  #uuuu#              #uuuu#  ",
             "  wuuuu#              #uuuuw  ",
             "  #uuuu#              #uuuu#  ",
             "  #tdtt#              #uuuu#  ",
             "  wuuuu#              #uuuuw  ",
             "  #uuuu#              #uuuu#  ",
             "  wuuuu#              #uuuuw  ",
             "  ##d########jjjj#######d###  ",
             "  wuuuuuuuu#uuuuuu#uuuuuuuuw  ",
             "  #uuuuuuuu#uuuuuuduuuuuuuu#  ",
             "  wuuuuuuuuduuuuu #uuuuuuuuw  ",
             "  #uuuuuuuu#uuuuu #uuuuuuuu#  ",
             "  #WW#WW#WW#uuuuu #WW#WW#WW#  ",
             "           #uuuuuu#           ",
             "           #W#WW#W#           ",
             "                              ",
             "                              "],
         2: ["                              ",
             "                              ",
             "                              ",
             "                              ",
             "                              ",
             "                              ",
             "                              ",
             "                              ",
             "                              ",
             "                              ",
             "           #wwwwww#           ",
             "           # uuuuu#           ",
             "           wuuuuuuw           ",
             "           #uuuuuu#           ",
             "           wuuuuuuw           ",
             "           #uuuuuu#           ",
             "           wuuuuuuw           ",
             "           #WWWWWW#           ",
             "                              ",
             "                              "],
     },
     rooms={"Foyer": (14, 5, 0), "Records office": (6, 5, 0), "Washroom": (9, 7, 0), "Guard room": (22, 6, 0),
            "Council chamber": (14, 10, 0), "Treasury vault": (4, 13, 0), "Armoury": (24, 13, 0),
            "Leader's office": (4, 7, 1), "Meeting room": (16, 6, 1), "Guard quarters": (23, 7, 1),
            "Leader's bedroom": (3, 10, 1), "Leader's bathroom": (4, 15, 1), "Kitchen": (23, 14, 1),
            "Clock room": (16, 7, 2)},
     props=[
         ("FT_Stair", 17, 4, "N", 0), ("FT_P_ReceptionDesk", 13, 7, "S"),
         ("TH_P_NoticeBoard", 16, 8, "S"), ("TH_P_Bust", 12, 3, "S"),
         ("TH_P_RecordsShelf", 3, 8, "S"), ("TH_P_RecordsShelf", 5, 8, "S"), ("FT_P_Desk", 4, 6, "S"),
         ("FT_P_OfficeChair", 4, 7, "S"), ("FT_P_FileCabinet", 7, 8, "S"), ("FT_P_FileCabinet", 7, 7, "W"),
         ("FT_P_Plant", 3, 5, "S"), ("FT_P_Toilet", 10, 8, "S"), ("FT_P_Basin", 9, 8, "S"),
         ("FT_P_GuardDesk", 20, 7, "S"), ("FT_P_OfficeChair", 20, 8, "S"), ("FT_P_CCTV", 19, 8, "S"),
         ("FT_P_WeaponRack", 22, 8, "S"), ("FT_P_Locker", 26, 8, "W"), ("FT_P_Locker", 26, 7, "W"),
         ("FT_P_TableSquare", 23, 5, "S"), ("FT_P_Chair", 22, 5, "E"), ("FT_P_Chair", 25, 6, "W"),
         ("TH_P_LeaderSeat", 14, 16, "S"), ("TH_P_Lectern", 12, 16, "S"), ("TH_P_CouncilTable", 12, 12, "S"),
         ("TH_P_CouncilChair", 12, 14, "S"), ("TH_P_CouncilChair", 13, 14, "S"), ("TH_P_CouncilChair", 14, 14, "S"),
         ("TH_P_CouncilChair", 15, 14, "S"), ("TH_P_CouncilChair", 16, 14, "S"), ("TH_P_CouncilChair", 17, 14, "S"),
         ("TH_P_CouncilChair", 12, 11, "N"), ("TH_P_CouncilChair", 13, 11, "N"), ("TH_P_CouncilChair", 14, 11, "N"),
         ("TH_P_CouncilChair", 15, 11, "N"), ("TH_P_CouncilChair", 16, 11, "N"), ("TH_P_CouncilChair", 17, 11, "N"),
         ("TH_P_PublicBench", 8, 10, "E"), ("TH_P_PublicBench", 9, 10, "E"), ("TH_P_PublicBench", 20, 10, "W"),
         ("TH_P_PublicBench", 21, 10, "W"), ("TH_P_Banner", 10, 16, "S"), ("TH_P_Banner", 13, 16, "S"),
         ("TH_P_Banner", 16, 16, "S"), ("TH_P_Banner", 19, 16, "S"), ("TH_P_Portrait", 8, 15, "E"),
         ("TH_P_Chandelier", 11, 13, "S"), ("TH_P_Chandelier", 18, 13, "S"), ("FT_P_Extinguisher", 21, 16, "W"),
         ("TH_P_VaultShelf", 3, 16, "S"), ("TH_P_VaultShelf", 5, 16, "S"), ("FT_P_Safe", 3, 10, "S"),
         ("FT_P_Safe", 4, 10, "S"),
         ("FT_P_GunRack", 23, 16, "S"), ("FT_P_GunRack", 25, 16, "S"), ("FT_P_ArmourStand", 26, 13, "W"),
         ("FT_P_ArmourStand", 26, 12, "W"), ("FT_P_ArmourStand", 26, 11, "W"), ("FT_P_AmmoCrate", 23, 12, "S"),
         ("FT_P_AmmoCrate", 23, 13, "S"),
         ("FT_P_GrandDesk", 6, 5, "S", 1), ("FT_P_OfficeChair", 7, 6, "S", 1), ("FT_P_Bookcase", 5, 8, "S", 1),
         ("FT_P_Bookcase", 8, 8, "S", 1), ("FT_P_Armchair", 3, 6, "E", 1), ("FT_P_Armchair", 3, 5, "E", 1),
         ("TH_P_Portrait", 7, 8, "S", 1), ("FT_P_Plant", 10, 8, "S", 1),
         ("FT_Ladder", 12, 8, "S", 1), ("TH_P_TownModel", 13, 5, "S", 1), ("FT_P_Chair", 13, 4, "N", 1),
         ("FT_P_Chair", 14, 4, "N", 1), ("FT_P_Chair", 15, 5, "W", 1),
         ("FT_P_Bunk", 20, 5, "S", 1), ("FT_P_Bunk", 22, 5, "S", 1), ("FT_P_Bunk", 24, 5, "S", 1),
         ("FT_P_Locker", 26, 5, "W", 1), ("FT_P_Locker", 26, 6, "W", 1), ("FT_P_Footlocker", 21, 8, "S", 1),
         ("FT_P_DoubleBed", 5, 11, "S", 1), ("FT_P_EndTable", 3, 12, "S", 1),
         ("FT_P_Wardrobe", 5, 10, "S", 1),
         ("FT_P_Shower", 3, 16, "S", 1), ("FT_P_Basin", 5, 16, "S", 1), ("FT_P_Toilet", 6, 16, "S", 1),
         ("FT_P_Kitchenette", 23, 16, "S", 1), ("FT_P_Fridge", 25, 16, "S", 1), ("FT_P_TableSquare", 24, 12, "S", 1),
         ("FT_P_Chair", 23, 12, "E", 1), ("FT_P_Chair", 26, 13, "W", 1),
         ("TH_P_ClockWorks", 14, 5, "S", 2), ("FT_P_Searchlight", 12, 3, "S", 2),
     ],
     roof=[(2, 4, 10, 17, 2), (19, 4, 27, 17, 2), (11, 10, 18, 17, 2), (11, 2, 18, 9, 3)],
     fittings=[("TH_RF_Belfry", 13, 4, "S"), ("FT_RF_Solar", 21, 12, "S"), ("FT_RF_Solar", 23, 12, "S"),
               ("FT_RF_Tanks", 3, 15, "S"), ("FT_RF_Antenna", 25, 15, "S")])

```

## Sounds (add to `tools/presets/sounds.py`; made in job TH_4)

| Cue | Slot | What it sounds like | Loop | Range |
|---|---|---|---|---|
| `TH_Bell_Hour` | event | one bronze bell, 3 to 6 strokes, long hum tail | no | 300 m |
| `TH_Bell_Alarm` | event | the same bell rung fast and uneven, 10 s | no | 300 m |
| `TH_Clock_Tick` | loop | slow heavy turret clock tick-tock, gear clunk every minute | yes | 8 m |
| `TH_Fountain_Loop` | loop | fountain splashing into a stone basin | yes | 20 m |
| `TH_Door_Grand_Open` / `_Close` | open/close | heavy teak leaf on old hinges, latch clack | no | 25 m |
| `TH_Door_Vault_Open` / `_Close` | open/close | wheel spin, bolts sliding, heavy steel swing | no | 30 m |
| `TH_Banner_Wind` | loop | cloth banner flapping (only when windy) | yes | 10 m |
| `TH_Use_RecordsShelf` | use | rolling archive shelf crank and rumble | no | 12 m |

Everything else uses the FT cues by material (block walls `FT_Hit_Block`, terrazzo steps `Step_Tile` and so on).

## Build steps (one thread, after the FT kit has landed)

1. Add the pieces, plan and layout.py lines above; run `python3 tools/presets/layout.py --png`.
2. Make the concept picture for Astra: one ChatGPT image in sneed's Chrome, same chat and style as the 18 (the
   "Warehouse concept art prompt" chat), isometric half-cutaway, using this doc's plan and heights. Save it as
   `concepts/19_townhall.png` next to the others. Show it to sneed; don't wait for an answer.
3. Run the four TH art jobs (`docs/plans/city-art-jobs.md`), then `make_preset.py` (writes the defs, the
   blueprint `FT_19_townhall` and the codex_art entries), art steps, Solids measuring.
4. Smoke: the `presets` smoke places all 19 blueprints; add the bell ring and vault door to it.

Model: Sonnet medium for the wiring, Astra 6.3 HIGH for the art.
