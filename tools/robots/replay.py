"""Film a fight the sim really played, with the finished models: blender -b --factory-startup -P replay.py -- <clip.json> [first last]

clip.json: {"log": jsonl (rt/dump: one line a step), "from": step, "steps": n, "machines": {"<id>": "<def>"}, "models": dir, "tex": dir, "sky": hdr,
 "sun": [az, el], "ground": scan, "cams": [{"at": frame, "pos": [x, y, z], "look": [x, y, z] | "<id>", "lens": mm, "off": [x, y, z]}],
 "out": folder, "size": [w, h], "samples": n, "fps": 30, "every": 1}
Positions are sim metres (x east, y north). The parts move as RobotSubsystem moves them in the game.
"""
import json
import math
import os
import random
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector

A = sys.argv[sys.argv.index("--") + 1:]
J = json.load(open(A[0]))
HERE = os.path.dirname(os.path.abspath(__file__))
ROBOTS = json.load(open(os.path.join(HERE, "../../assets/robots.json")))["robots"]
sys.argv = [sys.argv[0], "--", "/dev/null"]
LOG = [json.loads(s) for s in open(J["log"])][J["from"]:J["from"] + J["steps"]]
EVERY = J.get("every", 1)
FRAMES = int((len(LOG) - 2) / EVERY)
rng = random.Random(4)
TEX = J["tex"]
KEYS = "id x y z yaw pitch roll tilt gear spin turret gun firing phase health vx vy".split()
TURN = Matrix.Rotation(math.radians(-90), 4, "Z")   # kit frame (nose +x) to the models' (nose -y)

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene


def key(o, path, f, index=-1):
    o.keyframe_insert(path, index=index, frame=f)


def linear(o):
    ad = o.animation_data
    if ad and ad.action:
        for layer in ad.action.layers:
            for strip in layer.strips:
                for bag in strip.channelbags:
                    for c in bag.fcurves:
                        for k in c.keyframe_points:
                            k.interpolation = "CONSTANT" if c.data_path.startswith(("hide", "scale", "energy")) else "LINEAR"
                            if k.interpolation == "CONSTANT":
                                k.co.x -= .3      # switched between two pictures, never inside one's shutter time


def pose(o, m, f, last={}):
    loc, q, _ = m.decompose()
    if o.name in last and last[o.name].dot(q) < 0:
        q.negate()
    last[o.name] = q
    o.rotation_mode = "QUATERNION"
    o.location, o.rotation_quaternion = loc, q
    key(o, "location", f)
    key(o, "rotation_quaternion", f)


def scan_material(asset, tile, second=None):
    """Bare ground from one scan, grown over by a second in patches."""
    m = bpy.data.materials.new(asset)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    got = []
    for name, size in ((asset, tile), (second or asset, tile * .8)):
        mp = nt.nodes.new("ShaderNodeMapping")
        nt.links.new(tc.outputs["Object"], mp.inputs[0])
        mp.inputs["Scale"].default_value = (1 / size,) * 3
        row = []
        for k in ("Color", "Roughness", "NormalGL"):
            t = nt.nodes.new("ShaderNodeTexImage")
            t.image = bpy.data.images.load(f"{TEX}/{name}/{name}_2K-JPG_{k}.jpg", check_existing=True)
            if k != "Color":
                t.image.colorspace_settings.name = "Non-Color"
            nt.links.new(mp.outputs[0], t.inputs[0])
            row.append(t.outputs[0])
        got.append(row)

    def patches(scale, detail, lo, hi, to=(0, 1)):
        q, r = nt.nodes.new("ShaderNodeTexNoise"), nt.nodes.new("ShaderNodeMapRange")
        q.inputs["Scale"].default_value, q.inputs["Detail"].default_value = scale, detail
        nt.links.new(tc.outputs["Object"], q.inputs["Vector"])
        for k, v in zip(("From Min", "From Max", "To Min", "To Max"), (lo, hi, *to)):
            r.inputs[k].default_value = v
        nt.links.new(q.outputs[0], r.inputs[0])
        return r.outputs[0]
    grown = patches(.22, 9, .40, .52)
    mixed = []
    for a, c in zip(*got):
        x = nt.nodes.new("ShaderNodeMix")
        x.data_type = "RGBA"
        nt.links.new(grown, x.inputs[0])
        nt.links.new(a, x.inputs[6])
        nt.links.new(c, x.inputs[7])
        mixed.append(x.outputs[2])
    hsv = nt.nodes.new("ShaderNodeHueSaturation")
    hsv.inputs["Saturation"].default_value = .8
    nt.links.new(patches(.09, 4, .3, .7, (.6, 1.25)), hsv.inputs["Value"])
    nt.links.new(mixed[0], hsv.inputs["Color"])
    nt.links.new(hsv.outputs[0], b.inputs["Base Color"])
    nt.links.new(mixed[1], b.inputs["Roughness"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(mixed[2], nm.inputs["Color"])
    nt.links.new(nm.outputs[0], b.inputs["Normal"])
    return m


def glow_material(name, colour, power):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    e, o = nt.nodes.new("ShaderNodeEmission"), nt.nodes.new("ShaderNodeOutputMaterial")
    e.inputs[0].default_value, e.inputs[1].default_value = (*colour, 1), power
    nt.links.new(e.outputs[0], o.inputs[0])
    return m


def puff_material(name, colour, glow=0.0):
    """A soft ball of smoke: clear at its rim, broken up by noise, thinned by the object's own alpha (object colour)."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    n = {k: nt.nodes.new(t) for k, t in dict(out="ShaderNodeOutputMaterial", mix="ShaderNodeMixShader", clear="ShaderNodeBsdfTransparent",
         face="ShaderNodeLayerWeight", noise="ShaderNodeTexNoise", oi="ShaderNodeObjectInfo", tc="ShaderNodeTexCoord", add="ShaderNodeVectorMath").items()}
    if glow:
        s = nt.nodes.new("ShaderNodeEmission")
        s.inputs[0].default_value, s.inputs[1].default_value = (*colour, 1), glow
    else:
        s = nt.nodes.new("ShaderNodeBsdfDiffuse")
        s.inputs[0].default_value = (*colour, 1)
    n["noise"].inputs["Scale"].default_value = 2.6
    n["noise"].inputs["Detail"].default_value = 7
    n["face"].inputs[0].default_value = 0.5

    def math_(op, a, b):
        q = nt.nodes.new("ShaderNodeMath")
        q.operation, q.use_clamp = op, op != "SUBTRACT"
        for i, v in enumerate((a, b)):
            if isinstance(v, (int, float)):
                q.inputs[i].default_value = v
            else:
                nt.links.new(v, q.inputs[i])
        return q.outputs[0]
    nt.links.new(n["tc"].outputs["Object"], n["add"].inputs[0])
    nt.links.new(n["oi"].outputs["Random"], n["add"].inputs[1])
    nt.links.new(n["add"].outputs[0], n["noise"].inputs["Vector"])
    core = math_("POWER", math_("SUBTRACT", 1.0, n["face"].outputs["Facing"]), 2.4)
    broken = math_("MULTIPLY", math_("SUBTRACT", n["noise"].outputs[0], 0.42), 3.6)
    a = math_("MULTIPLY", math_("MULTIPLY", core, broken), n["oi"].outputs["Alpha"])
    nt.links.new(a, n["mix"].inputs[0])
    nt.links.new(n["clear"].outputs[0], n["mix"].inputs[1])
    nt.links.new(s.outputs[0], n["mix"].inputs[2])
    nt.links.new(n["mix"].outputs[0], n["out"].inputs[0])
    return m


def small(path, size=2048):
    """The 4096 maps at half size: this film never gets close enough to need more."""
    q = path.replace(".png", f"_{size}.jpg")
    if not os.path.exists(q) or os.path.getmtime(q) < os.path.getmtime(path):
        from PIL import Image
        Image.open(path).convert("RGB").resize((size, size), Image.LANCZOS).save(q, quality=93)
    return q


# ---- the light and the ground ----
w = bpy.data.worlds.new("w")
sc.world = w
w.use_nodes = True
nt = w.node_tree
env = nt.nodes.new("ShaderNodeTexEnvironment")
env.image = bpy.data.images.load(J["sky"])
mp, tc = nt.nodes.new("ShaderNodeMapping"), nt.nodes.new("ShaderNodeTexCoord")
nt.links.new(tc.outputs["Generated"], mp.inputs[0])
mp.inputs["Rotation"].default_value[2] = math.radians(J.get("skyturn", 0))
nt.links.new(mp.outputs[0], env.inputs[0])
nt.links.new(env.outputs[0], nt.nodes["Background"].inputs[0])
nt.nodes["Background"].inputs[1].default_value = J.get("skypower", 1.0)
s = bpy.data.objects.new("s", bpy.data.lights.new("s", "SUN"))
s.data.energy, s.data.angle, s.data.color = J.get("sunpower", 3.0), 0.02, (1, 0.94, 0.85)
az, el = [math.radians(v) for v in J["sun"]]
s.rotation_euler = Vector((math.cos(az) * math.cos(el), math.sin(az) * math.cos(el), math.sin(el))).to_track_quat("Z", "Y").to_euler()
sc.collection.objects.link(s)
first = {m[0]: dict(zip(KEYS, m)) for m in LOG[0]["m"]}
mid = Vector((sum(m["x"] for m in first.values()) / len(first), sum(m["y"] for m in first.values()) / len(first), 0))
bpy.ops.mesh.primitive_plane_add(size=700, location=mid)
bpy.context.object.data.materials.append(scan_material(J.get("ground", "Ground103"), 2.4, J.get("grown", "Grass004")))



def scatter(asset, count, near, far, size, clear):
    """Copies of a Poly Haven plant or rock strewn round the place, off the machines' paths and the camera."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=f"{J['props']}/{asset}/{asset}.gltf")
    got = [o for o in bpy.data.objects if o not in before]
    kinds = [o for o in got if o.type == "MESH"]
    col = bpy.data.collections.new(asset)
    for o in kinds:
        mw = o.matrix_world.copy()
        o.parent = None
        o.matrix_world = mw
        c = o.location.copy() if len(kinds) > 1 else Vector()
        o.location -= Vector((c.x, c.y, 0))
        for q in list(o.users_collection):
            q.objects.unlink(o)
        col.objects.link(o)
    r = random.Random(asset)
    paths = [(q[1], q[2]) for row in LOG[::10] for q in row["m"] if q[3] < 6]
    eyes = [c["pos"] for c in J["cams"] if "ride" not in c]
    made = 0
    while made < count:
        a, d = r.uniform(0, 6.283), near + (far - near) * r.random() ** (.6 if far > 60 else .5)
        x, y = mid.x + d * math.cos(a), mid.y + d * math.sin(a)
        if any(math.hypot(x - px, y - py) < clear for px, py in paths) or any(math.hypot(x - e[0], y - e[1]) < max(.8, clear) for e in eyes):
            made += .02
            continue
        o = r.choice(kinds)
        i = bpy.data.objects.new(asset, o.data)
        i.matrix_world = Matrix.Translation((x, y, -.02)) @ Matrix.Rotation(r.uniform(0, 6.283), 4, "Z") @ Matrix.Scale(size * r.uniform(.7, 1.35), 4) @ Matrix(o.matrix_basis.to_3x3().to_4x4())
        sc.collection.objects.link(i)
        made += 1


for q in J.get("scatter", []):
    scatter(*q)

SMOKE = puff_material("smoke", (.035, .033, .031))
DUST = puff_material("dust", (.30, .25, .18))
FIRE = puff_material("fire", (1.0, .33, .07), 14)
TRACE = glow_material("trace", (1.0, .55, .2), 25)
CHARGE = glow_material("charge", (.45, .75, 1.0), 40)
SPARK = glow_material("spark", (1.0, .7, .35), 40)
bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=3, radius=1)
BALL = bpy.context.object.data
bpy.data.objects.remove(bpy.context.object)
for p in BALL.polygons:
    p.use_smooth = True


def ball(name, mat):
    me = BALL.copy()
    me.materials.append(mat)
    return me


BALLS = {k: ball(k, m) for k, m in dict(smoke=SMOKE, dust=DUST, fire=FIRE).items()}


def puff(kind, f, at, going, r0, r1, life, alpha):
    """One puff: born at frame f, drifting, growing from r0 to r1, thinning out over `life` frames."""
    if f >= FRAMES:
        return
    o = bpy.data.objects.new(kind, BALLS[kind])
    sc.collection.objects.link(o)
    o.rotation_euler = [rng.uniform(0, 6) for _ in range(3)]
    o.visible_shadow = kind != "fire"
    for k, v in ((f - 1, True), (f, False), (f + life, True)):
        o.hide_render = v
        key(o, "hide_render", k)
    n = 5
    for i in range(n + 1):
        u = i / n
        g = f + u * life
        o.location = Vector(at) + Vector(going) * (u * life / 30) * (1 - .35 * u) + Vector((0, 0, .5 * u * u * life / 30))
        o.delta_scale = (r0 + (r1 - r0) * (1 - (1 - u) ** 2),) * 3
        o.color = (1, 1, 1, alpha * (1 - u) ** (1.2 if kind != "fire" else .7))
        key(o, "location", g)
        key(o, "delta_scale", g)
        key(o, "color", g)
    linear(o)


def chips(f, at, way, count, power, size, mat):
    for _ in range(count):
        bpy.ops.mesh.primitive_cube_add(size=1)
        o = bpy.context.object
        o.data.materials.append(mat)
        o.scale = [size * rng.uniform(.3, 1.4) for _ in range(3)] if mat is not SPARK else (size, size, size * 6)
        o.rotation_mode = "XYZ"
        v = Vector(way) + Vector((rng.gauss(0, 1), rng.gauss(0, 1), abs(rng.gauss(0, 1)) + .4)) * power
        p = Vector(at)
        spin = [rng.uniform(-9, 9) for _ in range(3)]
        for k in range(-1, 60):
            g = f + k
            o.hide_render = k < 0 or (mat is SPARK and k > 14)
            key(o, "hide_render", g)
            if k >= 0:
                o.location = p
                if mat is SPARK:
                    o.rotation_euler = v.to_track_quat("Z", "Y").to_euler()
                else:
                    o.rotation_euler = [a * k / 30 for a in spin]
                key(o, "location", g)
                key(o, "rotation_euler", g)
                v.z -= 9.8 / 30
                p = p + v / 30
                if p.z < .03:
                    p.z = .03
                    v = Vector((v.x * .5, v.y * .5, -v.z * .25))
                    spin = [a * .5 for a in spin]
        linear(o)


# ---- the machines ----
def about(pivot, q):
    p = Vector(pivot)
    return Matrix.Translation(p) @ q.to_matrix().to_4x4() @ Matrix.Translation(-p)


def noseup(deg):
    return Quaternion((0, 1, 0), math.radians(-deg))


UP = Vector((0, 0, 1))
METAL = bpy.data.materials.new("scrap")
METAL.use_nodes = True
METAL.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.03, .028, .025, 1)
SHOTS = []       # for the sound track: [frame, id, what, x, y, z]


def looks(mats):
    """Every colour, surface and normal map becomes three (clean, damaged, burnt), mixed by two numbers."""
    dials = []
    for m in mats:
        nt = m.node_tree
        dmg, brn = nt.nodes.new("ShaderNodeValue"), nt.nodes.new("ShaderNodeValue")
        dmg.name, brn.name = "dmg", "brn"
        dmg.outputs[0].default_value = brn.outputs[0].default_value = 0
        for t in [t for t in nt.nodes if t.type == "TEX_IMAGE"]:
            base = bpy.path.abspath(t.image.filepath)
            cs = t.image.colorspace_settings.name
            t.image = bpy.data.images.load(small(base), check_existing=True)
            t.image.colorspace_settings.name = cs
            outs = [l.to_socket for l in t.outputs[0].links]
            last = t.outputs[0]
            for tag, dial in (("Damaged", dmg), ("Burnt", brn)):
                g = base.replace(".png", f"_{tag}.png")
                x = nt.nodes.new("ShaderNodeMix")
                x.data_type = "RGBA"
                nt.links.new(dial.outputs[0], x.inputs[0])
                nt.links.new(last, x.inputs[6])
                if os.path.exists(g):
                    q = nt.nodes.new("ShaderNodeTexImage")
                    q.image = bpy.data.images.load(small(g), check_existing=True)
                    q.image.colorspace_settings.name = cs
                    nt.links.new(q.outputs[0], x.inputs[7])
                elif "Emissive" in base:
                    x.inputs[7].default_value = (0, 0, 0, 1)
                else:
                    nt.links.new(last, x.inputs[7])
                last = x.outputs[2]
            for q in outs:
                nt.links.new(last, q)
        dials.append((nt, dmg, brn))
    return dials


def film(mid_, name):
    cfg = ROBOTS[name]
    with bpy.data.libraries.load(f"{J['models']}/{name}/{name}.blend") as (a, b):
        b.objects = a.objects
    obs = {}
    for o in b.objects:
        sc.collection.objects.link(o)
        obs[o.name.split(".")[0]] = o
    bpy.context.view_layer.update()
    rest = {n: o.matrix_world.copy() for n, o in obs.items()}
    for o in obs.values():
        o.parent = None
    mats = {s.material for o in obs.values() for s in o.material_slots}
    dials = looks(mats)
    hold = {}
    for p in cfg["parts"]:
        if p.get("role") == "spin":       # blades turn on their own, fast, under a holder that follows the machine
            e = bpy.data.objects.new(f"h{mid_}{p['name']}", None)
            sc.collection.objects.link(e)
            hold[p["name"]] = e
    flash = []
    energy = cfg.get("energy", False)
    for _ in cfg["muzzles"]:
        me = BALLS["fire"].copy()         # a soft tongue of fire, not a hard shape
        me.transform(Matrix.Diagonal((.06, .06, .05, 1) if energy else (.085, .085, .32, 1)))
        c = bpy.data.objects.new("flash", me)
        sc.collection.objects.link(c)
        if energy:
            me.materials[0] = CHARGE
        lamp = bpy.data.objects.new("l", bpy.data.lights.new("l", "POINT"))
        lamp.data.color, lamp.data.shadow_soft_size = ((.5, .8, 1) if energy else (1, .7, .4)), .08
        sc.collection.objects.link(lamp)
        flash.append((c, lamp))
    runL = runR = rotor = barrels = barrelV = heat = sway = swayV = 0.0
    kick, nxt, lastv, lastyaw = [0.0, 0.0], 0, 0.0, None
    off, wreckAt, crashAt = {}, None, None
    burst, was = 0, None
    shedAt = {p["name"]: p["shed"] for p in cfg["parts"] if p.get("shed")}
    turning = 0.0
    for step, row in enumerate(LOG):
        m = next((dict(zip(KEYS, q)) for q in row["m"] if q[0] == mid_), None)
        if m is None:
            break
        f = step / EVERY
        dt = 1 / 30
        yaw = m["yaw"]
        turned = 0 if lastyaw is None else (yaw - lastyaw + math.pi) % (2 * math.pi) - math.pi
        lastyaw = yaw
        speed = m["vx"] * math.cos(yaw) + m["vy"] * math.sin(yaw)
        turning += (max(-2, min(2, turned / dt)) - turning) * .2
        rnd = turned * cfg.get("trackWidthM", .8) * .5
        runL += speed * dt - rnd
        runR += speed * dt + rnd
        rotor += m["spin"] * cfg.get("rpm", 0) * 6 * dt
        shot = bool(m["firing"])
        if shot:
            kick[nxt & 1] = 1.0
            heat = min(1, heat + .05)
            SHOTS.append([f, mid_, "shot", m["x"], m["y"], m["z"]])
        barrelV += ((2160 if m["firing"] or burst > 0 else 0) - barrelV) * .15
        burst = 25 if shot else burst - 1
        barrels += barrelV * dt
        heat = max(0, heat - .12 * dt)
        push = max(-12, min(12, (speed - lastv) / dt))
        lastv = speed
        for _ in range(4):
            swayV += (-160 * sway - 3.2 * swayV - 55 * push - (260 if shot else 0)) * dt / 4
            sway += swayV * dt / 4
        sway = max(-28, min(28, sway))
        wreck, crashing = m["phase"] == 7, m["phase"] == 6
        frame = Matrix.Translation((m["x"], m["y"], m["z"])) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(math.radians(-m["pitch"]), 4, "Y") @ Matrix.Rotation(math.radians(m["roll"]), 4, "X")
        vel = Vector((m["vx"], m["vy"], (m["z"] - was["z"]) * 30 if was else 0))
        local = {}
        for i, p in enumerate(cfg["parts"]):
            n, r, pv, amt = p["name"], p.get("role", ""), p["pivot"], p.get("amount", 0)
            side = -1 if pv[1] > 0 else 1        # the game's side: right is +
            t, draw, turn = Matrix.Identity(4), True, 0.0
            if r == "yaw":
                t = about(pv, Quaternion(UP, m["turret"]))
            elif r == "pitch":
                t = about(pv, noseup(-14 if wreck else m["gun"]))
            elif r == "recoil":
                k = kick[1 if len(cfg["muzzles"]) > 1 and side > 0 else 0]
                t = Matrix.Translation((-amt * k * k * (3 - 2 * k), 0, 0))
            elif r == "barrels":
                t = about(pv, Quaternion((1, 0, 0), math.radians(barrels)))
            elif r == "spin":
                turn = rotor * amt + 37 * i
            elif r == "tilt":
                t = about(pv, noseup(-cfg.get("ringDegrees", 0) * m["tilt"] - side * turning * 5 + (1.1 * math.sin(step / 30 * 2.3 + i) if m["spin"] > .5 else 0)))
            elif r == "gear":
                t = about(pv, noseup(cfg.get("gearDegrees", 0) * (1 - m["gear"])))
            elif r == "track":
                q = (runR if side > 0 else runL) / cfg["trackPitchM"]
                draw = int(math.floor((q - math.floor(q)) * 4 + .5)) & 3 == int(amt)
            elif r == "leg":
                go = min(1, abs(speed) / 3)
                t = about(pv, noseup((1 if pv[0] > 0 else -1) * (go * 2.6 * math.sin(runL * 2.1 + i * 2.1) * math.sin(runR * 1.3 + i) + ((9 + 5 * side) if wreck else 0))))
            elif r == "wheel":
                t = about(pv, noseup(-math.degrees((runR if side > 0 else runL) / cfg["wheelRadiusM"])))
            elif r == "scan":
                t = about(pv, Quaternion(UP, .6 * math.sin(step / 30 * .9) * abs(math.sin(step / 30 * .37))))
            elif r == "sway":
                t = about(pv, noseup(sway))
            elif r == "vane":
                t = about(pv, noseup(max(-22, min(22, m["pitch"] * .6 - side * turning * 9))))
            elif r == "heat":
                h = max(0, min(1, (heat - .15) / .55))
                t = about(pv, Quaternion((1, 0, 0), math.radians(side * 38 * h * h * (3 - 2 * h))))
            local[n] = (local[p["parent"]] if p.get("parent") else Matrix.Identity(4)) @ t
            world = frame @ local[n]
            if n in shedAt and n not in off and m["health"] < shedAt[n] and step:
                out = (frame.to_3x3() @ (Vector(pv) - Vector((0, 0, pv[2] * .6)))).normalized()
                off[n] = [world.copy(), vel + out * rng.uniform(1.8, 4) + Vector((0, 0, rng.uniform(1.6, 4.2))), [rng.uniform(-7, 7) for _ in range(3)], Vector(pv), 0]
                SHOTS.append([f, mid_, "part", m["x"], m["y"], m["z"]])
                chips(int(f), world @ Vector(pv), vel * .5, 14, 3.0, .012, SPARK)
                puff("smoke", int(f), world @ Vector(pv), vel * .3, .08, .5, 26, .7)
            if n in off:      # torn off: it flies, tumbles, drops and lies there
                q = off[n]
                q[4] += 1
                centre = q[0] @ q[3]
                rot = Quaternion(Vector(q[2]).normalized(), Vector(q[2]).length * dt).to_matrix().to_4x4()
                q[0] = Matrix.Translation(centre + q[1] * dt) @ rot @ Matrix.Translation(-centre) @ q[0]
                q[1].z -= 9.8 * dt
                if (q[0] @ q[3]).z < .10 and q[1].z < 0:
                    q[1] = Vector((q[1].x * .45, q[1].y * .45, -q[1].z * .22))
                    q[2] = [a * .4 for a in q[2]]
                world = q[0]
            elif p.get("parent") in off:
                world = off[p["parent"]][0]
            o = obs[n]
            tgt = world @ TURN.inverted() @ rest[n]
            if n in hold:
                h = hold[n]
                pivot = TURN @ Vector(pv)
                pose(h, world @ TURN.inverted() @ Matrix.Translation(pivot), f)
                if step == 0:
                    o.parent = h
                    o.matrix_parent_inverse = Matrix.Identity(4)
                    inner = Matrix.Translation(-pivot) @ rest[n]
                    o.location, o.rotation_mode = inner.translation, "XYZ"
                    if inner.translation.length > 1e-4:     # the mesh keeps the machine's frame: turn it about the pivot
                        o.data = o.data.copy()
                        o.data.transform(inner)
                        o.location = (0, 0, 0)
                o.rotation_euler = (0, 0, math.radians(turn))
                key(o, "rotation_euler", f)
            else:
                pose(o, tgt, f)
            if r == "track":
                o.hide_render = not draw
                key(o, "hide_render", f)
        # shots
        for i, (c, lamp) in enumerate(flash):
            on = shot and i == (nxt % len(flash))
            tip = frame @ (local["Gun"]) @ Matrix.Translation(cfg["muzzles"][i])
            c.matrix_world = tip @ Matrix.Rotation(rng.uniform(0, 6), 4, "X") @ Matrix.Translation((.2, 0, 0)) @ Matrix.Rotation(math.radians(90), 4, "Y")
            c.rotation_mode = "XYZ"
            c.scale = (rng.uniform(.8, 1.4),) * 3 if on else (0, 0, 0)
            lamp.location = tip.translation
            lamp.data.energy = (120 if energy else 90) if on else 0
            for path in ("location", "rotation_euler", "scale"):
                key(c, path, f)
            key(lamp, "location", f)
            lamp.data.keyframe_insert("energy", frame=f)
            if on and not energy and step % 2 == 0:
                puff("dust", int(f), tip.translation, (tip.to_3x3() @ Vector((1.5, 0, .3))), .03, .22, 14, .25)
        if shot:
            nxt += 1
        kick = [max(0, k - 11 * dt) for k in kick]
        # hurt: smoke; dying: fire and a black trail; hitting the ground: it goes up
        smokeat = frame @ Vector(cfg["smoke"][step % len(cfg["smoke"])])
        if crashing:
            if crashAt is None:
                crashAt = step
                SHOTS.append([f, mid_, "fail", m["x"], m["y"], m["z"]])
                for _ in range(7):
                    puff("fire", int(f), smokeat + Vector([rng.gauss(0, .12) * cfg["sizeM"] ** .5 for _ in range(3)]), vel * .6, .1, .28 * cfg["sizeM"] ** .6, 12, 1)
                chips(int(f), smokeat, vel, 26, 5, .015, SPARK)
            puff("smoke", int(f), smokeat, vel * .15, .07 * cfg["sizeM"] ** .7, .42 * cfg["sizeM"] ** .7, 55, .85)
            puff("fire", int(f), smokeat, vel * .5, .04 * cfg["sizeM"] ** .7, .13 * cfg["sizeM"] ** .7, 7, .9)
        elif not wreck and m["health"] < .5 and step % 3 == 0:
            puff("smoke", int(f), smokeat, vel * .3 + Vector((0, 0, .6)), .04, .35, 40, .5 * (1 - m["health"]))
        if wreck and wreckAt is None and step:
            wreckAt = step
            SHOTS.append([f, mid_, "crash", m["x"], m["y"], m["z"]])
            z = cfg["sizeM"] ** .75
            c = frame.translation + Vector((0, 0, .3 * z))
            for _ in range(26):
                d = Vector((rng.gauss(0, 1), rng.gauss(0, 1), abs(rng.gauss(0, .8)))).normalized()
                puff("fire", int(f), c + d * .25 * z, d * 3.2 * z, .14 * z, rng.uniform(.25, .55) * z, rng.randint(8, 16), 1)
            for _ in range(18):
                d = Vector((rng.gauss(0, 1), rng.gauss(0, 1), abs(rng.gauss(.4, .8)))).normalized()
                puff("smoke", int(f) + rng.randint(3, 9), c + d * .4 * z, d * 1.7 * z, .2 * z, rng.uniform(.5, 1.1) * z, rng.randint(60, 100), .75)
            for _ in range(22):
                a = rng.uniform(0, 6.283)
                puff("dust", int(f), c + Vector((math.cos(a), math.sin(a), -.6)) * .4 * z, Vector((math.cos(a), math.sin(a), .12)) * 5 * z, .1 * z, rng.uniform(.4, .8) * z, 40, .22)
            chips(int(f), c, vel * .3, 34, 6 * z ** .5, .05 * z, METAL)
            chips(int(f), c, vel * .3, 50, 8, .015, SPARK)
            boom = bpy.data.objects.new("boom", bpy.data.lights.new("boom", "POINT"))
            sc.collection.objects.link(boom)
            boom.location, boom.data.color, boom.data.shadow_soft_size = c + Vector((0, 0, 1)), (1, .55, .2), .5
            for k, e in ((-1, 0), (0, 2500), (2, 1600), (5, 700), (9, 200), (14, 0)):
                boom.data.energy = e * z
                boom.data.keyframe_insert("energy", frame=f + k)
        if wreck and wreckAt is not None and (step - wreckAt) % 2 == 0:
            z = cfg["sizeM"] ** .6
            q = frame @ Vector(cfg["fire"][0])
            puff("fire", int(f), q + Vector((rng.gauss(0, .1), rng.gauss(0, .1), 0)) * z, (0, 0, 1.1), .10 * z, .16 * z, 12, .9)
            puff("smoke", int(f), q, (.35, .1, 1.5), .10 * z, .6 * z, 70, .7)
        for tree, dmg, brn in dials:
            dmg.outputs[0].default_value = 1.0 if m["health"] < .55 or crashing or wreck else 0.0
            brn.outputs[0].default_value = 1.0 if wreck else 0.0
            if step % 5 == 0 or wreckAt == step or crashAt == step:
                tree.keyframe_insert('nodes["dmg"].outputs[0].default_value', frame=f)
                tree.keyframe_insert('nodes["brn"].outputs[0].default_value', frame=f)
        was = m
    for o in list(obs.values()) + list(hold.values()) + [x for c in flash for x in c] + [c[1].data for c in flash]:
        linear(o)


for k, name in J["machines"].items():
    film(int(k), name)
    print("FILM", name, flush=True)

# Bullets: a pool of streaks, each step's projectiles in turn.
most = max((len(r["p"]) for r in LOG), default=0)
for i in range(0 if J.get("tracer") == "none" else min(most, 14)):
    bpy.ops.mesh.primitive_cylinder_add(vertices=6, radius=.012, depth=1)
    o = bpy.context.object
    o.data.materials.append(TRACE if J.get("tracer", "bullet") == "bullet" else CHARGE)
    o.visible_shadow = False
    o.cycles.use_motion_blur = False
    for step, r in enumerate(LOG):
        if i < len(r["p"]):
            x, y, z, vx, vy, vz = r["p"][i]
            v = Vector((vx, vy, vz))
            eye = max((c for c in J["cams"] if c["at"] <= step / EVERY), key=lambda c: c["at"])["pos"]
            far = (Vector((x, y, z)) - Vector(eye)).length
            thick = 0 if far < 7 else min(1.6, far / 25)     # one flying past the lens is only a pale smear
            o.location, o.rotation_euler, o.scale = (x, y, z), v.to_track_quat("Z", "Y").to_euler(), (thick, thick, max(.4, min(1.6, v.length * .6)) if thick else 0)
            key(o, "location", step / EVERY)
            key(o, "rotation_euler", step / EVERY)
        else:
            o.scale = (0, 0, 0)
        key(o, "scale", step / EVERY)
    ad = o.animation_data.action
    for layer in ad.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for c in bag.fcurves:
                    for k in c.keyframe_points:
                        k.interpolation = "CONSTANT"
                        k.co.x -= .3

# ---- the camera ----
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
sc.collection.objects.link(cam)
sc.camera = cam
aim = None
EYES = []
for f in range(FRAMES):
    cut = max((c for c in J["cams"] if c["at"] <= f), key=lambda c: c["at"])
    to = cut.get("to")
    u = 0
    if to:
        nextat = min([c["at"] for c in J["cams"] if c["at"] > f] + [FRAMES])
        u = (f - cut["at"]) / max(1, nextat - cut["at"])
        u = u * u * (3 - 2 * u)
    pos = Vector(cut["pos"]).lerp(Vector(to), u) if to else Vector(cut["pos"])
    look = cut["look"]
    row = LOG[int(f * EVERY + .5)]["m"]

    def where(k):
        m = next(dict(zip(KEYS, q)) for q in row if str(q[0]) == str(k))
        return Vector((m["x"], m["y"], m["z"]))
    if "ride" in cut:         # moves along with a machine
        pos = pos + where(cut["ride"])
    want = (where(look) if isinstance(look, str) else Vector(look)) + Vector(cut.get("off", (0, 0, .3)))
    aim = want if aim is None or f == cut["at"] else aim.lerp(want, cut.get("follow", .35))   # a hand on the camera: a little late
    EYES.append([*pos, math.atan2(aim.y - pos.y, aim.x - pos.x)])
    shake = Vector([math.sin(f * a) * .006 * (aim - pos).length ** .5 for a in (.31, .47, .23)])
    pose(cam, Matrix.Translation(pos) @ (aim + shake - pos).to_track_quat("-Z", "Y").to_matrix().to_4x4(), f)
    cam.data.lens = cut.get("lens", 50)
    cam.data.keyframe_insert("lens", frame=f)
linear(cam)
if cam.data.animation_data:
    for layer in cam.data.animation_data.action.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for c in bag.fcurves:
                    for k in c.keyframe_points:
                        k.interpolation = "CONSTANT"
cam.data.clip_end = 900

os.makedirs(J["out"], exist_ok=True)
json.dump({"events": SHOTS, "eyes": EYES}, open(os.path.join(J["out"], "events.json"), "w"))
sc.render.engine = "CYCLES"
sc.cycles.samples = J.get("samples", 14)
sc.cycles.use_adaptive_sampling = True
sc.cycles.adaptive_threshold = .05
sc.cycles.use_denoising = True
sc.cycles.max_bounces, sc.cycles.transparent_max_bounces = J.get("bounces", [4, 24])
sc.cycles.caustics_reflective = sc.cycles.caustics_refractive = False
sc.render.use_persistent_data = True
sc.render.use_motion_blur = True
sc.render.motion_blur_shutter = J.get("shutter", .3)
sc.render.resolution_x, sc.render.resolution_y = J.get("size", [1280, 720])
sc.view_settings.view_transform = "AgX"
sc.view_settings.look = "AgX - Medium High Contrast"
sc.view_settings.exposure = J.get("exposure", 0)
sc.render.image_settings.file_format = "JPEG"
sc.render.image_settings.quality = 94
a, b = (int(A[1]), int(A[2])) if len(A) > 2 else (0, FRAMES - 1)
import time
for f in range(a, b + 1, int(A[3]) if len(A) > 3 else 1):
    path = os.path.join(J["out"], f"{f:04d}.jpg")
    if os.path.exists(path):
        continue
    t = time.time()
    sc.frame_set(f)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)
    print(f"FRAME {f} {time.time() - t:.1f}s", flush=True)
