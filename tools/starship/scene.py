"""Preview pictures of the colony starship (Cycles).

    python3 tools/starship/scene.py <sheets> <out.png> [--view side|quarter|...] [--w 1000] [--spp 16] [--only piece] [--clay]
"""
import argparse
import math
import os
import sys
import time

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hull  # noqa: E402
sys.path.insert(1, os.path.join(HERE, "..", "imperial"))
import importlib.util  # noqa: E402

_s = importlib.util.spec_from_file_location("imperial_scene", os.path.join(HERE, "..", "imperial", "scene.py"))
imp = importlib.util.module_from_spec(_s)
_s.loader.exec_module(imp)
imp.ship = hull                                                                          # its piece() and gun() now make our pieces
imp.LIT["IS_Void"] = ((.22, .36, 1.0), 1.6)
imp.LIT["IS_Lit"] = ((1.0, .62, .28), 5.0)


def sheets(tex):
    """The imperial materials on our sheets, with the calmer wear sheet."""
    imp.materials(tex)
    new = bpy.data.images.load(f"{tex}/SS_Wear.png")
    new.colorspace_settings.name = "Non-Color"
    for m in bpy.data.materials:
        for n in m.node_tree.nodes if m.node_tree else ():
            if n.type == "TEX_IMAGE" and n.image and n.image.name.startswith("IS_Wear"):
                n.image = new


R, S, T = hull.R, hull.S, hull.T

VIEWS = {  # eye, target, lens angle across
    "quarter": ((38, -22, 15), (0, 31, 6.2), 52), "side": ((104, 34, 9), (0, 35, 7.2), 42), "low": ((19, -13, 1.7), (0, 24, 8), 66),
    "rear": ((30, 98, 9), (1, 50, 6.5), 52), "ramp": ((9, 84, 1.7), (0, 58, 6), 60), "top": ((40, 0, 48), (0, 35, 5), 58), "front": ((3, -34, 4), (0, 20, 7), 50),
    "bridge": ((13, -5, 10.5), (0, 8.5, 8.6), 48), "drive": ((24, 36, 12), (4, 47, 7.8), 52), "engine": ((27, 76, 6), (9, 56, 7.4), 48), "door": ((22, 24, 5), (6, 28.5, 7), 58)}


def glass(clay=False):
    """The bridge panes: thin, a little dirty, one sees the consoles behind them."""
    m = bpy.data.materials.get("IS_Glass")
    if not m or clay:
        return
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    N, K = t.nodes.new, t.links.new
    o, mx, tr, gl, lw = N("ShaderNodeOutputMaterial"), N("ShaderNodeMixShader"), N("ShaderNodeBsdfTransparent"), N("ShaderNodeBsdfPrincipled"), N("ShaderNodeLayerWeight")
    nz, g, r, mm = N("ShaderNodeTexNoise"), N("ShaderNodeNewGeometry"), N("ShaderNodeMapRange"), N("ShaderNodeMath")
    tr.inputs[0].default_value = (.50, .58, .56, 1)
    gl.inputs["Base Color"].default_value = (.03, .035, .035, 1)
    gl.inputs["Roughness"].default_value = .07
    lw.inputs[0].default_value = .35
    nz.inputs["Scale"].default_value, nz.inputs["Detail"].default_value = 1.6, 6
    K(g.outputs["Position"], nz.inputs["Vector"])
    K(nz.outputs[0], r.inputs[0])
    for i, v in ((1, .45), (2, .8), (3, .12), (4, .5)):
        r.inputs[i].default_value = v
    mm.operation, mm.use_clamp = "ADD", True
    K(lw.outputs["Fresnel"], mm.inputs[0])
    K(r.outputs[0], mm.inputs[1])
    K(mm.outputs[0], mx.inputs[0])
    K(tr.outputs[0], mx.inputs[1])
    K(gl.outputs[0], mx.inputs[2])
    K(mx.outputs[0], o.inputs[0])


AIM = {"Roof": (14, 7), "Missiles": (0, 24), "Chin": (10, 4), "ShoulderPort": (28, 6), "ShoulderStarboard": (-20, 5), "PointPort": (60, 25), "PointStarboard": (-50, 20)}


def ship(at=None, only=None, sections=None, guns=True):
    at = at or T()
    pieces, gs = hull.layout()
    for n, m, sect in pieces:
        if (not only or n == only) and (sections is None or sect in sections):
            imp.put(imp.piece(n)[0], at @ m, n)
    if guns and not only:
        for n, m, _, _, tag in gs:
            y, p = AIM[tag]
            imp.gun(n, at @ m, y, p, tag=tag)


def main():
    a = argparse.ArgumentParser()
    a.add_argument("tex")
    a.add_argument("out")
    a.add_argument("--view", default="quarter")
    a.add_argument("--w", type=int, default=1000)
    a.add_argument("--spp", type=int, default=16)
    a.add_argument("--only")
    a.add_argument("--clay", action="store_true")
    a = a.parse_args()
    t0 = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    if a.only and a.only in hull.GUNS:
        imp.gun(a.only, T(), 20, 12)
    else:
        ship(only=a.only)
    if a.clay:
        for m in bpy.data.materials:
            m.use_nodes = True
            b = m.node_tree.nodes.get("Principled BSDF")
            v = {"IS_Glass": .03, "SS_Void": .05, "SS_Tile": .1, "SS_Dark": .12, "SS_Pale": .6}.get(m.name, .32)
            b.inputs["Base Color"].default_value = (v, v, v, 1)
    else:
        sheets(a.tex)
        glass()
    tri = sum(v[1] if isinstance(v, tuple) else sum(q[3] for q in v.values()) for v in imp.CACHE.values())
    print("own triangles", tri, "built in", round(time.time() - t0), "s", flush=True)
    su = bpy.data.lights.new("sun", "SUN")
    su.energy, su.angle, su.color = 4.4, .009, (1, .93, .82)
    so = bpy.data.objects.new("sun", su)
    so.rotation_euler = Vector((.62, -.42, .66)).to_track_quat("Z", "Y").to_euler()
    sc.collection.objects.link(so)
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    bg = w.node_tree.nodes.get("Background")
    if bg is None:
        bg = w.node_tree.nodes.new("ShaderNodeBackground")
        w.node_tree.links.new(bg.outputs[0], w.node_tree.nodes.new("ShaderNodeOutputWorld").inputs[0])
    bg.inputs[0].default_value = (.42, .50, .60, 1)
    bg.inputs[1].default_value = .75
    cd = bpy.data.cameras.new("c")
    co = bpy.data.objects.new("c", cd)
    sc.collection.objects.link(co)
    sc.camera = co
    cd.clip_end = 5000
    if a.only:
        bb = [o.matrix_world @ Vector(c) for o in sc.objects if o.type == "MESH" for c in o.bound_box]
        lo, hi = Vector(map(min, zip(*bb))), Vector(map(max, zip(*bb)))
        c, r = (lo + hi) / 2, (hi - lo).length / 2
        co.location = c + Vector((.75, -.75, .45)).normalized() * r * 2.7
        co.rotation_euler = (co.location - c).to_track_quat("Z", "Y").to_euler()
        cd.angle = math.radians(42)
    else:
        bpy.ops.mesh.primitive_plane_add(size=1200)
        g = bpy.data.materials.new("Ground")
        g.use_nodes = True
        g.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.16, .13, .10, 1)
        g.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = .95
        bpy.context.object.data.materials.append(g)
        p, q, fov = VIEWS[a.view]
        co.location = p
        co.rotation_euler = (Vector(p) - Vector(q)).to_track_quat("Z", "Y").to_euler()
        cd.angle = math.radians(fov)
    r = sc.render
    r.engine = "CYCLES"
    r.resolution_x, r.resolution_y = a.w, round(a.w * 9 / 16)
    c = sc.cycles
    c.device, c.samples, c.use_adaptive_sampling = "CPU", a.spp, True
    c.max_bounces, c.diffuse_bounces, c.glossy_bounces, c.transparent_max_bounces = 5, 2, 2, 8
    c.sample_clamp_indirect = 6
    c.use_denoising, c.denoiser = True, "OPENIMAGEDENOISE"
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.view_settings.exposure = .2
    r.image_settings.file_format = "PNG"
    r.filepath = a.out
    bpy.ops.render.render(write_still=True)
    print("done", a.out, round(time.time() - t0), "s", flush=True)


if __name__ == "__main__":
    main()
