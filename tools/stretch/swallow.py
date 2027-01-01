"""A Serpentrix swallows a whole egg, as the stretching-skin rule moves it (docs/design/skin-stretch.md). Preview film, no Unreal.
    blender -b --python tools/stretch/swallow.py -- <work> <body.npz> <middles.png> <stretch.so> <out folder> <first> <last> <step> <views> <width> <samples>
<work> is the folder of tools/kin (kin files, colours made by gameview.py in gp/). VIEWS: near, far, close, joined by commas."""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "makehuman")]
from mh_kin import follow, settled  # noqa: E402
from rule import Rule, spread  # noqa: E402

WORK, BODY, MIDDLES, LIB, OUT = sys.argv[sys.argv.index("--") + 1:][:5]
FIRST, LAST, STEP, VIEWS, WIDTH, SAMPLES = sys.argv[sys.argv.index("--") + 6:][:6]
SEX, KIN, FPS = "CreatorMale", "snake", 24
SHEET = 4096
os.makedirs(OUT, exist_ok=True)

# ---- the body ----
B = np.load(BODY)
Z = np.load(f"{WORK}/out/kin_{KIN}_{SEX}.npz")
REST = B["p"].astype(float)
W = B["w"].astype(float)
W /= np.maximum(W.sum(1, keepdims=True), 1e-6)
GROUPS = [str(g) for g in B["groups"]]
HEADS = {str(n): h.astype(float) for n, h in zip(B["bones"], B["heads"])}
CUTS = np.r_[0, np.cumsum(B["ls"])]
FACES = [tuple(map(int, B["lv"][a:b])) for a, b in zip(CUTS[:-1], CUTS[1:])]
EASE = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((np.asarray(x, float) - a) / (b - a), 0, 1))  # noqa: E731

# The lower jaw swings about its joint, which sits far back as a snake's does; the face unit says how much each point goes along.
HINGE = np.array([0, -0.075, 1.600])
down = Z["teeth_open"][Z["teeth_low"] > 0.5].mean(0).astype(float)
JAW = EASE(0.36, 0.86, np.clip(B["jaw"].astype(float) @ down / (down @ down), 0, 1))
NECK, HEAD = W[:, GROUPS.index("neck_01")], W[:, GROUPS.index("head")]
CHEST = np.clip(1 - NECK - HEAD, 0, 1)
# How much each part gives: throat and jaw skin fully, skull hardly, ribs a little.
SOFT = np.clip(NECK + HEAD * (0.12 + 0.88 * np.maximum(JAW, EASE(1.575, 1.535, REST[:, 2]))) + CHEST * 0.55, 0, 1)
GAPE = math.radians(58)


def about(p, at, deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    q = p - at
    return np.stack([q[:, 0], c * q[:, 1] - s * q[:, 2], s * q[:, 1] + c * q[:, 2]], 1) + at


def turned_z(p, at, deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    q = p - at
    return np.stack([c * q[:, 0] - s * q[:, 1], s * q[:, 0] + c * q[:, 1], q[:, 2]], 1) + at


def gape(p, share, radians, side):
    """The jaw down by `radians`, and its tip a little to one side."""
    a = np.asarray(share) * radians
    c, s = np.cos(a), np.sin(a)
    q = p - HINGE
    out = np.stack([q[:, 0] + side * np.asarray(share) * np.clip(-q[:, 1] / 0.16, 0, 1), c * q[:, 1] - s * q[:, 2], s * q[:, 1] + c * q[:, 2]], 1)
    return out + HINGE


def posed(p, head, neck, pose):
    """Skinned by neck and head; `pose`: neck back, head back, head round (degrees)."""
    low = about(p, HEADS["neck_01"], -pose[0])
    joint = about(HEADS["head"][None], HEADS["neck_01"], -pose[0])[0]
    top = turned_z(about(low, joint, -pose[1]), joint, pose[2])
    return p + (low - p) * neck[:, None] + (top - p) * head[:, None]


ARMS = {side: [i for i, g in enumerate(GROUPS) if g.endswith("_" + side) and g.startswith(("upperarm", "lowerarm", "hand", "arm_soft", "index", "middle", "ring", "pinky", "thumb"))] for side in "lr"}


def arms_down(p, w):
    """From the bodies' own rest, arms half out, to arms hanging."""
    out = p.copy()
    for side, way in (("l", 1), ("r", -1)):
        c, s = math.cos(math.radians(27)), math.sin(math.radians(27)) * way
        at = HEADS["upperarm_" + side]
        q = p - at
        new = np.stack([c * q[:, 0] + s * q[:, 2], q[:, 1], -s * q[:, 0] + c * q[:, 2]], 1) + at
        out += (new - p) * w[:, ARMS[side]].sum(1)[:, None]
    return out


STAND = arms_down(REST, W)

# ---- the way down: points in the resting body, how far each swings with the jaw, and its bones (head, neck) ----
KNOTS = np.array([[0, -0.330, 1.572], [0, -0.250, 1.572], [0, -0.170, 1.568], [0, -0.108, 1.550], [0, -0.078, 1.510], [0, -0.064, 1.462], [0, -0.022, 1.400], [0, 0.030, 1.325]])
KNOT_JAW = np.array([0.50, 0.50, 0.44, 0.15, 0, 0, 0, 0])
KNOT_HEAD = np.array([1, 1, 1, 0.75, 0.25, 0, 0, 0])
KNOT_NECK = np.array([0, 0, 0, 0.25, 0.75, 0.60, 0.10, 0])

# Inside the mouth: skin that cannot be seen with the jaw shut, found by looking outwards from it.
tree = BVHTree.FromPolygons(REST.tolist(), FACES)
normal = np.zeros_like(REST)
quad = np.array([f if len(f) == 4 else (*f, f[2]) for f in FACES])
flat = np.cross(REST[quad[:, 2]] - REST[quad[:, 0]], REST[quad[:, 3]] - REST[quad[:, 1]])
for k in range(4):
    np.add.at(normal, quad[:, k], flat)
normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-12)
mouth = np.zeros(len(REST))
rays = np.random.default_rng(1).normal(size=(24, 3))
rays /= np.linalg.norm(rays, axis=1, keepdims=True)
for i in np.flatnonzero((HEAD > 0.5) & (np.abs(REST[:, 2] - 1.57) < 0.05) & (REST[:, 1] < -0.02)):
    ways = rays * np.sign(rays @ normal[i])[:, None]
    hit = [tree.ray_cast(Vector(REST[i] + normal[i] * 5e-4), Vector(q), 0.4)[0] is not None for q in ways]
    mouth[i] = float(EASE(0.80, 0.97, np.mean(hit)))
INSIDE = mouth
# The underside of the jaw and throat: it hangs under the thing, never folds up over it.
UNDER = (1 - INSIDE) * EASE(0.1, -0.5, normal[:, 2]) * EASE(1.49, 1.515, REST[:, 2]) * np.maximum(JAW, EASE(1.560, 1.548, REST[:, 2])) * EASE(-0.075, -0.095, REST[:, 1])
UNDER += INSIDE * EASE(-0.1, 0.5, normal[:, 2]) * JAW * 0.95           # and the mouth's floor with it
# The scales of lips and face sit tight: only from 1 cm behind the lips do they begin to part.
rim = REST[INSIDE > 0.3]
BEHIND = np.array([np.sqrt(((rim - q) ** 2).sum(1).min()) for q in REST])
LOOSE = EASE(0.005, 0.020, BEHIND) * EASE(0.10, 0.45, SOFT)
# The outside of a lip goes with its inside, or the lip would be pulled wide.
GIVES = SOFT * np.where(HEAD > 0.3, EASE(0.0, 0.030, BEHIND), 1.0)

# ---- the egg and the performance ----
HALF, RADIUS, TIP = 0.068, 0.053, 0.10
END = 7.6


def keyed(t, keys):
    for (a, x), (b, y) in zip(keys[:-1], keys[1:]):
        if t <= b:
            return x + (y - x) * float(EASE(a, b, t))
    return keys[-1][1]


def down_at(t):
    """Where the egg is along the way: the jaws walk it in, then rings of muscle push it down."""
    return keyed(t, [(0, 0.098), (0.35, 0.098), (0.85, 0.122), (1.05, 0.124), (1.55, 0.156), (1.72, 0.158), (2.30, 0.215), (2.45, 0.220), (3.15, 0.252), (3.28, 0.254),
                     (3.95, 0.284), (4.08, 0.286), (4.75, 0.318), (4.88, 0.321), (5.6, 0.375), (6.2, 0.440)])


def pose_at(t):
    chew = math.exp(-((t - 0.62) / 0.24) ** 2) - math.exp(-((t - 1.32) / 0.24) ** 2)
    return (keyed(t, [(0, 4), (1.6, 9), (2.8, 10), (4.6, 2), (6.2, 0), (END, 0)]) + 0.5 * math.sin(t * 1.9),
            keyed(t, [(0, 6), (1.7, 17), (2.9, 17), (4.4, 5), (5.4, -4), (6.6, 0), (END, 1)]),
            keyed(t, [(0, 0), (3.2, 0), (4.4, -5), (5.6, 3), (END, 0)]) + 2.0 * chew, 0.007 * chew)


RULE = Rule(LIB, "Scales")
KNOTS_REST = KNOTS.astype("f4")
LENGTH = RULE.length(KNOTS_REST)
RULE.start(LENGTH)


def knots_at(open_, pose):
    k = gape(KNOTS, KNOT_JAW, open_ * GAPE, 0.0)
    return posed(k, KNOT_HEAD, KNOT_NECK, pose)


TEETH, TEETH_LOW = Z["teeth"].astype(float), (Z["teeth_low"] > 0.5) * 1.0
TONGUE = Z["tongue"].astype(float)
ONES = lambda p: np.ones(len(p))  # noqa: E731
LIP = np.flatnonzero((JAW > 0.75) & (REST[:, 1] < -0.155))
state = {"open": 0.0, "last": down_at(0)}


def frame(t, dt):
    """Everything at time `t`: points, the egg, stretch."""
    pose = pose_at(t)
    s = down_at(t)
    speed = (s - state["last"]) / dt if dt else 0.0
    state["last"] = s
    share = LENGTH                          # the path keeps its shares when posed
    load = np.array([s, HALF, RADIUS, TIP, speed], "f4")
    RULE.step(dt or 1 / FPS, load)
    # The jaw opens just as far as the egg needs, never less than it wants to and never snapping.
    least = keyed(t, [(0, 0.20), (2.0, 0.20), (2.7, 0.06), (3.1, 0.0), (END, 0.0)])

    def inside(open_):
        k = knots_at(open_, pose)
        now = load.copy()
        now[0] *= RULE.length(k) / share
        jaw = posed(gape(REST[LIP], JAW[LIP], open_ * GAPE, pose[3]), HEAD[LIP], NECK[LIP], pose)
        return RULE.out_of(jaw, now, k, 0.006)[1]
    low, high = 0.0, 1.0
    if inside(low) == 0:
        high = 0.0
    else:
        for _ in range(8):
            mid = 0.5 * (low + high)
            low, high = (low, mid) if inside(mid) == 0 else (mid, high)
    want = max(high, least)
    state["open"] = want if want > state["open"] else state["open"] + (want - state["open"]) * (1 - math.exp(-(dt or 1) / 0.18))
    o = state["open"]
    k = knots_at(o, pose)
    real = load.copy()
    real[0] *= RULE.length(k) / share
    p = posed(gape(STAND, JAW, o * GAPE, pose[3]), HEAD, NECK, pose)
    p, own = RULE.move(p, GIVES, k)
    # The mouth's lining lies on the egg itself, the outer skin a skin's thickness over it.
    lining = INSIDE > 0.5
    free = float(EASE(0.222, 0.240, s))          # the egg gone past, tongue and lining lie as they did
    p[lining], a = RULE.out_of(p[lining], real, k, 0.004 - 0.010 * free)
    place, way = RULE.at(k, real[0])
    floor = np.cross(way, (1, 0, 0))
    floor *= -np.sign(floor[2])

    def hung(q, share, ahead=1.35):
        along, low, side = (q - place) @ way, (q - place) @ floor, (q - place)[:, 0]
        deep = 0.9 * np.sqrt(np.maximum(RADIUS ** 2 - side ** 2, 0))
        return q + np.outer(np.maximum(deep - low, 0) * EASE(ahead, 1.0, np.abs(along) / HALF) * share, floor)
    p = hung(p, UNDER * (1 - float(EASE(0.222, 0.246, s))), 2.0)
    p[~lining], touched = RULE.out_of(p[~lining], real, k, 0.007)
    # Throat skin that a wide jaw folds up into the mouth is seen as the mouth's floor: found in the jaw's own space.
    ends = posed(gape(np.array([[0, -0.10, 1.556], [0, -0.20, 1.556], [0, -0.10, 1.566]]), ONES(range(3)), o * GAPE, pose[3]), ONES(range(3)), 0 * ONES(range(3)), pose)
    rise = (p - ends[0]) @ ((ends[2] - ends[0]) / 0.010)
    ahead = (p - ends[0]) @ ((ends[1] - ends[0]) / 0.10)
    flesh = np.maximum(INSIDE, (REST[:, 2] < 1.556) * (REST[:, 1] < -0.09) * EASE(0.034, 0.024, np.abs(p[:, 0])) * EASE(-0.004, 0.0, rise) * EASE(-0.01, 0.005, ahead) * float(EASE(0.4, 0.7, o)))
    te = posed(gape(TEETH, TEETH_LOW, o * GAPE, pose[3]), ONES(TEETH), 0 * TEETH_LOW, pose)
    to = posed(gape(TONGUE, ONES(TONGUE), o * GAPE, pose[3]), ONES(TONGUE), 0 * ONES(TONGUE), pose)
    # The tongue lies under the egg, never beside or over it.
    was, to = to, hung(to, 1.0)
    te, to = RULE.out_of(te, real, k, 0.0005 - 0.006 * free)[0], RULE.out_of(to, real, k, 0.001)[0]
    to = to + (was - to) * float(EASE(0.205, 0.222, s))
    return dict(p=p, flesh=flesh, own=own, knots=k, load=real, open=o, pose=pose, teeth=te, tongue=to, touched=touched, tank=RULE.move(TOP, TOP_SOFT, k)[0])


# ---- the scene ----
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def material(name, colour=(0.5, 0.5, 0.5), rough=0.5):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*colour, 1)
    b.inputs["Roughness"].default_value = rough
    return m


def mesh(name, p, faces, mat, uv=None):
    me = bpy.data.meshes.new(name)
    me.from_pydata(p.tolist(), [], faces)
    me.polygons.foreach_set("use_smooth", np.ones(len(faces), bool))
    if uv is not None:
        me.uv_layers.new(name="uv").data.foreach_set("uv", uv.astype("f4").ravel())
    me.materials.append(mat)
    o = bpy.data.objects.new(name, me)
    scene.collection.objects.link(o)
    return o


def put(o, p):
    o.data.vertices.foreach_set("co", p.astype("f4").ravel())
    o.data.update()


class Nodes:
    """Short words for shader sums."""

    def __init__(self, m):
        self.t = m.node_tree
        self.b = self.t.nodes["Principled BSDF"]

    def new(self, kind, **k):
        n = self.t.nodes.new(kind)
        for a, b in k.items():
            setattr(n, a, b)
        return n

    def link(self, a, b):
        self.t.links.new(a, b)

    def feed(self, n, i, x):
        if hasattr(x, "links"):
            self.link(x, n.inputs[i])
        else:
            n.inputs[i].default_value = x

    def sum(self, op, a, b=0.0, c=None):
        n = self.new("ShaderNodeMath", operation=op)
        for i, x in enumerate((a, b, c)):
            if x is not None:
                self.feed(n, i, x)
        return n.outputs[0]

    def ease(self, x, a, b):
        n = self.new("ShaderNodeMapRange", interpolation_type="SMOOTHSTEP")
        self.link(x, n.inputs[0])
        n.inputs[1].default_value, n.inputs[2].default_value = a, b
        return n.outputs[0]

    def mix(self, f, a, b):
        n = self.new("ShaderNodeMix", data_type="RGBA")
        self.feed(n, 0, f)
        for i, x in ((6, a), (7, b)):
            self.feed(n, i, x if hasattr(x, "links") else (*x, 1))
        return n.outputs[2]

    def picture(self, path, at=None, colour=False, sharp=False):
        n = self.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(os.path.abspath(path), check_existing=True)
        if not colour:
            n.image.colorspace_settings.name = "Non-Color"
        if sharp:
            n.interpolation = "Closest"
        if at is not None:
            self.link(at, n.inputs[0])
        return n.outputs[0]

    def split(self, v, kind="ShaderNodeSeparateXYZ"):
        n = self.new(kind)
        self.link(v, n.inputs[0])
        return n.outputs[:3]

    def join(self, x, y, z=0.0):
        n = self.new("ShaderNodeCombineXYZ")
        for i, q in enumerate((x, y, z)):
            self.feed(n, i, q)
        return n.outputs[0]


def skin_material():
    """The kin's skin with its scales let apart. SkinStretch.hlsl does the same sum: change both."""
    m = material("skin")
    n = Nodes(m)
    uv = n.new("ShaderNodeUVMap", uv_map="uv").outputs[0]
    u, v, _ = n.split(uv)

    def way(at):
        r, g, b = n.split(n.picture(MIDDLES, at, sharp=True), "ShaderNodeSeparateColor")
        # texels to the middle; the sheet's rows run down, v runs up
        return [n.sum("MULTIPLY", n.sum("SUBTRACT", q, 128 / 255), k * 255 / SHEET) for q, k in ((r, 1.0), (g, -1.0))] + [b]
    x, y, scale = way(uv)
    a = [n.new("ShaderNodeAttribute", attribute_name=f"spread{i}").outputs[2] for i in range(4)]
    # from the middle of the scale: this texel's way, then the way it had on the unstretched scale
    qx = n.sum("ADD", n.sum("MULTIPLY", a[0], x), n.sum("MULTIPLY", a[1], y))
    qy = n.sum("ADD", n.sum("MULTIPLY", a[2], x), n.sum("MULTIPLY", a[3], y))
    u2, v2 = n.sum("ADD", u, n.sum("SUBTRACT", x, qx)), n.sum("ADD", v, n.sum("SUBTRACT", y, qy))
    there = n.join(u2, v2)
    x2, y2, scale2 = way(there)
    # Still on the same scale? Its middle must be the same one.
    mx, my = n.sum("SUBTRACT", n.sum("ADD", u2, x2), n.sum("ADD", u, x)), n.sum("SUBTRACT", n.sum("ADD", v2, y2), n.sum("ADD", v, y))
    off = n.sum("SQRT", n.sum("ADD", n.sum("MULTIPLY", mx, mx), n.sum("MULTIPLY", my, my)))
    on = n.sum("MULTIPLY", n.sum("LESS_THAN", off, 4.2 / SHEET), n.sum("GREATER_THAN", scale2, 0.1))
    rim = n.split(n.picture(MIDDLES, there), "ShaderNodeSeparateColor")[2]          # read smoothly: a clean edge
    on = n.sum("MULTIPLY", on, n.ease(rim, 0.25, 0.40))
    colour = n.picture(f"{WORK}/gp/col.png", there, colour=True)
    height = n.picture(f"{WORK}/gp/hei.png", there)
    area = n.new("ShaderNodeAttribute", attribute_name="area").outputs[2]
    taut = n.ease(area, 1.0, 2.2)
    gap = n.sum("MULTIPLY", n.sum("MULTIPLY", n.sum("SUBTRACT", 1.0, on), n.sum("GREATER_THAN", scale, 0.1)), n.ease(area, 1.02, 1.12))
    # The skin between: fine folds that lie flat as it is pulled, paler and shinier where it is thin.
    fold = n.new("ShaderNodeTexNoise")
    fold.inputs["Scale"].default_value, fold.inputs["Detail"].default_value, fold.inputs["Distortion"].default_value = 420.0, 5.0, 1.2
    n.link(uv, fold.inputs[0])
    vein = n.new("ShaderNodeTexNoise")
    vein.inputs["Scale"].default_value, vein.inputs["Detail"].default_value = 90.0, 3.0
    n.link(uv, vein.inputs[0])
    bare = n.mix(taut, (0.115, 0.090, 0.050), (0.40, 0.30, 0.19))
    bare = n.mix(n.sum("MULTIPLY", n.ease(vein.outputs[0], 0.50, 0.68), 0.45), bare, (0.24, 0.10, 0.075))
    bare = n.mix(n.sum("MULTIPLY", n.ease(fold.outputs[0], 0.56, 0.36), n.sum("SUBTRACT", 0.85, n.sum("MULTIPLY", taut, 0.5))), bare, (0.045, 0.032, 0.020))
    n.link(n.mix(gap, colour, bare), n.b.inputs["Base Color"])
    low = n.sum("MULTIPLY", n.sum("MULTIPLY", fold.outputs[0], 0.16), n.sum("SUBTRACT", 1.0, n.sum("MULTIPLY", taut, 0.6)))
    bump = n.new("ShaderNodeBump")
    bump.inputs["Distance"].default_value = 0.002
    n.link(n.sum("ADD", n.sum("MULTIPLY", height, n.sum("SUBTRACT", 1.0, gap)), n.sum("MULTIPLY", low, gap)), bump.inputs["Height"])
    n.link(bump.outputs[0], n.b.inputs["Normal"])
    mouth = n.new("ShaderNodeAttribute", attribute_name="mouth").outputs[2]
    # The mouth's lining: soft folds, small bumps, thin vessels, wet.
    spot = n.new("ShaderNodeAttribute", attribute_name="rest").outputs[1]

    def noise(scale, detail, bend):
        k = n.new("ShaderNodeTexNoise")
        k.inputs["Scale"].default_value, k.inputs["Detail"].default_value, k.inputs["Distortion"].default_value = scale, detail, bend
        n.link(spot, k.inputs[0])
        return k.outputs[0]
    pleat = n.sum("ABSOLUTE", n.sum("SUBTRACT", noise(75, 3, 0.8), 0.5))
    vessel = n.sum("ABSOLUTE", n.sum("SUBTRACT", noise(130, 2, 1.4), 0.5))
    lining = n.sum("ADD", n.sum("MULTIPLY", n.ease(pleat, 0.0, 0.10), 0.9), n.sum("MULTIPLY", noise(700, 2, 0.0), 0.35))
    soft = n.new("ShaderNodeBump")
    soft.inputs["Distance"].default_value = 0.0016
    n.link(n.sum("MULTIPLY", lining, mouth), soft.inputs["Height"])
    n.link(soft.outputs[0], bump.inputs["Normal"])
    holes, wet = n.picture(f"{WORK}/gp/bare.png", uv), n.picture(f"{WORK}/gp/wet.png", uv)
    rough = n.sum("ADD", n.sum("ADD", 0.50, n.sum("MULTIPLY", holes, 0.45)), n.sum("MULTIPLY", wet, -0.77))
    rough = n.sum("SUBTRACT", rough, n.sum("MULTIPLY", gap, n.sum("MULTIPLY", taut, 0.14)))
    n.link(n.sum("ADD", n.sum("MULTIPLY", rough, n.sum("SUBTRACT", 1.0, mouth)), n.sum("MULTIPLY", mouth, 0.22)), n.b.inputs["Roughness"])
    n.link(n.sum("ADD", 0.34, n.sum("MULTIPLY", holes, -0.31)), n.b.inputs["Specular IOR Level"])
    flesh = n.mix(n.ease(noise(38, 4, 0.5), 0.38, 0.64), (0.47, 0.17, 0.145), (0.27, 0.060, 0.058))
    flesh = n.mix(n.sum("MULTIPLY", n.ease(pleat, 0.05, 0.0), 0.65), flesh, (0.16, 0.026, 0.028))
    flesh = n.mix(n.sum("MULTIPLY", n.ease(vessel, 0.016, 0.0), 0.55), flesh, (0.20, 0.012, 0.022))
    n.link(n.sum("MULTIPLY", mouth, 0.4), n.b.inputs["Coat Weight"])
    n.b.inputs["Coat Roughness"].default_value = 0.22
    # Seen from behind, down the throat, it is dark flesh.
    behind = n.new("ShaderNodeNewGeometry").outputs["Backfacing"]
    dark = n.new("ShaderNodeValue")         # only while one can look in; the fold under a closing jaw shows a few backs too
    dark.name = "dark"
    behind = n.sum("MULTIPLY", behind, dark.outputs[0])
    n.link(n.mix(n.sum("MULTIPLY", behind, n.sum("SUBTRACT", 1.0, mouth)), n.mix(mouth, n.mix(gap, colour, bare), flesh), (0.05, 0.008, 0.010)), n.b.inputs["Base Color"])
    return m


# The clothes, laid on the kin's shape as the game does it, and the skin under them left out.
D = np.load(f"{WORK}/{SEX}.npz")
human = D["body_co"].astype(float)
step = np.zeros_like(human)
for part in ("KinHead", "KinBody"):
    step[Z[part + "_i"]] += Z[part + "_d"]
G = np.load(f"{WORK}/g_{SEX}_Tank.npz")
top = G["m0_co"].astype(float)
top = top + settled(top, follow(top, human, [step])[0], human + step)
cuts = np.r_[0, np.cumsum(G["m0_ls"])]
top_faces = [tuple(map(int, G["m0_lv"][a:b])) for a, b in zip(cuts[:-1], cuts[1:])]
cloth = bpy.data.meshes.new("n")
cloth.from_pydata(top.tolist(), [], top_faces)
top_n = np.array([v.normal[:] for v in cloth.vertices])
edges = {}
for f in top_faces:
    for i in range(len(f)):
        e = tuple(sorted((f[i], f[(i + 1) % len(f)])))
        edges[e] = edges.get(e, 0) + 1
rim = np.zeros(len(top), bool)
rim[[i for e, c in edges.items() if c == 1 for i in e]] = True
near = np.zeros(len(REST), int)
far = np.ones(len(REST))
for a in range(0, len(REST), 1024):
    d = ((REST[a:a + 1024, None] - top[None]) ** 2).sum(2)
    near[a:a + 1024], far[a:a + 1024] = d.argmin(1), np.sqrt(d.min(1))
under = (far < 0.02) & ~rim[near]
for _ in range(3):
    keep = under.copy()
    for f in FACES:
        if not all(under[i] for i in f):
            keep[list(f)] = False
    under = keep
shown = np.array([not all(under[i] for i in f) and REST[list(f), 2].min() > 1.05 for f in FACES])
# The mouth is a closed pocket: its back wall, where the way down goes through it, is left open.
middle = np.array([REST[list(f)].mean(0) for f in FACES])
wall = np.array([INSIDE[list(f)].min() for f in FACES]) > 0.9
wall &= (middle[:, 1] > -0.168) & (np.hypot(middle[:, 0], (middle[:, 2] - 1.560) * 0.8) < 0.024)
print("open throat", int(wall.sum()), "faces")
shown &= ~wall
DRAWN = [f for f, k in zip(FACES, shown) if k]
CORNER = np.concatenate([np.arange(CUTS[i], CUTS[i + 1]) for i in np.flatnonzero(shown)])
LOOP_V, LOOP_UV = B["lv"][CORNER].astype(int), B["uv"][CORNER].astype(float)
# Triangles by drawn corners, and corners that are one place on the sheet.
start = np.r_[0, np.cumsum(B["ls"][shown])]
TRI = np.array([(a, a + i, a + i + 1) for a, b in zip(start[:-1], start[1:]) for i in range(1, b - a - 1)])
SPOT = np.unique(np.c_[LOOP_V, np.round(LOOP_UV * 65536).astype(int)], axis=0, return_inverse=True)[1].ravel()

# Where two pieces of the sheet meet, scales are cut in two: they part little there, or the cut would show as a line.
last_spot = np.zeros(len(REST), int)
last_spot[LOOP_V] = SPOT
cut = np.zeros(len(REST), bool)
cut[LOOP_V[last_spot[LOOP_V] != SPOT]] = True
cut = REST[cut & (HEAD + NECK > 0.2)]
LOOSE *= 0.15 + 0.85 * EASE(0.002, 0.012, np.array([np.sqrt(((cut - q) ** 2).sum(1).min()) for q in REST]))
print("cut points", len(cut))
body = mesh("body", REST, DRAWN, skin_material(), LOOP_UV)
for name in ("spread0", "spread1", "spread2", "spread3", "area"):
    body.data.attributes.new(name, "FLOAT", "CORNER")
MOST = RULE.kind["most"]


def loosen(p):
    """The spread of the scales at every drawn corner, from the skin's own triangles before and now."""
    m, area, counts = spread(STAND, p, LOOP_UV[TRI], LOOP_V[TRI], MOST)
    row = np.c_[m.reshape(-1, 4), area]
    row *= counts[:, None]
    total, count = np.zeros((SPOT.max() + 1, 5)), np.zeros(SPOT.max() + 1)
    for k in range(3):
        np.add.at(total, SPOT[TRI[:, k]], row)
        np.add.at(count, SPOT[TRI[:, k]], counts)
    row = np.where(count[:, None] > 0, total / np.maximum(count, 1e-12)[:, None], (1, 0, 0, 1, 1))[SPOT]
    row = (1, 0, 0, 1, 1) + (row - (1, 0, 0, 1, 1)) * LOOSE[LOOP_V][:, None]
    for i, name in enumerate(("spread0", "spread1", "spread2", "spread3", "area")):
        body.data.attributes[name].data.foreach_set("value", row[:, i].astype("f4"))
    return row


body.data.attributes.new("rest", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", REST.astype("f4").ravel())
body.data.attributes.new("mouth", "FLOAT", "POINT").data.foreach_set("value", INSIDE.astype("f4"))

cloth_mat = material("tank", (0.055, 0.058, 0.055), 0.9)
n = Nodes(cloth_mat)
spot = n.new("ShaderNodeUVMap", uv_map="uv").outputs[0]
weave = [n.new("ShaderNodeTexWave", bands_direction=d) for d in "XY"]
for q in weave:
    q.inputs["Scale"].default_value, q.inputs["Distortion"].default_value = 160, 0.5
    n.link(spot, q.inputs[0])
thread = n.sum("MULTIPLY", weave[0].outputs[1], weave[1].outputs[1])
stain = n.new("ShaderNodeTexNoise")
stain.inputs["Scale"].default_value, stain.inputs["Detail"].default_value = 7, 8
n.link(spot, stain.inputs[0])
n.link(n.mix(n.sum("ADD", n.sum("MULTIPLY", stain.outputs[0], 0.8), n.sum("MULTIPLY", thread, 0.25)), (0.022, 0.025, 0.024), (0.11, 0.112, 0.10)), n.b.inputs["Base Color"])
bump = n.new("ShaderNodeBump")
bump.inputs["Distance"].default_value = 0.0007
n.link(thread, bump.inputs["Height"])
n.link(bump.outputs[0], n.b.inputs["Normal"])
TOP = arms_down(top + top_n * 0.0015, W[np.array([((REST - q) ** 2).sum(1).argmin() for q in top])])
TOP_SOFT = SOFT[np.array([((REST - q) ** 2).sum(1).argmin() for q in top])]
tank = mesh("tank", TOP, top_faces, cloth_mat, G["m0_uv"])
thick = tank.modifiers.new("thick", "SOLIDIFY")
thick.thickness, thick.offset = 0.0022, 1.0

eye_cuts = np.r_[0, np.cumsum(D["eyes_ls"])]
EYES = (Z["eyes"] + Z["eyes_d"]).astype(float)
eye_mat = material("eyes", rough=0.5)
n = Nodes(eye_mat)
n.link(n.picture(f"{WORK}/gp/eye.png", n.new("ShaderNodeUVMap", uv_map="uv").outputs[0], colour=True), n.b.inputs["Base Color"])
n.b.inputs["Specular IOR Level"].default_value, n.b.inputs["Coat Weight"].default_value, n.b.inputs["Coat Roughness"].default_value = 0.1, 0.9, 0.025
# Only the ball; its clear outer shell would hide the iris.
eye_faces = [tuple(map(int, D["eyes_lv"][a:b])) for a, b in zip(eye_cuts[:-1], eye_cuts[1:])]
eye_uv = [D["eyes_uv"][a:b] for a, b in zip(eye_cuts[:-1], eye_cuts[1:])]
link = np.arange(len(EYES))
for _ in range(60):
    for f in eye_faces:
        link[list(f)] = link[list(f)].min()
parts = {k: np.flatnonzero(link == k) for k in np.unique(link)}
size = {k: np.ptp(EYES[i], axis=0).max() for k, i in parts.items()}
print("eye pieces", {int(k): (len(parts[k]), round(float(size[k]), 4)) for k in parts})
eyes = None

tooth = material("teeth", (0.72, 0.66, 0.52), 0.25)
teeth = mesh("teeth", TEETH, [tuple(map(int, f)) for f in Z["teeth_t"]], tooth)
# The gums, each the biggest piece of its row, are flesh.
root = np.arange(len(TEETH))
for _ in range(40):
    for k in range(3):
        np.minimum.at(root, Z["teeth_t"][:, k], root[Z["teeth_t"]].min(1))
gum = np.bincount(root)[root[Z["teeth_t"][:, 0]]] > 200
teeth.data.materials.append(material("gums", (0.30, 0.075, 0.07), 0.3))
teeth.data.polygons.foreach_set("material_index", gum.astype("i4"))
tongue = mesh("tongue", TONGUE, [tuple(map(int, f)) for f in Z["tongue_f"]], material("tongue", (0.12, 0.025, 0.035), 0.25))


def egg_mesh():
    rows, around = 72, 96
    u = -np.cos(np.linspace(0, math.pi, rows))
    r = RADIUS * np.sqrt(np.maximum(1 - u * u, 0)) * (1 - TIP * u) / (1 + 0.5 * TIP * TIP)
    a = np.linspace(0, 2 * math.pi, around, endpoint=False)
    p = np.stack([np.cos(a)[None] * r[:, None], np.sin(a)[None] * r[:, None], np.repeat(u[:, None] * HALF, around, 1)], 2).reshape(-1, 3)
    f = [(i * around + j, i * around + (j + 1) % around, (i + 1) * around + (j + 1) % around, (i + 1) * around + j) for i in range(rows - 1) for j in range(around)]
    m = material("shell", rough=0.42)
    q = Nodes(m)
    at = q.new("ShaderNodeTexCoord").outputs["Object"]

    def noise(scale, detail, bend=0.0):
        k = q.new("ShaderNodeTexNoise")
        k.inputs["Scale"].default_value, k.inputs["Detail"].default_value, k.inputs["Distortion"].default_value = scale, detail, bend
        q.link(at, k.inputs[0])
        return k.outputs[0]
    ground = q.mix(q.ease(noise(26, 4), 0.35, 0.68), (0.60, 0.52, 0.38), (0.72, 0.68, 0.56))
    ground = q.mix(q.sum("MULTIPLY", q.ease(noise(150, 3, 1.5), 0.60, 0.68), 0.85), ground, (0.15, 0.085, 0.045))
    ground = q.mix(q.sum("MULTIPLY", q.ease(noise(48, 5, 2.5), 0.61, 0.70), 0.75), ground, (0.22, 0.13, 0.075))
    q.link(ground, q.b.inputs["Base Color"])
    pores = q.new("ShaderNodeBump")
    pores.inputs["Distance"].default_value, pores.inputs["Strength"].default_value = 0.0004, 0.6
    q.link(q.sum("ADD", noise(900, 2), q.sum("MULTIPLY", noise(120, 4), 0.6)), pores.inputs["Height"])
    q.link(pores.outputs[0], q.b.inputs["Normal"])
    # spit
    q.b.inputs["Coat Weight"].default_value, q.b.inputs["Coat Roughness"].default_value = 0.45, 0.12
    return mesh("egg", p, f, m)


egg = egg_mesh()

# ---- light and cameras ----
world = bpy.data.worlds.new("w")
scene.world = world
world.use_nodes = True
q = world.node_tree
sky = q.nodes.new("ShaderNodeTexEnvironment")
sky.image = bpy.data.images.load(f"{WORK}/hdr/mossy_forest.hdr")
q.links.new(sky.outputs[0], q.nodes["Background"].inputs[0])


def lamp(at, to, size_, power, colour):
    light = bpy.data.lights.new("a", "AREA")
    light.energy, light.size, light.color = power, size_, colour
    o = bpy.data.objects.new("a", light)
    o.location = at
    o.rotation_euler = (Vector(at) - Vector(to)).to_track_quat("Z", "Y").to_euler()
    scene.collection.objects.link(o)


AIM = (0, -0.10, 1.52)
lamp((-1.1, -1.4, 2.5), AIM, 0.6, 42, (1, 0.94, 0.86))
lamp((-1.2, 0.8, 2.1), AIM, 0.8, 26, (0.82, 0.91, 1))
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
scene.collection.objects.link(cam)
scene.camera = cam
cam.data.lens, cam.data.clip_start = 85, 0.02
LOOKS = {"near": (-52, 0, 1.35, (0, -0.10, 1.515)), "far": (-52, 1, 3.0, (0, -0.05, 1.42)), "close": (-42, -4, 0.60, (-0.01, -0.085, 1.498)), "arm": (-60, 0, 0.7, (-0.16, -0.02, 1.36)), "side": (-80, 0, 0.6, (-0.05, -0.02, 1.50)), "mouth": (-40, -6, 0.75, (0, -0.16, 1.56)), "front": (-12, -2, 1.35, (0, -0.10, 1.515))}


def look(name):
    turn, tip, away, at = LOOKS[name]
    turn, tip = math.radians(turn), math.radians(tip)
    way = Vector((math.sin(turn) * math.cos(tip), -math.cos(turn) * math.cos(tip), math.sin(tip)))
    cam.location = Vector(at) + way * away
    cam.rotation_euler = way.to_track_quat("Z", "Y").to_euler()


scene.render.engine = "CYCLES"
scene.cycles.samples = int(SAMPLES)
scene.cycles.use_denoising = True
scene.cycles.max_bounces = 4
scene.view_settings.view_transform = "AgX"
scene.view_settings.exposure = 0.35
scene.render.resolution_x = scene.render.resolution_y = int(WIDTH)
scene.render.image_settings.file_format = "JPEG"
scene.render.image_settings.quality = 93
scene.render.use_persistent_data = True

for i in range(0, min(int(LAST), int(END * FPS))):
    now = frame(i / FPS, 1 / FPS if i else 0.0)
    if i < int(FIRST) or (i - int(FIRST)) % int(STEP):
        continue
    put(body, now["p"])
    row = loosen(now["p"])
    body.data.attributes["mouth"].data.foreach_set("value", now["flesh"].astype("f4"))
    body.data.materials[0].node_tree.nodes["dark"].outputs[0].default_value = float(EASE(0.5, 0.9, now["open"]))
    put(tank, now["tank"])
    put(teeth, now["teeth"])
    put(tongue, now["tongue"])
    if eyes is None:
        # the innermost pieces on each side: the balls, not the clear shells
        ball = [k for k in parts if size[k] < max(size.values()) * 0.995] or list(parts)
        inside = set(np.concatenate([parts[k] for k in ball]).tolist())
        pick = [j for j, f in enumerate(eye_faces) if f[0] in inside]
        eyes = mesh("eyes", EYES, [eye_faces[j] for j in pick], eye_mat, np.concatenate([eye_uv[j] for j in pick]))
    put(eyes, posed(EYES, ONES(EYES), 0 * ONES(EYES), now["pose"]))
    place, way = RULE.at(now["knots"], now["load"][0])
    egg.location = place
    egg.rotation_euler = Vector(way).to_track_quat("Z", "Y").to_euler()
    print(f"frame {i} open {now['open']:.2f} egg {now['load'][0]:.3f} swell {RULE.swells().max():.3f} stretch round {now['own'][:, 0].max():.2f} area {np.percentile(row[:, 4], 99.8):.2f} on the egg {now['touched']}", flush=True)
    for name in VIEWS.split(","):
        look(name)
        scene.render.filepath = f"{OUT}/{name}_{i:04d}.jpg"
        bpy.ops.render.render(write_still=True)
