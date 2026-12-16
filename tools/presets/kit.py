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
