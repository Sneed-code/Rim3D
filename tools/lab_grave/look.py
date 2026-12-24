"""Finished GLBs side by side, textured, on a scanned floor: python3 look.py -- <hdr> <floor scan folder> <out.jpg> <view> <samples> <name.glb> ...
Views: eye (as a standing person sees it), near (as if held or bent over), low."""
import math
import os
import sys

import bpy
from mathutils import Vector

hdr, floor, out, view, spp = sys.argv[sys.argv.index("--") + 1:][:5]
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
x, hi, dy = 0.0, 0.0, 0.0
for f in sys.argv[sys.argv.index("--") + 6:]:
    old = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=f)
    new = [o for o in bpy.data.objects if o not in old]
    bpy.context.view_layer.update()
    P = [o.matrix_world @ v.co for o in new if o.type == "MESH" for v in o.data.vertices]
    lo, up = [[g(p[i] for p in P) for i in range(3)] for g in (min, max)]
    for o in new:
        if not o.parent:
            o.location.x += x - lo[0]
    x += (up[0] - lo[0]) * 1.10
    hi, dy = max(hi, up[2]), max(dy, up[1] - lo[1])
for m in bpy.data.materials:
    m.cycles.emission_sampling = "NONE"  # a glowing sheet on 60 000 triangles is no lamp: it only makes the render crawl
w = bpy.data.worlds.new("w")
sc.world = w
w.use_nodes = True
e = w.node_tree.nodes.new("ShaderNodeTexEnvironment")
e.image = bpy.data.images.load(hdr)
w.node_tree.links.new(e.outputs[0], w.node_tree.nodes["Background"].inputs[0])
unit = max(x, hi, dy)
bpy.ops.mesh.primitive_plane_add(size=60 * unit, location=(0, 0, -.001 * unit))
m = bpy.data.materials.new("floor")
m.use_nodes = True
nt = m.node_tree
tc, mp = nt.nodes.new("ShaderNodeTexCoord"), nt.nodes.new("ShaderNodeMapping")
mp.inputs["Scale"].default_value = (1 / max(.4, min(2, unit)),) * 3
nt.links.new(tc.outputs["Object"], mp.inputs[0])
n = os.path.basename(floor.rstrip("/"))
for k, to in (("Color", "Base Color"), ("Roughness", "Roughness")):
    t = nt.nodes.new("ShaderNodeTexImage")
    t.image = bpy.data.images.load(f"{floor}/{n}_2K-JPG_{k}.jpg")
    if k != "Color":
        t.image.colorspace_settings.name = "Non-Color"
    nt.links.new(mp.outputs[0], t.inputs[0])
    nt.links.new(t.outputs[0], nt.nodes["Principled BSDF"].inputs[to])
bpy.context.object.data.materials.append(m)
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
sc.collection.objects.link(cam)
sc.camera = cam
el, az, lens = {"eye": (.36, .35, 50), "near": (.45, .35, 60), "low": (.12, .3, 50), "back": (.36, 3.5, 50), "top": (1.0, .3, 50)}[view]
c = Vector((x / 2.1, 0, hi * .45))
d = Vector((math.sin(az) * math.cos(el), -math.cos(az) * math.cos(el), math.sin(el)))
W, H = 1200, int(1200 * min(.8, max(.42, (hi + dy * math.sin(el)) / x * 1.05)))
dist = max(x * 1.02, (hi + dy * .4) * W / H) / (36 / lens) + dy * .4
cam.data.lens = lens
cam.data.clip_start = .001
cam.location = c + d * dist
cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
sc.render.resolution_x, sc.render.resolution_y = W, H
sc.render.engine = "CYCLES"
sc.cycles.samples, sc.cycles.use_denoising, sc.cycles.max_bounces = int(spp), True, 6
sc.view_settings.view_transform = "AgX"
sc.render.image_settings.file_format = "JPEG"
sc.render.filepath = out
bpy.ops.render.render(write_still=True)
