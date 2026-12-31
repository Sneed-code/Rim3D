"""Measures the panes of every facade piece for data/city/districts.json "sense": what must stay clear of things on the wall.

    RIM3D_BORROWED=.../CityDistrict/borrowed python3 openings.py > sense.json      (needs bpy; about 90 s)

Prints {"glass": {piece: [[x0, z0, x1, z1, y], ...]}, "boxes": {borrowed piece: its box}} in metres, in the piece's own axes, and on the
error stream which pieces differ from what the data has now. Run it after a facade piece was changed or added, and put the lines in.
"""
import json
import os
import re
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit  # noqa: E402

GLASS = ("LITWIN", "LITPANE", "PANE", "AV_GLASS", "PANELGLASS", "SR_Glass", "TOWERGLASS", "OFFICE")
FACES = re.compile(r"DX_(Win|DoorWall|Loggia|Infill)|ST_Face|CC_(Face|ArcadeLobby)|PA_(Face|UnderGlass|UnderHall)|HG_Face|FU_Face")
JOIN = .13    # panes closer than this are one window with a bar in it
LEAST = .2    # smaller than this is no window
WHOLE = ("DX_Infill0", "DX_Infill1", "DX_Infill3", "DX_Infill4")   # sheet, boards and glass from edge to edge: nothing hangs on these


def panes(ob):
    me = ob.data
    clear = {i for i, m in enumerate(me.materials) if m and m.name.split(".")[0].startswith(GLASS)}
    out = []
    for p in me.polygons:
        if p.material_index in clear:
            v = [me.vertices[i].co for i in p.vertices]
            out.append([min(q.x for q in v), min(q.z for q in v), max(q.x for q in v), max(q.z for q in v), min(q.y for q in v)])
    joined = True
    while joined:
        joined, new = False, []
        for r in out:
            for q in new:
                if r[0] < q[2] + JOIN and r[2] > q[0] - JOIN and r[1] < q[3] + JOIN and r[3] > q[1] - JOIN:
                    q[:] = [min(q[0], r[0]), min(q[1], r[1]), max(q[2], r[2]), max(q[3], r[3]), min(q[4], r[4])]
                    joined = True
                    break
            else:
                new.append(list(r))
        out = new
    return sorted([round(v, 2) for v in r] for r in out if r[2] - r[0] > LEAST and r[3] - r[1] > LEAST)


def main():
    glass = {}
    for name, make in sorted(kit.all_pieces().items()):
        if FACES.match(name):
            found = [[-1.5, 0.0, 1.5, 2.8, 0.0]] if name in WHOLE else panes(make().build(name))
            if found:
                glass[name] = found
    folder = os.environ.get("RIM3D_BORROWED", "")
    boxes = {}
    if folder:
        boxes = {k: v["box"] for k, v in json.load(open(os.path.join(folder, "borrowed.json")))["pieces"].items()}
        for name in sorted(k for k in boxes if k.startswith("SR_Window")):
            before = set(bpy.data.objects)
            bpy.ops.import_scene.gltf(filepath=os.path.join(folder, name + "_LOD0.glb"))
            glass[name] = panes(next(o for o in bpy.data.objects if o not in before and o.type == "MESH"))
    have = json.load(open(os.path.join(HERE, "../../../data/city/districts.json")))["sense"]
    for name in sorted(set(glass) | set(have["glass"])):
        if sorted(have["glass"].get(name, [])) != glass.get(name, []):
            print("differs:", name, file=sys.stderr)
    json.dump({"glass": glass, "boxes": boxes}, sys.stdout, indent=1)


if __name__ == "__main__":
    main()
