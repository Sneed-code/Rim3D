"""Collects one kin body for the stretching-skin previews (docs/design/skin-stretch.md): the game's own near outline (mh_smooth.py)
with the kin's shape, skin weights and skin sheet, as plain arrays.
    blender -b --python tools/stretch/body.py -- <work folder> <kin> <CreatorX> <out.npz> [face units, joined by commas]
The work folder is the one of tools/kin (CreatorX.npz, out/kin_<kin>_<CreatorX>.npz)."""
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "makehuman"))
from mh_smooth import smooth_body  # noqa: E402

args = sys.argv[sys.argv.index("--") + 1:]
work, kin, sex, out = args[:4]
units = args[4].split(",") if len(args) > 4 else []
D = np.load(os.path.join(work, sex + ".npz"))
Z = np.load(os.path.join(work, "out", f"kin_{kin}_{sex}.npz"))
human = D["body_co"].astype(float)
shape = human.copy()
for part in ("KinHead", "KinBody", "KinHands", "KinFeet"):
    shape[Z[part + "_i"]] += Z[part + "_d"]


def face(unit):
    """A face unit of this kin's head: the person's own and what the kin adds to it."""
    d = D["body_d"][list(D["body_keys"]).index("Face_AK_" + unit)].astype(float)
    d[Z[f"Face_{unit}_i"]] += Z[f"Face_{unit}_d"]
    return d


cuts = np.r_[0, np.cumsum(D["body_ls"])]
faces = [tuple(map(int, D["body_lv"][a:b])) for a, b in zip(cuts[:-1], cuts[1:])]
me = bpy.data.meshes.new("body")
me.from_pydata(human.tolist(), [], faces)
me.uv_layers.new(name="uv").data.foreach_set("uv", D["body_uv"].astype("f4").ravel())
o = bpy.data.objects.new("body", me)
bpy.context.scene.collection.objects.link(o)
for n in D["body_g"]:
    o.vertex_groups.new(name=str(n))
for i, k in zip(*np.nonzero(D["body_w"] > 1e-4)):
    o.vertex_groups[int(k)].add([int(i)], float(D["body_w"][i, k]), "REPLACE")
for n, q in (("Basis", human), ("Kin", shape), *((u, human + face(u)) for u in ["jawOpen", *units])):
    o.shape_key_add(name=n).data.foreach_set("co", q.astype("f4").ravel())
bpy.context.view_layer.update()
smooth_body(o)
m = o.data
n = len(m.vertices)


def read(block):
    a = np.empty(n * 3, "f4")
    block.data.foreach_get("co", a)
    return a.reshape(-1, 3)


q = [read(k) for k in m.shape_keys.key_blocks]
total = np.empty(len(m.polygons), int)
m.polygons.foreach_get("loop_total", total)
corner = np.empty(len(m.loops), int)
m.loops.foreach_get("vertex_index", corner)
uv = np.empty(len(m.loops) * 2, "f4")
m.uv_layers[0].data.foreach_get("uv", uv)
w = np.zeros((n, len(D["body_g"])), "f4")
for v in m.vertices:
    for g in v.groups:
        w[v.index, g.group] = g.weight
np.savez(out, p=q[1], jaw=q[2] - q[0], **{"face_" + u: a - q[0] for u, a in zip(units, q[3:])}, ls=total, lv=corner, uv=uv.reshape(-1, 2), w=w, groups=D["body_g"], bones=D["bones"], heads=D["bh"])
print("body", n, "points", len(total), "faces")
