"""Pictures of the Onlooker on plain ground: its shape and paint as sculpted, before anything is made light for the game.

  python3 tools/monsters/show_onlooker.py <shape.npz> <out.jpg> <WxH> <samples> [--clay] [--coat plum] [--man] "eye;look;lens" ..."""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(HERE, "../party_line"))
import look  # noqa: E402
from flesh import N  # noqa: E402

SCANS = os.environ.get("SCANS", "/root/work/scans")


def mesh(name, p, f, mat, marks=None, up=0.0):
    me = bpy.data.meshes.new(name)
    f, p = np.asarray(f), np.asarray(p, np.float32) + (0, 0, up)
    count = (f >= 0).sum(1)
    me.vertices.add(len(p)), me.loops.add(int(count.sum())), me.polygons.add(len(f))
    me.vertices.foreach_set("co", p.astype(np.float32).ravel())
    me.loops.foreach_set("vertex_index", f[f >= 0].astype(np.int32))
    me.polygons.foreach_set("loop_start", np.r_[0, np.cumsum(count)[:-1]].astype(np.int32))
    me.update(calc_edges=True)
    me.polygons.foreach_set("use_smooth", np.ones(len(f), bool))
    for k, v in (marks or {}).items():
        me.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", np.asarray(v, np.float32))
    me.materials.append(mat)
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    return o


def plain(name, col, rough=0.6):
    m = N(name)
    return m.set(Base_Color=(*col, 1), Roughness=rough)


def light(kind, at, to, power, color, size):
    d = bpy.data.lights.new(kind, kind)
    d.energy, d.color = power, color
    if kind == "AREA":
        d.size = size
    elif kind == "SUN":
        d.angle = size
    o = bpy.data.objects.new(kind, d)
    bpy.context.scene.collection.objects.link(o)
    o.location, o.rotation_euler = at, (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()


def stage(power=1.0):
    """Plain grey ground, a dull sky and one low sun, so wet skin has something to shine with."""
    s = bpy.context.scene
    g = N("ground")
    g.set(Base_Color=g.ramp(g.noise(1.3, 6, 0.7), (0.3, (0.125, 0.122, 0.118)), (0.7, (0.165, 0.160, 0.155))), Roughness=0.95, Normal=g.bump(g.noise(9, 6, 0.7), 0.01, 0.25))
    mesh("floor", np.array([(-40, -40, 0), (40, -40, 0), (40, 40, 0), (-40, 40, 0)], float), np.array([(0, 1, 2, 3)]), g.m)
    w = bpy.data.worlds.new("w")
    s.world = w
    w.use_nodes = True
    t = w.node_tree
    bg = next(n for n in t.nodes if n.type == "BACKGROUND")
    e = t.nodes.new("ShaderNodeTexEnvironment")
    e.image = bpy.data.images.load(f"{SCANS}/h/sky.hdr")
    seen, pick = t.nodes.new("ShaderNodeLightPath"), t.nodes.new("ShaderNodeMix")                     # it lights and shines; the eye sees plain grey
    pick.data_type = "RGBA"
    pick.inputs[7].default_value = (0.16, 0.165, 0.17, 1)
    t.links.new(seen.outputs["Is Camera Ray"], pick.inputs[0]), t.links.new(e.outputs[0], pick.inputs[6]), t.links.new(pick.outputs[2], bg.inputs[0])
    bg.inputs[1].default_value = 0.55 * power
    light("AREA", (3.0, -2.2, 4.2), (0, -0.2, 1.2), 330 * power, (1.0, 0.87, 0.70), 1.1)
    light("AREA", (-3.4, 2.4, 3.2), (0, 0, 1.2), 300 * power, (0.62, 0.78, 1.0), 1.4)


def person(x, y, h=1.78):
    """A stand-in for size only."""
    m = plain("person", (0.20, 0.21, 0.23), 0.8)
    balls = bpy.data.metaballs.new("person")
    balls.resolution = balls.render_resolution = 0.02
    for way in (-1, 1):                                                                                                # legs, arms
        lines = (((0.10, 0.03), (0.095, 0.50), 0.075), ((0.095, 0.50), (0.075, 0.92), 0.10), ((0.20, 1.42), (0.27, 1.12), 0.058), ((0.27, 1.12), (0.27, 0.82), 0.05))
        for a, b, r in lines:
            for k in np.linspace(0, 1, 12):
                e = balls.elements.new()
                e.co, e.radius = (way * (a[0] + (b[0] - a[0]) * k), 0, a[1] + (b[1] - a[1]) * k), r * 1.45
    for z, r, wide in ((0.95, 0.14, 0.06), (1.08, 0.13, 0.05), (1.22, 0.135, 0.07), (1.36, 0.135, 0.09), (1.50, 0.06, 0), (1.60, 0.105, 0), (1.67, 0.105, 0)):
        for x_ in (-wide, 0, wide):
            e = balls.elements.new()
            e.co, e.radius = (x_, 0, z), r * 1.35
    o = bpy.data.objects.new("person", balls)
    bpy.context.scene.collection.objects.link(o)
    o.location, o.scale = (x, y, 0), (h / 1.78,) * 3
    balls.materials.append(m)


def camera(eye, to, lens):
    s = bpy.context.scene
    if s.camera is None:
        s.camera = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
        s.collection.objects.link(s.camera)
    c = s.camera
    c.data.lens, c.data.clip_start = lens, 0.02
    c.location, c.rotation_euler = eye, (Vector(to) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()


def setup(size, samples, exposure=0.0):
    s = bpy.context.scene
    r = s.render
    r.engine, s.cycles.samples, s.cycles.use_denoising = "CYCLES", samples, True
    s.cycles.use_adaptive_sampling, s.cycles.adaptive_threshold, s.cycles.max_bounces = True, 0.04, 5
    s.cycles.caustics_reflective = s.cycles.caustics_refractive = False
    r.use_persistent_data = True
    r.resolution_x, r.resolution_y = map(int, size.split("x"))
    s.view_settings.view_transform, s.view_settings.look, s.view_settings.exposure = "AgX", "AgX - Medium High Contrast", exposure
    r.image_settings.file_format, r.image_settings.quality = "JPEG", 93


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    coat = next((a.split("=")[1] for a in sys.argv if a.startswith("--coat=")), "plum")
    shape, out, size, samples, *views = args
    bpy.ops.wm.read_factory_settings(use_empty=True)
    clay, up = "--clay" in sys.argv, 0.55
    g = np.load(shape)
    marks = {k: g[k] for k in g.files if k.startswith("M_")}
    mesh("skin", g["P"], g["F"], plain("clay", (0.42, 0.39, 0.36), 0.5) if clay else look.onlooker(coat), marks, up)
    for k in map(str, g["kinds"]):
        mat = plain(k, (0.6, 0.5, 0.35)) if clay and k != "eye" else look.eye(coat) if k == "eye" else look.hard(k)
        mesh(k, g[f"H_{k}_P"], g[f"H_{k}_F"], mat, {m[len(f"H_{k}_"):]: g[m] for m in g.files if m.startswith(f"H_{k}_M_")}, up)
    stage()
    if "--man" in sys.argv:
        person(-1.75, 0.3)
    setup(size, int(samples))
    for i, v in enumerate(views):
        eye, to, lens = v.split(";")
        camera(eval(eye), eval(to), float(lens))
        bpy.context.scene.render.filepath = out if len(views) == 1 else out.replace(".jpg", f"_{i}.jpg")
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
