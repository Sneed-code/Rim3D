"""Power line kit: measures the poles' solid shapes from their finished GLBs into data/defs/Solids/Solids.json.

    blender -b -P tools/powerlines/solids.py -- <Rim3D_Codex folder>      (needs scipy)

Each solid is the convex hull of the model's own points in one region (docs/design/solids.md). Def frame: metres, x east, y north.
"""
import json
import os
import sys

import bpy
import numpy as np
from scipy.spatial import ConvexHull

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
B = 30.0


def points(name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=f"{sys.argv[-1]}/{name}/{name}.glb")
    P = np.array([(o.matrix_world @ v.co)[:] for o in bpy.data.objects if o.type == "MESH" for v in o.data.vertices])
    return P * (1, -1, 1)                                   # Blender's -y is the game's north


def hull(P, lo, hi, most=14):
    q = P[np.all((P >= lo) & (P <= hi), 1)]
    v = q[ConvexHull(q).vertices]
    keep = [int(np.argmax(v[:, 2]))]
    d = np.linalg.norm(v - v[keep[0]], axis=1)
    while len(keep) < min(most, len(v)):
        keep.append(int(np.argmax(d)))
        d = np.minimum(d, np.linalg.norm(v - v[keep[-1]], axis=1))
    out = v[keep].round(2)
    ConvexHull(out)
    return [float(a) for a in out.reshape(-1)]


def trunk(P, r, top):
    """The bare pole, not its step bolts and boxes."""
    return hull(P[np.hypot(P[:, 0], P[:, 1]) < r], [-B, -B, .06], [B, B, top], 24)


def main():
    out = {}
    P = points("PowerPost")
    out["PowerPost"] = [trunk(P, .16, B), hull(P, [-B, -B, 4.18], [B, B, 4.34], 10)]
    P = points("UtilityPole")
    out["UtilityPole"] = [trunk(P, .20, B), hull(P, [-B, -B, 8.40], [B, B, 8.52], 10), hull(P, [-.40, .25, 5.95], [.40, B, 6.75], 16),
                          hull(P, [-.26, .14, 1.40], [.26, B, 1.66], 10)]
    P = points("PowerPylon")
    w = lambda z: .80 - (z - .34) * (.80 - .455) / (8.40 - .34)
    legs = []
    for sx in (-1, 1):
        for sy in (-1, 1):
            legs.append(hull(P, [min(sx * .5, sx * 1.1), min(sy * .5, sy * 1.1), -.1], [max(sx * .5, sx * 1.1), max(sy * .5, sy * 1.1), .25], 10))
            q = P[(np.abs(P[:, 0] * sx - w(P[:, 2])) < .12) & (np.abs(P[:, 1] * sy - w(P[:, 2])) < .12)]
            legs.append(hull(q, [-B, -B, .28], [B, B, 8.4], 14))
    ladder = hull(P, [-.24, -1.02, .30], [.24, -.60, 2.2], 10)
    out["PowerPylon"] = legs + [ladder, hull(P, [-.5, -.5, 8.4], [.5, .5, B], 16)] + \
        [hull(P, [min(s * .3, s * 2.5), -.4, z], [max(s * .3, s * 2.5), .4, z + .9], 10) for s in (-1, 1) for z in (11.85, 14.15, 16.45)]
    path = os.path.join(ROOT, "data/defs/Solids/Solids.json")
    lines = open(path, encoding="utf-8").read().split("\n")
    for name, hulls in out.items():
        lines = [ln for ln in lines if f'"defName":"{name}"' not in ln]
        at = next(i for i, ln in enumerate(lines) if '"defName":"' in ln and ln.split('"')[3] > name)
        lines.insert(at, "  " + json.dumps(dict(defName=name, source="mesh", hulls=hulls), separators=(",", ":")) + ",")
        print(name, len(hulls), [[round(f(h[i::3]), 2) for i in range(3) for f in (min, max)] for h in hulls])
    text = "\n".join(lines)
    json.loads(text)
    open(path, "w", encoding="utf-8").write(text)


if __name__ == "__main__":
    main()
