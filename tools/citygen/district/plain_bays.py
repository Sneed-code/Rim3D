#!/usr/bin/env python3
"""Checks every facade piece of the city for large plain areas (sneed 2026-12-31: no bay is one plain sheet).

    python3 plain_bays.py [--all] [--models FOLDER]   needs bpy; about a minute. Exit code 1 names the pieces that fail; --all prints every one.

--models: the tower centre's bays instead, from FOLDER/NC_*_LOD0.glb (nc_set.py --out).

Looks at each piece from the front, two centimetres a cell: which material is foremost and how deep. The largest square without an edge
of any kind in it (another material, a step of over a centimetre) must stay under LARGEST; ribs of corrugated iron do not count as edges.
A bay also needs an opening: glass or louvres. BLIND says which pieces are walls on purpose, and what breaks them up."""
import os
import re
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit  # noqa: E402

BAYS = re.compile(r"DX_(Infill|Window[AB]|Door|Loggia|Louvre|Wall|Entry|Shutter|Shop|Sheet)|(ST|CC|PA|HG|FU|DC)_Face|NC_(Wall|Glass|Corp|Mega(Slab|Slots|Rib|Louvre|Glass|Slope$|Base))")
OPEN = ("LITWIN", "PANE", "LOUVRE", "PANELGLASS", "TOWERGLASS", "VN_ROOFGLASS", "NC_CLEAR", "OFFICE")
CELL, LARGEST, STEP = .02, 1.4, .01
SOFT = {"SHEET": .05, "SHUTTER": .05, "LITWIN": 9, "PANE": 9, "OFFICE": 9}    # ribs and glass: such steps are the stuff itself
BLIND = {
    "NC_GlassPlant": "a machine floor behind louvres", "NC_WallBase_Den": "a bar's closed front, its sign and lamp on it",
    "NC_WallBase_Pier": "a pillar between two shops", "NC_WallBase_Plant": "a machine room at the foot", "NC_WallLobby_Bar": "a bar's front",
    "DX_Entry3": "a house door", "DX_EntryOpen": "a doorway", "DX_ShopFront": "a shop, open", "DX_ShopOpen0": "a shop, open", "DX_ShopOpen1": "a shop, open",
    "DX_ShopOpen2": "a shop, open", "DX_ShopOpen3": "a shop, open", "DX_Shutter3": "a roller shutter over a shop: post, lock bars and a band of open slats",
    "DX_Wall3": "the bare wall; the rules put it on no front any more (CitySenseTests)", "DX_WallVent": "a vent",
    "CC_FaceShaft1": "lifts, stairs and pipes behind slats", "ST_FaceCore0": "open stairs behind slats", "ST_FaceCore1": "open stairs behind slats",
    "PA_FaceStone": "a strongroom of cut stone with the emblem on it", "PA_FaceCloth": "a banner hangs before the hall's windows",
    "FU_FaceDoor": "a works gate for lorries",
    "NC_WallCore_Pipes": "the shaft all pipes of the tower run up", "NC_WallCore_Fans": "the shaft with the tower's fans",
}
LARGE = {"DX_Wall3", "FU_FaceDoor", "DC_FaceRuin1", "PA_FaceCloth", "ST_FaceCore0", "ST_FaceCore1"}   # may show a larger square: see above; the ruin is broken concrete, behind the gate lies a dark hall


def front(ob):
    """Foremost depth and material of every cell, looking along +y."""
    me = ob.data
    me.calc_loop_triangles()
    co = np.array([v.co for v in me.vertices])
    x0, z0 = co[:, 0].min(), co[:, 2].min()
    w, h = int((co[:, 0].max() - x0) / CELL) + 1, int((co[:, 2].max() - z0) / CELL) + 1
    deep, mat = np.full((h, w), 1e9), np.full((h, w), -1)
    for t in me.loop_triangles:
        p = co[list(t.vertices)]
        u, v = (p[:, 0] - x0) / CELL - .5, (p[:, 2] - z0) / CELL - .5
        area = (u[1] - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (v[1] - v[0])
        a, b, c, d = max(0, int(np.ceil(u.min()))), min(w - 1, int(u.max())), max(0, int(np.ceil(v.min()))), min(h - 1, int(v.max()))
        if abs(area) < 1e-9 or a > b or c > d:
            continue
        gx, gz = np.meshgrid(np.arange(a, b + 1), np.arange(c, d + 1))
        s = ((gx - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (gz - v[0])) / area
        q = ((u[1] - u[0]) * (gz - v[0]) - (gx - u[0]) * (v[1] - v[0])) / area
        y = p[0, 1] + s * (p[1, 1] - p[0, 1]) + q * (p[2, 1] - p[0, 1])
        hit = (s > -1e-6) & (q > -1e-6) & (s + q < 1 + 1e-6) & (y < deep[c:d + 1, a:b + 1])
        deep[c:d + 1, a:b + 1][hit] = y[hit]
        mat[c:d + 1, a:b + 1][hit] = t.material_index
    return deep, mat, [m.name.split("@")[0].split(".")[0] for m in me.materials]


def largest(deep, mat, names):
    """Side in metres of the largest square without an edge, and its material."""
    soft = np.array([SOFT.get(n, STEP) for n in names] + [STEP])
    h, w = mat.shape
    right = (mat[:, 1:] == mat[:, :-1]) & (np.abs(deep[:, 1:] - deep[:, :-1]) < soft[mat[:, 1:]])
    up = (mat[1:] == mat[:-1]) & (np.abs(deep[1:] - deep[:-1]) < soft[mat[1:]])
    size, best = np.zeros(w, int), (0, "")
    for i in range(h):
        new = (mat[i] >= 0).astype(int)
        for k in range(1, w):
            if i and mat[i, k] >= 0 and right[i, k - 1] and up[i - 1, k] and right[i - 1, k - 1] and up[i - 1, k - 1]:
                new[k] = 1 + min(size[k], size[k - 1], new[k - 1])
                if new[k] > best[0] and names[mat[i, k]] not in OPEN:
                    best = (new[k], names[mat[i, k]])
        size = new
    return best[0] * CELL, best[1]


def judge(name, make):
    ob = (make() if callable(make) else make).build(name)
    side, stuff = largest(*front(ob))
    names = {m.name.split("@")[0].split(".")[0] for m in ob.data.materials}
    return side, stuff, bool(names & set(OPEN))


class Model:
    """A piece that is a file, not a script: one mesh of all its parts."""

    def __init__(self, path):
        self.path = path

    def build(self, _):
        import bpy
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=self.path)
        parts = [o for o in bpy.data.objects if o.type == "MESH"]
        for o in parts:
            o.select_set(True)
            o.data.transform(o.matrix_world)
            o.matrix_world.identity()
        bpy.context.view_layer.objects.active = parts[0]
        if len(parts) > 1:
            bpy.ops.object.join()
        return parts[0]


def pieces():
    if "--models" not in sys.argv:
        return kit.all_pieces()
    folder = sys.argv[sys.argv.index("--models") + 1]
    return {f[:-9]: Model(os.path.join(folder, f)) for f in os.listdir(folder) if f.endswith("_LOD0.glb")}


def main():
    bad = []
    for name, make in sorted(pieces().items()):
        if BAYS.match(name):
            side, stuff, opened = judge(name, make)
            wrong = (side > LARGEST and name not in LARGE) or (not opened and name not in BLIND)
            if wrong or "--all" in sys.argv:
                print("%s %-16s largest plain square %.2f m of %s%s" % ("BAD" if wrong else "ok ", name, side, stuff or "nothing", "" if opened else ", no opening"))
            bad += [name] if wrong else []
    print("plain bays: %d" % len(bad))
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
