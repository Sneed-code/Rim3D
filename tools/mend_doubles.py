#!/usr/bin/env python3
"""Mends what tools/check_doubles.py finds: of two faces lying in one plane the smaller part's is lifted off the other by under a millimetre.

    python3 tools/mend_doubles.py <model.glb or folder> [...]

Changes only the corner positions inside the file, in place: names, materials, UVs and triangle counts stay.
"""
import json
import re
import struct
import sys
from pathlib import Path

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_doubles import LIMIT, doubles, matrix_of  # noqa: E402

LIFT = 0.0007  # metres


def mend(path):
    raw = bytearray(path.read_bytes())
    size = struct.unpack("<I", raw[12:16])[0]
    doc, start = json.loads(raw[20:20 + size]), 28 + size
    kinds = {5126: "<f4", 5125: "<u4", 5123: "<u2", 5121: "u1"}

    def view(k):
        a = doc["accessors"][k]
        v = doc["bufferViews"][a["bufferView"]]
        kind, wide = np.dtype(kinds[a["componentType"]]), {"SCALAR": 1, "VEC3": 3}[a["type"]]
        return np.ndarray((a["count"], wide), kind, raw, start + v.get("byteOffset", 0) + a.get("byteOffset", 0), (v.get("byteStride", kind.itemsize * wide), kind.itemsize))

    parts = []   # [positions (into the file), triangles, node matrix, corner -> place, place -> component]
    def walk(k, above):
        node = doc["nodes"][k]
        if re.search(r"__(Frame|C\d+)", node.get("name", "")):
            return
        here = above @ matrix_of(node)
        for prim in doc["meshes"][node["mesh"]]["primitives"] if "mesh" in node else []:
            at, tri = view(prim["attributes"]["POSITION"]), view(prim["indices"]).reshape(-1, 3).astype(np.int64)
            _, place = np.unique(np.round(at, 6), axis=0, return_inverse=True)
            place = place.reshape(-1)
            t = place[tri]
            n = place.max() + 1
            _, comp = connected_components(coo_matrix((np.ones(len(t) * 2), (np.r_[t[:, 0], t[:, 1]], np.r_[t[:, 1], t[:, 2]])), (n, n)), directed=False)
            parts.append((at, tri, here, place, comp))
        for c in node.get("children", []):
            walk(c, here)
    for k in doc["scenes"][doc.get("scene", 0)]["nodes"]:
        walk(k, np.eye(4))

    before = None
    for _ in range(6):
        tris = np.concatenate([(at.astype(np.float64) @ m[:3, :3].T + m[:3, 3])[tri] for at, tri, m, _, _ in parts])
        owner = np.concatenate([np.full(len(p[1]), i) for i, p in enumerate(parts)])
        index = np.concatenate([np.arange(len(p[1])) for p in parts])
        normal = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
        area = np.linalg.norm(normal, axis=1) / 2
        found = doubles(tris)
        total = sum(d[2] for d in found)
        before = total if before is None else before
        if total <= LIMIT:
            break
        of = [parts[o][4][parts[o][3][parts[o][1][i, 0]]] for o, i in zip(owner, index)]
        whole = {}
        for t in range(len(tris)):
            whole[(owner[t], of[t])] = whole.get((owner[t], of[t]), 0.0) + area[t]
        lifts = {}
        for a, b, _ in found:
            ka, kb = (owner[a], of[a]), (owner[b], of[b])
            t = a if (whole[ka], ka) < (whole[kb], kb) else b
            up = np.linalg.inv(parts[owner[t]][2][:3, :3]) @ (normal[t] / (2 * area[t]))
            for corner in parts[owner[t]][1][index[t]]:
                lifts.setdefault((owner[t], parts[owner[t]][3][corner]), {})[tuple(np.round(normal[t] / (2 * area[t]), 2))] = up
        for o in {k[0] for k in lifts}:
            at, _, _, place, _ = parts[o]
            step = np.zeros((place.max() + 1, 3))
            for (q, pl), ups in lifts.items():
                if q == o:
                    step[pl] = sum(ups.values()) * LIFT
            at += step[place].astype(np.float32)
    if before and before > LIMIT:
        path.write_bytes(raw)
    return before or 0.0, total


def main():
    for f in [f for a in sys.argv[1:] for f in ([Path(a)] if a.endswith(".glb") else sorted(Path(a).rglob("*.glb")))]:
        was, now = mend(f)
        if was > LIMIT:
            print(f"{f.stem}: {was * 1e4:.0f} cm2 lay double, {now * 1e4:.0f} left", flush=True)


if __name__ == "__main__":
    main()
