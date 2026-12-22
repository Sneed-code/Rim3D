"""Measures the scanned cliff meshes for the natural cliff rules (docs/design/natural-cliffs.md) and writes their part of
data/defs/Rules/CliffScans.json: size, how far the front face reaches out (a grid over width and height), and the ledges
plants can root on.

  blender -b --python tools/cliffkit/measure_scans.py -- MEGASCANS_DIR OUT.json [MESH_DIR]

The scans come with a skirt of flat ground round the foot; it is cut off, or it would hang in the air as a thin shelf
wherever the scan stands on another one. MESH_DIR gets the cut meshes, one <scan>.blend each.

The mesh frame is the kit's: +X along the wall, front towards -Y, +Z up; x centred, z from the lowest point, y = 0 at the
face's mean plane.
"""
import glob
import json
import math
import os
import re
import sys

import bmesh
import bpy
import mathutils
import mathutils.kdtree
import mathutils.noise
import numpy as np
from mathutils.bvhtree import BVHTree

NX, NZ = 12, 8
# id: (name in the game, yaw to turn the best side to the front in degrees, part of the bottom left out)
SCANS = {
    "rivav": "Cliff_GraniteFace", "venrdcgga": "Cliff_CoastCrag", "xibsff1": "Cliff_MossSlab", "vktffapaw": "Cliff_WallLong",
    "vkyjaataw": "Cliff_WallShort", "vivvecldw": "Cliff_Outcrop", "xfpkee1": "Cliff_LedgeMossy",
    "ubhubhyda": "Cliff_BedsWide", "ubjuddqda": "Cliff_BedsTall", "uchoab3fa": "Cliff_BedsLong", "uchwaffda": "Cliff_BedsShort",
    "vd4iecjva": "Cliff_Blocks", "ulejebpfa": "Cliff_BlockTall", "yicqdew": "Cliff_BasaltLedge",
    "tbpwp": "Talus_BoulderBig", "tbiv1": "Talus_BoulderSharp", "tblxE": "Talus_BoulderLichen", "ukopeijs": "Talus_BoulderDark",
    "wfstcdnaw": "Talus_BoulderMossy", "wfstchwaw": "Talus_BoulderRound", "plFhY": "Talus_Stack",
}
# Which rock each belongs to (one rock per map) and how it is used.
ROCKS = {
    "granite": ["Cliff_GraniteFace", "Cliff_CoastCrag", "Cliff_MossSlab", "Cliff_WallLong", "Cliff_WallShort"],
    "limestone": ["Cliff_GraniteFace", "Cliff_BedsTall", "Cliff_CoastCrag", "Cliff_WallLong", "Cliff_WallShort", "Cliff_BedsShort",
                  "Cliff_BlockTall", "Cliff_Blocks"],
    "sandstone": ["Cliff_BedsWide", "Cliff_BedsTall", "Cliff_BedsLong", "Cliff_BedsShort", "Cliff_Blocks", "Cliff_BlockTall"],
    "basalt": ["Cliff_BasaltLedge", "Cliff_CoastCrag", "Cliff_BedsWide", "Cliff_BedsShort", "Cliff_WallLong", "Cliff_BedsTall"],
}


def mean_colour(path):
    """The rock's mean colour (linear), so every scan can be pulled to its map's one rock."""
    im = bpy.data.images.load(glob.glob(os.path.join(os.path.dirname(path), "*_BaseColor.jpg"))[0])
    im.scale(256, 256)
    px = np.empty(256 * 256 * 4, "f")
    im.pixels.foreach_get(px)
    c = px.reshape(-1, 4)[:, :3]
    c = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    return [round(float(v), 3) for v in c[c.sum(1) > 0.02].mean(0)]


def close_holes(bm):
    """Fills the small gaps inside a scan; only its open back and foot, the longest rim, stays open."""
    edge = {e for e in bm.edges if e.is_boundary}
    rims = []
    while edge:
        rim, todo = [], [edge.pop()]
        while todo:
            e = todo.pop()
            rim.append(e)
            for v in e.verts:
                for o in v.link_edges:
                    if o in edge:
                        edge.discard(o)
                        todo.append(o)
        rims.append(rim)
    rims.sort(key=lambda r: -sum(e.calc_length() for e in r))
    for rim in rims[1:]:
        filled = bmesh.ops.holes_fill(bm, edges=rim, sides=0)["faces"]
        bmesh.ops.triangulate(bm, faces=filled)


def thicken_rim(bm, deep=2.6, steps=3):
    """Carries a wall scan's open rim on into the rock behind it, so an edge that overhangs is a thick bed with an underside
    and not a sheet. The new rock wears the scan's own picture, folded over at the rim. It never goes further back than the
    scan does."""
    uv = bm.loops.layers.uv.active
    bm.verts.ensure_lookup_table()
    at = {}
    for v in bm.verts:
        if v.link_loops:
            at[v] = v.link_loops[0][uv].uv.copy()
    inside = mathutils.kdtree.KDTree(len(at))
    whole = list(at)
    for i, v in enumerate(whole):
        inside.insert(v.co, i)
    inside.balance()
    back = max(v.co.y for v in whole)
    middle = sum((v.co for v in whole), mathutils.Vector()) / len(whole)
    rim = [e for e in bm.edges if e.is_boundary]
    # Metres of rock per unit of the picture, by the rim's own faces.
    row = {v: v for e in rim for v in e.verts}
    first = dict(row)
    edges = [(e.verts[0], e.verts[1], e.link_faces[0]) for e in rim]
    way = {}
    for v in row:  # along the surface, away from the rim
        way[v] = sum((f.calc_center_median() - v.co for f in v.link_faces), mathutils.Vector()).normalized()
    noise = mathutils.noise.noise
    for k in range(1, steps + 1):
        into = deep * k / steps
        new = {}
        for v in row:
            wobble = 0.22 * into * noise(v.co * 0.9 + mathutils.Vector((0, 7.0 * k, 0)))
            rise = 0.10 * into * (1 if middle.z > v.co.z else -1)
            w = bm.verts.new((v.co.x + wobble * 0.5, min(back, v.co.y + into), v.co.z + rise + wobble))
            # The picture at the same distance on the scan's side of the rim.
            spot = whole[inside.find(v.co + way[v] * into)[1]]
            at[w] = at[spot] if (at[spot] - at[v]).length < 0.35 else at[v]
            new[v] = w
        for a, b, f in edges:
            if a not in new or b not in new:
                continue
            pa, pb, na, nb = first[a], first[b], new[a], new[b]
            loop = [pb, pa, na, nb]
            # Wound like the face it carries on from.
            for q in f.loops:
                if q.vert == a and q.link_loop_next.vert == b:
                    loop = [pb, pa, na, nb]
                    break
                if q.vert == b and q.link_loop_next.vert == a:
                    loop = [pa, pb, nb, na]
                    break
            g = bm.faces.new(loop)
            g.smooth = True
            for q in g.loops:
                q[uv].uv = at[q.vert]
        first = new


def cut_skirt(me, wall=False):
    """Drops the flat ground in front of and beside the rock: low, facing up, and forward of the face over it."""
    co = np.empty(len(me.vertices) * 3, "f")
    me.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    lo, hi = co.min(0), co.max(0)
    size = hi - lo
    tree = BVHTree.FromPolygons([mathutils.Vector(c) for c in co], [tuple(p.vertices) for p in me.polygons])
    columns = 48
    face = np.full(columns, hi[1])
    for i in range(columns):
        x = lo[0] + size[0] * (i + 0.5) / columns
        for up in (0.16, 0.2, 0.25, 0.3):
            hit = tree.ray_cast(mathutils.Vector((x, lo[1] - 1, lo[2] + up * size[2])), mathutils.Vector((0, 1, 0)))
            if hit[0] is not None:
                face[i] = min(face[i], hit[0].y)
    drop = []
    for p in me.polygons:
        if p.normal.z < 0.55 or p.center.z > lo[2] + 0.15 * size[2]:
            continue
        i = min(columns - 1, int((p.center.x - lo[0]) / size[0] * columns))
        if p.center.y < face[i] - 0.05:
            drop.append(p.index)
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.faces[i] for i in drop], context="FACES")
    # Crumbs that lost their ground.
    seen, crumbs = set(), []
    for f in bm.faces:
        if f in seen:
            continue
        island, todo = [], [f]
        seen.add(f)
        while todo:
            g = todo.pop()
            island.append(g)
            for e in g.edges:
                for o in e.link_faces:
                    if o not in seen:
                        seen.add(o)
                        todo.append(o)
        if len(island) < 0.01 * len(me.polygons):
            crumbs += island
    bmesh.ops.delete(bm, geom=crumbs, context="FACES")
    close_holes(bm)
    if wall:
        thicken_rim(bm)
    bm.to_mesh(me)
    bm.free()
    return len(drop) + len(crumbs)


def measure(scan, path, meshes):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    ob = max((o for o in bpy.data.objects if o.type == "MESH"), key=lambda o: len(o.data.polygons))
    ob.data.transform(ob.matrix_world)
    faces = len(ob.data.polygons)
    cut = cut_skirt(ob.data)
    print(scan, "cut", cut, "of", faces, "faces")
    if meshes:
        me = ob.data
        me.name = scan
        me.materials.clear()
        os.makedirs(meshes, exist_ok=True)
        bpy.data.libraries.write(os.path.join(meshes, scan + ".blend"), {me}, fake_user=True)
    co = np.empty(len(ob.data.vertices) * 3, "f")
    ob.data.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    lo, hi = co.min(0), co.max(0)
    shift = np.array([(lo[0] + hi[0]) / 2, 0, lo[2]])
    tree = BVHTree.FromPolygons([mathutils.Vector(c) for c in co], [tuple(p.vertices) for p in ob.data.polygons])
    size = hi - lo
    front = np.full((NZ, NX), np.nan)
    sub = 6
    for zi in range(NZ):
        for xi in range(NX):
            hits = []
            for a in range(sub):
                for b in range(sub):
                    x = lo[0] + size[0] * (xi + (a + 0.5) / sub) / NX
                    z = lo[2] + size[2] * (zi + (b + 0.5) / sub) / NZ
                    hit = tree.ray_cast(mathutils.Vector((x, lo[1] - 1, z)), mathutils.Vector((0, 1, 0)))
                    if hit[0] is not None:
                        hits.append(hit[0].y)
            if hits:
                front[zi, xi] = min(hits)
    # The face's mean plane: the middle of the wall, not its thin rims.
    mid = front[1:-1, 2:-2]
    shift[1] = float(np.nanmedian(mid))
    # Ledges: upward faces with air over them, picked apart from each other.
    ledges = []
    step = 0.35
    n = [max(3, int(size[k] / step)) for k in (0, 1)]
    for i in range(n[0]):
        for j in range(n[1]):
            x = lo[0] + size[0] * (i + 0.5) / n[0]
            y = lo[1] + size[1] * (j + 0.5) / n[1]
            z = hi[2] + 1
            for _ in range(4):
                hit = tree.ray_cast(mathutils.Vector((x, y, z)), mathutils.Vector((0, 0, -1)))
                if hit[0] is None:
                    break
                p, nrm = hit[0], hit[1]
                if nrm.z > 0.78 and lo[2] + 0.12 * size[2] < p.z and y < shift[1] + 1.5:
                    ledges.append((nrm.z, p.x, p.y, p.z))
                z = p.z - 0.4
    ledges.sort(reverse=True)
    keep = []
    apart = max(0.6, size[0] / 14)
    for _, x, y, z in ledges:
        if all(math.dist((x, y, z), k) > apart for k in keep):
            keep.append((x, y, z))
        if len(keep) == 18:
            break
    r = lambda v: round(float(v), 2)
    # 99 where the scan has nothing.
    return {"scan": scan, "meanColor": mean_colour(path), "sizeM": [r(s) for s in size], "backM": r(hi[1] - shift[1]), "originM": [r(s) for s in shift],
            "front": [99 if np.isnan(v) else r(v - shift[1]) for v in front.ravel()],
            "ledges": [r(v) for x, y, z in keep for v in (x - shift[0], y - shift[1], z - shift[2])]}


def main():
    root, out, *meshes = sys.argv[sys.argv.index("--") + 1:]
    result = {}
    for scan, name in SCANS.items():
        found = glob.glob(os.path.join(root, "*", "*", f"*_{scan}_*.fbx"))
        if not found:
            sys.exit(f"no FBX for {scan} under {root}")
        # Low mossy outcrops lie about like boulders; stood in a wall they would be shelves.
        low = {"talus": True} if name in ("Cliff_Outcrop", "Cliff_LedgeMossy") else {}
        result[name] = low | measure(scan, found[0], meshes[0] if meshes else None)
        print(name, result[name]["sizeM"], "back", result[name]["backM"], "ledges", len(result[name]["ledges"]), "front",
              min(result[name]["front"]))
    # The numbers set by hand stay; only the measured part is replaced.
    defs = json.load(open(out)) if os.path.exists(out) else [{"defName": "CliffScans"}]
    defs[0]["frontGrid"] = [NX, NZ]
    defs[0]["rocks"] = ROCKS
    defs[0]["scans"] = result
    with open(out, "w") as f:
        text = json.dumps(defs, indent=1)
        # Number lists on one line.
        text = re.sub(r"\[\s+([-\d.,\s]+?)\s+\]", lambda m: "[" + re.sub(r"\s+", " ", m[1]) + "]", text)
        f.write(text + "\n")


if __name__ == "__main__":
    main()
