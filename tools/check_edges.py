#!/usr/bin/env python3
"""Finds paint, patches and tears that run in squares (docs/design/micro-surfaces.md "Edges of paint and tears").

  python3 tools/check_edges.py <folder or .glb ...>

Where two sheets meet on one smooth surface, or a cloth is torn, the edge must run like a brush, a blade or a tear made it, not in
steps along the model's own squares. Counts the right-angled turns of every such edge: a panel has four, a stair has dozens.
Exit code 1 if a model has a stair.
"""
import collections
import json
import os
import struct
import sys

import numpy as np

KINDS = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
SIZES = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
TURNS = 9        # right angles in one edge that still pass for a made shape
SHORT, LONG = 0.006, 0.2  # metres: steps smaller than this can't be seen, bigger ones are the shape of the thing


def surfaces(path):
    """Per part: its corners' places and which sheet each triangle has."""
    with open(path, "rb") as f:
        f.seek(12)
        n = struct.unpack("<I", f.read(4))[0]
        f.seek(20)
        j = json.loads(f.read(n))
        m = struct.unpack("<I", f.read(4))[0]
        f.read(4)
        data = f.read(m)

    def read(i):
        a = j["accessors"][i]
        v = j["bufferViews"][a["bufferView"]]
        k = SIZES[a["type"]]
        return np.frombuffer(data, KINDS[a["componentType"]], a["count"] * k, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, k)
    for mesh in j["meshes"]:
        points, tris, sheet = [], [], []
        at = 0
        for p in mesh["primitives"]:
            v, t = read(p["attributes"]["POSITION"]), read(p["indices"]).reshape(-1, 3).astype(np.int64)
            points.append(v)
            tris.append(t + at)
            sheet += [p.get("material", -1)] * len(t)
            at += len(v)
        yield mesh["name"], np.concatenate(points), np.concatenate(tris), np.array(sheet), [x["name"] for x in j.get("materials", [])]


def stairs(points, tris, sheet):
    """The right angles of the worst edge, and the two sheets that meet there (None: a tear)."""
    _, weld = np.unique(np.round(points / 2e-4).astype(np.int64), axis=0, return_inverse=True)
    weld = weld.reshape(-1)
    place = np.zeros((weld.max() + 1, 3))
    place[weld] = points
    t = weld[tris]
    normal = np.cross(place[t[:, 1]] - place[t[:, 0]], place[t[:, 2]] - place[t[:, 0]])
    size = np.linalg.norm(normal, axis=1)
    good = size > 1e-10
    normal[good] /= size[good][:, None]
    sides = collections.defaultdict(list)
    for k in np.nonzero(good)[0]:
        a, b, c = t[k]
        for p, q in ((a, b), (b, c), (c, a)):
            sides[(min(p, q), max(p, q))].append(k)
    lines = collections.defaultdict(lambda: collections.defaultdict(list))
    for (p, q), own in sides.items():
        if len(own) == 2 and sheet[own[0]] != sheet[own[1]] and normal[own[0]] @ normal[own[1]] > 0.8:
            pair = tuple(sorted((int(sheet[own[0]]), int(sheet[own[1]]))))
        elif len(own) == 1:
            pair = (int(sheet[own[0]]), None)
        else:
            continue
        lines[pair][p].append(q)
        lines[pair][q].append(p)
    worst = (0, None)
    for pair, net in lines.items():
        seen = set()
        for start in net:
            if start in seen:
                continue
            todo, turns, spots = [start], 0, 0
            seen.add(start)
            while todo:
                v = todo.pop()
                for w in net[v]:
                    if w not in seen:
                        seen.add(w)
                        todo.append(w)
                if len(net[v]) == 2:
                    a, b = place[net[v][0]] - place[v], place[net[v][1]] - place[v]
                    la, lb = np.linalg.norm(a), np.linalg.norm(b)
                    if SHORT < la < LONG and SHORT < lb < LONG and abs(a @ b) < 0.35 * la * lb:
                        turns += 1
                    spots += 1
            if turns > TURNS and turns > 0.18 * spots and turns > worst[0]:
                worst = (turns, pair)
    return worst


def main():
    paths = []
    for a in sys.argv[1:]:
        if os.path.isdir(a):
            paths += sorted(os.path.join(d, f) for d, _, fs in os.walk(a, followlinks=True) for f in fs if f.endswith(".glb"))
        else:
            paths.append(a)
    bad = 0
    for path in paths:
        for name, points, tris, sheet, names in surfaces(path):
            turns, pair = stairs(points, tris, sheet)
            if turns:
                bad += 1
                print(f"STAIR {name}: {turns} right angles, {names[pair[0]] if names else '?'} against {names[pair[1]] if pair[1] is not None else 'nothing (a tear)'}")
    print(f"{len(paths)} models, {bad} with paint or tears in squares")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
