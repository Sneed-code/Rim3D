"""Preview renders of the imperial ship (Cycles).

    python3 tools/imperial/scene.py <sheets> <out.jpg> [--view match|port|...] [--w 1000] [--spp 12] [--backdrop pic] [--only piece]
"""
import argparse
import json
import math
import os
import sys
import time

import bpy  # noqa: I001
import numpy as np
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ship  # noqa: E402
from islib import R, S, T, Kit  # noqa: E402

LIT = {"IS_Lit": ((1.0, .50, .15), 3.0), "IS_LitBig": ((1.0, .42, .10), 1.5), "IS_Cyan": ((.25, .8, 1.0), 5.0), "IS_Red": ((1.0, .10, .02), 9.0),
       "IS_Hot": ((1.0, .22, .04), 5.0), "IS_Jet": ((.42, .8, 1.0), 60.0), "IS_JetRim": ((.3, .65, 1.0), 5.0), "IS_Screen": ((.25, .75, 1.0), 2.0)}


def materials(tex):
    for m in bpy.data.materials:
        if m.name.startswith("FLAME"):
            continue
        m.use_nodes = True
        t = m.node_tree
        t.nodes.clear()
        new, link = t.nodes.new, t.links.new
        out = new("ShaderNodeOutputMaterial")
        b = new("ShaderNodeBsdfPrincipled")
        link(b.outputs[0], out.inputs[0])
        look = new("ShaderNodeVertexColor")
        look.layer_name = "Look"
        sep = new("ShaderNodeSeparateColor")
        link(look.outputs[0], sep.inputs[0])

        def mth(op, a, c, d=None, cl=False):
            n = new("ShaderNodeMath")
            n.operation, n.use_clamp = op, cl
            for i, v in enumerate((a, c, d)):
                if v is None:
                    continue
                if isinstance(v, (int, float)):
                    n.inputs[i].default_value = v
                else:
                    link(v, n.inputs[i])
            return n.outputs[0]

        def mixc(f, a, c, mode="MIX"):
            n = new("ShaderNodeMix")
            n.data_type, n.blend_type = "RGBA", mode
            for i, v in ((0, f), (6, a), (7, c)):
                if isinstance(v, (int, float)):
                    n.inputs[i].default_value = v
                elif isinstance(v, tuple):
                    n.inputs[i].default_value = (*v, 1)
                else:
                    link(v, n.inputs[i])
            return n.outputs[2]

        if m.name in LIT:
            col, power = LIT[m.name]
            b.inputs["Base Color"].default_value = (*[c * .3 for c in col], 1)
            c = tuple(col)
            if m.name in ("IS_LitBig", "IS_Lit"):                                       # rooms behind the panes, not flat light
                g = new("ShaderNodeNewGeometry")
                nz = new("ShaderNodeTexNoise")
                nz.inputs["Scale"].default_value = 1.7
                link(g.outputs["Position"], nz.inputs["Vector"])
                f = mth("MULTIPLY", mth("MULTIPLY_ADD", nz.outputs[0], 2.4, -.65, True), power)
                f = mth("MULTIPLY", f, mth("MULTIPLY_ADD", sep.outputs[0], 1.6, .2))
                link(f, b.inputs["Emission Strength"])
            else:
                b.inputs["Emission Strength"].default_value = power
            b.inputs["Emission Color"].default_value = (*c, 1)
            b.inputs["Roughness"].default_value = .25
            continue
        if m.name == "IS_Glass":
            b.inputs["Base Color"].default_value = (.012, .016, .02, 1)
            b.inputs["Roughness"].default_value = .06
            continue
        name = {"IS_Hazard": "IS_Dark", "IS_Mark": "IS_Floor"}.get(m.name, m.name)
        uv = new("ShaderNodeUVMap")

        def img(kind):
            n = new("ShaderNodeTexImage")
            n.image = bpy.data.images.load(f"{tex}/{name}_{kind}.jpg", check_existing=True)
            if kind != "col":
                n.image.colorspace_settings.name = "Non-Color"
            link(uv.outputs[0], n.inputs[0])
            return n.outputs[0]

        col = img("col")
        if m.name in ("IS_Hazard", "IS_Mark"):                                          # worn yellow paint over the sheet
            g = new("ShaderNodeNewGeometry")
            sx = new("ShaderNodeSeparateXYZ")
            link(g.outputs["Position"], sx.inputs[0])
            f = mth("FRACT", mth("MULTIPLY", mth("ADD", sx.outputs[0], sx.outputs[1]), .9), 0)
            f = mth("GREATER_THAN", f, .5) if m.name == "IS_Hazard" else 1.0
            nz = new("ShaderNodeTexNoise")
            nz.inputs["Scale"].default_value = 3.0
            nz.inputs["Detail"].default_value = 6
            link(g.outputs["Position"], nz.inputs["Vector"])
            f = mth("MULTIPLY", f, mth("MULTIPLY_ADD", nz.outputs[0], 5, -1.9, True))
            col = mixc(f, col, (.72, .46, .07))
        tone = mth("MULTIPLY_ADD", sep.outputs[0], 1.5, .25)
        cc = new("ShaderNodeCombineColor")
        for i in range(3):
            link(tone, cc.inputs[i])
        col = mixc(1.0, col, cc.outputs[0], "MULTIPLY")
        # slow grime across the whole ship so neighbours belong together
        g = new("ShaderNodeNewGeometry")
        mp = new("ShaderNodeVectorMath")
        mp.operation = "MULTIPLY"
        mp.inputs[1].default_value = (1, 1, .35)
        link(g.outputs["Position"], mp.inputs[0])
        nz = new("ShaderNodeTexNoise")
        nz.inputs["Scale"].default_value = .16
        nz.inputs["Detail"].default_value = 7
        nz.inputs["Roughness"].default_value = .68
        link(mp.outputs[0], nz.inputs["Vector"])
        col = mixc(mth("MULTIPLY_ADD", nz.outputs[0], 2.2, -1.28, True), col, mixc(1.0, col, (.42, .38, .33), "MULTIPLY"))
        # rain and vent streaks: long thin brown runs, only in some places
        st = new("ShaderNodeVectorMath")
        st.operation = "MULTIPLY"
        st.inputs[1].default_value = (1, 1, .07)
        link(g.outputs["Position"], st.inputs[0])
        ns = new("ShaderNodeTexNoise")
        ns.inputs["Scale"].default_value = 2.6
        ns.inputs["Detail"].default_value = 4
        ns.inputs["Roughness"].default_value = .7
        link(st.outputs[0], ns.inputs["Vector"])
        f = mth("MULTIPLY", mth("MULTIPLY_ADD", ns.outputs[0], 5.0, -2.75, True), mth("MULTIPLY_ADD", nz.outputs[0], 3.5, -1.35, True))
        col = mixc(mth("MULTIPLY", f, .75), col, mixc(1.0, col, (.40, .30, .22), "MULTIPLY"))
        # worn edges: bright metal on dark, rubbed grey on paint
        nz2 = new("ShaderNodeTexNoise")
        nz2.inputs["Scale"].default_value = 2.2
        nz2.inputs["Detail"].default_value = 5
        link(g.outputs["Position"], nz2.inputs["Vector"])
        w = mth("MULTIPLY", sep.outputs[1], mth("MULTIPLY_ADD", nz2.outputs[0], 4.0, -1.5, True))
        edge = {"IS_White": (.33, .30, .27), "IS_Gold": (.80, .63, .33), "IS_Bronze": (.7, .5, .24)}.get(m.name, (.42, .42, .42))
        col = mixc(mth("MULTIPLY", w, .75), col, edge)
        link(col, b.inputs["Base Color"])
        orm = new("ShaderNodeSeparateColor")
        link(img("orm"), orm.inputs[0])
        link(orm.outputs[1], b.inputs["Roughness"])
        link(mth("MAXIMUM", orm.outputs[2], mth("MULTIPLY", w, .7)), b.inputs["Metallic"])
        nm = new("ShaderNodeNormalMap")
        nm.inputs["Strength"].default_value = .8
        link(img("nor"), nm.inputs["Color"])
        link(nm.outputs[0], b.inputs["Normal"])


CACHE = {}


def piece(name):
    if name not in CACHE:
        k = ship.PIECES[name]()
        CACHE[name] = (k.mesh(), k.tris())
    return CACHE[name]


def put(me, m, name="x"):
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    o.matrix_world = m
    return o


def gun(name, m, yaw=0.0, pitch=0.0, recoil=()):
    if name not in CACHE:
        CACHE[name] = {p: (k.mesh() if k.f else None, piv, par, k.tris()) for p, (k, piv, par) in ship.GUNS[name]().items()}
    parts = CACHE[name]
    world = {}
    for p, (me, piv, par, _) in parts.items():
        w = (world[par] if par is not None else m) @ T(*piv)
        if p == "Yaw":
            w = w @ R(0, 0, yaw)
        elif p == "Pitch":
            w = w @ R(-pitch, 0, 0)
        elif p.startswith("Barrel"):
            i = int(p[6:]) - 1
            w = w @ T(0, recoil[i] if i < len(recoil) else 0, 0)
        world[p] = w
        if me:
            put(me, w, f"{name}_{p}")
    return world


AIM = {"FrontDeck": (8, 4), "Main1": (3, 6), "Main2": (3, 7), "Tower": (4, 10)}


def build(aim=None):
    aim = AIM if aim is None else aim
    pieces, guns_, d = ship.layout()
    for n, m in pieces:
        if n != "fighter":
            put(piece(n)[0], m, n)
    rng = np.random.default_rng(4)
    for n, m, yl, pl, tag in guns_:
        y, p = aim.get(tag, (float(rng.uniform(-9, 9)) if yl[1] else 0, float(rng.uniform(0, 7)) if pl[1] else 0))
        if tag.startswith("Broadside"):
            y, p = (-14 if tag.endswith("Port") else 14), -4
        if tag.startswith("Rib"):
            y, p = (-20 if tag.endswith("Port") else 20), 3
        if tag.startswith("Shoulder"):
            y, p = (14 if tag.endswith("Port") else -14), 5
        gun(n, m, y, p)
    return d


def jet(p, r, L, power=1.0):
    """Engine flame: a soft emitting cone, thick near the bell."""
    bpy.ops.mesh.primitive_cone_add(vertices=40, radius1=r, radius2=r * .8, depth=L, location=(p[0], p[1] + L / 2, p[2]), rotation=(-math.pi / 2, 0, 0))
    o = bpy.context.object
    m = bpy.data.materials.new("FLAME")
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    out, v = t.nodes.new("ShaderNodeOutputMaterial"), t.nodes.new("ShaderNodeEmission")
    tc = t.nodes.new("ShaderNodeTexCoord")
    sx = t.nodes.new("ShaderNodeSeparateXYZ")
    t.links.new(tc.outputs["Object"], sx.inputs[0])
    ex = t.nodes.new("ShaderNodeMath")

    def M(op, a, b):
        n = t.nodes.new("ShaderNodeMath")
        n.operation = op
        for i, q in enumerate((a, b)):
            if isinstance(q, (int, float)):
                n.inputs[i].default_value = q
            else:
                t.links.new(q, n.inputs[i])
        return n.outputs[0]

    t.nodes.remove(ex)
    along = M("ADD", M("DIVIDE", sx.outputs[2], L), .5)
    rad = M("DIVIDE", M("POWER", M("ADD", M("MULTIPLY", sx.outputs[0], sx.outputs[0]), M("MULTIPLY", sx.outputs[1], sx.outputs[1])), .5), r)
    fall = M("POWER", M("MAXIMUM", M("SUBTRACT", 1.0, along), 0.0), 3.6)
    core = M("POWER", M("MAXIMUM", M("SUBTRACT", 1.0, M("DIVIDE", rad, M("SUBTRACT", 1.0, M("MULTIPLY", along, .35)))), 0.0), 1.5)
    t.links.new(M("MULTIPLY", M("MULTIPLY", fall, core), power), v.inputs["Strength"])
    v.inputs["Color"].default_value = (.32, .68, 1.0, 1)
    t.links.new(v.outputs[0], out.inputs["Volume"])
    o.data.materials.append(m)


def planet(tex, axis, half, co, sun, far=30000.0):
    """A world below: a cone of half angle `half` round `axis` from the camera, lit by hand so it never lights the ship."""
    r = far * math.sin(half)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=256, ring_count=128, radius=1)
    o = bpy.context.object
    bpy.ops.object.shade_smooth()
    o.scale = (r, r, r)
    o.location = co + axis * far
    o.rotation_euler = (math.radians(48), math.radians(18), math.radians(-38))
    m = bpy.data.materials.new("PLANET")
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    N, K = t.nodes.new, t.links.new

    def math_(op, *v, cl=False):
        n = N("ShaderNodeMath")
        n.operation, n.use_clamp = op, cl
        for i, q in enumerate(v):
            if isinstance(q, (int, float)):
                n.inputs[i].default_value = q
            else:
                K(q, n.inputs[i])
        return n.outputs[0]

    def mix(f, a, b, mode="MIX"):
        n = N("ShaderNodeMix")
        n.data_type, n.blend_type = "RGBA", mode
        for i, q in ((0, f), (6, a), (7, b)):
            if isinstance(q, (int, float)):
                n.inputs[i].default_value = q
            elif isinstance(q, tuple):
                n.inputs[i].default_value = (*q, 1)
            else:
                K(q, n.inputs[i])
        return n.outputs[2]

    def noise(sc, det, off=0.0, ro=.6, dist=0.0):
        n, mp = N("ShaderNodeTexNoise"), N("ShaderNodeMapping")
        mp.inputs["Location"].default_value = (off, off, off)
        K(tc.outputs["Object"], mp.inputs[0])
        K(mp.outputs[0], n.inputs["Vector"])
        n.inputs["Scale"].default_value, n.inputs["Detail"].default_value, n.inputs["Roughness"].default_value, n.inputs["Distortion"].default_value = sc, det, ro, dist
        return n.outputs[0]

    tc = N("ShaderNodeTexCoord")
    im = N("ShaderNodeTexImage")
    im.image = bpy.data.images.load(f"{tex}/planet.jpg")
    im.projection = "SPHERE" if False else "FLAT"
    K(tc.outputs["UV"], im.inputs[0])
    col = mix(1.0, im.outputs[0], (1.7, 1.55, 1.45), "MULTIPLY")
    col = mix(math_("MULTIPLY_ADD", noise(60, 10, 3), 1.6, -.4, cl=True), mix(1.0, col, (.62, .62, .66), "MULTIPLY"), col)
    big, small = noise(5.5, 12, 7, .62, .55), noise(26, 12, 2, .66, .8)
    cl = math_("MULTIPLY_ADD", math_("ADD", math_("MULTIPLY", big, .68), math_("MULTIPLY", small, .32)), 6.2, -3.15, cl=True)
    g = N("ShaderNodeNewGeometry")
    dt = N("ShaderNodeVectorMath")
    dt.operation = "DOT_PRODUCT"
    K(g.outputs["Normal"], dt.inputs[0])
    dt.inputs[1].default_value = sun
    lit = math_("MULTIPLY_ADD", dt.outputs["Value"], .85, .16, cl=True)
    fr = N("ShaderNodeVectorMath")
    fr.operation = "DOT_PRODUCT"
    K(g.outputs["Normal"], fr.inputs[0])
    K(g.outputs["Incoming"], fr.inputs[1])
    haze = math_("POWER", math_("SUBTRACT", 1.0, math_("ABSOLUTE", fr.outputs["Value"])), 3.0)
    c = mix(math_("MULTIPLY", cl, .93), col, (.92, .94, .97))
    c = mix(math_("MULTIPLY_ADD", haze, .85, .07, cl=True), c, (.16, .36, .72))
    em = N("ShaderNodeEmission")
    K(c, em.inputs[0])
    K(math_("MULTIPLY", lit, 1.15), em.inputs[1])
    ou = N("ShaderNodeOutputMaterial")
    K(em.outputs[0], ou.inputs[0])
    o.data.materials.append(m)
    # thin air: a slightly larger shell, brightest right at the edge
    a = o.copy()
    a.data = o.data.copy()
    a.data.materials.clear()
    a.scale = [q * 1.0075 for q in o.scale]
    bpy.context.scene.collection.objects.link(a)
    m2 = bpy.data.materials.new("PLANET_AIR")
    m2.use_nodes = True
    t = m2.node_tree
    t.nodes.clear()
    N, K = t.nodes.new, t.links.new
    g, fr, tr, em, ad, ou = (N("ShaderNode" + n) for n in ("NewGeometry", "VectorMath", "BsdfTransparent", "Emission", "AddShader", "OutputMaterial"))
    fr.operation = "DOT_PRODUCT"
    K(g.outputs["Normal"], fr.inputs[0])
    K(g.outputs["Incoming"], fr.inputs[1])
    x = math_("ABSOLUTE", fr.outputs["Value"])                                          # 0 at the shell's edge, .122 at the ground's edge
    s = math_("MULTIPLY", math_("POWER", math_("DIVIDE", x, .122, cl=True), 2.6), math_("POWER", math_("SUBTRACT", 1.0, x), 5.0))
    s = math_("MULTIPLY", s, math_("SUBTRACT", 1.0, g.outputs["Backfacing"]))
    em.inputs[0].default_value = (.22, .50, 1.0, 1)
    K(math_("MULTIPLY", s, .9), em.inputs[1])
    K(tr.outputs[0], ad.inputs[0])
    K(em.outputs[0], ad.inputs[1])
    K(ad.outputs[0], ou.inputs[0])
    a.data.materials.append(m2)
    for q in (o, a):
        q.visible_diffuse = q.visible_glossy = q.visible_shadow = q.visible_volume_scatter = q.visible_transmission = False


def limb_from_picture(pts, m, f):
    """Axis and half angle of the planet whose edge passes through picture points (2000 x 1125)."""
    D = []
    for u, v in pts:
        d = m.to_3x3() @ Vector(((u - 1000) / 1000 / f, (562.5 - v) / 1000 / f, -1))
        D.append(d.normalized()[:])
    D = np.array(D)
    n, *_ = np.linalg.lstsq(D, np.ones(len(D)), rcond=None)                             # d . n = 1 -> cos(half) = 1/|n|
    L = np.linalg.norm(n)
    return Vector(n / L), math.acos(min(1, 1 / L))


def match_camera(fit):
    """The camera solved from the picture (fit.json) as Blender camera settings."""
    px, py, pz, yaw, pit, roll, f = fit["cam"]
    fw = Vector((math.cos(pit) * math.cos(yaw), math.cos(pit) * math.sin(yaw), math.sin(pit)))
    r = fw.cross(Vector((0, 0, 1))).normalized()
    u = r.cross(fw)
    r2, u2 = r * math.cos(roll) + u * math.sin(roll), -r * math.sin(roll) + u * math.cos(roll)
    m = Matrix((r2, u2, -fw)).transposed().to_4x4()
    m.translation = (px, py, pz)
    return m, 2 * math.atan(1 / f)


VIEWS = {"port": ((190, 60, 40), (0, 92, 4), 52), "stern": ((95, 300, 70), (6, 120, 4), 38), "under": ((120, -60, -75), (4, 85, 0), 44), "top": ((10, 60, 330), (0, 95, 0), 38),
         "hangar": ((40, 40, 8), (12, 55, 5), 50), "bridge": ((48, 62, 42), (2, 106, 25), 45), "bowside": ((62, -26, 22), (9, 22, 5), 48), "deck": ((22, -8, 30), (0, 48, 14), 55)}


def main():
    a = argparse.ArgumentParser()
    a.add_argument("tex")
    a.add_argument("out")
    a.add_argument("--view", default="match")
    a.add_argument("--fit", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "picture_camera.json"))
    a.add_argument("--w", type=int, default=1000)
    a.add_argument("--spp", type=int, default=12)
    a.add_argument("--only")
    a.add_argument("--save")
    a.add_argument("--crop", help="x0,y0,x1,y1 of the picture, 0..1 from the top left")
    a.add_argument("--space", action="store_true", help="planet and stars behind the ship")
    a = a.parse_args()
    t0 = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    if a.only:
        if a.only in ship.GUNS:
            gun(a.only, T(), 25, 12, (0, .6))
        else:
            put(piece(a.only)[0], T())
    else:
        d = build()
        put(piece("fighter")[0], T(14.6, 91.8, 3.5) @ R(0, 0, 90) @ R(0, 0, -8))
        put(piece("fighter")[0], T(45, 37, 8.4) @ R(-4, 0, 0) @ R(0, 10, 4))
        put(piece("fighter")[0], T(-30, 69, 12.6) @ R(-3, 0, 0) @ R(0, -8, -6))
        for px, py, a_ in ((10.6, 52.2, 40), (11.2, 54.6, -20), (10.0, 55.6, 150), (8.4, 88.0, 100), (13.2, 95.2, 200)):
            put(piece("figure")[0], T(px, py, 1.93) @ R(0, 0, a_))
        ye = 166.4 + d + 9
        for s in (1, -1):
            jet((8.6 * s, ye, 6.4), 5.6, 62, .62)
            jet((22 * s, 165.6 + d + 6, -.9), 3.8, 44, .85)
        for f in ((45, 37, 8.4), (-30, 69, 12.6)):
            for s in (-1, 1):
                jet((f[0] + s * 1.95, f[1] + 4.8, f[2] + .1), .5, 12, 5.5)
        for yy in (46.0, 46.0 + 16.4 + 21.8):                                           # hangar lamps
            for s in (1, -1):
                for x in (5, 10):
                    ld = bpy.data.lights.new("h", "AREA")
                    ld.energy, ld.size, ld.size_y, ld.shape, ld.color = 480, 1.2, 9, "RECTANGLE", (.72, .87, 1.0)
                    lo = bpy.data.objects.new("h", ld)
                    lo.location = (x * s, yy + 8.2, 7.3)
                    sc.collection.objects.link(lo)
    materials(a.tex)
    tri = sum(v[1] if isinstance(v, tuple) else sum(q[3] for q in v.values()) for v in CACHE.values())
    inst = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in sc.objects if o.type == "MESH") if a.only else 0
    print("pieces", len(CACHE), "own triangles", tri, inst, "objects", len(sc.objects), "built in", round(time.time() - t0), "s", flush=True)
    # sun from port and astern, high; earthlight from below
    su = bpy.data.lights.new("sun", "SUN")
    su.energy, su.angle, su.color = 6.4, .01, (1, .93, .83)
    so = bpy.data.objects.new("sun", su)
    so.rotation_euler = Vector((.60, .36, .72)).to_track_quat("Z", "Y").to_euler()
    sc.collection.objects.link(so)
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    t = w.node_tree
    g = t.nodes.new("ShaderNodeTexCoord")
    sx = t.nodes.new("ShaderNodeSeparateXYZ")
    rp = t.nodes.new("ShaderNodeValToRGB")
    mr = t.nodes.new("ShaderNodeMapRange")
    t.links.new(g.outputs["Generated"], sx.inputs[0])
    t.links.new(sx.outputs[2], mr.inputs[0])
    mr.inputs[1].default_value, mr.inputs[2].default_value = -1, 1
    t.links.new(mr.outputs[0], rp.inputs[0])
    e = rp.color_ramp.elements
    e[0].position, e[0].color = 0, (.20, .26, .33, 1)
    e[1].position, e[1].color = 1, (.12, .135, .165, 1)
    for p, c in ((.46, (.34, .43, .54, 1)), (.56, (.13, .16, .22, 1))):
        q = e.new(p)
        q.color = c
    bg = t.nodes["Background"] if "Background" in t.nodes else t.nodes.new("ShaderNodeBackground")
    t.links.new(rp.outputs[0], bg.inputs[0])
    bg.inputs[1].default_value = 1.0
    if not any(n.type == "OUTPUT_WORLD" for n in t.nodes):
        t.links.new(bg.outputs[0], t.nodes.new("ShaderNodeOutputWorld").inputs[0])
    cd = bpy.data.cameras.new("c")
    co = bpy.data.objects.new("c", cd)
    sc.collection.objects.link(co)
    sc.camera = co
    cd.clip_end = 5000
    asp = 1125 / 2000
    if a.only:
        bb = [o.matrix_world @ Vector(c) for o in sc.objects if o.type == "MESH" for c in o.bound_box]
        lo, hi = Vector(map(min, zip(*bb))), Vector(map(max, zip(*bb)))
        c, r = (lo + hi) / 2, (hi - lo).length / 2
        co.location = c + Vector((.75, -.75, .5)).normalized() * r * 2.7
        co.rotation_euler = (co.location - c).to_track_quat("Z", "Y").to_euler()
        cd.angle = math.radians(42)
        so.rotation_euler = Vector((.7, -.2, .7)).to_track_quat("Z", "Y").to_euler()
    elif a.view == "match":
        co.matrix_world, cd.angle = match_camera(json.load(open(a.fit)))
    else:
        p, q, fov = VIEWS[a.view]
        co.location = p
        co.rotation_euler = (Vector(p) - Vector(q)).to_track_quat("Z", "Y").to_euler()
        cd.angle = math.radians(fov)
        if a.view in ("bowside", "deck", "under"):
            so.rotation_euler = Vector((.75, -.1, .66)).to_track_quat("Z", "Y").to_euler()
    r = sc.render
    r.engine = "CYCLES"
    r.resolution_x, r.resolution_y = a.w, round(a.w * asp)
    if a.crop:
        x0, y0, x1, y1 = map(float, a.crop.split(","))
        r.use_border = r.use_crop_to_border = True
        r.border_min_x, r.border_max_x, r.border_min_y, r.border_max_y = x0, x1, 1 - y1, 1 - y0
    r.film_transparent = not a.space
    if a.space:
        m, ang = match_camera(json.load(open(a.fit)))
        axis, half = limb_from_picture([(0, 258), (500, 262), (1030, 335), (1560, 478), (2000, 645)], m, 1 / math.tan(ang / 2))
        sun = Vector((.60, .36, .72))
        planet(a.tex, axis, half, co.location.copy(), (sun + Vector((.2, 0, .3))).normalized())
        cd.clip_end = 90000
        bpy.context.view_layer.objects.active = None
        rng = np.random.default_rng(2)                                                  # stars: specks far behind
        me = bpy.data.meshes.new("stars")
        V, F = [], []
        for _ in range(2600):
            d = Vector(rng.normal(size=3)).normalized()
            s_ = 80000 * .00022 * (rng.random() ** 5 * 2.4 + .5)
            u_ = d.orthogonal().normalized() * s_
            w_ = d.cross(u_)
            k = len(V)
            V += [co.location + d * 80000 + q for q in (u_, w_, -u_, -w_)]
            F.append((k, k + 1, k + 2, k + 3))
        me.from_pydata(V, [], F)
        ms = bpy.data.materials.new("STARS")
        ms.use_nodes = True
        ms.node_tree.nodes.clear()
        e_, o_ = ms.node_tree.nodes.new("ShaderNodeEmission"), ms.node_tree.nodes.new("ShaderNodeOutputMaterial")
        e_.inputs[1].default_value = 1.4
        ms.node_tree.links.new(e_.outputs[0], o_.inputs[0])
        me.materials.append(ms)
        q = put(me, T(), "stars")
        q.visible_diffuse = q.visible_glossy = False
        lp = t.nodes.new("ShaderNodeLightPath")                                         # black sky for the eye only
        mx = t.nodes.new("ShaderNodeMath")
        mx.operation = "SUBTRACT"
        mx.inputs[0].default_value = 1
        t.links.new(lp.outputs["Is Camera Ray"], mx.inputs[1])
        t.links.new(mx.outputs[0], bg.inputs[1])
    c = sc.cycles
    c.device, c.samples, c.use_adaptive_sampling = "CPU", a.spp, True
    c.max_bounces, c.diffuse_bounces, c.glossy_bounces, c.volume_bounces, c.transparent_max_bounces = 5, 2, 3, 0, 8
    c.sample_clamp_indirect = 6
    c.use_denoising, c.denoiser = True, "OPENIMAGEDENOISE"
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - High Contrast"
    sc.view_settings.exposure = .3
    r.image_settings.file_format, r.image_settings.color_mode = "PNG", "RGBA"
    r.filepath = a.out
    if a.save:
        bpy.ops.wm.save_as_mainfile(filepath=a.save)
    bpy.ops.render.render(write_still=True)
    print("done", a.out, round(time.time() - t0), "s", flush=True)


if __name__ == "__main__":
    main()
