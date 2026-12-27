#!/usr/bin/env python3
"""Finds faces that lie in one another: two surfaces in the same plane, looking the same way, flicker in the game and come out
black in pictures (docs/design/micro-surfaces.md).

  python3 tools/check_doubles.py <model.glb or folder> [...]

Says how many square centimetres of a model lie double. The town kit mends its own (`apart`); anything
over 4 cm2 that shows is a fault.
"""
import json
import re
import struct
import sys
from pathlib import Path

import numpy as np

NEAR = 0.0004  # metres: closer than this the game can't tell which is in front
LIMIT = 0.0004  # square metres


def clip_area(p, q):
    """The area two flat triangles share."""
    def side(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    if side(*q) < 0:
        q = q[::-1]
    out = [tuple(v) for v in p]
    for i in range(3):
        a, b, had, out = q[i], q[(i + 1) % 3], out, []
        for j, v in enumerate(had):
            w = had[j - 1]
            sv, sw = side(a, b, v), side(a, b, w)
            if (sv >= 0) != (sw >= 0):
                t = sw / (sw - sv)
                out.append((w[0] + (v[0] - w[0]) * t, w[1] + (v[1] - w[1]) * t))
            if sv >= 0:
                out.append(v)
        if len(out) < 3:
            return 0.0
    return abs(sum(out[i - 1][0] * out[i][1] - out[i][0] * out[i - 1][1] for i in range(len(out)))) / 2


def doubles(tris):
    """tris (n, 3, 3): [(triangle, triangle, shared area)] of those in one plane, looking the same way."""
    n = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
    size = np.linalg.norm(n, axis=1)
    good = np.nonzero(size > 2e-6)[0]
    n = n[good] / size[good, None]
    d = np.einsum("ij,ij->i", n, tris[good].mean(axis=1))
    groups = {}
    for shift in (0.0, 0.5):  # two rasters, so that no pair falls between two boxes
        key = np.column_stack([np.floor(n * 60 + shift + 0.23), np.floor(d / (2.5 * NEAR) + shift + 0.23)]).astype(np.int64)
        order = np.lexsort(key.T)
        cut = np.nonzero(np.any(np.diff(key[order], axis=0) != 0, axis=1))[0] + 1
        for g in np.split(order, cut):
            if len(g) > 1:
                groups[tuple(sorted(g.tolist()))] = g
    seen, found = set(), []
    for g in groups.values():
        ax = np.argmax(np.abs(n[g[0]]))
        flat = np.delete(tris[good[g]], ax, axis=2)
        lo, hi = flat.min(axis=1), flat.max(axis=1)
        for a in range(len(g) - 1):
            near = np.nonzero(np.all(lo[a + 1:] < hi[a] - 1e-4, axis=1) & np.all(hi[a + 1:] > lo[a] + 1e-4, axis=1))[0] + a + 1
            for b in near:
                i, j = int(good[g[a]]), int(good[g[b]])
                if (i, j) in seen or n[g[a]] @ n[g[b]] < 0.9995 or np.abs((tris[j] - tris[i][0]) @ n[g[a]]).max() > NEAR:
                    continue
                seen.add((i, j))
                area = clip_area(flat[a].tolist(), flat[b].tolist()) / abs(n[g[0]][ax])
                if area > 1e-6:
                    found.append((i, j, area))
    return found


def matrix_of(node):
    if "matrix" in node:
        return np.array(node["matrix"], float).reshape(4, 4).T
    x, y, z, w = node.get("rotation", (0, 0, 0, 1))
    m = np.eye(4)
    m[:3, :3] = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                          [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]) * np.array(node.get("scale", (1, 1, 1)))
    m[:3, 3] = node.get("translation", (0, 0, 0))
    return m


def read(path):
    raw = path.read_bytes()
    size = struct.unpack("<I", raw[12:16])[0]
    j, blob = json.loads(raw[20:20 + size]), raw[28 + size:]

    def get(i):
        a = j["accessors"][i]
        v = j["bufferViews"][a["bufferView"]]
        kind = {5126: "<f4", 5125: "<u4", 5123: "<u2", 5121: "u1"}[a["componentType"]]
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        return np.frombuffer(blob, kind, a["count"] * width, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, width)
    out = []

    def walk(k, above):   # parts stand where their node puts them; the half-built look (`__Frame`) and the broken pieces (`__C01`) are never drawn with the rest
        node = j["nodes"][k]
        if re.search(r"__(Frame|C\d+)", node.get("name", "")):
            return
        here = above @ matrix_of(node)
        for p in j["meshes"][node["mesh"]]["primitives"] if "mesh" in node else []:
            if "indices" in p:
                at = get(p["attributes"]["POSITION"]) @ here[:3, :3].T + here[:3, 3]
                out.append(at[get(p["indices"]).reshape(-1)].reshape(-1, 3, 3).astype(np.float64))
        for c in node.get("children", []):
            walk(c, here)

    for k in j["scenes"][j.get("scene", 0)]["nodes"] if j.get("scenes") else range(len(j.get("nodes", []))):
        walk(k, np.eye(4))
    return np.concatenate(out) if out else np.zeros((0, 3, 3))


def apart(bm):
    """No two faces lie in one another: what was drawn twice goes, and a side that lies in another part's side comes out of it by a
    millimetre. Two such faces flicker in the game and come out black in pictures.
    For a mesh in Blender (bmesh), while a kit builds it."""
    import bmesh
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    for _ in range(6):
        bm.faces.ensure_lookup_table()
        bm.verts.index_update()
        tris = np.array([[v.co[:] for v in f.verts] for f in bm.faces], np.float64)
        found = doubles(tris) if len(tris) else []
        if not found:
            return
        part = {}
        for v in bm.verts:
            if v in part:
                continue
            part[v], todo = v.index, [v]
            while todo:
                for e in todo.pop().link_edges:
                    for w in e.verts:
                        if w not in part:
                            part[w] = v.index
                            todo.append(w)
        twice, ways = set(), {}
        for i, j, _area in found:
            i, j = min(i, j), max(i, j)
            if all(min(np.abs(p - q).max() for q in tris[i]) < 5e-5 for p in tris[j]):
                twice.add(j)
                continue
            f, g = bm.faces[i], bm.faces[j]
            a, b = part[f.verts[0]], part[g.verts[0]]
            if a != b:
                late = g if b > a else f
                have = ways.setdefault(max(a, b), [])
                side = (late.normal.copy(), late.normal.dot(late.verts[0].co))
                if all(n.dot(side[0]) < 0.999 or abs(d - side[1]) > 0.0003 for n, d in have):
                    have.append(side)
        if not twice and not ways:
            return
        for v, p in part.items():
            at = v.co.copy()
            for n, d in ways.get(p, ()):
                if abs(n.dot(at) - d) < 0.0006:
                    v.co += n * 0.001
        bmesh.ops.delete(bm, geom=[bm.faces[i] for i in twice], context="FACES")


def main():
    bad = 0
    files = [f for a in sys.argv[1:] for f in ([Path(a)] if a.endswith(".glb") else sorted(Path(a).rglob("*.glb")))]
    for f in files:
        t = read(f)
        area = sum(d[2] for d in doubles(t)) if len(t) else 0
        if area > LIMIT:
            bad += 1
            print(f"{f.stem}: {area * 1e4:.0f} cm2 lie double")
    print(f"{bad} of {len(files)} models have faces lying in one another")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
