"""Measure the solid shapes of the mass grave and the pyre from their finished GLBs into data/defs/Solids/Solids.json:
python3 solids.py -- <folder with <Name>/<Name>.glb>

Each solid is the convex hull of the model's own points in one region (a side of the earth rim, a post, a layer of logs), so it is as
big as what is seen. Def frame: metres, x east, y north."""
import json
import os
import sys

import bpy
import numpy as np
from scipy.spatial import ConvexHull

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
src = sys.argv[sys.argv.index("--") + 1]


def points(name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=f"{src}/{name}/{name}.glb")
    P = np.array([(o.matrix_world @ v.co)[:] for o in bpy.data.objects if o.type == "MESH" for v in o.data.vertices])
    return P * (1, -1, 1)  # Blender's -y is the game's north


def hull(P, lo, hi, most=14):
    q = P[np.all((P >= lo) & (P <= hi), 1)]
    v = q[ConvexHull(q).vertices]
    keep = [int(np.argmax(v[:, 2]))]  # the few corners that hold the most room, picked furthest from each other
    d = np.linalg.norm(v - v[keep[0]], axis=1)
    while len(keep) < min(most, len(v)):
        keep.append(int(np.argmax(d)))
        d = np.minimum(d, np.linalg.norm(v - v[keep[-1]], axis=1))
    out = v[keep].round(2)
    ConvexHull(out)  # still a solid
    return [float(a) for a in out.reshape(-1)]


B = 9.0
P = points("MassGrave")
grave = []
for ax in (0, 1):
    for s in (-1, 1):
        for half in (-1, 1):  # each side of the rim in two, so its hull follows the ground
            lo, hi = [-B, -B, 0.0], [B, B, .85]
            lo[ax], hi[ax] = (1.02, B) if s > 0 else (-B, -1.02)
            o = 1 - ax
            lo[o], hi[o] = (0, B) if half > 0 else (-B, 0)
            grave.append(hull(P[P[:, 2] < (.80 if (ax, s) == (1, 1) else .55)], lo, hi))  # the heap at the north side is higher
for s in (-1, 1):  # the marker's posts and boards
    grave.append(hull(P, [min(s * .36, s * .56), 1.12, .78], [max(s * .36, s * .56), B, B], 10))
grave.append(hull(P, [-B, 1.12, 1.0], [B, B, 1.40], 10))
grave.append(hull(P, [-.98, -.98, -.02], [.98, .98, .08], 8))
P = points("Pyre")
P = P[(np.abs(P[:, 0]) < 1.0) & (np.abs(P[:, 1]) < 1.0)]
pyre = [hull(P, [-B, -B, a], [B, B, b], 12) for a, b in ((0.0, .30), (.18, .52), (.42, .72), (.70, B))]
path = os.path.join(ROOT, "data/defs/Solids/Solids.json")
lines = open(path, encoding="utf-8").read().split("\n")
for name, hulls in (("MassGrave", grave), ("Pyre", pyre)):
    lines = [ln for ln in lines if f'"defName":"{name}"' not in ln]
    at = next(i for i, ln in enumerate(lines) if '"defName":"' in ln and ln.split('"')[3] > name)
    lines.insert(at, "  " + json.dumps(dict(defName=name, source="mesh", hulls=hulls), separators=(",", ":")) + ",")
    print(name, len(hulls), "solids", [[round(f(h[i::3]), 2) for i in range(3) for f in (min, max)] for h in hulls])
text = "\n".join(lines)
json.loads(text)
open(path, "w", encoding="utf-8").write(text)
