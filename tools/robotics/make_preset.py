#!/usr/bin/env python3
"""Robotics facility (sneed 2026-12-22, docs/design/robotics-facility.md): turns the layout and the kit into the game.

    python3 tools/robotics/make_preset.py

Reads tools/robotics/layout.json (layout.py makes it) and tools/robotics/pieces.json (export.py's facts, merged by
`--facts <RF_facts_*.json ...>`), and writes
  - data/defs/Things/RoboticsFacility.json: one def per piece, build menu "Robotics", unlocked by "robotics",
  - data/blueprints/RoboticsFacility.json: the pre-made blueprint, locked until that research,
  - the kit's lines in data/defs/Solids/Solids.json (the hulls the modelling scripts give each piece),
  - the kit's names in RoboticsBasic's unlocks (data/defs/Research/Robotics.json),
  - the kit's entries in assets/codex_art.json.
Frames and turns as the star port's: the sim's y is Blender's -y.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tools", "presets"))
from light_door import with_extras  # noqa: E402
W, D = 23, 18
ROT = {"S": "N", "E": "W", "N": "S", "W": "E"}
MESH = "/Game/Rim3D/Generated/Buildings/{p}/SM_{p}.SM_{p}"
PART = "/Game/Rim3D/Generated/Buildings/{p}/{part}_Game.{part}_Game"
SOURCE = "ours (sneed 2026-12-22: the robotics facility kit, modelled by Claude in Blender; docs/design/robotics-facility.md)"
RESEARCH = "RoboticsBasic"
BENCH = "RoboticsFacility"

LABELS = {
    "RoboticsFacility": "robotics facility", "RF_W_Window": "robotics window", "RF_W_Post": "robotics column wall", "RF_W_Corner": "robotics corner",
    "RF_W_Jamb": "robotics bay jamb", "RF_W_Sign": "robotics sign wall", "RF_W_Glass": "control room glass wall", "RF_D_Bay": "tilt-up bay door",
    "RF_D_Main": "robotics door", "RF_D_Inner": "control room door", "RF_P_TestStand": "drone test cage", "RF_P_DroneRack": "drone rack",
    "RF_P_Mill": "milling machine", "RF_P_Printer": "metal printer", "RF_P_PartsRack_A": "robot parts rack", "RF_P_PartsRack_B": "robot track rack",
    "RF_P_ElecBench": "electronics bench", "RF_P_Console": "robot control desk", "RF_P_Chair": "control room chair", "RF_P_Server": "server cabinet",
    "RF_P_BatteryCab": "battery cabinet", "RF_P_ToolCart": "tool cart", "RF_P_ToolWall": "tool wall", "RF_P_RobotBay": "robot charging bay",
    "RF_P_Pallet": "bar stock pallet", "RF_P_Crates": "hard cases (robotics)", "RF_P_Board": "planning board", "RF_P_RainTank": "rain tank",
    "RF_P_AirUnit": "air unit (robotics)", "RF_P_Solar": "roof solar panels", "RF_P_Mast": "radio mast", "RF_P_Turbine": "roof vent",
    "RF_P_Crane": "bridge crane", "RF_P_Workbench": "assembly bench", "RF_P_Fan": "ceiling fan (long rod)",
}
# Watts while running, ours; the solar panels are set dressing.
POWER = {BENCH: 500, "RF_P_TestStand": 150, "RF_P_Mill": 300, "RF_P_Printer": 200, "RF_P_Console": 100, "RF_P_Server": 100, "RF_P_AirUnit": 300,
         "RF_P_ElecBench": 60, "RF_P_RobotBay": 100, "RF_P_DroneRack": 60}
# Which clip plays when.
PLAY = {BENCH: ("Work", "working"), "RF_P_TestStand": ("Run", "on"), "RF_P_Mill": ("Cut", "on"), "RF_P_Printer": ("Print", "on"),
        "RF_P_AirUnit": ("Run", "on"), "RF_P_Turbine": ("Turn", "always"), "RF_P_Fan": ("Turn", "always"), "RF_P_Crane": ("Travel", "always")}
LOOPS = {"RF_P_Mill": "RF_Mill_Loop", "RF_P_Printer": "RF_Printer_Loop", "RF_P_AirUnit": "SP_AC_Loop", "RF_P_Server": "SP_Control_Loop",
         "RF_P_TestStand": "Robot_RotorSmall"}
# See-through or walked under.
OPEN = {"RF_P_Crane", "RF_P_Fan", "RF_P_Turbine", "RF_P_Solar", "RF_P_Mast"}
FILL = {"RF_P_Chair": 0.25, "RF_P_Pallet": 0.35, "RF_P_Crates": 0.45, "RF_P_Board": 0.3, "RF_P_ToolCart": 0.5}


def label_of(name):
    if name in LABELS:
        return LABELS[name]
    if name.startswith("RF_W_Block_"):
        return "robotics block wall " + name[-1]
    if name.startswith("RF_W_Louvre_"):
        return "robotics louvre wall " + name[-1]
    if name.startswith("RF_K_Deck_"):
        return "launch deck slab " + name[-2:]
    row, var = name.split("_")[2:4]
    var = {"Mid": "", "Frame": " with frame", "EndL": " left end", "EndR": " right end", "Lamp": " with lamp"}[var]
    return f"{'raised ' if row[0] == 'M' else ''}pitched roof row {int(row[1]) + 1}{var}"


def sounds_of(name, kind):
    concrete = {"build": "SP_Build_Concrete", "hit": "SP_Hit_Concrete", "break": "SP_Break_Concrete", "debris": "SP_Debris_Concrete"}
    steel = {"build": "SP_Build_Steel", "hit": "SP_Hit_SteelPanel", "break": "SP_Break_SteelWall", "debris": "SP_Debris_Steel"}
    if kind == "pad":
        return {**concrete, "step": "SP_Step_Pad"}
    if kind == "wall":
        glass = {"build": "SP_Build_Glass", "hit": "SP_Hit_Glass", "break": "SP_Break_Glass", "debris": "SP_Debris_Steel"}
        return glass if name in ("RF_W_Glass", "RF_W_Window") else concrete
    if kind == "door":
        bay = name == "RF_D_Bay"
        return {**steel, "build": "SP_Build_Weld", "break": "SP_Break_Door", "open": "SP_Roller_Open" if bay else "SP_Door_Open",
                "close": "SP_Roller_Close" if bay else "SP_Door_Close"}
    if kind == "floor":
        return {k: v for k, v in steel.items() if k != "hit"}
    s = {**steel, "break": "SP_Break_Radar" if name == "RF_P_Mast" else "SP_Break_Prop"}
    if name in LOOPS:
        s["loop"] = LOOPS[name]
    if name == BENCH:
        s["work"] = "RF_Cell_Work"
    return s


def make_def(name, kind, size, facts):
    cells = size[0] * size[1]
    d = {"defName": name, "source": SOURCE, "parent": "BuildingBase", "label": label_of(name), "designationCategory": "Robotics",
         "researchPrerequisite": RESEARCH, "size": size}
    v = {"mesh": MESH.format(p=name)}
    part = lambda q: PART.format(p=name, part=f"{name}_{q}")
    if facts["frame"]:
        v["frameMesh"] = PART.format(p=name, part=f"{name}__Frame")
    if "Glass" in facts["parts"]:
        v["glassMesh"] = part("Glass")
    box = {"shape": "box", "size": [0, 0, 1.0], "color": [0.38, 0.40, 0.32]}
    if kind == "wall":
        d.update({"passability": "Impassable", "fillPercent": 1.0, "costs": {"Steel": 5},
                  "stats": {"maxHitPoints": 300, "workToBuild": 194.4, "flammability": 0.0}, "building": {"holdsRoof": True}})
        box["size"] = [0, 0.3, 3.0]
        d["notes"] = "A steel wall's numbers (RimWorld's wall: 5 stuff, 300 hit points for steel, 135 ticks of work)."
    elif kind == "door":
        if name == "RF_D_Bay":
            leaf = {"motion": "tilt", "hingeY": 0.0, "hingeZ": 2.56}
        else:
            x, y, _ = facts["pivots"]["Leaf"]
            leaf = {"motion": "hinge", "hingeX": round(x, 3), "hingeY": round(-y, 3) + 0.0}
        v["doorLeaf"] = {**leaf, "mesh": part("Leaf")}
        d.update({"thingClass": "Building_Door", "fillPercent": 1.0, "costs": {"Steel": 25},
                  "stats": {"maxHitPoints": 160, "workToBuild": 1224, "flammability": 0.0}, "building": {"holdsRoof": True, "keepFacing": True}})
        box["size"] = [0, 0.3, 3.0]
        d["notes"] = "A door's numbers (RimWorld's door: 25 stuff, 160 hit points, 850 ticks of work); its outside keeps its side."
    elif kind == "floor":
        d.update({"passability": "Standable", "costs": {"Steel": 4}, "stats": {"workToBuild": 216.0},
                  "building": {"upperFloor": True, "floorStyle": True, "dragShape": "Filled", "solid": False}})
        box = {"shape": "box", "size": [0, 0, 0.2], "at": [0, 0, -0.2], "color": [0.50, 0.50, 0.47]}
        d["notes"] = "A roof piece at the star port roof's numbers; the sheet rises above its cell to the ridge."
    elif kind == "pad":
        d.update({"passability": "Standable", "fillPercent": 0.0, "costs": {"Steel": cells},
                  "stats": {"maxHitPoints": 250 * cells, "workToBuild": 144.0 * cells, "flammability": 0.0},
                  "building": {"solid": False, "groundFit": "Level"}})
        box = {"shape": "box", "size": [0, 0, 0.06], "color": [0.36, 0.35, 0.33]}
        d["ours"] = ["stats.maxHitPoints: a poured slab, ours"]
        d["notes"] = "Concrete at RimWorld's Concrete floor's numbers a cell (1 steel, 100 ticks), walked over."
    else:
        d.update({"passability": "Standable" if name in OPEN else "PassThroughOnly", "fillPercent": 0.0 if name in OPEN else FILL.get(name, 0.6),
                  "costs": {"Steel": 15 * cells}, "stats": {"maxHitPoints": 150 * cells, "workToBuild": 800.0 * cells, "flammability": 0.0}})
        d["ours"] = ["costs", "stats", "fillPercent"]
        d["notes"] = "Part of the robotics facility, at the star port props' numbers a cell."
        box["size"] = [0, 0, round(facts["box"][1][2], 2)]
        if name in OPEN:
            d["building"] = {"solid": False}
        if name == "RF_P_Chair":
            d["costs"], d["stats"]["maxHitPoints"], d["stats"]["workToBuild"] = {"Steel": 15}, 75, 400.0
        if name == BENCH:
            d.update({"interactionCell": True, "workGiver": "DoBillsSmithy", "fillPercent": 0.5, "costs": {"Steel": 250, "ComponentIndustrial": 8},
                      "stats": {"maxHitPoints": 500, "workToBuild": 7200.0, "flammability": 0.1},
                      # Where a finished machine stands: the middle of the launch deck, metres forward and left of the cell's middle.
                      "roboticsFacility": {"output": [9.5, 0.5], "outputRadius": 3}})
            d["ours"] = ["costs, stats, power: a fabrication bench's scale (RimWorld: 200 steel, 12 components), for a 5 x 3 cell with two robot arms",
                         "roboticsFacility: where finished robots and drones are put (docs/design/robotics-facility.md)"]
            d["notes"] = "Two arms and a turntable that build guard robots and drones (data/defs/Recipes/Robotics.json)."
        if name in POWER:
            d["power"] = {"consumption": POWER[name]}
            d["ours"].append("power.consumption: ours (it moves and sounds while it has power)")
        if name in PLAY:
            clip, when = PLAY[name]
            moving = [q for q in facts["parts"] if q != "Glass"]
            v["moving"] = {"anims": name, "parts": [{"part": f"{name}_{q}", "mesh": part(q)} for q in moving],
                           "play": [{"clip": clip, "when": when, "loop": True}]}
    v["parts"] = [box]
    v["sound"] = sounds_of(name, kind)
    d["visual"] = v
    return d


def main():
    kept = os.path.join(HERE, "pieces.json")
    if len(sys.argv) > 2 and sys.argv[1] == "--facts":
        facts = {}
        for path in sys.argv[2:]:
            with open(path) as f:
                facts.update(json.load(f))
        with open(kept, "w") as f:
            f.write("{\n" + ",\n".join(f"{json.dumps(k)}: {json.dumps(v)}" for k, v in sorted(facts.items())) + "\n}\n")
    with open(kept) as f:
        facts = json.load(f)
    with open(os.path.join(HERE, "layout.json")) as f:
        layout = json.load(f)
    kinds = {e["piece"]: e["kind"] for e in layout["instances"]}
    sizes = {e["piece"]: e["size"] for e in layout["instances"]}
    names = sorted(kinds)
    for n in names:
        assert facts[n]["size"] == sizes[n], (n, facts[n]["size"], sizes[n])
    defs = [make_def(n, kinds[n], sizes[n], facts[n]) for n in names]
    with open(os.path.join(ROOT, "data", "defs", "Things", "RoboticsFacility.json"), "w") as f:
        f.write("[\n" + ",\n".join("  " + json.dumps(with_extras(d)) for d in defs) + "\n]\n")

    order = {"pad": 0, "floor": 1, "wall": 2, "door": 3, "prop": 4, "roofprop": 5}
    out = [{"def": "Concrete", "x": x, "y": y, "floor": True} for x in range(W) for y in range(D - 6)]
    out += [{"def": "Concrete", "x": x, "y": y, "floor": True} for x in range(2, 5) for y in range(D - 6, D - 2)]
    for e in sorted(layout["instances"], key=lambda e: (e["level"], order[e["kind"]], e["j"], e["i"])):
        tx, ty = e["cells"]
        q = {"def": e["piece"], "x": e["i"], "y": D - e["j"] - ty}
        if e["level"]:
            q["level"] = e["level"]
        q["rot"], q["sizeX"], q["sizeY"] = ROT[e["face"]], tx, ty
        out.append(q)
    doc = {"format": "rim3d-blueprint", "version": 2, "name": "Robotics facility", "sizeX": W, "sizeY": D, "research": RESEARCH, "parts": out}
    with open(os.path.join(ROOT, "data", "blueprints", "RoboticsFacility.json"), "w") as f:
        f.write(json.dumps(doc, separators=(", ", ": ")).replace("}, {", "},\n {") + "\n")

    path = os.path.join(ROOT, "data", "defs", "Solids", "Solids.json")
    with open(path) as f:
        lines = f.read().rstrip().rstrip("]").rstrip().lstrip("[").strip("\n").split("\n")
    mine = set(names)
    lines = [q.rstrip(",") for q in lines if q.strip() and json.loads(q.rstrip(","))["defName"] not in mine]
    for d in defs:
        if d["passability"] == "PassThroughOnly" if "passability" in d else False:
            hulls = facts[d["defName"]]["hulls"]
            assert 0 < len(hulls) <= 16, d["defName"]
            lines.append("  " + json.dumps({"defName": d["defName"], "source": "mesh", "hulls": [[c for x, y, z in h for c in (x, round(-y, 3) + 0.0, z)] for h in hulls]},
                                           separators=(",", ":")))
    lines.sort(key=lambda q: json.loads(q)["defName"].lower())
    with open(path, "w") as f:
        f.write("[\n" + ",\n".join(lines) + "\n]\n")

    path = os.path.join(ROOT, "data", "defs", "Research", "Robotics.json")
    with open(path) as f:
        research = json.load(f)
    next(r for r in research if r["defName"] == RESEARCH)["unlocks"]["Things"] = names
    with open(path, "w") as f:
        f.write(json.dumps(research, indent=2) + "\n")

    path = os.path.join(ROOT, "assets", "codex_art.json")
    with open(path) as f:
        art = json.load(f)
    ours = lambda n: n.startswith("RF_") or n == BENCH
    art["buildings"] = [b for b in art["buildings"] if not ours(b.get("art", {}).get("name", ""))]
    for n in [k for k in art["prep"] if ours(k)]:
        del art["prep"][n]
    for n in names:
        parts = [f"{n}_{q}" for q in facts[n]["parts"]] + ([f"{n}__Frame"] if facts[n]["frame"] else [])
        art["prep"][n] = {"kind": "building", "keepOrigin": True, "sharedSlots": "RF_Textures", **({"parts": parts} if parts else {}),
                          **({"animSubframes": 4} if facts[n]["clips"] else {})}
        folder = f"assets/raw/codex/{n}"
        b = {"name": n, "fbx": f"{folder}/{n}_Game.fbx", "combine": True, "slotTextureDir": "assets/raw/codex/RF_Textures",
             "sharedMaterialDir": "/Game/Rim3D/Generated/Robotics/Materials", "normalOpenGL": True, "nanite": True}
        if parts:
            b["partFbx"] = [f"{folder}/{p}_Game.fbx" for p in parts]
            b["partBoxCollision"] = True
        art["buildings"].append({"def": n, "credit": "Claude (our own model; scanned surfaces from Poly Haven and ambientCG, CC0)", "art": b})
    with open(path, "w") as f:
        f.write(json.dumps(art, indent=1))
    print(f"{len(defs)} defs, {len(out)} blueprint parts, {sum(e['kind'] == 'floor' for e in layout['instances'])} of them roof")


if __name__ == "__main__":
    main()
