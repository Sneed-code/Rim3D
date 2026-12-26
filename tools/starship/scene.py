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
imp.DETAIL[0] = "SS_Detail"
imp.SKIP |= {"SS_Marks", "IS_GlassClear"}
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
        if m.name.startswith("SS_") and m.name not in imp.SKIP:
            grain(m, tex)
    marks(tex)


def picture(t, tex, file, plain=True):
    n = t.nodes.new("ShaderNodeTexImage")
    n.image = bpy.data.images.load(f"{tex}/{file}.png", check_existing=True)
    n.image.alpha_mode = "CHANNEL_PACKED"
    if plain:
        n.image.colorspace_settings.name = "Non-Color"
    return n


def grain(m, tex):
    """SS_Fine over a surface: 1.2 m a repeat, by the same coordinates as its sheet."""
    t = m.node_tree
    N, K = t.nodes.new, t.links.new
    b = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
    uv, mp, im, sep = N("ShaderNodeUVMap"), N("ShaderNodeVectorMath"), picture(t, tex, "SS_Fine"), N("ShaderNodeSeparateColor")
    uv.uv_map, mp.operation = "UVMap", "SCALE"
    mp.inputs["Scale"].default_value = 3.37
    K(uv.outputs[0], mp.inputs[0])
    K(mp.outputs[0], im.inputs[0])
    K(im.outputs[0], sep.inputs[0])

    def mth(op, a, c, d=None):
        n = N("ShaderNodeMath")
        n.operation = op
        for i, v in enumerate((a, c, d)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            elif v is not None:
                K(v, n.inputs[i])
        return n.outputs[0]

    k = N("ShaderNodeMix")
    k.data_type, k.blend_type = "RGBA", "MULTIPLY"
    k.inputs[0].default_value = 1
    tone = mth("MULTIPLY", sep.outputs[2], 2.0)
    c = N("ShaderNodeCombineColor")
    for i in range(3):
        K(tone, c.inputs[i])
    K(b.inputs["Base Color"].links[0].from_socket, k.inputs[6])
    K(c.outputs[0], k.inputs[7])
    K(k.outputs[2], b.inputs["Base Color"])
    K(mth("MULTIPLY_ADD", mth("SUBTRACT", im.outputs[1], .5), .6, b.inputs["Roughness"].links[0].from_socket), b.inputs["Roughness"])
    flat, nm, add, g, sub, nn = N("ShaderNodeCombineColor"), N("ShaderNodeNormalMap"), N("ShaderNodeVectorMath"), N("ShaderNodeNewGeometry"), N("ShaderNodeVectorMath"), N("ShaderNodeVectorMath")
    flat.inputs[2].default_value = 1
    for i in range(2):
        K(sep.outputs[i], flat.inputs[i])
    K(flat.outputs[0], nm.inputs["Color"])
    nm.uv_map = "UVMap"
    nm.inputs["Strength"].default_value = .45
    sub.operation, add.operation, nn.operation = "SUBTRACT", "ADD", "NORMALIZE"
    K(nm.outputs[0], sub.inputs[0])
    K(g.outputs["Normal"], sub.inputs[1])
    K(b.inputs["Normal"].links[0].from_socket, add.inputs[0])
    K(sub.outputs[0], add.inputs[1])
    K(add.outputs[0], nn.inputs[0])
    K(nn.outputs[0], b.inputs["Normal"])


def marks(tex):
    """Soot, oil, mud and writing: SS_Marks over what lies under it, as strong as the vertex colour's red."""
    m = bpy.data.materials.get("SS_Marks")
    if not m:
        return
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    N, K = t.nodes.new, t.links.new
    o, mx, tr, b, im, uv, look, sep, a = (N("ShaderNodeOutputMaterial"), N("ShaderNodeMixShader"), N("ShaderNodeBsdfTransparent"), N("ShaderNodeBsdfPrincipled"), picture(t, tex, "SS_Marks", False),
                                          N("ShaderNodeUVMap"), N("ShaderNodeVertexColor"), N("ShaderNodeSeparateColor"), N("ShaderNodeMath"))
    uv.uv_map, look.layer_name, a.operation = "UVMap", "Look", "MULTIPLY"
    K(uv.outputs[0], im.inputs[0])
    K(im.outputs[0], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = .62
    K(look.outputs[0], sep.inputs[0])
    K(im.outputs[1], a.inputs[0])
    K(sep.outputs[0], a.inputs[1])
    K(a.outputs[0], mx.inputs[0])
    K(tr.outputs[0], mx.inputs[1])
    K(b.outputs[0], mx.inputs[2])
    K(mx.outputs[0], o.inputs[0])


R, S, T = hull.R, hull.S, hull.T

VIEWS = {  # eye, target, lens angle across
    "quarter": ((38, -22, 15), (0, 31, 6.2), 52), "side": ((104, 34, 9), (0, 35, 7.2), 42), "low": ((19, -13, 1.7), (0, 24, 8), 66),
    "rear": ((30, 98, 9), (1, 50, 6.5), 52), "ramp": ((9, 84, 1.7), (0, 58, 6), 60), "top": ((40, 0, 48), (0, 35, 5), 58), "front": ((3, -34, 4), (0, 20, 7), 50),
    "bridge": ((9.5, -3.5, 10.2), (0.6, 6.4, 8.9), 44), "skin": ((13, 11.5, 6.4), (5.5, 13.5, 6.2), 52), "door": ((15.5, 26.5, 4.6), (7, 30, 6.4), 58), "jets": ((11, 0, 4.6), (4.0, 4.2, 5.4), 46), "bell": ((17, 72, 5), (11, 61, 7), 60), "drive": ((24, 36, 12), (4, 47, 7.8), 52), "engine": ((27, 76, 6), (9, 56, 7.4), 48)}


def glass(tex):
    """The bridge panes: thick greenish glass that mirrors the sky by angle, with a black baked rim, dust, dried rain, the clean half
    round of the wiper and hairline scratches (SS_Glass, once over each pane). One sees the lit cab behind it."""
    m = bpy.data.materials.get("IS_GlassClear")
    if not m:
        return
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    N, K = t.nodes.new, t.links.new
    uv, im, sep, look, lsep = N("ShaderNodeUVMap"), picture(t, tex, "SS_Glass"), N("ShaderNodeSeparateColor"), N("ShaderNodeVertexColor"), N("ShaderNodeSeparateColor")
    uv.uv_map, look.layer_name = "UVMap", "Look"
    K(uv.outputs[0], im.inputs[0])
    K(im.outputs[0], sep.inputs[0])
    K(look.outputs[0], lsep.inputs[0])

    def mth(op, a, c, d=None):
        n = N("ShaderNodeMath")
        n.operation, n.use_clamp = op, True
        for i, v in enumerate((a, c, d)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            elif v is not None:
                K(v, n.inputs[i])
        return n.outputs[0]

    def mix(f, a, c):
        n = N("ShaderNodeMixShader")
        K(f, n.inputs[0])
        K(a, n.inputs[1])
        K(c, n.inputs[2])
        return n.outputs[0]

    tr, gl, film, rim, fr = N("ShaderNodeBsdfTransparent"), N("ShaderNodeBsdfGlossy"), N("ShaderNodeBsdfDiffuse"), N("ShaderNodeBsdfPrincipled"), N("ShaderNodeFresnel")
    tr.inputs[0].default_value = (.70, .80, .76, 1)
    gl.inputs[0].default_value = (.95, .98, 1, 1)
    fr.inputs[0].default_value = 1.75                                                     # both faces of the pane mirror
    dust = mth("MULTIPLY", sep.outputs[1], mth("MULTIPLY", lsep.outputs[0], .75))
    K(mth("MULTIPLY_ADD", dust, .55, .018), gl.inputs["Roughness"])
    film.inputs[0].default_value = (.40, .37, .31, 1)
    rim.inputs["Base Color"].default_value = (.012, .012, .013, 1)
    rim.inputs["Roughness"].default_value = .16
    s = mix(mth("ADD", dust, mth("ADD", mth("MULTIPLY", sep.outputs[2], .30), im.outputs[1])), tr.outputs[0], film.outputs[0])
    s = mix(fr.outputs[0], s, gl.outputs[0])
    s = mix(sep.outputs[0], s, rim.outputs[0])
    K(s, N("ShaderNodeOutputMaterial").inputs[0])


def cab_lamps(at):
    """What the lamp strips on the cab's ceiling throw on the desks."""
    for x in (-1.7, 1.7):
        la = bpy.data.lights.new("Cab", "AREA")
        la.shape, la.size, la.size_y, la.energy, la.color = "RECTANGLE", .3, 3.2, 95, (1, .80, .58)
        o = bpy.data.objects.new("Cab", la)
        o.matrix_world = at @ T(x, 8.6, 10.02)
        bpy.context.scene.collection.objects.link(o)


AIM = {"Roof": (14, 7), "Missiles": (0, 24), "Chin": (10, 4), "ShoulderPort": (28, 6), "ShoulderStarboard": (-20, 5), "PointPort": (60, 25), "PointStarboard": (-50, 20)}


def ship(at=None, only=None, sections=None, guns=True):
    at = at or T()
    pieces, gs = hull.layout()
    for n, m, sect in pieces:
        if (not only or n == only) and (sections is None or sect in sections):
            imp.put(imp.piece(n)[0], at @ m, n)
            if n == "SS_Bridge":
                cab_lamps(at)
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
        glass(a.tex)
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
