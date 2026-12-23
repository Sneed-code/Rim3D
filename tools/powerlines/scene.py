"""Pictures of a whole power line at eye level (Blender): poles of every size, wires with the game's own sag, a shed with a wall
bracket and a mast, a torn wire as the game's rope lays it (torn.json, from ColonySim/WireRope.h), a person for size.

    blender -b --factory-startup -P tools/powerlines/scene.py -- <textures> <sources> <person.glb> <out folder> <width> <samples> <shot> [...]

shot: line, head, shed, torn.
"""
import json
import math
import os
import random
import sys

import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit  # noqa: E402
import look  # noqa: E402
from rflib import R, T  # noqa: E402

PULL = {"PowerPost": 45, "UtilityPole": 75, "PowerPylon": 160, "Wall": 45}
SHOTS = {
    "line": ((3.6, -8.6, 1.68), (.3, 9, 4.7), 23),
    "head": ((-1.05, -1.75, 3.9), (.12, .25, 4.28), 34),
    "shed": ((-8.9, -7.6, 1.68), (-6.3, -.4, 2.45), 26),
    "torn": ((-11.4, -14.6, 1.62), (-14.6, -8.2, 2.1), 31),
    "drum": ((3.9, 9.5, 7.1), (5.25, 11.5, 7.25), 26),
}
STANDS = {"line": (2.0, -.6, -1.9), "head": (3.2, 4, 0), "shed": (-4.3, -1.5, 2.2), "torn": (-12.6, -7.6, -.9), "drum": (1.0, -1.6, 2.6)}   # x, y, facing
rnd = random.Random(5)
MESH = {}


def height(x, y):
    """The lie of the land: gentle, flat where things stand."""
    far = max(0.0, math.hypot(x - 2, y - 4) - 16)
    return .02 * math.sin(x * 1.7 + y * .6) + .025 * math.sin(y * 1.3 - x * .4) + min(far * .03, 3.0) * (.6 + .4 * math.sin(x * .05 + 1) * math.cos(y * .043))


PATHS = [((-7.5, -.6), (-3.6, -.7)), ((-3.6, -.7), (.2, -.6)), ((.2, -.6), (5.0, 10.6)), ((5.0, 10.6), (13, 35)), ((3.6, -8.6), (.2, -.6)),
         ((-7.5, -.6), (-15, -6.6)), ((-15, -6.6), (-15.8, -7.9))]


def trodden(x, y):
    """0..1: how bare the ground is where people keep walking."""
    d = 99.0
    for (ax, ay), (bx, by) in PATHS:
        t = max(0.0, min(1.0, ((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / ((bx - ax) ** 2 + (by - ay) ** 2)))
        d = min(d, math.hypot(x - ax - t * (bx - ax), y - ay - t * (by - ay)))
    d += .35 * math.sin(x * 1.9 + y) * math.cos(y * 2.3)
    return max(0.0, min(1.0, 1.5 - d / .9))


def link(o):
    bpy.context.scene.collection.objects.link(o)
    return o


def put(name, x, y, yaw=0.0, z=None, scale=(1, 1, 1), base=None):
    """A piece of the kit; its mesh is built once."""
    if name not in MESH:
        o = kit.KIT[name]().build()[""]
        MESH[name] = o.data
        for c in list(o.users_collection):
            c.objects.unlink(o)
    o = link(bpy.data.objects.new(name, MESH[name]))
    o.location = (x, y, height(x, y) if z is None else z)
    o.rotation_euler = (0, 0, yaw)
    o.scale = scale
    return o


def tie(name, x, y, yaw, slot):
    """Where that pole's insulator holds a wire."""
    i = Vector(kit.insulators(name)[slot])
    return Vector((x, y, height(x, y))) + Matrix.Rotation(yaw, 3, "Z") @ i


def wire(points, r=.006):
    """Many short straight pieces of stranded copper, as smooth as the game's."""
    p = kit.new("Wire")
    p.tube([tuple(q) for q in points], r, "PL_Wire", 8)
    o = p.build()[""]
    return o


def grip(at, way):
    o = put("WireGrip", *at)
    o.rotation_mode = "QUATERNION"
    o.rotation_quaternion = way.to_track_quat("X", "Z")


def span(a, b, pull, grips=(True, True)):
    d = math.hypot(b.x - a.x, b.y - a.y)
    sag = d * d / (8 * pull)
    n = 40
    pts = [a.lerp(b, i / n) - Vector((0, 0, 4 * sag * (i / n) * (1 - i / n))) for i in range(n + 1)]
    wire(pts)
    if grips[0]:
        grip(a, (pts[1] - pts[0]).normalized())
    if grips[1]:
        grip(b, (pts[-2] - pts[-1]).normalized())


def land(src):
    """Trodden earth where people walk, grass beyond, both scans; the ground dips and rises."""
    n, size = 160, 190.0
    vs, fs = [], []
    def grid(k):
        t = 2 * k / n - 1
        return math.copysign(abs(t) ** 1.9, t) * size
    for j in range(n + 1):
        for i in range(n + 1):
            x, y = grid(i), grid(j)
            vs.append((x, y, height(x, y)))
    for j in range(n):
        for i in range(n):
            a = j * (n + 1) + i
            fs.append((a, a + 1, a + n + 2, a + n + 1))
    me = bpy.data.meshes.new("Land")
    me.from_pydata(vs, [], fs)
    me.polygons.foreach_set("use_smooth", [True] * len(fs))
    bare = me.attributes.new("bare", "FLOAT", "POINT")
    bare.data.foreach_set("value", [trodden(x, y) for x, y, _ in vs])
    m = bpy.data.materials.new("Land")
    m.use_nodes = True
    nt = m.node_tree
    N = nt.nodes
    b = N["Principled BSDF"]
    pos = N.new("ShaderNodeNewGeometry").outputs["Position"]

    def scan(name, metres):
        mp = N.new("ShaderNodeVectorMath")
        mp.operation = "SCALE"
        mp.inputs["Scale"].default_value = 1 / metres
        nt.links.new(pos, mp.inputs[0])
        out = []
        for k in ("diff", "rough", "nor_gl"):
            f = f"{src}/ph/{name}/{k}.jpg"
            if not os.path.exists(f):
                out.append(None)
                continue
            t = N.new("ShaderNodeTexImage")
            t.image = bpy.data.images.load(f, check_existing=True)
            if k != "diff":
                t.image.colorspace_settings.name = "Non-Color"
            nt.links.new(mp.outputs[0], t.inputs[0])
            out.append(t.outputs[0])
        return out

    def noise(scale, detail=6):
        t = N.new("ShaderNodeTexNoise")
        t.inputs["Scale"].default_value, t.inputs["Detail"].default_value = scale, detail
        nt.links.new(pos, t.inputs["Vector"])
        return t.outputs[0]

    def ramp(x, lo, hi):
        t = N.new("ShaderNodeMapRange")
        t.interpolation_type = "SMOOTHSTEP"
        t.inputs[1].default_value, t.inputs[2].default_value = lo, hi
        nt.links.new(x, t.inputs[0])
        return t.outputs[0]

    def mix(f, a, c):
        t = N.new("ShaderNodeMix")
        t.data_type = "RGBA"
        nt.links.new(f, t.inputs[0])
        nt.links.new(a, t.inputs[6])
        nt.links.new(c, t.inputs[7])
        return t.outputs[2]
    mud, thin, thick = scan("brown_mud_leaves_01", 2.2), scan("sparse_grass", 2.6), scan("leafy_grass", 2.4)
    f1, f2 = ramp(noise(.35), .40, .50), ramp(noise(.16), .36, .50)
    at = N.new("ShaderNodeAttribute")
    at.attribute_name = "bare"
    for k, inp in ((0, "Base Color"), (1, "Roughness")):
        c = mix(at.outputs["Fac"], mix(f2, mix(f1, mud[k], thin[k]), thick[k]), mud[k])
        if k == 0:      # the scans are lit brighter than the kit's; damp earth where feet go
            dim = N.new("ShaderNodeHueSaturation")
            dim.inputs["Value"].default_value, dim.inputs["Saturation"].default_value = .55, .95
            nt.links.new(c, dim.inputs["Color"])
            c = dim.outputs[0]
        nt.links.new(c, b.inputs[inp])
    if mud[2] and thin[2]:
        nm = N.new("ShaderNodeNormalMap")
        nm.space = "WORLD"
        nm.space = "TANGENT"
        nt.links.new(mix(f1, mud[2], thin[2]), nm.inputs["Color"])
        uv = me.uv_layers.new()
        for l in me.loops:
            c = me.vertices[l.vertex_index].co
            uv.data[l.index].uv = (c.x / 2.2, c.y / 2.2)
        nt.links.new(nm.outputs[0], b.inputs["Normal"])
    me.materials.append(m)
    link(bpy.data.objects.new("Land", me))


def plants(src, keep):
    """Grass in tufts, a few shrubs and trees: thick away from where people walk, never on `keep` (x, y, radius)."""
    kinds = {}
    for name in ("grass_medium_01", "fern_02", "shrub_02", "island_tree_01", "island_tree_02"):
        old = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=f"{src}/models/{name}/{name}.gltf")
        got = [o for o in set(bpy.data.objects) - old]
        meshes = sorted((o for o in got if o.type == "MESH" and "_tall_" not in o.name), key=lambda o: o.name)
        for o in meshes:
            o.data.transform(o.matrix_world)
            lo = [min(v.co[a] for v in o.data.vertices) for a in range(3)]
            hi = [max(v.co[a] for v in o.data.vertices) for a in range(3)]
            o.data.transform(Matrix.Translation((-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -lo[2])))
        kinds[name] = [o.data for o in meshes if len(o.data.polygons) > 20] or [o.data for o in meshes]
        for o in got:
            for c in list(o.users_collection):
                c.objects.unlink(o)

    def scatter(name, count, near, far, s0, s1, clear=1.0):
        for _ in range(count):
            a, d = rnd.uniform(0, 2 * math.pi), near + (far - near) * rnd.random() ** .8
            x, y = d * math.cos(a) - 2, d * math.sin(a) + 2
            if any(math.hypot(x - kx, y - ky) < kr * clear for kx, ky, kr in keep) or rnd.random() < trodden(x, y) * 1.3:
                continue
            o = link(bpy.data.objects.new(name, rnd.choice(kinds[name])))
            s = rnd.uniform(s0, s1)
            o.location, o.rotation_euler, o.scale = (x, y, height(x, y) - .02), (0, 0, rnd.uniform(0, 6.28)), (s, s, s * rnd.uniform(.85, 1.15))
    scatter("grass_medium_01", 9000, .5, 26, 1.0, 2.6)
    scatter("grass_medium_01", 9000, 20, 80, 1.8, 3.4)
    scatter("fern_02", 60, 6, 40, .7, 1.3, 1.6)
    scatter("shrub_02", 110, 12, 80, .8, 1.8, 2.2)
    scatter("island_tree_01", 46, 34, 110, .8, 1.3, 4)
    scatter("island_tree_02", 46, 34, 110, .8, 1.3, 4)


def shed():
    """A plank wall 3 m high with a tin roof behind it: something to fasten a wire to."""
    p = kit.new("Shed")
    j = p.rng.uniform
    for side in range(2):
        x = -2.4
        while x < 2.4:
            w = j(.14, .19)
            top = 2.98 + j(-.015, .01)
            if side == 0:
                p.box((x + w / 2, 0, top / 2 + .05), (w - .006, .026, top - .1), "PL_Pole", .003, rot=(0, 0, j(-.4, .4)))
                p.box((x + w, -.02, top / 2 + .05), (.045, .02, top - .1), "PL_Pole", .003)
                for z in (.35, 1.5, 2.72):
                    p.bolt((x + w / 2 + j(-.02, .02), -.013, z + j(-.012, .012)), (0, -1, 0), .0045, "RF_Dark")
            else:
                y = .02 + (x + 2.4) / 4.8 * 3.4 + w / 2
                top += .06 + y * .09        # up to the slope of the roof
                p.box((2.4, y, top / 2 + .05), (.026, w - .006, top - .1), "PL_Pole", .003)
            x += w
    for x in (-2.42, 2.42):
        p.box((x, -.02, 1.52), (.09, .07, 3.0), "PL_Pole", .005)
    p.box((0, .0, .03), (5.0, .30, .16), "BS_Stone", .02)
    n = 5.2 / .076
    p.box((2.44, 1.72, 3.185), (.05, 3.9, .12), "PL_Pole", .004, rot=(math.degrees(math.atan(.35 / 3.88)), 0, 0))
    prof = [(-2.6 + i * .076 / 4, 3.07 + .009 * math.cos(math.pi * i / 2)) for i in range(int(n * 4))]
    p.rings([[(x, -.28, z) for x, z in prof] + [(x, -.28, z - .0025) for x, z in reversed(prof)],
             [(x, 3.6, z + .35) for x, z in prof] + [(x, 3.6, z + .3475) for x, z in reversed(prof)]], "PL_Zinc", grain=(0, 1, 0))
    p.box((0, -.05, 2.99), (4.9, .05, .10), "PL_Pole", .004)
    return p


kit.KIT["Shed"] = shed


def person(path):
    """Stands someone in the scene; gives back how to move them."""
    old = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in set(bpy.data.objects) - old]
    acts = [a for a in bpy.data.actions if "idle" in a.name.lower()]
    for o in new:
        if o.type == "ARMATURE" and acts:
            o.animation_data_create()
            for t in o.animation_data.nla_tracks:
                t.mute = True
            o.animation_data.action = acts[0]
            if hasattr(o.animation_data, "action_slot") and acts[0].slots:
                o.animation_data.action_slot = acts[0].slots[0]
    bpy.context.scene.frame_set(20)
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    zs = [(o.matrix_world @ v.co).z for o in new if o.type == "MESH" for v in o.evaluated_get(dg).data.vertices]
    e = link(bpy.data.objects.new("Person", None))
    s = 1.78 / (max(zs) - min(zs))
    for o in new:
        if o.parent is None:
            o.parent = e
    e.scale = (s, s, s)
    return lambda x, y, yaw: (setattr(e, "location", (x, y, height(x, y) - min(zs) * s)), setattr(e, "rotation_euler", (0, 0, yaw)))


def main():
    a = sys.argv[sys.argv.index("--") + 1:]
    tex, src, who, out, width, samples, shots = a[0], a[1], a[2], a[3], int(a[4]), int(a[5]), a[6:]
    kit.rflib.TEX, kit.SRC = tex, src
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = look.stage(src)
    sc.cycles.samples = samples
    for o in sc.objects:
        if o.type == "LIGHT" and o.data.type == "SUN":
            o.data.energy *= 1.8        # a clear afternoon: shadows show the lie of things
    land(src)
    # The line, from the shed's wall away into the distance.
    poles = [("PowerPost", 0.0, 0.0), ("UtilityPole", 5.2, 11.5), ("UtilityPole", 13.5, 36.0), ("PowerPylon", 24.0, 64.0)]
    lines = []
    for i, (n, x, y) in enumerate(poles):
        q = [poles[k] for k in (i - 1, i + 1) if 0 <= k < len(poles)]
        dx, dy = (q[-1][1] - (q[0][1] if len(q) > 1 else x), q[-1][2] - (q[0][2] if len(q) > 1 else y))
        lines.append(math.atan2(dy, dx) - math.pi / 2)
        put(n, x, y, lines[i])
    for i in range(3):
        (n0, x0, y0), (n1, x1, y1) = poles[i], poles[i + 1]
        for k in range(2 if i == 0 else 4):
            s0 = k if n0 != "UtilityPole" else k
            k0, k1 = s0 % len(kit.insulators(n0)), (k if n1 != "UtilityPole" or i else (0, 1)[k]) % len(kit.insulators(n1))
            span(tie(n0, x0, y0, lines[i], k0), tie(n1, x1, y1, lines[i + 1], k1), min(PULL[n0], PULL[n1]))
    # The shed: a bracket on its wall and a mast over it, each with its wire to the post.
    sx, sy, turn = -6.4, .9, math.radians(8)
    put("Shed", sx, sy, turn)
    m = Matrix.Translation((sx, sy, height(sx, sy))) @ Matrix.Rotation(turn, 4, "Z")
    at = m @ Vector((1.5, -.013 - .24, 2.68))
    put("WireBracket", at.x, at.y, turn, at.z)
    span(at, tie(*poles[0], lines[0], 0), 45)
    head = m @ Vector((-1.2, .35, 3.09 + 1.8))
    way = (tie(*poles[0], lines[0], 0) - head)      # the near insulator, as the game picks it: the far one's wire would cut the pole
    yaw = math.atan2(way.y, way.x) + math.pi
    foot = height(sx, sy) + 3.115
    put("WireMastHead", head.x, head.y, yaw, head.z)
    put("WireMastPipe", head.x, head.y, yaw, head.z - .42, (1, 1, head.z - .42 - foot))
    put("WireMastFoot", head.x, head.y, yaw, foot)
    span(head, tie(*poles[0], lines[0], 0), 45)
    # Another post whose wire was torn.
    tx, ty = -15.6, -7.4
    put("PowerPost", tx, ty, math.radians(100))
    top = tie("PowerPost", tx, ty, math.radians(100), 0)
    with open(os.path.join(HERE, "torn.json"), encoding="utf-8") as f:
        lie = json.load(f)["lying"]
    go = Matrix.Rotation(math.radians(-24), 3, "Z")
    pts = [top + go @ Vector((x, y, z - 4.42)) for x, y, z in lie]
    pts = [Vector((q.x, q.y, max(q.z, height(q.x, q.y) + .008))) for q in pts]
    fine = []
    for i in range(len(pts) - 1):
        a0, b0, c0, d0 = pts[max(i - 1, 0)], pts[i], pts[i + 1], pts[min(i + 2, len(pts) - 1)]
        for k in range(5):
            t = k / 5
            fine.append(.5 * (2 * b0 + (c0 - a0) * t + (2 * a0 - 5 * b0 + 4 * c0 - d0) * t * t + (3 * b0 - a0 - 3 * c0 + d0) * t ** 3))
    fine.append(pts[-1])
    wire(fine)
    end = put("WireTornEnd", *pts[-1])
    end.rotation_mode, end.rotation_quaternion = "QUATERNION", (pts[-1] - pts[-2]).normalized().to_track_quat("X", "Z")
    grip(top, (pts[1] - pts[0]).normalized())
    stand = person(who)
    plants(src, [(x, y, 1.0) for _, x, y in poles] + [(sx + d, sy + e, 1.3) for d in (-2, -1, 0, 1, 2) for e in (-1.4, .2, 1.5, 3)] + [(tx, ty, .5), (3.6, -8.6, 1.8), (2.6, -5.5, 1.2), (-8.9, -7.6, 2.0),
               (-7.6, -4.6, 1.4), (-1.5, -4, 1.4), (0, -1.6, 1.0), (-12.6, -13.2, 1.8), (-13.8, -10.5, 1.5), (-1.05, -1.75, 1)])
    cam = link(bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam")))
    cam.data.clip_end = 600
    sc.camera = cam
    sc.render.resolution_x, sc.render.resolution_y = width, int(width * .62)
    sc.render.image_settings.file_format = "PNG"
    for s in shots:
        stand(*STANDS[s])
        look.shoot(sc, cam, SHOTS[s], f"{out}/scene_{s}.png")


if __name__ == "__main__":
    main()
