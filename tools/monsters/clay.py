"""Grey pictures of a shape from all sides, to judge outline and parts before any paint: clay.py <shape.npz> <out.jpg> [far] [z] [x,y,z,dist ...close-ups]"""
import math
import sys

import bpy
import numpy as np
from mathutils import Vector
from PIL import Image

G = np.load(sys.argv[1])
FAR, MID = float(sys.argv[3]) if len(sys.argv) > 3 else 6.0, float(sys.argv[4]) if len(sys.argv) > 4 else 1.4
CLOSE = [tuple(map(float, a.split(","))) for a in sys.argv[5:]]                  # x,y,z,distance,yaw
bpy.ops.wm.read_factory_settings(use_empty=True)
S = bpy.context.scene
COLOR = {"nail": (.55, .42, .3), "tooth": (.8, .7, .5), "claw": (.1, .07, .05), "moss": (.22, .3, .13), "brass": (.7, .45, .15), "cord": (.15, .1, .07), "shell": (.6, .58, .52), "weed": (.12, .2, .06), "hair": (.05, .04, .03)}


def mesh(name, p, f, col):
    me = bpy.data.meshes.new(name)
    me.from_pydata(p.tolist(), [], [[i for i in q if i >= 0] for q in f.tolist()])
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value, b.inputs["Roughness"].default_value = (*col, 1), 0.55
    me.materials.append(m)
    S.collection.objects.link(bpy.data.objects.new(name, me))


if "P" in G.files:
    mesh("skin", G["P"], G["F"], (.5, .47, .44))
for k in G["kinds"]:
    mesh(str(k), G[f"H_{k}_P"], G[f"H_{k}_F"], COLOR.get(str(k), (.5, .5, .5)))
mesh("floor", np.array([(-9, -9, 0), (9, -9, 0), (9, 9, 0), (-9, 9, 0)], float), np.array([(0, 1, 2, 3)]), (.25, .25, .25))
mesh("person", np.array([(x, y, z) for z in (0, 1.75) for x, y in ((1.35, .4), (1.7, .4), (1.7, .6), (1.35, .6))], float), np.array([(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]), (.2, .3, .6))
W = bpy.data.worlds.new("w")
S.world = W
W.use_nodes = True
W.node_tree.nodes["Background"].inputs[0].default_value = (.55, .62, .7, 1)
W.node_tree.nodes["Background"].inputs[1].default_value = 0.55
sun = bpy.data.lights.new("s", "SUN")
sun.energy, sun.angle = 3.5, 0.05
so = bpy.data.objects.new("s", sun)
so.rotation_euler = (0.9, 0.2, -0.6)
S.collection.objects.link(so)
cam = bpy.data.cameras.new("c")
co = bpy.data.objects.new("c", cam)
S.collection.objects.link(co)
S.camera = co
S.render.engine, S.cycles.samples, S.cycles.use_denoising = "CYCLES", 10, True
S.render.resolution_x, S.render.resolution_y, cam.lens = 620, 760, 50
S.render.image_settings.file_format = "JPEG"
views = [((0, 0, MID), FAR, a) for a in (35, 90, 180)] + [((c[0], c[1], c[2]), c[3], c[4] if len(c) > 4 else 30) for c in CLOSE]
shots = []
for i, (to, far, yaw) in enumerate(views):
    a = math.radians(yaw)
    to = Vector(to)
    co.location = to + Vector((math.sin(a) * far, -math.cos(a) * far, far * 0.12))
    co.rotation_euler = (to - co.location).to_track_quat("-Z", "Y").to_euler()
    S.render.filepath = f"/tmp/clay_{i}.jpg"
    bpy.ops.render.render(write_still=True)
    shots.append(Image.open(S.render.filepath).copy())
n = min(4, len(shots))
sheet = Image.new("RGB", (620 * n, 760 * -(-len(shots) // n)))
for i, im in enumerate(shots):
    sheet.paste(im, (i % n * 620, i // n * 760))
sheet.save(sys.argv[2], quality=88)
