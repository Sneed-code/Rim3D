#!/usr/bin/env python3
"""Frontier Tropical preset buildings (sneed 2026-12-15, docs/design/preset-buildings.md): kit + plans -> the game.

    python3 tools/presets/make_preset.py [--out DIR] [pieces.json ...]

Reads tools/presets/kit.py, the layouts tools/presets/layout.py writes (layouts/<id>.json) and, when given, Astra's
pieces.json files (one per FT_* batch; copies are kept in tools/presets/pieces/ so a later run needs none). Writes, under
DIR (default: the repo):
  - data/defs/Things/FrontierTropical.json: one def per kit piece (category "Frontier"), each the child of the game def
    whose behaviour it copies (kit "base"), so RimWorld's numbers carry over; set dressing gets our numbers by material,
  - data/defs/Terrain/FrontierTropical.json: the floors (FT_F_*),
  - data/blueprints/FT_<Name>.json: the 21 pre-made blueprints (format rim3d-blueprint 2),
  - assets/codex_art.json entries for every piece Astra has delivered (only with pieces.json; without, no meshes).
A piece gets a mesh (and so needs a measured Solids def, docs/design/solids.md) only once its pieces.json entry exists.
The Astra build thread runs this after each batch lands; until then a dry run (--out /tmp/x) checks the logic.
"""
import argparse
from collections import deque
import glob
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from kit import KIT, TELL  # noqa: E402
import behaviour  # noqa: E402
import finishes  # noqa: E402
import sounds  # noqa: E402
from texts import TEXT  # noqa: E402

CATEGORY = "Frontier"
BIG_PIECES = ("FT_H_", "FT_A_")   # theirs come with their own behaviour (kit.py), not the rules of behaviour.py
BIG = ("FT_Hospital", "FT_Ward", "FT_Hangar", "FT_Flight")        # batches of buildings 22 and 23: a file and shell numbers of their own
SOURCE = "ours (sneed 2026-12-15: Frontier Tropical preset buildings, Codex Astra 6.3; docs/design/preset-buildings.md)"
SOURCE_BIG = "ours (sneed 2026-12-27: hospital and aircraft hangar; docs/design/preset-buildings.md)"
SOURCE_NEW = "ours (sneed 2026-12-26: growing hall, boathouse and armoury; docs/design/preset-buildings.md)"
MESH = "/Game/Rim3D/Generated/Buildings/{p}/SM_{p}.SM_{p}"
PART = "/Game/Rim3D/Generated/Buildings/{p}/{part}_Game.{part}_Game"
MATERIALS = "/Game/Rim3D/Generated/FrontierTropical/Materials"
ROT = {"S": "N", "E": "E", "N": "S", "W": "W"}      # layout face (front = local -Y) -> where the game says its front is (all FT defs: visual.turnEastWest)
CLIMB = {"E": "E", "W": "W", "N": "S", "S": "N"}    # stairs and ladders turn by the way they climb (vehicle workshop)

# Stuff a stuff-made piece is built of, by its material (first one the base def accepts).
STUFF_BY_MAT = {"block": ["BlocksGranite"], "concrete": ["BlocksGranite", "Steel"], "timber": ["WoodLog"],
                "steel": ["Steel"], "mesh": ["Steel"], "panel": ["Steel"], "glass": ["Steel"],
                "electronics": ["Steel"], "fabric": ["Cloth", "WoodLog"], "ceramic": ["BlocksMarble", "Steel"]}
STUFF_CAT = {"BlocksGranite": "Stony", "BlocksMarble": "Stony", "Steel": "Metallic", "WoodLog": "Woody", "Cloth": "Fabric"}
# Set dressing (no game def to copy): hit points and steel a cell, by material (ours, near RimWorld's furniture).
DRESSING = {"steel": (150, 15), "timber": (100, 12), "glass": (60, 10), "electronics": (80, 12), "fabric": (60, 8),
            "ceramic": (50, 6), "concrete": (250, 20), "mesh": (120, 8), "panel": (120, 10), "block": (300, 5)}
FLAMMABLE = {"timber": 1.0, "fabric": 1.0, "electronics": 0.2}
# Kit chunk masses for the fallback (kg a chunk) when Astra's pieces.json gives none.
CHUNK_KG = {"block": 60, "concrete": 80, "steel": 25, "timber": 12, "glass": 4, "electronics": 6, "fabric": 3,
            "ceramic": 5, "mesh": 8, "panel": 6}

# Sounds (docs/design/preset-buildings.md "Sounds"): cue names Astra's FT_Sounds run makes.
M = {"block": "Block", "concrete": "Concrete", "steel": "Steel", "timber": "Timber", "glass": "Glass", "mesh": "Mesh",
     "panel": "Panel", "fabric": "Fabric", "electronics": "Electronics", "ceramic": "Ceramic"}
DOOR_CUES = {"FT_D_Timber": "Timber", "FT_D_Inner": "Timber", "FT_D_Screen": "Screen", "FT_D_Steel": "Steel",
             "FT_D_Cold": "Cold", "FT_D_Bars": "Bars", "FT_D_Roller": "Roller", "FT_D_Gate": "Gate",
             "FT_D_FenceGate": "FenceGate", "FT_D_RailGate": "RailGate", "FT_D_PenGate": "RailGate",
             "FT_D_PaddockGate": "Paddock", "FT_D_Blast": "Gate", "FT_D_Vault": "Steel", "FT_H_DoorGlass": "Steel", "FT_H_DoorBay": "Roller",
             "FT_H_DoorIn": "Timber", "FT_A_Door": "Steel", "FT_A_BigDoor": "Roller"}
STEP_CUES = {"FT_F_Concrete": "Step_Stone", "FT_F_Epoxy": "Step_Stone", "FT_F_Dock": "Step_Stone",
             "FT_F_Yard": "Step_Stone", "FT_F_BeaconPad": "Step_Stone", "FT_F_Barn": "Step_Stone",
             "FT_F_Tile": "Step_Tile", "FT_F_Timber": "Step_Wood", "FT_F_Stage": "FT_Step_Deck",
             "FT_F_Deck": "FT_Step_Deck", "FT_F_Straw": "FT_Step_Straw", "FT_U_Gallery": "FT_Step_Grate", "FT_U_Catwalk": "FT_Step_Grate", "FT_U_CatwalkEnd": "FT_Step_Grate",
             "FT_U_Floor": "Step_Wood", "FT_Stair": "FT_Step_Grate", "FT_H_Floor": "Step_Tile", "FT_H_FloorLamp": "Step_Tile", "FT_H_Roof": "Step_Stone",
             "FT_H_RoofLamp": "Step_Stone", "FT_H_Stair": "Step_Stone", "FT_A_Floor": "Step_Wood", "FT_A_FloorLamp": "Step_Wood", "FT_Ladder": "FT_Step_Grate"}
# Terrain floors: the game floor whose numbers each copies.
FLOOR_PARENT = {"FT_F_Timber": "WoodFloor", "FT_F_Stage": "WoodFloor", "FT_F_Deck": "WoodFloor", "FT_F_Tile": "StoneTile"}


def use_cues(e):
    """Open/close cues a storage or cupboard plays when a pawn puts in or takes out (code task: storage sounds)."""
    parts = set(e.get("parts", []))
    if e["base"] == "FT_Fridge":
        return "FT_Use_Fridge_Open", "FT_Use_Fridge_Close"
    if parts & {"Door", "DoorL", "DoorR", "Lid"}:
        return ("FT_Use_Locker_Open", "FT_Use_Locker_Close") if e["mat"] != "timber" else ("FT_Use_Cupboard_Open", "FT_Use_Cupboard_Close")
    if e.get("storage"):
        return ("FT_Use_Shelf_Steel",) * 2 if e["mat"] != "timber" else ("FT_Use_Shelf_Timber",) * 2
    return None


def big_sounds(name, e):
    """Buildings 22 and 23 use the star port's sounds, which are in the game."""
    stone, glass = e["mat"] in ("concrete", "block"), e["mat"] == "glass"
    s = {"build": "SP_Build_Concrete" if stone else "SP_Build_Glass" if glass else "SP_Build_Steel",
         "hit": "SP_Hit_Concrete" if stone else "SP_Hit_Glass" if glass else "SP_Hit_SteelPanel",
         "break": "SP_Break_Concrete" if stone else "SP_Break_Glass" if glass else "SP_Break_Door" if e["kind"] == "door"
         else "SP_Break_Prop" if e["kind"] == "prop" else "SP_Break_SteelWall",
         "debris": "SP_Debris_Concrete" if stone else "SP_Debris_Steel"}
    if e["kind"] == "door":
        c = {"FT_H_DoorBay": "SP_Roller", "FT_A_BigDoor": "SP_Roller", "FT_A_Door": "SP_Door"}.get(name, "Door")
        s.update({"open": f"{c}_Open", "close": f"{c}_Close"})
    if name in STEP_CUES or "landingPad" in e.get("extra", {}).get("building", {}):
        s["step"] = STEP_CUES.get(name, "SP_Step_Pad")
    return s


MOTORS = {f"FT_{m}_Loop" for m in ("Cooler", "Fan", "Fridge", "Generator", "Pump", "Refinery", "Washer")}
# The machines' own noises out of the world's sounds (docs/design/sound.md "The whole world sounds"), over the kit's.
WORLD_SOUNDS = {
    "FT_RF_Solar": {"loop": "Mach_Solar"}, "FT_RF_Solar_Flat": {"loop": "Mach_Solar"}, "FT_P_SolarArray": {"loop": "Mach_Solar"},
    "FT_P_TV": {"loop": "Mach_Television"}, "FT_P_Monitor": {"loop": "Mach_Computer"}, "FT_P_HiTechBench": {"loop": "Mach_Computer"},
    "FT_P_ControlDesk": {"loop": "Mach_Computer"}, "FT_P_GuardDesk": {"loop": "Mach_Computer"}, "FT_H_ScanDesk": {"loop": "Mach_Computer"},
    "FT_P_Searchlight": {"loop": "Lamp_Buzz"}, "FT_P_CommsDesk": {"call": "Comms_Call"}, "FT_P_TradeBeacon": {"loop": "Mach_OrbitalBeacon"},
    "FT_P_BrewKettle": {"work": "Work_BrewStir"}, "FT_P_DrugLab": {"work": "Work_DrugLab"}, "FT_P_GunBench": {"work": "Work_Craft"},
    "FT_P_PoolTable": {"play": "Game_Billiards"}, "FT_P_PokerTable": {"play": "Game_Cards"}, "FT_P_ChessTable": {"play": "Game_Piece"},
    "FT_G_CoreEncoder": {"loop": "Mach_GeneLab"}, "FT_G_Gestator": {"loop": "Mach_GrowthVat"}, "FT_G_ChargeDock": {"loop": "Mach_MechCharger"},
    "FT_H_RoofPlant": {"loop": "Mach_HeavyFan"}, "FT_H_ImplantTable": {"work": "Work_Fabricate"}, "FT_H_Scanner": {"loop": "Mach_Biosculpter"},
    "FT_H_Anaesthesia": {"tick": "Vitals_Tick"}, "FT_H_LimbPrinter": {"loop": "Mach_Printer"}, "FT_A_MendBench": {"work": "Work_Machining"},
}


def sounds_of(name, e):
    return {**kit_sounds(name, e), **WORLD_SOUNDS.get(name, {})}


def kit_sounds(name, e):
    if e["batch"] in BIG:
        return big_sounds(name, e)
    mat = M[e["mat"]]
    s = {"build": f"FT_Build_{mat}", "hit": f"FT_Hit_{mat}", "break": f"FT_Break_{mat}", "debris": f"FT_Debris_{mat}"}
    if e["kind"] == "wall" and e["mat"] == "glass":       # a block wall with a pane: the wall's sounds, the pane's break
        s.update({"build": "FT_Build_Block", "hit": "FT_Hit_Glass", "break": "FT_Break_Glass", "debris": "FT_Debris_Block"})
    if e["kind"] == "wall" and e["mat"] == "timber":       # louvre walls are block walls with timber blades
        s.update({"build": "FT_Build_Block", "debris": "FT_Debris_Block"})
    if e["kind"] == "roof":
        s.update({"hit": "FT_Hit_Roof", "break": "FT_Break_Roof", "loop": "FT_Rain_Roof"})
    if e["kind"] == "door":
        c = DOOR_CUES.get(name) or {"timber": "Timber", "mesh": "Screen", "panel": "Cold"}.get(e["mat"], "Steel")
        s.update({"open": f"FT_Door_{c}_Open", "close": f"FT_Door_{c}_Close"})
    u = use_cues(e) if e["kind"] == "prop" else None
    if u:
        s["open"], s["close"] = u
    if name in ("FT_W_Louvre", "FT_W_Vent", "FT_W_Mesh"):
        s["loop"] = "FT_Louvre_Wind"           # quiet; plays when windy (code task)
    if name in STEP_CUES:
        s["step"] = STEP_CUES[name]
    if e.get("loop"):
        s["loop"] = e["loop"]
    if e.get("work"):
        s["work"] = e["work"]
    return s


def all_cues():
    """Every FT_* cue the defs name (the FT_Sounds brief's list is checked against this)."""
    cues = set()
    for n, e in KIT.items():
        cues |= {c for c in sounds_of(n, e).values() if c.startswith("FT_")}
    return sorted(cues | {c for c in ROOF_SOUND.values()})


# ---------------------------------------------------------------------------------------------------------- game defs
def load_game_defs(kind):
    out = {}
    for f in glob.glob(os.path.join(ROOT, "data", "defs", kind, "*.json")):
        if os.path.basename(f).startswith("Frontier"):
            continue            # what this script wrote last time
        with open(f) as fh:
            for d in json.load(fh):
                if isinstance(d, dict) and d.get("defName"):
                    out[d["defName"]] = d
    return out


def field(defs, name, key):
    while name in defs:
        if key in defs[name]:
            return defs[name][key]
        name = defs[name].get("parent")
    return None


def load_pieces(paths):
    kept = os.path.join(HERE, "pieces")
    files = list(paths) + (sorted(glob.glob(os.path.join(kept, "*.json"))) if os.path.isdir(kept) else [])
    found = {}
    for path in files:
        with open(path) as f:
            doc = json.load(f)
        entries = doc.get("pieces", doc) if isinstance(doc, dict) else doc
        if isinstance(entries, dict):
            entries = [dict(v, name=k) for k, v in entries.items()]
        for e in entries:
            if isinstance(e, dict) and e.get("name"):
                found.setdefault(e["name"], e)
    return found


def chunks_of(entry, mat):
    out = []
    for c in (entry or {}).get("chunks", []) or []:
        n = c if isinstance(c, str) else c.get("name")
        kg = None if isinstance(c, str) else (c.get("mass") or c.get("mass_kg") or c.get("massKg"))
        if n:
            out.append((n, round(float(kg), 1) if kg else float(CHUNK_KG[mat])))
    return out


def with_foot():
    """The walls and doors some layout stands on another wall: their band under the floor (z -0.5 to 0) is a part of its
    own (visual.footMesh), drawn on the ground storey only, or it would lie in the wall below, face on face."""
    found = set()
    for path in glob.glob(os.path.join(HERE, "layouts", "[0-9]*.json")):
        with open(path) as f:
            found |= {x["piece"] for x in finishes.windows(json.load(f))["instances"] if x["level"] and x["kind"] in ("wall", "door")}
    return found


FOOT = with_foot()


def has_foot(name, entry):
    bounds = entry.get("bounds") or {}
    return name in FOOT and isinstance(bounds, dict) and (bounds.get("min") or [0, 0, 0])[2] < -0.05


def art_of(d, name, e, entry):
    """The model's look from Astra's pieces.json entry: mesh, chunks, build-stage frame, moving and glass parts."""
    if not entry:
        return
    v = d["visual"]
    v["mesh"] = MESH.format(p=name)
    ch = chunks_of(entry, e["mat"])
    if ch:
        v["chunkMeshes"] = [PART.format(p=name, part=n) for n, _ in ch]
        v["chunkMass"] = [kg for _, kg in ch]
    v["frameMesh"] = PART.format(p=name, part=f"{name}__Frame")
    if has_foot(name, entry):
        v["footMesh"] = PART.format(p=name, part=f"{name}_Foot")
    rotor = behaviour.ROTORS.get(name, ("",))[0]
    for part in (e.get("parts", []) if name in TELL or name.startswith(BIG_PIECES) else behaviour.parts_of(name, e, entry)):
        pn = f"{name}_{part}"
        if part in ("Leaf", rotor):
            continue
        if part == "Glass":
            v["glassMesh"] = PART.format(p=name, part=pn)
            if name in TELL and entry.get("seeThrough"):
                v["glassOwn"] = True
            continue
        piv = next((p.get("pivot") for p in entry.get("parts", []) or [] if isinstance(p, dict) and p.get("name") == pn), None)
        mp = {"part": part, "mesh": PART.format(p=name, part=pn)}
        if isinstance(piv, list) and len(piv) >= 3:
            mp["at"] = [round(float(piv[0]), 3), round(-float(piv[1]), 3), round(float(piv[2]), 3)]
        v.setdefault("kitParts", []).append(mp)
    slots = [s for s in entry.get("sockets", []) or [] if isinstance(s, dict) and str(s.get("name", "")).startswith("Slot")]
    if slots and "slots" in (e.get("storage") or {}):
        pose = {"pose": e["storage"]["pose"]} if e["storage"].get("pose") else {}
        v["storeSlots"] = [{**pose, "name": s["name"], "at": [round(float(s["at"][0]), 3), round(-float(s["at"][1]), 3),
                                                      round(float(s["at"][2]), 3)], "size": s.get("size")} for s in slots]


def merge(into, extra):
    for k, v in extra.items():
        if isinstance(v, dict) and isinstance(into.get(k), dict):
            merge(into[k], v)
        else:
            into[k] = json.loads(json.dumps(v))


def shell_of(e):
    """Walls, doors, floors and roofs of buildings 22 and 23: the vehicle workshop's numbers (RimWorld's wall and door, the
    game's ceiling), of stone where they are concrete or block, of steel otherwise."""
    stuff = "BlocksGranite" if e["mat"] in ("concrete", "block") else "Steel"
    d = {"parent": "BuildingBase", "notes": f"The numbers of the game's {e['base']}, built of {'stone blocks' if stuff != 'Steel' else 'steel'}; its own look."}
    if e["kind"] == "wall":
        d.update({"passability": "Impassable", "fillPercent": 1.0, "costs": {stuff: 5},
                  "stats": {"maxHitPoints": 300, "workToBuild": 194.4, "flammability": 0.0}, "building": {"holdsRoof": True}})
    elif e["kind"] == "door":
        d.update({"thingClass": "Building_Door", "fillPercent": 1.0, "costs": {stuff: 25},
                  "stats": {"maxHitPoints": 160, "workToBuild": 1224, "flammability": 0.0}, "building": {"holdsRoof": True, "keepFacing": True}})
    else:
        d.update({"passability": "Standable", "costs": {stuff: 4}, "stats": {"workToBuild": 216.0},
                  "building": {"upperFloor": True, "floorStyle": True, "dragShape": "Filled", "solid": False}})
    return d


def make_def(name, e, things, entry):
    base = e["base"]
    d = {"defName": name, "label": e["label"], "description": TELL.get(name) or e["desc"].split(". ")[0].rstrip(".") + ".",
         "source": SOURCE_NEW if name in TELL else SOURCE, "designationCategory": CATEGORY, "size": e["size"],
         "visual": {"tintByStuff": False, "sound": sounds_of(name, e)}}
    ours = ["size", "visual", "designationCategory"]
    if e["batch"] in BIG:
        d["source"] = SOURCE_BIG
    if e["batch"] in BIG and e["kind"] in ("wall", "door", "upper"):
        d.update(shell_of(e))
    elif base and base in things:
        d["parent"] = base
        d["notes"] = f"Behaves and costs as the game's {base} (RimWorld's numbers); our look and sounds."
    else:
        hp, steel = DRESSING[e["mat"]]
        cells = e["size"][0] * e["size"][1]
        d.update({"parent": "BuildingBase", "passability": "PassThroughOnly", "fillPercent": 0.4,
                  "costs": {"Steel": steel * cells},
                  "stats": {"maxHitPoints": hp * cells, "workToBuild": 600.0 * cells,
                            "flammability": FLAMMABLE.get(e["mat"], 0.0)}})
        ours += ["costs", "stats", "passability", "fillPercent"]
        cls = base or "dressing"
        d["notes"] = f"{cls}: our numbers by material ({e['mat']}); see preset-buildings.md 'Behaviours to add'."
        if base == "FT_Steps" or base == "FT_Ramp" or base == "FT_Bollard":
            d["passability"] = "Standable" if base != "FT_Bollard" else "PassThroughOnly"
            d["fillPercent"] = 0.0 if base != "FT_Bollard" else 0.2
        if base == "FT_Fan":
            d.update({"passability": "Standable", "fillPercent": 0.0, "building": {"hangsFromCeiling": True}})
        if base == "FT_Fridge":
            d["building"] = {"storageStacksPerCell": 3}
        if base == "FT_Hydro":
            d["building"] = {"growTiers": 3}
        if e["kind"] == "roof":
            d.update({"passability": "Standable", "fillPercent": 0.0, "costs": {"Steel": 1},
                      "stats": {"maxHitPoints": 60, "workToBuild": 60.0, "flammability": 0.0}})
            d["notes"] = "A corrugated steel roof part: the roof's numbers (RoofGable: 1 stuff, 60 hit points, 60 s a cell)."
    if e.get("solid"):
        d.update({"passability": "Impassable", "fillPercent": 1.0})      # banks and wing walls: full cover, nobody walks through
    if e.get("walk"):
        d.update({"passability": "Standable", "fillPercent": 0.0})
    if e.get("ceiling"):
        d.setdefault("building", {})["hangsFromCeiling"] = True
    if e.get("wall"):
        d.setdefault("building", {})["wallMounted"] = True
    if e.get("power") and not (base and field(things, base, "power")):
        d["power"] = {"consumption": e["power"]} if e["power"] > 0 else {"production": -e["power"]}
        ours.append("power")
    if e.get("storage"):
        d.setdefault("building", {})["storeShows"] = e["storage"]
        ours.append("building.storeShows: stores `slots` stacks of its `stores` groups (StorageRules), drawn at the model's Slot sockets")
    if e.get("sleepingSlots"):
        d.setdefault("building", {})["sleepingSlots"] = e["sleepingSlots"]
        d["building"]["bunk"] = True
        # Mattress heights (m) per bunk: the model's Sleep0, Sleep1... sockets if it has them, else a standard bunk.
        socks = sorted((s for s in (entry or {}).get("sockets", []) or []
                        if isinstance(s, dict) and str(s.get("name", "")).startswith("Sleep")), key=lambda s: s["name"])
        heights = [round(float(s["at"][2]), 3) for s in socks] if len(socks) >= e["sleepingSlots"] else [0.45, 1.55]
        d["visual"]["sleepHeights"] = heights[:e["sleepingSlots"]]
        ours.append("building.bunk, visual.sleepHeights: a bunk sleeps two, one above the other (storage-buildings.md)")
    if e.get("motion"):
        d["visual"]["doorLeaf"] = {"motion": e.get("motion", "hinge")}
        if e.get("distance"):
            d["visual"]["doorLeaf"]["distance"] = e["distance"]
    d["visual"].update(e.get("visual", {}))
    d["ours"] = ours
    if not name.startswith(BIG_PIECES):
        behaviour.apply(d, name, e, entry, things)
    elif e["kind"] in ("wall", "door", "upper"):
        d.setdefault("power", {})["wiring"] = True      # the current runs in them, as in the walls, doors and ceilings of the other 21
    art_of(d, name, e, entry)
    if e.get("motion") and "mesh" in d["visual"]:
        d["visual"]["doorLeaf"]["mesh"] = PART.format(p=name, part=f"{name}_Leaf")
    merge(d, e.get("extra", {}))
    return d


def make_floor(name, e, terrain, entry):
    parent = FLOOR_PARENT.get(name)
    d = {"defName": name, "label": e["label"], "description": TEXT.get(name) or e["desc"].split(". ")[0].rstrip(".") + ".",
         "source": SOURCE, "designationCategory": CATEGORY, "kitFloor": True,
         "visual": {"sound": {"step": STEP_CUES.get(name, "Step_Stone")}, "floorSurface": name.lower()}}
    if parent and parent in terrain:
        d["parent"] = parent
        d["notes"] = f"The game's {parent} numbers; our look."
    else:
        # RimWorld's Concrete floor: 1 steel, 100 ticks (144 s of our work), beauty -1? kept 0 (unverified).
        d.update({"parent": "FloorBase", "costs": {"Steel": 1}, "stuff": False, "workToBuild": 144.0,
                  "stats": {"beauty": 0, "cleanliness": 0, "flammability": 0}, "affordances": ["Light", "Medium", "Heavy"]})
        d["unverified"] = ["costs", "workToBuild", "stats"]
        d["notes"] = "Concrete floor numbers (RimWorld's Concrete: 1 steel, 100 ticks)."
    d["ours"] = ["visual.floorSurface: the kit's own surface (assets/stuff_textures.json)"]
    return d


# ---------------------------------------------------------------------------------------------------------- blueprints
def stuff_for(name, things):
    e = KIT[name]
    cats = field(things, name, "stuffCategories")
    if not cats or field(things, name, "costStuffCount") is None:
        return None
    for s in STUFF_BY_MAT[e["mat"]] + ["Steel", "WoodLog", "BlocksGranite"]:
        if STUFF_CAT[s] in cats:
            return s
    return None


DIRS = {"N": (0, 1), "S": (0, -1), "E": (1, 0), "W": (-1, 0)}


def cells_of(x):
    sx, sy = KIT[x["piece"]]["size"]
    if x["face"] in ("E", "W"):
        sx, sy = sy, sx
    return [(x["i"] + a, x["j"] + b) for b in range(sy) for a in range(sx)]


def ground_of(L, cables):
    """The earthworks: [(cells, metres over the plot's mean height)], in the order the game must dig them. The first to
    name a corner keeps it, so the plinth comes first, then each ramp from the plinth outwards, then the yard."""
    # A storey stands 3 m over the ground under each cell, so everything under one roof stands on one height, or the floors
    # upstairs and the roof would step with the ground: a stage or a covered yard goes with the plinth, and a gatehouse with a
    # road through it has no plinth at all. Nor has a building whose plan names none (the hospital, the hangar: their pieces have a foot
    # of their own, and aircraft roll in); its ground is made level at the height of the land.
    over = {c for x in L["instances"] if x["level"] for c in cells_of(x)}
    flat = 0.0 if not L["plinth"] or any(x["piece"] == "FT_D_Gate" and not x["level"] and set(cells_of(x)) & over for x in L["instances"]) else 0.5
    plinth = {(c["i"], c["j"]): flat for c in L["plinth"]}
    plinth.update({c: flat for c in over})
    steps = [{}, {}, {}]
    yard = {}
    for x in L["instances"]:
        if x["level"]:
            continue
        cells = cells_of(x)
        if KIT[x["piece"]]["base"] in ("FT_Ramp", "FT_Steps"):
            dx, dy = DIRS[x["face"]]
            row = sorted(cells, key=lambda c: c[0] * dx + c[1] * dy)        # the plinth's side first
            high = plinth.get((row[0][0] - dx, row[0][1] - dy), 0.5)
            for k, c in enumerate(row):
                steps[k][c] = round(high * (len(row) - 1 - k) / len(row), 3)
        else:
            yard.update({c: 0.0 for c in cells})
    yard.update({(t["i"], t["j"]): 0.0 for t in L["terrain"]})
    yard.update({c: 0.0 for c in cables})
    ramps = {c for s in steps for c in s}
    yard = {c: 0.0 for c in yard if c not in plinth and c not in ramps}
    return [g for g in (plinth, *steps, yard) if g]


def rects_of(cells):
    """{(i, j): lift} -> rectangles (i, j, wide, deep, lift), few and always the same ones."""
    left, out = dict(cells), []
    for c in sorted(cells, key=lambda c: (c[1], c[0])):
        if c not in left:
            continue
        i, j = c
        lift, w, d = left[c], 1, 1
        while left.get((i + w, j)) == lift:
            w += 1
        while all(left.get((i + k, j + d)) == lift for k in range(w)):
            d += 1
        for b in range(d):
            for k in range(w):
                del left[(i + k, j + b)]
        out.append((i, j, w, d, lift))
    return out


def conduits_of(L, defs):
    """Walls, doors and ceilings carry the current (power.wiring). A powered piece that touches none of them and has no wired
    ceiling over it gets a cable along the ground: the shortest free way to the nearest wire."""
    level0 = [x for x in L["instances"] if x["level"] == 0]
    wired, built = set(), set()
    for x in level0:
        built |= set(cells_of(x))
        if merged(defs, x["piece"], "power", "wiring"):
            wired |= set(cells_of(x))
    under = {c for x in L["instances"] if x["kind"] == "upper" and x["level"] == 1 for c in cells_of(x)}
    made = []
    for x in sorted(level0, key=lambda x: (x["j"], x["i"], x["piece"])):
        mine = cells_of(x)
        if merged(defs, x["piece"], "power", "wiring") or not any(merged(defs, x["piece"], "power", k) for k in ("consumption", "output", "battery", "capacity")):
            continue
        sides = [(i + dx, j + dy) for i, j in mine for dx, dy in DIRS.values()]
        if set(mine) & under or any(s in wired for s in sides):
            continue
        q, came = deque(), {}
        for s in sorted(set(sides) - set(mine)):
            if s not in built and 0 <= s[0] < L["cellsX"] and 0 <= s[1] < L["cellsY"]:
                q.append(s)
                came[s] = None
        end = None
        while q and end is None:
            c = q.popleft()
            near = [(c[0] + dx, c[1] + dy) for dx, dy in DIRS.values()]
            if any(n in wired for n in near):
                end = c
                break
            for n in near:
                if n not in came and n not in built and 0 <= n[0] < L["cellsX"] and 0 <= n[1] < L["cellsY"]:
                    came[n] = c
                    q.append(n)
        if end is None:
            print(f"{L['id']}: no way for a cable from {x['piece']} at {x['i']},{x['j']}")
        while end is not None:
            wired.add(end)
            made.append(end)
            end = came[end]
    return sorted(set(made), key=lambda c: (c[1], c[0]))


def merged(defs, name, *path):
    """A field of a def, a child's own value before its parent's."""
    while name in defs:
        v = defs[name]
        for k in path:
            v = v.get(k) if isinstance(v, dict) else None
        if v is not None:
            return v
        name = defs[name].get("parent")
    return None


def finished(defs, pieces):
    """A child def for every piece and finish the buildings use."""
    known, out = {d["defName"]: d for d in defs}, {}
    for path in sorted(glob.glob(os.path.join(HERE, "layouts", "[0-9]*.json"))):
        with open(path) as f:
            L = finishes.windows(json.load(f))
        for x in L["instances"]:
            piece, name = x["piece"], finishes.name_of(L["id"], x, KIT, pieces)
            if name != piece and name not in out and piece in known:
                look, roof = finishes.BUILDINGS[L["id"]]
                out[name] = finishes.child_of(name, known[piece], look, roof if KIT[piece]["kind"] == "wall" else None,
                                              set(pieces[piece].get("materials") or []), piece == "FT_U_Ceiling" and name.endswith("Dark"))
    return [out[n] for n in sorted(out)]


def blueprint_of(L, things, terrain, pieces):
    W, D = L["cellsX"], L["cellsY"]
    parts = []

    def put(name, i, j, face, level, floor=False, piece=None):
        piece = piece or name       # what it is in the kit, whatever its finish
        known = KIT.get(piece.removesuffix(behaviour.FLAT))
        sx, sy = known["size"] if known else (1, 1)
        if face in ("E", "W"):
            sx, sy = sy, sx
        p = {"def": name, "x": i, "y": D - (j + sy)}
        if level:
            p["level"] = level
        if floor:
            p["floor"] = True
            if merged(terrain, name, "costStuffCount"):
                p["stuff"] = "BlocksMarble"
            parts.append(p)
            return
        s = stuff_for(piece, things) if piece in KIT else "Steel" if name == "FT_Roof" else None
        if s:
            p["stuff"] = s
        p["rot"] = (CLIMB if piece in ("FT_Stair", "FT_H_Stair", "FT_Ladder") else ROT)[face]
        p["sizeX"], p["sizeY"] = sx, sy
        parts.append(p)

    for t in sorted(L["terrain"], key=lambda t: (t["j"], t["i"])):
        put(t["floor"], t["i"], t["j"], "S", 0, floor=True)
    # Storey by storey, the floor before what stands on it; the roof after all walls; what hangs last, when its ceiling is planned.
    order = {"upper": 0, "wall": 1, "fence": 1, "door": 2, "access": 3, "prop": 4}
    hangs = [x for x in L["instances"] if KIT[x["piece"]].get("ceiling")]
    for x in sorted((x for x in L["instances"] if x not in hangs), key=lambda x: (x["level"], order.get(x["kind"], 5), x["j"], x["i"])):
        put(finishes.name_of(L["id"], x, KIT, pieces), x["i"], x["j"], x["face"], x["level"], piece=x["piece"])
    for i, j in conduits_of(L, things):
        put("PowerConduit", i, j, "S", 0)
    fitted = {}
    for f in L["fittings"]:
        lv = next((r[4] for r in L["roof"] if r[0] <= f["i"] <= r[2] and r[1] <= f["j"] <= r[3]), None)
        for c in cells_of(f):
            fitted[(c, lv)] = f
    for i0, j0, i1, j1, lv in L["roof"]:
        for j in range(j0, j1 + 1):
            for i in range(i0, i1 + 1):
                if ((i, j), lv) not in fitted:
                    put("FT_Roof", i, j, "S", lv)
    for f in L["fittings"]:
        lv = next((r[4] for r in L["roof"] if r[0] <= f["i"] <= r[2] and r[1] <= f["j"] <= r[3]), None)
        if lv is None:      # on a flat roof: the plain one, no tile of a slope
            put(f["piece"] + behaviour.FLAT, f["i"], f["j"], f["face"], 1)
        else:
            put(f["piece"], f["i"], f["j"], f["face"], lv)
    for x in sorted(hangs, key=lambda x: (x["level"], x["j"], x["i"])):
        put(x["piece"], x["i"], x["j"], x["face"], x["level"])
    return {"format": "rim3d-blueprint", "version": 2, "name": L["name"], "sizeX": W, "sizeY": D, "research": "",
            "style": "FrontierTropical",
            "ground": [{"x": i, "y": D - j - d, "sizeX": w, "sizeY": d, "lift": lift}
                       for g in ground_of(L, conduits_of(L, things)) for i, j, w, d, lift in rects_of(g)],
            "zones": [{"kind": z[0], "x": z[1], "y": D - 1 - z[4], "sizeX": z[3] - z[1] + 1, "sizeY": z[4] - z[2] + 1}
                      for z in L["zones"]],
            "parts": parts}


BP_FILE = {"coldstore": "FT_ColdStore", "hq": "FT_ColonyHQ", "rechall": "FT_RecHall", "messhall": "FT_MessHall",
           "tradepost": "FT_TradePost", "growhall": "FT_GrowHall", "hospital": "FT_Hospital", "hangar": "FT_AircraftHangar"}
ROOF_SOUND = {"build": "FT_Build_Steel", "hit": "FT_Hit_Roof", "break": "FT_Break_Roof", "debris": "FT_Debris_Steel",
              "loop": "FT_Rain_Roof"}
ROOF_DEF = {"defName": "FT_Roof", "parent": "RoofGable", "label": "corrugated roof", "source": SOURCE,
            "description": "Corrugated steel sheet on sage-green purlins with deep eaves and gutters, built on a ceiling.",
            "designationCategory": CATEGORY, "stuffCategories": ["Metallic"],
            "building": {"pitchDeg": 22, "roofCover": "Sheet"},
            "visual": {"sound": None},
            "ours": ["stuffCategories: steel sheet", "building.pitchDeg", "building.roofCover"],
            "notes": "RoofGable's numbers; drawn as one sheet over the whole slope (docs/design/roof-shell.md)."}


def add_unlocks(out, made_by_kind, defs_by_kind):
    """List each FT def under the research project it inherits (check_defs: prerequisite and unlocks must agree)."""
    for path in sorted(glob.glob(os.path.join(ROOT, "data", "defs", "Research", "*.json"))):
        with open(path) as f:
            text = f.read()
        projects = json.loads(text)
        for r in projects:
            for kind in ("Things", "Terrain"):
                lst = r.get("unlocks", {}).get(kind)
                if lst:
                    lst[:] = [x for x in lst if not (x in KIT and not KIT[x].get("external") or x.startswith("FT_") and "FT_Roof" in made_by_kind["Things"])]
        byname = {r["defName"]: r for r in projects}
        for kind, names in made_by_kind.items():
            for n in names:
                gate = field(defs_by_kind[kind], n, "researchPrerequisite")
                for g in ([gate] if isinstance(gate, str) else gate or []):
                    if g in byname:
                        byname[g].setdefault("unlocks", {}).setdefault(kind, []).append(n)
        if projects == json.loads(text):
            continue
        one_line = text.startswith("[\n  {")
        new = ("[\n" + ",\n".join("  " + json.dumps(d) for d in projects) + "\n]\n") if one_line else json.dumps(projects, indent=1)
        dest = os.path.join(out, "data", "defs", "Research", os.path.basename(path))
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        with open(dest, "w") as f:
            f.write(new)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=ROOT)
    ap.add_argument("--all", action="store_true", help="dry run: every piece as if delivered")
    ap.add_argument("--big", action="store_true", help="only buildings 22 and 23 (hospital, hangar): touches nothing of the others")
    ap.add_argument("pieces", nargs="*")
    a = ap.parse_args()
    if a.big:
        for n in [n for n, e in KIT.items() if e["batch"] not in BIG and not e.get("external")]:
            del KIT[n]
    things, terrain = load_game_defs("Things"), load_game_defs("Terrain")
    pieces = load_pieces(a.pieces)
    if a.all:
        pieces = {n: pieces.get(n, {"name": n, "chunks": [f"{n}__C01", f"{n}__C02"]}) for n in KIT}
    defs, floors = [], []
    for name, e in KIT.items():
        if e.get("external"):
            continue            # another job's def (kit.py): a blueprint may place it once the game has it
        if e["kind"] == "terrain":
            floors.append(make_floor(name, e, terrain, pieces.get(name)))
        elif e["kind"] == "roof" or e.get("auto") and e["kind"] == "trim":
            continue            # drawn by code from FT_Roof / the plinth edge (their meshes come from codex_art only)
        else:
            defs.append(make_def(name, e, things, pieces.get(name)))
    ROOF_DEF["visual"]["sound"] = ROOF_SOUND
    if not a.big:
        defs.append(ROOF_DEF)
    if not a.big:
        defs += behaviour.flat_fittings(defs)
    if not a.all:
        # Only delivered pieces get defs (an undelivered child would draw its parent's model); FT_Roof needs FT_R_Sheet.
        have = set(pieces) | {"FT_Roof"} | {n + behaviour.FLAT for n in pieces} if "FT_R_Sheet" in pieces else set(pieces)
        defs = [d for d in defs if d["defName"] in have]
        floors = [d for d in floors if d["defName"] in have]

    if not a.big:
        defs += finished(defs, pieces)

    def dump(path, items):
        if not items:
            return
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as f:
            f.write("[\n" + ",\n".join("  " + json.dumps(d) for d in items) + "\n]\n")
    dump(os.path.join(a.out, "data", "defs", "Things", "FrontierTropical.json"), [d for d in defs if d["source"] != SOURCE_BIG])
    dump(os.path.join(a.out, "data", "defs", "Things", "FrontierBig.json"), [d for d in defs if d["source"] == SOURCE_BIG])
    dump(os.path.join(a.out, "data", "defs", "Terrain", "FrontierTropical.json"), floors)
    used = {c for d in defs + floors for c in (d["visual"].get("sound") or {}).values()}
    cue_defs = [c for c in sounds.cue_defs("sneed 2026-12-15, tools/codex_assets/astra/presets/FT_Sounds.md") if c["defName"] in used]
    for c in cue_defs:          # a motor is heard running up and down (Sound.cpp)
        if c["defName"] in MOTORS:
            c["motor"] = True
    if cue_defs and not a.big:
        dump(os.path.join(a.out, "data", "defs", "SoundCues", "FrontierTropical.json"), cue_defs)
    made = {d["defName"] for d in defs + floors} | {"PowerConduit"} | {n for n, e in KIT.items() if e.get("external") and (n in things or n in terrain)}
    tdefs = dict(things, **{d["defName"]: d for d in defs})
    rdefs = dict(terrain, **{d["defName"]: d for d in floors})
    add_unlocks(a.out, {"Things": [d["defName"] for d in defs], "Terrain": [d["defName"] for d in floors]},
                {"Things": tdefs, "Terrain": rdefs})

    n = written = 0
    paths = sorted(glob.glob(os.path.join(HERE, "layouts", "2[23]_*.json" if a.big else "[0-9]*.json")))
    if not a.big:
        paths = [p for p in paths if os.path.basename(p)[:2] not in ("22", "23")]
    for path in paths:
        with open(path) as f:
            L = json.load(f) if a.big else finishes.windows(json.load(f))
        bp = blueprint_of(L, tdefs, rdefs, pieces)
        missing = sorted({p["def"] for p in bp["parts"]} - made)
        if missing:
            print(f"{L['id']}: not written, waiting for {len(missing)} pieces ({', '.join(missing[:4])}...)")
            continue
        out = os.path.join(a.out, "data", "blueprints", BP_FILE.get(L["id"][3:], "FT_" + L["id"][3:].title()) + ".json")
        os.makedirs(os.path.dirname(out), exist_ok=True)
        with open(out, "w") as f:
            f.write(json.dumps(bp, separators=(", ", ": ")).replace("}, {", "},\n {") + "\n")
        n += len(bp["parts"])
        written += 1

    if pieces:
        art_path = os.path.join(a.out, "assets", "codex_art.json")
        src = art_path if os.path.exists(art_path) else os.path.join(ROOT, "assets", "codex_art.json")
        with open(src) as f:
            art = json.load(f)
        ours = (lambda n: n.startswith(BIG_PIECES)) if a.big else (lambda n: n.startswith("FT_"))
        art["buildings"] = [b for b in art["buildings"] if not ours(b.get("def", ""))]
        for k in [k for k in art["prep"] if ours(k)]:
            del art["prep"][k]
        for name in sorted(k for k in KIT if k in pieces and not KIT[k].get("external") and ours(k)):
            e, entry = KIT[name], pieces[name]
            apart = e.get("parts", []) if name in TELL or name.startswith(BIG_PIECES) else behaviour.parts_of(name, e, entry)
            names = [c for c, _ in chunks_of(entry, e["mat"])] + [f"{name}_{p}" for p in apart] + [f"{name}__Frame"]
            prep = {"kind": "building", "keepOrigin": True, "sharedSlots": "FT_Textures", "parts": names}
            if name in behaviour.ROTORS and name not in TELL:       # it turns about its own middle
                prep["centreParts"] = [f"{name}_{behaviour.ROTORS[name][0]}"]
            foot = [f"{name}_Foot"] if not a.big and has_foot(name, entry) else []
            if foot:
                prep["foot"] = -0.005
            # Nanite draws no glass, liquid or ice: those pieces get plain far versions instead.
            clear = not a.big and bool(entry.get("seeThrough")) or "FT_Glass" in (entry.get("materials") or [])
            if clear and name not in TELL:
                prep["seeThrough"] = True
            if name in TELL:                                        # the 12-26 pieces: vertex colours count
                prep["tinted"] = True
            if e.get("wall"):
                prep["mount"] = {"backY": e.get("backY", 0.875), "keepZ": True}     # back on a 0.25 m wall face in the cell behind
            elif e.get("ceiling"):
                prep["mount"] = {"topZ": 2.75}                      # under the ceiling (level floor + 3 m - 0.25 m)
            art["prep"][name] = prep
            folder = f"assets/raw/codex/{name}"
            draw = {"nanite": False, "kit": True, "lods": [0.45, 0.18, 0.06]} if clear else {"nanite": True}
            if name in TELL:
                draw["vertexTint"] = "FT_N_"
            art["buildings"].append({"def": name, "credit": "Codex Astra 6.3 (our own model)", "art": {
                "name": name, "fbx": f"{folder}/{name}_Game.fbx", "combine": True,
                "slotTextureDir": "assets/raw/codex/FT_Textures", "sharedMaterialDir": MATERIALS, "normalOpenGL": True,
                **draw, "partFbx": [f"{folder}/{p}_Game.fbx" for p in names + foot], "partBoxCollision": True}})
        # The veranda rail without its post (finishes.windows).
        if "FT_W_Rail" in pieces:
            art["prep"]["FT_W_RailLow"] = dict({k: v for k, v in art["prep"]["FT_W_Rail"].items() if k != "foot"}, cutAbove=finishes.LOW_HEIGHT)
            low = json.loads(json.dumps(next(b for b in art["buildings"] if b.get("def") == "FT_W_Rail")).replace("FT_W_Rail/", "FT_W_RailLow/"))
            low["def"] = low["art"]["name"] = "FT_W_RailLow"
            low["art"]["fbx"] = "assets/raw/codex/FT_W_RailLow/FT_W_RailLow_Game.fbx"
            low["art"].pop("partFbx", None)
            art["buildings"].append(low)
        # The finishes' materials are made from a sample board, one square of each (tools/presets/finishes.glb).
        art["prep"]["FT_X_Board"] = {"kind": "building", "keepOrigin": True, "sharedSlots": "FT_Textures"}
        art["buildings"].append({"def": "FT_X_Board", "credit": "our own; scans by Poly Haven (CC0)", "art": {
            "name": "FT_X_Board", "fbx": "assets/raw/codex/FT_X_Board/FT_X_Board_Game.fbx", "combine": True,
            "slotTextureDir": "assets/raw/codex/FT_Textures", "sharedMaterialDir": MATERIALS, "normalOpenGL": True, "nanite": True}})
        os.makedirs(os.path.dirname(art_path), exist_ok=True)
        with open(art_path, "w") as f:
            f.write(json.dumps(art, indent=1, ensure_ascii=False) + "\n")
    print(f"{len(defs)} defs, {len(floors)} floors, {written} of {len(paths)} blueprints ({n} parts), kit facts for {len(pieces)} "
          f"pieces, {len(cue_defs)} of {len(all_cues())} FT cues")


if __name__ == "__main__":
    main()
