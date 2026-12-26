"""Frames of a movement side by side, plain clay, to judge how it moves: sheet.py <who> <folder> <out.jpg> <clip> <yaw> <far> <frame,frame,...> [mid z] [clip yaw far frames ...]"""
import math
import sys

import bpy
import numpy as np
from mathutils import Vector
from PIL import Image

from rig import Rig

rig = Rig(sys.argv[2], sys.argv[1])
moves = np.load(sys.argv[2] + "/Moves.npz")
bpy.ops.wm.read_factory_settings(use_empty=True)
S = bpy.context.scene


def mesh(name, p, f, col):
    me = bpy.data.meshes.new(name)
    me.from_pydata(p.tolist(), [], f.tolist())
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    b.inputs["Base Color"].default_value, b.inputs["Roughness"].default_value = (*col, 1), 0.6
    me.materials.append(m)
    S.collection.objects.link(bpy.data.objects.new(name, me))
    return me


body = mesh("body", rig.P, rig.F, (.52, .47, .43))
body.materials.append(bpy.data.materials.new("hard"))
body.polygons.foreach_set("material_index", rig.d["slot"].astype(np.int32))
q = np.array([(-9, -9, 0), (9, -9, 0), (9, 9, 0), (-9, 9, 0)], float)
mesh("floor", q, np.array([(0, 1, 2, 3)]), (.22, .23, .22))
for i in range(-8, 9):
    mesh("line", np.array([(-9, i - .012, .002), (9, i - .012, .002), (9, i + .012, .002), (-9, i + .012, .002)], float), np.array([(0, 1, 2, 3)]), (.45, .45, .42))
W = bpy.data.worlds.new("w")
S.world = W
W.use_nodes = True
bg = next(n for n in W.node_tree.nodes if n.type == "BACKGROUND")
bg.inputs[0].default_value, bg.inputs[1].default_value = (.55, .62, .7, 1), 0.6
sun = bpy.data.lights.new("s", "SUN")
sun.energy = 3.2
so = bpy.data.objects.new("s", sun)
so.rotation_euler = (0.8, 0.3, -0.5)
S.collection.objects.link(so)
cam = bpy.data.cameras.new("c")
co = bpy.data.objects.new("c", cam)
S.collection.objects.link(co)
S.camera, cam.lens = co, 45
S.render.engine, S.cycles.samples, S.cycles.use_denoising, S.cycles.max_bounces = "CYCLES", 4, True, 2
S.render.resolution_x, S.render.resolution_y, S.render.image_settings.file_format = 330, 330, "JPEG"
S.render.use_persistent_data = False
rows, a = [], sys.argv[4:]
while a:
    clip, yaw, far, frames, mid = a[0], math.radians(float(a[1])), float(a[2]), [int(k) for k in a[3].split(",")], float(a[4])
    a, row = a[5:], []
    for f in frames:
        G, J = moves[clip + "_G"].astype(float), moves[clip + "_J"].astype(float)
        f = min(f, len(G) - 1)
        body.vertices.foreach_set("co", rig.skin(G[f], J[f]).astype(np.float32).ravel())
        body.update()
        to = Vector((0, -0.4, mid))
        co.location = to + Vector((math.sin(yaw) * far, -math.cos(yaw) * far, far * 0.15))
        co.rotation_euler = (to - co.location).to_track_quat("-Z", "Y").to_euler()
        S.render.filepath = f"/tmp/sheet_{sys.argv[1]}_{sys.argv[3].replace("/", "_")}.jpg"
        bpy.ops.render.render(write_still=True)
        row.append(Image.open(S.render.filepath).copy())
    rows.append(row)
im = Image.new("RGB", (330 * max(map(len, rows)), 330 * len(rows)))
for y, row in enumerate(rows):
    for x, k in enumerate(row):
        im.paste(k, (330 * x, 330 * y))
im.save(sys.argv[3], quality=88)
