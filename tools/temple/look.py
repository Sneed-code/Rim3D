"""One picture of a few pieces of the kit, side by side on plain ground: python3 look.py <sheets> <out.exr> Name[:yaw] ... [--high 3] [--spp 48]"""
import argparse
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import scene  # noqa: E402


def main():
    a = argparse.ArgumentParser()
    a.add_argument("sheets"), a.add_argument("out"), a.add_argument("names", nargs="+")
    a.add_argument("--spp", type=int, default=40), a.add_argument("--size", default="1500x800"), a.add_argument("--eye", default=""), a.add_argument("--to", default=""), a.add_argument("--lens", type=float, default=35)
    a.add_argument("--side", type=float, default=-.35), a.add_argument("--check", action="store_true"), a.add_argument("--scans", default="/tmp/ph")
    q = a.parse_args()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    scene.statues.FOLDER[0] = q.scans
    x, tall, deep = 0.0, 0.0, 0.0
    for n in q.names:
        n, _, yaw = n.partition(":")
        me = scene.MAKERS[n]().mesh()
        o = bpy.data.objects.new(n, me)
        o.matrix_world = Matrix.Rotation(math.radians(float(yaw or 0)), 4, "Z")
        v = np.array([o.matrix_world @ p.co for p in me.vertices])
        o.matrix_world = Matrix.Translation((x - v[:, 0].min(), 0, 0)) @ o.matrix_world
        x += np.ptp(v[:, 0]) + .35
        tall, deep = max(tall, v[:, 2].max()), min(deep, v[:, 1].min())
        s.collection.objects.link(o)
        print(n, len(me.polygons), v.min(0).round(2), v.max(0).round(2))
    for m in list(bpy.data.materials):
        if m.name.startswith("GT_"):
            scene.stone(m, q.sheets)
            if q.check:
                scene.red_backs(m)
    bpy.ops.mesh.primitive_plane_add(size=80, location=(x / 2, 0, -.03))
    g = bpy.data.materials.new("ground")
    g.use_nodes = True
    next(n for n in g.node_tree.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"].default_value = (.10, .095, .085, 1)
    bpy.context.object.data.materials.append(g)
    W, H = (int(v) for v in q.size.split("x"))
    d = max(x / 2 / (18 / q.lens), tall / 2 / (18 / q.lens * H / W)) * 1.08
    mid = Vector((x / 2 - .17, deep, tall / 2))
    eye = Vector([float(v) for v in q.eye.split(",")]) if q.eye else mid + Vector((q.side * d, -d, max(1.7 - tall / 2, .12 * d)))
    to = Vector([float(v) for v in q.to.split(",")]) if q.to else mid
    k = bpy.data.lights.new("key", "AREA")
    k.energy, k.size, k.color = 110 * d * d, d * .35, (1, .90, .78)
    o = bpy.data.objects.new("key", k)
    o.location = mid + Vector((-.9 * d, -.8 * d, .9 * d))
    o.rotation_euler = (mid - o.location).to_track_quat("-Z", "Y").to_euler()
    s.collection.objects.link(o)
    w = bpy.data.worlds.new("w")
    s.world, w.use_nodes = w, True
    b = next(n for n in w.node_tree.nodes if n.type == "BACKGROUND")
    b.inputs[0].default_value, b.inputs[1].default_value = (.55, .68, .9, 1), 1.6
    c = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    s.collection.objects.link(c)
    s.camera, c.data.lens, c.data.clip_start = c, q.lens, .02
    c.location, c.rotation_euler = eye, (to - eye).to_track_quat("-Z", "Y").to_euler()
    s.render.engine, s.cycles.samples, s.cycles.use_denoising, s.cycles.max_bounces = "CYCLES", q.spp, True, 5
    s.render.resolution_x, s.render.resolution_y = W, H
    s.render.image_settings.file_format, s.render.image_settings.color_mode, s.render.image_settings.color_depth = "OPEN_EXR", "RGB", "16"
    s.render.filepath = q.out
    bpy.ops.render.render(write_still=True)


main()
