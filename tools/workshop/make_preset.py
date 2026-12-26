#!/usr/bin/env python3
"""Vehicle workshop (sneed 2026-12-13, docs/design/vehicle-workshop.md): turns the layout and Astra's kit into the game.

    python3 tools/workshop/make_preset.py [pieces.json ...]

Reads tools/workshop/layout.json (python3 tools/workshop/layout.py makes it) and, when given, the kit's pieces.json files
(Astra's three runs: WS_Shell, WS_Decks, WS_Props; also kept in tools/workshop/pieces/ so a later run needs none).
Writes
  - data/defs/Things/Workshop.json: one def per kit piece (walls, doors, floors, stairs, props), build menu "Workshop",
  - data/blueprints/VehicleWorkshop.json: the pre-made blueprint (Blueprints tab, "Pre-made"),
  - the kit's entries in assets/codex_art.json ("prep" for tools/codex_prep.py, "buildings" for the GunArt commandlet).

Frames: the layout's spec cell (i, j), j = 0 the front, Blender y up the cells; the sim's y = 15 - j (Unreal's import
turns Blender -Y into +Y). A piece's Blender turn about Z becomes the opposite game turn: face S (rotZ 0) North, E West,
N South, W East (BuildingSubsystem draws Rot4 East at yaw 90, Blender's E is yaw -90 after the import).
"""
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "presets"))
from light_door import with_extras  # noqa: E402
HERE = os.path.dirname(os.path.abspath(__file__))
D = 16
ROT = {"S": "N", "E": "W", "N": "S", "W": "E"}  # the blueprint file's N, E, S, W
MESH = "/Game/Rim3D/Generated/Buildings/{p}/SM_{p}.SM_{p}"
PART = "/Game/Rim3D/Generated/Buildings/{p}/{part}_Game.{part}_Game"
SOURCE = "ours (sneed 2026-12-13: the vehicle workshop kit, Codex Astra 6.3; docs/design/vehicle-workshop.md)"

LABELS = {
    "WS_W_Plain_A": "workshop wall", "WS_W_Plain_B": "workshop wall (weathered)", "WS_W_Plain_C": "workshop column wall",
    "WS_W_Corner": "workshop corner", "WS_W_Tee": "workshop wall tee", "WS_W_Jamb": "workshop door jamb",
    "WS_W_Louvre": "workshop louvre wall", "WS_W_Pipes_L0": "workshop pipe wall", "WS_W_Pipes_L1": "workshop pipe wall (middle)",
    "WS_W_Pipes_L2": "workshop pipe wall (top)", "WS_W_RollerUpper": "roller door housing", "WS_W_RollerHeader": "roller door header",
    "WS_W_Divider_A": "workshop divider wall", "WS_W_Divider_B": "workshop divider wall (tool board)",
    "WS_W_OfficeGlazed": "office window wall",
    "WS_D_RollerBay": "big roller door", "WS_D_RollerSmall": "side roller door", "WS_D_Person": "workshop door",
    "WS_D_PersonInterior": "workshop inner door", "WS_D_Office": "office door",
    "WS_F_DeckGrate": "steel grating deck", "WS_F_DeckPlate": "steel plate deck", "WS_F_Roof": "steel roof",
    "WS_F_RoofLamp": "steel roof with lamp", "WS_F_Skylight": "skylight roof", "WS_F_WallBase": "wall base plate",
    "WS_Stairs": "steel stairs",
    "WS_P_Crane": "gantry crane", "WS_P_Crate": "crate stack", "WS_P_Desk": "office desk", "WS_P_Dish": "satellite dish",
    "WS_P_Fan": "roof fan", "WS_P_Forge": "forge", "WS_P_FuelCage": "fuel cage", "WS_P_Hvac": "air unit",
    "WS_P_LiftPost": "vehicle lift post", "WS_P_Manifold": "pipe manifold", "WS_P_Mast": "antenna mast",
    "WS_P_PartsRack": "parts rack", "WS_P_PipeRun": "roof pipe run", "WS_P_SolarRow": "solar panels", "WS_P_Tank": "roof tank",
    "WS_P_ToolBench": "tool bench", "WS_P_Workbench": "workbench",
}
# Props the colonists walk over or under (the crane on its walkway, pipes along the roof).
STANDABLE = {"WS_P_Crane", "WS_P_PipeRun"}
# Doors: how their leaf moves (from the brief; pieces.json wins where it says otherwise).
DOORS = {
    "WS_D_RollerBay": {"motion": "lift", "distance": 3.0},
    "WS_D_RollerSmall": {"motion": "lift", "distance": 2.5},
    "WS_D_Person": {"motion": "hinge", "hingeX": -0.37},
    "WS_D_PersonInterior": {"motion": "hinge", "hingeX": -0.37},
    "WS_D_Office": {"motion": "hinge", "hingeX": -0.37},
}
# The benches that mend the vehicles parked in the bay.
BAY_BENCHES = {"WS_P_ToolBench"}
RAILED = {"WS_F_DeckGrate", "WS_F_DeckPlate"}


def load_pieces(paths):
    """Kit facts by piece name (chunks, door leaves), from Astra's pieces.json files and the kept copies."""
    kept = os.path.join(HERE, "pieces")
    found = {}
    files = list(paths)
    if os.path.isdir(kept):
        files += [os.path.join(kept, f) for f in sorted(os.listdir(kept)) if f.endswith(".json")]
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


def chunks_of(entry):
    out = []
    for c in (entry or {}).get("chunks", []) or []:
        if isinstance(c, str):
            out.append({"name": c, "mass": None})
        elif isinstance(c, dict) and c.get("name"):
            out.append({"name": c["name"], "mass": c.get("mass") or c.get("mass_kg") or c.get("massKg")})
    return out


def door_of(name, entry):
    door = dict(DOORS.get(name, {}))
    told = (entry or {}).get("door") or {}
    if told.get("move") == "slide_z":
        door["motion"] = "lift"
        if told.get("distance"):
            door["distance"] = float(told["distance"])
    elif told.get("move") == "hinge_z":
        door["motion"] = "hinge"
    leaf = told.get("leaf") or f"{name}_Leaf"
    door["leaf"] = leaf
    # The hinge from the leaf part's pivot (Blender metres; Unreal y = -Blender y).
    for part in (entry or {}).get("parts", []) or []:
        if isinstance(part, dict) and part.get("name") == leaf and isinstance(part.get("pivot"), list) and len(part["pivot"]) >= 2:
            if door.get("motion") == "hinge":
                door["hingeX"] = round(float(part["pivot"][0]), 3)
                door["hingeY"] = round(-float(part["pivot"][1]), 3)
    return door


def make_def(name, kind, size, entry):
    d = {"defName": name, "source": SOURCE, "parent": "BuildingBase", "label": LABELS.get(name, name.lower()),
         "designationCategory": "Workshop", "size": size}
    box = {"shape": "box", "size": [0, 0, 3.0], "color": [0.32, 0.34, 0.36]}
    visual = {"mesh": MESH.format(p=name)}
    chunks = chunks_of(entry)
    if chunks and kind != "floor":
        visual["chunkMeshes"] = [PART.format(p=name, part=c["name"]) for c in chunks]
        visual["chunkMass"] = [round(float(c["mass"]), 1) if c["mass"] else 40.0 for c in chunks]
    if kind == "wall":
        d.update({"passability": "Impassable", "fillPercent": 1.0, "costs": {"Steel": 5},
                  "stats": {"maxHitPoints": 300, "workToBuild": 194.4, "flammability": 0.0},
                  "building": {"holdsRoof": True}})
        box["size"] = [0, 0.5, 3.0]
        d["notes"] = "A steel wall's numbers (RimWorld's wall: 5 stuff, 300 hit points for steel, 135 ticks of work)."
    elif kind == "door":
        door = door_of(name, entry)
        visual["doorLeaf"] = {k: v for k, v in door.items() if k != "leaf"}
        visual["doorLeaf"]["mesh"] = PART.format(p=name, part=door["leaf"])
        visual["sound"] = {"open": "Door_Open", "close": "Door_Close"}
        d.update({"thingClass": "Building_Door", "fillPercent": 1.0, "costs": {"Steel": 25},
                  "stats": {"maxHitPoints": 160, "workToBuild": 1224, "flammability": 0.0},
                  "building": {"holdsRoof": True, "keepFacing": True}})
        box["size"] = [0, 0.5, 3.0]
        d["notes"] = "A door's numbers (RimWorld's door: 25 stuff, 160 hit points, 850 ticks of work); its outside keeps its side."
    elif kind == "floor":
        d.update({"passability": "Standable", "costs": {"Steel": 4}, "stats": {"workToBuild": 216.0},
                  "building": {"upperFloor": True, "floorStyle": True, "dragShape": "Filled", "solid": False}})
        box = {"shape": "box", "size": [0, 0, 0.2], "at": [0, 0, -0.2], "color": [0.32, 0.34, 0.36]}
        if name == "WS_F_WallBase":
            visual = {"hidden": True}
        elif name in RAILED:
            visual["rail"] = MESH.format(p="WS_Rail")
        d["notes"] = "A ceiling's numbers (the game's UpperFloor, built of steel), with its own look."
    elif kind == "stairs":
        d.update({"passability": "Impassable", "fillPercent": 0.5, "costs": {"Steel": 30},
                  "stats": {"maxHitPoints": 200, "workToBuild": 1440.0, "flammability": 0.0},
                  "building": {"climb": {"speedFactor": 0.6}}})
        box = {"shape": "box", "size": [0, 0, 1.5], "color": [0.32, 0.34, 0.36]}
        visual["turnEastWest"] = True
        d["notes"] = "The game's stairs' numbers, built of steel."
    else:
        cells = size[0] * size[1]
        d.update({"passability": "Standable" if name in STANDABLE else "PassThroughOnly", "fillPercent": 0.5,
                  "costs": {"Steel": 15 * cells}, "stats": {"maxHitPoints": 150 * cells, "workToBuild": 800.0 * cells, "flammability": 0.0}})
        box = {"shape": "box", "size": [0, 0, 1.0], "color": [0.32, 0.34, 0.36]}
        d["building"] = {"solid": False}
        d["ours"] = ["costs", "stats", "fillPercent", "building.solid: no measured shape yet (the kit's models are new; measure with SolidShapes later)"]
        d["notes"] = "Set dressing of the workshop kit: no work done at it yet."
        if name in BAY_BENCHES:
            # No interactionCell: the kit's benches stand with that side to the wall, so it is worked from any free side.
            d.update({"workGiver": "DoBillsSmithy", "vehicleBay": {"reach": 18}})
            d["ours"].append("vehicleBay")
            d["notes"] = ("Vehicles parked in its room, within vehicleBay.reach metres, are mended by its bills "
                          "(docs/design/vehicle-workshop.md 'Mending vehicles').")
            visual["sound"] = {"work": "SP_Fab_Work"}
    visual["parts"] = [box]
    d["visual"] = visual
    return d


def footprint_min(inst):
    """The footprint's lowest sim corner (rotation applied) and the game's facing."""
    sx, sy = inst["size"]
    face = inst["face"]
    if face in ("E", "W"):
        sx, sy = sy, sx
    bx, by = inst["blender"]["x"], inst["blender"]["y"]
    cx = bx + 10.0          # sim x of the footprint's middle
    cy = -by + D / 2.0      # sim y (Blender y turned over)
    # Stairs climb the way they face in the sim, and x is not turned over: Blender's E (climbing +x) is the sim's East
    # (drawn half round more, visual.turnEastWest).
    rot = {"E": "E", "W": "W"}.get(face, ROT[face]) if inst["kind"] == "stairs" else ROT[face]
    return int(round(cx - sx / 2.0)), int(round(cy - sy / 2.0)), sx, sy, rot


def main():
    with open(os.path.join(HERE, "layout.json")) as f:
        layout = json.load(f)
    pieces = load_pieces(sys.argv[1:])
    kinds, sizes = {}, {}
    for inst in layout["instances"]:
        kinds[inst["piece"]] = inst["kind"]
        sizes[inst["piece"]] = inst["size"]
    defs = [make_def(n, kinds[n], sizes[n], pieces.get(n)) for n in sorted(kinds)]
    with open(os.path.join(ROOT, "data", "defs", "Things", "Workshop.json"), "w") as f:
        f.write("[\n" + ",\n".join("  " + json.dumps(with_extras(d)) for d in defs) + "\n]\n")

    # The blueprint: per level, the ground's concrete first, then ceilings (floors), then what stands on them.
    order = {"floor": 0, "wall": 1, "door": 2, "stairs": 3, "prop": 4}
    parts = []
    for x in range(20):
        for y in range(D):
            parts.append({"def": "Concrete", "x": x, "y": y, "floor": True, "level": 0})
    for inst in sorted(layout["instances"], key=lambda e: (e["level"], order[e["kind"]], e["j"], e["i"])):
        mx, my, sx, sy, rot = footprint_min(inst)
        part = {"def": inst["piece"], "stuff": "", "x": mx, "y": my, "level": inst["level"], "rot": rot, "sizeX": sx, "sizeY": sy}
        parts.append(part)
    out = []
    for p in parts:
        e = {"def": p["def"]}
        e["x"], e["y"] = p["x"], p["y"]
        if p["level"] > 0:
            e["level"] = p["level"]
        if p.get("floor"):
            e["floor"] = True
        else:
            e["rot"] = p["rot"]
            e["sizeX"], e["sizeY"] = p["sizeX"], p["sizeY"]
        out.append(e)
    blueprint = {"format": "rim3d-blueprint", "version": 2, "name": "Vehicle workshop", "sizeX": 20, "sizeY": D, "parts": out}
    os.makedirs(os.path.join(ROOT, "data", "blueprints"), exist_ok=True)
    with open(os.path.join(ROOT, "data", "blueprints", "VehicleWorkshop.json"), "w") as f:
        f.write(json.dumps(blueprint, indent=None, separators=(", ", ": ")).replace("}, {", "},\n {") + "\n")

    # The art pipeline: one prep entry per GLB piece (the rail too), all slots in one shared texture folder.
    art_path = os.path.join(ROOT, "assets", "codex_art.json")
    with open(art_path) as f:
        art = json.load(f)
    names = sorted(set(kinds) | {"WS_Rail"})
    art["buildings"] = [b for b in art["buildings"] if not b.get("art", {}).get("name", "").startswith(("WS_W_", "WS_D_", "WS_F_", "WS_P_", "WS_Stairs", "WS_Rail"))]
    for n in list(art["prep"]):
        if n.startswith(("WS_W_", "WS_D_", "WS_F_", "WS_P_")) or n in ("WS_Stairs", "WS_Rail"):
            del art["prep"][n]
    for n in names:
        entry = pieces.get(n)
        part_names = [c["name"] for c in chunks_of(entry)] if kinds.get(n) != "floor" else []
        if kinds.get(n) == "door":
            part_names.insert(0, door_of(n, entry)["leaf"])
        prep = {"kind": "building", "keepOrigin": True, "sharedSlots": "WS_Textures"}
        if part_names:
            prep["parts"] = part_names
        elif chunks_of(entry):
            prep["drop"] = [f"{n}__C"]  # a floor tile's pre-cut chunks: not drawn (floors don't break apart yet)
        art["prep"][n] = prep
        folder = f"assets/raw/codex/{n}"
        b = {"name": n, "fbx": f"{folder}/{n}_Game.fbx", "combine": True, "slotTextureDir": "assets/raw/codex/WS_Textures",
             "sharedMaterialDir": "/Game/Rim3D/Generated/Workshop/Materials", "normalOpenGL": True, "nanite": True}
        if part_names:
            b["partFbx"] = [f"{folder}/{p}_Game.fbx" for p in part_names]
            b["partBoxCollision"] = True
        art["buildings"].append({"def": n if n in kinds else "", "credit": "Codex Astra 6.3 (our own model)", "art": b})
    with open(art_path, "w") as f:
        f.write(json.dumps(art, indent=1))
    print(f"{len(defs)} defs, {len(out)} blueprint parts, {len(names)} art entries; kit facts for {len(pieces)} pieces")


if __name__ == "__main__":
    main()
