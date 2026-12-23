#!/usr/bin/env python3
"""Oil works: puts the models into the game's data (docs/design/oil.md "Models").

    python3 tools/oil/wire.py <Rim3D_Codex folder with OI_facts_*.json>

Writes each oil def's `visual` (model, facing, moving parts, sounds) and the kit's entries in assets/codex_art.json. Run it again
after export_oil.py when pieces change. Machines are Impassable and pipes `building.solid: false`, so none needs a Solids entry.
"""
import glob
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MESH = "/Game/Rim3D/Generated/Buildings/{p}/SM_{p}.SM_{p}"
PART = "/Game/Rim3D/Generated/Buildings/{p}/{p}_{q}_Game.{p}_{q}_Game"
STEEL = {"build": "SP_Build_Steel", "hit": "SP_Hit_SteelPanel", "break": "SP_Break_Prop", "debris": "SP_Debris_Steel"}
# A pipe def's plan and frame show one piece of the kit; UOilSubsystem draws it once built. They are made along x, the sim's north is y.
PIPES = {"Pipe": ("OI_P_Cradle", 90), "PipeValve": ("OI_P_Valve", 90), "PipeUnderground": ("OI_P_Mouth", 0), "PipePost": ("OI_P_Post", 0)}
ITEMS = ("CrudeOil", "Chemfuel", "Plastic")
FILES = ("Oil.json", "OilItems.json", "Materials.json")


def dump(d):
    """A def the way these files are written: one key a line."""
    return "  {\n" + ",\n".join(f"    {json.dumps(k)}: {json.dumps(v, ensure_ascii=False)}" for k, v in d.items()) + "\n  }"


def main():
    facts = {}
    for f in sorted(glob.glob(os.path.join(sys.argv[1], "OI_facts_*.json"))):
        with open(f) as h:
            facts.update(json.load(h))
    path = os.path.join(ROOT, "data/defs/Things/Oil.json")
    with open(path) as f:
        defs = json.load(f)
    for d in defs:
        name = d["defName"]
        piece, yaw = PIPES.get(name, (name, 0))
        parts = facts[piece]["parts"]
        v = {"mesh": MESH.format(p=piece), "turnEastWest": True}
        if yaw:
            v["meshYaw"] = yaw
        if name in PIPES:
            v["builtBy"] = "oil"
        elif "Glass" in parts:
            v["glassMesh"] = PART.format(p=piece, q="Glass")
        moving = [q for q in parts if q != "Glass"]
        if name == "PumpJack":
            v["moving"] = {"anims": name, "parts": [{"part": f"{name}_{q}", "mesh": PART.format(p=name, q=q)} for q in moving],
                           "play": [{"clip": "Pump", "when": "flow", "loop": True}]}
        v["parts"] = d["visual"]["parts"]
        v["sound"] = {**STEEL, **({"build": "SP_Build_Weld"} if name.startswith("Pipe") else {})}
        d["visual"] = v
    with open(path, "w") as f:
        f.write("[\n" + ",\n".join(dump(d) for d in defs) + "\n]\n")

    path = os.path.join(ROOT, "assets/codex_art.json")
    with open(path) as f:
        art = json.load(f)
    art["buildings"] = [b for b in art["buildings"] if b.get("art", {}).get("name", "") not in facts]
    owner = {piece: name for name, (piece, _) in PIPES.items()}
    for n in sorted(facts):
        parts = [f"{n}_{q}" for q in facts[n]["parts"]]
        art["prep"].pop(n, None)
        art["prep"][n] = {"kind": "building", "keepOrigin": True, "sharedSlots": "OI_Textures", **({"parts": parts} if parts else {})}
        folder = f"assets/raw/codex/{n}"
        b = {"name": n, "fbx": f"{folder}/{n}_Game.fbx", "combine": True, "slotTextureDir": "assets/raw/codex/OI_Textures",
             "sharedMaterialDir": "/Game/Rim3D/Generated/Oil/Materials", "normalOpenGL": True, "nanite": True}
        if parts:
            b["partFbx"] = [f"{folder}/{p}_Game.fbx" for p in parts]
        art["buildings"].append({"def": n if not n.startswith("OI_") else owner.get(n, "Pipe"),
                                 "credit": "Claude (our own model; scanned surfaces from Poly Haven and ambientCG, CC0)", "art": b})
    with open(path, "w") as f:
        f.write(json.dumps(art, indent=1))
    print(len(facts), "pieces,", len(defs), "defs")


if __name__ == "__main__":
    main()
