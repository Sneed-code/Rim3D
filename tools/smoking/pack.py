#!/usr/bin/env python3
"""Astra's close-up smoking, drinking and drug things as tools/codex_prep.py reads models, and their list (docs/design/smoking.md).

    python3 tools/smoking/pack.py <delivered folder: pieces/> <shared material pictures> <new folder>

Writes <new folder>/<Name>/<Name>.glb, the pictures once in <new folder>/SK_Textures/ and assets/smoking_art.json. The delivered folder
stays as it is. Runs in the cloud, once per delivery."""
import json
import math
import os
import struct
import sys

from PIL import Image

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SHARED, MATERIALS, SIDE = "SK_Textures", "/Game/Rim3D/Generated/Smoking/Materials", 1024
TAKEN = ["Tool_Joint", "Tool_Joint_Fresh", "Tool_Joint_Half", "Tool_Pipe", "Tool_Pipe_Clay", "Tool_Pipe_Cob", "Tool_Pipe_Carved", "Tool_Hose", "Tool_HoseLink",
        "Tool_BeerBottle", "Tool_BeerBottle_B", "Tool_Mug", "Tool_TeaCup", "Tool_Injector", "Tool_Pill", "Tool_Straw", "Tool_Lighter", "Tool_Lighter_B", "Tool_PowderMirror"]
OPEN = {"Tool_Lighter": ("Tool_Lighter_Lid", -115)}  # seen only while it burns: the lid is open (degrees about Blender's z)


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
    src, sheets, out = sys.argv[1:4]
    os.makedirs(os.path.join(out, SHARED), exist_ok=True)
    prep, buildings, used = {}, [], set()
    for name in TAKEN:
        doc, rest = read(os.path.join(src, "pieces", name + ".glb"))
        for image in doc.get("images", []):
            used.add(os.path.basename(image["uri"]))
            image["uri"] = f"../{SHARED}/" + os.path.basename(image["uri"])
        clear = False
        for m in doc["materials"]:
            if m["name"] == "KD_MirrorGlass":
                m.pop("alphaMode", None)  # silvered: nothing shows through
            clear |= m.get("alphaMode") == "BLEND"
        if name in OPEN:
            part, turn = OPEN[name]
            node = next(n for n in doc["nodes"] if n["name"] == part)
            node["rotation"] = [0, math.sin(math.radians(turn) / 2), 0, math.cos(math.radians(turn) / 2)]  # glTF's y is Blender's z
        os.makedirs(os.path.join(out, name), exist_ok=True)
        write(os.path.join(out, name, name + ".glb"), doc, rest)
        prep[name] = {"kind": "item", "keepOrigin": True, "turn": "none", "sharedSlots": SHARED, "lamps": False, "tinted": True}
        folder = f"assets/raw/codex/{name}"
        buildings.append({"def": "Toolkit", "credit": "Codex Astra 6.3 (our own model); textures: Poly Haven and ambientCG scans (CC0)", "art": {
            "name": name, "fbx": f"{folder}/{name}_Game.fbx", "combine": True, "slotTextureDir": f"assets/raw/codex/{SHARED}", "sharedMaterialDir": MATERIALS,
            "normalOpenGL": True, "nanite": False, "kit": True, "lods": [0.4, 0.12], "vertexTint": "KD_"}})
    for picture in sorted(used):
        im = Image.open(os.path.join(sheets, picture)).convert("RGB")
        im.resize((SIDE, SIDE), Image.LANCZOS).save(os.path.join(out, SHARED, picture), quality=92)
    with open(os.path.join(REPO, "assets", "smoking_art.json"), "w") as f:
        f.write(json.dumps({"note": "Small things people smoke, drink and take, written by tools/smoking/pack.py", "prep": prep, "buildings": buildings}, indent=1) + "\n")
    print(f"{len(prep)} models, {len(used)} pictures -> {out}")


if __name__ == "__main__":
    main()
