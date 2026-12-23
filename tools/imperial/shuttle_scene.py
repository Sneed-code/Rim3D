"""Preview pictures of the Concord's shuttle.

    python3 tools/imperial/shuttle_scene.py <sheets> <out.jpg> [--fit Lander|Envoy|Cargo] [--view quarter|...] [--ramp 1] [--hover 1] [--gear 1] [--up 0]
        [--w 1200] [--spp 16] [--clay] [--only Piece] [--site <folder of get_site.py>] [--suits <v4wpke models/concord>] [--fire] [--wreck]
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
    "cockpit": ((0, -2.75, 2.75), (0, -6, 2.05), 84), "pod": ((8.3, -.6, 1.75), (3.1, 2.5, 2.7), 46), "wreck": ((-10.5, -12.5, 2.3), (-.4, -.6, 1.3), 60), "wreck2": ((-7.6, 1.2, 1.7), (-3.0, 4.6, .8), 50), "air": ((13.5, -17, 1.7), (0, 0, 6.6), 52), "under": ((6, -8, .5), (0, -1, 1.6), 60), "hullside": ((5.2, -3.9, 1.75), (2.0, -1.2, 2.35), 58)}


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

    bk = N("ShaderNodeNewGeometry")
    K(mth("MULTIPLY", fr.outputs[0], mth("SUBTRACT", 1.0, bk.outputs["Backfacing"])), mx.inputs[0])   # only faces turned to us shine: no false inner rim
    n1 = mth("MULTIPLY_ADD", nz.outputs[0], 2.6, -.85, True)
    uv, sx = N("ShaderNodeUVMap"), N("ShaderNodeSeparateXYZ")
    uv.uv_map = "UVMap"
    K(uv.outputs[0], sx.inputs[0])
    edge = lambda c: mth("MINIMUM", c, mth("SUBTRACT", 1.0, c))                          # noqa: E731
    e = mth("SUBTRACT", 1.0, mth("MULTIPLY", mth("MINIMUM", edge(sx.outputs[0]), edge(sx.outputs[1])), 7.0), None, True)
    dirt = mth("MULTIPLY", mth("MULTIPLY_ADD", mth("POWER", e, 1.4), .55, .035), n1, None, True)
    K(mth("MULTIPLY_ADD", n1, .10, .015), gl.inputs["Roughness"])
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


def wrecked(fit):
    for n, m in shuttle.wreck(fit):
        if m:
            imp.put(piece(n)[0], m, "CS_" + n)


def lamps(at, watts=26):
    """The cabin's and cockpit's own lamps."""
    for p, w, s, col in [((x, shuttle.FRONT + .75 + i * 1.32, shuttle.CEIL - .07), watts, (.1, .7), (1, .78, .52)) for x in (-1.12, 1.12) for i in (0, 1, 2, 3, 4)] + [((0, .8, 1.75), 5, (1.2, 3.6), (1, .80, .56)), ((0, -5.0, 2.55), 9, (1.4, .2), (.45, .75, 1)), ((0, -3.6, 3.75), 10, (.5, .3), (1, .75, .5))]:
        l = bpy.data.lights.new("L", "AREA")
        l.shape, l.size, l.size_y, l.energy, l.color = "RECTANGLE", *s, w, col
        o = bpy.data.objects.new("L", l)
        o.matrix_world = at @ T(*p) @ (R(180, 0, 0) if p[2] < 2 else T())                 # the low one looks up: the ceiling would go black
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
    a.add_argument("--wreck", action="store_true", help="shot down and burnt out")
    a.add_argument("--fire", action="store_true")
    a.add_argument("--clay", action="store_true")
    a.add_argument("--only")
    a.add_argument("--site", help="folder with ground scans (Poly Haven) and sky.hdr")
    a.add_argument("--people", help="blend with the collections P_Trooper_ready, P_Guard_rest and so on")
    a = a.parse_args()
    t0 = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    at = T(0, 0, a.up)
    if a.only:
        imp.put(piece(a.only)[0], T())
    elif a.wreck:
        imp.BURNT = True
        wrecked(a.fit)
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
    if a.site and not a.only:
        site(a.site)
    else:
        studio(sc)
    if a.people and not a.only:
        people(a.people, a.view)
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    p, q, f = VIEWS[a.view]
    if a.fire:
        pod = [at @ T(*shuttle.PIVOT[n]) @ R(-90 * a.hover, 0, 0) for n in ("PodPort", "PodStarboard")]
        rows = [(m @ Vector((0, 2.2, 0)), .475, 2.2, m.to_3x3() @ Vector((0, 1, 0))) for m in pod]
        imp.jets(a.tex, p, rows + [(at @ Vector((x, y, z - .14)), .27, 1.4, (0, 0, -1)) for x, y, z in shuttle.LIFTS])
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


def studio(sc):
    sun(4.4, (.62, -.42, .66))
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


def sun(power, d):
    su = bpy.data.lights.new("sun", "SUN")
    su.energy, su.angle, su.color = power, .009, (1, .93, .82)
    so = bpy.data.objects.new("sun", su)
    so.rotation_euler = Vector(d).to_track_quat("Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(so)


def site(src):
    """A worn landing place: old slabs breaking up into stony ground, blackened where the jets blow, low hills behind."""
    sc = bpy.context.scene
    sun(3.6, (.62, -.42, .55))
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    t = w.node_tree
    e, mp, tc = t.nodes.new("ShaderNodeTexEnvironment"), t.nodes.new("ShaderNodeMapping"), t.nodes.new("ShaderNodeTexCoord")
    e.image = bpy.data.images.load(f"{src}/sky.hdr")
    mp.inputs["Rotation"].default_value = (0, 0, math.radians(120))
    t.links.new(tc.outputs["Generated"], mp.inputs[0])
    t.links.new(mp.outputs[0], e.inputs[0])
    t.links.new(e.outputs[0], t.nodes["Background"].inputs[0])
    t.nodes["Background"].inputs[1].default_value = .55
    n, half = 260, 420.0
    ax = [half * math.copysign(abs(q) ** 2.6, q) for q in ((2 * i / n - 1) for i in range(n + 1))]
    from mathutils import noise
    v = []
    for x in ax:
        for y in ax:
            r = math.hypot(x, y)
            z = .10 * noise.noise(Vector((x * .13, y * .13, 1))) * min(1, max(0, r - 14) / 10) + .025 * noise.noise(Vector((x * .9, y * .9, 4))) * min(1, max(0, r - 11) / 6)
            z += max(0, r - 90) ** 1.12 * .026 * max(0, .35 + noise.fractal(Vector((x * .008, y * .008, 3)), 1, 2, 6)) - .004
            v.append((x, y, z))
    me = bpy.data.meshes.new("Ground")
    me.from_pydata(v, [], [(i * (n + 1) + j, (i + 1) * (n + 1) + j, (i + 1) * (n + 1) + j + 1, i * (n + 1) + j + 1) for i in range(n) for j in range(n)])
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    m = bpy.data.materials.new("FLAME_ground")
    m.use_nodes = True
    t = m.node_tree
    N, K = t.nodes.new, t.links.new
    b, g = t.nodes["Principled BSDF"], N("ShaderNodeNewGeometry")

    def mth(op, a, c=0.0, d=None, cl=False):
        q = N("ShaderNodeMath")
        q.operation, q.use_clamp = op, cl
        for i, x in enumerate((a, c, d)):
            if isinstance(x, (int, float)):
                q.inputs[i].default_value = x
            elif x is not None:
                K(x, q.inputs[i])
        return q.outputs[0]

    def mix(f, a, c, mode="MIX"):
        q = N("ShaderNodeMix")
        q.data_type, q.blend_type = "RGBA", mode
        for i, x in ((0, f), (6, a), (7, c)):
            if isinstance(x, (float, tuple)):
                q.inputs[i].default_value = x
            else:
                K(x, q.inputs[i])
        return q.outputs[2]

    def img(d, k, size):
        q, vm = N("ShaderNodeTexImage"), N("ShaderNodeVectorMath")
        vm.operation = "SCALE"
        vm.inputs[3].default_value = 1 / size
        K(g.outputs["Position"], vm.inputs[0])
        q.image = bpy.data.images.load(f"{src}/{d}/{k}.jpg", check_existing=True)
        if k != "diff":
            q.image.colorspace_settings.name = "Non-Color"
        K(vm.outputs[0], q.inputs[0])
        return q.outputs[0]

    def noi(s, det=8, ro=.65):
        q = N("ShaderNodeTexNoise")
        q.inputs["Scale"].default_value, q.inputs["Detail"].default_value, q.inputs["Roughness"].default_value = s, det, ro
        K(g.outputs["Position"], q.inputs["Vector"])
        return q.outputs[0]

    xy = N("ShaderNodeSeparateXYZ")
    K(g.outputs["Position"], xy.inputs[0])
    x, y = xy.outputs[0], xy.outputs[1]
    out = mth("MAXIMUM", mth("SUBTRACT", mth("ABSOLUTE", x), 9.5), mth("SUBTRACT", mth("ABSOLUTE", y), 13.0))
    n1, n2 = noi(.35), noi(1.7)
    slab = mth("SUBTRACT", 1.0, mth("MULTIPLY_ADD", mth("ADD", mth("MULTIPLY", out, .30), mth("MULTIPLY_ADD", n1, 5.0, -2.0)), 3.0, -.6, True))   # 1 on the slabs, ragged at the edge
    joint = lambda c, w: mth("LESS_THAN", mth("ABSOLUTE", mth("SUBTRACT", mth("PINGPONG", c, w / 2), 0.0)), mth("MULTIPLY_ADD", n2, .05, .0))   # noqa: E731
    jt = mth("MULTIPLY", mth("MAXIMUM", joint(x, 4.0), joint(y, 4.0)), slab)
    sand = mth("MULTIPLY_ADD", n1, 4.0, -1.75, True)
    col = mix(slab, img("dry_ground_rocks", "diff", 3.2), img("concrete_floor_worn_02", "diff", 3.0))
    col = mix(mth("MULTIPLY", mth("MULTIPLY", sand, slab), .75), col, mix(1.0, img("gravel_concrete", "diff", 2.0), (.78, .70, .58, 1), "MULTIPLY"))
    col = mix(jt, col, (.035, .032, .028, 1))
    so = 0.0
    for px, py, r in [(p[0], p[1], 1.9) for p in shuttle.LIFTS] + [(s * 3.42, 2.8, 3.0) for s in (1, -1)]:
        d = mth("SQRT", mth("ADD", mth("POWER", mth("SUBTRACT", x, px), 2.0), mth("POWER", mth("SUBTRACT", y, py), 2.0)))
        so = mth("MAXIMUM", so, mth("SUBTRACT", 1.0, mth("DIVIDE", mth("ADD", d, mth("MULTIPLY_ADD", n2, 2.4, -1.2)), r), None, True))
    col = mix(mth("MULTIPLY", so, .80), col, (.022, .019, .017, 1))
    K(col, b.inputs["Base Color"])
    ro = mix(slab, img("dry_ground_rocks", "rough", 3.2), img("concrete_floor_worn_02", "rough", 3.0))
    K(ro, b.inputs["Roughness"])
    nm = N("ShaderNodeNormalMap")
    K(mix(slab, img("dry_ground_rocks", "nor_gl", 3.2), img("concrete_floor_worn_02", "nor_gl", 3.0)), nm.inputs["Color"])
    bp = N("ShaderNodeBump")
    bp.inputs["Distance"].default_value = .02
    K(mth("SUBTRACT", mth("MULTIPLY", n2, .5), jt), bp.inputs["Height"])
    K(nm.outputs[0], bp.inputs["Normal"])
    K(bp.outputs[0], b.inputs["Normal"])
    me.materials.append(m)
    sc.collection.objects.link(bpy.data.objects.new("Ground", me))
    import random
    rnd = random.Random(5)
    rocks = []
    for q in range(5):
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=3)
        o = bpy.context.object
        for p in o.data.vertices:
            p.co *= .75 + .55 * noise.fractal(p.co * 1.3 + Vector((q * 9, 0, 0)), 1, 2, 4)
            p.co.z *= .6
        o.data.materials.append(m)
        rocks.append(o.data)
        bpy.data.objects.remove(o)
    for _ in range(900):
        a_, r = rnd.uniform(0, math.tau), 11 + 60 * rnd.random() ** 2
        xx, yy = r * math.cos(a_), r * math.sin(a_)
        if abs(xx) < 10 and abs(yy) < 13:
            continue
        o = bpy.data.objects.new("rock", rnd.choice(rocks))
        o.matrix_world = T(xx, yy, 0) @ R(0, 0, rnd.uniform(0, 360)) @ S(*[rnd.uniform(.03, .10) * (1 + 3 * (rnd.random() > .95))] * 3)
        sc.collection.objects.link(o)


WHERE = {  # collection, x, y, turn (0 faces the bow), height
    "": (("P_Trooper_ready", 2.9, -8.6, 65, 0), ("P_Guard_rest", 3.9, -8.2, -95, 0), ("P_Breaker_ready", -1.1, 8.9, 170, 0), ("P_Trooper_ready", 1.0, 9.3, 205, 0), ("P_Trooper_rest", .45, 6.2, 185, .51), ("P_Guard_ready", 5.9, 6.6, 120, 0)),
    "ramp": (("P_Trooper_ready", -.75, 6.4, 172, .44), ("P_Guard_rest", 1.15, 3.4, 175, 1.0), ("P_Breaker_ready", -3.3, 8.3, 150, 0)), "cabin": (("P_Trooper_rest", -.55, -1.3, 175, 1.0),), "glass": (), "cockpit": (), "air": (("P_Trooper_ready", 7.6, -8.2, 150, 0), ("P_Guard_rest", 8.7, -8.6, 170, 0)), "hullside": (("P_Trooper_rest", 3.55, -1.0, 250, 0),),
    "pod": (("P_Trooper_ready", 5.2, 1.0, 60, 0),)}


def people(blend, view):
    with bpy.data.libraries.load(blend) as (a, b):
        b.collections = [n for n in a.collections if n.startswith("P_")]
    col = {c.name: c for c in b.collections}
    for who, x, y, turn, z in WHERE.get(view, WHERE[""]):
        e = bpy.data.objects.new(who, None)
        e.instance_type, e.instance_collection = "COLLECTION", col[who]
        e.matrix_world = T(x, y, z) @ R(0, 0, turn)
        bpy.context.scene.collection.objects.link(e)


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
