"""Turns every kit piece into a game model: four detail levels as GLB, a measured solid shape, a line in the catalogue.

    python3 export_kit.py --out DIR [--catalogue data/city/district_pieces.json] [--materials data/city/district_materials.json]
                          [--only DX_Name,DX_Name] [--part 0/4]

The models hold material slot names only; data/city/district_materials.json says which scans, sizes, tints and wear each slot has,
so the game builds its materials from the same numbers as the preview. Nothing here comes from licensed scans: shapes are made
by the code in this folder. With --part each part writes its own catalogue (NAME.0.json ...); --join puts them together.
"""
import argparse
import glob
import inspect
import json
import math
import os
import sys

import bpy
import bmesh  # only there once bpy is loaded

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import detail  # noqa: E402
import kit  # noqa: E402
import materials  # noqa: E402
import street_set  # noqa: E402

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
import check_doubles  # noqa: E402

LEVELS = (1.0, .45, .18, .06)          # share of the triangles
CAPS = (None, 20000, 5000, 800)         # and never more triangles than this; six times that for what is over 60 m
SCREEN = (1.0, .45, .18, .06)          # used from this share of the screen's height, as in the plant library
SOFT = {"LEAF", "CANOPY", "TOWERLEAF", "CLOTH", "TARP", "AWNING", "STEAM", "MISTBANK", "FLAME", "CABLE", "ROPE", "TASSEL", "GLOW", "BULBGLASS", "TUBEGLASS", "TRAILWHITE",
        "TRAILRED", "TRAILBLUE", "GOODS", "FISH", "ICE"}
SEE_THROUGH = {"LEAF", "CANOPY", "STEAM", "MISTBANK", "FLAME", "NOISEGLASS", "RD_PRINTS", "RD_PRINTF", "RD_PRINTF2"}
WALK_UNDER = 2.6                        # metres; what hangs higher never gets in anybody's way
MAX_HULLS, MAX_CORNERS = 12, 24
DIRECTIONS = [(x, y, z) for x in (-1, 0, 1) for y in (-1, 0, 1) for z in (-1, 0, 1) if (x, y, z) != (0, 0, 0)]


APART = {"VN_RW_CarOpen", "VN_RW_CarEndOpen"}   # seen from half a metre: no face may lie in another


def loose_parts(me, skip):
    """Vertex sets of the connected parts of a mesh, by position, without soft materials."""
    parent = {}

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    key = [tuple(round(c, 3) for c in v.co) for v in me.vertices]
    names = [m.name.split("@")[0] for m in me.materials]
    for p in me.polygons:
        if names[p.material_index] in skip:
            continue
        ks = [key[v] for v in p.vertices]
        for k in ks:
            parent.setdefault(k, k)
        r = find(ks[0])
        for k in ks[1:]:
            parent[find(k)] = r
    out = {}
    for k in parent:
        out.setdefault(find(k), []).append(k)
    return list(out.values())


def box(points):
    return [min(p[i] for p in points) for i in range(3)] + [max(p[i] for p in points) for i in range(3)]


def size(b):
    return max(b[3] - b[0], .02) * max(b[4] - b[1], .02) * max(b[5] - b[2], .02)


def corners(points):
    """At most 24 of the points, the farthest ones all round."""
    picked = []
    for d in DIRECTIONS:
        best = max(points, key=lambda p: p[0] * d[0] + p[1] * d[1] + p[2] * d[2])
        if best not in picked:
            picked.append(best)
    return picked[:MAX_CORNERS]


def solids(me):
    """The piece as a handful of convex shapes. Close parts join first; joining must not fill much air."""
    parts = [(box(p), corners(p)) for p in loose_parts(me, SOFT)]
    parts = [p for p in parts if p[0][2] < WALK_UNDER and max(p[0][3] - p[0][0], p[0][4] - p[0][1], p[0][5] - p[0][2]) > .12]
    if not parts:
        return []
    parts = sorted(parts, key=lambda p: -size(p[0]))[:160]
    while len(parts) > 1:
        best = None
        for i in range(len(parts)):
            for j in range(i):
                a, b = parts[i][0], parts[j][0]
                u = [min(a[k], b[k]) for k in range(3)] + [max(a[k], b[k]) for k in range(3, 6)]
                air = size(u) - size(a) - size(b)
                if best is None or air < best[0]:
                    best = (air, i, j, u)
        whole = size(box([c for p in parts for c in p[1]]))
        if len(parts) <= MAX_HULLS and best[0] > .01 * whole:
            break
        _, i, j, u = best
        joined = (u, corners(parts[i][1] + parts[j][1]))
        parts = [p for k, p in enumerate(parts) if k not in (i, j)] + [joined]
    return [[round(c, 2) for p in pts for c in p] for _, pts in parts]


def level(ob, k):
    """Detail level k: a copy with about its share of the triangles; hard parts keep their outline, small parts go first."""
    share = LEVELS[k]
    want = share * len(ob.data.loop_triangles)
    if CAPS[k]:
        want = min(want, CAPS[k] * (6 if max(ob.dimensions) > 60 else 1))
    me = ob.data.copy()
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=.0005)
    if share < 1:
        whole = max(ob.dimensions) or 1
        tiny = whole * {.45: .006, .18: .016, .06: .035}[share]
        seen, drop = set(), []
        for v in bm.verts:  # parts too small to be seen at this level
            if v in seen:
                continue
            stack, part = [v], []
            seen.add(v)
            while stack:
                q = stack.pop()
                part.append(q)
                for e in q.link_edges:
                    o = e.other_vert(q)
                    if o not in seen:
                        seen.add(o)
                        stack.append(o)
            if max(max(q.co[i] for q in part) - min(q.co[i] for q in part) for i in range(3)) < tiny:
                drop += part
        if len(drop) < .9 * len(bm.verts):
            bmesh.ops.delete(bm, geom=drop, context="VERTS")
    left = len(bm.faces)
    bm.to_mesh(me)
    bm.free()
    out = bpy.data.objects.new(ob.name, me)
    bpy.context.scene.collection.objects.link(out)
    if left > want * 1.05 and left > 60:
        mod = out.modifiers.new("d", "DECIMATE")
        mod.ratio = max(.002, want / left)
        dg = bpy.context.evaluated_depsgraph_get()
        small = bpy.data.meshes.new_from_object(out.evaluated_get(dg))
        out.modifiers.clear()
        out.data = small
    return out


def export(ob, path):
    bpy.context.view_layer.update()
    for o in bpy.context.view_layer.objects:
        o.select_set(o is ob)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_materials="EXPORT", export_image_format="NONE", export_apply=False,
                              export_vertex_color="ACTIVE", export_all_vertex_colors=True)
    # The game finds materials by slot name, so a file without them would come in blank.
    with open(path, "rb") as f:
        head = f.read(20)
        doc = json.loads(f.read(int.from_bytes(head[12:16], "little")))
    names = [m.get("name") for m in doc.get("materials", [])]
    want = {m.name for m in ob.data.materials}
    for mesh in doc["meshes"]:
        for prim in mesh["primitives"]:
            if prim.get("material") is None or names[prim["material"]] not in want:
                raise RuntimeError("%s: a part without its material's name" % path)


def material_table():
    """Every call that makes a material in materials.py, by slot name, as plain numbers."""
    table = {}
    kinds = ["scan_mat", "stained_concrete", "glow", "simple", "cloth", "ground", "plaster", "lit_window", "leaf", "tower_glass", "tower_shell", "fish", "steam",
             "armour", "light_panel", "mist_bank", "flame", "lamp_glass", "dial_glass", "picture_mat", "clear_glass", "hall_window", "advert", "road", "office_window", "lacquer"]
    for kind in kinds:
        real = getattr(materials, kind)

        def spy(*args, _kind=kind, _real=real, **kw):
            b = inspect.signature(_real).bind(*args, **kw)
            b.apply_defaults()
            d = dict(b.arguments)
            if d.pop("cut", False):
                d["alpha"] = True
            table[d.pop("name")] = {"kind": _kind, **d}
            return _real(*args, **kw)
        setattr(materials, kind, spy)
    materials.build_all(1.0, .6)
    # The few made node by node, in the same words.
    table["LANTERN"] = {"kind": "glow", "colour": [1, .3, .07], "palette": materials.LANTERNS, "paper": 1, "strength": 1.35}
    table["SIGNGLOW"] = {"kind": "glow", "colour": [1, .5, .2], "palette": materials.SIGNS, "strength": .95}
    table["GOODS"] = {"kind": "simple", "colour": [.45, .45, .45], "rough": .55, "metal": 0.0}  # the colour is in the model
    table["VN_FAN"] = {"kind": "simple", "colour": [.45, .45, .45], "rough": .72, "metal": 0.0}  # the same: skin and cotton per corner
    table["ICE"] = {"kind": "simple", "colour": [.6, .66, .7], "rough": .14, "metal": 0.0}
    table["finishes"] = [list(f) if isinstance(f, tuple) else f for f in materials.FINISHES]
    return table


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--catalogue")
    ap.add_argument("--materials")
    ap.add_argument("--only")
    ap.add_argument("--part", default="0/1")
    ap.add_argument("--join", action="store_true")
    ap.add_argument("--keep", action="store_true", help="with --join: pieces not exported this time keep their row (after --only)")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    if a.join:
        rows = json.load(open(a.catalogue))["pieces"] if a.keep else {}
        for f in glob.glob(os.path.join(a.out, "catalogue.*.json")):
            rows.update(json.load(open(f)))
        rows = {k: v for k, v in rows.items() if k in kit.all_pieces() or (k.startswith("RD_") and not street_set.FOLDER)}  # what the kit no longer makes is gone here too
        head = {"about": "Made by tools/citygen/district/export_kit.py; do not edit.", "screen": SCREEN}
        with open(a.catalogue, "w") as f:
            f.write(json.dumps(head)[:-1] + ', "pieces": {\n' + ",\n".join("%s: %s" % (json.dumps(k), json.dumps(rows[k], separators=(",", ":"))) for k in sorted(rows)) + "\n}}\n")
        print("pieces", len(rows))
        return
    if a.materials:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        json.dump(material_table(), open(a.materials, "w"), indent=1, sort_keys=True)
        return
    bpy.ops.wm.read_factory_settings(use_empty=True)
    pieces = kit.all_pieces()
    part, parts = (int(v) for v in a.part.split("/"))
    names = sorted(pieces) if not a.only else a.only.split(",")
    rows = {}
    for name in names[part::parts]:
        made = pieces[name]
        shape = made() if callable(made) else made
        ob = shape.build(name)
        if name in APART:
            bm = bmesh.new()
            bm.from_mesh(ob.data)
            check_doubles.apart(bm)
            bm.to_mesh(ob.data)
            bm.free()
        bpy.context.scene.collection.objects.link(ob)
        bpy.context.view_layer.update()
        ob.data.calc_loop_triangles()
        tris = []
        for i in range(len(LEVELS)):
            if name in kit.LEVELLED and i:  # these know how to leave things out themselves
                detail.LOD = i
                low = pieces[name]().build(name)
                detail.LOD = 0
                bpy.context.scene.collection.objects.link(low)
            else:
                low = level(ob, i)
            low.data.calc_loop_triangles()
            tris.append(len(low.data.loop_triangles))
            export(low, os.path.join(a.out, "%s_LOD%d.glb" % (name, i)))
            bpy.data.objects.remove(low)
        mats = [m.name for m in ob.data.materials]
        b = box([tuple(v.co) for v in ob.data.vertices])
        rows[name] = {"box": [round(c, 2) for c in b], "tris": tris, "slots": mats, "nanite": not any(m.split("@")[0] in SEE_THROUGH for m in mats) and tris[0] > 300,
                      "solid": shape.hulls if hasattr(shape, "hulls") else solids(ob.data)}
        bpy.data.objects.remove(ob)
        for m in list(bpy.data.meshes):
            bpy.data.meshes.remove(m)
        print("PIECE", name, tris, len(rows[name]["solid"]), flush=True)
    json.dump(rows, open(os.path.join(a.out, "catalogue.%d.json" % part), "w"))


if __name__ == "__main__":
    main()
