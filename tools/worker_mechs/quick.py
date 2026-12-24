"""A fast look at a machine's form before it is painted: blender -b --factory-startup -P quick.py -- <module> <out.jpg>"""
import importlib, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
from mathutils import Vector
import kit
mod, out = sys.argv[sys.argv.index("--") + 1:][:2]
views = sys.argv[sys.argv.index("--") + 3:] or ["34", "side", "front", "back"]
bpy.ops.wm.read_factory_settings(use_empty=True)
M = importlib.import_module(mod).build()
obs = M.finish()
print({n:sum(len(f.vertices)-2 for f in o.data.polygons) for n,o in obs.items() if not M.parts[n].like and len(o.data.polygons)>900})
print("TRIS", M.tris(), "PARTS", len(M.parts))
sc = bpy.context.scene
for m in kit.MATS:
    q = dict(kit.PALETTE[m]); q.update(getattr(M, "palette", {}).get(m, {}))
    bm = bpy.data.materials[m]; bm.use_nodes = True
    b = bm.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = [((c / 255) ** 2.2) for c in q["tint"]] + [1]
    b.inputs["Roughness"].default_value = q["rough"]; b.inputs["Metallic"].default_value = q.get("metal", 0)
    if q.get("emit"):
        b.inputs["Emission Color"].default_value = [((c / 255) ** 2.2) for c in q["emit"]] + [1]; b.inputs["Emission Strength"].default_value = 1
P = [o.matrix_world @ v.co for o in obs.values() for v in o.data.vertices]
lo = Vector([min(p[i] for p in P) for i in range(3)]); hi = Vector([max(p[i] for p in P) for i in range(3)])
print("BOUNDS", [round(v, 3) for v in lo], [round(v, 3) for v in hi])
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
e = w.node_tree.nodes.new("ShaderNodeTexEnvironment"); e.image = bpy.data.images.load("/home/user/work/hdri/abandoned_workshop_02.hdr")
w.node_tree.links.new(e.outputs[0], w.node_tree.nodes["Background"].inputs[0]); w.node_tree.nodes["Background"].inputs[1].default_value = 1.6
bpy.ops.mesh.primitive_plane_add(size=30)
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); sc.collection.objects.link(cam); sc.camera = cam; cam.data.lens = 60
sc.render.engine = "CYCLES"; sc.cycles.samples = 12; sc.cycles.use_denoising = True; sc.cycles.max_bounces = 4
H = hi.z - lo.z; c = Vector((0, (lo.y + hi.y) / 2 * .4, H * .5)); D = max(H, hi.y - lo.y, hi.x - lo.x) * 2.15
dirs = {"34": (.62, -.78, .22), "side": (1, 0, .08), "front": (0, -1, .08), "back": (-.6, .8, .3), "34r": (-.62, -.78, .22), "top": (.3, -.5, .9)}
sc.render.resolution_x = sc.render.resolution_y = 640
fs = []
for i, v in enumerate(views):
    cam.location = c + Vector(dirs[v]).normalized() * D
    cam.rotation_euler = (c - cam.location).to_track_quat("-Z", "Y").to_euler()
    f = f"/tmp/q_{mod}_{v}.png"; sc.render.filepath = f; bpy.ops.render.render(write_still=True); fs.append(f)
from PIL import Image
ims = [Image.open(f).convert("RGB") for f in fs]
W = Image.new("RGB", (640 * min(2, len(ims)), 640 * ((len(ims) + 1) // 2)))
for i, im in enumerate(ims): W.paste(im, (640 * (i % 2), 640 * (i // 2)))
W.save(out, quality=90)
