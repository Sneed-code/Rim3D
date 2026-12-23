"""Oil works: a whole works laid out in map cells and rendered (Blender / bpy; previews only).

    python3 -I tools/oil/works.py <textures> <sources> <out folder> <width> <samples> <view> [...]

The pipes are put together by the same rules as UOilSubsystem::BuildPipes, from the machines' real ports (data/defs/Things/Oil.json),
so a picture also shows whether everything meets. Cells are the sim's (y north); Blender's y is turned over.
"""
import json
import math
import os
import random
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import look  # noqa: E402
import kit  # noqa: E402
from mathutils import Matrix, Vector, noise  # noqa: E402

rflib = kit.rflib
YAW = {"N": 0, "E": 90, "S": 180, "W": -90}
SIDES = {"N": (0, 1), "E": (1, 0), "S": (0, -1), "W": (-1, 0)}
BITS = {(0, 1): 1, (1, 0): 2, (0, -1): 4, (-1, 0): 8}
with open(os.path.join(HERE, "../../data/defs/Things/Oil.json")) as _f:
    DEFS = {d["defName"]: d for d in json.load(_f)}

MACHINES = [("OilRefinery", 0, 0, "N"), ("PumpJack", -32, -2, "N"), ("PumpJack", -24, -1, "N"), ("PumpJack", -28, -11, "S"),
            ("CrudeTank", -18, -1, "N"), ("WaterPump", -10, 12, "N"), ("FuelTank", 15, -5, "N"), ("FuelTankSmall", 22, 2, "N"),
            ("FuelPump", 26, 2, "N"), ("GasTank", 11, 6, "N"), ("GasPowerPlant", 17, 10, "N")]
WELLS = [(-30.5, 4.5), (-22.5, 5.5), (-26.5, -10.5)]
VALVES = {(-1, 1), (-1, 4), (9, 1), (9, 4), (-10, 11), (-16, -2), (-28, -3), (13, 5), (24, 1)}
POSTS = {(-13, -3): "E", (-7, -3): "E"}
BURIED = {(-10, 9): "S", (-10, 6): "N"}
RUNS = [((-31, -3), (-14, -3)), ((-27, -4), (-27, -4)), ((-23, -2), (-23, -2)), ((-16, -2), (-16, -2)), ((-6, -3), (-4, -3)), ((-4, -3), (-4, 1)), ((-4, 1), (-1, 1)),
        ((-10, 11), (-10, 10)), ((-10, 5), (-10, 4)), ((-10, 4), (-1, 4)), ((9, 1), (26, 1)), ((17, 0), (17, 0)), ((9, 4), (13, 4)), ((13, 5), (13, 5)), ((13, 11), (16, 11))]
VIEWS = {   # camera, target (cells x, y and metres up), lens
    "far": ((-7, 44, 13), (-3, 0, 1.5), 26), "field": ((-20.5, 17.5, 1.75), (-27.0, 0, 1.9), 24), "tar": ((-20.0, 9.0, 1.6), (-22.9, 4.9, .55), 26),
    "front": ((1.5, 24.5, 1.75), (4.4, 3, 4.0), 24), "pipes": ((-3.2, 8.3, 1.7), (-1.8, 1.4, .5), 28), "raised": ((-8.2, 3.4, 1.7), (-9.6, -3.0, 2.2), 20),
    "depot": ((27.5, 12.0, 1.75), (16, 0, 1.9), 24), "gas": ((9.0, 20, 1.75), (15.5, 9, 2.4), 22), "pump": ((-12.6, 16.4, 1.6), (-9.2, 12.6, .7), 28),
    "valve": ((-2.2, 5.9, 1.25), (-.6, 4.5, .55), 34),
}


def b(x, y, z=0.0):
    return Vector((x, -y, z))


def turned(cell, w, h, rot):
    x, y = cell
    return {"N": (x, y), "E": (y, w - 1 - x), "S": (w - 1 - x, h - 1 - y), "W": (h - 1 - y, x)}[rot]


def way(side, rot):
    x, y = SIDES[side]
    return {"N": (x, y), "E": (y, -x), "S": (-x, -y), "W": (-y, x)}[rot]


def between(name, p, q, length, middle, coll):
    """A piece made along x from p to q, as OilBetween."""
    d = q - p
    L = d.length
    x = d / L
    y = Vector((0, 0, 1)).cross(x)
    M = Matrix((x, y, x.cross(y))).transposed().to_4x4() @ Matrix.Scale(L / length, 4, (1, 0, 0))
    M.translation = (p + q) / 2 if middle else p
    put(name, M, coll)


def put(name, M, coll, pose=None):
    p, obs = look.lib(name)
    for key, ob in obs.items():
        q = bpy.data.objects.new(f"{name}.{key}", ob.data)
        q.matrix_world = M @ Matrix.Translation(p.objs[key].pivot) @ ((pose or {}).get(key) or Matrix.Identity(4))
        coll.objects.link(q)


def pipework(coll):
    pipes = {}
    for (x0, y0), (x1, y1) in RUNS:
        for x in range(min(x0, x1), max(x0, x1) + 1):
            for y in range(min(y0, y1), max(y0, y1) + 1):
                pipes[(x, y)] = "Valve" if (x, y) in VALVES else "Pipe"
    pipes.update({c: "Post" for c in POSTS})
    pipes.update({c: "Buried" for c in BURIED})
    arms = {c: 0 for c in pipes}
    for (x, y), role in pipes.items():
        for (dx, dy), bit in BITS.items():
            o = pipes.get((x + dx, y + dy))
            behind = lambda c, d: pipes[c] != "Buried" or SIDES[BURIED[c]] == (-d[0], -d[1])
            if o and behind((x, y), (dx, dy)) and behind((x + dx, y + dy), (-dx, -dy)):
                arms[(x, y)] |= bit
    lone = []
    for name, mx, my, rot in MACHINES:
        d = DEFS[name]
        w, h = d["size"]
        joined = 0
        for port in d["oil"]["ports"]:
            c = turned(port["at"], w, h, rot)
            v = way(port["side"], rot)
            n = (mx + c[0] + v[0], my + c[1] + v[1])
            if n in arms:
                arms[n] |= BITS[(-v[0], -v[1])]
                joined += 1
        if not joined:
            lone.append(name)
    print("machines no pipe joins:", lone, flush=True)
    for (x, y), role in pipes.items():
        mid = b(x + .5, y + .5)
        a = arms[(x, y)]
        on = [s for s in SIDES if a & BITS[SIDES[s]]]
        edge = lambda s: b(x + .5 + SIDES[s][0] * .5, y + .5 + SIDES[s][1] * .5)
        if role == "Buried":
            put("OI_P_Mouth", Matrix.Translation(mid) @ Matrix.Rotation(math.radians(YAW[BURIED[(x, y)]]), 4, "Z"), coll)
        elif role == "Post":
            east = POSTS[(x, y)] in "EW"
            put("OI_P_Post", Matrix.Translation(mid) @ Matrix.Rotation(math.radians(90 if east else 0), 4, "Z"), coll)
            up = Vector((0, 0, kit.ZT - kit.ZP))
            for k in range(1, 7):
                o = (x + k, y) if east else (x, y + k)
                if o in POSTS:
                    for i in range(k):
                        s = Vector((1, 0, 0)) if east else Vector((0, -1, 0))
                        between("OI_P_Flange" if i == k // 2 and k > 2 else "OI_P_Straight", mid + up + s * i, mid + up + s * (i + 1), 1, True, coll)
                    break
            if on:
                for s in on:
                    between("OI_P_Arm", mid, edge(s), .5, False, coll)
                put("OI_P_Riser", Matrix.Translation(mid), coll)
                put("OI_P_Hub", Matrix.Translation(mid), coll)
                put("OI_P_HubTop", Matrix.Translation(mid + up), coll)
        elif role == "Valve":
            ns = bool(a & 5) and (not a & 10 or a & 5 == 5)
            between("OI_P_Valve", edge("S" if ns else "W"), edge("N" if ns else "E"), 1, True, coll)
            for s in on:
                if (s in "NS") != ns:
                    between("OI_P_Arm", mid, edge(s), .5, False, coll)
        elif a in (5, 10):
            beat = (y if a == 5 else x) % 6
            between("OI_P_Cradle" if beat % 3 == 0 else "OI_P_Flange" if beat == 1 else "OI_P_Straight", edge(on[1] if a == 5 else "W"), edge(on[0] if a == 5 else "E"), 1, True, coll)
        elif len(on) == 2:
            yaw = {3: 0, 6: 90, 12: 180, 9: -90}[a]
            put("OI_P_Elbow", Matrix.Translation(mid) @ Matrix.Rotation(math.radians(yaw), 4, "Z"), coll)
        elif len(on) == 1:
            between("OI_P_Arm", mid, edge(on[0]), .5, False, coll)
            between("OI_P_Cap", mid, edge(on[0]), .5, False, coll)
        else:
            put("OI_P_Hub", Matrix.Translation(mid), coll)
            for s in on:
                between("OI_P_Arm", mid, edge(s), .5, False, coll)
    return pipes


def edge_of(i, t):
    """The sim's tarEdge."""
    a, c, d = (1.7 + i * 2.1, 4.0 + i, .6 + i * 3.3)
    return 2.4 * (1 + .13 * math.sin(2 * t + a) + .09 * math.sin(3 * t + c) + .05 * math.sin(7 * t + d))


def pool(i, x, y, coll):
    rnd = random.Random(i)
    n = 56
    for slot, rings, rough in (("OI_Tar", ((.002, .045), (.2, .04), (.42, .034), (.62, .03), (.8, .026), (.93, .026)), .12),
                               ("OI_Crust", ((.86, .014), (.92, .042), (.98, .07), (1.05, .076), (1.13, .05), (1.22, .016), (1.33, -.05)), 1.0)):
        v, f = [], []
        for r, z in rings:
            for k in range(n):
                t = 2 * math.pi * k / n
                q = rnd.random() - .5
                o = edge_of(i, t) * r * (1 + rough * .05 * q)
                v.append((x + math.cos(t) * o, -(y + math.sin(t) * o), z + rough * q * .03))
        for r in range(len(rings) - 1):
            f += [(r * n + (k + 1) % n, r * n + k, (r + 1) * n + k, (r + 1) * n + (k + 1) % n) for k in range(n)]
        me = bpy.data.meshes.new("Pool")
        me.from_pydata(v, [], f)
        uv = me.uv_layers.new(name="UVMap")
        for l in me.loops:
            p = me.vertices[l.vertex_index].co
            uv.data[l.index].uv = (p.x / 2, p.y / 2)
        for p in me.polygons:
            p.use_smooth = True
        me.materials.append(rflib.material(slot))
        coll.objects.link(bpy.data.objects.new("Pool", me))
    for k in range(4):
        t, o = rnd.uniform(0, 6.28), math.sqrt(rnd.random()) * .8
        look.place("OI_TarBubble", x + math.cos(t) * o * edge_of(i, t), -(y + math.sin(t) * o * edge_of(i, t)), 0, .028, coll)
    for k in range(6):
        t = 6.283 * (k + rnd.uniform(-.35, .35)) / 6
        o = edge_of(i, t) * rnd.uniform(.96, 1.16)
        look.place("OI_TarLumps", x + math.cos(t) * o, -(y + math.sin(t) * o), rnd.uniform(0, 360), .02, coll)


def ground(src, coll, blocked):
    me = bpy.data.meshes.new("Ground")
    N, S = 160, 260.0
    v = []
    for a in range(N + 1):
        for c in range(N + 1):
            x, y = -S / 2 + S * a / N, -S / 2 + S * c / N
            d = max(0, max(abs(x + 3) - 34, abs(y + 2) - 22))
            z = -.004 + 1.6 * min(1, d / 50) * (.5 + .5 * math.sin(x * .05 + 1) * math.cos(y * .06))
            pond = math.hypot((x + 11) / 13, (y + 22.4) / 7.4)
            z -= .9 * max(0, min(1, (1.02 - pond) * 3.2))
            v.append((x, y, z))
    me.from_pydata(v, [], [(a * (N + 1) + c, (a + 1) * (N + 1) + c, (a + 1) * (N + 1) + c + 1, a * (N + 1) + c + 1) for a in range(N) for c in range(N)])
    uv = me.uv_layers.new()
    for l in me.loops:
        p = me.vertices[l.vertex_index].co
        uv.data[l.index].uv = (p.x / 2.6, p.y / 2.6)
    for p in me.polygons:
        p.use_smooth = True
    m = bpy.data.materials.new("Ground")
    m.use_nodes = True
    nt = m.node_tree
    bs = nt.nodes["Principled BSDF"]
    lk = nt.links.new

    def img(a, k, nc=False):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(f"{src}/ph/{a}/{k}.jpg", check_existing=True)
        if nc:
            n.image.colorspace_settings.name = "Non-Color"
        return n

    def mask(scale, lo, hi, seed):
        n = nt.nodes.new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value, n.inputs["Detail"].default_value = scale, 9
        mp = nt.nodes.new("ShaderNodeMapping")
        mp.inputs["Location"].default_value = (seed, seed, 0)
        lk(nt.nodes.new("ShaderNodeNewGeometry").outputs["Position"], mp.inputs[0])
        lk(mp.outputs[0], n.inputs["Vector"])
        r = nt.nodes.new("ShaderNodeValToRGB")
        r.color_ramp.elements[0].position, r.color_ramp.elements[1].position = lo, hi
        lk(n.outputs["Fac"], r.inputs[0])
        return r.outputs[0]

    def mix(f, p, q):
        n = nt.nodes.new("ShaderNodeMix")
        n.data_type = "RGBA"
        lk(f, n.inputs["Factor"])
        lk(p, n.inputs["A"])
        lk(q, n.inputs["B"])
        return n.outputs["Result"]
    earth = img("brown_mud_leaves_01", "diff").outputs[0]
    col = mix(mask(.35, .42, .58, 0), img("sparse_grass", "diff").outputs[0], img("leafy_grass", "diff").outputs[0])
    col = mix(mask(.16, .30, .46, 7), earth, col)
    hsv = nt.nodes.new("ShaderNodeHueSaturation")
    hsv.inputs["Value"].default_value = .62
    hsv.inputs["Hue"].default_value = .55
    hsv.inputs["Saturation"].default_value = 1.1
    lk(col, hsv.inputs["Color"])
    lk(hsv.outputs[0], bs.inputs["Base Color"])
    lk(img("brown_mud_leaves_01", "rough", True).outputs[0], bs.inputs["Roughness"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    lk(img("brown_mud_leaves_01", "nor", True).outputs[0], nm.inputs["Color"])
    lk(nm.outputs[0], bs.inputs["Normal"])
    me.materials.append(m)
    coll.objects.link(bpy.data.objects.new("Ground", me))
    # the pond the pump drinks from
    w = bpy.data.meshes.new("Pond")
    w.from_pydata([(-26, -31, -.28), (4, -31, -.28), (4, -14, -.28), (-26, -14, -.28)], [], [(0, 1, 2, 3)])
    wm = bpy.data.materials.new("Pond")
    wm.use_nodes = True
    q = wm.node_tree.nodes["Principled BSDF"]
    q.inputs["Base Color"].default_value = (.035, .05, .035, 1)
    q.inputs["Roughness"].default_value = .04
    wn = wm.node_tree.nodes.new("ShaderNodeTexNoise")
    wn.inputs["Scale"].default_value = 2.5
    bp = wm.node_tree.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value, bp.inputs["Distance"].default_value = .12, .05
    wm.node_tree.links.new(nt and wn.outputs["Fac"], bp.inputs["Height"])
    wm.node_tree.links.new(bp.outputs[0], q.inputs["Normal"])
    w.materials.append(wm)
    coll.objects.link(bpy.data.objects.new("Pond", w))

    rnd = random.Random(11)
    import scene as robotics  # tools/robotics

    def wet(x, y):
        return math.hypot((x + 11) / 13, (y + 22.4) / 7.4)

    def free(x, y, r):
        return not any(x0 - r < x < x1 + r and y0 - r < y < y1 + r for x0, y0, x1, y1 in blocked) and wet(x, y) > 1.0 + r * .02

    def scatter(name, count, near, far, size, room, low=.55, keep=None):
        c, new, _ = robotics.model(src, name)
        tops = [o for o in new if o.type == "MESH"]
        done = 0
        for k in range(count * 12):
            if done >= count:
                break
            x, y = rnd.uniform(-far - 3, far - 3), rnd.uniform(-far - 2, far)
            d = max(abs(x + 3) - 32, abs(y + 1) - 19)
            if d < near or not free(x, y, room) or (keep and not keep(x, y)):
                continue
            o = tops[done % len(tops)]
            q = bpy.data.objects.new(name, o.data)
            s = size / max(o.dimensions) * rnd.uniform(low, 1.25)
            t = o.matrix_world.copy()
            t.translation = (0, 0, 0)
            dd = max(0, max(abs(x + 3) - 34, abs(y + 2) - 22))
            z = 1.6 * min(1, dd / 50) * (.5 + .5 * math.sin(x * .05 + 1) * math.cos(y * .06))
            q.matrix_world = Matrix.Translation((x, y, z - .03)) @ Matrix.Rotation(rnd.uniform(0, 6.28), 4, "Z") @ Matrix.Scale(s, 4) @ t
            coll.objects.link(q)
            done += 1
    tufts = lambda x, y: noise.noise(Vector((x * .22, y * .22, 3))) * .8 + noise.noise(Vector((x * .9, y * .9, 9))) * .5 > rnd.uniform(-.55, .3)
    track = lambda x, y: not (abs(x + 10 - .1 * y) < 1.9 and y > -13) and not (abs(y + 8.6 - .6 * math.sin(x * .2)) < 1.7)
    scatter("grass_medium_01", 26000, -99, 38, .42, .35, keep=lambda x, y: tufts(x, y) and track(x, y))
    scatter("fern_02", 900, -14, 46, 1.0, 2.2, keep=lambda x, y: tufts(x, y) and track(x, y))
    scatter("shrub_02", 420, -6, 56, 2.2, 3.0, keep=track)
    scatter("calathea_orbifolia_01", 420, -8, 44, 1.0, 2.0, keep=track)
    trees = lambda x, y: y > 20 or abs(x + 3) > 40
    scatter("island_tree_01", 150, 8, 95, 11, 6, keep=trees)
    scatter("island_tree_02", 150, 6, 95, 10, 6, keep=trees)


def main():
    tex, src, out = sys.argv[1:4]
    width, samples = int(sys.argv[4]), int(sys.argv[5])
    sc, cam = look.setup(tex, src, width, round(width * .5625), samples)
    works, land = look.new("Works"), look.new("Land")
    blocked = []
    for k, (name, mx, my, rot) in enumerate(MACHINES):
        w, h = DEFS[name]["size"]
        if rot in "EW":
            w, h = h, w
        blocked.append((mx, -my - h, mx + w, -my))
        pose = look.jack_pose((1.0, 3.6, 5.2)[k % 3])[0] if name == "PumpJack" else None
        put(name, Matrix.Translation(b(mx + w / 2, my + h / 2)) @ Matrix.Rotation(math.radians(YAW[rot]), 4, "Z"), works, pose)
    pipes = pipework(works)
    blocked += [(x + .15, -y - .85, x + .85, -y - .15) for x, y in pipes]
    for i, (x, y) in enumerate(WELLS):
        pool(i, x, y, works)
        blocked.append((x - 3, -y - 3, x + 3, -y + 3))
    # what the refinery has filled, stood where haulers pick it up
    rnd = random.Random(3)
    for i, (x, y) in enumerate(((1.4, 8.2), (2.1, 8.3), (1.8, 8.95), (2.75, 8.8), (-21.0, -.6), (-20.4, -1.3))):
        look.place("Chemfuel" if i < 3 else "CrudeOil", x, -y, rnd.uniform(0, 360), 0, works)
    for i in range(7):
        look.place("Plastic", 4.6 + .62 * (i % 3) + rnd.uniform(-.04, .04), -8.4 - .42 * (i % 2), 90 + rnd.uniform(-7, 7), .15 * (i // 3), works)
    blocked.append((.6, -9.8, 7, -7))
    ground(src, land, blocked)
    os.makedirs(out, exist_ok=True)
    for v in sys.argv[6:]:
        at, to, lens = VIEWS[v]
        look.aim(cam, b(*at), b(*to), lens)
        sc.render.filepath = f"{out}/{v}.jpg"
        bpy.ops.render.render(write_still=True)
        print("VIEW", v, flush=True)


if __name__ == "__main__":
    main()
