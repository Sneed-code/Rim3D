"""A quick look at a part-built piece in flat tints: blender -b --factory-startup -P quick.py -- <module> <out.jpg> [yaw,yaw,...] [zoom z size]"""
import importlib
import math
import os
import sys
import time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
from mathutils import Vector
import numpy as np
A = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
t0 = time.time()
mod = importlib.import_module(A[0])
import kit
M = mod.build()
obs = M.finish()
print("BUILT", M.tris(), "tris", round(time.time() - t0, 1), "s", {n: sum(len(f.vertices) - 2 for f in o.data.polygons) for n, o in obs.items()}, flush=True)
pal = dict(kit.PALETTE)
pal.update(M.palette)
for mn in kit.MATS:
    m = bpy.data.materials[mn]
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    c = [((v / 255 + .055) / 1.055) ** 2.4 for v in pal[mn]["tint"]]
    p.inputs["Base Color"].default_value = (*c, 1)
    p.inputs["Roughness"].default_value = pal[mn]["rough"]
    p.inputs["Metallic"].default_value = pal[mn].get("metal", 0)
sc = bpy.context.scene
if getattr(M, "body", None):  # the wearer's own head and hands
    B = M.body
    me = bpy.data.meshes.new("skin")
    me.from_pydata([(y, -x, z) for x, y, z in B.v], [], [tuple(map(int, t)) for t in B.faces(["head", "neck*"])])
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    sk = bpy.data.materials.new("skin")
    sk.use_nodes = True
    sk.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.45, .26, .17, 1)
    me.materials.append(sk)
    sc.collection.objects.link(bpy.data.objects.new("skin", me))
w = bpy.data.worlds.new("w")
sc.world = w
w.use_nodes = True
env = w.node_tree.nodes.new("ShaderNodeTexEnvironment")
env.image = bpy.data.images.load("/home/user/work/hdri/hansaplatz_2k.hdr")
w.node_tree.links.new(env.outputs[0], w.node_tree.nodes["Background"].inputs[0])
sun = bpy.data.objects.new("s", bpy.data.lights.new("s", "SUN"))
sun.data.energy = 3
sun.rotation_euler = (math.radians(50), 0, math.radians(35))
sc.collection.objects.link(sun)
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
sc.collection.objects.link(cam)
sc.camera = cam
cam.data.type = "ORTHO"
yaws = [float(v) for v in (A[2] if len(A) > 2 else "0,90,180").split(",")]
zz, size = (float(A[3]), float(A[4])) if len(A) > 4 else (.95, 2.05)
cam.data.ortho_scale = size
sc.render.engine = "CYCLES"
sc.cycles.samples = 12
sc.cycles.use_denoising = True
sc.cycles.max_bounces = 3
sc.render.resolution_x, sc.render.resolution_y = (620, 1000) if len(A) <= 4 else (800, 800)
sc.view_settings.view_transform = "AgX"
from PIL import Image
im = []
for i, y in enumerate(yaws):
    a = math.radians(y - 90)
    d = Vector((math.cos(a), math.sin(a), 0.05))
    cam.location = Vector((0, -float(os.environ.get("Q_X", 0)), zz)) + d * 5
    cam.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
    sc.render.filepath = f"/tmp/q{os.getpid()}_{i}.png"
    bpy.ops.render.render(write_still=True)
    im.append(Image.open(sc.render.filepath).convert("RGB"))
W = sum(i.width for i in im)
o = Image.new("RGB", (W, im[0].height))
x = 0
for i in im:
    o.paste(i, (x, 0))
    x += i.width
o.save(A[1], quality=90)
print("LOOK", A[1], round(time.time() - t0, 1), "s")
