"""The finished table in a plain colony room, by daylight: python3 look.py -- <MassageTable.glb> <hdr> <scans folder> <out folder> [views]
Views: far (about 5 m), eye (a standing person, 2.4 m), near (bent over it), low (the shelf)."""
import math
import os
import sys

import bpy
from mathutils import Vector

glb, hdr, tex, out = sys.argv[sys.argv.index("--") + 1:][:4]
views = sys.argv[sys.argv.index("--") + 5:] or ["far", "eye", "near", "low"]
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
bpy.ops.import_scene.gltf(filepath=glb)


def scan(name, asset, tile, tint=(1, 1, 1), turn=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b, tc, mp = nt.nodes["Principled BSDF"], nt.nodes.new("ShaderNodeTexCoord"), nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (1 / tile,) * 3
    mp.inputs["Rotation"].default_value = (0, 0, turn)
    nt.links.new(tc.outputs["Object"], mp.inputs[0])
    for k, to in (("Color", "Base Color"), ("Roughness", "Roughness"), ("NormalGL", "Normal")):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(f"{tex}/{asset}/{asset}_2K-JPG_{k}.jpg")
        t.projection, t.projection_blend = "BOX", .1
        nt.links.new(mp.outputs[0], t.inputs[0])
        o = t.outputs[0]
        if k != "Color":
            t.image.colorspace_settings.name = "Non-Color"
        else:
            x = nt.nodes.new("ShaderNodeMix")
            x.data_type, x.blend_type = "RGBA", "MULTIPLY"
            x.inputs[0].default_value = 1
            oi = nt.nodes.new("ShaderNodeObjectInfo")
            hs = nt.nodes.new("ShaderNodeHueSaturation")
            mr = nt.nodes.new("ShaderNodeMapRange")
            mr.inputs[3].default_value, mr.inputs[4].default_value = .75, 1.2
            nt.links.new(oi.outputs["Random"], mr.inputs[0])
            nt.links.new(mr.outputs[0], hs.inputs["Value"])
            nt.links.new(o, hs.inputs["Color"])
            nt.links.new(hs.outputs[0], x.inputs[6])
            x.inputs[7].default_value = (*tint, 1)
            o = x.outputs[2]
        if k == "NormalGL":
            n = nt.nodes.new("ShaderNodeNormalMap")
            nt.links.new(o, n.inputs["Color"])
            o = n.outputs[0]
        nt.links.new(o, b.inputs[to])
    return m


def slab(size, at, m, bevel=.004):
    bpy.ops.mesh.primitive_cube_add(size=1, location=at)
    o = bpy.context.object
    o.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    d = o.modifiers.new("b", "BEVEL")
    d.width, d.segments = bevel, 2
    o.data.materials.append(m)
    return o


W = 2.1  # half the room
floor, wall, trim = scan("floor", "Wood051", 1.1, (1.5, 1.25, 1.0)), scan("wall", "Concrete034", 1.8, (.62, .56, .48)), scan("trim", "Wood060", .8, (.7, .55, .45), math.pi / 2)
for k in range(31):
    o = slab((4.7 if k % 2 else 4.5, .137, .03), (.05 * (k % 3), -2.1 + .14 * k, -.0155), floor, .002)
slab((.12, 4.3, 2.7), (-W, 0, 1.35), wall)
for a, b, z0, z1 in ((-2.16, -.75, 0, 2.7), (.75, 2.16, 0, 2.7), (-.75, .75, 0, .95), (-.75, .75, 2.05, 2.7)):  # the back wall, a window in it
    slab((b - a, .12, z1 - z0), ((a + b) / 2, W, (z0 + z1) / 2), wall)
for x in (-.76, 0, .76):
    slab((.05, .15, 1.2), (x, W, 1.5), trim)
for z in (.94, 1.5, 2.06):
    slab((1.57, .16 if z != 1.5 else .05, .05), (0, W, z), trim)
slab((.02, 4.2, .14), (-W + .07, 0, .07), trim)
slab((4.2, .02, .14), (0, W - .07, .07), trim)
for y in (-1.4, 0, 1.4):
    slab((.13, .14, 2.7), (-W + .07, y, 1.35), trim)
slab((4.4, 4.4, .1), (0, 0, 2.75), trim)
w = sc.world = bpy.data.worlds.new("w")
w.use_nodes = True
e = w.node_tree.nodes.new("ShaderNodeTexEnvironment")
e.image = bpy.data.images.load(hdr)
w.node_tree.links.new(e.outputs[0], w.node_tree.nodes["Background"].inputs[0])
w.node_tree.nodes["Background"].inputs[1].default_value = 1.1
for at, size, power, col in (((.2, 1.95, 1.6), 1.4, 60, (.86, .93, 1)), ((2.6, -2.6, 2.3), 1.6, 45, (1, .93, .84))):
    la = bpy.data.objects.new("l", bpy.data.lights.new("l", "AREA"))
    la.data.size, la.data.energy, la.data.color, la.location = size, power, col, at
    la.rotation_euler = (Vector((0, 0, .6)) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    sc.collection.objects.link(la)
cam = sc.camera = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
sc.collection.objects.link(cam)
cam.data.clip_start = .02
sc.render.engine = "CYCLES"
sc.cycles.samples, sc.cycles.use_denoising, sc.cycles.max_bounces = int(os.environ.get("SAMPLES", 48)), True, 5
sc.view_settings.look = "AgX - Medium High Contrast"
sc.render.image_settings.file_format, sc.render.image_settings.quality = "JPEG", 92
sc.render.resolution_x = int(os.environ.get("WIDE", 1600))
sc.render.resolution_y = sc.render.resolution_x * 2 // 3
for v in views:
    at, to, lens = {"far": ((3.7, -3.4, 1.62), (-.25, .1, .75), 33), "eye": ((1.75, -1.75, 1.60), (0, -.02, .50), 30), "near": ((.72, -.98, 1.12), (-.02, -.42, .66), 38),
                    "low": ((1.45, .15, .62), (0, .0, .38), 33)}[v]
    cam.location, cam.data.lens = at, lens
    cam.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = f"{out}/table_{v}.jpg"
    bpy.ops.render.render(write_still=True)
