"""Power line kit: quick pictures of single pieces, with a person beside them for size (Blender).

    blender -b --factory-startup -P tools/powerlines/look.py -- <textures> <sources> <out folder> <width> <samples> <piece:view> [...]

view: whole, near (about 10 m or 3 m for a fitting), close (about 2 m or 0.6 m), top, back. `scene.py` makes the pictures of a whole line.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit  # noqa: E402

VIEWS = {
    "PowerPost": {"whole": ((2.6, -7.0, 1.7), (0, 0, 2.35), 38), "close": ((.9, -1.9, 1.7), (0, 0, 1.35), 32), "top": ((.9, -1.7, 4.0), (0, 0, 4.15), 38),
                  "back": ((-1.4, 2.2, 1.7), (0, 0, 1.7), 28)},
    "UtilityPole": {"whole": ((5, -13.5, 1.7), (0, 0, 4.7), 36), "close": ((1.1, -2.2, 1.7), (0, 0, 1.45), 30), "top": ((2.2, -4.2, 7.4), (0, 0, 7.6), 36),
                    "back": ((-1.6, 2.6, 1.7), (0, 0, 1.6), 28)},
    "PowerPylon": {"whole": ((9, -25, 1.7), (0, 0, 8.9), 34), "close": ((2.6, -3.4, 1.7), (0, 0, 1.1), 28), "top": ((4.2, -5.4, 13.2), (.9, 0, 14.4), 34),
                   "back": ((-2.6, 4.6, 1.7), (0, 0, 2.2), 28)},
}


def stage(src, threads=0):
    sc = bpy.context.scene
    w = bpy.data.worlds.new("Sky")
    sc.world = w
    w.use_nodes = True
    nt = w.node_tree
    env = nt.nodes.new("ShaderNodeTexEnvironment")
    env.image = bpy.data.images.load(f"{src}/hdr/citrus_orchard_road_puresky.hdr")
    nt.links.new(env.outputs[0], nt.nodes["Background"].inputs[0])
    su = bpy.data.lights.new("Sun", "SUN")
    su.energy, su.angle, su.color = 4.5, math.radians(.6), (1, .9, .76)
    q = bpy.data.objects.new("Sun", su)
    q.rotation_euler = (math.radians(50), 0, math.radians(38))
    sc.collection.objects.link(q)
    sc.render.engine = "CYCLES"
    c = sc.cycles
    c.device, c.use_denoising, c.denoiser = "CPU", True, "OPENIMAGEDENOISE"
    c.use_adaptive_sampling, c.adaptive_threshold = True, .04
    c.max_bounces, c.diffuse_bounces, c.glossy_bounces, c.transparent_max_bounces = 5, 2, 3, 12
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.view_settings.exposure = -.25
    sc.render.use_persistent_data = True
    return sc


def ground(src, size=60):
    me = bpy.data.meshes.new("Ground")
    s = size / 2
    me.from_pydata([(-s, -s, 0), (s, -s, 0), (s, s, 0), (-s, s, 0)], [], [(0, 1, 2, 3)])
    uv = me.uv_layers.new()
    for l in me.loops:
        c = me.vertices[l.vertex_index].co
        uv.data[l.index].uv = (c.x / 2, c.y / 2)
    m = bpy.data.materials.new("Ground")
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    for k, inp in (("diff", "Base Color"), ("rough", "Roughness")):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(f"{src}/ph/brown_mud_leaves_01/{k}.jpg", check_existing=True)
        if k != "diff":
            t.image.colorspace_settings.name = "Non-Color"
        nt.links.new(t.outputs[0], b.inputs[inp])
    me.materials.append(m)
    o = bpy.data.objects.new("Ground", me)
    bpy.context.scene.collection.objects.link(o)


def shoot(sc, cam, view, path):
    p, t, lens = view
    cam.location = p
    cam.rotation_euler = (Vector(t) - Vector(p)).to_track_quat("-Z", "Y").to_euler()
    cam.data.lens = lens
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)
    print("SHOT", path, flush=True)


def main():
    a = sys.argv[sys.argv.index("--") + 1:]
    tex, src, out, width, samples = a[0], a[1], a[2], int(a[3]), int(a[4])
    kit.rflib.TEX, kit.SRC = tex, src
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = stage(src)
    ground(src)
    sc.cycles.samples = samples
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    made = {}
    for job in a[5:]:
        name, view = job.split(":")
        if name not in made:
            made[name] = kit.KIT[name]().build()[""]
            print("PIECE", name, sum(len(f.vertices) - 2 for f in made[name].data.polygons), [round(v, 2) for v in made[name].dimensions], flush=True)
            if name not in VIEWS:
                made[name].location = (0, 0, 1.6)
        for n, o in made.items():
            o.hide_render = n != name
        tall = view in ("whole",)
        sc.render.resolution_x, sc.render.resolution_y = (int(width * .72), width) if tall else (width, int(width * .75))
        v = VIEWS.get(name, {"near": ((.5, -1.1, 1.75), (.1, 0, 1.58), 40), "whole": ((.5, -1.1, 1.75), (.1, 0, 1.5), 40),
                             "close": ((.25, -.5, 1.7), (.05, 0, 1.6), 40)})[view]
        shoot(sc, cam, v, f"{out}/{name}_{view}.png")


if __name__ == "__main__":
    main()
