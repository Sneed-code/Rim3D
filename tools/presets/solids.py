#!/usr/bin/env python3
"""Measure what the pre-made buildings' pieces stop (data/defs/Solids/Solids.json, docs/design/solids.md) from their GLBs.

    python3 tools/presets/solids.py <folder with <Piece>.glb, searched downwards> [more folders]    (pip install scipy)

Every piece the game wants a shape for (a mesh, not building.solid: false, not a wall or door) is cut into level slices, and each
slice into the parts that stand apart in it; each becomes the convex hull of the model inside. Where to cut is worked out: the
cuts that leave the least empty room inside the hulls, a slice more only where it saves something worth it. So a table is a
top and its legs, a shelter a roof on posts. Def frame: metres, x east, y north (Blender's -y)."""
import glob
import json
import os
import struct
import sys

import numpy as np
from scipy import ndimage
from scipy.spatial import ConvexHull, QhullError

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(ROOT, "data", "defs", "Solids", "Solids.json")
CELL = 0.08             # how far apart two parts must stand to be two
PER_HULL = 0.012        # m3 of empty room another hull must save
MOST = 14               # corners of a hull
TYPES = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def triangles(path):
    """N x 3 x 3 corners of the standing model in the def frame: no chunks, no bare frame."""
    with open(path, "rb") as f:
        raw = f.read()
    n = struct.unpack("<I", raw[12:16])[0]
    doc, blob = json.loads(raw[20:20 + n]), raw[28 + n:]

    def read(i):
        a = doc["accessors"][i]
        v = doc["bufferViews"][a["bufferView"]]
        at, wide, kind = v.get("byteOffset", 0) + a.get("byteOffset", 0), WIDTH[a["type"]], TYPES[a["componentType"]]
        size = np.dtype(kind).itemsize * wide
        step = v.get("byteStride", 0) or size
        b = np.frombuffer(blob, np.uint8, step * (a["count"] - 1) + size, at)
        return np.lib.stride_tricks.as_strided(b, (a["count"], size), (step, 1)).copy().view(kind).reshape(-1, wide)

    out = []

    def walk(i, m):
        node = doc["nodes"][i]
        t = np.eye(4)
        if "matrix" in node:
            t = np.array(node["matrix"], float).reshape(4, 4).T
        else:
            x, y, z, w = node.get("rotation", (0, 0, 0, 1))
            t[:3, :3] = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                                  [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                                  [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]) * node.get("scale", (1, 1, 1))
            t[:3, 3] = node.get("translation", (0, 0, 0))
        m = m @ t
        name = node.get("name", "")
        if "mesh" in node and "__C" not in name and "__Frame" not in name and not name.endswith("_Net"):
            for p in doc["meshes"][node["mesh"]]["primitives"]:
                q = read(p["attributes"]["POSITION"]) @ m[:3, :3].T + m[:3, 3]
                idx = read(p["indices"]).reshape(-1) if "indices" in p else np.arange(len(q))
                out.append(np.stack([q[:, 0], q[:, 2], q[:, 1]], 1)[idx].reshape(-1, 3, 3))       # glTF y up; its z is Blender's -y
        for c in node.get("children", []):
            walk(c, m)
    for i in doc["scenes"][doc.get("scene", 0)]["nodes"]:
        walk(i, np.eye(4))
    return np.concatenate(out)


def corners(q):
    """The hull's corners, or None for something flat."""
    if len(q) < 4 or np.ptp(q, axis=0).min() < 0.01:
        return None, 0.0
    try:
        h = ConvexHull(q)
    except QhullError:
        return None, 0.0
    return q[h.vertices], h.volume


def thin(v):
    """At most MOST corners, picked furthest from each other."""
    keep = [int(np.argmax(v[:, 2]))]
    d = np.linalg.norm(v - v[keep[0]], axis=1)
    while len(keep) < min(MOST, len(v)):
        keep.append(int(np.argmax(d)))
        d = np.minimum(d, np.linalg.norm(v - v[keep[-1]], axis=1))
    return v[keep].round(2)


def measure(tri):
    lo, hi = tri.min((0, 1)), tri.max((0, 1))
    bins = int(np.clip(round((hi[2] - lo[2]) / 0.1), 1, 18))
    edges = np.linspace(lo[2], hi[2], bins + 1)
    a, b = tri.reshape(-1, 3), np.roll(tri, -1, axis=1).reshape(-1, 3)
    shape = tuple(np.maximum(1, np.ceil((hi[:2] - lo[:2]) / CELL).astype(int) + 1))
    zlo, zhi = tri[:, :, 2].min(1), tri[:, :, 2].max(1)
    points, filled = [], []
    for k in range(bins):
        low, high = edges[k], edges[k + 1]
        q = [a[(a[:, 2] >= low - 1e-6) & (a[:, 2] <= high + 1e-6)]]
        for z in (low, high):
            m = (a[:, 2] - z) * (b[:, 2] - z) < 0
            s = ((z - a[m, 2]) / (b[m, 2] - a[m, 2]))[:, None]
            q.append(a[m] + (b[m] - a[m]) * s)
        q = np.concatenate(q)
        grid = np.zeros(shape, bool)
        inside = tri[(zlo <= high) & (zhi >= low)]
        c0 = ((inside[:, :, :2].min(1) - lo[:2]) / CELL).astype(int)
        c1 = ((inside[:, :, :2].max(1) - lo[:2]) / CELL).astype(int)
        for (x0, y0), (x1, y1) in {(tuple(p), tuple(r)) for p, r in zip(c0, c1)}:
            grid[x0:x1 + 1, y0:y1 + 1] = True
        filled.append(grid)
        # Only the corners of each part's own hull matter for any hull made of it later.
        label, n = ndimage.label(grid, np.ones((3, 3)))
        c = ((q[:, :2] - lo[:2]) / CELL).astype(int).clip(0, np.array(shape) - 1)
        of = label[c[:, 0], c[:, 1]]
        few = []
        for g in range(1, n + 1):
            part = np.unique(q[of == g].round(3), axis=0)
            v, _ = corners(part)
            few.append(part if v is None else v)
        points.append(np.concatenate(few) if few else q[:0])

    def slab(i, j):
        """What bins i..j-1 become: (hulls, their room)"""
        q = np.concatenate(points[i:j])
        label, n = ndimage.label(np.any(filled[i:j], axis=0), np.ones((3, 3)))
        c = ((q[:, :2] - lo[:2]) / CELL).astype(int).clip(0, np.array(shape) - 1)
        of = label[c[:, 0], c[:, 1]]
        made = [corners(q[of == g]) for g in range(1, n + 1)]
        made = [m for m in made if m[0] is not None]
        if not made or len(made) > 6:       # too many small parts: one shape
            v, room = corners(q)
            made = [(v, room)] if v is not None else []
        return made

    best = [(0.0, [])] + [None] * bins
    for j in range(1, bins + 1):
        for i in range(max(0, j - 18), j):
            made = slab(i, j)
            cost = best[i][0] + sum(m[1] for m in made) + PER_HULL * len(made)
            if best[j] is None or cost < best[j][0] - 1e-9:
                best[j] = (cost, best[i][1] + [m[0] for m in made])
    hulls = []
    for v in best[bins][1]:
        v = thin(v)
        try:
            if ConvexHull(v).volume > 1e-5:
                hulls.append([float(x) for x in v.reshape(-1)])
        except QhullError:
            continue            # rounded flat
    return hulls


def wanted():
    with open(os.path.join(ROOT, "data", "defs", "Things", "FrontierTropical.json")) as f:
        defs = json.load(f)
    for d in defs:
        b = d.get("building", {})
        if not d["visual"].get("mesh") or b.get("solid") is False or b.get("fence") or b.get("holdsRoof") or b.get("climb") or d.get("parent") in ("Stairs", "Ladder"):
            continue
        yield d["defName"], d["visual"].get("mesh", "").split("/")[-2]


def main():
    files = {os.path.basename(p)[:-4]: p for folder in sys.argv[1:] for p in glob.glob(os.path.join(folder, "**", "*.glb"), recursive=True)}
    with open(OUT, encoding="utf-8") as f:
        text = f.read()
    lines = [ln for ln in text.split("\n") if '"defName":"FT_' not in ln]
    made = []
    for name, model in sorted(wanted()):
        if model not in files:
            print(f"{name}: no {model}.glb")
            continue
        hulls = measure(triangles(files[model]))
        made.append("  " + json.dumps({"defName": name, "source": "mesh", "hulls": hulls}, separators=(",", ":")) + ",")
        print(name, len(hulls), flush=True)
    at = next(i for i, ln in enumerate(lines) if '"defName":"' in ln and ln.split('"')[3] > "FT_")
    text = "\n".join(lines[:at] + made + lines[at:])
    json.loads(text)
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(text)


if __name__ == "__main__":
    main()
