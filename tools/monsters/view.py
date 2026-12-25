"""Pictures of a body of hard pieces with its real materials, from any sides on one sheet, to look a shape over before baking:
view.py <who> <shape.npz> <out.jpg> WxH samples "x,y,z,distance,yaw[,height]" ...   (yaw 0 looks at its face, 90 at its left)"""
import math
import sys

import bpy
import numpy as np
from mathutils import Vector
from PIL import Image

import made_of

WHO, PATH, OUT = sys.argv[1:4]
W, H = map(int, sys.argv[4].split("x"))
VIEWS = [tuple(map(float, a.split(","))) for a in sys.argv[6:]]
G = np.load(PATH)
bpy.ops.wm.read_factory_settings(use_empty=True)
S = bpy.context.scene


def mesh(name, p, f, mat, marks=None):
    me = bpy.data.meshes.new(name)
    f = np.asarray(f)
    me.from_pydata(np.asarray(p).tolist(), [], f.tolist() if (f >= 0).all() else [[i for i in q if i >= 0] for q in f.tolist()])
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    for k, v in (marks or {}).items():
        me.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", v.astype(np.float32))
    me.materials.append(mat)
    S.collection.objects.link(bpy.data.objects.new(name, me))


if "P" in G.files:
    mesh("skin", G["P"], G["F"], made_of.SKIN[WHO](), {k: G[k] for k in G.files if k.startswith("M_")})
for k in map(str, G["kinds"]):
    mesh(k, G[f"H_{k}_P"], G[f"H_{k}_F"], made_of.HARD[k](), {q[len(k) + 3:]: G[q] for q in G.files if q.startswith(f"H_{k}_M_")})
floor = made_of.N("floor")
floor.set(Base_Color=floor.mix(floor.noise(3, 5), (0.15, 0.13, 0.11), (0.23, 0.20, 0.17)), Roughness=0.9)
mesh("floor", [(-20, -20, 0), (20, -20, 0), (20, 20, 0), (-20, 20, 0)], [(0, 1, 2, 3)], floor.m)
w = bpy.data.worlds.new("w")
S.world, w.use_nodes = w, True
w.node_tree.nodes["Background"].inputs[0].default_value = (0.60, 0.70, 0.85, 1)
w.node_tree.nodes["Background"].inputs[1].default_value = 0.6
for a, e, c in (((0.8, 0.25, -0.7), 3.4, (1, 0.93, 0.82)), ((1.1, -0.2, 2.4), 1.2, (0.7, 0.82, 1))):
    d = bpy.data.lights.new("s", "SUN")
    d.energy, d.angle, d.color = e, 0.06, c
    o = bpy.data.objects.new("s", d)
    o.rotation_euler = a
    S.collection.objects.link(o)
cam = bpy.data.cameras.new("c")
co = bpy.data.objects.new("c", cam)
S.collection.objects.link(co)
S.camera, cam.lens, cam.clip_start = co, 50, 0.02
S.render.engine, S.cycles.samples, S.cycles.use_denoising = "CYCLES", int(sys.argv[5]), True
S.cycles.max_bounces = 4
S.view_settings.view_transform = "AgX"
S.render.resolution_x, S.render.resolution_y, S.render.image_settings.file_format = W, H, "JPEG"
S.render.use_persistent_data = True
shots = []
for i, v in enumerate(VIEWS):
    a, to = math.radians(v[4]), Vector(v[:3])
    co.location = to + Vector((math.sin(a) * v[3], -math.cos(a) * v[3], v[3] * (v[5] if len(v) > 5 else 0.15)))
    co.rotation_euler = (to - co.location).to_track_quat("-Z", "Y").to_euler()
    S.render.filepath = f"/tmp/view_{i}.jpg"
    bpy.ops.render.render(write_still=True)
    shots.append(Image.open(S.render.filepath).copy())
n = min(3, len(shots))
sheet = Image.new("RGB", (W * n, H * -(-len(shots) // n)))
for i, im in enumerate(shots):
    sheet.paste(im, (i % n * W, i // n * H))
sheet.save(OUT, quality=88)
