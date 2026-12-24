"""A fast grey-and-tint look at forms before painting: blender -b --factory-startup -P quick.py -- <hdr> <out.jpg> <view> <module:function(args)> ..."""
import importlib, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
from lab import kit, Vector, T
hdr, out, view = sys.argv[sys.argv.index("--") + 1:][:3]
specs = sys.argv[sys.argv.index("--") + 4:]
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
x, wide, hi = 0.0, [], 0
for s in specs:
    mod, call = s.split(":", 1)
    M = eval("m." + call, {"m": importlib.import_module(mod)})
    obs = M.finish()
    P = [v.co for o in obs.values() for v in o.data.vertices]
    lo, up = [[f(p[i] for p in P) for i in range(3)] for f in (min, max)]
    rad = max((p.x ** 2 + p.y ** 2) ** .5 for p in P)
    print("MODEL", M.name, M.tris(), "tris", [round(v, 3) for v in lo], [round(v, 3) for v in up], "radius", round(rad, 3), flush=True)
    for o in obs.values():
        o.location.x += x - lo[0]
        o.name = M.name + "_" + o.name
    x += up[0] - lo[0] + .12 * max(up[0] - lo[0], .05); hi = max(hi, up[2])
for m in kit.MATS:
    q = kit.PALETTE[m]; bm = bpy.data.materials.get(m)
    if not bm: continue
    bm.use_nodes = True; b = bm.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = [((c / 255) ** 2.2) for c in q.get("tint", (90, 74, 58))] + [1]
    b.inputs["Roughness"].default_value = q["rough"]; b.inputs["Metallic"].default_value = q.get("metal", 0)
    if q.get("emit"):
        b.inputs["Emission Color"].default_value = [((c / 255) ** 2.2) for c in q["emit"]] + [1]; b.inputs["Emission Strength"].default_value = 1
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
e = w.node_tree.nodes.new("ShaderNodeTexEnvironment"); e.image = bpy.data.images.load(hdr)
w.node_tree.links.new(e.outputs[0], w.node_tree.nodes["Background"].inputs[0]); w.node_tree.nodes["Background"].inputs[1].default_value = .9
s = bpy.data.objects.new("s", bpy.data.lights.new("s", "SUN")); s.data.energy = 2.5; s.rotation_euler = (.8, .1, .6); sc.collection.objects.link(s)
bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, -.002))
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = "ORTHO"
el, az = {"front": (.10, 0), "34": (.35, .6), "side": (.1, 1.2), "top": (1.1, .2), "back": (.3, 3.4)}[view]
c = Vector((x / 2, 0, hi / 2)); d = Vector((math.sin(az) * math.cos(el), -math.cos(az) * math.cos(el), math.sin(el)))
cam.location = c + d * 12; cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
W = x * max(abs(math.cos(az)), .5) * 1.04; Hh = hi * 1.12 + 1.0 * math.sin(el) * (.4 if hi < 1.3 else 1)
if hi < .4: Hh = hi * 1.3 + math.sin(el) * .3
cam.data.ortho_scale = max(W, Hh)
sc.render.resolution_x = 1500; sc.render.resolution_y = int(1500 * min(1.2, max(.3, Hh / W)))
sc.render.engine = "CYCLES"; sc.cycles.samples = 14; sc.cycles.use_denoising = True; sc.cycles.max_bounces = 3
sc.render.image_settings.file_format = "JPEG"; sc.render.filepath = out
bpy.ops.render.render(write_still=True)
