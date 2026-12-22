"""Quick pictures of finished GLBs, front and back side by side, to look for something on many models at once:
python3 turntable.py -- <out folder> <samples> <glb>..."""
import math
import os
import sys

import bpy
import mathutils

out, spp = sys.argv[sys.argv.index("--") + 1:][:2]
for path in sys.argv[sys.argv.index("--") + 3:]:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=path)
    sc = bpy.context.scene
    bpy.context.view_layer.update()
    pts = [o.matrix_world @ mathutils.Vector(c) for o in bpy.data.objects if o.type == "MESH" for c in o.bound_box]
    lo = mathutils.Vector([min(p[i] for p in pts) for i in range(3)])
    hi = mathutils.Vector([max(p[i] for p in pts) for i in range(3)])
    mid, r = (lo + hi) / 2, (hi - lo).length / 2
    for m in bpy.data.materials:
        m.cycles.emission_sampling = "NONE"
    w = sc.world = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (.62, .66, .7, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = .75
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.data.angle = 2.2, .2
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.lens = 60
    for o in (sun, cam):
        sc.collection.objects.link(o)
    sc.camera = cam
    sc.render.engine = "CYCLES"
    sc.cycles.samples, sc.cycles.use_denoising, sc.cycles.max_bounces = int(spp), True, 4
    sc.render.resolution_x, sc.render.resolution_y = 640, 560
    sc.render.image_settings.file_format = "JPEG"
    sc.render.use_persistent_data = True
    for side, deg in (("a", -62), ("b", 118)):
        a = math.radians(deg)
        d = mathutils.Vector((math.cos(a), math.sin(a), .38)).normalized()
        cam.location = mid + d * r * 3.6
        cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
        sun.rotation_euler = (mathutils.Vector((-math.cos(a + .6), -math.sin(a + .6), -1.1))).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(out, f"{os.path.basename(path)[:-4]}_{side}.jpg")
        bpy.ops.render.render(write_still=True)
