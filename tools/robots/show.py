"""Quick look at a machine: python -I? no: blender -b --factory-startup -P show.py -- <module> <out.png> [az el dist] (clay unless painted)."""
import sys, os, importlib, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
from mathutils import Vector
a = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
import kit
M = importlib.import_module(a[0]).build()
obs = M.finish()
print("TRIS", M.tris(), {n: sum(len(f.vertices) - 2 for f in o.data.polygons) for n, o in obs.items()})
col = {"armour": (.20, .21, .17), "frame": (.05, .055, .055), "steel": (.35, .34, .32), "gun": (.03, .03, .032), "rubber": (.02, .02, .02), "glass": (.01, .01, .02), "brass": (.6, .4, .12),
       "shell": (.42, .41, .38), "glow": (.2, .8, .9), "carbon": (.03, .03, .03), "soot": (.03, .025, .02), "chrome": (.7, .7, .7), "lamp": (.8, .8, .75), "alloy": (.45, .46, .48)}
for m in bpy.data.materials:
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*col.get(m.name, (.1, .1, .1)), 1)
    b.inputs["Metallic"].default_value = 1.0 if m.name in ("steel", "gun", "brass", "chrome", "alloy") else 0
    b.inputs["Roughness"].default_value = .45
for n, o in obs.items():
    if n[-1] in "123" and n.startswith("Track"):
        o.hide_render = True
sc = bpy.context.scene
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (.55, .6, .68, 1)
w.node_tree.nodes["Background"].inputs[1].default_value = .8
s = bpy.data.objects.new("s", bpy.data.lights.new("s", "SUN")); s.data.energy = 3.5; s.data.angle = .05; s.rotation_euler = (.7, .25, .6); sc.collection.objects.link(s)
bpy.ops.mesh.primitive_plane_add(size=40); bpy.context.object.data.materials.append(bpy.data.materials.new("fl"))
pts = [o.matrix_world @ Vector(c) for o in obs.values() for c in o.bound_box]
lo = Vector([min(p[i] for p in pts) for i in range(3)]); hi = Vector([max(p[i] for p in pts) for i in range(3)])
print("SIZE", [round(x, 3) for x in hi - lo], "LOW", round(lo.z, 3))
c = (lo + hi) / 2; rad = (hi - lo).length / 2
views = [tuple(map(float, v.split(","))) for v in a[2:]] or [(35, 18, 1), (215, 25, 1)]
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); sc.collection.objects.link(cam); sc.camera = cam; cam.data.lens = 60
sc.render.engine = "CYCLES"; sc.cycles.samples = 24; sc.cycles.use_denoising = True
sc.render.resolution_x, sc.render.resolution_y = 1100, 800
sc.view_settings.view_transform = "AgX"
for i, v in enumerate(views):
    az, el, z = v[:3]
    t = c if len(v) < 6 else Vector(v[3:6])
    d = rad * 3.3 / z
    aa, e = math.radians(az - 90), math.radians(el)
    cam.location = t + Vector((math.cos(aa) * math.cos(e), math.sin(aa) * math.cos(e), math.sin(e))) * d
    cam.rotation_euler = (t - cam.location).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = f"{a[1]}_{i}.png"
    bpy.ops.render.render(write_still=True)
