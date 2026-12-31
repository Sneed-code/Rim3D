"""Swimming pools: writes the pieces' source files (docs/design/pools.md "Models").

    python3 -I tools/pools/export_pools.py <textures> <Rim3D_Codex folder> [Piece ...]

As tools/oil/export_oil.py: <out>/<Piece>/<Piece>.glb, materials only names, their maps once in <out>/PL_Textures, and the
entries in assets/codex_art.json.
"""
import json
import os
import shutil
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import pieces  # noqa: E402

rflib = pieces.rflib


def main():
    tex, out = sys.argv[1:3]
    names = sys.argv[3:] or sorted(pieces.PIECES)
    rflib.TEX = None
    used = set()
    for name in names:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        obs = pieces.PIECES[name][0]().build()
        d = os.path.join(out, name)
        os.makedirs(d, exist_ok=True)
        bpy.ops.export_scene.gltf(filepath=f"{d}/{name}.glb", export_format="GLB", export_yup=True, export_image_format="NONE", export_tangents=False)
        used |= {m.name for o in obs.values() for m in o.data.materials}
        print("PIECE", name, sum(len(f.vertices) - 2 for o in obs.values() for f in o.data.polygons), sorted(obs), flush=True)
    d = os.path.join(out, "PL_Textures")
    os.makedirs(d, exist_ok=True)
    for m in sorted(used):
        for kind in ("BaseColor", "Normal", "ORM"):
            src = os.path.join(tex, f"T_{m}_{kind}.png")
            if os.path.exists(src):
                shutil.copyfile(src, os.path.join(d, os.path.basename(src)))
            else:
                print("MISSING MAP", src, flush=True)
    path = os.path.join(ROOT, "assets/codex_art.json")
    with open(path) as f:
        art = json.load(f)
    art["buildings"] = [b for b in art["buildings"] if b.get("art", {}).get("name", "") not in names]
    for n in names:
        art["prep"][n] = {"kind": "building", "keepOrigin": True, "sharedSlots": "PL_Textures"}
        art["buildings"].append({"def": "PoolBasin", "credit": "Claude (our own model; scanned surfaces from Poly Haven and ambientCG, CC0)", "art": {
            "name": n, "fbx": f"assets/raw/codex/{n}/{n}_Game.fbx", "combine": True, "slotTextureDir": "assets/raw/codex/PL_Textures",
            "sharedMaterialDir": "/Game/Rim3D/Generated/Pools/Materials", "normalOpenGL": True, "nanite": True}})
    with open(path, "w") as f:
        f.write(json.dumps(art, indent=1))


main()
