"""Hangs the cape and the coat skirt with Blender's cloth simulation: blender -b --factory-startup -P drape.py -- <module> <cape|skirt> <out folder>"""
import importlib
import os
import sys
import time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import bmesh
import numpy as np
mod, what, out = sys.argv[sys.argv.index("--") + 1:][:3]
bpy.ops.wm.read_factory_settings(use_empty=True)
t0 = time.time()
M = importlib.import_module(mod).build()
grid = {p.name: p.info.get("grid") for p in M.parts.values()}
obs = M.finish()
sc = bpy.context.scene
G = grid[{"cape": "Cape", "skirt": "Skirt"}[what]]
# What the cloth lies on: the smooth outline of the armoured body at each height, so it never snags on a buckle or falls between the legs.
use = ["Chest", "Belly", "Sash", "Belt", "TrousersL", "TrousersR", "KneeL", "KneeR", "GreaveL", "GreaveR", "BootL", "BootR", "Suit"]
V = []
for n in use:
    v = np.empty(len(obs[n].data.vertices) * 3, np.float32)
    obs[n].data.vertices.foreach_get("co", v)
    V.append(v.reshape(-1, 3))
V = np.concatenate(V)
arm = M.body.bone("upperarm_l")
V = V[(np.abs(V[:, 0]) < arm[1] * 1.04) | (V[:, 2] < M.body.bone("thigh_l")[2] - .1)]
from scipy import ndimage as nd
zs = np.arange(0.0, arm[2] + .075, .02)
ang = np.linspace(0, 2 * np.pi, 97)[:-1]
Rr = np.zeros((len(zs), 96))
for i, z_ in enumerate(zs):
    q = V[np.abs(V[:, 2] - z_) < .02][:, :2] - np.array([0, -.02])
    sup = (q @ np.stack([np.cos(ang), np.sin(ang)])).max(0)
    for j, t in enumerate(ang):
        c_ = np.cos(ang - t)
        Rr[i, j] = (sup / np.where(c_ > .05, c_, np.nan))[c_ > .05].min()
Rr = nd.gaussian_filter(Rr, (2.0, 2.0), mode=("nearest", "wrap")) + .004
if what == "cape":  # hangs clear of the calves, straight down from the seat
    Rr = np.maximum(Rr, .86 * Rr[(zs > .80) & (zs < 1.0)].max(0))
for o_ in list(obs.values()):
    bpy.data.objects.remove(o_)
me = bpy.data.meshes.new("form")
me.from_pydata([(r * np.cos(t), r * np.sin(t) - .02, z_) for z_, row in zip(zs, Rr) for r, t in zip(row, ang)], [],
               [(i * 96 + j, i * 96 + (j + 1) % 96, (i + 1) * 96 + (j + 1) % 96, (i + 1) * 96 + j) for i in range(len(zs) - 1) for j in range(96)])
c = bpy.data.objects.new("form", me)
sc.collection.objects.link(c)
c.modifiers.new("c", "COLLISION")
c.collision.thickness_outer = .006
c.collision.cloth_friction = 6
print("collider", len(c.data.polygons), round(time.time() - t0), "s", flush=True)
H, W, _ = G.shape
P = np.stack([G[..., 1], -G[..., 0], G[..., 2]], -1).reshape(-1, 3)
me = bpy.data.meshes.new("cloth")
me.from_pydata(P.tolist(), [], [(j * W + i, j * W + i + 1, (j + 1) * W + i + 1, (j + 1) * W + i) for j in range(H - 1) for i in range(W - 1)])
o = bpy.data.objects.new("cloth", me)
sc.collection.objects.link(o)
g = o.vertex_groups.new(name="pin")
g.add(range(W), 1.0, "REPLACE")
m = o.modifiers.new("cloth", "CLOTH")
s = m.settings
s.quality = 7
s.mass = .35
s.tension_stiffness = s.compression_stiffness = 18
s.shear_stiffness = 6
s.bending_stiffness = 1.2
s.air_damping = 1.5
s.vertex_group_mass = "pin"
m.collision_settings.distance_min = .005
m.collision_settings.collision_quality = 3
m.collision_settings.use_self_collision = False
N = 70
m.point_cache.frame_end = N
sc.frame_end = N
for f in range(1, N + 1):
    sc.frame_set(f)
ev = o.evaluated_get(bpy.context.evaluated_depsgraph_get())
q = np.empty(len(ev.data.vertices) * 3, np.float32)
ev.data.vertices.foreach_get("co", q)
q = q.reshape(H, W, 3)
q = np.stack([-q[..., 1], q[..., 0], q[..., 2]], -1)
os.makedirs(out, exist_ok=True)
np.savez_compressed(f"{out}/{what}.npz", p=q)
print("DRAPED", what, "lowest", q[..., 2].min().round(3), "wide", np.ptp(q[-1, :, 1]).round(3), "deep", np.ptp(q[-1, :, 0]).round(3), round(time.time() - t0), "s")
