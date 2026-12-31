"""Goods wagons: writes the game's source files (docs/design/convoys.md "Models"), as tools/boats/export_boats.py does.

    python3 -I tools/wagon/export_wagon.py <textures> <Rim3D_Codex folder> [Piece ...]

<out>/<Piece>/<Piece>.glb (the wagon's wheels are parts, <Piece>_<Part>, their origin on the hub), materials only names, their
maps once in <out>/WG_Textures, and <out>/WG_facts.json for tools/wagon/wire.py.
"""
import json
import os
import shutil
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import wagon  # noqa: E402,F401
import boatkit  # noqa: E402  (tools/boats, put on the path by wagon)
import export as robotics  # noqa: E402

rflib = boatkit.rflib


def main():
    tex, out = sys.argv[1:3]
    rflib.TEX = None
    facts = {}
    for name in sys.argv[3:] or list(boatkit.PIECES):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        p = boatkit.PIECES[name][0]()
        obs = p.build()
        d = os.path.join(out, name)
        os.makedirs(d, exist_ok=True)
        bpy.ops.export_scene.gltf(filepath=f"{d}/{name}.glb", export_format="GLB", export_yup=True, export_image_format="NONE", export_tangents=False)
        box = [[round(f(o.matrix_world.translation[i] + v.co[i] for o in obs.values() for v in o.data.vertices), 3) for i in range(3)] for f in (min, max)]
        facts[name] = {"tris": {q: sum(len(f.vertices) - 2 for f in o.data.polygons) for q, o in obs.items()}, "parts": [q for q in obs if q], "box": box,
                       "pivots": {q: [round(v, 4) for v in p.objs[q].pivot] for q in obs if q and q != "Glass"},
                       "materials": sorted({m.name for o in obs.values() for m in o.data.materials})}
        print("PIECE", name, facts[name]["tris"], box, flush=True)
    if not sys.argv[3:]:
        with open(os.path.join(out, "WG_facts.json"), "w") as f:
            json.dump(facts, f, indent=1)
    used = {m for q in facts.values() for m in q["materials"]}
    d = os.path.join(out, "WG_Textures")
    os.makedirs(d, exist_ok=True)
    for f in sorted(os.listdir(tex)):
        if f.startswith("T_") and f.endswith(".png") and f[2:].rsplit("_", 1)[0] in used:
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
    print("MISSING MAPS", sorted(used - {f[2:].rsplit("_", 1)[0] for f in os.listdir(d)}), flush=True)


if __name__ == "__main__":
    main()
