"""Boats and fishing gear: writes the game's source files (docs/design/boats.md "Models").

    python3 -I tools/boats/export_boats.py <textures> <Rim3D_Codex folder> [Piece ...]

As tools/oil/export_oil.py: <out>/<Piece>/<Piece>.glb (moving parts named <Piece>_<Part>, their origin on the joint; panes
<Piece>_Glass), materials only names, their maps once in <out>/BO_Textures, and <out>/BO_facts.json for tools/boats/wire.py.
"""
import json
import os
import shutil
import sys

import bpy
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import boatkit  # noqa: E402
import gear  # noqa: E402,F401
import hulls  # noqa: E402,F401
import export as robotics  # noqa: E402  (tools/robotics, put on the path by the kit)

rflib = boatkit.rflib


def textures(tex, out, used):
    d = os.path.join(out, "BO_Textures")
    os.makedirs(d, exist_ok=True)
    for f in sorted(os.listdir(tex)):
        if f.startswith("T_") and f.endswith(".png") and f[2:].rsplit("_", 1)[0] in used:
            if f.startswith(("T_RF_Concrete", "T_BO_WoodHull_N", "T_BO_WoodHull_O", "T_BO_SteelHull_N", "T_BO_SteelHull_O")):
                Image.open(os.path.join(tex, f)).resize((2048, 2048), Image.BOX).save(os.path.join(d, f))  # only the hulls' colour needs 4096
            else:
                shutil.copyfile(os.path.join(tex, f), os.path.join(d, f))
    for name, (c, _) in rflib.GLOW.items():
        if name in used:
            for m in ("BaseColor", "Emissive"):
                robotics.png(f"{d}/T_{name}_{m}.png", [robotics.srgb(v) for v in c])
            robotics.png(f"{d}/T_{name}_ORM.png", (255, 128, 0))
    for name, (c, r) in {**rflib.FLAT, "RF_Glass": ((.8, .9, .88), .05)}.items():
        if name in used:
            robotics.png(f"{d}/T_{name}_BaseColor.png", [robotics.srgb(v) for v in c])
            robotics.png(f"{d}/T_{name}_ORM.png", (255, round(r * 255), 0))
    have = {f[2:].rsplit("_", 1)[0] for f in os.listdir(d)}
    print("MISSING MAPS", sorted(used - have), flush=True)


def main():
    tex, out = sys.argv[1:3]
    rflib.TEX = None
    path = os.path.join(out, "BO_facts.json")
    facts = {}
    if os.path.exists(path):
        with open(path) as f:
            facts = json.load(f)
    for name in sys.argv[3:] or list(boatkit.PIECES):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        p = boatkit.PIECES[name][0]()
        obs = p.build()
        tris = {q: sum(len(f.vertices) - 2 for f in o.data.polygons) for q, o in obs.items()}
        if name.startswith("Boat_"):                # a machine's parts go by their own names (assets/aircraft.json), a building's keep its name
            for q, o in obs.items():
                o.name = q or name
        d = os.path.join(out, name)
        os.makedirs(d, exist_ok=True)
        bpy.ops.export_scene.gltf(filepath=f"{d}/{name}.glb", export_format="GLB", export_yup=True, export_image_format="NONE", export_tangents=False)
        box = [[round(f(o.matrix_world.translation[i] + v.co[i] for o in obs.values() for v in o.data.vertices), 3) for i in range(3)] for f in (min, max)]
        facts[name] = {"tris": tris, "parts": [q for q in obs if q], "box": box,
                       "pivots": {q: [round(v, 4) for v in p.objs[q].pivot] for q in obs if q and q != "Glass"},
                       "materials": sorted({m.name for o in obs.values() for m in o.data.materials}),
                       "hulls": [[[round(c, 3) for c in q] for q in h] for h in p.solids]}
        print("PIECE", name, tris, box, flush=True)
    with open(path, "w") as f:
        json.dump(facts, f, indent=1)
    textures(tex, out, {m for q in facts.values() for m in q["materials"]})


if __name__ == "__main__":
    main()
