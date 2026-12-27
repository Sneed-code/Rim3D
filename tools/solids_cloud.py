#!/usr/bin/env python3
"""Measures the solid shapes of new building models without Unreal (docs/design/solids.md), from their GLB files.

    pip install coacd scipy trimesh
    python3 tools/solids_cloud.py PIECES_DIR [DefName ...] [--jobs 3]

Takes every building check_defs.py misses in data/defs/Solids/Solids.json (or the ones named) that has PIECES_DIR/<DefName>.glb, splits it into
at most 16 convex pieces of at most 32 corners, and merges them into Solids.json as the PC's -run=SolidShapes would. The model's front is Blender's -Y,
which is the def's north; `<Piece>__Frame` (the half-built look) is left out. The PC's art step measures them again for Unreal's own collision.
"""
import argparse
import glob
import json
import os
import re
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

import numpy as np

from check_doubles import matrix_of

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOLIDS = os.path.join(ROOT, "data", "defs", "Solids", "Solids.json")
HULLS, CORNERS = 16, 32


def triangles(path):
    """The model's points and triangles in the def's frame: x east, y north, z up, metres."""
    raw = open(path, "rb").read()
    size = struct.unpack("<I", raw[12:16])[0]
    doc, data = json.loads(raw[20:20 + size]), raw[28 + size:]

    def read(k):
        a = doc["accessors"][k]
        v = doc["bufferViews"][a["bufferView"]]
        kind = {5121: "u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}[a["componentType"]]
        wide = {"SCALAR": 1, "VEC3": 3}[a["type"]]
        step = v.get("byteStride", np.dtype(kind).itemsize * wide)
        at = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.ndarray((a["count"], wide), kind, data, at, (step, np.dtype(kind).itemsize)).copy()

    points, faces, count = [], [], 0

    def walk(k, above):
        nonlocal count
        node = doc["nodes"][k]
        if "__Frame" in node.get("name", ""):
            return
        m = above @ matrix_of(node)
        for prim in doc["meshes"][node["mesh"]]["primitives"] if "mesh" in node else []:
            p = read(prim["attributes"]["POSITION"]) @ m[:3, :3].T + m[:3, 3]
            points.append(p[:, [0, 2, 1]])  # glTF is y up with the model's front at +z: the def's north
            faces.append(read(prim["indices"]).reshape(-1, 3).astype(np.int64) + count)
            count += len(p)
        for c in node.get("children", []):
            walk(c, m)

    for k in doc["scenes"][doc.get("scene", 0)]["nodes"]:
        walk(k, np.eye(4))
    return np.concatenate(points), np.concatenate(faces)[:, ::-1]


def spread(p):
    """The corners farthest apart, as SolidShapesSpread does."""
    if len(p) <= CORNERS:
        return p
    keep = [int(np.argmax(np.linalg.norm(p - p.mean(0), axis=1)))]
    near = np.linalg.norm(p - p[keep[0]], axis=1)
    while len(keep) < CORNERS:
        keep.append(int(np.argmax(near)))
        near = np.minimum(near, np.linalg.norm(p - p[keep[-1]], axis=1))
    return p[keep]


def one(path):
    import coacd
    coacd.set_log_level("error")
    p, f = triangles(path)
    parts = coacd.run_coacd(coacd.Mesh(p, f), threshold=0.06, max_convex_hull=HULLS, preprocess_mode="on", preprocess_resolution=40, mcts_iterations=60, mcts_nodes=12, seed=1)
    low, high = p.min(0), p.max(0)
    return [[round(float(v), 2) + 0.0 for q in spread(np.clip(np.asarray(h[0]), low, high)) for v in q] for h in parts]


def drawn_scale(names):
    """How much larger than its file the game draws each model (visual.scale; the siege machines are 2.5). The shapes are in the game's size."""
    out = {}
    for path in glob.glob(os.path.join(ROOT, "data", "defs", "Things", "*.json")):
        with open(path, encoding="utf-8") as f:
            for d in json.load(f):
                if d.get("defName") in names:
                    out[d["defName"]] = d.get("visual", {}).get("scale", 1)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pieces"), ap.add_argument("names", nargs="*"), ap.add_argument("--jobs", type=int, default=3), ap.add_argument("--one", action="store_true")
    a = ap.parse_args()
    if a.one:
        print(json.dumps(one(a.pieces)))
        return
    names = a.names
    if not names:
        said = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "check_defs.py")], capture_output=True, text=True)
        names = sorted(set(re.findall(r"Things '(\w+)' has a model but no Solids def", said.stdout + said.stderr)))
    paths = {n: os.path.join(a.pieces, n + ".glb") for n in names}
    scale = drawn_scale(set(names))
    lost = [n for n in names if not os.path.exists(paths[n])]
    have = {json.loads(t)["defName"]: t for t in (row.strip().rstrip(",") for row in open(SOLIDS, encoding="utf-8")) if t.startswith("{")}   # kept to the letter

    def measure(n):
        run = subprocess.run([sys.executable, os.path.abspath(__file__), paths[n], "--one"], capture_output=True, text=True)
        return n, json.loads(run.stdout.splitlines()[-1]) if run.returncode == 0 and run.stdout else None

    with ThreadPoolExecutor(a.jobs) as pool:
        for n, hulls in pool.map(measure, [n for n in names if n not in lost]):
            print(n, "failed" if not hulls else f"{len(hulls)} pieces", flush=True)
            if hulls:
                if scale.get(n, 1) != 1:
                    hulls = [[round(v * scale[n], 2) for v in h] for h in hulls]
                have[n] = json.dumps({"defName": n, "source": "mesh", "hulls": hulls}, separators=(",", ":"))
            else:
                lost.append(n)
    with open(SOLIDS, "w", encoding="utf-8", newline="\n") as f:
        f.write("[\n  " + ",\n  ".join(have.values()) + "\n]\n")
    if lost:
        sys.exit("no shape: " + ", ".join(lost))


if __name__ == "__main__":
    main()
