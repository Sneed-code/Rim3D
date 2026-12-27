"""Frontier Tropical kit (sneed 2026-12-15): every piece the 18 preset buildings are made of (docs/design/preset-buildings.md).

One entry per piece: batch (which Astra run makes it), kind, size in cells [x along its front, y deep], the game def whose
behaviour it copies ("base"; None = set dressing with our numbers), material class (hit points, sounds, chunks), label,
what to model, and extras: parts (separate moving or see-through objects), storage (shown-item slots), ceiling (hangs),
wall (mounted on the wall behind it), loop/work sounds. layout.py and make_preset.py read this; so do the Astra briefs.
"""

KIT = {}


def P(name, batch, kind, size, base, mat, label, desc, **extra):
    KIT[name] = dict(name=name, batch=batch, kind=kind, size=list(size), base=base, mat=mat, label=label, desc=desc, **extra)


# ---------------------------------------------------------------- FT_Shell: walls, piers, doors, fences, gates (grid chars)
S = "FT_Shell"
P("FT_W_Block_A", S, "wall", (1, 1), "Wall", "block", "rendered block wall",
  "Exterior wall: 0.5 m concrete plinth band at the foot (z -0.5 to 0, below the floor: the wall stands on the plinth, flush with the plinth face, with a drip groove), "
  "then rendered concrete block (off-white, weathered, mould streaks under sills, red-dust splash at the foot) from "
  "the floor (z 0) to 3.0 m; a sage-green steel girt at 2.4 m. Inside face painted block, light warm grey.", char="#")
P("FT_W_Block_B", S, "wall", (1, 1), "Wall", "block", "rendered block wall",
  "As FT_W_Block_A with different staining, a conduit run and a small vent brick; used on every other cell.", char="#")
P("FT_W_Louvre", S, "wall", (1, 1), "Wall", "timber", "louvre window wall",
  "Block wall with a teak louvre window (0.9-2.2 m): sage-green steel frame, 8 angled teak blades as separate object "
  "<Piece>_Blades (pivot on the blade axis line, so the game can open/close them), insect mesh behind, safety-orange "
  "stencil tick on the frame.", char="w", parts=["Blades"])
P("FT_W_Vent", S, "wall", (1, 1), "Wall", "block", "high vent wall",
  "Block wall with a high teak louvre vent band (2.2-2.8 m) for cross-ventilation (as along every concept's eaves).", char="l")
P("FT_W_Glass", S, "wall", (1, 1), "Wall", "glass", "glazed window wall",
  "Block wall with a steel-framed glass window (0.9-2.4 m), the 6 mm pane a separate object <Piece>_Glass.", char="g",
  parts=["Glass"])
P("FT_W_Slit", S, "wall", (1, 1), "Wall", "block", "firing slit wall",
  "Thick block wall with a horizontal firing slit (1.2-1.5 m) and a sandbag sill inside, steel slit frame.", char="F")
P("FT_W_Heavy", S, "wall", (1, 1), "Wall", "block", "reinforced wall",
  "Reinforced block wall (prison, armoury, store): plain render, steel corner angles, no openings, both faces hard.", char="h")
P("FT_W_Pier", S, "wall", (1, 1), "Wall", "block", "wall pier",
  "Where walls meet (corner, tee, cross, end): a block pier with the sage-green steel portal post (0.2 m RHS) built in, "
  "downpipe clips; finishes on all four sides so any join looks right.", auto=True)
P("FT_W_PierInner", S, "wall", (1, 1), "Wall", "block", "inner wall pier",
  "Interior junction pier: painted block both ways, no plinth band showing (floors run to it).", auto=True)
P("FT_W_Inner", S, "wall", (1, 1), "Wall", "block", "inner wall",
  "Interior partition: painted block both faces, skirting, a power outlet and switch on one face.", char="i")
P("FT_W_Tile", S, "wall", (1, 1), "Wall", "block", "tiled wall",
  "Interior partition faced both sides with white 100 mm glazed tiles to 2.1 m then paint (clinic, wet rooms).", char="t")
P("FT_W_GlassInner", S, "wall", (1, 1), "Wall", "glass", "glazed partition",
  "Interior partition: 0.9 m block dado then steel-framed glazing to 2.7 m; pane object <Piece>_Glass.", char="j",
  parts=["Glass"])
P("FT_W_Panel", S, "wall", (1, 1), "Wall", "panel", "insulated panel wall",
  "Cold-store partition: 100 mm white insulated sandwich panel, aluminium cover strips, frost at the foot.", char="p")
P("FT_W_Cage", S, "wall", (1, 1), "Wall", "mesh", "cage wall",
  "Steel weld-mesh cage panel 3 m tall in a sage-green RHS frame (armoury, chemical cage, prison yard), see-through.", char="c")
P("FT_W_Hatch", S, "wall", (1, 1), "Wall", "steel", "serving hatch",
  "Inner wall with a 1.0 m wide serving hatch: stainless counter at 0.95 m, roller shutter box above.", char="H")
P("FT_W_Mesh", S, "wall", (1, 1), "Wall", "mesh", "insect screen",
  "Veranda insect screen: teak louvre dado (0-1.0 m), fine insect mesh above to 2.7 m, sage-green steel post at the "
  "cell's middle (holds the roof), top rail. Mostly see-through.", char="m")
P("FT_W_Rail", S, "wall", (1, 1), "Wall", "steel", "veranda rail",
  "Veranda/gallery/balcony edge: sage-green steel post at the outer half (holds the roof, 3 m) with a 1.1 m handrail, "
  "mid rail and mesh infill along the cell; yellow-capped where steps meet it.", char="r")
P("FT_W_Lattice", S, "wall", (1, 1), "Wall", "steel", "tower lattice",
  "Watchtower lattice: two angle-steel legs and cross bracing filling the 1 x 3 m cell side (stacks per level).", char="Z")
P("FT_W_CabinWall", S, "wall", (1, 1), "Wall", "steel", "lookout cabin wall",
  "Watchtower cabin side: 1.0 m steel plate half wall, open window above with a corner post to 2.4 m.", char="A")
P("FT_W_SecWall", S, "wall", (1, 1), "Wall", "concrete", "security wall",
  "Perimeter wall: 2.4 m precast concrete panel between sage-green posts, razor wire coil on top (separate object "
  "<Piece>_Wire), safety-orange stripe at the base.", char="z", parts=["Wire"])
P("FT_W_Cooler", S, "wall", (1, 1), "Cooler", "steel", "cold room cooler",
  "Block wall with a cold-room evaporator inside (fan as <Piece>_Fan, spins) and on the outside (-Y) a condensing unit "
  "on brackets under a small corrugated shade roof (outdoor fan <Piece>_FanOut). Outside unit may stand 0.8 m proud.",
  char="Q", parts=["Fan", "FanOut"], loop="FT_Cooler_Loop", power=200)
P("FT_W_PenRail", S, "fence", (1, 1), "Fence", "steel", "pen rail",
  "Animal pen divider: 1.3 m galvanised tube rails on sage-green posts, kick board at the foot.", char="x")
P("FT_Fence_Mesh", S, "fence", (1, 1), "Fence", "mesh", "chain-link fence",
  "Compound fence: 2.1 m chain-link on sage-green posts with a top rail and three strands of barbed wire.", char="f")
P("FT_Fence_Paddock", S, "fence", (1, 1), "Fence", "timber", "paddock fence",
  "Paddock post-and-rail: weathered hardwood posts, three rails, galvanised wire mesh at the foot.", char="k")
# Doors: the frame is the piece, the leaf a separate object <Piece>_Leaf with its origin on the pivot.
P("FT_D_Timber", S, "door", (1, 1), "Door", "timber", "louvre door",
  "Exterior teak door 0.9 x 2.1 m with a louvred upper panel, brass lever, caged bulkhead light over it (emissive), "
  "sage-green steel frame in the block wall. Leaf hinges, swings in.", char="D", parts=["Leaf"], motion="hinge")
P("FT_D_Inner", S, "door", (1, 1), "Door", "timber", "inner door",
  "Interior flush timber door 0.82 x 2.04 m, painted frame, kick plate.", char="d", parts=["Leaf"], motion="hinge")
P("FT_D_Screen", S, "door", (1, 1), "Door", "mesh", "screen door",
  "Veranda screen door: teak frame, insect mesh, spring closer, in the mesh-screen wall.", char="S", parts=["Leaf"],
  motion="hinge")
P("FT_D_Steel", S, "door", (1, 1), "Door", "steel", "steel door",
  "Security steel door 0.9 x 2.1 m: heavy frame, vision slot, deadbolt, hazard-stripe jambs.", char="X", parts=["Leaf"],
  motion="hinge")
P("FT_D_Cold", S, "door", (1, 1), "Door", "panel", "cold room door",
  "Insulated cold-room door: white panel leaf with heavy chrome hinges and latch, strip curtain behind it as "
  "<Piece>_Strips (sways), frost round the seal.", char="C", parts=["Leaf", "Strips"], motion="hinge")
P("FT_D_Bars", S, "door", (1, 1), "Door", "steel", "bar gate",
  "Cell/cage gate: steel bars in a frame with a food slot and a heavy lock, slides sideways into the wall.", char="B",
  parts=["Leaf"], motion="slide")
P("FT_D_Roller", S, "door", (1, 1), "Door", "steel", "roller door",
  "1 m segment of a ribbed steel roller door 2.6 m tall (neighbours make one door), the curtain rolls up into a drum "
  "hood; a short cantilevered corrugated awning above the opening outside; yellow bollard at free ends.", char="R",
  parts=["Leaf"], motion="lift", distance=2.6)
P("FT_D_Gate", S, "door", (1, 1), "Door", "steel", "vehicle gate",
  "1 m segment of the gatehouse's sliding vehicle gate: sage-green steel frame with diagonal bracing and plate, "
  "hazard stripes on the leading edge, wheel at the foot; slides sideways.", char="V", parts=["Leaf"], motion="slide")
P("FT_D_FenceGate", S, "door", (1, 1), "FenceGate", "mesh", "fence gate",
  "Chain-link gate leaf in a sage-green frame with drop bolt, matching FT_Fence_Mesh.", char="G", parts=["Leaf"],
  motion="hinge")
P("FT_D_RailGate", S, "door", (1, 1), "Door", "steel", "rail gate",
  "Low gate in a veranda rail: sage-green frame, mesh infill, self-closing hinge.", char="Y", parts=["Leaf"],
  motion="hinge")
P("FT_D_PenGate", S, "door", (1, 1), "FenceGate", "steel", "pen gate",
  "Galvanised tube pen gate on a sage-green post, chain latch.", char="E", parts=["Leaf"], motion="hinge")
P("FT_D_PaddockGate", S, "door", (1, 1), "FenceGate", "timber", "paddock gate",
  "Hardwood farm gate with diagonal brace on galvanised hinges.", char="K", parts=["Leaf"], motion="hinge")

# ---------------------------------------------------------------- FT_Base: floors, access, upper floors, ceilings, roof set
B = "FT_Base"
P("FT_F_Concrete", B, "terrain", (1, 1), "FT_Plinth", "concrete", "plinth floor",
  "Floor style (a 4K tileable material set the game lays on the plinth): power-floated concrete, sealed, faint trowel "
  "swirls, hairline cracks, macro variation so 20 m of it never repeats.", char=".")
P("FT_F_Tile", B, "terrain", (1, 1), "FT_Plinth", "concrete", "tiled floor",
  "Floor style: 300 mm white non-slip tiles and grey grout on top (clinic, wet rooms).", char="T")
P("FT_F_Epoxy", B, "terrain", (1, 1), "FT_Plinth", "concrete", "epoxy floor",
  "Floor style: pale grey epoxy coat (lab, cold store, server room); a drain grate on some cells.", char="e")
P("FT_F_Timber", B, "terrain", (1, 1), "FT_Plinth", "timber", "timber floor",
  "Floor style: teak strip boards (homes, rec hall, offices).", char="o")
P("FT_F_Barn", B, "terrain", (1, 1), "FT_Plinth", "concrete", "barn floor",
  "Floor style: grooved concrete (anti-slip, 40 mm grooves), dung and straw stains.", char="n")
P("FT_F_Straw", B, "terrain", (1, 1), "FT_Plinth", "concrete", "straw bedding",
  "Floor style: barn floor under a straw bedding layer (strands as real geometry at the surface).", char="y")
P("FT_F_Stage", B, "terrain", (1, 1), "FT_Plinth", "timber", "stage",
  "Floor style: dark-stained stage boards (the stage cells' ground is 0.25 m higher; the skirt is FT_K_Skirt).", char="P")
P("FT_F_Deck", B, "terrain", (1, 1), "FT_Plinth", "timber", "veranda deck",
  "Floor style: weathered hardwood decking boards with dark 6 mm gaps (relief in the normal and height maps).",
  char="v")
P("FT_F_Dock", B, "terrain", (1, 1), "FT_Plinth", "concrete", "dock",
  "Floor style: broom-finished dock concrete, tyre marks.", char=",")
P("FT_K_Skirt", B, "trim", (1, 1), None, "concrete", "plinth skirt",
  "Drawn by the game along every plinth edge without a wall: the 0.5 m board-formed concrete face from the ground to the "
  "plinth top, a 0.4 m pier at the cell's middle, drip edge; dock version FT_K_SkirtDock adds a rubber buffer and "
  "yellow-black edge paint (two objects in one file: FT_K_Skirt and FT_K_SkirtDock).", auto=True)
P("FT_K_SkirtCorner", B, "trim", (1, 1), None, "concrete", "plinth skirt corner",
  "Outer corner of the skirt (faces -Y and -X), with a corner pier.", auto=True)
P("FT_F_Yard", B, "terrain", (1, 1), "FT_Ground", "concrete", "yard slab",
  "Floor style for ground-level yards: concrete apron with oil stains, cracks with grass.", char="_")
P("FT_F_BeaconPad", B, "terrain", (1, 1), "FT_Ground", "concrete", "beacon pad",
  "Floor style: concrete with yellow hazard chevrons; a 3 x 3 m pattern (decal atlas, the game picks the cell's ninth).",
  char="b")
P("FT_Steps", B, "access", (1, 1), "FT_Steps", "concrete", "plinth steps",
  "Three concrete steps from the ground (z 0) up to the plinth (z 0.5), front (-Y) the bottom step, safety-yellow "
  "steel handrails both sides, yellow step nosings.", char="^")
P("FT_Ramp", B, "access", (1, 3), "FT_Ramp", "concrete", "plinth ramp",
  "Ramp 1 m wide, 3 m long: z 0 at its front (-Y) end to z 0.5 at the back; grooved concrete with a steel "
  "checker-plate lip, wheel kerbs, yellow bollard at the front corners.", char="/")
P("FT_Stair", B, "access", (1, 3), "Stairs", "steel", "steel stair",
  "External steel stair 1 x 3 cells climbing 3.0 m toward +Y: sage-green stringers, galvanised grating treads, yellow "
  "handrails both sides, a landing plate at the top.")
P("FT_Ladder", B, "access", (1, 1), "Ladder", "steel", "caged ladder",
  "Steel ladder 3 m with a safety cage, climbing on the cell's +Y side.")
P("FT_U_Floor", B, "upper", (1, 1), "UpperFloor", "timber", "upper floor",
  "Habitable upper floor cell (top z 0, game puts it at 3 m per level): vinyl-plank or timber top; underside (z -0.25 "
  "to 0) exposed sage-green steel joists, ply soffit, a light strip on some cells.", char="u")
P("FT_U_Gallery", B, "upper", (1, 1), "UpperFloor", "steel", "gallery deck",
  "Open gallery/balcony/walkway cell: galvanised grating on sage-green steel joists, toe board where it meets a rail.",
  char="U")
P("FT_U_Ceiling", B, "upper", (1, 1), "UpperFloor", "steel", "roof ceiling",
  "The ceiling under every roof: from below, exposed sage-green steel purlins over foil insulation with battens "
  "(the concepts' open roof look), a light strip on some cells; top a plain plywood roof-deck (builders walk on it).",
  auto=True)
P("FT_U_MeshRoof", B, "upper", (1, 1), "UpperFloor", "mesh", "mesh roof",
  "Exercise-yard cage roof: weld mesh in a steel frame, see-through, rain passes (looks only).", auto=True)
# Roof set: used by the game's pitched-roof drawer for the Frontier Tropical style (code task in the design doc).
P("FT_R_Sheet", B, "roof", (1, 1), None, "steel", "corrugated roof",
  "One 1 x 1 m slope segment of weathered off-white corrugated iron (76 mm profile), 8 cm thick incl. purlin, rust "
  "blooms at laps and fixings, lichen near the eaves, the sheet laps every 1 m; drawn tilted by the game.")
P("FT_R_Ridge", B, "roof", (1, 1), None, "steel", "ridge cap", "Roll-top ridge capping segment, 1 m.")
P("FT_R_Eave", B, "roof", (1, 1), None, "steel", "eave and gutter",
  "Eave edge 1 m: deep 0.6 m overhang with sage-green rafter tails, quad gutter with leaf litter, drip edge.")
P("FT_R_Barge", B, "roof", (1, 1), None, "steel", "barge flashing", "Gable-end barge flashing and fascia segment, 1 m.")
P("FT_R_GableVent", B, "roof", (1, 1), None, "timber", "gable louvre",
  "Gable-end infill cell: corrugated cladding with a teak louvre vent (the game clips it to the gable triangle).")
P("FT_RF_Solar", B, "roofFitting", (2, 1), "FT_RoofSolar", "glass", "roof solar panel",
  "Two framed PV modules on low rails, for the roof slope.", power=-212)
P("FT_RF_Tanks", B, "roofFitting", (2, 1), None, "steel", "roof water tanks",
  "Two sage-green 1,000 l poly tanks on a steel stand with pipework (as on the apartments and mess roofs).")
P("FT_RF_Turbine", B, "roofFitting", (1, 1), None, "steel", "roof vent",
  "Whirlybird roof ventilator; the cowl <Piece>_Cowl spins in the wind.", parts=["Cowl"])
P("FT_RF_Dish", B, "roofFitting", (1, 1), None, "steel", "satellite dish", "1.2 m dish on a roof mount.")
P("FT_RF_Antenna", B, "roofFitting", (1, 1), None, "steel", "antenna mast",
  "Roof antenna mast 3 m with two whips and a red aviation light (emissive).")

# ---------------------------------------------------------------- props (P = set dressing unless base is given)
L, C, W_, Q = "FT_Props_Living", "FT_Props_Care", "FT_Props_Work", "FT_Props_Social"
# Shared fittings (made in the Living batch).
P("FT_P_CeilingLight", L, "prop", (1, 1), "CeilingLamp", "steel", "industrial light",
  "Pendant industrial light: enamel shade, cage, warm LED (emissive), hangs from a 3 m ceiling.", ceiling=True)
P("FT_P_CeilingFan", L, "prop", (1, 1), "FT_Fan", "steel", "ceiling fan",
  "1.4 m ceiling fan, 4 timber-look blades as <Piece>_Blades (spins), brushed motor.", ceiling=True, parts=["Blades"],
  loop="FT_Fan_Loop", power=60)
P("FT_P_WallLight", L, "prop", (1, 1), "WallLamp", "steel", "bulkhead light",
  "Caged bulkhead wall light (emissive).", wall=True)
P("FT_P_Extinguisher", L, "prop", (1, 1), None, "steel", "fire extinguisher",
  "Red extinguisher on a wall bracket with a sign plate (no text, pictogram only).", wall=True)
P("FT_P_RainTank", L, "prop", (1, 1), None, "steel", "rain tank",
  "Sage-green 2,000 l corrugated poly rain tank on a block stand, with a downpipe to eave height (3.4 m), tap.")
P("FT_P_Plant", L, "prop", (1, 1), "PottedPalm", "fabric", "potted palm", "Potted tropical palm in a glazed pot.")
P("FT_P_Bollard", L, "prop", (1, 1), "FT_Bollard", "steel", "bollard", "Yellow steel bollard 1 m, concrete-filled.")
# Living.
P("FT_P_DoubleBed", L, "prop", (2, 2), "DoubleBed", "timber", "double bed",
  "Teak double bed, linen in sage and off-white, two pillows, a folded throw; mosquito net frame as <Piece>_Net "
  "(hideable).", parts=["Net"])
P("FT_P_Bed", L, "prop", (1, 2), "Bed", "steel", "camp bed",
  "Single steel-frame bed, olive blanket, pillow, mosquito net on a frame as <Piece>_Net.", parts=["Net"])
P("FT_P_Bunk", L, "prop", (1, 2), "Bed", "steel", "bunk bed",
  "Two-tier steel bunk with ladder, two mattresses, olive blankets, nets as <Piece>_Net. Sleeps two (code task).",
  parts=["Net"], sleepingSlots=2)
P("FT_P_Footlocker", L, "prop", (1, 1), "FT_Box", "steel", "footlocker",
  "Olive steel footlocker 0.9 x 0.45 x 0.45 m; lid as <Piece>_Lid (opens); inside one slot shows the stored items.",
  parts=["Lid"], storage={"slots": 1, "stores": ["Apparel", "Weapons", "Items"]})
P("FT_P_Wardrobe", L, "prop", (2, 1), "Dresser", "timber", "wardrobe",
  "Teak two-door wardrobe 2.0 m tall, doors as <Piece>_DoorL/_DoorR; hanging rail and shelves inside are slots "
  "(clothes stored are shown on the rail).", parts=["DoorL", "DoorR"], storage={"slots": 6, "stores": ["Apparel"]})
P("FT_P_Locker", L, "prop", (1, 1), "Dresser", "steel", "locker",
  "Bank of two grey steel lockers with vents and padlocks; door <Piece>_Door; slots inside.", parts=["Door"],
  storage={"slots": 2, "stores": ["Apparel"]})
P("FT_P_Desk", L, "prop", (2, 1), "Table1x2", "timber", "desk",
  "Teak and steel desk with a drawer pedestal, desk lamp (emissive), a few papers.")
P("FT_P_Chair", L, "prop", (1, 1), "DiningChair", "timber", "chair", "Teak slat chair on a steel frame.")
P("FT_P_OfficeChair", L, "prop", (1, 1), "DiningChair", "fabric", "office chair", "Grey mesh office chair on castors.")
P("FT_P_Kitchenette", L, "prop", (2, 1), "ElectricStove", "steel", "kitchenette",
  "Kitchenette bench: two-plate hob, small sink, teak top, sage-green cupboards, shelf above with a kettle.", power=350)
P("FT_P_KitchenBench", L, "prop", (3, 1), "ElectricStove", "steel", "kitchen bench",
  "Family kitchen run: oven and four-plate cooker, sink, teak top, open shelves with jars above.", power=350)
P("FT_P_Fridge", L, "prop", (1, 1), "FT_Fridge", "steel", "fridge",
  "Stainless upright fridge 1.8 m, door <Piece>_Door; three shelf slots inside show the food stored.",
  parts=["Door"], storage={"slots": 3, "stores": ["Food"]}, loop="FT_Fridge_Loop", power=120)
P("FT_P_Shower", L, "prop", (1, 1), None, "glass", "shower",
  "Tiled shower corner with glass screen (<Piece>_Glass), chrome rose, drain.", parts=["Glass"])
P("FT_P_Toilet", L, "prop", (1, 1), None, "ceramic", "toilet", "White ceramic toilet with cistern, paper holder.")
P("FT_P_Basin", L, "prop", (1, 1), None, "ceramic", "basin", "Wall basin on a teak vanity, mirror and shelf above.")
P("FT_P_Sofa", L, "prop", (2, 1), "Couch", "fabric", "sofa", "Teak-framed sofa with sage canvas cushions, two prints.")
P("FT_P_Armchair", L, "prop", (1, 1), "Armchair", "fabric", "armchair", "Planter's armchair: teak frame, canvas seat.")
P("FT_P_HammockChair", L, "prop", (1, 1), "Armchair", "fabric", "hammock chair",
  "Macrame hammock chair hanging from a steel stand, cushion; the chair <Piece>_Swing sways.", parts=["Swing"])
P("FT_P_CoffeeTable", L, "prop", (2, 1), "CoffeeTable", "timber", "coffee table", "Low teak trunk-style table.")
P("FT_P_EndTable", L, "prop", (1, 1), "EndTable", "timber", "side table", "Teak side table with a lamp.")
P("FT_P_TableSquare", L, "prop", (2, 2), "Table2x2", "timber", "dining table", "Square teak table for four.")
P("FT_P_Bookcase", L, "prop", (2, 1), "Bookcase", "timber", "bookcase",
  "Teak bookcase 2.0 m, four shelves as 8 slots (books stored are shown).", storage={"slots": 8, "stores": ["Books"]})
P("FT_P_Shelf", L, "prop", (2, 1), "Shelf", "steel", "steel shelf",
  "Grey steel shelving 2.0 m, four levels as 8 slots (whatever is stored stands on them).",
  storage={"slots": 8, "stores": ["Items"]})
P("FT_P_FileCabinet", L, "prop", (1, 1), None, "steel", "filing cabinet", "Four-drawer grey steel filing cabinet.")
P("FT_P_Washer", L, "prop", (1, 1), None, "steel", "washing machine",
  "Front-load washer with a dryer stacked on it; drum <Piece>_Drum turns.", parts=["Drum"], loop="FT_Washer_Loop",
  power=200)
P("FT_P_TV", L, "prop", (2, 1), "FlatscreenTelevision", "electronics", "wall screen",
  "Flat screen on a wall bracket over a low teak cabinet; screen emissive.", power=330)
P("FT_P_GardenBed", L, "prop", (2, 1), "PlanterLong", "timber", "garden bed",
  "Raised hardwood veggie bed with soil (plants grown in it are drawn by the game), a bamboo trellis.")
# Care: food and medical.
P("FT_P_MessTable", C, "prop", (4, 2), "Table2x4", "timber", "mess table",
  "Long teak mess table 4 x 1 m on sage-green steel legs (the 2nd metre of depth is the sitting space), condiments.")
P("FT_P_MessBench", C, "prop", (4, 1), "Pew", "timber", "mess bench", "Teak bench 4 m on steel legs.")
P("FT_P_Stove", C, "prop", (3, 1), "ElectricStove", "steel", "commercial stove",
  "Commercial range: six burners, two ovens, stainless hood with flue as one piece, pots on it.", power=350)
P("FT_P_Butcher", C, "prop", (2, 1), "ButcherTable", "steel", "butcher table",
  "Stainless butcher bench with a hardwood block, knives on a magnet rail, hooks over it.")
P("FT_P_Sink", C, "prop", (2, 1), None, "steel", "kitchen sink", "Double stainless sink bench with a spray tap.")
P("FT_P_PantryShelf", C, "prop", (2, 1), "Shelf", "steel", "pantry shelf",
  "Wire pantry shelving, four levels, 8 slots (sacks, jars and tins stored are shown).",
  storage={"slots": 8, "stores": ["Food"]})
P("FT_P_ColdRack", C, "prop", (2, 1), "Shelf", "steel", "cold room rack",
  "Galvanised cold-room rack 2.2 m, frosted, five levels as 10 slots.", storage={"slots": 10, "stores": ["Food", "Medicine"]})
P("FT_P_CarcassRail", C, "prop", (3, 1), "Shelf", "steel", "carcass rail",
  "Overhead rail on posts with 6 sliding hooks; each hook a slot where stored meat or corpses hang.",
  storage={"slots": 6, "stores": ["Meat", "Corpses"]})
P("FT_P_ColdSuitRack", C, "prop", (1, 1), "Dresser", "steel", "cold suit rack",
  "Wall hooks and a bench; 3 hook slots show stored jackets, boots below.", storage={"slots": 3, "stores": ["Apparel"]})
P("FT_P_HospitalBed", C, "prop", (1, 2), "HospitalBed", "steel", "hospital bed",
  "Adjustable hospital bed with rails, white linen, sage blanket, IV pole.")
P("FT_P_OpTable", C, "prop", (1, 2), "HospitalBed", "steel", "operating table",
  "Surgical table with a twin-head operating light on an arm (lights emissive), instrument tray.")
P("FT_P_Monitor", C, "prop", (1, 1), "VitalsMonitor", "electronics", "vitals monitor",
  "Vitals monitor on a wheeled stand, screen emissive with traces.", power=80)
P("FT_P_MedCabinet", C, "prop", (1, 1), "Shelf", "steel", "medicine cabinet",
  "White steel cabinet with glass doors (<Piece>_Glass), 4 slots (medicine stored is shown).", parts=["Glass"],
  storage={"slots": 4, "stores": ["Medicine"]})
P("FT_P_MedShelf", C, "prop", (2, 1), "Shelf", "steel", "medical store shelf",
  "Locked white steel shelving, 8 slots.", storage={"slots": 8, "stores": ["Medicine", "Drugs"]})
P("FT_P_MedFridge", C, "prop", (1, 1), "FT_Fridge", "steel", "medicine fridge",
  "Glass-door pharmacy fridge, 3 slots.", parts=["Door"], storage={"slots": 3, "stores": ["Medicine"]},
  loop="FT_Fridge_Loop", power=120)
P("FT_P_Trolley", C, "prop", (1, 1), None, "steel", "medical trolley", "Stainless dressing trolley, kidney dishes.")
P("FT_P_WaitingBench", C, "prop", (2, 1), "Pew", "timber", "waiting bench", "Slatted teak bench, steel frame.")
# Work.
P("FT_P_PalletRack", W_, "prop", (3, 1), "Shelf", "steel", "pallet racking",
  "Heavy pallet racking 3 m long, 2.8 m tall (under the 3 m ceiling), orange beams, sage uprights, three "
  "levels of two pallet bays = 6 slots, each a pallet the stored items stand on.", storage={"slots": 6, "stores": ["Items"]})
P("FT_P_PalletStack", W_, "prop", (1, 1), "Shelf", "timber", "pallet",
  "A timber pallet on the floor (one slot, stored items stacked on it).", storage={"slots": 1, "stores": ["Items"]})
P("FT_P_Forklift", W_, "prop", (1, 2), None, "steel", "forklift",
  "Small electric forklift (cream and grey), forks lowered; set dressing.")
P("FT_P_HandCart", W_, "prop", (1, 1), None, "steel", "hand truck", "Two-wheel hand truck leaning on a stack.")
P("FT_P_MaterialRack", W_, "prop", (3, 1), "Shelf", "steel", "material rack",
  "Cantilever steel rack for bar, pipe and planks, three arms levels = 6 slots.",
  storage={"slots": 6, "stores": ["Resources"]})
P("FT_P_Forge", W_, "prop", (3, 1), "FueledSmithy", "steel", "forge",
  "Brick forge with a steel hood and flue, coal bed glowing (emissive, flickers), tongs, quench tank at one end.",
  loop="FT_Forge_Loop", work="FT_Smith_Work")
P("FT_P_Anvil", W_, "prop", (1, 1), "FT_Facility", "steel", "anvil", "Anvil on a hardwood stump with a hammer.")
P("FT_P_Lathe", W_, "prop", (3, 1), "MachiningTable", "steel", "machining bench",
  "Metal lathe on a bench with a chuck (<Piece>_Chuck spins), swarf, tool rack.", parts=["Chuck"], power=420,
  work="FT_Machine_Work")
P("FT_P_DrillPress", W_, "prop", (1, 1), "FT_Facility", "steel", "drill press", "Floor drill press, green paint.")
P("FT_P_FabBench", W_, "prop", (5, 2), "FabricationBench", "steel", "fabrication bench",
  "Fabrication bench 5 x 1 m with a robot arm, magnifier lamp, parts bins, screen (emissive).", power=250,
  work="FT_Fab_Work")
P("FT_P_TailorBench", W_, "prop", (3, 1), "TailorBenchElectric", "timber", "tailoring bench",
  "Sewing bench with an electric sewing machine, cutting mat, fabric rolls on a rack.", power=210, work="FT_Sew_Work")
P("FT_P_Stonecutter", W_, "prop", (3, 1), "StonecutterTable", "steel", "stonecutter",
  "Wet saw table with a diamond blade (<Piece>_Blade), water tray, stone blocks.", parts=["Blade"], work="FT_Stone_Work")
P("FT_P_ToolWall", W_, "prop", (2, 1), "ToolCabinet", "steel", "tool wall",
  "Pegboard tool wall over a red roller cabinet (tools hang in outline).", wall=True)
P("FT_P_CraneBeam", W_, "prop", (1, 1), None, "steel", "gantry beam",
  "1 m segment of a yellow overhead gantry beam hung at 2.9 m; FT_P_CraneHoist is the hoist segment.", ceiling=True)
P("FT_P_CraneHoist", W_, "prop", (1, 1), None, "steel", "gantry hoist",
  "Beam segment with the chain hoist, hook <Piece>_Hook (swings).", ceiling=True, parts=["Hook"])
P("FT_P_ResearchBench", W_, "prop", (3, 2), "SimpleResearchBench", "steel", "research bench",
  "Lab bench 3 x 1 m: microscope, sample racks, a terminal (emissive), stools tucked under; 2nd metre is the work "
  "space.", work="FT_Lab_Work")
P("FT_P_HiTechBench", W_, "prop", (5, 2), "HiTechResearchBench", "electronics", "hi-tech research bench",
  "Long lab bench with screens, a robot arm, sealed sample cabinet, fume hood at one end.", power=250, work="FT_Lab_Work")
P("FT_P_MultiAnalyzer", W_, "prop", (2, 2), "MultiAnalyzer", "electronics", "multi-analyzer",
  "Analyzer cabinet with a glass sample chamber (<Piece>_Glass) and status lights.", parts=["Glass"], power=200,
  loop="FT_Lab_Loop")
P("FT_P_ServerRack", W_, "prop", (1, 1), "ServerRack", "electronics", "server rack",
  "19-inch rack 2.1 m with blinking LEDs (emissive), cable bundles.", loop="FT_Server_Loop", power=100)
P("FT_P_Whiteboard", W_, "prop", (1, 1), None, "steel", "whiteboard",
  "Wall whiteboard 1.8 m with marker scribbles (diagrams only, no words).", wall=True)
P("FT_P_PlantRack", W_, "prop", (2, 1), "Shelf", "steel", "sample plant rack",
  "Three-level steel rack with grow strips (emissive), 6 slots show stored plants and seeds.",
  storage={"slots": 6, "stores": ["Plants", "Items"]})
P("FT_P_StandingLamp", W_, "prop", (1, 1), "StandingLamp", "steel", "reading lamp", "Brass reading lamp.")
P("FT_P_Generator", W_, "prop", (2, 2), "ChemfuelGenerator", "steel", "generator",
  "Olive-green diesel genset on a skid: engine, alternator, radiator fan (<Piece>_Fan), exhaust up through the roof.",
  parts=["Fan"], loop="FT_Generator_Loop")
P("FT_P_BatteryBank", W_, "prop", (1, 2), "Battery", "electronics", "battery bank",
  "Rack of grey battery modules with charge LEDs and cabling.", loop="FT_Battery_Loop")
P("FT_P_ControlDesk", W_, "prop", (2, 1), None, "electronics", "control desk",
  "Power control desk: switch panel, two screens with grid diagrams (emissive), phone.", power=80)
P("FT_P_Switchboard", W_, "prop", (1, 1), None, "electronics", "switchboard",
  "Grey electrical switchboard cabinet with hazard stickers (pictograms).", wall=True, loop="FT_Hum_Loop")
P("FT_P_FuelTank", W_, "prop", (4, 3), "FT_Tank", "steel", "bunded fuel tank",
  "Horizontal 10,000 l fuel tank on saddles inside a low concrete bund, gauge, pump, hazard diamond pictogram.",
  storage={"tank": "Chemfuel"})
P("FT_P_SolarArray", W_, "prop", (4, 4), "SolarGenerator", "glass", "solar array",
  "Ground-mount solar array: 8 PV modules on a tilted steel frame.")
P("FT_P_WindTurbine", W_, "prop", (5, 2), "WindTurbine", "steel", "wind turbine",
  "Small lattice-mast wind turbine 9 m, three-blade rotor <Piece>_Rotor (spins), tail vane.", parts=["Rotor"],
  loop="FT_Wind_Loop")
P("FT_P_HydroRack", W_, "prop", (4, 1), "FT_Hydro", "steel", "hydroponic rack",
  "Three-tier hydroponic rack 4 m: white trays, purple-white grow lights (emissive) on each tier, pipes; each tier's "
  "plants are the game's (12 plant slots).", storage={"plants": 12}, power=280, loop="FT_Hydro_Loop")
P("FT_P_NutrientTank", W_, "prop", (1, 1), None, "steel", "nutrient tank",
  "Translucent 500 l tank with level line, dosing pump and pipes.")
P("FT_P_Pump", W_, "prop", (1, 1), None, "steel", "pump skid", "Blue pump on a skid with valves.", loop="FT_Pump_Loop",
  power=100)
P("FT_P_HarvestTable", W_, "prop", (2, 1), "Table1x2", "steel", "harvest table", "Stainless table with crates and scales.")
P("FT_P_Refinery", C, "prop", (3, 2), "BiofuelRefinery", "steel", "refinery",
  "Chemfuel refinery: two stainless reactor tanks, pipework, valves, a gauge panel, pump.", loop="FT_Refinery_Loop",
  power=170)
P("FT_P_DistillColumn", C, "prop", (1, 1), None, "steel", "distillation column",
  "2.9 m stainless column with ladder rungs, insulation, gauges.")
P("FT_P_DrumFiller", C, "prop", (2, 1), None, "steel", "drum filling station",
  "Drum filling frame with a hose and nozzle, one drum on a scale.")
P("FT_P_DrumRack", C, "prop", (2, 1), "Shelf", "steel", "drum rack",
  "Two-level drum rack, 4 slots: stored chemfuel/barrels are shown as drums.", storage={"slots": 4, "stores": ["Fuel", "Items"]})
P("FT_P_BrewKettle", C, "prop", (2, 2), "FT_Brewery", "steel", "brew kettle",
  "Copper-clad brew kettle and mash tun on a platform with a stair, steam vent.", loop="FT_Brew_Loop")
P("FT_P_FermentTank", C, "prop", (1, 1), None, "steel", "fermenter", "Conical stainless fermenter on legs, valve.")
P("FT_P_Barrel", C, "prop", (1, 1), "FermentingBarrel", "timber", "fermenting barrel",
  "Oak barrel on a cradle with a tap and airlock.")
P("FT_P_DrugLab", C, "prop", (3, 1), "DrugLab", "steel", "drug lab",
  "Chemistry bench: glassware, hot plate, balance, fume hood (glass sash <Piece>_Glass).", parts=["Glass"], power=100)
# Social: security, trade, recreation, animals, command.
P("FT_P_CellBed", Q, "prop", (1, 2), "Bed", "steel", "cell bunk", "Steel cell bed bolted to the wall, thin mattress.")
P("FT_P_CellToilet", Q, "prop", (1, 1), None, "steel", "cell toilet", "Stainless toilet-basin combo.")
P("FT_P_GuardDesk", Q, "prop", (2, 1), None, "electronics", "guard desk",
  "Guard desk with three CCTV screens (emissive), radio, logbook.", power=80)
P("FT_P_CCTV", Q, "prop", (1, 1), None, "electronics", "camera", "Wall camera on a bracket, red LED.", wall=True)
P("FT_P_YardBench", Q, "prop", (2, 1), "Pew", "concrete", "yard bench", "Concrete bench with a steel seat.")
P("FT_P_PullUpBar", Q, "prop", (1, 1), None, "steel", "pull-up bar", "Pull-up/dip station, worn grips.")
P("FT_P_Sandbags", Q, "prop", (1, 1), "Sandbags", "fabric", "sandbags",
  "Waist-high stacked sandbags (olive/tan), sagging naturally.")
P("FT_P_WeaponRack", Q, "prop", (2, 1), "Shelf", "steel", "weapon rack",
  "Steel rifle rack with 6 upright slots and a shelf; weapons stored are shown in them.",
  storage={"slots": 6, "stores": ["Weapons"]})
P("FT_P_Searchlight", Q, "prop", (1, 1), "FT_Searchlight", "steel", "searchlight",
  "Searchlight on a yoke; the head <Piece>_Head turns, lens emissive.", parts=["Head"], power=200)
P("FT_P_MarketCounter", Q, "prop", (3, 1), "FT_Counter", "timber", "market counter",
  "Timber market counter with a scale and a cash box; 3 top slots show items for sale.",
  storage={"slots": 3, "stores": ["Items"]})
P("FT_P_ProduceStall", Q, "prop", (2, 1), "Shelf", "timber", "produce stall",
  "Tilted timber crate stall, 4 crate slots (stored food/goods are shown in the crates).",
  storage={"slots": 4, "stores": ["Food", "Items"]})
P("FT_P_CommsDesk", Q, "prop", (3, 2), "CommsConsole", "electronics", "comms desk",
  "Comms desk: radio stack, two screens (emissive), microphone, headset, wall chart; 2nd metre is the seat space.",
  power=200, loop="FT_Comms_Loop")
P("FT_P_Safe", Q, "prop", (1, 1), "Shelf", "steel", "safe",
  "Heavy safe with a dial, door <Piece>_Door; 2 slots (silver and valuables stored are shown).", parts=["Door"],
  storage={"slots": 2, "stores": ["Silver", "Valuables"]})
P("FT_P_TradeBeacon", Q, "prop", (1, 1), "OrbitalTradeBeacon", "electronics", "trade beacon",
  "Trade beacon post: sensor dome, amber beacon light (emissive, pulses), cable to the pad.", power=0)
P("FT_P_AntennaMast", Q, "prop", (2, 2), None, "steel", "antenna mast",
  "12 m lattice comms mast with dishes, panels and a red light (emissive), guy anchors.")
P("FT_P_HitchShelter", Q, "prop", (3, 2), None, "timber", "hitching shelter",
  "Timber hitching rail with a small corrugated shade roof on four posts, rings, a feed bin.")
P("FT_P_Trough", Q, "prop", (2, 1), "FT_Trough", "steel", "water trough", "Galvanised water trough with a float valve.")
P("FT_P_Bar", Q, "prop", (4, 1), None, "timber", "bar counter",
  "Bar counter 4 m: teak top, corrugated-iron front, foot rail, beer taps.")
P("FT_P_BarShelf", Q, "prop", (3, 1), "Shelf", "timber", "back bar",
  "Back-bar shelving with mirror strips, 9 slots: the colony's stored beer and drinks stand on it.",
  storage={"slots": 9, "stores": ["Drinks", "Drugs"]})
P("FT_P_Kegs", Q, "prop", (1, 1), "Shelf", "steel", "keg rack", "Keg rack, 2 slots (stored beer shows as kegs).",
  storage={"slots": 2, "stores": ["Drinks"]})
P("FT_P_BarStool", Q, "prop", (1, 1), "Stool", "timber", "bar stool", "Teak bar stool with a foot ring.")
P("FT_P_PoolTable", Q, "prop", (2, 4), "BilliardsTable", "timber", "pool table",
  "Pool table, green cloth, teak frame, balls racked, cues on it.")
P("FT_P_PokerTable", Q, "prop", (2, 2), "PokerTable", "timber", "card table",
  "Octagonal card table with green baize, chips and cards.")
P("FT_P_ChessTable", Q, "prop", (1, 2), "ChessTable", "timber", "chess table", "Teak chess table with a board set up.")
P("FT_P_Piano", Q, "prop", (2, 1), "Piano", "timber", "upright piano",
  "Upright piano, worn walnut, a stool; lid <Piece>_Lid.", parts=["Lid"])
P("FT_P_DeckChair", Q, "prop", (1, 1), "Armchair", "timber", "deck chair", "Teak lounger chair with a canvas cushion.")
P("FT_P_AnimalBed", Q, "prop", (1, 1), "AnimalBed", "fabric", "straw bed", "Straw bed in a low timber frame.")
P("FT_P_HayBin", Q, "prop", (1, 1), "Shelf", "timber", "hay bin",
  "Hay rack and bin, 2 slots (stored hay/kibble is shown).", storage={"slots": 2, "stores": ["Feed"]})
P("FT_P_MilkStall", Q, "prop", (2, 2), "FT_Facility", "steel", "milking stall",
  "Milking stall with head bail, stainless bucket, stool.")
P("FT_P_ShearTable", Q, "prop", (2, 1), "FT_Facility", "timber", "shearing table",
  "Shearing board with handpiece on a drop, wool bin (stored wool shows).", storage={"slots": 1, "stores": ["Wool"]})
P("FT_P_NestBoxes", Q, "prop", (2, 1), "AnimalSleepingBox", "timber", "nest boxes",
  "Six-hole timber nest boxes on legs with straw; eggs laid are shown in them (2 slots).",
  storage={"slots": 2, "stores": ["Eggs"]})
P("FT_P_HayLoft", Q, "prop", (4, 3), "Shelf", "timber", "hay loft",
  "Timber hay loft: a platform 2.4 m up on six posts with a ladder at its front and a rail, 8 slots on top where "
  "stored hay shows as square bales; under it an open stall (the posts are the solid part).",
  storage={"slots": 8, "stores": ["Feed"]})
P("FT_P_MapTable", Q, "prop", (3, 2), "Table2x2", "timber", "map table",
  "Planning table 3 x 2 m with a raised relief map under glass (<Piece>_Glass), pins, lamps over it.", parts=["Glass"])
P("FT_P_GunRack", Q, "prop", (2, 1), "Shelf", "steel", "gun rack",
  "Lockable armoury gun rack: 8 upright slots and a top shelf; stored guns are shown in it.",
  storage={"slots": 8, "stores": ["Weapons"]})
P("FT_P_ArmourStand", Q, "prop", (1, 1), "Dresser", "steel", "armour stand",
  "Mannequin stand; stored armour and helmet are worn by it (1 apparel set slot).",
  storage={"slots": 1, "stores": ["Apparel"], "mannequin": True})
P("FT_P_AmmoCrate", Q, "prop", (1, 1), "Shelf", "steel", "ammo crates",
  "Olive ammo crates stack, 2 slots (stored ammo/explosives shown).", storage={"slots": 2, "stores": ["Ammo", "Items"]})
P("FT_P_ReceptionDesk", Q, "prop", (3, 1), None, "timber", "reception desk",
  "Teak reception counter with a terminal (emissive), bell, plant.", power=50)
P("FT_P_GrandDesk", Q, "prop", (3, 1), "Table1x2", "timber", "leader's desk",
  "Big carved hardwood desk with green leather top, lamp, globe.")
P("FT_P_Flagpole", Q, "prop", (1, 1), None, "steel", "flagpole",
  "8 m flagpole; flag cloth <Piece>_Flag (the game waves it, colony colours).", parts=["Flag"])

# ================================================================ sneed 2026-12-26: three more buildings (19, 20, 21)
# New rules since the first 18 (they win for these pieces): no yellow, no hazard stripes, no safety orange anywhere; no
# pre-fractured chunks (the game breaks a model along its real separate parts). A slot's "pose" (kit storage "pose")
# says how a stored thing is held: stand (long side up, thin side along the rack), hang (long side up, flat on the
# wall), show (long side along the slot, on edge), lie (flat).
A = "FT_Armoury"
P("FT_W_Bunker", A, "wall", (1, 1), "Wall", "concrete", "bunker wall",
  "Cast concrete bunker wall, 3.0 m high plus the foot band to z -0.5: outside face board-marked (real 100 mm board lines, "
  "tie-rod holes with rust under them, pour lines, a drip groove under the top); inside face smoother, painted dull green to 1.2 m, a "
  "steel cable tray along z 2.5. May be 0.35 m thick (y -0.175..0.175).", char="M")
P("FT_W_BunkerPier", A, "wall", (1, 1), "Wall", "concrete", "bunker pier",
  "Corner, tee and end of the bunker wall: a massive cast pier that fills its cell, 1.0 x 1.0 m, with chamfered corners, "
  "so a wall may join any side without a gap; good from all four sides.", auto=True)
P("FT_W_Blast", A, "fence", (1, 1), "Barricade", "concrete", "blast wall",
  "Free-standing blast wall segment 1 m wide, 1.9 m high, 0.35 m thick on a spread foot, standing on the ground (z 0) in "
  "front of the door: precast concrete, lifting eyes, chipped edges, shrapnel pocks filled with mortar, a steel cap channel.",
  char="I")
P("FT_D_Blast", A, "door", (1, 1), "Door", "steel", "blast door",
  "1 m half of a double blast door in the bunker wall (neighbours make the pair): 60 mm deep green plate leaf with welded "
  "ribs, two heavy lever dogs, big strap hinges, a rubber seal, deep concrete reveal and steel lintel; a caged lamp over it.",
  char="O", parts=["Leaf"], motion="hinge")
P("FT_D_Vault", A, "door", (1, 1), "Door", "steel", "vault door",
  "Round-cornered vault door filling a 1 m cell of bunker wall: machined steel leaf 0.9 x 2.1 m, 150 mm thick with a "
  "stepped edge, a five-spoke hand wheel, locking bolts round the rim, one massive crane hinge, worn bright where hands go.",
  char="W", parts=["Leaf"], motion="hinge")
P("FT_K_Berm", A, "prop", (2, 3), None, "concrete", "earth bank",
  "Earth bank against the bunker wall, 2 m of its length: from z 2.9 m at its back (+Y, against the wall) down to the "
  "ground at the front (-Y), an uneven natural slope, never a flat wedge: real clumps of grass as geometry, bare red-earth slips, half-"
  "buried stones, roots, a rain gully, a mesh of old erosion netting showing in places. The two sides must join themselves "
  "(same height line at x -1 and x +1). Closed underneath and at the back.", solid=True)
P("FT_K_Berm_B", A, "prop", (2, 3), None, "concrete", "earth bank",
  "FT_K_Berm with the same edges but other slips, stones and plants.", solid=True)
P("FT_K_BermCorner", A, "prop", (3, 3), None, "concrete", "earth bank corner",
  "Rounded outer corner of the same bank: high at the inner corner (+X, +Y), falling to the ground towards -X and -Y; its "
  "+X and +Y edges carry the bank's own height line so it meets FT_K_Berm.", solid=True)
P("FT_K_Wing", A, "prop", (3, 1), None, "concrete", "wing wall",
  "Retaining wall that ends the bank beside the bunker front: board-marked concrete 3 m long, 0.35 m thick, its top stepping down from "
  "3.0 m at +X to 0.7 m at -X, a coping, weep holes with stains and moss under them. Good from both faces.", solid=True)
P("FT_K_WingR", A, "prop", (3, 1), None, "concrete", "wing wall",
  "FT_K_Wing mirrored: 3.0 m at -X down to 0.7 m at +X, with different stains.", solid=True)
P("FT_U_Slab", A, "upper", (1, 1), "UpperFloor", "concrete", "bunker roof slab",
  "Bunker roof cell: concrete slab from z -0.25 to 0 (underside board-marked with a steel beam flange along Y), 0.12 m of turf on "
  "top with real grass clumps, gravel at the edges of the clumps, a few weeds. Neighbours must join without a visible square grid.",
  auto=True)
for v in "BC":
    P(f"FT_U_Slab_{v}", A, "upper", (1, 1), "UpperFloor", "concrete", "bunker roof slab",
      "FT_U_Slab with other grass and stones; the layout mixes the three so no grid shows.", auto=True)
P("FT_P_LongRack", A, "prop", (3, 1), "Shelf", "steel", "rifle rack",
  "Wall rack 3 m long, 2.1 m high, EMPTY, that hangs rifles upright in one tight row: a slotted foot rail lined with worn rubber, a top bar "
  "with eighteen padded hooks and a locking bar on hinges (<Piece>_Bar), a back of folded sheet with punched holes, a bare shelf over it. 18 slots "
  "0.16 m apart, each 0.15 x 0.5 x 1.35 m.", parts=["Bar"],
  storage={"slots": 18, "stores": ["Guns"], "pose": "stand"})
P("FT_P_RowRack", A, "prop", (3, 1), "Shelf", "steel", "double rifle rack",
  "Free-standing rack 3 m long, 1.0 m deep, 2.0 m high, EMPTY, for rows with narrow aisles: two rows of rifles hang upright back to back on a shared "
  "perforated steel spine; rubber-lined foot rails, padded hooks, a locking bar each side (<Piece>_BarF, <Piece>_BarB), a row number plate at each "
  "end, feet bolted to the floor. 36 slots, 18 a side, 0.16 m apart, each 0.15 x 0.42 x 1.35 m; first the front row (y -0.24), then the back row.",
  parts=["BarF", "BarB"], storage={"slots": 36, "stores": ["Guns"], "pose": "stand"})
P("FT_P_HeavyRack", A, "prop", (3, 1), "Shelf", "steel", "heavy weapon rack",
  "Three-tier rack, EMPTY, for heavy guns and launchers, 3 m long, 2.3 m high: 60 mm box-section uprights, padded V-shaped cradles in "
  "pairs, rubber end stops, webbing straps with buckles. 9 slots (3 a tier, 0.95 x 0.6 x 0.6 m) where one weapon lies along "
  "the rack.", storage={"slots": 9, "stores": ["Guns", "Weapons"], "pose": "show"})
P("FT_P_MeleeWall", A, "prop", (2, 1), "Shelf", "timber", "blade and shield wall",
  "Wall board 1.9 m wide from z 0.4 to 2.6, EMPTY: dark hardwood boards on a steel frame, forged pegs and leather loops in tight rows, a narrow drip "
  "tray. 12 slots: six tall ones side by side for swords, axes and spears (0.16 x 0.25 x 1.95 m), then six for shields and short "
  "weapons (0.42 x 0.25 x 0.68 m, two wide, three high).", wall=True, backY=0.82,
  storage={"slots": 12, "stores": ["Melee"], "pose": "hang"})
P("FT_P_GunCase", A, "prop", (2, 1), "Shelf", "glass", "pistol case",
  "Low display and issue case 1.9 x 0.75 x 1.0 m: EMPTY, green steel base with two locked drawers, a tilted, felt-lined tray under a hinged "
  "frame of real 8 mm glass (<Piece>_Glass), brass corner fittings, scratches where guns are handed over. 12 slots on the felt "
  "(0.3 x 0.3 x 0.12 m, two rows of six).", parts=["Glass"],
  storage={"slots": 12, "stores": ["Guns"], "pose": "lie"})
P("FT_P_ShellRack", A, "prop", (3, 1), "Shelf", "steel", "crate rack",
  "Very heavy steel racking 3 m long, 2.3 m high, EMPTY, for closed crates: three tiers of thick timber decks on box beams, side guards, load "
  "plates without words, earthing strap to the wall. 9 slots (3 a tier, 0.9 x 0.7 x 0.6 m).",
  storage={"slots": 9, "stores": ["Ammo", "Resources"]})
P("FT_P_GunBench", A, "prop", (3, 1), "Table2x4", "timber", "cleaning bench",
  "Armourer's cleaning bench 2.8 x 0.8 m: thick oiled hardwood top full of dents on a green steel frame with drawers, a leather "
  "mat, padded cradle vice, rods, brushes, rags, oil cans, small parts trays, a jointed lamp with a visible diffuser.")
P("FT_P_RollerTable", A, "prop", (3, 1), None, "steel", "roller conveyor",
  "Gravity roller conveyor 3 m long at 0.75 m: galvanised side rails, 20 separate rollers with bearings, cross-braced legs, an end stop, one "
  "wooden crate and scuffs. Two in a row must join end to end.")
P("FT_P_LightningMast", A, "prop", (1, 1), None, "steel", "lightning mast",
  "6 m lightning rod: slim tapered galvanised mast on a concrete pad with guy brackets, a copper down strap green with age, "
  "insulators.")
P("FT_P_VentStack", A, "prop", (1, 1), None, "concrete", "bunker vent",
  "Bunker ventilation stack 1.5 m high: a tapered concrete base with a louvred steel head under a mushroom cap, mesh, rust runs.")

G = "FT_Grow"
P("FT_G_Vat", G, "prop", (4, 4), "GrowthVat", "steel", "great growth vat",
  "THE hero piece. A great upright vat, 3.9 m wide and 5.4 m tall, big enough for the largest machine (4 m): a heavy round base with valves, drain, "
  "pump, hoses and a hatch; a glass cylinder 3.5 m wide from z 0.6 to 4.7, 60 mm thick, in curved panes between six slim steel ribs and very slightly uneven "
  "(<Piece>_Glass), cast collar rings with bolts, one at z 3.0 where a catwalk passes in front; amber-green liquid with soft bubbles and fine "
  "floating threads (<Piece>_Fluid, its own closed shape 2 cm inside the glass, z 0.65 to 4.65); six thin folded assembler arms on a ring under the lid "
  "(<Piece>_Arms), folded back out of the middle; a steel cap with lifting lugs, cable gland, motors and pipe stubs at the back. BUILT EMPTY: only liquid, no body, "
  "no skeleton, no robot inside; the middle 2.0 x 2.0 m of the liquid stays free.",
  parts=["Glass", "Fluid", "Arms"], loop="FT_Pump_Loop",
  visual={"vatBodyAt": [0, 0, 0.65], "vatBodyScale": {"Light": 1.5, "Medium": 2.2, "Heavy": 3.2}})
P("FT_G_NutrientTanks", G, "prop", (3, 1), None, "steel", "nutrient tanks",
  "Three upright stainless tanks 2.6 m tall on one skid, not alike (one dented, one lagged in quilted cladding, one with a sight glass showing amber "
  "liquid), manifold with hand valves, gauges, drips, sample taps, drain pan.")
P("FT_G_PipeWall", G, "prop", (2, 1), None, "steel", "pipe wall",
  "2 m of wall pipework from z 0.2 to 2.8: five pipes of different size and lagging on strut brackets, valves, a manifold, cable tray, "
  "gauge, drip marks. The through pipes leave at the same heights on both sides so two in a row join.", wall=True)
P("FT_G_CoreRack", G, "prop", (1, 1), "Shelf", "glass", "mech core cabinet",
  "Shock-mounted cabinet 1.8 m tall for finished mech cores: four padded pull-out trays with round nests behind a glass door (<Piece>_Glass), wire "
  "isolators, status lamps that look real when off. 4 slots (0.5 x 0.5 x 0.3 m).", parts=["Glass"],
  storage={"slots": 4, "stores": ["Subcores"]})
P("FT_G_CoreEncoder", G, "prop", (3, 2), "SubcoreEncoder", "electronics", "core encoder",
  "Bench where a mech's core is written: a cradle under two fine probe arms and a ring magnifier inside a half-open glass hood (<Piece>_Glass), "
  "an electronics cabinet with real vents and cable looms, a scuffed screen, a stool. The front metre is the work space.", parts=["Glass"])
P("FT_G_Gestator", G, "prop", (3, 2), "MechGestator", "steel", "gestator",
  "Ring-shaped gestator 2.8 m wide, 2.5 m tall: a standing cast ring of segments round an open cradle, six small tool arms on the ring "
  "(<Piece>_Arms), fluid lines, thick cables, a grated drip floor, a control post at the front.", parts=["Arms"])
P("FT_G_ChargeDock", G, "prop", (2, 1), "MechRecharger", "steel", "mech charging dock",
  "Standing dock for one mech: floor plate with foot guides, a back frame 2.2 m tall with two sprung contact shoes, a coiled thick cable, "
  "transformer box, cooling fins, scorch marks at the contacts.")
P("FT_G_BodyHoist", G, "prop", (3, 2), None, "steel", "body hoist",
  "Floor-standing gantry 2.8 m wide, 4.8 m tall for lifting grown bodies out of the vats: two braced A-legs on locking castors, an I-beam with "
  "trolley and chain hoist, an empty steel sling cage (<Piece>_Cage, hangs, sways), wet stains under it.",
  parts=["Cage"])
P("FT_G_RepairBay", G, "prop", (4, 4), None, "steel", "mech repair bay",
  "Bay where a damaged machine up to 3.2 m wide stands to be mended; EMPTY. The front (-Y) is open and the middle 3.2 x 3.6 m is free floor: a 4 cm steel floor plate with worn "
  "foot guides and a drain grate. Along both sides and the back low service rails and slim posts to 4.4 m carry two jointed welding and lifting arms folded against the posts "
  "(<Piece>_Arms), a chain hoist on a jib, work lamps that look real switched off, hose reels, cable drums, a rack of spare armour plates, "
  "weld scorch, oil, scratches where feet turn.", parts=["Arms"], walk=True)
P("FT_U_Catwalk", G, "upper", (1, 1), "UpperFloor", "steel", "catwalk",
  "Catwalk cell running along X: open steel grating (real bars) at z 0 on two channel beams, kick plates, a 1.05 m handrail with knee rail along both "
  "long sides (y -0.47 and 0.47), a post at the middle; hanger clamps under it. Cells join along X.", char="q")
P("FT_U_CatwalkEnd", G, "upper", (1, 1), "UpperFloor", "steel", "catwalk end",
  "As FT_U_Catwalk with the rail closed round its +X end.", char="J")

O = "FT_Boats"
P("FT_K_SlipApron", O, "prop", (4, 2), None, "concrete", "slip apron",
  "Sloped slab between the slipway and the boat hall: z 0 at the front (-Y) up to z 0.5 at the back, 4 m wide, with two greased "
  "steel rails 1.6 m apart let into the concrete, a cable sheave in the middle, oil, scrapes, weed at the low edge.", walk=True)
P("FT_B_Cradle", O, "prop", (4, 6), None, "steel", "boat on a cradle",
  "A 5.6 m aluminium work boat hauled out for repair on a rail cradle with four flanged wheels: riveted, welded plate hull with dents, a line of "
  "scum, half a new unpainted bottom plate in clamps, small wheelhouse with real glass (<Piece>_Glass), net drum, rails, propeller off "
  "and lying on a trestle, wooden chocks. Bow towards the front (-Y).", parts=["Glass"])
P("FT_B_NetRack", O, "prop", (3, 1), "Shelf", "timber", "net rack",
  "Beam on two posts, 2.5 m high, with hanging nets: three different real nets as geometry sagging in natural folds (tarred brown, faded green, white cord), cork "
  "and glass floats, lead line, coils of rope on pegs, a crate of net under it.", storage={"slots": 2, "stores": ["Items"]})
P("FT_B_BoatBench", O, "prop", (3, 1), "MachiningTable", "timber", "boatwright's bench",
  "Boatwright's bench 2.8 m: thick scarred top, leg vice, planes, clamps in a row, tins of paint and tar with runs, wood shavings, a half-shaped oar, "
  "small shelf above with jars.")
P("FT_B_Outboard", O, "prop", (1, 1), None, "steel", "outboard motor on a stand",
  "Outboard motor clamped on a timber stand, cowl off and leaning on the foot, the engine block, coils and hoses showing, oil tray, a rag.")
P("FT_B_RopeWall", O, "prop", (2, 1), None, "timber", "rope and oar wall",
  "Wall board from z 0.3 to 2.6: four different worn oars, coils of rope of three sizes, a faded lifebuoy, block and tackle, boat "
  "hooks, two life vests on pegs.", wall=True)
P("FT_B_GutTable", O, "prop", (3, 1), "ButcherTable", "steel", "gutting table",
  "Fish gutting table 2.8 m: stainless top with raised rim sloping to a drain, a hardwood cutting strip, hose tap on a spring, hanging scale, knives on a "
  "magnet, scrap chute with bucket, a few scales and wet marks. No fish on it.")
P("FT_B_IceMachine", O, "prop", (1, 1), "Cooler", "steel", "ice machine",
  "Ice maker 1.9 m tall over an open-fronted bin full of real chipped ice (geometry), a scoop, frost, a drain hose, dented stainless doors.",
  loop="FT_Fridge_Loop")
P("FT_B_FishBins", O, "prop", (2, 1), "Shelf", "steel", "fish crates",
  "Six open stacking fish boxes in a tubular frame, two rows of three, bed of chipped ice in each, drain gutter, scratched dull blue-grey plastic. 6 slots "
  "(0.55 x 0.4 x 0.3 m).", storage={"slots": 6, "stores": ["Food"]})
P("FT_B_Smoker", O, "prop", (2, 1), "FueledStove", "steel", "smokehouse oven",
  "Black steel fish smoker 2.0 m tall: twin doors with small windows, fire box below with a visible bed of chips and ash, damper, thermometer, "
  "flue leaving through the back at z 2.2, tar and soot round every seam, a stack of split wood beside it.")
P("FT_B_DryingRack", O, "prop", (2, 1), "Shelf", "timber", "drying rack",
  "Pole rack 2.0 m tall with three tiers of thin rods and steel hooks, a mesh fly screen frame at the back, a drip tray. 6 slots under the rods "
  "(0.55 x 0.6 x 0.55 m).", storage={"slots": 6, "stores": ["Food"]})
P("FT_B_CrabPots", O, "prop", (2, 1), None, "steel", "crab pots",
  "Stack of five crab pots, no two alike: bent rod frames, real net or wire mesh, weed and barnacles dried on, buoys, coiled line.")
P("FT_B_MooringPost", O, "prop", (1, 1), None, "timber", "mooring post",
  "Thick hardwood pile 1.2 m above the deck with an iron cap, rope wear grooves, three turns of heavy rope, a cleat, a hanging tyre fender on its front.")
# Made elsewhere in the game (the boats branch, docs/design/boats.md there): only placed, never written or modelled here.
P("Slipway", "external", "prop", (4, 7), "Slipway", "timber", "slipway", "The boats job's slipway.", external=True)
P("Jetty", "external", "prop", (1, 1), "Jetty", "timber", "jetty", "The boats job's jetty cell.", external=True, walk=True)


# ================================================================ sneed 2026-12-27: the big hospital (22) and the aircraft hangar (23)
# Both stand on the natural ground without a plinth, so a stretcher, a car or an aircraft gets in without a step, and both
# use only their own walls, floors and roofs. "extra" is merged into the def as it is.
# The descriptions say what Astra was asked for; outside.py lays the outside sneed wanted over it (brick, bands, hoods, pale sheet, slate trim).
H = "FT_Hospital"
_LAMP = {"glower": {"radius": 7.5, "color": [1.0, 0.95, 0.86]}}
_DAY = {"building": {"daylight": 0.8}}
P("FT_H_Base_A", H, "wall", (1, 1), "Wall", "concrete", "hospital base wall",
  "Ground floor outside wall: warm grey board-marked concrete with real board lines and tie holes to z 2.7, then a projecting 0.12 m string course with a drip "
  "edge; splash marks and a little moss at the foot. Inside face: smooth cream washable panel with a joint, a rounded hardwood bumper rail at z 0.9 and a coved skirting.")
P("FT_H_Base_B", H, "wall", (1, 1), "Wall", "concrete", "hospital base wall",
  "FT_H_Base_A with other boards and stains, a downpipe in a recess outside and a socket plate inside; used on every other cell.")
P("FT_H_Base_C", H, "wall", (1, 1), "Wall", "concrete", "hospital base wall",
  "FT_H_Base_A with the other half of the 2 m brick pattern outside (outside.py).")
P("FT_H_Base_D", H, "wall", (1, 1), "Wall", "concrete", "hospital base wall",
  "FT_H_Base_C with a meter cabinet, conduits and a tap outside (outside.py).")
P("FT_H_Wall_A", H, "wall", (1, 1), "Wall", "block", "hospital wall",
  "Upper floor outside wall: off-white lime render with a hand-floated grain, a shadow joint at the floor line and a fine drip profile at z 0.1; "
  "faint rain streaks under the joint only. Inside face as FT_H_Base_A.")
P("FT_H_Wall_B", H, "wall", (1, 1), "Wall", "block", "hospital wall",
  "FT_H_Wall_A with other grain and streaks and a small louvred air brick; used on every other cell.")
P("FT_H_Wall_C", H, "wall", (1, 1), "Wall", "block", "hospital wall",
  "FT_H_Wall_A with the other half of the 2 m render pattern outside (outside.py).")
P("FT_H_Window", H, "wall", (1, 1), "Wall", "glass", "hospital window",
  "Outside wall with a tall window (z 0.7 to 2.6) from cell edge to cell edge, so a row reads as one ribbon: slim dull green steel frame, a small tilting "
  "pane at the top, a sill with a drip, a linen roller blind half down inside, at a slightly uneven height. Glass a separate object. The wall under and over it as FT_H_Wall_A.",
  parts=["Glass"], extra=_DAY)
P("FT_H_WindowFin", H, "wall", (1, 1), "Wall", "glass", "shaded hospital window",
  "FT_H_Window with a teak sun screen outside: three upright oiled hardwood fins 0.22 m deep between two steel channels, reaching from z 0.3 to 2.85, silvered at the ends "
  "where rain hits. No blind.", parts=["Glass"], extra=_DAY)
P("FT_H_WindowFin_C", H, "wall", (1, 1), "Wall", "glass", "shaded hospital window",
  "FT_H_WindowFin with a roller blind instead of the curtain, and the other half of the brick pattern (outside.py).", parts=["Glass"], extra=_DAY)
P("FT_H_Corner", H, "wall", (1, 1), "Wall", "concrete", "hospital corner",
  "Outside corner of the outer walls: a board-marked concrete pier 0.5 x 0.5 m with chamfered edges in the middle of the cell and two wall arms 0.25 m thick, one to the +X edge and one to the +Y edge "
  "(so -X and -Y are outside). The arms continue FT_H_Wall_A outside and the cream panel inside. Used on every storey.", auto=True)
P("FT_H_Tee", H, "wall", (1, 1), "Wall", "concrete", "hospital pier",
  "Where a partition meets the outer wall: outer wall along X (outside at -Y) with a concrete pier 0.5 m wide standing 0.12 m proud outside, and a partition arm 0.2 m thick to the +Y edge.", auto=True)
P("FT_H_WindowBase", H, "wall", (1, 1), "Wall", "glass", "hospital base window",
  "FT_H_Window for the ground floor: same frame, sashes, blind and heights, but the wall under and over the glass is FT_H_Base_A's board-marked "
  "concrete with its string course, drip edge, splash and moss, so window and wall read as one storey.", parts=["Glass"], extra=_DAY)
P("FT_H_CornerBase", H, "wall", (1, 1), "Wall", "concrete", "hospital base corner",
  "FT_H_Corner for the ground floor: the arms are FT_H_Base_A's board-marked concrete with its string course and drip edge at the same height going round the pier, and its splash and moss at the foot; inside as FT_H_Corner.", auto=True)
P("FT_H_TeeBase", H, "wall", (1, 1), "Wall", "concrete", "hospital base pier",
  "FT_H_Tee for the ground floor: the outer wall is FT_H_Base_A's concrete with its string course round the pier, splash and moss at the foot; the partition arm as FT_H_Tee.", auto=True)
P("FT_H_InnerTee", H, "wall", (1, 1), "Wall", "block", "inner hospital pier",
  "Where three partitions meet: partition along X and an arm to the +Y edge, 0.2 m thick, steel corner guards to z 1.5, otherwise as FT_H_Inner.", auto=True)
P("FT_H_Inner", H, "wall", (1, 1), "Wall", "block", "hospital partition",
  "Partition 0.2 m thick, both faces clean cream washable panel with joints, hardwood bumper rail at z 0.9, coved skirting, a thin dull teal line at z 1.4, "
  "a gas and power trunking at z 1.7 on one face.")
P("FT_H_InnerGlass", H, "wall", (1, 1), "Wall", "glass", "glazed hospital partition",
  "Partition with a panel to z 0.95 and framed glass to z 2.6, a frosted band across the middle, a slatted blind between the panes partly turned.", parts=["Glass"], extra=_DAY)
P("FT_H_DoorGlass", H, "door", (1, 1), "Door", "glass", "glass entrance door",
  "One metre of the main entrance (two side by side): dull green steel frame, glass leaf with a long hardwood pull, a kick plate, a floor mat set in the threshold.",
  parts=["Leaf"], motion="hinge", extra=_DAY)
P("FT_H_DoorBay", H, "door", (1, 1), "Door", "glass", "ambulance door",
  "One metre of a wide lifting door for the ambulance entrance (four side by side read as one): four hinged horizontal sections of brushed aluminium frame with clear and frosted "
  "panes, rubber bulb seal at the foot, slim guide and flat drum box at the top; sections meet the next cell's without a gap.",
  parts=["Leaf"], motion="lift", distance=2.6, extra={"door": {"motor": True, "openSpeedFactor": 1.5, "closeDelayTicks": 180}, **_DAY})
P("FT_H_DoorIn", H, "door", (1, 1), "Door", "timber", "ward door",
  "Inner door 0.95 x 2.1 m in the partition: pale hardwood veneer leaf with a round window, steel kick and push plates worn bright, lever handle, closer; steel frame.",
  parts=["Leaf"], motion="hinge")
P("FT_H_Floor", H, "upper", (1, 1), "UpperFloor", "concrete", "hospital floor",
  "Upper floor cell: seamless speckled rubber flooring in soft grey-green on top with faint wheel marks; underside at z -0.25 a suspended ceiling of 0.5 m mineral tiles in a thin "
  "steel grid (real fissured tiles, one slightly stained). Joins on all four sides.", auto=True)
P("FT_H_FloorLamp", H, "upper", (1, 1), "UpperFloor", "concrete", "hospital floor with a lamp",
  "FT_H_Floor whose underside carries a recessed lamp 0.95 x 0.3 m: steel tray, two tubes behind a prismatic diffuser with depth; looks real switched off.", auto=True, extra=_LAMP)
P("FT_H_Roof", H, "upper", (1, 1), "UpperFloor", "concrete", "hospital roof",
  "Flat roof cell to walk on: concrete paving tiles 0.5 m on pads with dark gaps, lichen spots, on top; the same suspended ceiling underneath.", auto=True)
P("FT_H_RoofLamp", H, "upper", (1, 1), "UpperFloor", "concrete", "hospital roof with a lamp",
  "FT_H_Roof with other tiles and the recessed lamp of FT_H_FloorLamp underneath.", auto=True, extra=_LAMP)
P("FT_H_Stair", H, "access", (1, 3), "Stairs", "concrete", "hospital stair",
  "Straight stair 1 x 3 m climbing exactly 3.0 m towards -Y, its front: the BOTTOM step at the +Y end, the TOP at the -Y end: precast concrete flight with 16 steps, brass-coloured worn nosings, steel handrail with upright bars on "
  "both sides, soffit visible from below. The top step ends level with z 3.0 at the front edge.",
  extra={"visual": {"turnEastWest": True}})
P("FT_H_Parapet", H, "prop", (1, 1), "Barricade", "concrete", "roof parapet",
  "Roof edge 1 m long along the front (-Y) edge of its cell: concrete upstand from z -0.25 (it hides the slab's end) to 0.5 m with a folded metal coping, then steel posts and three tension wires to 1.1 m. Joins at both sides.")
P("FT_H_ParapetCorner", H, "prop", (1, 1), "Barricade", "concrete", "roof parapet corner",
  "Outer corner of the same parapet: along the front (-Y) and the left (-X) edge of its cell, meeting FT_H_Parapet at both ends.")
P("FT_H_Canopy", H, "prop", (4, 4), None, "steel", "ambulance canopy",
  "Canopy over the ambulance stop, 4 m wide along X and 4 m deep, 3.4 m clear: two raking steel columns at the front corners on concrete feet with rubber wraps, ribbed steel beams, a thin roof of "
  "real corrugated sheet over ply with a gutter, three round recessed lamps underneath that look real when off. Two side by side read as one roof. All below z 3.4 between the columns is free.", walk=True, extra=_LAMP)
P("FT_H_Sign", H, "prop", (2, 1), None, "steel", "hospital sign",
  "Wall sign 1.8 m wide, z 1.9 to 2.8, flat back at +Y: a dull green enamelled steel box with rolled edges and, standing off it, a plain broad cross cut from thick frosted white glass (never red); "
  "chips at the fixings, brackets, conduit.", wall=True)
P("FT_H_RoofPlant", H, "prop", (4, 3), None, "steel", "roof air plant",
  "Air handling plant for a flat roof, 3.8 x 2.8 m, 2.2 m high: two galvanised casings on rails with access doors, two real fans under guards, lagged ducts with bands turning down into the roof, "
  "pipework, a drain, a ladder rung set.", power=200)

W_ = "FT_Ward"
P("FT_H_SurgeryTable", W_, "prop", (1, 2), "HospitalBed", "steel", "surgery table",
  "Hero piece. Operating table 0.65 x 2.0 m along Y (head at the back) at z 0.85: segmented black pads on a chromed hydraulic column with a pedal foot, side rails with clamps; from a floor post beside the head "
  "rises a jointed arm with two round surgical lamps of many small lenses at z 2.1.")
P("FT_H_ImplantTable", W_, "prop", (1, 2), "HospitalBed", "electronics", "implant table",
  "Hero piece. Table where artificial limbs and organs are fitted, 0.95 x 1.95 m along Y (head at the back), pad at z 0.8: moulded couch with open cut-outs at shoulders and hips, soft straps, on a cast base full of cable "
  "looms; an arch at the back carries four slim folded machine arms with drill, driver, clamp and probe, a ring of small lenses, a tilted screen. All arms folded above z 1.7.")
P("FT_H_Scanner", W_, "prop", (3, 3), None, "electronics", "body scanner",
  "Hero piece. Body scanner 2.4 m wide: a thick ring with a 0.8 m opening standing across X at the back half, enamelled shell in soft panels with real seams, inner liner with a line of sensors, a padded couch sliding out along Y "
  "to the front on a pedestal, control pads, floor cable duct.", power=150)
P("FT_H_ScanDesk", W_, "prop", (2, 1), None, "electronics", "scan desk",
  "Desk with two screens showing a believable grey body scan when on, dark glass when off (deep bezels), keyboard, papers, a mug, a stool half under it.", power=50)
P("FT_H_Anaesthesia", W_, "prop", (1, 1), "VitalsMonitor", "electronics", "anaesthesia machine",
  "Anaesthesia machine on castors 1.55 m tall: bellows in a glass dome, two gas cylinders strapped at the back, flow tubes, ribbed breathing hoses on an arm, a monitor with a deep bezel, drawers.", power=80)
P("FT_H_ScrubSink", W_, "prop", (2, 1), None, "steel", "scrub sink",
  "Two-place stainless scrub trough against a wall, knee levers, tall curved taps, soap flasks, brush holder, splash back with water marks, a steel mirror strip.")
P("FT_H_InstrumentCart", W_, "prop", (1, 1), None, "steel", "instrument cart",
  "Stainless cart with two shelves: a green cloth with laid-out instruments (real scissors, clamps, saw, retractors), kidney dishes, jars with gauze, a sharps box.")
P("FT_H_LimbPrinter", W_, "prop", (3, 2), None, "electronics", "limb printer",
  "Closed work cell 2.8 x 1.4 m, 2.0 m high, where artificial limbs are finished: steel frame, real thick glass on three sides (<Piece>_Glass), a gantry with a print head and a small mill inside, an unfinished "
  "metal forearm on the turntable, spools, a coolant tray, a control panel. The front metre is the work space.", parts=["Glass"], power=250)
P("FT_H_LimbRack", W_, "prop", (2, 1), "Shelf", "steel", "implant cabinet",
  "Wall cabinet 1.9 m wide, 2.1 m high for artificial limbs and organs, EMPTY: felt-lined niches behind two glass doors (<Piece>_Glass), a thin lamp strip. 8 slots (four across, two high, 0.42 x 0.35 x 0.8 m).",
  parts=["Glass"], storage={"slots": 8, "stores": ["Implants"], "pose": "stand"})
P("FT_H_MedStore", W_, "prop", (2, 1), "Shelf", "steel", "medicine store",
  "Pharmacy shelving 1.9 m wide, 2.1 m high, cream enamelled steel with scratches, EMPTY shelves with raised lips and label holders, lower drawers, a rolling ladder rail on top. 12 slots (four across, three high, 0.42 x 0.35 x 0.4 m).",
  storage={"slots": 12, "stores": ["Medicine", "Drugs"]})
P("FT_H_NurseDesk", W_, "prop", (3, 1), None, "timber", "nurses' desk",
  "Reception and nurses' counter 2.9 m long, 1.1 m high at the front with a lower desk behind: curved hardwood front on a dull teal base, stone top, a terminal, files, a bell, a desk lamp, a vase with one cut flower.", power=50)
P("FT_H_WaitSeats", W_, "prop", (3, 1), None, "steel", "waiting seats",
  "Row of four waiting seats on one steel beam: bent hardwood shells worn at the edges, one with a folded blanket, a small table at the end with old magazines without words.")
P("FT_H_Curtain", W_, "prop", (1, 2), None, "fabric", "bed curtain",
  "Bed curtain 1.9 m long along Y at the middle of its cells: a slim steel rail on two thin posts at z 2.1, sage green linen hanging in natural folds from rings, "
  "drawn back to two thirds, seams, a hem that nearly touches the floor.")
P("FT_H_Gurney", W_, "prop", (1, 2), None, "steel", "stretcher trolley",
  "Ambulance stretcher on big rubber wheels, 0.6 x 1.9 m along Y: thin pad with a crumpled sheet, fold-down rails, straps, oxygen bottle in the under tray, a red-brown stain washed pale.")

A2_ = "FT_Hangar"
_PAD = {"costs": {"Steel": 16}, "stats": {"maxHitPoints": 4000, "workToBuild": 2304.0}, "building": {"landingPad": True, "groundFit": "Level", "solid": False}}   # the star port's pad, a cell
_REACH = {"building": {"ceilingReach": 10}}
P("FT_A_Wall_A", A2_, "wall", (1, 1), "Wall", "steel", "hangar wall",
  "Lower hangar wall: concrete kerb to z 0.6, above it dull green painted corrugated steel (real folds, 60 mm deep) on two horizontal rails that show inside; screws in rows, overlapping sheet edge, touched-up patches, "
  "scrapes near the ground. Joins the next cell and the piece above without a gap.", extra=_REACH)
P("FT_A_Wall_B", A2_, "wall", (1, 1), "Wall", "steel", "hangar wall with a post",
  "FT_A_Wall_A with a riveted steel portal post (0.3 m H section) on the inside face, base plate and bolts, a cable tray and a hose hook; used on every fourth cell, the post runs to z 3.0 to meet FT_A_Top_B.", extra=_REACH)
P("FT_A_Wall_C", A2_, "wall", (1, 1), "Wall", "steel", "hangar wall",
  "FT_A_Wall_A with the other half of the 2 m paint pattern (outside.py).", extra=_REACH)
P("FT_A_Top_A", A2_, "wall", (1, 1), "Wall", "steel", "upper hangar wall",
  "Upper hangar wall (stands on FT_A_Wall_A): the same corrugated steel, rails inside, a gutter bracket line and flashing at z 2.9.", extra=_REACH)
P("FT_A_Top_B", A2_, "wall", (1, 1), "Wall", "steel", "upper hangar wall with a post",
  "FT_A_Top_A with the portal post going on, thickening at the top into a riveted knee bracket that takes the roof truss.", extra=_REACH)
P("FT_A_Top_C", A2_, "wall", (1, 1), "Wall", "steel", "upper hangar wall",
  "FT_A_Top_A with the other half of the 2 m paint pattern (outside.py).", extra=_REACH)
P("FT_A_TopLight", A2_, "wall", (1, 1), "Wall", "glass", "hangar skylight wall",
  "Upper hangar wall with a band of ribbed wired glass from z 0.9 to 2.5 in steel glazing bars (<Piece>_Glass), a few panes replaced by newer ones, dust in the corners.", parts=["Glass"],
  extra={"building": {"ceilingReach": 10, "daylight": 0.8}})
P("FT_A_Corner", A2_, "wall", (1, 1), "Wall", "steel", "hangar corner",
  "Outside corner of the hangar walls: a built-up lattice column of four angles with batten plates and rivets, 0.5 x 0.5 m, in the middle of the cell, and two corrugated wall arms 0.25 m thick, one to the +X edge and one "
  "to the +Y edge (-X and -Y are outside), a folded steel corner flashing outside. Stacks on itself.", auto=True, extra=_REACH)
P("FT_A_Tee", A2_, "wall", (1, 1), "Wall", "steel", "hangar tee",
  "Where a partition meets another wall: hangar wall along X (outside at -Y) with a portal post inside and a painted block arm 0.2 m thick to the +Y edge. Stacks on itself.", auto=True, extra=_REACH)
P("FT_A_CornerTop", A2_, "wall", (1, 1), "Wall", "steel", "upper hangar corner",
  "FT_A_Corner for the upper storey: no concrete kerb, the sheets run from z 0 to 3.0 like FT_A_Top_A's with its flashing and gutter brackets at the top; the lattice column goes on.", auto=True, extra=_REACH)
P("FT_A_TeeTop", A2_, "wall", (1, 1), "Wall", "steel", "upper hangar tee",
  "FT_A_Tee for the upper storey: no concrete kerb, sheets, flashing and brackets as FT_A_Top_A; the block arm is dusty cream from top to bottom.", auto=True, extra=_REACH)
P("FT_A_Partition", A2_, "wall", (1, 1), "Wall", "block", "workshop partition",
  "Inside wall between hall and workshops: painted block, dull green to z 1.2 and dusty cream above, with real joints, a steel edge, black hand marks near doors.", extra=_REACH)
P("FT_A_PartitionGlass", A2_, "wall", (1, 1), "Wall", "glass", "workshop window wall",
  "FT_A_Partition with a steel framed window z 1.0 to 2.5 into the hall (<Piece>_Glass).", parts=["Glass"], extra={"building": {"ceilingReach": 10, "daylight": 0.8}})
P("FT_A_Door", A2_, "door", (1, 1), "Door", "steel", "hangar side door",
  "Steel side door 0.95 x 2.1 m in the hangar wall: ribbed leaf with a wired glass port, lever, kick plate, a small hood lamp over it.", parts=["Leaf"], motion="hinge")
P("FT_A_BigDoor", A2_, "door", (1, 1), "Door", "fabric", "hangar door",
  "One metre of a 14 m wide, 6 m high hangar door of heavy coated cloth that folds upwards; this is the lower 3 m. Static part: only a steel sill channel at z 0 to 0.03. Moving part <Piece>_Leaf: two layers of dull "
  "green-grey coated canvas with real weave, welded seams and patches, stiffened by three horizontal aluminium beams, a thick rubber skirt at the foot; cloth slightly slack between the beams. "
  "Both cell edges must match so fourteen in a row read as one sheet.", parts=["Leaf"], motion="lift", distance=5.4,
  extra={"door": {"motor": True, "openSpeedFactor": 0.4, "closeDelayTicks": 400}, "building": {"ceilingReach": 10}, "visual": {"doorLeaf": {"gatherZ": 5.9}}})
P("FT_A_BigDoorHead", A2_, "wall", (1, 1), "Wall", "fabric", "hangar door, upper half",
  "The upper 3 m of the same door. Static part: a steel hood box 0.35 m high at z 2.6 to 2.95 with pulleys, straps and a motor housing on every piece. Moving part <Piece>_Leaf: the cloth from z 0 to 2.7, meeting "
  "FT_A_BigDoor's below without a line.", parts=["Leaf"], motion="lift", distance=2.6,
  extra={"building": {"ceilingReach": 10, "doorHead": True}, "visual": {"doorLeaf": {"gatherZ": 2.9}}})
P("FT_A_Roof", A2_, "upper", (1, 1), "UpperFloor", "steel", "hangar roof",
  "Hangar roof cell: corrugated galvanised sheet on top (folds along Y, screws, light rust at the screws), underneath two steel purlins along X and foil-faced insulation with wire. Joins on all sides.", auto=True)
P("FT_A_RoofEdge", A2_, "upper", (1, 1), "UpperFloor", "steel", "hangar roof edge",
  "FT_A_Roof at the building's edge: along the -Y edge a folded fascia down to z -0.45 and a half-round gutter with brackets, 0.12 m proud of the cell. Joins at -X, +X and +Y.", auto=True)
P("FT_A_RoofCorner", A2_, "upper", (1, 1), "UpperFloor", "steel", "hangar roof corner",
  "FT_A_RoofEdge with the fascia and gutter along both the -Y and the -X edge, and a downpipe outlet at that corner.", auto=True)
P("FT_A_Floor", A2_, "upper", (1, 1), "UpperFloor", "steel", "steel deck floor",
  "Upper floor of the offices: worn plywood sheets with screws and dirt in the joints on ribbed steel decking and two small beams showing underneath. Joins on all sides.", auto=True)
P("FT_A_FloorLamp", A2_, "upper", (1, 1), "UpperFloor", "steel", "steel deck floor with a lamp",
  "FT_A_Floor with a closed work lamp under it: cast housing, wire guard, ribbed glass, conduit; looks real switched off.", auto=True, extra=_LAMP)
P("FT_A_RoofTruss", A2_, "upper", (1, 1), "UpperFloor", "steel", "hangar roof on a truss",
  "FT_A_Roof with 1 m of a riveted steel truss underneath running along Y: top chord at z -0.3, bottom chord at z -0.95, one V of angle bracing with gusset plates. In a row along Y it is one long truss.", auto=True)
P("FT_A_RoofSky", A2_, "upper", (1, 1), "UpperFloor", "glass", "hangar roof light",
  "FT_A_Roof whose sheet is ribbed milky glass-fibre, sun-yellowed only faintly, with purlins as shadows and leaf litter in the folds.", auto=True, extra=_DAY)
P("FT_A_RoofLamp", A2_, "upper", (1, 1), "UpperFloor", "steel", "hangar roof with a lamp",
  "FT_A_Roof with a big bay lamp hanging 0.5 m under it: cast cooling fins, spun reflector, ribbed glass and visible bulb, chain and cable.", auto=True,
  extra={"glower": {"radius": 9.5, "color": [1.0, 0.93, 0.8]}})

F_ = "FT_Flight"
P("FT_A_PadIn", F_, "prop", (4, 4), None, "concrete", "landing pad slab",
  "Landing pad slab 4 x 4 m, 3 cm high, one of the four round the middle of a 16 x 16 m pad; the pad's middle is at its +X +Y corner. Cast concrete in four bays with sealed joints, tyre and scorch marks fanning from the pad's middle, flush "
  "tie-down rings, and in worn dull white paint (real chips, brush edges) its quarter of a large ring of 3.2 m radius and of a broad cross. Four of them turned by 90 degrees make the whole mark.",
  walk=True, extra=_PAD)
P("FT_A_PadSide", F_, "prop", (4, 4), None, "concrete", "landing pad slab",
  "Outer slab of the pad on its -Y side, left of the middle: same concrete, a thin broken white edge line 0.4 m from the -Y edge, a slot drain, a flush lamp with thick glass that looks real when off.",
  walk=True, extra=_PAD)
P("FT_A_PadSideB", F_, "prop", (4, 4), None, "concrete", "landing pad slab",
  "FT_A_PadSide with other stains, a repaired square of newer concrete and an earthing point.", walk=True, extra=_PAD)
P("FT_A_PadCorner", F_, "prop", (4, 4), None, "concrete", "landing pad slab",
  "Corner slab at the pad's -X -Y corner: the edge line turns there, a low steel-guarded corner lamp 0.15 m high.", walk=True, extra=_PAD)
P("FT_A_Stand", F_, "prop", (4, 4), None, "steel", "aircraft stand",
  "Middle of a parking stand inside the hangar, 4 x 4 m, 3 cm high: steel floor plates with worn tread round a grated drain, six flush tie-down rings, a hatch with fuel, air and power sockets under a lifting lid, oil, "
  "tyre marks along Y, a thin worn white nose line.", walk=True,
  extra={"aircraftStand": {"length": 17, "width": 14, "height": 4.9}, "building": {"groundFit": "Level", "solid": False}})
P("FT_A_MendBench", F_, "prop", (3, 1), None, "steel", "aircraft bench",
  "Aircraft fitter's bench 2.8 x 0.85 m: steel top with a vice and a rotor hub in pieces on a cloth, riveting gun on an air hose, drawers, sheet metal roller at one end, tall back board with the outlines of hanging tools.",
  extra={"workGiver": "DoBillsSmithy", "vehicleBay": {"reach": 34}})
P("FT_A_ServiceStair", F_, "prop", (2, 3), None, "steel", "service platform",
  "Wheeled work platform 1.7 x 2.8 m along Y: steps up to a grated deck at z 1.9 with rails and a drop gate, locking feet, a tool tray, air hose, worn green paint.")
P("FT_A_EngineStand", F_, "prop", (2, 2), None, "steel", "lift fan on a stand",
  "A lift fan of 1.4 m diameter out of an aircraft on a turning stand, half its cowling off: real twisted blades, one missing, stator, wiring loom, fuel lines capped with cloth and string, oil tray.")
P("FT_A_Tug", F_, "prop", (2, 3), None, "steel", "aircraft tug",
  "Low electric tow tractor 1.5 x 2.7 m along Y, front at -Y: thick steel body with dents, solid tyres, seat with split cover, tow hook and a tow bar lying along its side, lamps with reflector and glass.")
P("FT_A_FuelCart", F_, "prop", (2, 3), None, "steel", "fuel cart",
  "Fuel cart 1.6 x 2.8 m along Y: horizontal riveted tank on four wheels, hand pump and meter, hose reel with real layered hose, earthing cable, sand bucket.")
P("FT_A_PartsRack", F_, "prop", (3, 1), "Shelf", "steel", "aircraft parts rack",
  "Heavy rack 2.9 m wide, 2.6 m high, EMPTY decks of perforated plate on box beams, end frames with a parts crane hook, wheel chocks on the floor. 9 slots (3 a tier, 0.9 x 0.7 x 0.6 m).",
  storage={"slots": 9, "stores": ["Resources"]})
P("FT_A_JibHoist", F_, "prop", (1, 1), None, "steel", "jib hoist",
  "Post hoist 4.4 m tall: round steel post on a bolted base, an arm 0.9 m long folded back against it, chain hoist and hook, control pendant on a cable.")
P("FT_A_Windsock", F_, "prop", (1, 1), None, "steel", "wind sock",
  "Wind sock on a 5 m steel mast with a hinged foot: faded undyed and dull red cloth in real folds, half filled, on a turning ring; a small lamp on top.")
# The game's own things these two buildings use as they are.
P("FT_A_Number1", F_, "prop", (1, 1), None, "steel", "bay number",
  "The figure 1, 2.2 m high, painted in slate on the folds of the upper hangar wall behind it (outside.py).", wall=True, backY=0.951,
  extra={"passability": "Standable", "fillPercent": 0.0, "costs": {"Steel": 1}, "building": {"solid": False}})   # only paint, high up
P("FT_A_Number2", F_, "prop", (1, 1), None, "steel", "bay number",
  "The figure 2, 2.2 m high, painted in slate on the folds of the upper hangar wall behind it (outside.py).", wall=True, backY=0.951,
  extra={"passability": "Standable", "fillPercent": 0.0, "costs": {"Steel": 1}, "building": {"solid": False}})   # only paint, high up
P("WS_F_WallBase", "external", "upper", (1, 1), "UpperFloor", "steel", "wall base plate", "The vehicle workshop's, never drawn: what an upstairs wall stands on.", external=True)
for _n, _s, _b, _l in (("HospitalBed", (1, 2), "steel", "hospital bed"), ("VitalsMonitor", (1, 1), "electronics", "vitals monitor"), ("PlantPot", (1, 1), "ceramic", "plant pot"),
                       ("DeskComputer", (2, 1), "electronics", "computer desk"), ("EndTable", (1, 1), "timber", "end table"), ("Shelf", (2, 1), "steel", "shelf"),
                       ("ToolCabinet", (2, 1), "steel", "tool cabinet"), ("BiosculpterPod", (2, 3), "electronics", "biosculpter pod"), ("DrugLab", (3, 1), "steel", "drug lab"),
                       ("Armchair", (1, 1), "fabric", "armchair"), ("RF_P_Solar", (2, 3), "glass", "solar panel"),
                       ("FloodLight", (1, 1), "steel", "flood light")):
    P(_n, "external", "prop", _s, _n, _b, _l, "The game's own.", external=True)
for _n, _l in (("Concrete", "concrete"), ("SterileTile", "sterile tile"), ("WoodFloor", "wood floor")):
    P(_n, "external", "terrain", (1, 1), None, "concrete", _l, "The game's own.", external=True)

# What the player reads about the new pieces (the first 18 buildings' pieces use the first sentence of their desc).
TELL = {
    "FT_W_Bunker": "Cast concrete, a third of a metre thick. Built to be shot at.",
    "FT_W_BunkerPier": "A cast corner that ties two bunker walls together.",
    "FT_W_Blast": "A slab in front of a door, so nobody shoots straight through it.",
    "FT_D_Blast": "Half of a heavy double door. It slides, slowly, and then it stays shut.",
    "FT_D_Vault": "Fifteen centimetres of steel and a hand wheel, for things that should not burn.",
    "FT_K_Berm": "Earth heaped against a wall. Nothing stops a shell more cheaply.",
    "FT_K_Berm_B": "Earth heaped against a wall. Nothing stops a shell more cheaply.",
    "FT_K_BermCorner": "Earth heaped round a corner.",
    "FT_K_Wing": "Holds the earth back from the front of the bunker.",
    "FT_K_WingR": "Holds the earth back from the front of the bunker.",
    "FT_U_Slab": "A concrete roof with grass on it. From the air it is a small hill.",
    "FT_U_Slab_B": "A concrete roof with grass on it. From the air it is a small hill.",
    "FT_U_Slab_C": "A concrete roof with grass on it. From the air it is a small hill.",
    "FT_P_LongRack": "Eighteen rifles in a row, muzzles up. An empty hook means someone is out.",
    "FT_P_RowRack": "Two rows of rifles back to back, thirty-six in all, with just enough aisle to walk past.",
    "FT_P_HeavyRack": "Padded cradles for the guns that take two hands and a bad back.",
    "FT_P_MeleeWall": "Pegs and loops for blades, axes, spears and shields.",
    "FT_P_GunCase": "Pistols on felt under glass, handed out over the top.",
    "FT_P_ShellRack": "Heavy decking for closed ammunition crates.",
    "FT_P_GunBench": "Rods, rags and oil. A clean gun is a quiet kind of luck.",
    "FT_P_RollerTable": "Crates go in one end and roll to the other.",
    "FT_P_LightningMast": "Takes the lightning so the crates don't.",
    "FT_P_VentStack": "Lets the bunker breathe.",
    "FT_G_Vat": "A glass vat big enough for the largest machine. The body grows from the spine out.",
    "FT_G_NutrientTanks": "What the vats drink.",
    "FT_G_PipeWall": "Feed, return, coolant, drain, and one nobody has traced.",
    "FT_G_CoreRack": "Padded trays that keep mech cores from being shaken.",
    "FT_G_CoreEncoder": "Where a mech's core is written.",
    "FT_G_Gestator": "A ring of tool arms that finishes what the vat began.",
    "FT_G_ChargeDock": "A mech backs in, and the contacts close.",
    "FT_G_BodyHoist": "Lifts a finished body out of the liquid and lets it drip.",
    "FT_G_RepairBay": "Room, arms and light for mending a machine. A binder still does the mending.",
    "FT_U_Catwalk": "Steel grating with rails, high enough to look down into the vats.",
    "FT_U_CatwalkEnd": "Where the catwalk stops.",
    "FT_K_SlipApron": "A slope with rails in it, from the slipway into the hall.",
    "FT_B_Cradle": "A work boat hauled out on rails, half its bottom new.",
    "FT_B_NetRack": "Nets hung up to dry and to be mended.",
    "FT_B_BoatBench": "A long bench for planks, oars and patience.",
    "FT_B_Outboard": "An outboard motor with its cover off, waiting for a part.",
    "FT_B_RopeWall": "Oars, rope and a lifebuoy that has seen use.",
    "FT_B_GutTable": "A steel table with a drain. The catch is cleaned here.",
    "FT_B_IceMachine": "Makes ice all day and complains about it.",
    "FT_B_FishBins": "Boxes of ice for the day's catch.",
    "FT_B_Smoker": "Slow heat and wood smoke. Fish goes in, something that keeps comes out.",
    "FT_B_DryingRack": "Rods and hooks where fish hangs to dry.",
    "FT_B_CrabPots": "A stack of crab pots, none of them the same.",
    "FT_B_MooringPost": "A post deep enough to hold a boat in a storm.",
    "FT_H_Base_A": "Brick on a concrete foot. The ground floor takes the knocks.",
    "FT_H_Base_B": "Brick on a concrete foot, with a downpipe.",
    "FT_H_Base_C": "Brick on a concrete foot. The ground floor takes the knocks.",
    "FT_H_Base_D": "Brick on a concrete foot, with the meters and a tap.",
    "FT_H_Wall_A": "White render outside, washable inside.",
    "FT_H_Wall_B": "White render outside, washable inside, with a downpipe.",
    "FT_H_Wall_C": "White render outside, washable inside.",
    "FT_H_Window": "Daylight for people who can't go out for it.",
    "FT_H_WindowFin": "A hood keeps the noon sun off the beds.",
    "FT_H_WindowFin_C": "A hood keeps the noon sun off the beds.",
    "FT_H_Corner": "Ties the hospital's outer walls together.",
    "FT_H_Tee": "Ties the hospital's outer walls together.",
    "FT_H_WindowBase": "Daylight and a view of who is being carried in.",
    "FT_H_CornerBase": "Ties the hospital's outer walls together.",
    "FT_H_TeeBase": "Ties the hospital's outer walls together.",
    "FT_H_InnerTee": "Ties the partitions together.",
    "FT_H_Inner": "Washes clean. It has to.",
    "FT_H_InnerGlass": "Lets a nurse see the bed without opening the door.",
    "FT_H_DoorGlass": "The way in for those who can still walk.",
    "FT_H_DoorBay": "Goes up fast, for the ones who come lying down.",
    "FT_H_DoorIn": "Opens with an elbow.",
    "FT_H_Floor": "Quiet underfoot, a ceiling for the room below.",
    "FT_H_FloorLamp": "Quiet underfoot, with a lamp for the room below.",
    "FT_H_Roof": "A flat roof to walk on.",
    "FT_H_RoofLamp": "A flat roof to walk on, with a lamp for the room below.",
    "FT_H_Stair": "Sixteen steps. Nobody carrying a stretcher likes them.",
    "FT_H_Parapet": "Keeps people on the roof.",
    "FT_H_ParapetCorner": "Keeps people on the roof.",
    "FT_H_Canopy": "Keeps the rain off a stretcher.",
    "FT_H_Sign": "A white cross on green. Everyone knows what it means.",
    "FT_H_RoofPlant": "Clean cool air for three floors.",
    "FT_H_SurgeryTable": "A table, a good light, and steady hands if you are lucky.",
    "FT_H_ImplantTable": "You lie down with one arm and get up with two.",
    "FT_H_Scanner": "Looks inside without cutting.",
    "FT_H_ScanDesk": "Where somebody reads what the scanner saw.",
    "FT_H_Anaesthesia": "Counts you down from ten. You won't reach six.",
    "FT_H_ScrubSink": "Five minutes, up to the elbows.",
    "FT_H_InstrumentCart": "Everything laid out in the order it will be needed.",
    "FT_H_LimbPrinter": "Finishes artificial limbs to the measure of one body.",
    "FT_H_LimbRack": "Limbs and organs waiting for an owner.",
    "FT_H_MedStore": "Shelves for medicine and drugs. Someone counts them every night.",
    "FT_H_NurseDesk": "Someone is always awake behind it.",
    "FT_H_WaitSeats": "Four seats and nothing good to read.",
    "FT_H_Curtain": "All the privacy a ward has.",
    "FT_H_Gurney": "From the door to the table in under a minute.",
    "FT_A_Wall_A": "Corrugated steel on rails. Loud in the rain.",
    "FT_A_Wall_B": "A hangar wall with one of the posts that carry the roof.",
    "FT_A_Wall_C": "Corrugated steel on rails. Loud in the rain.",
    "FT_A_Top_C": "The upper half of a hangar wall.",
    "FT_A_Number1": "So a pilot knows which door is meant.",
    "FT_A_Number2": "So a pilot knows which door is meant.",
    "FT_A_Top_A": "The upper half of a hangar wall.",
    "FT_A_Top_B": "The upper half of a hangar wall, where a truss rests.",
    "FT_A_TopLight": "Wired glass, high up, for daylight in the hall.",
    "FT_A_Tee": "A post where two hangar walls meet.",
    "FT_A_CornerTop": "A lattice column, carried up to the roof.",
    "FT_A_TeeTop": "A post where two hangar walls meet.",
    "FT_A_RoofEdge": "The gutter side of a hangar roof.",
    "FT_A_RoofCorner": "The corner of a hangar roof.",
    "FT_A_Floor": "Plywood on steel decking.",
    "FT_A_FloorLamp": "Plywood on steel decking, with a lamp for the room below.",
    "FT_A_Corner": "A lattice column. Its trusses reach ten metres, so nothing stands in an aircraft's way.",
    "FT_A_Partition": "Keeps the noise of the hall out of the workshop, mostly.",
    "FT_A_PartitionGlass": "A window on the hall.",
    "FT_A_Door": "The small way in. Nobody lifts the big door for one person.",
    "FT_A_BigDoor": "Coated cloth and beams, six metres high. It folds up for anything with wings.",
    "FT_A_BigDoorHead": "The upper half of the hangar door, with its straps and pulleys.",
    "FT_A_Roof": "Corrugated steel over a long clear span.",
    "FT_A_RoofTruss": "Hangar roof with a riveted truss under it.",
    "FT_A_RoofSky": "Hangar roof that lets the day in.",
    "FT_A_RoofLamp": "Hangar roof with a bay lamp under it.",
    "FT_A_PadIn": "The middle of a landing pad.",
    "FT_A_PadSide": "The edge of a landing pad.",
    "FT_A_PadSideB": "The edge of a landing pad, mended once.",
    "FT_A_PadCorner": "The corner of a landing pad, with a lamp.",
    "FT_A_Stand": "Where an aircraft stands in the hangar, nose to the door.",
    "FT_A_MendBench": "Aircraft and vehicles parked in this hall are mended here.",
    "FT_A_ServiceStair": "Steps on wheels, to reach the parts that break.",
    "FT_A_EngineStand": "A lift fan with one blade short.",
    "FT_A_Tug": "Pulls what can't roll by itself.",
    "FT_A_FuelCart": "Fuel, a pump and a bucket of sand.",
    "FT_A_PartsRack": "Decks for plates, parts and whatever came off the last one.",
    "FT_A_JibHoist": "Lifts an engine so that three people don't have to.",
    "FT_A_Windsock": "Tells a pilot what the wind is about to do.",
}
