#!/usr/bin/env python3
"""Star port (sneed 2026-12-15, docs/design/star-port.md): turns the layout and Astra's kit into the game.

    python3 tools/starport/make_preset.py [pieces.json]

Reads tools/starport/layout.json (python3 tools/starport/layout.py makes it) and, when given, the kit's pieces.json
(Astra's SP_Kit run; a copy is kept in tools/starport/pieces/ so a later run needs none). Writes
  - data/defs/Things/StarPort.json: one def per kit piece, build menu "Star port", unlocked by "Flying machines",
  - data/blueprints/StarPort.json: the pre-made blueprint (Blueprints tab, "Pre-made"), locked until that research,
  - the kit's entries in assets/codex_art.json ("prep" for tools/codex_prep.py, "buildings" for the GunArt commandlet).
Frames and turns as the vehicle workshop's (tools/workshop/make_preset.py), whose helpers this uses.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tools", "presets"))
from light_door import hung, with_extras  # noqa: E402
sys.path.insert(0, os.path.join(ROOT, "tools", "workshop"))
import make_preset as ws  # noqa: E402  (load_pieces' kept folder is the workshop's; this passes its own files)

W, D = 25, 18
ROT = {"S": "N", "E": "W", "N": "S", "W": "E"}
MESH = "/Game/Rim3D/Generated/Buildings/{p}/SM_{p}.SM_{p}"
PART = "/Game/Rim3D/Generated/Buildings/{p}/{part}_Game.{part}_Game"
SOURCE = "ours (sneed 2026-12-15: the star port kit, Codex Astra 6.3; docs/design/star-port.md)"
RESEARCH = "FlyingMachines"
CATEGORY = "StarPort"

LABELS = {
    "SP_W_Plain_A": "port wall", "SP_W_Plain_B": "port wall (weathered)", "SP_W_Louvre": "port louvre wall",
    "SP_W_Pipes": "port pipe wall", "SP_W_Window": "control room window", "SP_W_Corner": "port corner",
    "SP_W_Tee": "port wall tee", "SP_W_Inner": "port inner wall", "SP_W_Jamb": "hangar door jamb",
    "SP_D_Main": "port door", "SP_D_Inner": "port inner door", "SP_D_Roller": "hangar roller door",
    "SP_F_Roof": "port roof", "SP_F_RoofEdge": "port roof edge", "SP_F_RoofCorner": "port roof corner",
    "SP_K_Edge": "pad kerb", "SP_K_Drain": "pad kerb with drain", "SP_K_Light": "pad kerb with light",
    "SP_K_Corner": "pad corner lamp", "SP_A_Drain": "trench drain", "SP_A_Mat": "door grate",
    "SP_P_FabBench": "aircraft fabrication bench", "SP_P_Console": "flight control console", "SP_P_Chair": "operator chair",
    "SP_P_ServerRack": "server rack", "SP_P_PartsRack": "aircraft parts rack", "SP_P_GasBottles": "gas bottles",
    "SP_P_CrateLarge": "supply crates", "SP_P_CrateSmall": "hard cases", "SP_P_Radar": "radar",
    "SP_P_Dish": "satellite dish", "SP_P_Antennas": "antenna mast", "SP_P_ACUnit": "air unit", "SP_P_Dome": "radome",
    "SP_P_Beacon": "warning beacon",
}
DOORS = {"SP_D_Main": {"motion": "hinge", "hingeX": -0.45}, "SP_D_Inner": {"motion": "hinge", "hingeX": -0.43},
         "SP_D_Roller": {"motion": "lift", "distance": 2.6}}
# Sounds by piece (cues from Astra's SP_Sounds run, game/Content/Rim3D/Sounds/cues/SP_*).
DOOR_SOUNDS = {"SP_D_Main": ("SP_Door_Open", "SP_Door_Close"), "SP_D_Inner": ("SP_Door_Open", "SP_Door_Close"),
               "SP_D_Roller": ("SP_Roller_Open", "SP_Roller_Close")}
LOOPS = {"SP_P_Radar": "SP_Radar_Loop", "SP_P_ACUnit": "SP_AC_Loop", "SP_P_ServerRack": "SP_Control_Loop"}
# Powered props (their loop plays while they have power), watts: ours.
POWER = {"SP_P_Radar": 400, "SP_P_ACUnit": 300, "SP_P_ServerRack": 150, "SP_P_Console": 100}
# Turning parts: (part name, rpm); the piece's pieces.json gives the pivot.
ROTORS = {"SP_P_Radar": ("SP_P_Radar_Rotor", 12), "SP_P_ACUnit": ("SP_P_ACUnit_Fan1", 240)}


def material_of(name):
    return "concrete" if name.startswith(("SP_Pad_", "SP_K_")) else "steel"


def sounds_of(name, kind):
    s = {}
    if kind in ("pad", "kerb", "apron"):
        s.update({"build": "SP_Build_Rebar" if kind == "kerb" else "SP_Build_Concrete", "hit": "SP_Hit_Concrete", "break": "SP_Break_Concrete",
                  "debris": "SP_Debris_Concrete", "step": "SP_Step_Pad"})
    elif kind in ("wall", "door"):
        s.update({"build": "SP_Build_Glass" if name == "SP_W_Window" else "SP_Build_Weld" if kind == "door" else "SP_Build_Steel",
                  "hit": "SP_Hit_Glass" if name == "SP_W_Window" else "SP_Hit_SteelPanel",
                  "break": "SP_Break_Door" if kind == "door" else ("SP_Break_Glass" if name == "SP_W_Window" else "SP_Break_SteelWall"),
                  "debris": "SP_Debris_Steel"})
    elif kind == "floor":
        s.update({"build": "SP_Build_Steel", "break": "SP_Break_SteelWall", "debris": "SP_Debris_Steel"})
    else:
        s.update({"build": "SP_Build_Steel", "hit": "SP_Hit_SteelPanel",
                  "break": "SP_Break_Radar" if name in ("SP_P_Radar", "SP_P_Dish", "SP_P_Antennas") else "SP_Break_Prop",
                  "debris": "SP_Debris_Steel"})
    if kind == "door":
        s["open"], s["close"] = DOOR_SOUNDS[name]
    if name in LOOPS:
        s["loop"] = LOOPS[name]
    if name == "SP_P_FabBench":
        s["work"] = "SP_Fab_Work"
    return s


def make_def(name, kind, size, entry):
    if kind in ("wall", "door", "floor"):
        d = ws.make_def(name, kind, size, entry)
        d["label"] = LABELS.get(name, d["label"])
    else:
        d = {"defName": name, "parent": "BuildingBase", "label": LABELS.get(name, "landing pad slab" if name.startswith("SP_Pad_") else name.lower()), "size": size,
             "visual": {"mesh": MESH.format(p=name)}}
        chunks = ws.chunks_of(entry)
        if chunks:
            d["visual"]["chunkMeshes"] = [PART.format(p=name, part=c["name"]) for c in chunks]
            d["visual"]["chunkMass"] = [round(float(c["mass"]), 1) if c["mass"] else 60.0 for c in chunks]
        cells = size[0] * size[1]
        if kind in ("pad", "kerb", "apron"):
            # Concrete as RimWorld's Concrete floor (1 steel, 100 ticks a cell), sturdier as a poured slab.
            d.update({"passability": "Standable", "fillPercent": 0.0, "costs": {"Steel": cells},
                      "stats": {"maxHitPoints": 250 * cells, "workToBuild": 144.0 * cells, "flammability": 0.0},
                      "building": {"solid": False, "groundFit": "Level"}})
            d["ours"] = ["stats.maxHitPoints: a poured slab, ours", "building.landingPad" if kind == "pad" else "passability"]
            if kind == "pad":
                d["building"]["landingPad"] = True
            d["visual"]["parts"] = [{"shape": "box", "size": [0, 0, 0.06], "color": [0.36, 0.35, 0.33]}]
            d["notes"] = "Concrete at RimWorld's Concrete floor's numbers a cell (1 steel, 100 ticks), walked over."
        else:
            # Props: set dressing at the workshop kit's numbers; the bench works.
            d.update({"passability": "PassThroughOnly", "fillPercent": 0.5, "costs": {"Steel": 15 * cells},
                      "stats": {"maxHitPoints": 150 * cells, "workToBuild": 800.0 * cells, "flammability": 0.0},
                      "building": {"solid": False}})
            d["ours"] = ["costs", "stats", "fillPercent"]
            d["visual"]["parts"] = [{"shape": "box", "size": [0, 0, 1.0], "color": [0.32, 0.34, 0.36]}]
            d["notes"] = "Set dressing of the star port kit."
            if name == "SP_P_FabBench":
                d.update({"interactionCell": True, "workGiver": "DoBillsSmithy", "fillPercent": 0.5,
                          "costs": {"Steel": 150, "ComponentIndustrial": 6}, "power": {"consumption": 350},
                          "stats": {"maxHitPoints": 250, "workToBuild": 4320.0, "flammability": 0.2},
                          "starPort": {"bench": True, "reach": 30}})
                d["building"] = {"solid": False}
                d["notes"] = ("Where flying machines are built and mended (star-port.md): its bills put the machine on the pad "
                              "within starPort.reach metres. A machining table's work and hit points, more steel and components.")
            if name in POWER:
                d["power"] = {"consumption": POWER[name]}
                d["ours"].append("power.consumption: ours (its hum plays while it has power)")
            if name in ROTORS and entry:
                part, rpm = ROTORS[name]
                for p in entry.get("parts", []) or []:
                    if isinstance(p, dict) and p.get("name") == part and isinstance(p.get("pivot"), list):
                        px, py, pz = (float(v) for v in p["pivot"][:3])
                        d["visual"]["rotor"] = {"mesh": PART.format(p=name, part=part), "at": [round(px, 3), round(-py, 3), round(pz, 3)],
                                                "axis": [0, 0, 1], "rpm": rpm}
    d["source"] = SOURCE
    d["designationCategory"] = CATEGORY
    d["researchPrerequisite"] = RESEARCH
    if entry and isinstance(entry.get("frame"), (dict, str)):
        frame = entry["frame"] if isinstance(entry["frame"], str) else entry["frame"].get("name", f"{name}__Frame")
        d["visual"]["frameMesh"] = PART.format(p=name, part=frame)
    if name == "SP_W_Window":
        # The brief asks for the pane as its own part; the game draws it with the shared see-through glass.
        d["visual"]["glassMesh"] = PART.format(p=name, part="SP_W_Window_Glass")
    sound = d["visual"].get("sound", {})
    sound.update(sounds_of(name, kind))
    d["visual"]["sound"] = sound
    return d


def part_names(name, kind, entry):
    names = [c["name"] for c in ws.chunks_of(entry)]
    if kind == "door":
        leaf = ws.door_of(name, entry)["leaf"]
        names = [leaf] + names
    for p in (entry or {}).get("parts", []) or []:
        if isinstance(p, dict) and p.get("name") and p["name"] not in names and not p["name"].endswith("_Leaf"):
            names.append(p["name"])
    if entry and entry.get("frame"):
        frame = entry["frame"] if isinstance(entry["frame"], str) else entry["frame"].get("name", f"{name}__Frame")
        names.append(frame)
    return names


def footprint_min(inst):
    sx, sy = inst["size"]
    if inst["face"] in ("E", "W"):
        sx, sy = sy, sx
    cx = inst["blender"]["x"] + W / 2.0
    cy = -inst["blender"]["y"] + D / 2.0
    return int(round(cx - sx / 2.0)), int(round(cy - sy / 2.0)), sx, sy, ROT[inst["face"]]


def main():
    with open(os.path.join(HERE, "layout.json")) as f:
        layout = json.load(f)
    kept = os.path.join(HERE, "pieces")
    files = list(sys.argv[1:]) + ([os.path.join(kept, f) for f in sorted(os.listdir(kept)) if f.endswith(".json")]
                                  if os.path.isdir(kept) else [])
    pieces = {}
    for path in files:
        pieces.update({k: v for k, v in ws.load_pieces([path]).items() if k.startswith("SP_") and k not in pieces})
    for entry in pieces.values():
        # The kit's pieces.json names a door's leaf motion "motion"; the workshop's reader looks for "door".
        if isinstance(entry, dict) and isinstance(entry.get("motion"), dict) and "door" not in entry:
            entry["door"] = entry["motion"]
    kinds, sizes = {}, {}
    for inst in layout["instances"]:
        kinds[inst["piece"]] = inst["kind"]
        sizes[inst["piece"]] = inst["size"]
    defs = [make_def(n, kinds[n], sizes[n], pieces.get(n)) for n in sorted(kinds)]
    with open(os.path.join(ROOT, "data", "defs", "Things", "StarPort.json"), "w") as f:
        f.write("[\n" + ",\n".join("  " + json.dumps(with_extras(d)) for d in defs) + "\n]\n")

    # The blueprint: the ground's concrete, then the ground pieces, then the roof and what stands on it.
    order = {"pad": 0, "kerb": 0, "apron": 0, "floor": 1, "wall": 2, "door": 3, "prop": 4}
    out = [{"def": "Concrete", "x": x, "y": y, "floor": True} for x in range(W) for y in range(D)]
    for inst in sorted(layout["instances"], key=lambda e: (e["level"], order[e["kind"]], e["j"], e["i"])):
        mx, my, sx, sy, rot = footprint_min(inst)
        e = {"def": inst["piece"], "x": mx, "y": my}
        if inst["level"] > 0:
            e["level"] = inst["level"]
        e["rot"], e["sizeX"], e["sizeY"] = rot, sx, sy
        out.append(e)
    out += hung("StarPort")
    blueprint = {"format": "rim3d-blueprint", "version": 2, "name": "Star port", "sizeX": W, "sizeY": D,
                 "research": RESEARCH, "parts": out}
    with open(os.path.join(ROOT, "data", "blueprints", "StarPort.json"), "w") as f:
        f.write(json.dumps(blueprint, indent=None, separators=(", ", ": ")).replace("}, {", "},\n {") + "\n")

    art_path = os.path.join(ROOT, "assets", "codex_art.json")
    with open(art_path) as f:
        art = json.load(f)
    art["buildings"] = [b for b in art["buildings"] if not b.get("art", {}).get("name", "").startswith("SP_")]
    for n in [k for k in art["prep"] if k.startswith("SP_")]:
        del art["prep"][n]
    for n in sorted(kinds):
        entry = pieces.get(n)
        names = part_names(n, kinds[n], entry)
        prep = {"kind": "building", "keepOrigin": True, "sharedSlots": "SP_Textures"}
        if names:
            prep["parts"] = names
        art["prep"][n] = prep
        folder = f"assets/raw/codex/{n}"
        b = {"name": n, "fbx": f"{folder}/{n}_Game.fbx", "combine": True, "slotTextureDir": "assets/raw/codex/SP_Textures",
             "sharedMaterialDir": "/Game/Rim3D/Generated/StarPort/Materials", "normalOpenGL": True, "nanite": True}
        if names:
            b["partFbx"] = [f"{folder}/{p}_Game.fbx" for p in names]
            b["partBoxCollision"] = True
        art["buildings"].append({"def": n, "credit": "Codex Astra 6.3 (our own model)", "art": b})
    with open(art_path, "w") as f:
        f.write(json.dumps(art, indent=1))
    print(f"{len(defs)} defs, {len(out)} blueprint parts; kit facts for {len(pieces)} pieces")


if __name__ == "__main__":
    main()
