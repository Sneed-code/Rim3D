"""Side views of a long thing in flat tints, for shape checks: blender -b --factory-startup -P side.py -- <module> <out.jpg> <x middle> <size>"""
import importlib, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
from mathutils import Vector
A = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
M = importlib.import_module(A[0]).build()
import kit
M.finish()
print("BUILT", M.name, M.tris())
pal = dict(kit.PALETTE); pal.update(M.palette)
for mn in kit.MATS:
    m = bpy.data.materials[mn]; m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*[((v / 255 + .055) / 1.055) ** 2.4 for v in pal[mn]["tint"]], 1)
    p.inputs["Roughness"].default_value = pal[mn]["rough"]; p.inputs["Metallic"].default_value = pal[mn].get("metal", 0)
sc = bpy.context.scene
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
env = w.node_tree.nodes.new("ShaderNodeTexEnvironment"); env.image = bpy.data.images.load("/home/user/work/hdri/hansaplatz_2k.hdr")
w.node_tree.links.new(env.outputs[0], w.node_tree.nodes["Background"].inputs[0])
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = "ORTHO"; cam.data.ortho_scale = float(A[3])
sc.render.engine = "CYCLES"; sc.cycles.samples = 16; sc.cycles.use_denoising = True; sc.cycles.max_bounces = 3
sc.render.resolution_x, sc.render.resolution_y = 1600, 420
sc.view_settings.view_transform = "AgX"
from PIL import Image
im = []
for i, d in enumerate((Vector((1, 0, .15)), Vector((-1, -.35, .5)))):
    c = Vector((0, -float(A[2]), 0))
    d.normalize()
    cam.location = c + d * 3; cam.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
    sc.render.filepath = f"/tmp/s{os.getpid()}_{i}.png"; bpy.ops.render.render(write_still=True); im.append(Image.open(sc.render.filepath).convert("RGB"))
o = Image.new("RGB", (1600, 840)); o.paste(im[0], (0, 0)); o.paste(im[1], (0, 420)); o.save(A[1], quality=90)
