"""Measure the massage table's solid shape from its finished GLB into data/defs/Solids/Solids.json:
python3 solids.py -- <MassageTable.glb>

Convex hulls of the model's own points, so what stops a foot or a bullet is what is seen; one can still see and shoot between
the legs. Def frame: metres, x east, y north (the head end)."""
import json
import os
import sys

import bpy
import numpy as np
from scipy.spatial import ConvexHull

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=sys.argv[sys.argv.index("--") + 1])
P = np.concatenate([np.array([(o.matrix_world @ v.co)[:] for v in o.data.vertices]) for o in bpy.data.objects if o.type == "MESH"])
P = P * (1, -1, 1)  # Blender's -y is the game's north


def hull(lo, hi, most=16):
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


hulls = [hull((-.37, -.96, .67), (.37, .67, .84)), hull((-.20, .68, .70), (.20, 1, .86), 12), hull((-.34, -.88, .27), (.34, .59, .50), 14)]
for x in (-.292, .292):
    for y in (-.84, .55):
        hulls.append(hull((x - .045, y - .045, -.01), (x + .045, y + .045, .70), 8))
path = os.path.join(ROOT, "data/defs/Solids/Solids.json")
lines = [ln for ln in open(path, encoding="utf-8").read().split("\n") if '"defName":"MassageTable"' not in ln]
at = next(i for i, ln in enumerate(lines) if '"defName":"' in ln and ln.split('"')[3] > "MassageTable")
lines.insert(at, "  " + json.dumps(dict(defName="MassageTable", source="mesh", hulls=hulls), separators=(",", ":")) + ",")
text = "\n".join(lines)
json.loads(text)
open(path, "w", encoding="utf-8").write(text)
print(len(hulls), "solids", [[round(f(h[i::3]), 2) for i in range(3) for f in (min, max)] for h in hulls])
