#!/usr/bin/env python3
"""The things of town life (tools/townlife/props.py) as tools/codex_prep.py reads models, and their list (docs/design/town-ai.md).

    python3 tools/townlife/pack.py <folder of props.py> <flowers folder> <new folder> <material pictures> [more of them ...]

Writes <new folder>/<Name>/<Name>.glb, the pictures once in <new folder>/TL_Textures/ and assets/town_life_art.json. Runs in the cloud, once."""
import json
import os
import re
import struct
import sys

from PIL import Image

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SHARED, MATERIALS, SIDE = "TL_Textures", "/Game/Rim3D/Generated/TownLife/Materials", 1024
CLEAR = {"KD_Glass": [0.9, 0.95, 0.95, 0.25], "KD_BottleBlue": [0.1, 0.2, 0.5, 0.75], "KD_BottleBrown": [0.25, 0.12, 0.05, 0.8], "KD_BottleGreen": [0.08, 0.25, 0.12, 0.8], "KD_Water": [0.12, 0.16, 0.16, 0.6]}
CREDIT = "ours, from our own finished pieces (Codex Astra 6.3) and tools/townlife/props.py; textures: Poly Haven and ambientCG scans (CC0)"


def read(path):
    raw = open(path, "rb").read()
    size = struct.unpack("<I", raw[12:16])[0]
    return json.loads(raw[20:20 + size]), raw[20 + size:]


def write(path, doc, rest):
    text = json.dumps(doc, separators=(",", ":"), ensure_ascii=False).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 20 + len(text) + len(rest)) + struct.pack("<I4s", len(text), b"JSON") + text + rest)


def main():
    src, flowers, out, *sheets = sys.argv[1:]
    os.makedirs(os.path.join(out, SHARED), exist_ok=True)
    report = json.load(open(os.path.join(src, "props.json")))

    def sheet(name, what):
        if name.startswith("flower_"):
            if what == "Emissive":
                return None
            p = os.path.join(flowers, name, "textures", f"{name}_{ {'BaseColor': 'diff', 'Normal': 'nor_gl', 'ORM': 'arm'}[what]}_1k.jpg")
            return p if os.path.exists(p) else None
        return next((os.path.join(s, f"T_{name}_{what}.jpg") for s in sheets if os.path.exists(os.path.join(s, f"T_{name}_{what}.jpg"))), None)

    prep, buildings, used, bare = {}, [], {}, set()
    for name in sorted(report):
        doc, rest = read(os.path.join(src, name + ".glb"))
        doc["images"], doc["textures"] = [], []
        index = {}

        def texture(m, what):
            path = sheet(m, what)
            if path is None:
                return None
            file = f"T_{m}_{what}.jpg"
            used[file] = path
            if file not in index:
                index[file] = len(doc["textures"])
                doc["images"].append({"uri": f"../{SHARED}/{file}"})
                doc["textures"].append({"source": index[file]})
            return {"index": index[file]}
        for m in doc["materials"]:
            base = re.sub(r"\.\d+$", "", m["name"])
            m.clear()
            m.update({"name": base, "doubleSided": True, "pbrMetallicRoughness": {}})
            if base in CLEAR:
                m["alphaMode"] = "BLEND"
                m["pbrMetallicRoughness"] = {"baseColorFactor": CLEAR[base], "metallicFactor": 0.0, "roughnessFactor": 0.12}
            pbr = m["pbrMetallicRoughness"]
            for key, what, into in (("baseColorTexture", "BaseColor", pbr), ("metallicRoughnessTexture", "ORM", pbr), ("normalTexture", "Normal", m), ("emissiveTexture", "Emissive", m)):
                if (t := texture(base, what)) is not None:
                    into[key] = t
                    if what == "Emissive":
                        m["emissiveFactor"] = [1, 1, 1]
            if "baseColorTexture" not in pbr and base not in CLEAR:
                bare.add(base)
        # One entry per material: parts of two pieces that wear the same stuff share it.
        first, turn = {}, {}
        for i, m in enumerate(doc["materials"]):
            turn[i] = first.setdefault(m["name"], len(first))
        kept = {}
        for i, m in enumerate(doc["materials"]):
            kept.setdefault(turn[i], m)
        doc["materials"] = [kept[i] for i in range(len(kept))]
        for mesh in doc["meshes"]:
            for p in mesh["primitives"]:
                p["material"] = turn[p["material"]]
        os.makedirs(os.path.join(out, name), exist_ok=True)
        write(os.path.join(out, name, name + ".glb"), doc, rest)
        held = name.startswith("Tool_")
        prep[name] = {"kind": "item" if held else "building", "keepOrigin": True, **({"turn": "none"} if held else {}), "sharedSlots": SHARED, "lamps": False, "tinted": True}
        folder = f"assets/raw/codex/{name}"
        buildings.append({"def": "Toolkit" if held else name, "credit": CREDIT, "art": {
            "name": name, "fbx": f"{folder}/{name}_Game.fbx", "combine": True, "slotTextureDir": f"assets/raw/codex/{SHARED}", "sharedMaterialDir": MATERIALS,
            "normalOpenGL": True, "nanite": not held, **({"kit": True, "lods": [0.4, 0.12]} if held else {}), "vertexTint": "KD_"}})
    assert not bare, f"no pictures for {sorted(bare)}"
    for file, path in sorted(used.items()):
        im = Image.open(path).convert("RGB")
        im.resize((SIDE, SIDE), Image.LANCZOS).save(os.path.join(out, SHARED, file), quality=92)
    with open(os.path.join(REPO, "assets", "town_life_art.json"), "w") as f:
        f.write(json.dumps({"note": "What town life needs in hand and about the streets, written by tools/townlife/pack.py", "prep": prep, "buildings": buildings}, indent=1) + "\n")
    print(f"{len(prep)} models, {len(used)} pictures -> {out}")


if __name__ == "__main__":
    main()
