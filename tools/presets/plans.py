"""The 21 Frontier Tropical preset buildings (18 approved 2026-12-15, 19 to 21 asked for 2026-12-26): plans on the 1 m grid.

Each plan is drawn level by level as text, north at the top, the entrance side (front) at the bottom (south). Cell
(i, j): i counts west to east from 0, j south to north from 0 (the bottom row is j 0). One character per cell:

  walls    #  block wall (FT_W_Block_A/B; corners, tees and ends become FT_W_Pier)   w  louvre window   l  high vent
           g  glass window   F  firing slit   h  reinforced wall   Q  wall with cold-room cooler
           i  inner wall   t  tiled wall   j  glazed partition   p  insulated panel   c  cage mesh   H  serving hatch
           m  veranda insect screen   r  veranda/gallery rail   Z  tower lattice   A  lookout cabin wall
           M  bunker wall   I  free-standing blast wall
           z  security wall with razor wire   f  chain-link fence   k  paddock fence   x  pen rail
  doors    D  louvre door   d  inner door   S  screen door   X  steel door   C  cold-room door   B  bar gate
           R  roller door (1 m segments)   V  sliding vehicle gate (segments)   G  fence gate   Y  rail gate
           E  pen gate   K  paddock gate   O  blast door   W  vault door
  floors   .  concrete   T  tile   e  epoxy   o  timber   n  barn   y  straw   v  veranda deck   ,  open dock
           P  stage (0.25 m higher)   _  ground-level yard   b  beacon pad   u  upper floor   U  gallery deck
           q  catwalk with rails (runs west to east)   J  its east end
  access   ^  plinth steps   /  plinth ramp (three cells in a row)
  outside  space (left as it is)

Every ground cell drawn with a plinth floor, a wall or a door stands on the raised plinth (0.5 m); '_', 'b', steps,
ramps and fences stand on the natural ground. Props are (piece, i, j, face[, level]): (i, j) is the footprint's
south-west cell, face the side its user stands at (S, E, N, W); E and W turn the footprint. Stairs and ladders are
props too. "roof" lists rectangles (i0, j0, i1, j1, level): a ceiling on that level over every cell, and the pitched
roof on it; "slab" the same with the bunker's flat turfed slab. "fittings" go on the roof slope. Rooms name one cell each; layout.py fills them.
"""

PLANS = {}


def plan(id_, name, size_text, why, **kw):
    PLANS[id_] = dict(id=id_, name=name, sizeText=size_text, why=why, **kw)


# 01 ------------------------------------------------------------------------------------------------------------------
plan("01_warehouse", "Warehouse", "24 x 14 m hall on a 0.5 m plinth, 13 x 3 m loading dock, 27 x 17 m with ramps",
     "Central covered storage: pallet racking, painted stockpile zones, foreman's office, two roller doors onto a dock.",
     levels={0: [
         "#ll#ll#ll#ll#ll#ll#ll#l#   ",
         "#......................#   ",
         "#......................#   ",
         "#......................#   ",
         "w......................w   ",
         "#......................#   ",
         "#......................#   ",
         "#jjjjjj................#   ",
         "#......j...............#   ",
         "#......j...............#   ",
         "w......d...............w   ",
         "#......j...............#   ",
         "#......j...............#   ",
         "#w#D#w###w##RRR##RRR#w##   ",
         "   ^      ,,,,,,,,,,,,,    ",
         "          ,,,,,,,,,,,,,/// ",
         "          ,,,,,,,,,,,,,/// ",
     ]},
     rooms={"Office": (3, 6, 0), "Storage hall": (12, 10, 0)},
     props=[
         ("FT_P_Desk", 1, 7, "S"), ("FT_P_OfficeChair", 1, 6, "N"), ("FT_P_FileCabinet", 4, 8, "S"),
         ("FT_P_Shelf", 5, 8, "S"), ("FT_P_Plant", 6, 4, "S"), ("FT_P_Extinguisher", 6, 5, "W"),
         ("FT_P_PalletRack", 1, 15, "S"), ("FT_P_PalletRack", 4, 15, "S"), ("FT_P_PalletRack", 9, 15, "S"),
         ("FT_P_PalletRack", 12, 15, "S"), ("FT_P_PalletRack", 15, 15, "S"), ("FT_P_PalletRack", 18, 15, "S"),
         ("FT_P_PalletRack", 1, 12, "N"), ("FT_P_PalletRack", 4, 12, "N"), ("FT_P_PalletRack", 9, 12, "N"),
         ("FT_P_PalletRack", 12, 12, "N"), ("FT_P_PalletRack", 15, 12, "N"), ("FT_P_PalletRack", 18, 12, "N"),
         ("FT_P_PalletRack", 9, 11, "S"), ("FT_P_PalletRack", 12, 11, "S"), ("FT_P_PalletRack", 15, 11, "S"),
         ("FT_P_PalletRack", 18, 11, "S"),
         ("FT_P_PalletStack", 15, 6, "S"), ("FT_P_PalletStack", 16, 6, "S"), ("FT_P_PalletStack", 18, 6, "S"),
         ("FT_P_PalletStack", 19, 6, "S"), ("FT_P_PalletStack", 15, 7, "S"), ("FT_P_PalletStack", 18, 7, "S"),
         ("FT_P_Forklift", 10, 5, "N"), ("FT_P_HandCart", 21, 8, "S"), ("FT_P_Extinguisher", 22, 5, "W"),
         ("FT_P_Bollard", 10, 0, "S"), ("FT_P_Bollard", 22, 2, "S"),
         ("FT_P_RainTank", 24, 15, "W"), ("FT_P_RainTank", 24, 13, "W"),
     ],
     roof=[(0, 3, 23, 16, 1)],
     fittings=[("FT_RF_Solar", 17, 12, "S"), ("FT_RF_Solar", 19, 12, "S"), ("FT_RF_Turbine", 8, 10, "S")],
     zones=[("Stockpile", 9, 4, 22, 9)])

# 02 ------------------------------------------------------------------------------------------------------------------
_FLAT_ROWS = [
    "#ww##l###l##ww#",
    "#...tTTiTTt...#",
    "#...dTTiTTd...#",
    "#...tttittt...#",
    "#......i......#",
    "#......i......#",
    "#......i......#",
    "##D#ww###ww#D##",
]


def _upper(rows):
    return [r.replace(".", "u").replace("T", "u") for r in rows]


def _flat_props(level):
    p = [("FT_P_DoubleBed", 4, 8, "S"), ("FT_P_Wardrobe", 4, 5, "E"), ("FT_P_Kitchenette", 8, 4, "N"),
         ("FT_P_Desk", 8, 6, "S"), ("FT_P_Chair", 8, 5, "N"), ("FT_P_Plant", 6, 9, "S"), ("FT_P_Fridge", 7, 4, "N"),
         ("FT_P_Basin", 9, 8, "W"), ("FT_P_Toilet", 8, 9, "S"), ("FT_P_Shower", 9, 9, "S"),
         ("FT_P_DoubleBed", 15, 8, "S"), ("FT_P_Wardrobe", 16, 5, "W"), ("FT_P_Kitchenette", 11, 4, "N"),
         ("FT_P_Desk", 11, 6, "S"), ("FT_P_Chair", 11, 5, "N"), ("FT_P_Plant", 14, 9, "S"), ("FT_P_Fridge", 13, 4, "N"),
         ("FT_P_Basin", 11, 8, "E"), ("FT_P_Toilet", 12, 9, "S"), ("FT_P_Shower", 11, 9, "S")]
    return [t + (level,) for t in p]


plan("02_apartments", "Apartment block", "15 x 8 m block, 3 storeys, 1 m front gallery and 3 m stair tower: 18 x 11 m",
     "Six private flats (two a floor) off an outdoor gallery and a steel stair tower; laundry and lockers below.",
     levels={
         0: ["rrr" + _FLAT_ROWS[0]] + ["r__" + r for r in _FLAT_ROWS[1:]] +
            ["r" + "__" + ",,,,,,,,,,,,,," + "r", "rrrrrrrrrYrrrrrrrr", "         ^        "],
         1: ["rrr" + _FLAT_ROWS[0]] +
            ["rUU" + r for r in _upper(_FLAT_ROWS[1:3])] +
            ["rUU" + _upper(_FLAT_ROWS[3:4])[0], "rUU" + _upper(_FLAT_ROWS[4:5])[0], "rUU" + _upper(_FLAT_ROWS[5:6])[0],
             "r U" + _upper(_FLAT_ROWS[6:7])[0], "r U" + _FLAT_ROWS[7]] +
            ["r U" + "UUUUUUUUUUUUUU" + "r", "rrrrrrrrrrrrrrrrrr", "                  "],
         2: ["rrr" + _FLAT_ROWS[0]] +
            ["rUU" + _upper(_FLAT_ROWS[1:2])[0], "r U" + _upper(_FLAT_ROWS[2:3])[0], "r U" + _upper(_FLAT_ROWS[3:4])[0],
             "r U" + _upper(_FLAT_ROWS[4:5])[0], "rUU" + _upper(_FLAT_ROWS[5:6])[0], "rUU" + _upper(_FLAT_ROWS[6:7])[0],
             "rUU" + _FLAT_ROWS[7]] +
            ["rUU" + "UUUUUUUUUUUUUU" + "r", "rrrrrrrrrrrrrrrrrr", "                  "],
     },
     rooms={"Flat 1": (5, 6, 0), "Flat 2": (14, 6, 0), "Flat 3": (5, 6, 1), "Flat 4": (14, 6, 1), "Flat 5": (5, 6, 2),
            "Flat 6": (14, 6, 2), "Laundry and lockers": (2, 8, 0)},
     props=_flat_props(0) + _flat_props(1) + _flat_props(2) + [
         ("FT_Stair", 1, 2, "N", 0), ("FT_Stair", 1, 6, "N", 1),
         ("FT_P_Washer", 1, 9, "S", 0), ("FT_P_Washer", 2, 9, "S", 0), ("FT_P_Locker", 1, 6, "E", 0),
         ("FT_P_Locker", 1, 7, "E", 0),
         ("FT_P_Plant", 16, 2, "S", 0), ("FT_P_Plant", 4, 2, "S", 1), ("FT_P_Plant", 16, 2, "S", 2),
     ],
     roof=[(0, 1, 17, 10, 3)],
     fittings=[("FT_RF_Tanks", 13, 9, "S"), ("FT_RF_Solar", 10, 8, "S"), ("FT_RF_Solar", 12, 8, "S")])

# 03 ------------------------------------------------------------------------------------------------------------------
plan("03_barracks", "Barracks", "16 x 8 m bunk hall with a 3 x 6 m screened entry veranda: 19 x 9 m",
     "The cheap early way to sleep ten under one roof: bunks and beds with nets, footlockers, washroom, gear rack.",
     levels={0: [
         "mmm#ww#ll#ww#w#l#l#",
         "mvv#..........tTTT#",
         "mvv#..........tTTT#",
         "mvv#..........dTTT#",
         "mvvD..........tTTT#",
         "mvv#..........tTTT#",
         "mvv#..........tTTT#",
         "mSm#w#ww#ww#w##l#l#",
         " ^                 ",
     ]},
     rooms={"Veranda": (1, 4, 0), "Bunk hall": (8, 4, 0), "Washroom": (16, 4, 0)},
     props=[
         ("FT_P_Bunk", 4, 6, "S"), ("FT_P_Bunk", 6, 6, "S"), ("FT_P_Bed", 8, 6, "S"), ("FT_P_Bed", 10, 6, "S"),
         ("FT_P_Bed", 12, 6, "S"), ("FT_P_Bed", 8, 2, "N"), ("FT_P_Bed", 10, 2, "N"), ("FT_P_Bed", 12, 2, "N"),
         ("FT_P_Footlocker", 5, 7, "S"), ("FT_P_Footlocker", 7, 7, "S"), ("FT_P_Footlocker", 9, 7, "S"),
         ("FT_P_Footlocker", 11, 7, "S"), ("FT_P_Footlocker", 13, 7, "S"), ("FT_P_Footlocker", 8, 4, "N"),
         ("FT_P_Footlocker", 10, 4, "N"), ("FT_P_Footlocker", 12, 4, "N"),
         ("FT_P_TableSquare", 4, 2, "S"), ("FT_P_Chair", 6, 2, "W"), ("FT_P_Chair", 6, 3, "W"),
         ("FT_P_WeaponRack", 1, 7, "S"), ("FT_P_Plant", 2, 2, "S"),
         ("FT_P_Shower", 15, 7, "S"), ("FT_P_Shower", 16, 7, "S"), ("FT_P_Toilet", 17, 7, "W"),
         ("FT_P_Toilet", 17, 6, "W"), ("FT_P_Basin", 15, 2, "N"), ("FT_P_Basin", 16, 2, "N"),
     ],
     roof=[(0, 1, 18, 8, 1)],
     fittings=[("FT_RF_Solar", 12, 6, "S"), ("FT_RF_Solar", 14, 6, "S")])

# 04 ------------------------------------------------------------------------------------------------------------------
plan("04_messhall", "Mess hall and kitchen", "14 x 12 m hall and kitchen with a 4 x 12 m screened veranda: 18 x 13 m",
     "Cook and eat in one place: long tables, serving hatch, commercial kitchen, pantry, walk-in cool room, veranda.",
     levels={0: [
         "mmmm#ww##ll#ll#ll#",
         "mvvv#...i.....pee#",
         "mvvv#...d.....Cee#",
         "mvvv#...i.....ppp#",
         "mvvv#...i........#",
         "mvvv#iiiidiiiiiHH#",
         "mvvv#............#",
         "mvvv#............#",
         "mvvvD............#",
         "mvvv#............#",
         "mvvv#............#",
         "mSmm#ww#w#D#ww#ww#",
         " ^        ^       ",
     ]},
     rooms={"Veranda": (2, 6, 0), "Dining hall": (10, 3, 0), "Kitchen": (11, 9, 0), "Pantry": (6, 10, 0),
            "Cool room": (15, 11, 0)},
     props=[
         ("FT_P_MessTable", 5, 4, "S"), ("FT_P_MessBench", 5, 6, "S"), ("FT_P_MessBench", 5, 3, "N"),
         ("FT_P_MessTable", 10, 4, "S"), ("FT_P_MessBench", 10, 6, "S"), ("FT_P_MessBench", 10, 3, "N"),
         ("FT_P_Plant", 16, 2, "S"), ("FT_P_Extinguisher", 16, 6, "W"),
         ("FT_P_Stove", 9, 11, "S"), ("FT_P_Sink", 12, 11, "S"), ("FT_P_Butcher", 12, 8, "N"),
         ("FT_P_PantryShelf", 5, 11, "S"), ("FT_P_PantryShelf", 5, 8, "N"), ("FT_P_ColdRack", 15, 11, "S"),
         ("FT_P_TableSquare", 2, 9, "S"), ("FT_P_Chair", 1, 9, "E"), ("FT_P_Chair", 1, 10, "E"),
         ("FT_P_Chair", 3, 8, "N"), ("FT_P_TableSquare", 2, 5, "S"), ("FT_P_Chair", 1, 5, "E"),
         ("FT_P_Chair", 1, 6, "E"), ("FT_P_Chair", 3, 4, "N"), ("FT_P_Plant", 3, 2, "S"),
         ("FT_P_RainTank", 16, 0, "N"),
     ],
     roof=[(0, 1, 17, 12, 1)],
     fittings=[("FT_RF_Tanks", 14, 10, "S"), ("FT_RF_Solar", 10, 9, "S"), ("FT_RF_Solar", 12, 9, "S"),
               ("FT_RF_Turbine", 10, 11, "S")])

# 05 ------------------------------------------------------------------------------------------------------------------
plan("05_coldstore", "Cold store", "12 x 10 m insulated store with a 9 m loading landing and ramps: 15 x 14 m",
     "Freezer storage for meat, crops and medicine: anteroom with cold suits, two cold-room doors, racks, carcass rail.",
     levels={0: [
         "############   ",
         "#eeeeeeeeee#   ",
         "#eeeeeeeeeeQ   ",
         "#eeeeeeeeeeQ   ",
         "#eeeeeeeeeeQ   ",
         "#pCCpeeeeee#   ",
         "#...peeeeee#   ",
         "#...peeeeee#   ",
         "#...peeeeee#   ",
         "#XX#p#######   ",
         ",,,,,,,,,      ",
         "   //          ",
         "   //          ",
         "   //          ",
     ]},
     rooms={"Anteroom": (2, 6, 0), "Freezer": (7, 10, 0)},
     props=[
         ("FT_P_ColdRack", 1, 12, "S"), ("FT_P_ColdRack", 3, 12, "S"), ("FT_P_CarcassRail", 6, 12, "S"),
         ("FT_P_ColdRack", 1, 9, "N"), ("FT_P_ColdRack", 7, 9, "N"), ("FT_P_ColdRack", 9, 11, "W"),
         ("FT_P_ColdRack", 9, 7, "W"), ("FT_P_ColdRack", 6, 5, "N"), ("FT_P_PalletStack", 9, 5, "S"),
         ("FT_P_ColdSuitRack", 1, 6, "E"), ("FT_P_ColdSuitRack", 1, 7, "E"),
         ("FT_P_WallLight", 0, 3, "S"), ("FT_P_RainTank", 12, 12, "W"),
     ],
     roof=[(0, 4, 11, 13, 1)],
     fittings=[("FT_RF_Solar", 4, 10, "S"), ("FT_RF_Solar", 6, 10, "S")])

# 06 ------------------------------------------------------------------------------------------------------------------
plan("06_clinic", "Clinic", "20 x 12 m: waiting veranda, hall, treatment room, theatre, ward, medicine store, office",
     "Clean tiled rooms and proper beds for faster healing, surgery and fewer infections.",
     levels={0: [
         "#w#w#w#####l#l#ww#w#",
         "#.....tTTTtTTTtTTTT#",
         "#.....tTTTtTTTtTTTT#",
         "w.....tTTTtTTTtTTTTw",
         "#.....tTTTtTTTtTTTT#",
         "#.....tTTTtTTTtTTTT#",
         "###D###tXtttdtttdtt#",
         "mvvvvv#...tTTTTTTTT#",
         "mvvvvv#...tTTTTTTTT#",
         "mvvvvvD...dTTTTTTTT#",
         "mvvvvv#...tTTTTTTTT#",
         "mmmSmm##D##w#ww#ww##",
         "   ^    ^           ",
     ]},
     rooms={"Waiting veranda": (2, 4, 0), "Hall": (8, 3, 0), "Treatment room": (14, 3, 0), "Office": (3, 9, 0),
            "Medicine store": (8, 9, 0), "Operating theatre": (12, 9, 0), "Ward": (16, 9, 0)},
     props=[
         ("FT_P_WaitingBench", 1, 5, "S"), ("FT_P_WaitingBench", 4, 5, "S"), ("FT_P_Plant", 1, 2, "S"),
         ("FT_P_Desk", 7, 4, "E"),
         ("FT_P_HospitalBed", 13, 4, "S"), ("FT_P_Monitor", 14, 5, "S"), ("FT_P_HospitalBed", 17, 4, "S"),
         ("FT_P_Monitor", 18, 5, "S"), ("FT_P_MedCabinet", 11, 5, "E"), ("FT_P_Trolley", 11, 2, "S"),
         ("FT_P_OpTable", 12, 8, "S"), ("FT_P_Monitor", 13, 10, "S"), ("FT_P_Trolley", 11, 10, "S"),
         ("FT_P_MedCabinet", 11, 11, "S"),
         ("FT_P_MedShelf", 7, 11, "S"), ("FT_P_MedShelf", 9, 10, "W"), ("FT_P_MedFridge", 7, 9, "E"),
         ("FT_P_Desk", 2, 10, "S"), ("FT_P_OfficeChair", 2, 9, "N"), ("FT_P_Bookcase", 4, 11, "S"),
         ("FT_P_FileCabinet", 1, 11, "S"), ("FT_P_Armchair", 5, 7, "N"), ("FT_P_Plant", 1, 7, "S"),
         ("FT_P_HospitalBed", 15, 10, "S"), ("FT_P_HospitalBed", 17, 10, "S"), ("FT_P_HospitalBed", 15, 7, "N"),
         ("FT_P_HospitalBed", 17, 7, "N"), ("FT_P_Monitor", 16, 11, "S"), ("FT_P_Monitor", 18, 11, "S"),
         ("FT_P_Monitor", 18, 7, "N"),
     ],
     roof=[(0, 1, 19, 12, 1)],
     fittings=[("FT_RF_Solar", 13, 9, "S"), ("FT_RF_Solar", 15, 9, "S"), ("FT_RF_Turbine", 8, 8, "S")])

# 07 ------------------------------------------------------------------------------------------------------------------
plan("07_lab", "Research lab", "16 x 10 m lab with a glass sample alcove, server room and reading corner",
     "Where research happens; clean, well lit and cooled so it goes faster.",
     levels={0: [
         "#ww#ww#ww#w#ww##",
         "#..........jeee#",
         "#..........jeee#",
         "#..........deee#",
         "#..........jeee#",
         "#jjji......ijjj#",
         "geeej..........#",
         "geeed..........#",
         "geeej..........#",
         "#ggg#w#D#ww#ww##",
         "       ^        ",
     ]},
     rooms={"Sample alcove": (2, 3, 0), "Lab": (7, 4, 0), "Server room": (13, 8, 0)},
     props=[
         ("FT_P_PlantRack", 1, 4, "S"), ("FT_P_PlantRack", 1, 2, "N"),
         ("FT_P_HiTechBench", 5, 8, "S"), ("FT_P_ResearchBench", 6, 3, "N"), ("FT_P_ResearchBench", 10, 2, "N"),
         ("FT_P_MultiAnalyzer", 13, 2, "N"), ("FT_P_Whiteboard", 10, 9, "S"),
         ("FT_P_Bookcase", 1, 9, "S"), ("FT_P_Armchair", 2, 7, "E"), ("FT_P_StandingLamp", 1, 7, "S"),
         ("FT_P_Plant", 4, 9, "S"),
         ("FT_P_ServerRack", 12, 9, "S"), ("FT_P_ServerRack", 13, 9, "S"), ("FT_P_ServerRack", 14, 9, "S"),
         ("FT_P_ServerRack", 14, 7, "W"), ("FT_P_ServerRack", 14, 6, "W"),
         ("FT_P_RainTank", 15, 0, "N"),
     ],
     roof=[(0, 1, 15, 10, 1)],
     fittings=[("FT_RF_Dish", 12, 8, "S"), ("FT_RF_Antenna", 14, 8, "S"), ("FT_RF_Solar", 9, 7, "S")])

# 08 ------------------------------------------------------------------------------------------------------------------
plan("08_workshop", "Fabrication workshop", "22 x 14 m hall with a roller door and ramps to the yard: 25 x 15 m",
     "All crafting benches in one hall near their materials: smithy, machining, fabrication, tailoring, stonecutting.",
     levels={0: [
         "#ll#ll#ll#ll#ll#ll#ll#   ",
         "#....................#   ",
         "#....................#   ",
         "#....................#   ",
         "w....................w   ",
         "#....................#   ",
         "#....................#   ",
         "#....................R///",
         "#....................R///",
         "#....................R///",
         "w....................#   ",
         "#....................#   ",
         "#....................#   ",
         "#ww#D#ww#ww#ww#ww#ww##   ",
         "    ^                    ",
     ]},
     rooms={"Workshop": (10, 7, 0)},
     props=[
         ("FT_P_Forge", 2, 13, "S"), ("FT_P_Anvil", 5, 11, "S"), ("FT_P_Lathe", 7, 13, "S"),
         ("FT_P_DrillPress", 10, 13, "S"), ("FT_P_FabBench", 11, 12, "S"), ("FT_P_TailorBench", 16, 13, "S"),
         ("FT_P_ToolWall", 19, 13, "S"), ("FT_P_Stonecutter", 17, 9, "S"),
         ("FT_P_MaterialRack", 6, 2, "N"), ("FT_P_MaterialRack", 9, 2, "N"), ("FT_P_MaterialRack", 12, 2, "N"),
         ("FT_P_PalletStack", 18, 2, "S"), ("FT_P_PalletStack", 19, 2, "S"), ("FT_P_Extinguisher", 1, 6, "E"),
     ] + [("FT_P_CraneBeam", i, 8, "S") for i in range(1, 21) if i != 10] + [("FT_P_CraneHoist", 10, 8, "S")],
     roof=[(0, 1, 21, 14, 1)],
     fittings=[("FT_RF_Solar", 15, 11, "S"), ("FT_RF_Solar", 17, 11, "S"), ("FT_RF_Turbine", 4, 9, "S")])

# 09 ------------------------------------------------------------------------------------------------------------------
plan("09_power", "Power station", "11 x 7 m generator hall in a 22 x 17 m fenced compound",
     "Keeps the colony powered through storms and nights: generators, batteries, control desk, fuel, solar, wind.",
     levels={0: [
         "ffffffffffffffffffffff",
         "f                    f",
         "f #lll#ll#ll#        f",
         "f #...i.....#        f",
         "f #...i.....#        f",
         "f #...d.....#        f",
         "f #...i.....#        f",
         "f #...i.....#        f",
         "f #w#w##RR#w#        f",
         "f       //           f",
         "f       //           f",
         "f       //           f",
         "f                    f",
         "f                    f",
         "f                    f",
         "f                    f",
         "fffffffffGGfffffffffff",
     ]},
     rooms={"Battery room": (4, 12, 0), "Generator hall": (9, 12, 0)},
     props=[
         ("FT_P_BatteryBank", 3, 12, "S"), ("FT_P_BatteryBank", 4, 12, "S"), ("FT_P_BatteryBank", 5, 12, "S"),
         ("FT_P_Switchboard", 3, 10, "E"),
         ("FT_P_Generator", 7, 12, "S"), ("FT_P_Generator", 10, 12, "S"), ("FT_P_ControlDesk", 10, 9, "N"),
         ("FT_P_Switchboard", 11, 10, "W"), ("FT_P_Extinguisher", 7, 10, "E"),
         ("FT_P_FuelTank", 2, 2, "S"), ("FT_P_SolarArray", 12, 2, "S"), ("FT_P_SolarArray", 16, 2, "S"),
         ("FT_P_WindTurbine", 15, 11, "S"),
     ],
     roof=[(2, 8, 12, 14, 1)],
     fittings=[("FT_RF_Solar", 8, 11, "S"), ("FT_RF_Solar", 10, 11, "S")])

# 10 ------------------------------------------------------------------------------------------------------------------
plan("10_hydroponics", "Hydroponics barn", "20 x 10 m barn with a seed room, roller door and ramps: 20 x 13 m",
     "Indoor food that survives blight, cold snaps and fallout: stacked hydroponic racks under grow lights.",
     levels={0: [
         "#l#l#l#l#l#l#l#l#l##",
         "#..................#",
         "#..................#",
         "#..................#",
         "#iiiiii............#",
         "#.....i............#",
         "#.....d............#",
         "#.....i............#",
         "#.....i............#",
         "#wD#ww##w#w#w#w#RR##",
         "  ^             //  ",
         "                //  ",
         "                //  ",
     ]},
     rooms={"Seed and harvest room": (3, 6, 0), "Grow room": (10, 10, 0)},
     props=[
         ("FT_P_HydroRack", 1, 11, "S"), ("FT_P_HydroRack", 5, 11, "S"), ("FT_P_HydroRack", 9, 11, "S"),
         ("FT_P_HydroRack", 1, 9, "N"), ("FT_P_HydroRack", 5, 9, "N"), ("FT_P_HydroRack", 9, 9, "N"),
         ("FT_P_HydroRack", 8, 8, "S"), ("FT_P_HydroRack", 12, 8, "S"), ("FT_P_HydroRack", 8, 6, "N"),
         ("FT_P_HydroRack", 12, 6, "N"), ("FT_P_HydroRack", 8, 5, "S"), ("FT_P_HydroRack", 12, 5, "S"),
         ("FT_P_NutrientTank", 17, 11, "S"), ("FT_P_NutrientTank", 18, 11, "S"), ("FT_P_NutrientTank", 18, 10, "W"),
         ("FT_P_Pump", 16, 11, "S"), ("FT_P_Pump", 18, 9, "W"),
         ("FT_P_PlantRack", 1, 7, "S"), ("FT_P_PlantRack", 3, 7, "S"), ("FT_P_HarvestTable", 4, 4, "N"),
         ("FT_P_Sink", 5, 6, "W"), ("FT_P_RainTank", 0, 0, "N"),
     ],
     roof=[(0, 3, 19, 12, 1)],
     fittings=[("FT_RF_Solar", 6, 9, "S"), ("FT_RF_Solar", 8, 9, "S"), ("FT_RF_Solar", 10, 9, "S"),
               ("FT_RF_Solar", 12, 9, "S"), ("FT_RF_Solar", 14, 9, "S")])

# 11 ------------------------------------------------------------------------------------------------------------------
plan("11_prison", "Prison block", "16 x 12 m block with a 6 x 9 m mesh-roofed exercise yard: 22 x 13 m",
     "Hold, heal and recruit captured raiders: four cells, guard station, recruitment room, sick bay, exercise yard.",
     levels={0: [
         "hhlhhhlhhhlhhlhh      ",
         "h...h...h...h..h      ",
         "h...h...h...h..h      ",
         "h...h...h...h..hcccccc",
         "h...h...h...h..h_____c",
         "hhBhhhBhhhBhhBhh_____c",
         "h..............B_____c",
         "hiiiiiiXiiiiiiih_____c",
         "h....i....i....h_____c",
         "h....d....d....h_____c",
         "h....i....i....hcccccc",
         "hhlhhhhXhlhhlhhh      ",
         "       ^              ",
     ]},
     rooms={"Cell 1": (2, 9, 0), "Cell 2": (6, 9, 0), "Cell 3": (10, 9, 0), "Cell 4": (13, 9, 0),
            "Corridor": (8, 6, 0), "Recruitment room": (2, 3, 0), "Guard station": (8, 3, 0),
            "Sick bay": (13, 3, 0), "Exercise yard": (18, 5, 0)},
     props=[
         ("FT_P_CellBed", 1, 10, "S"), ("FT_P_CellToilet", 3, 11, "S"), ("FT_P_CellBed", 5, 10, "S"),
         ("FT_P_CellToilet", 7, 11, "S"), ("FT_P_CellBed", 9, 10, "S"), ("FT_P_CellToilet", 11, 11, "S"),
         ("FT_P_CellBed", 13, 10, "S"), ("FT_P_CellToilet", 14, 11, "S"),
         ("FT_P_GuardDesk", 8, 2, "N"), ("FT_P_Locker", 6, 4, "E"),
         ("FT_P_WeaponRack", 8, 4, "S"), ("FT_P_CCTV", 1, 6, "E"),
         ("FT_P_TableSquare", 2, 2, "S"), ("FT_P_Chair", 1, 2, "E"), ("FT_P_Chair", 4, 2, "W"),
         ("FT_P_HospitalBed", 12, 3, "E"), ("FT_P_MedCabinet", 14, 4, "W"), ("FT_P_Monitor", 14, 2, "W"),
         ("FT_P_YardBench", 17, 8, "S"), ("FT_P_PullUpBar", 20, 3, "S"),
     ],
     roof=[(0, 1, 15, 12, 1)],
     meshRoof=[(16, 2, 21, 9, 1)],
     fittings=[("FT_RF_Turbine", 4, 9, "S"), ("FT_RF_Turbine", 11, 9, "S"), ("FT_RF_Solar", 8, 8, "S")])

# 12 ------------------------------------------------------------------------------------------------------------------
plan("12_rechall", "Rec hall and bar", "18 x 12 m hall and bar with a 4 x 6 m screened deck",
     "Recreation and company: bar with the colony's beer, pool, cards, chess, screen lounge, stage with piano.",
     levels={0: [
         "#ww#ww#ww#ww#ww#w#",
         "#PPPPoooooooooooo#",
         "#PPPPoooooooooooo#",
         "#oooooooooooooooo#",
         "#oooooooooooooooo#",
         "#wDww#ooooooooooo#",
         "mvvvvDooooooooooo#",
         "mvvvvwooooooooooo#",
         "mvvvvwooooooooooo#",
         "mvvvvwooooooooooo#",
         "mmSmm##ww#D#ww#w##",
         "  ^       ^       ",
     ]},
     rooms={"Deck": (2, 3, 0), "Rec hall": (9, 6, 0)},
     props=[
         ("FT_P_Bar", 12, 8, "N"), ("FT_P_BarShelf", 13, 10, "S"), ("FT_P_Kegs", 16, 10, "S"),
         ("FT_P_BarStool", 12, 7, "N"), ("FT_P_BarStool", 13, 7, "N"), ("FT_P_BarStool", 14, 7, "N"),
         ("FT_P_BarStool", 15, 7, "N"),
         ("FT_P_Piano", 2, 10, "S"), ("FT_P_TV", 7, 10, "S"), ("FT_P_CoffeeTable", 7, 9, "S"),
         ("FT_P_Sofa", 6, 8, "N"), ("FT_P_Sofa", 8, 8, "N"), ("FT_P_Armchair", 10, 9, "W"),
         ("FT_P_PoolTable", 7, 3, "E"), ("FT_P_PokerTable", 12, 3, "S"), ("FT_P_Chair", 12, 5, "S"),
         ("FT_P_Chair", 13, 5, "S"), ("FT_P_Chair", 12, 2, "N"), ("FT_P_Chair", 13, 2, "N"),
         ("FT_P_ChessTable", 15, 3, "S"), ("FT_P_Chair", 16, 3, "W"), ("FT_P_Chair", 14, 4, "E"),
         ("FT_P_DeckChair", 1, 4, "E"), ("FT_P_DeckChair", 1, 2, "E"), ("FT_P_EndTable", 1, 3, "S"),
         ("FT_P_Plant", 4, 5, "S"), ("FT_P_Plant", 16, 2, "S"), ("FT_P_RainTank", 17, 0, "N"),
     ],
     roof=[(0, 1, 17, 11, 1)],
     fittings=[("FT_RF_Tanks", 14, 8, "S"), ("FT_RF_Solar", 10, 8, "S"), ("FT_RF_Solar", 12, 8, "S")])

# 13 ------------------------------------------------------------------------------------------------------------------
_T0 = {8: "ZZZZ", 7: "Z  Z", 6: "Z  Z", 5: "ZZZZ"}
plan("13_gatehouse", "Gatehouse and watchtower", "14 x 8 m two-storey gatehouse over a 6 m vehicle gate, 4 x 4 m "
     "lookout tower 9 m tall, security walls: 24 x 11 m",
     "A strong way in and out: sliding gate, firing slits, guard room upstairs, lookout tower with searchlight.",
     levels={
         0: ["                        ",
             "     #lh#VVVVVV#hl#     ",
             "     #..X      X..#ZYZZ ",
             "     #..#      #..#Z  Z ",
             "     #..#      #..#Z  Z ",
             "zzzzz#..#      #..#ZZZZz",
             "     #..#      #..#     ",
             "     #..#      #..#     ",
             "     #FF#VVVVVV#FF#     ",
             "                        ",
             "                        "],
         1: ["                        ",
             "     #ww#ww##ww#ww#     ",
             "     Duuuuuuuuuuuu#ZZZZ ",
             "     #uuuuuuuuuuuu#ZUUZ ",
             "     #uuuuuuuuuuuu#Z UZ ",
             "     #uuuuuuuuuuuu#ZZZZ ",
             "     #uuuuuuuuuuuu#     ",
             "     #uuuuuuuuuuuu#     ",
             "     #FF#FF##FF#FF#     ",
             "                        ",
             "                        "],
         2: ["                        ",
             "                        ",
             "                   AAAA ",
             "                   AU A ",
             "                   AUUA ",
             "                   AAAA ",
             "                        ",
             "                        ",
             "                        ",
             "                        ",
             "                        "],
     },
     rooms={"West bunker": (6, 5, 0), "East bunker": (16, 5, 0), "Guard room": (10, 5, 1), "Lookout": (21, 6, 2)},
     props=[
         ("FT_Stair", 2, 8, "E", 0), ("FT_P_Sandbags", 6, 3, "S"), ("FT_P_Sandbags", 7, 3, "S"),
         ("FT_P_Sandbags", 16, 3, "S"), ("FT_P_Sandbags", 17, 3, "S"), ("FT_P_WeaponRack", 6, 7, "S"),
         ("FT_P_Bollard", 8, 0, "S"), ("FT_P_Bollard", 15, 0, "S"),
         ("FT_P_Bunk", 6, 3, "N", 1), ("FT_P_Bunk", 7, 3, "N", 1), ("FT_P_Footlocker", 6, 5, "N", 1),
         ("FT_P_Footlocker", 7, 5, "N", 1), ("FT_P_Desk", 11, 8, "S", 1), ("FT_P_OfficeChair", 11, 7, "N", 1),
         ("FT_P_WeaponRack", 15, 8, "S", 1), ("FT_P_Locker", 17, 3, "W", 1), ("FT_P_Locker", 17, 4, "W", 1),
         ("FT_P_TableSquare", 12, 3, "S", 1), ("FT_P_Chair", 11, 3, "E", 1), ("FT_P_Chair", 14, 4, "W", 1),
         ("FT_Ladder", 20, 6, "N", 0), ("FT_Ladder", 21, 7, "S", 1),
         ("FT_P_Searchlight", 20, 7, "S", 2),
     ],
     roof=[(5, 2, 18, 9, 2), (19, 5, 22, 8, 3)],
     fittings=[("FT_RF_Solar", 13, 7, "S"), ("FT_RF_Antenna", 6, 8, "S")])

# 14 ------------------------------------------------------------------------------------------------------------------
plan("14_tradepost", "Trade post and comms", "16 x 8 m market and comms building in a 24 x 17 m fenced yard",
     "Trade with orbital traders and caravans: shuttered market counters, comms room, silver store, beacon pad, "
     "hitching shelter, comms mast.",
     levels={0: [
         "ffffffffffffffffffffffff",
         "f #ww#ww#ww##w##w#     f",
         "f #.........i....#     f",
         "f #.........i....#     f",
         "f #.........d....#     f",
         "f #.........hhhhhh     f",
         "f #.........h....#     f",
         "f #.........X....#     f",
         "f ##RRRRRRR##hlhh#     f",
         "f ,,,,,,,,,,           f",
         "f   ^^^                f",
         "f                      f",
         "f                 bbb  f",
         "f                 bbb  f",
         "f                 bbb  f",
         "f                      f",
         "fffffffffffGGfffffffffff",
     ]},
     rooms={"Market hall": (7, 11, 0), "Comms room": (14, 12, 0), "Silver store": (14, 9, 0)},
     props=[
         ("FT_P_MarketCounter", 4, 9, "N"), ("FT_P_MarketCounter", 8, 9, "N"),
         ("FT_P_ProduceStall", 4, 12, "S"), ("FT_P_ProduceStall", 7, 12, "S"), ("FT_P_ProduceStall", 9, 12, "S"),
         ("FT_P_Shelf", 3, 14, "S"), ("FT_P_Shelf", 6, 14, "S"), ("FT_P_Shelf", 9, 14, "S"),
         ("FT_P_CommsDesk", 13, 13, "S"), ("FT_P_ServerRack", 16, 14, "S"),
         ("FT_P_Shelf", 13, 10, "S"), ("FT_P_Safe", 16, 10, "S"),
         ("FT_P_HitchShelter", 2, 3, "S"), ("FT_P_Trough", 2, 1, "N"),
         ("FT_P_TradeBeacon", 19, 3, "S"), ("FT_P_AntennaMast", 20, 12, "S"),
         ("FT_P_PalletStack", 21, 5, "S"), ("FT_P_PalletStack", 21, 6, "S"), ("FT_P_RainTank", 18, 13, "W"),
     ],
     roof=[(2, 8, 17, 15, 1)],
     fittings=[("FT_RF_Turbine", 6, 12, "S"), ("FT_RF_Turbine", 12, 12, "S"), ("FT_RF_Solar", 9, 11, "S"),
               ("FT_RF_Dish", 15, 13, "S")])

# 15 ------------------------------------------------------------------------------------------------------------------
_PAD = {15: "kkkkkkkkkk", 10: "         K", 5: "kkkkkkkkkk"}
_BARN = [
    "#ll##l#ll##l#ll#ll##",
    "#yyyyxyyyyinnnnnnnn#",
    "#yyyyxyyyyinnnnnnnn#",
    "#yyyyxyyyyinnnnnnnn#",
    "#yyyyxyyyyinnnnnnnn#",
    "#yyyyxyyyyinnnnnnnn#",
    "#xExxxxExxiidiiiidi#",
    "#nnnnnnnnnnnnnxyyyy#",
    "#iiiiiiinnnnnnxyyyy#",
    "#......innnnnnxyyyy#",
    "#......innnnnnEyyyyD",
    "#......dnnnnnnxyyyy#",
    "#......innnnnnxyyyy#",
    "#w#D#w###RRRR##w##w#",
    "   ^     ////       ",
    "         ////       ",
    "         ////       ",
]


def _barn_rows():
    out = []
    for k, r in enumerate(_BARN):
        j = len(_BARN) - 1 - k
        pad = _PAD.get(j, "         k" if 5 < j < 15 else "          ")
        out.append(r + pad)
    return out


plan("15_barn", "Animal barn", "20 x 14 m barn with a hay loft over the back right and a 10 x 11 m paddock: 30 x 17 m",
     "Shelter, food and work stations for tame animals: pens, beds, hay, troughs, milking, coop, shearing, paddock.",
     levels={0: _barn_rows()},
     rooms={"Pen 1": (2, 13, 0), "Pen 2": (7, 13, 0), "Milking, coop and loft": (13, 12, 0),
            "Tack and shearing room": (3, 6, 0), "Aisle": (11, 6, 0), "Pen 3": (16, 6, 0)},
     props=[
         ("FT_P_AnimalBed", 1, 15, "S"), ("FT_P_AnimalBed", 2, 15, "S"), ("FT_P_HayBin", 4, 15, "S"),
         ("FT_P_Trough", 3, 11, "S"), ("FT_P_AnimalBed", 6, 15, "S"), ("FT_P_AnimalBed", 7, 15, "S"),
         ("FT_P_HayBin", 9, 15, "S"), ("FT_P_Trough", 8, 11, "S"),
         ("FT_P_MilkStall", 11, 14, "S"), ("FT_P_HayLoft", 15, 13, "S"), ("FT_P_NestBoxes", 13, 15, "S"),
         ("FT_P_AnimalBed", 17, 9, "S"), ("FT_P_AnimalBed", 18, 9, "S"), ("FT_P_AnimalBed", 18, 8, "S"),
         ("FT_P_Trough", 15, 4, "N"), ("FT_P_HayBin", 18, 4, "N"),
         ("FT_P_ShearTable", 2, 7, "S"), ("FT_P_Sink", 5, 7, "S"), ("FT_P_Shelf", 1, 4, "N"),
         ("FT_P_Locker", 6, 4, "W"), ("FT_P_Trough", 25, 12, "S"),
     ],
     roof=[(0, 3, 19, 16, 1)],
     fittings=[("FT_RF_Solar", 4, 11, "S"), ("FT_RF_Solar", 6, 11, "S"), ("FT_RF_Turbine", 10, 9, "S")])

# 16 ------------------------------------------------------------------------------------------------------------------
plan("16_refinery", "Chemfuel refinery and brewery", "18 x 12 m: refinery hall, brewery, drug lab and chemical cage",
     "Fuel, beer and drugs, kept away from homes because it can burn or explode.",
     levels={0: [
         "#l#ll#l##l#ll#ll##",
         "#eeeeeeei........#",
         "#eeeeeeei........#",
         "#eeeeeeed........#",
         "#eeeeeeei........#",
         "#eeeeeeei........#",
         "#eeeeeeeiiidiiiBi#",
         "#eeeeeeei...i....#",
         "#eeeeeeei...i....#",
         "#eeeeeeei...i....#",
         "#w#D#ww###D##cccc#",
         "   ^       ^      ",
     ]},
     rooms={"Refinery hall": (4, 6, 0), "Brewery": (12, 8, 0), "Drug lab": (10, 3, 0), "Chemical cage": (14, 3, 0)},
     props=[
         ("FT_P_Refinery", 2, 9, "S"), ("FT_P_DistillColumn", 6, 10, "S"), ("FT_P_DistillColumn", 7, 10, "S"),
         ("FT_P_DrumFiller", 2, 4, "N"), ("FT_P_DrumRack", 5, 2, "N"), ("FT_P_DrumRack", 1, 6, "E"),
         ("FT_P_Extinguisher", 7, 6, "W"),
         ("FT_P_BrewKettle", 9, 9, "S"), ("FT_P_FermentTank", 12, 10, "S"), ("FT_P_FermentTank", 13, 10, "S"),
         ("FT_P_FermentTank", 14, 10, "S"), ("FT_P_Barrel", 16, 10, "W"), ("FT_P_Barrel", 16, 9, "W"),
         ("FT_P_Barrel", 16, 8, "W"), ("FT_P_Kegs", 16, 7, "W"), ("FT_P_Extinguisher", 9, 7, "E"),
         ("FT_P_DrugLab", 9, 2, "E"),
         ("FT_P_DrumRack", 13, 2, "N"), ("FT_P_DrumRack", 15, 2, "N"),
     ],
     roof=[(0, 1, 17, 11, 1)],
     fittings=[("FT_RF_Turbine", 3, 8, "S"), ("FT_RF_Turbine", 10, 8, "S"), ("FT_RF_Solar", 12, 7, "S")])

# 17 ------------------------------------------------------------------------------------------------------------------
plan("17_hq", "Colony HQ", "16 x 10 m, 2 storeys, roof balcony over the armoury, external stair: 19 x 11 m",
     "The leader's seat and the colony's secure armoury, a natural last stand.",
     levels={
         0: ["   #ww#w#ww#ww#l#l#",
             "   #....i.....c...#",
             "   #....i.....c...#",
             "   #....i.....c...#",
             "   #....d.....B...#",
             "   #....i.....c...#",
             "   #....i.....c...#",
             "   #....i.....c...#",
             "   #....i.....c...#",
             "   #wDww#w#w#w#l#l#",
             "     ^             "],
         1: ["   #ww#ww#ww##rrrrr",
             "   #uuuuuuuuu#UUUUr",
             "   Duuuuuuuuu#UUUUr",
             "   #uuuuuuuuu#UUUUr",
             "   #uuuuuuuuuDUUUUr",
             "   #uuuuuuuuu#UUUUr",
             "   #uuuuuuuuu#UUUUr",
             "   #uuuuuuuuu#UUUUr",
             "   #uuuuuuuuu#UUUUr",
             "   #w#ww#ww#w#rrrrr",
             "                   "],
     },
     rooms={"Reception": (5, 5, 0), "Planning room": (10, 3, 0), "Armoury": (16, 5, 0), "Leader's office": (8, 5, 1),
            "Balcony": (15, 5, 1)},
     props=[
         ("FT_Stair", 0, 8, "E", 0),
         ("FT_P_ReceptionDesk", 5, 7, "S"), ("FT_P_OfficeChair", 6, 8, "S"), ("FT_P_Sofa", 4, 3, "E"),
         ("FT_P_Plant", 4, 9, "S"), ("FT_P_Plant", 7, 2, "S"),
         ("FT_P_MapTable", 10, 5, "S"), ("FT_P_Chair", 10, 7, "S"), ("FT_P_Chair", 11, 7, "S"),
         ("FT_P_Chair", 12, 7, "S"), ("FT_P_Chair", 10, 4, "N"), ("FT_P_Chair", 11, 4, "N"), ("FT_P_Chair", 12, 4, "N"),
         ("FT_P_Bookcase", 9, 9, "S"), ("FT_P_Whiteboard", 12, 9, "S"),
         ("FT_P_GunRack", 15, 9, "S"), ("FT_P_GunRack", 17, 8, "W"), ("FT_P_ArmourStand", 17, 5, "W"),
         ("FT_P_ArmourStand", 17, 4, "W"), ("FT_P_ArmourStand", 17, 3, "W"), ("FT_P_AmmoCrate", 15, 2, "S"),
         ("FT_P_AmmoCrate", 16, 2, "S"),
         ("FT_P_GrandDesk", 7, 7, "S", 1), ("FT_P_OfficeChair", 8, 8, "S", 1), ("FT_P_Bookcase", 4, 9, "S", 1),
         ("FT_P_Bookcase", 10, 9, "S", 1), ("FT_P_Sofa", 4, 4, "E", 1), ("FT_P_CoffeeTable", 5, 4, "S", 1),
         ("FT_P_Armchair", 5, 2, "N", 1), ("FT_P_Armchair", 7, 4, "W", 1), ("FT_P_Plant", 12, 9, "S", 1),
         ("FT_P_Plant", 12, 2, "S", 1),
         ("FT_P_Flagpole", 17, 8, "S", 1), ("FT_P_DeckChair", 15, 3, "N", 1), ("FT_P_DeckChair", 16, 3, "N", 1),
         ("FT_P_Plant", 14, 8, "S", 1),
     ],
     roof=[(3, 1, 18, 10, 2)],
     fittings=[("FT_RF_Antenna", 8, 9, "S"), ("FT_RF_Dish", 10, 9, "S"), ("FT_RF_Solar", 12, 7, "S")])

# 18 ------------------------------------------------------------------------------------------------------------------
plan("18_cottage", "Family cottage", "12 x 8 m cottage with a 12 x 3 m timber deck, garden beds: 15 x 12 m",
     "A private home for a couple: living room, kitchen and dining, bedroom with a double bed, bathroom, deck.",
     levels={0: [
         "#ww#w##ww#w#   ",
         "#ooooo#oooo#   ",
         "#ooooo#oooo#   ",
         "#ooooo#oooo#   ",
         "#oooooidttt#   ",
         "#ooooo#otTT#   ",
         "#ooooododTT#   ",
         "#w#Dww###l##   ",
         "rvvvvvvvvvvr   ",
         "rvvvvvvvvvvr   ",
         "rrrYrrrrrrrr   ",
         "   ^           ",
     ]},
     rooms={"Living and kitchen": (3, 7, 0), "Bedroom": (8, 9, 0), "Bathroom": (9, 6, 0), "Hall": (7, 5, 0),
            "Deck": (5, 2, 0)},
     props=[
         ("FT_P_Sofa", 1, 6, "E"), ("FT_P_KitchenBench", 3, 10, "S"), ("FT_P_Fridge", 2, 10, "S"),
         ("FT_P_TableSquare", 3, 7, "S"), ("FT_P_Chair", 5, 7, "W"), ("FT_P_Chair", 5, 8, "W"),
         ("FT_P_Chair", 2, 8, "E"), ("FT_P_Bookcase", 1, 9, "E"), ("FT_P_Plant", 1, 5, "S"),
         ("FT_P_DoubleBed", 8, 9, "S"), ("FT_P_Wardrobe", 10, 8, "W"), ("FT_P_EndTable", 7, 10, "S"),
         ("FT_P_Shower", 10, 6, "S"), ("FT_P_Toilet", 10, 5, "W"), ("FT_P_Basin", 9, 6, "S"),
         ("FT_P_HammockChair", 6, 3, "S"), ("FT_P_HammockChair", 8, 3, "S"), ("FT_P_EndTable", 7, 3, "S"),
         ("FT_P_Plant", 1, 3, "S"), ("FT_P_Plant", 10, 3, "S"),
         ("FT_P_GardenBed", 13, 5, "E"), ("FT_P_GardenBed", 13, 8, "E"), ("FT_P_RainTank", 12, 10, "W"),
     ],
     roof=[(0, 1, 11, 11, 1)],
     fittings=[("FT_RF_Solar", 7, 8, "S"), ("FT_RF_Solar", 9, 8, "S")])

# 19 ------------------------------------------------------------------------------------------------------------------
plan("19_growhall", "Mech growing hall", "25 x 14 m hall, 6 m clear inside, control room under a lookout deck: 27 x 17 m",
     "Where the colony grows and mends its mechs: three great vats under a catwalk, two repair bays, core encoder, docks.",
     levels={
         0: ["#######################l#  ",
             "#.......................#  ",
             "#.......................w  ",
             "w.......................#  ",
             "#.......................w  ",
             "w.......................#  ",
             "#.......................#  ",
             "#jjdj#..................#  ",
             "#eeeej..................#  ",
             "geeeej..................#  ",
             "geeeej..................#  ",
             "#eeeej..................#  ",
             "#eeeej..................#  ",
             "#gg###D#ww#w#ww##RRRR#w##  ",
             "      ^          ////      ",
             "                 ////      ",
             "                 ////      "],
         1: ["#ll#ll#ll#ll#ll#ll#ll#l##  ",
             "#                       #  ",
             "#                       #  ",
             "w                       w  ",
             "#                       #  ",
             "w                       w  ",
             "#                       #  ",
             "#uurrr                  #  ",
             "#uuuuUqqqqqqqqqqqqqqqJ  #  ",
             "wuuuur                  w  ",
             "wuuuur                  w  ",
             "#uuuur                  #  ",
             "#uuuur                  #  ",
             "#gggg#ww#ww#ww#ww#ww#ww##  ",
             "                           ",
             "                           ",
             "                           "],
     },
     rooms={"Growing hall": (6, 5, 0), "Control room": (3, 7, 0), "Lookout deck": (3, 7, 1)},
     props=[
         ("FT_G_Vat", 7, 9, "S"), ("FT_G_Vat", 12, 9, "S"), ("FT_G_Vat", 17, 9, "S"),
         ("FT_G_RepairBay", 7, 4, "N"), ("FT_G_RepairBay", 12, 4, "N"),
         ("FT_Stair", 1, 10, "S"),
         ("FT_G_NutrientTanks", 5, 15, "S"), ("FT_G_PipeWall", 8, 15, "S"), ("FT_G_PipeWall", 10, 15, "S"),
         ("FT_P_Pump", 4, 15, "S"), ("FT_P_Pump", 5, 11, "E"),
         ("FT_G_Gestator", 13, 14, "S"), ("FT_G_CoreEncoder", 17, 14, "S"), ("FT_G_CoreRack", 22, 15, "S"),
         ("FT_G_CoreRack", 21, 15, "S"), ("FT_G_ChargeDock", 23, 12, "W"), ("FT_G_ChargeDock", 23, 10, "W"),
         ("FT_G_ChargeDock", 23, 8, "W"), ("FT_G_BodyHoist", 21, 4, "N"), ("FT_P_ToolWall", 23, 6, "W"),
         ("FT_P_Extinguisher", 1, 14, "E"), ("FT_P_Whiteboard", 1, 15, "S"), ("FT_P_HandCart", 2, 15, "S"),
         ("FT_P_WallLight", 11, 4, "N"), ("FT_P_WallLight", 16, 4, "N"),
         ("FT_P_WallLight", 23, 14, "W"), ("FT_P_WallLight", 1, 13, "E"), ("FT_P_WallLight", 12, 15, "S"),
         ("FT_P_WallLight", 16, 15, "S"), ("FT_P_WallLight", 20, 15, "S"),
         ("FT_P_ControlDesk", 4, 6, "W"), ("FT_P_OfficeChair", 3, 6, "E"), ("FT_P_ServerRack", 1, 4, "N"),
         ("FT_P_ServerRack", 2, 4, "N"), ("FT_P_Switchboard", 1, 6, "E"), ("FT_P_FileCabinet", 4, 4, "N"),
         ("FT_P_Desk", 1, 5, "E", 1), ("FT_P_OfficeChair", 2, 5, "W", 1), ("FT_P_FileCabinet", 1, 4, "N", 1),
         ("FT_P_Plant", 4, 4, "S", 1),
         ("FT_P_RainTank", 25, 15, "W"), ("FT_P_RainTank", 25, 13, "W"),
     ],
     roof=[(0, 3, 24, 16, 2)],
     fittings=[("FT_RF_Solar", 4, 6, "S"), ("FT_RF_Solar", 7, 6, "S"), ("FT_RF_Solar", 10, 6, "S"),
               ("FT_RF_Turbine", 14, 7, "S"), ("FT_RF_Turbine", 18, 7, "S")])

# 20 ------------------------------------------------------------------------------------------------------------------
plan("20_boathouse", "Boathouse and fishery", "21 x 10 m hall with an upstairs lookout, deck, slipway and jetty: 24 x 19 m",
     "Boats built and mended on the slip, nets and gear, and the whole catch: gutted, iced, cold-stored, smoked. The "
     "front row stands in the water.",
     levels={
         0: ["#ww#ww#ww#tltltl#p#p#   ",
             "#........iTTTTTTteeep   ",
             "w........iTTTTTTteeep   ",
             "#........iTTTTTTCeeeQ   ",
             "w........iTTTTTTteeep   ",
             "#........dTTTTTTtppp#   ",
             "w........iTTTTTTt...#   ",
             "#........iTTTTTTd...w   ",
             "#........iTTTTTTt...#   ",
             "#w#RRRR#w#gDg#g##lDl#   ",
             "        vvvvvvvvvvvvv   ",
             "        vvvvvvvvvvvvv   ",
             "        ^^              ",
             "                        ",
             "                        ",
             "                        ",
             "                        ",
             "                        ",
             "                        "],
         1: ["                #ww##   ",
             "                #uuu#   ",
             "                wuuuw   ",
             "                #uuu#   ",
             "                wuuuw   ",
             "                #uuu#   ",
             "                #uuuD   ",
             "                wuuu#   ",
             "                #uuuw   ",
             "                #ggg#   "] + ["                        "] * 9,
     },
     rooms={"Boat hall": (2, 13, 0), "Fish room": (12, 12, 0), "Cold room": (17, 15, 0), "Smokehouse": (18, 10, 0),
            "Lookout": (18, 13, 1)},
     props=[("Slipway", 3, 0, "S"), ("FT_K_SlipApron", 3, 7, "S")]
     + [("Jetty", i, j, "S") for j in range(0, 6) for i in (8, 9)]
     + [
         ("FT_B_Cradle", 3, 11, "S"), ("FT_B_BoatBench", 1, 14, "E"), ("FT_B_Outboard", 1, 12, "E"),
         ("FT_P_ToolWall", 1, 10, "E"), ("FT_P_ToolWall", 1, 17, "S"), ("FT_B_NetRack", 8, 14, "W"),
         ("FT_B_RopeWall", 8, 11, "W"), ("FT_P_Barrel", 8, 17, "S"),
         ("FT_B_GutTable", 11, 13, "S"), ("FT_B_IceMachine", 10, 17, "S"), ("FT_P_Sink", 12, 17, "S"),
         ("FT_B_FishBins", 14, 17, "S"), ("FT_B_FishBins", 15, 12, "W"), ("FT_P_HandCart", 10, 10, "E"),
         ("FT_P_ColdRack", 17, 17, "S"), ("FT_P_ColdRack", 19, 14, "W"),
         ("FT_B_Smoker", 19, 11, "W"), ("FT_B_DryingRack", 17, 12, "S"),
         ("FT_B_CrabPots", 14, 8, "S"), ("FT_B_CrabPots", 19, 7, "S"), ("FT_B_MooringPost", 10, 7, "S"),
         ("FT_B_MooringPost", 16, 7, "S"),
         ("FT_P_CommsDesk", 17, 10, "N", 1), ("FT_P_Bunk", 17, 16, "S", 1), ("FT_P_Bunk", 19, 16, "S", 1),
         ("FT_P_Locker", 18, 17, "S", 1), ("FT_P_Bookcase", 17, 13, "E", 1),
         ("FT_Stair", 21, 12, "W"), ("FT_P_RainTank", 21, 16, "E"), ("FT_P_RainTank", 21, 17, "E"),
     ],
     roof=[(0, 9, 15, 18, 1), (16, 9, 20, 18, 2)],
     fittings=[("FT_RF_Solar", 3, 11, "S"), ("FT_RF_Solar", 6, 11, "S"), ("FT_RF_Turbine", 12, 12, "S")])

# 21 ------------------------------------------------------------------------------------------------------------------
plan("21_armoury", "Colony armoury", "20 x 13 m concrete bunker in earth banks, 26 x 20 m with the banks",
     "Racks in tight rows that start empty and fill with the weapons the colony owns, crates behind a vault door, its own loading room.",
     levels={0: ["                          "] * 3 + [
         "   MMMMMMMMMMMMMMMMMMMM   ",
         "   M...M.........M....M   ",
         "   M...M....c....M....M   ",
         "   M...M....c....M....M   ",
         "   M...M....c....M....M   ",
         "   M...M....cHcBcM....M   ",
         "   M...M.........M....M   ",
         "   M...W.........X....M   ",
         "   M...M.........M....M   ",
         "   M...M.........M....M   ",
         "   M...M.........M....M   ",
         "   M...M.........M....M   ",
         "   MMMMMMMMMOOMMMMMOOMM   ",
         "            ^^     //     ",
         "                   //     ",
         "          IIIIII   //     ",
         "                          "]},
     rooms={"Weapon hall": (12, 6, 0), "Crate vault": (5, 9, 0), "Issue cage": (14, 12, 0), "Loading room": (19, 6, 0)},
     props=[("FT_K_Berm" + ("", "_B")[j % 4 // 2], 0, j, "W") for j in range(5, 17, 2)]
     + [("FT_K_Berm" + ("_B", "")[j % 4 // 2], 23, j, "E") for j in range(5, 17, 2)]
     + [("FT_K_Berm" + ("", "_B", "_B", "", "_B")[i // 2 % 5], i, 17, "N") for i in range(3, 23, 2)]
     + [
         ("FT_K_BermCorner", 0, 17, "W"), ("FT_K_BermCorner", 23, 17, "N"),
         ("FT_K_Wing", 0, 4, "S"), ("FT_K_WingR", 23, 4, "S"),
         ("FT_P_MeleeWall", 8, 5, "E"), ("FT_P_GunCase", 8, 7, "E"), ("FT_P_MeleeWall", 8, 10, "E"),
         ("FT_P_LongRack", 8, 12, "E"), ("FT_P_HeavyRack", 9, 15, "S"), ("FT_P_RowRack", 10, 5, "E"),
         ("FT_P_RowRack", 10, 11, "E"), ("FT_P_RowRack", 14, 5, "E"), ("FT_P_LongRack", 16, 5, "W"),
         ("FT_P_GunBench", 13, 12, "E"),
         ("FT_P_ArmourStand", 13, 15, "S"), ("FT_P_ArmourStand", 14, 15, "S"), ("FT_P_ArmourStand", 15, 15, "S"),
         ("FT_P_ArmourStand", 16, 15, "S"), ("FT_P_ArmourStand", 16, 14, "W"),
         ("FT_P_ArmourStand", 16, 13, "W"),
         ("FT_P_ShellRack", 4, 5, "E"), ("FT_P_ShellRack", 4, 11, "E"), ("FT_P_ShellRack", 6, 11, "W"),
         ("FT_P_ShellRack", 6, 5, "W"), ("FT_P_AmmoCrate", 4, 15, "S"), ("FT_P_AmmoCrate", 5, 15, "S"),
         ("FT_P_AmmoCrate", 6, 15, "S"), ("FT_P_Extinguisher", 4, 9, "E"),
         ("FT_P_RollerTable", 21, 6, "W"), ("FT_P_RollerTable", 21, 9, "W"), ("FT_P_PalletRack", 18, 15, "S"),
         ("FT_P_PalletStack", 18, 12, "E"), ("FT_P_PalletStack", 21, 13, "W"), ("FT_P_HandCart", 18, 5, "N"),
         ("FT_P_AmmoCrate", 21, 15, "S"), ("FT_P_CraneHoist", 19, 9, "S"),
         ("FT_P_Sandbags", 10, 2, "S"), ("FT_P_Sandbags", 15, 2, "S"), ("FT_P_AmmoCrate", 16, 3, "S"),
         ("FT_P_AmmoCrate", 9, 3, "S"), ("FT_P_RainTank", 17, 3, "S"), ("FT_P_RainTank", 4, 3, "S"),
         ("FT_P_LightningMast", 3, 16, "S", 1), ("FT_P_LightningMast", 22, 16, "S", 1), ("FT_P_VentStack", 7, 10, "S", 1),
         ("FT_P_VentStack", 17, 10, "S", 1)]
     + [("FT_P_Sandbags", i, 4, "S", 1) for i in (3, 4, 5, 6, 7, 10, 11, 12, 13, 14, 15, 20, 21, 22)],
     slab=[(3, 4, 22, 16, 1)],
     fittings=[("FT_RF_Solar", i, 7, "S") for i in (9, 11, 13)] + [("FT_RF_Antenna", 19, 12, "S")])
