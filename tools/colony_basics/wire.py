#!/usr/bin/env python3
"""Puts Astra's colony furniture, benches, machines, turrets and stored goods (tools/colony_basics/pieces.json) in the older models' place
(docs/design/colony-basics.md). Safe to run again.

    python3 tools/colony_basics/wire.py

Writes assets/colony_basics_art.json (what tools/codex_prep.py and -run=GunArt read), takes the older models out of
assets/codex_art.json, and sets `visual.mesh`, `visual.frameMesh` (the half-built look), `visual.storeSlots` (where a shelf
shows its stacks) and the watermill's wheel in data/defs/Things. Then: python3 tools/solids_cloud.py <models> <names>.
"""
import glob
import json
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
MATERIALS = "/Game/Rim3D/Generated/FrontierTropical/Materials"  # the pre-made buildings' own: same slots, same pictures, so they are loaded once
SHARED = "CB_Textures"
WHEEL_RPM = 7  # a 2.5 m undershot wheel in a stream

# Where the flame stands and where the light comes from (metres above the floor), at the new models' fuel.
FIRE = {"TorchLamp": (1.3, 1.5), "Brazier": (1.02, 1.25), "DarklightBrazier": (1.02, 1.25)}


def asset(folder, mesh):
    return f"/Game/Rim3D/Generated/Buildings/{folder}/{mesh}.{mesh}"


def art_list(pieces):
    prep, buildings = {}, []
    for name, e in pieces.items():
        moving = e.get("parts", [])
        beside = [f"{name}_Wheel"] if "wheel" in e else []
        item = e.get("kind") == "item"
        frame = [] if item else [f"{name}__Frame"]
        entry = {"kind": "item" if item else "building", "keepOrigin": True, "turn": "none", "sharedSlots": SHARED, "lamps": False,
                 "parts": moving + (["Wheel"] if beside else []) + frame}
        if beside:
            entry["centreParts"] = beside
        if e.get("clear"):
            entry["seeThrough"] = True
        prep[name] = entry
        folder = f"assets/raw/codex/{name}"
        look = {"combine": True, "slotTextureDir": f"assets/raw/codex/{SHARED}", "sharedMaterialDir": MATERIALS, "normalOpenGL": True,
                "vertexTint": "FT_N_"}
        # Nanite draws no glass and no lamps: those models get plain far versions, like the pre-made buildings' ones.
        draw = {"nanite": False, "kit": True, "lods": [0.45, 0.18, 0.06]} if e.get("clear") or e.get("lamps") else {"nanite": True}
        credit = "Codex Astra 6.3 (our own model); textures: Poly Haven, ambientCG and Megascans scans"
        beside = beside + frame
        parts = {"partFbx": [f"{folder}/{p}_Game.fbx" for p in beside], "partBoxCollision": True} if beside else {}
        buildings.append({"def": name, "credit": credit, "art": {"name": name, "fbx": f"{folder}/{name}_Game.fbx", **look, **draw, **parts}})
        for part in moving:
            buildings.append({"def": name, "credit": credit, "art": {
                "name": f"{name}_{part}", "fbx": f"{folder}/{name}_{part}_Game.fbx", **look, "nanite": False, "kit": True}})
    return {"note": "Written by tools/colony_basics/wire.py", "prep": prep, "buildings": buildings}


def drop_old(pieces):
    path = os.path.join(ROOT, "assets", "codex_art.json")
    with open(path) as f:
        art = json.load(f)
    # Not the tools in hand, which name the toolkit as their def.
    held = {k for k, v in art["prep"].items() if v.get("kind") == "gun"}
    old = {b["art"]["name"] for b in art["buildings"] if b.get("def") in pieces and b["art"]["name"] not in held}
    art["buildings"] = [b for b in art["buildings"] if b.get("def") not in pieces or b["art"]["name"] in held]
    still = {b["art"]["name"] for b in art["buildings"]}
    gone = [k for k, v in art["prep"].items() if (k in old or v.get("def") in pieces) and k not in still]
    for k in gone:
        del art["prep"][k]
    with open(path, "w") as f:
        f.write(json.dumps(art, indent=1, ensure_ascii=False) + "\n")
    return gone


def set_key(block, key, value):
    """`"key": value` in a def's visual block's text, replaced or put first."""
    text = f'"{key}": {json.dumps(value)}'
    spot = re.search(rf'"{key}"\s*:\s*', block)
    if not spot:
        return "{" + text + ", " + block[1:].lstrip(" ")
    _, end = json.JSONDecoder().raw_decode(block, spot.end())
    return block[:spot.start()] + text + block[end:]


def wire_defs(pieces):
    """Edits only the visual blocks, so the files keep their layout."""
    done = set()
    for path in sorted(glob.glob(os.path.join(ROOT, "data", "defs", "Things", "*.json"))):
        with open(path, encoding="utf-8", newline="") as f:
            text = f.read()
        new = text
        for name, e in pieces.items():
            at = re.search(rf'"defName"\s*:\s*"{name}"', new)
            if not at:
                continue
            nxt = re.search(r'"defName"\s*:', new[at.end():])
            limit = at.end() + nxt.start() if nxt else len(new)
            hit = re.search(r'"visual"\s*:\s*', new[at.end():limit])
            if not hit:
                raise SystemExit(f"{name}: no visual block after its defName in {path}")
            start = at.end() + hit.end()
            _, end = json.JSONDecoder().raw_decode(new, start)
            block = new[start:end]
            if "wheel" in e:
                x, y, z = e["wheel"]
                block = set_key(block, "rotor", {"mesh": asset(name, f"{name}_Wheel_Game"), "at": [x, -y + 0.0, z], "axis": [1, 0, 0], "rpm": WHEEL_RPM})
            if e.get("slots"):
                block = set_key(block, "storeSlots", [{"name": f"Slot{i + 1:02d}", "at": [s["at"][0], -s["at"][1] + 0.0, s["at"][2]], "size": s["size"]}
                                                      for i, s in enumerate(e["slots"])])
            if e.get("kind") != "item":
                block = set_key(block, "frameMesh", asset(name, f"{name}__Frame_Game"))
            block = set_key(block, "mesh", asset(name, f"SM_{name}")) if json.loads(block).get("mesh") != asset(name, f"SM_{name}") else block
            if name in FIRE:
                block = set_key(block, "flame", {**json.loads(block)["flame"], "lift": FIRE[name][0]})
            json.loads(block)
            new = new[:start] + block + new[end:]
            if name in FIRE:
                nxt = re.search(r'"defName"\s*:', new[at.end():])
                limit = at.end() + nxt.start() if nxt else len(new)
                spot = re.compile(r'"glower"\s*:\s*').search(new, at.end(), limit)
                light, end = json.JSONDecoder().raw_decode(new, spot.end())
                new = new[:spot.end()] + json.dumps({**light, "lift": FIRE[name][1]}) + new[end:]
            done.add(name)
        if new != text:
            json.loads(new)
            with open(path, "w", encoding="utf-8", newline="") as f:
                f.write(new)
    return done


def main():
    with open(os.path.join(HERE, "pieces.json")) as f:
        pieces = json.load(f)
    with open(os.path.join(ROOT, "assets", "colony_basics_art.json"), "w") as f:
        f.write(json.dumps(art_list(pieces), indent=1, ensure_ascii=False) + "\n")
    gone = drop_old(pieces)
    done = wire_defs(pieces)
    print(f"{len(done)} defs wired, {len(gone)} older models taken out; not found: {sorted(set(pieces) - done)}")


if __name__ == "__main__":
    main()
