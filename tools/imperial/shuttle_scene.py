"""Preview pictures of the Concord's shuttle.

    python3 tools/imperial/shuttle_scene.py <sheets> <out.jpg> [--fit Lander|Envoy|Cargo] [--view quarter|...] [--ramp 1] [--hover 1] [--gear 1] [--up 0]
        [--w 1200] [--spp 16] [--clay] [--only Piece] [--site <folder of get_site.py>] [--suits <v4wpke models/concord>] [--fire]
"""
import argparse
import math
import os
import sys
import time

import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import scene as imp  # noqa: E402
import shuttle  # noqa: E402
from islib import R, S, T  # noqa: E402

imp.LIT["IS_Lit"] = ((1.0, .60, .27), 4.0)
VIEWS = {  # eye, target, lens angle across
    "quarter": ((11.5, -14.5, 2.1), (0, -.4, 2.15), 52), "person": ((6.2, -11.0, 1.65), (.2, -3.4, 2.25), 62), "side": ((19, -.2, 2.2), (0, -.2, 2.3), 48), "rear": ((9.0, 14.5, 2.0), (0, 1.5, 2.0), 55),
    "ramp": ((1.9, 11.2, 1.7), (0, 2.5, 1.95), 55), "top": ((10, -10, 13), (0, 0, 2), 50), "front": ((0, -15, 1.7), (0, 0, 2.4), 40), "glass": ((3.6, -8.6, 2.5), (.2, -4.7, 2.9), 48), "cabin": ((.55, 4.6, 2.55), (-.1, -2.0, 1.95), 78),
    "cockpit": ((0, -2.75, 2.75), (0, -6, 2.05), 84), "pod": ((7.2, 5.4, 1.8), (3.0, 2.8, 2.6), 46), "under": ((6, -8, .5), (0, -1, 1.6), 60), "hullside": ((5.2, -3.9, 1.75), (2.0, -1.2, 2.35), 58)}


def mats(tex):
    if not bpy.data.materials.get("IS_Rubber"):
        pass
    r = bpy.data.materials.get("IS_Rubber")
    g = bpy.data.materials.get("IS_GlassClear")
    for m, n in ((r, "FLAME_rubber"), (g, "FLAME_glass")):                                # keep the imperial material maker off these two
        if m:
            m.name = n
    imp.materials(tex)
    if r:
        r.name = "IS_Rubber"
        r.use_nodes = True
        b = r.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value, b.inputs["Roughness"].default_value = (.022, .021, .020, 1), .62
    if g:
        g.name = "IS_GlassClear"
        clear(g)


def clear(m):
    """Curved glass one sees through: clean in the middle, dusty towards the frame, a faint green of thickness, wiped arcs."""
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    N, K = t.nodes.new, t.links.new
    o, mx, tr, gl, mx2, du = N("ShaderNodeOutputMaterial"), N("ShaderNodeMixShader"), N("ShaderNodeBsdfTransparent"), N("ShaderNodeBsdfGlossy"), N("ShaderNodeMixShader"), N("ShaderNodeBsdfDiffuse")
    fr = N("ShaderNodeFresnel")
    fr.inputs[0].default_value = 1.5
    tr.inputs[0].default_value = (.80, .87, .85, 1)
    gl.inputs[0].default_value = (1, 1, 1, 1)
    du.inputs[0].default_value = (.36, .33, .28, 1)
    look, sp = N("ShaderNodeVertexColor"), N("ShaderNodeSeparateColor")
    look.layer_name = "Look"
    K(look.outputs[0], sp.inputs[0])
    nz, g, mr = N("ShaderNodeTexNoise"), N("ShaderNodeNewGeometry"), N("ShaderNodeMath")
    nz.inputs["Scale"].default_value, nz.inputs["Detail"].default_value, nz.inputs["Roughness"].default_value = 9, 9, .72
    K(g.outputs["Position"], nz.inputs["Vector"])

    def mth(op, a, b, c=None, cl=False):
        n = N("ShaderNodeMath")
        n.operation, n.use_clamp = op, cl
        for i, v in enumerate((a, b, c)):
            if v is None:
                continue
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                K(v, n.inputs[i])
        return n.outputs[0]

    n1 = mth("MULTIPLY_ADD", nz.outputs[0], 2.6, -.85, True)
    dirt = mth("MULTIPLY", mth("MULTIPLY_ADD", mth("POWER", sp.outputs[2], 1.3), .55, .035), n1, None, True)
    K(mth("MULTIPLY_ADD", n1, .10, .015), gl.inputs["Roughness"])
    K(fr.outputs[0], mx.inputs[0])
    K(tr.outputs[0], mx.inputs[1])
    K(gl.outputs[0], mx.inputs[2])
    K(dirt, mx2.inputs[0])
    K(mx.outputs[0], mx2.inputs[1])
    K(du.outputs[0], mx2.inputs[2])
    K(mx2.outputs[0], o.inputs[0])


def piece(n):
    if n not in imp.CACHE:
        k = shuttle.PIECES[n]()
        imp.CACHE[n] = (k.mesh(), k.tris())
    return imp.CACHE[n]


def craft(at, fit, **pose):
    for n, m in shuttle.layout(fit, **pose):
        imp.put(piece(n)[0], at @ m, "CS_" + n)


def lamps(at, watts=26):
    """The cabin's and cockpit's own lamps."""
    for p, w, s, col in [((x, shuttle.FRONT + .75 + i * 1.32, shuttle.CEIL - .07), watts, (.1, .7), (1, .78, .52)) for x in (-1.12, 1.12) for i in (0, 1, 2, 3, 4)] + [((0, -5.0, 2.55), 9, (1.4, .2), (.45, .75, 1)), ((0, -3.6, 3.75), 10, (.5, .3), (1, .75, .5))]:
        l = bpy.data.lights.new("L", "AREA")
        l.shape, l.size, l.size_y, l.energy, l.color = "RECTANGLE", *s, w, col
        o = bpy.data.objects.new("L", l)
        o.matrix_world = at @ T(*p)
        o.visible_camera = False
        bpy.context.scene.collection.objects.link(o)


def main():
    a = argparse.ArgumentParser()
    a.add_argument("tex")
    a.add_argument("out")
    a.add_argument("--fit", default="Lander")
    a.add_argument("--view", default="quarter")
    a.add_argument("--w", type=int, default=1200)
    a.add_argument("--spp", type=int, default=16)
    for n, v in (("ramp", 1), ("hover", 1), ("gear", 1), ("up", 0)):
        a.add_argument("--" + n, type=float, default=v)
    a.add_argument("--clay", action="store_true")
    a.add_argument("--only")
    a = a.parse_args()
    t0 = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    at = T(0, 0, a.up)
    if a.only:
        imp.put(piece(a.only)[0], T())
    else:
        craft(at, a.fit, ramp=a.ramp, hover=a.hover, gear=a.gear)
        lamps(at)
    tri = {n: c[1] for n, c in imp.CACHE.items()}
    print("triangles", sum(tri.values()), tri, "built in", round(time.time() - t0), "s", flush=True)
    if a.clay:
        for m in bpy.data.materials:
            m.use_nodes = True
            v = {"IS_Dark": .10, "IS_White": .6, "IS_Grey": .3, "IS_Rubber": .03, "IS_Gold": .45}.get(m.name, .3)
            b = m.node_tree.nodes["Principled BSDF"]
            b.inputs["Base Color"].default_value = (v, v, v, 1)
            if m.name == "IS_GlassClear":
                clear(m)
    else:
        mats(a.tex)
    su = bpy.data.lights.new("sun", "SUN")
    su.energy, su.angle, su.color = 4.4, .009, (1, .93, .82)
    so = bpy.data.objects.new("sun", su)
    so.rotation_euler = Vector((.62, -.42, .66)).to_track_quat("Z", "Y").to_euler()
    sc.collection.objects.link(so)
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    bg = w.node_tree.nodes.get("Background")
    bg.inputs[0].default_value, bg.inputs[1].default_value = (.42, .50, .60, 1), .8
    bpy.ops.mesh.primitive_plane_add(size=400)
    gm = bpy.data.materials.new("FLAME_ground")
    gm.use_nodes = True
    gm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.16, .15, .12, 1)
    bpy.context.object.data.materials.append(gm)
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    p, q, f = VIEWS[a.view]
    if a.only:
        bb = [o.matrix_world @ Vector(c) for o in sc.objects if o.name.startswith("x") for c in o.bound_box]
        lo, hi = Vector(map(min, zip(*bb))), Vector(map(max, zip(*bb)))
        q, f = (lo + hi) / 2, 40
        p = q + Vector((.6, -.9, .45)).normalized() * (hi - lo).length * 1.45
        bpy.data.objects["Plane"].location.z = lo.z - .01
    cam.location = p
    cam.rotation_euler = (Vector(p) - Vector(q)).to_track_quat("Z", "Y").to_euler()
    cam.data.angle = math.radians(f)
    cam.data.clip_start = .02
    shoot(sc, a.out, a.w, a.spp)
    print("done", round(time.time() - t0), "s", flush=True)


def shoot(sc, out, w, spp, ratio=9 / 16):
    r, c = sc.render, sc.cycles
    r.engine = "CYCLES"
    c.device, c.samples, c.use_denoising, c.denoiser = "CPU", spp, True, "OPENIMAGEDENOISE"
    c.use_adaptive_sampling, c.adaptive_threshold = True, .04
    c.max_bounces, c.diffuse_bounces, c.glossy_bounces, c.transparent_max_bounces = 6, 2, 3, 16
    c.sample_clamp_indirect = 4
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    r.resolution_x, r.resolution_y = w, int(w * ratio)
    r.image_settings.file_format, r.image_settings.quality = "JPEG", 93
    r.filepath = out
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
