"""Cycles presentation of the tile JSON. blender -b -t 3 -P tools/render.py -- city dusk 1600 8 previews/city"""

import bpy, sys, json, os, glob, time
from math import *
from mathutils import Vector, Matrix
import numpy as np
from array import array

shot, light, res, smp, out = sys.argv[sys.argv.index("--") + 1 :][:5]
detail = shot in (
    "green",
    "flora",
    "rib",
    "works",
    "plant",
    "rack",
    "intake",
    "lip",
    "cooler",
    "tray",
    "bridge",
    "crown",
    "flue",
)
illustration = shot == "city"
res = int(res)
night = light in ("night", "market")
dusk = light == "dusk"
soft = light == "soft"
street = shot in ["market", "B3_street", "C3_street", "C4_street", "close", "gate", "stall"]
market = shot in ["market", "C4_street", "stall"]
bpy.ops.wm.read_factory_settings(use_empty=True)
D = bpy.data
S = bpy.context.scene
C = S.collection.objects
S.render.compositor_device = "CPU"
S.render.threads_mode = "FIXED"
S.render.threads = 4
S.render.engine = "CYCLES"
S.cycles.samples = int(smp)
S.cycles.use_denoising = True
S.cycles.max_bounces = 3 if street else 2
S.cycles.use_adaptive_sampling = True
S.cycles.adaptive_threshold = 0.105
S.cycles.adaptive_min_samples = 4
S.cycles.use_light_tree = True
S.cycles.diffuse_bounces = 1
S.cycles.glossy_bounces = 2
S.cycles.sample_clamp_indirect = 4
S.render.resolution_x = res
S.render.resolution_y = round(res * 9 / 16)
S.render.resolution_percentage = 100
S.render.use_persistent_data = light == "three"
S.render.use_simplify = True
S.cycles.texture_limit_render = (
    "2048" if (detail or street) and res >= 1200 else "1024" if res >= 1000 or detail else "256"
)
S.render.filepath = os.path.abspath(out + ".png")
S.render.image_settings.file_format = "PNG"
S.view_settings.view_transform = "AgX"
S.view_settings.look = "AgX - Medium High Contrast"
S.view_settings.exposure = 0.32 if night else 0.28 if illustration else -0.05
data = json.load(open("data/cities/thalassa.json"))
tiles = {os.path.basename(f)[:2]: json.load(open(f)) for f in glob.glob("tiles/??.json")}
lots = {k: p for t in tiles.values() for k, p in t["plots"].items()}


def mix64(x):
    m = (1 << 64) - 1
    x = (x + 0x9E3779B97F4A7C15) & m
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9 & m
    x = (x ^ (x >> 27)) * 0x94D049BB133111EB & m
    return x ^ (x >> 31)


state = 6650


def rnd():
    global state
    state = mix64(state)
    return (state >> 32) / 4294967296


def pick(l):
    return l[int(rnd() * len(l))]


def rgb(s):
    return tuple((int(s[i : i + 2], 16) / 255) ** 2.2 for i in [0, 2, 4])


def camera(pos, dest, lens, shift=0):
    global eye, look
    eye = Vector(pos)
    look = (Vector(dest) - eye).normalized()
    cam = D.objects.new("Survey", D.cameras.new("Survey"))
    C.link(cam)
    S.camera = cam
    cam.location = eye
    cam.rotation_euler = look.to_track_quat("-Z", "Y").to_euler()
    cam.data.lens = lens
    cam.data.clip_end = 30000
    cam.data.clip_start = 0.08 if detail or street else 2
    cam.data.shift_y = shift


def basis(a):
    return cos(radians(a)), sin(radians(a))


def place(x, y, a, u, v):
    c, s = basis(a)
    return (x + u * c - v * s, y + u * s + v * c)


def view(x, y, a, back, h, pitch, lens, side=0):
    camera((*place(x, y, a, side, -back), h), (*place(x, y, a, 0, 55), h + (back + 55) * pitch), lens)


if shot == "city":
    camera(
        (160, -460, 597),
        (160 + sin(radians(34)) * 3000, -460 + cos(radians(34)) * 3000, 597 - tan(0.244) * 3000),
        48,
    )
elif shot == "works":
    camera((3535, 394, 218), (3400, 796, 36), 43 if res >= 1200 else 47)
elif shot == "plant":
    camera((3411, 558, 93), (3397, 779, 30), 35)
elif shot == "rack":
    camera((3397, 713, 2.18), (3400, 720, 3.31), 26)
elif shot == "flue":
    camera((3420, 703, 38), (3431, 736, 42), 30)
elif shot == "bridge":
    camera((2686, 2512, 12), (2662, 2540, 14), 39)
elif shot == "green":
    camera((1444, 1414, 91), (1591.851, 1547.506, 70 if res >= 1200 else 66), 53 if res >= 1200 else 44)
    if res >= 1200:
        S.camera.data.shift_x = -0.069
elif shot in ("flora", "tray", "rib"):
    back, offset, level, lens = {
        "flora": (38, -7, 50.5, 36),
        "tray": (62, -19, 56, 42),
        "rib": (36, -1, 46, 36),
    }[shot]
    camera(
        (*place(1591.851, 1547.506, -12, offset, -back), level),
        (*place(1591.851, 1547.506, -12, -4, -31), 46 if shot == "rib" else 49),
        lens,
    )
elif shot == "crown":
    camera((1870, 2510, 401), (2060, 2800, 366), 40)
elif shot == "survey":
    camera((-85, -930, 720), (1960, 1780, -93), 34.5)
elif shot in ["B3", "C3", "C4"]:
    x, y = tiles[shot]["origin"]
    U, V = {"B3": (-820, -440), "C3": (1740, 1660), "C4": (1520, 1880)}[shot]
    camera(
        (x + U, y + V, 1180),
        (x + 500, y + 500, 106 if shot == "C4" else 54 if shot == "B3" else 15),
        28.6 if shot == "C4" else 29.6 if shot == "B3" else 32.5,
    )
elif shot == "B3_street":
    view(1850, 2350, 0, 42, 1.68, 0.17, 25, -9.6)
elif shot == "C3_street" or shot == "close":
    view(2060, 2800, 0, 92 if shot == "C3_street" else 56, 1.75, 0.28, 22, -6)
elif shot == "gate":
    view(1290, 2700, 0, 30, 2, 0.09, 30)
elif shot == "stall":
    camera((*place(2750, 3700, -30, -0.53, -16), 1.56), (*place(2750, 3700, -30, -3.68, -18), 1.39), 43)
elif market:
    view(
        2750,
        3700,
        150,
        -15 if shot != "C4_street" else 22,
        1.68,
        0.085 if shot != "stall" else 0.01,
        31 if shot != "stall" else 45,
        -0.75 if shot == "market" else 2.35,
    )
elif shot.startswith("edit"):
    camera((1180, 1950, 265), (1400, 2180, 20), 42)


def node(t, k):
    return t.nodes.new("ShaderNode" + k)


def link(t, a, b):
    t.links.new(a, b)


def value(n, k, v):
    n.inputs[k].default_value = v


def mathnode(t, op, inp, b):
    n = node(t, "Math")
    n.operation = op
    link(t, inp, n.inputs[0])
    value(n, 1, b)
    return n.outputs[0]


def noise(t, scale, detail=4):
    n = node(t, "TexNoise")
    value(n, "Scale", scale)
    value(n, "Detail", detail)
    value(n, "Roughness", 0.68)
    link(t, node(t, "NewGeometry").outputs["Position"], n.inputs["Vector"])
    return n.outputs[0]


def bump(t, b, sock, strength, dist):
    n = node(t, "Bump")
    value(n, "Strength", strength)
    value(n, "Distance", dist)
    link(t, sock, n.inputs["Height"])
    link(t, n.outputs[0], b.inputs["Normal"])


def ramp(t, inp, colors):
    n = node(t, "ValToRGB")
    r = n.color_ramp
    r.elements.remove(r.elements[1])
    for i, (k, v) in enumerate(colors):
        e = r.elements.new(k) if i else r.elements[0]
        e.position = k
        e.color = (*v, 1)
    link(t, inp, n.inputs[0])
    return n.outputs[0]


world = S.world = D.worlds.new("Monsoon")
world.use_nodes = True
t = world.node_tree
bg = t.nodes.get("Background")
sky = (
    ((0.13, 0.21, 0.43) if shot == "B3_street" else (0.044, 0.066, 0.119))
    if night
    else (0.49, 0.565, 0.73) if dusk and illustration else (0.54, 0.65, 0.84) if dusk else (0.64, 0.81, 1.08)
)
value(bg, "Color", (*sky, 1))
value(bg, "Strength", 0.52 if night else 0.72)
if street or detail or shot == "city":
    cn = node(t, "TexNoise")
    value(cn, "Scale", 6)
    value(cn, "Detail", 7)
    value(cn, "Roughness", 0.72)
    link(t, node(t, "TexCoord").outputs["Normal"], cn.inputs[0])
    link(
        t,
        ramp(
            t,
            cn.outputs[0],
            [(0.32, tuple(k * 0.23 for k in sky)), (0.49, sky), (0.66, tuple(k * 2 for k in sky))],
        ),
        bg.inputs[0],
    )
# A moving bank of high cloud and a backlit gap across the sea.
if shot == "city" and dusk:
    uv = node(t, "TexCoord").outputs["Window"]
    warp = node(t, "VectorMath")
    warp.operation = "MULTIPLY"
    link(t, uv, warp.inputs[0])
    value(warp, 1, (3.6, 9, 1))
    cl = node(t, "TexNoise")
    value(cl, "Scale", 3.8)
    value(cl, "Detail", 8)
    value(cl, "Roughness", 0.66)
    value(cl, "Distortion", 0.27)
    link(t, warp.outputs[0], cl.inputs[0])
    bank = cl.outputs[0]
    deep = ramp(
        t,
        bank,
        [
            (0.29, (0.45, 0.34, 0.26)),
            (0.43, (0.22, 0.19, 0.19)),
            (0.56, (0.11, 0.125, 0.156)),
            (0.72, (0.055, 0.076, 0.125)),
        ],
    )
    hot = ramp(
        t,
        bank,
        [
            (0.28, (12, 4.9, 1.32)),
            (0.44, (2.15, 0.78, 0.22)),
            (0.51, (2.2, 0.87, 0.29)),
            (0.56, (0.74, 0.39, 0.24)),
            (0.65, (0.25, 0.21, 0.23)),
        ],
    )
    dist = node(t, "VectorMath")
    dist.operation = "DISTANCE"
    link(t, uv, dist.inputs[0])
    value(dist, 1, (0.068, 0.965, 0))
    d = dist.outputs["Value"]
    skyblend = node(t, "MixRGB")
    link(t, mathnode(t, "MULTIPLY", d, 2.25), skyblend.inputs[0])
    link(t, hot, skyblend.inputs[1])
    link(t, deep, skyblend.inputs[2])
    disk = ramp(
        t,
        d,
        [(0.009, (32, 18, 10)), (0.013, (5, 2, 0.38)), (0.034, (2, 0.74, 0.24)), (0.145, (0.02, 0.01, 0.01))],
    )
    diskblend = node(t, "MixRGB")
    diskblend.blend_type = "ADD"
    value(diskblend, 0, 0.9)
    link(t, skyblend.outputs[0], diskblend.inputs[1])
    link(t, disk, diskblend.inputs[2])
    height = node(t, "SeparateXYZ")
    link(t, uv, height.inputs[0])
    fall = mathnode(t, "SUBTRACT", height.outputs["Y"], 0.795)
    fall = mathnode(t, "MULTIPLY", fall, 8)
    fall.node.use_clamp = True
    haze = node(t, "MixRGB")
    link(t, fall, haze.inputs[0])
    value(haze, 1, (0.39, 0.44, 0.55, 1))
    link(t, diskblend.outputs[0], haze.inputs[2])
    lightpath = node(t, "LightPath")
    cameraSky = node(t, "MixRGB")
    link(t, lightpath.outputs["Is Camera Ray"], cameraSky.inputs[0])
    link(t, bg.inputs[0].links[0].from_socket, cameraSky.inputs[1])
    link(t, haze.outputs[0], cameraSky.inputs[2])
    link(t, cameraSky.outputs[0], bg.inputs[0])


def lamp(k, pos, power, color, size=0.35):
    l = D.lights.new("Practical", k)
    l.energy = power
    l.color = color
    if k == "POINT":
        l.shadow_soft_size = size
    ob = D.objects.new("Practical", l)
    C.link(ob)
    ob.location = pos
    return ob


sun = lamp(
    "SUN",
    (0, 0, 0),
    0.23 if night else 1.1 if soft else 7.7 if illustration else 6.2 if dusk else 5,
    (0.42, 0.62, 1) if night else (1, 0.62, 0.33) if dusk else (1, 0.875, 0.7),
)
sun.rotation_euler = (
    Vector((0.9, -0.32, -(0.37 if illustration else 0.29 if dusk else 0.92 if not soft else 1.65)))
    .to_track_quat("-Z", "Y")
    .to_euler()
)
sun.data.angle = 0.4 if soft else 0.032
S.view_layers[0].use_pass_mist = True
mist = world.mist_settings
mist.start = 24 if shot == "B3_street" else 55 if street else 2940 if shot == "city" else 1560
mist.depth = (
    420
    if shot == "B3_street"
    else 3900 if street else 12700 if shot == "city" else 9600 if shot == "C4" else 7800
)
mist.falloff = "LINEAR"
tree = S.compositing_node_group = D.node_groups.new("Optics", "CompositorNodeTree")
tree.interface.new_socket(name="Image", in_out="OUTPUT", socket_type="NodeSocketColor")
outnode = tree.nodes.new("NodeGroupOutput")
rl = tree.nodes.new("CompositorNodeRLayers")
mix = tree.nodes.new("ShaderNodeMix")
mix.data_type = "RGBA"
veil = mathnode(tree, "MULTIPLY", rl.outputs["Mist"], 0.52 if street else 1)
if shot == "city" and dusk:
    gate = mathnode(tree, "SUBTRACT", rl.outputs["Mist"], 1)
    gate = mathnode(tree, "MULTIPLY", gate, -1.7)
    gate.node.use_clamp = True
    product = tree.nodes.new("ShaderNodeMath")
    product.operation = "MULTIPLY"
    link(tree, gate, product.inputs[0])
    link(tree, veil, product.inputs[1])
    veil = product.outputs[0]
if shot not in ("flora", "rib", "tray", "rack", "works", "plant", "flue"):
    link(tree, veil, mix.inputs[0])
else:
    value(mix, 0, 0.0)
link(tree, rl.outputs["Image"], mix.inputs[6])
value(mix, 7, (*((0.034, 0.067, 0.126) if night else (0.42, 0.48, 0.59) if dusk else (0.64, 0.81, 1.04)), 1))
if illustration:
    # Smooth only the distance matte across volume samples. Keep the colour plate sharp.
    blur = tree.nodes.new("CompositorNodeBlur")
    value(blur, "Size", (3.0, 3.0))
    link(tree, veil, blur.inputs["Image"])
    link(tree, blur.outputs[0], mix.inputs[0])
if shot == "B3_street":
    value(mix, 7, (0.083, 0.16, 0.35, 1))
gl = tree.nodes.new("CompositorNodeGlare")
value(gl, "Type", "Fog Glow")
value(gl, "Threshold", 0.85 if night else 1.7)
value(gl, "Strength", 0.44 if night else 0.22)
value(gl, "Size", 0.4)
link(tree, mix.outputs[2], gl.inputs[0])
link(tree, gl.outputs[0], outnode.inputs[0])
mats = []


def mat(name, col, rough=0.65, metal=0, emit=0, texture="", wet=False):
    m = D.materials.new(name)
    m.use_nodes = True
    t = m.node_tree
    b = t.nodes.get("Principled BSDF")
    if isinstance(col, str):
        col = rgb(col)
    value(b, "Base Color", (*col, 1))
    value(b, "Roughness", rough)
    value(b, "Metallic", metal)
    if emit:
        value(b, "Emission Color", (*col, 1))
        value(b, "Emission Strength", emit)
    if texture:
        im = node(t, "TexImage")
        im.image = D.images.load(
            os.path.abspath("reference/kit_UR/textures/T_UR_" + texture + "_BaseColor.png"), check_existing=True
        )
        im.projection = "BOX"
        p = node(t, "VectorMath")
        p.operation = "SCALE"
        value(p, "Scale", 0.47 if street else 0.063)
        link(t, node(t, "NewGeometry").outputs["Position"], p.inputs[0])
        link(t, p.outputs[0], im.inputs[0])
        mul = node(t, "MixRGB")
        mul.blend_type = "MULTIPLY"
        value(mul, 0, 0.62)
        value(mul, 1, (*col, 1))
        link(t, im.outputs[0], mul.inputs[2])
        link(t, mul.outputs[0], b.inputs[0])
        if not wet:
            bump(t, b, im.outputs[0], 0.36, 0.07)
        else:
            im2 = node(t, "TexImage")
            im2.image = D.images.load(
                os.path.abspath("reference/kit_UR/textures/T_UR_" + texture + "_WetMask.png"),
                check_existing=True,
            )
            im2.image.colorspace_settings.name = "Non-Color"
            im2.projection = "BOX"
            link(t, p.outputs[0], im2.inputs[0])
            link(t, im2.outputs[0], b.inputs["Coat Weight"])
    if wet:
        n = noise(t, 1.5, 6)
        link(t, ramp(t, n, [(0.39, (0.055,) * 3), (0.58, (0.32,) * 3)]), b.inputs["Roughness"])
        bump(t, b, noise(t, 7), 0.32, 0.021)
        value(b, "Coat Weight", 0.65)
        value(b, "Coat Roughness", 0.07)
    mats.append(m)
    return len(mats) - 1


stone = mat("Stone", "c1bcaa", texture="Mineral")
ivory = mat("Porcelain", "fff3d8", 0.34, 0.09, texture="Porcelain")
gold = mat("Gilt", "ffc057", 0.25, 0.79)
steel = mat("Alloy", "696662", 0.36, 0.65)
dark = mat("Inset", "292d31", 0.41, 0.3)
blue = mat("Lapis", "123756")
rust = mat("Port", "ac5431", texture="Trim")
asphalt = mat("Basalt", "545052", texture="Road", wet=street)
plaza = mat("Saturated limestone", "868079", texture="Mineral", wet=street)
green = [mat("Canopy", v, texture="Green") for v in ["405424", "6e8034", "253c24", "768439"]]
cyan = mat("Guide", "83dcff", 0.25, 0, 3 if night else 1)
glow = mat("Tungsten", "ffad52", 0.3, 0, 3.3 if night else 1.2)
white = mat("Opal", "ffe3b9", 0.33, 0, 3.5 if night else 1)
railLight = mat("Edge strip", "ffbb77", 0.35, 0, 6 if night else 3.4)
red = mat("Beacon", "ff3914", 0.2, 0, 18 if night else 2)
water = mat("Lagoon", "106875", 0.18, 0.28)
t = mats[water].node_tree
b = t.nodes.get("Principled BSDF")
link(
    t,
    ramp(t, noise(t, 0.003), [(0.24, rgb("14304a")), (0.52, rgb("20626b")), (0.76, rgb("45b7ab"))]),
    b.inputs[0],
)
bump(t, b, noise(t, 0.47, 5), 0.77, 0.55)
earth = mat("Land", "696653", texture="Mineral")


# Unit cell curtain wall atlases generated in linear colour. Alpha drives the emissive window mask.
def facade(tint, share, office=False):
    size = 1024
    y, x = np.indices((size, size), dtype=np.float32)
    i = (x // 32 + 32 * (y // 32)).astype(int)
    u = x % 32
    v = y % 32
    rand = np.array([[rnd() for j in range(1024)] for k in range(6)], np.float32)
    glass = (u > 2) & (u < 30) & (v > 4) & (v < 29) & (u != 16) & (v != 24)
    if not office:
        glass &= (v > 9) & (u > 4) & (u < 28)
    shade = 0.43 + 0.4 * rand[0, i] - 0.23 * (v > 26) - 0.16 * (u < 2) - 0.23 * (v < 3)
    pixels = np.ones((size, size, 4), dtype=np.float32)
    pixels[:, :, :3] = np.where(
        glass[:, :, None],
        np.array([0.054, 0.093, 0.115]) * (0.25 + rand[1, i] + rand[4, i] * (v > 17))[:, :, None],
        np.array(rgb(tint)) * shade[:, :, None],
    )
    lit = glass & (rand[2, i] < share * 0.79)
    pixels[:, :, 3] = lit * (0.25 + rand[3, i]) * (0.35 + 0.65 * (v < rand[5, i] * 20 + 14))
    m = mat("Bays", tint, 0.38, 0.25)
    t = mats[m].node_tree
    b = t.nodes.get("Principled BSDF")
    im = node(t, "TexImage")
    im.image = D.images.new("Bays", size, size, alpha=True, float_buffer=False)
    im.image.colorspace_settings.name = "Non-Color"
    im.image.alpha_mode = "CHANNEL_PACKED"
    im.image.pixels.foreach_set(pixels.ravel())
    im.image.update()
    link(t, im.outputs[0], b.inputs["Base Color"])
    value(b, "Emission Color", (1, 0.5, 0.18, 1))
    link(
        t,
        mathnode(t, "MULTIPLY", im.outputs[1], 0.86 if night else 0.78 if dusk else 0.045),
        b.inputs["Emission Strength"],
    )
    return m


walls = [
    facade(t, s, o)
    for t, s, o in [
        ("ded5be", 0.31, 0),
        ("9ba8ab", 0.43, 1),
        ("978168", 0.39, 0),
        ("d6bf9f", 0.5, 0),
        ("9aafa5", 0.3, 0),
        ("acb5bf", 0, 1),
        ("cbcab9", 0.45, 1),
    ]
]
print("materials ready", flush=True)
# Consolidate geometry in bounded batches with metric UVs.
verts = array("f")
inds = array("i")
counts = array("i")
indices = array("i")
uv = array("f")


def flush():
    if not counts:
        return
    m = D.meshes.new("Sector")
    m.vertices.add(len(verts) // 3)
    m.vertices.foreach_set("co", verts)
    m.loops.add(len(inds))
    m.loops.foreach_set("vertex_index", inds)
    m.polygons.add(len(counts))
    m.polygons.foreach_set("loop_start", np.cumsum(np.array([0, *counts[:-1]], dtype=np.int32), dtype=np.int32))
    for ma in mats:
        m.materials.append(ma)
    m.polygons.foreach_set("material_index", indices)
    m.update()
    m.uv_layers.new().data.foreach_set("uv", uv)
    C.link(D.objects.new("Sector", m))
    for ar in [verts, inds, counts, indices, uv]:
        del ar[:]


transform = None
if illustration:
    exec(open("tools/lagoon.py").read())


def geom(v, f, m, tex=None):
    if transform:
        v = [stage(*q) for q in v]
    if len(verts) > 900000:
        flush()
    base = len(verts) // 3
    for p in v:
        verts.extend(p)
    for j, q in enumerate(f):
        counts.append(len(q))
        inds.extend(base + i for i in q)
        indices.append(m[j] if type(m) in (list, tuple) else m)
        uv.extend(tex[j] if tex else [0.0] * (2 * len(q)))


def block(x, y, z, w, d, h, m, a=0, roof=None):
    c, s = basis(a)
    u = c * w * 0.5
    v = s * w * 0.5
    r = -s * d * 0.5
    t = c * d * 0.5
    lo = [
        (x - u - r, y - v - t, z),
        (x + u - r, y + v - t, z),
        (x + u + r, y + v + t, z),
        (x - u + r, y - v + t, z),
    ]
    tx = None
    if m in walls:
        U = rnd()
        V = int(rnd() * 32) / 32
        tx = [(U, V, U + q / 96, V, U + q / 96, V + h / 96, U, V + h / 96) for q in (w, d, w, d, w, d)]
        if roof == None:
            roof = stone
    geom(
        lo + [(i, j, z + h) for i, j, k in lo],
        [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7), (3, 2, 1, 0)],
        [m] * 4 + [m if roof == None else roof, dark],
        tx,
    )


def cyl(x, y, z, r, h, m, n=12, r2=None):
    if r2 == None:
        r2 = r
    lo = [(cos(i * tau / n), sin(i * tau / n)) for i in range(n)]
    geom(
        [(x + a * R, y + b * R, Z) for Z, R in [(z, r), (z + h, r2)] for a, b in lo],
        [(i, (i + 1) % n, (i + 1) % n + n, i + n) for i in range(n)]
        + [list(range(n, n * 2)), list(range(n - 1, -1, -1))],
        m,
    )


def beam(p, q, r, m, n=6):
    v = (Vector(q) - Vector(p)).normalized()
    e = v.orthogonal().normalized() * r
    f = v.cross(e)
    ring = [e * cos(i * tau / n) + f * sin(i * tau / n) for i in range(n)]
    geom(
        [Vector(o) + k for o in [p, q] for k in ring],
        [(i, (i + 1) % n, (i + 1) % n + n, i + n) for i in range(n)]
        + [list(range(n, n * 2)), list(range(n - 1, -1, -1))],
        m,
    )


def dome(x, y, z, r, h, m, n=24):
    for j in range(10):
        a = pi * j / 20
        b = a + pi / 20
        cyl(x, y, z + h * sin(a), r * cos(a), h * (sin(b) - sin(a)), m, n, r * cos(b))


closeplants = []


def bush(x, y, z, r, h=None):
    if shot == "B3_street" and 112 <= hypot(x - eye.x, y - eye.y) < 390 and z > 6:
        # Plant the silhouettes visible over the covered walk on the actual ledges.
        if (y - eye.y) > abs(x - eye.x) * 1.1:
            yaw = (x * 7.3 + y * 4.8) % 360
            if h and h > 8:
                kit("TC_Vine", x, y, z + 5.2, yaw, (1.3, 1.3, 1.25), near=False)
            else:
                kit("TC_Tree", x, y, z - 0.12, yaw, min(1.45, r * 0.31), near=False)
            return
    if street and hypot(x - eye.x, y - eye.y) < 112:
        if z < 62:
            for n in range(5):
                closeplants.append(
                    (x + r * 0.48 * cos(n * 2.4), y + r * 0.48 * sin(n * 2.4), z, 72 * n, 1 + 0.16 * n)
                )
        return
    if not h:
        h = r * 1.3
    n = 6
    m = pick(green)
    ring = [
        (
            x + cos(i * tau / n) * r * (0.6 + rnd() * 0.5),
            y + sin(i * tau / n) * r * (0.7 + rnd() * 0.45),
            z + h * (0.19 + rnd() * 0.4),
        )
        for i in range(n)
    ]
    geom(
        ring + [(x + 0.25 * r, y, z + h), (x, y, z - 0.1 * h)],
        [(i, (i + 1) % n, k) if k == 6 else (k, (i + 1) % n, i) for k in (6, 7) for i in range(n)],
        m,
    )


def line(p, q, z, w, h, m):
    x, y = p
    X, Y = q
    block((x + X) / 2, (y + Y) / 2, z, hypot(X - x, Y - y) + 0.05, w, h, m, degrees(atan2(Y - y, X - x)))


def terrain(x, y):
    return sum(h * max(0, 1 - ((x - i) / w) ** 2 - ((y - j) / d) ** 2) ** 2 for i, j, w, d, h in data["hills"])


hill = mat("Cloud forest", "37523c")
t = mats[hill].node_tree
b = t.nodes.get("Principled BSDF")
link(
    t,
    ramp(
        t,
        noise(t, 0.009, 7),
        [(0.24, rgb("162830")), (0.47, rgb("2d4432")), (0.63, rgb("57683c")), (0.8, rgb("787264"))],
    ),
    b.inputs[0],
)
bump(t, b, noise(t, 0.067), 0.65, 7)
t = mats[earth].node_tree
b = t.nodes.get("Principled BSDF")
link(
    t,
    ramp(
        t,
        noise(t, 0.012, 6),
        [(0.29, rgb("383c31")), (0.48, rgb("4e5546")), (0.56, rgb("434336")), (0.71, rgb("73684e"))],
    ),
    b.inputs[0],
)
exec(open("tools/surfaces.py").read())
exec(open("tools/instance.py").read())
exec(open("tools/sunhouse.py").read())
if shot in ("city", "survey", "B3"):
    exec(open("tools/coast.py").read())
if not street and night:
    exec(open("tools/night_grid.py").read())


def hinterland():
    for axis in range(2):
        for i in range(-25, 155):
            row = []
            for j in range(34):
                x = 65 * i
                y = 4960 + j * 71
                if axis:
                    x, y = y, x
                if x < 0 or y < 0:
                    continue
                H = (
                    min(1, j / 16)
                    * (
                        0.78
                        + 0.26 * cos(0.002 * x + 0.004 * y)
                        + 0.18 * cos(0.007 * y - 0.006 * x)
                        + 0.16 * cos(0.014 * x - 0.009 * y)
                        + rnd() * 0.085
                    )
                    * 272
                )
                amount = (
                    (0.12 + 0.82 * max(0, min(1, (x - 2200) / 3800)))
                    if not axis
                    else (0.4 + 0.44 * cos(0.00085 * y))
                )
                row.append((x, y, max(0, H * amount * (0.94 + 0.18 * sin(i * 0.1 + j * 0.14))) - 7))
            if i > 0 and len(row) == 34 and len(prev) == 34:
                geom(prev + row, [(k, k + 34, k + 35, k + 1) for k in range(33)], hill)
            prev = row


def farland():
    if not street and not illustration:
        hinterland()
    if detail and shot not in ("crown", "works", "plant"):
        return
    for l in data["land"]:
        for p, q in zip(l, l[1:]):
            if p[0] > 1900 or p[1] < 2050 or p[1] > 3640:
                continue
            length = hypot(q[0] - p[0], q[1] - p[1])
            for j in range(int(length / 6)):
                x = p[0] + (q[0] - p[0]) * j * 6 / length
                y = p[1] + (q[1] - p[1]) * j * 6 / length
                h = 5 + rnd() * 19
                cyl(x, y, -3, 18, h, shore, 7, 9)
                bush(x, y, h - 3, 8 + rnd() * 8)
    for i in range(22):
        x = 1240 + 45 * i
        y = 4230 + i * 2
        block(x, y, 0, 31, 120, 5, stone)
        block(x, y, 5, 12, 15, 40, rust)
        beam((x, y + 16, 66), (x, y - 47, 47), 1.2, rust)
        block(x, y, 46, 5, 110, 4, rust)
        for j in range(3):
            block(x + 5, y - 30 * j, 5, 8, 21, 6, blue)


def ground():
    block(2200, 2200, -3, 18000 if not illustration else 7050, 18000 if not illustration else 7050, 1, water)
    if not street and not detail:
        for l in data["land"]:
            for p, q in zip(l, l[1:]):
                L = hypot(q[0] - p[0], q[1] - p[1])
                if p[0] > 4350 or p[1] > 4200 or illustration and len(l) == 7:
                    continue
                for j in range(0, int(L), 10):
                    X = p[0] + (q[0] - p[0]) * j / L
                    Y = p[1] + (q[1] - p[1]) * j / L
                    if rnd() < 0.4:
                        cyl(X, Y, -2.1, 4 + rnd() * 8, 3 + rnd() * 4, stone, 7, 3)
                        bush(X, Y, 1, 5 + rnd() * 5)
                    if j % 70 == 0:
                        cyl(X, Y, 0, 0.41, 7, steel, 6)
                        cyl(X, Y, 7, 1, 0.65, glow)
        for i in range(240):
            x = 1240 + rnd() * 840
            y = 3490 + rnd() * 565
            a = 15 + 30 * rnd()
            R = 1 + 3 * rnd()
            block(x, y, -2, 4 * R, R, R * 0.43, blue, a)
            block(x, y, -1.9 + R * 0.42, 2 * R, 0.85 * R, 0.55 * R, stone, a)
            if i % 3 == 0:
                cyl(x, y, -1, 0.14, 3 * R, steel, 6)
        for i in range(960 if illustration else 2400):
            x = 910 + rnd() * 389
            y = 1910 + rnd() * 520
            if x < 1000 and y < 2310:
                continue
            bush(x, y, -0.4, 2.5 + rnd() * 6.8)
        for i in range(0 if illustration else 460):
            x = 690 + rnd() * 115
            y = 620 + rnd() * 830
            x += (y - 1000) * 0.29
            bush(x, y, -0.92, 5 + rnd() * 6)

    if shot in ("city", "survey"):
        # Water taxi piers along the shallows. Settlement follows the surveyed wrecks.
        for uid, lot in lots.items():
            if lot["type"] != "Resort" or illustration and bypass(lot):
                continue
            x, y, a = lot["x"], lot["y"], lot["yaw"]
            for j in range(24):
                t = tau * rnd()
                r = 12 + 20 * rnd()
                X = x + cos(t) * r
                Y = y + sin(t) * r
                cyl(X, Y, -2.1, 2.5 + rnd() * 3, 1 + rnd() * 4, pick([stone, steel, dark]), 7, 1.5)
                if j % 4 == 0:
                    bush(X, Y, -1, 3 + rnd() * 5)
            if y > 1000:
                continue
            for s in [-1, 1]:
                X, Y = place(x, y, a, s * 34, -8)
                block(X, Y, -0.48, 3.1, 59, 0.57, steel, a)
                for j in range(-28, 28, 4):
                    for side in [-1, 1]:
                        X1, Y1 = place(X, Y, a, side * 1.4, j)
                        cyl(X1, Y1, -2, 0.24, 2 + 0.45 * rnd(), dark, 6)
                        if j % 12 == 0:
                            X2, Y2 = place(X, Y, a, side * 4, j)
                            block(X2, Y2, -1.96, 3, 8, 0.81, pick([rust, steel, stone]), a)
                            block(X2, Y2, -1.15, 2, 3, 1.12, ivory, a)
        for i in range(96):
            x = 582 + rnd() * 1320
            y = 120 + rnd() * 370
            if x < 920 and y < 310:
                continue
            a = -30 + 65 * rnd()
            boat_wake(x, y, a, i)
            block(x, y, -2, 12, 3.3, 1.7, pick([rust, blue, stone]), a)
            block(x, y, -0.3, 4.2, 2.8, 1.7, ivory, a)
            cyl(x, y, 1.4, 0.143, 5, steel, 8)
            if i % 5 == 0:
                cyl(x, y, 6.4, 0.24, 0.4, glow, 8)
    for tri in data["triangles"]:
        if illustration and max(v[1] for v in tri) <= 1420 and max(v[0] for v in tri) < 900:
            continue
        geom([(*p, -0.32) for p in tri], [(0, 1, 2)], earth)
    for l in data["land"]:
        if illustration and len(l) == 7:
            continue
        for p, q in zip(l, l[1:]):
            line(p, q, -2.3, 5, 2.3, shore)
    for X, Y, w, d, h in data["hills"]:
        for i in range(-20, 20):
            for j in range(-20, 20):
                ring = [
                    (X + (i + u) * w / 20, Y + (j + v) * d / 20) for u, v in [(0, 0), (1, 0), (1, 1), (0, 1)]
                ]
                if terrain(*ring[0]) < 0.1:
                    continue
                geom([(*p, terrain(*p) - 0.42) for p in ring], [(0, 1, 2, 3)], green[0])
                if not street:
                    for _ in range(2):
                        xx, yy = ring[0]
                        x = xx + rnd() * 23
                        y = yy + rnd() * 22
                        if terrain(x, y) > 0.1:
                            bush(x, y, terrain(x, y) - 2, 3 + 7 * rnd())
    for n, l in data["streets"].items():
        if illustration and l["kind"] == "Boardwalk":
            continue
        for p, q in zip(l["points"], l["points"][1:]):
            line(p, q, -0.3, l["width"], 0.22, steel if l["kind"] == "Boardwalk" else asphalt)
    for t in tiles.values():
        if street:
            break
        for l in t["streets"].values():
            if illustration and l["kind"] == "Boardwalk":
                continue
            for x, y, z, k, f, a, off in l["lights"].values():
                if shot in ("works", "plant", "rack", "flue"):
                    xx, yy = place(x, y, a, 0, off)
                    if in_frame(xx, yy, z, 12) and hypot(xx - eye.x, yy - eye.y) < 780:
                        cyl(xx, yy, -0.31, 0.085, z + 0.31, steel, 8)
                        cyl(xx, yy, z, 0.35, 0.26, cyan if k >= 3600 else white, 12)
                elif night or dusk:
                    block(*place(x, y, a, 0, off), z, 1.05, 1.05, 0.85, cyan if k >= 3600 else glow)
                if l["kind"] == "Lane" and not detail and rnd() < 0.25:
                    X, Y = place(x, y, a, 0, off)
                    bush(X, Y, terrain(X, Y), 2 + rnd() * 2)


def spire(p):
    x, y, h, a = p["x"], p["y"], p["storeys"] * 3, p["yaw"]
    R = p["w"] * 0.5
    # Transfer deck and sheltered concourse under the independent bearing sectors.
    cyl(x, y, 0, R - 5.5, 11.8, dark, 96)
    cyl(x, y, 11.8, R, 0.2, stone, 96)
    for i in range(60):
        theta = radians(a) + tau * i / 60
        X = x + (R - 2) * cos(theta)
        Y = y + (R - 2) * sin(theta)
        count = 128 if street and hypot(X - eye.x, Y - eye.y) < 72 else 32
        cyl(X, Y, 0, 0.72, 11.8, stone, count, 1.4)
        for h1 in [0.5, 5.8, 11.55]:
            bead = 0.79 + 0.061 * h1
            if count == 128:
                cyl(X, Y, h1, bead - 0.026, 0.026, gold, count, bead)
                cyl(X, Y, h1 + 0.026, bead, 0.088, gold, count)
                cyl(X, Y, h1 + 0.114, bead, 0.026, gold, count, bead - 0.026)
                cyl(X, Y, h1 - 0.024, bead - 0.04, 0.024, steel, count)
            else:
                cyl(X, Y, h1, bead, 0.14, gold, count)
        if i % 2 == 1:
            cyl(X, Y, 11.23, 1.47, 0.16, glow, 20)
        X = x + (R - 5) * cos(theta)
        Y = y + (R - 5) * sin(theta)
        if shot in ("C3_street", "close") and x == 2060 and sin(theta) < -0.55:
            continue
        for j in range(4):
            block(X, Y, 3 * j, 4.6, 0.27, 2.82, walls[6], degrees(theta) + 90)
            block(X, Y, 3 * j + 2.84, 4.7, 0.38, 0.16, gold, degrees(theta) + 90)
    for z0 in [12.09, 15.02, 17.92]:
        for i in range(96):

            def rim(u):
                return (x + (R + 0.04) * cos(tau * u / 96), y + (R + 0.04) * sin(tau * u / 96), z0)

            beam(rim(i), rim(i + 1), 0.089, glow if z0 != 15.02 else gold, 6)
    block(x, y, 12, 26, 26, h - 12, walls[5], a)
    for j in range(18, h, 3):
        f = j / 3
        r = (
            24
            + (R - 26) * max(0, 1 - (f - 6) / (0.69 * (h / 3 - 6))) ** 2
            + 10 * max(0, 1 - (h / 3 - f) / (0.32 * (h / 3 - 6))) ** 2
        )
        cyl(x, y, j, 18.36, 3, steel if illustration else dark, 36)
        if illustration:
            cyl(x, y, j, r - 2.12, 3, ivory if j % 39 == 0 else steel, 48)
        if j % 12 == 0 or j < 36 or j >= h - 18:
            cyl(x, y, j, r - 1.97, 0.48, stone, 48)
            cyl(x, y, j + 0.48, r - 1.96, 0.18, glow if j % 24 == 0 and (night or dusk) else steel, 48)
    for j in range(12):
        t = radians(a) + tau * (j + 0.5) / 12
        X = x + 29 * cos(t)
        Y = y + 29 * sin(t)
        if j % 3 == 0:
            cyl(X, Y, h, 0.3, 7, steel, 8)
            cyl(X, Y, h + 7, 0.53, 0.9, red, 8)
    # Porcelain fascia ties the nursery ring to the transfer core.
    for j in [*range(12, h // 3 - 11, 12), h // 3 - 4, h // 3]:
        f = j
        r = (
            24
            + (R - 26) * max(0, 1 - (f - 6) / (0.69 * (h / 3 - 6))) ** 2
            + 10 * max(0, 1 - (h / 3 - f) / (0.32 * (h / 3 - 6))) ** 2
        )
        reach = 38 if j == h // 3 else r + 6.4
        cyl(x, y, j * 3 - 1.8, r + 1.24, 1.15, ivory, 80, reach - 0.2)
        cyl(x, y, j * 3 - 0.65, reach - 0.2, 0.65, ivory, 80, reach)
        cyl(x, y, j * 3 - 0.79, reach - 0.38, 0.14, glow, 80)
        if j == h // 3:
            cyl(x, y, h, 38, 0.16, stone, 80)
    if illustration:
        # Curving load paths widen below the observation terraces.
        for index in range(0, 12, 2):

            def footing(t, sign):
                theta = radians(a) + tau * index / 12 + sign * 0.026 + t * 0.63
                radius = 24.6 + 42 * max(0, 1 - t) ** 2.9
                return (x + radius * cos(theta), y + radius * sin(theta), 12 + t * h * 0.74)

            for sign in (-1, 1):
                for k in range(28):
                    beam(
                        footing(k / 28, sign),
                        footing((k + 1.015) / 28, sign),
                        1.65 + 0.97 * (1 - k / 28),
                        ivory,
                        10,
                    )
                X, Y, _ = footing(0, sign)
                cyl(X, Y, 0, 4, 13, stone, 16, 2.66)
    cyl(x, y, h + 0.16, 8.1, 2.1, dark, 48)
    dome(x, y, h + 2.26, 8.12, 4.3, ivory, 48)


clocklit = mat("Etched clock", "fde3af", 0.4, 0, 1.45)
halllit = mat("Civic glass", "ffc47e", 0.28, 0.33, 0.88)


def hall(x, y):
    z = 0
    block(x, y + 7, 0, 29, 18, 0.5, stone)
    block(x, y + 7, 0.5, 26, 14, 6, ivory)
    for i in range(-6, 7):
        X = x + i * 2
        for j in (0, 1):
            Z = 0.5 + j * 3
            block(X, y - 0.05, Z, 1.37, 0.2, 2.21, dark)
            block(X, y - 0.18, Z + 0.25, 1.18, 0.06, 1.83, halllit)
            for u in [-0.3, 0, 0.3]:
                block(X + u, y - 0.23, Z + 0.22, 0.05, 0.1, 1.88, gold)
            for k in range(10):

                def arch(l):
                    return X + 0.72 * cos(l * pi / 10), y - 0.23, Z + 2 + 0.7 * sin(l * pi / 10)

                beam(arch(k), arch(k + 1), 0.13, stone)
        cyl(X + 0.92, y - 0.6, 0.5, 0.16, 6, ivory)
        cyl(X + 0.92, y - 0.6, 0.5, 0.27, 0.42, stone)
        cyl(X + 0.92, y - 0.6, 5.95, 0.24, 0.5, gold)
    for z in (3.3, 6.35):
        block(x, y + 6, z, 27, 15, 0.25, stone)
        block(x, y + 6, z + 0.25, 27.3, 15.2, 0.08, gold)
    for i in range(-6, 7):
        X = x + i * 2
        for j in range(2):
            Z = 0.5 + j * 3
            for k in range(14):

                def vault(l):
                    return X + 0.82 * cos(l * pi / 14), y - 0.84, Z + 1.96 + 0.7 * sin(l * pi / 14)

                beam(vault(k), vault(k + 1), 0.16, ivory, 8)
            cyl(X + 0.94, y - 0.85, Z, 0.23, 0.4, stone)
            cyl(X + 0.94, y - 0.85, Z + 2.53, 0.25, 0.28, gold)

    for s in [-1, 1]:
        for j in range(14):
            block(x + s * 8.65, y + 7, 6.6 + j * 0.13, 9.5, 15 - j * 1.03, 0.14, blue)
    block(x, y + 2, 0.5, 8, 8, 9, ivory)
    block(x, y - 2.21, 0.6, 3, 0.5, 4, dark)
    block(x, y - 2.5, 0.75, 2.56, 0.11, 3.75, steel)
    for side in [-1, 1]:
        X = x + 0.63 * side
        for j in range(4):
            block(X, y - 2.57, 0.84 + j * 0.9, 1.08, 0.07, 0.76, dark)
            block(X, y - 2.63, 0.88 + j * 0.9, 0.94, 0.04, 0.68, steel)
        cyl(x + 0.19 * side, y - 2.77, 1.47, 0.04, 0.91, gold, 12)
        for Z in (1.51, 2.34):
            beam((x + 0.19 * side, y - 2.77, Z), (x + 0.19 * side, y - 2.56, Z), 0.04, gold)

    for s in [-1, 1]:
        for i in range(2):
            X = x + s * (2.3 + 0.87 * i)
            cyl(X, y - 2.36, 0.5, 0.24, 5.8, stone)
            cyl(X, y - 2.36, 5.9, 0.38, 0.32, gold)
    for j in (6, 9.4):
        block(x, y + 2, j, 8.65, 8.65, 0.36, stone)
        block(x, y + 2, j + 0.36, 8.8, 8.8, 0.1, gold)
    beam((x, y - 2, 7.99), (x, y - 2.19, 7.99), 1.34, gold, 48)
    beam((x, y - 2.19, 7.99), (x, y - 2.24, 7.99), 1.18, clocklit, 48)
    for side in [-1, 1]:
        for i in range(2):
            X = x + side * (2.36 + 0.88 * i)
            cyl(X, y - 2.24, 6.46, 0.214, 2.96, ivory, 16)
            for Z in (6.47, 6.65, 9.14, 9.28):
                cyl(X, y - 2.24, Z, 0.285, 0.135, gold, 16)
        if street:
            lamp("POINT", (x + side * 2.53, y - 3.2, 6.7), 86, (1, 0.62, 0.32))
            lamp("POINT", (x + side * 3.79, y - 4.9, 2.6), 92, (0.38, 0.63, 1))
    if shot == "B3_street":
        for i in range(72):

            def tooth(k):
                return x + 1.31 * sin(k * pi / 36), y - 2.26, 7.99 + 1.31 * cos(k * pi / 36)

            beam(tooth(i), tooth(i + 1), 0.068, gold, 12)
        for side in [-1, 1]:
            for dx in [4.57, 10.4]:
                X = x + side * dx
                block(X, y - 1.21, 2.95, 0.74, 0.063, 3.34, blue)
                for k in [-1, 1]:
                    block(X + k * 0.33, y - 1.25, 2.95, 0.037, 0.04, 3.36, gold)
                beam((X - 0.55, y - 1.22, 6.32), (X + 0.55, y - 1.22, 6.32), 0.041, gold, 10)
    for i in range(12):
        t = i * pi / 6
        beam(
            (x + 0.91 * sin(t), y - 2.26, 7.99 + 0.91 * cos(t)),
            (x + 1.11 * sin(t), y - 2.26, 7.99 + 1.11 * cos(t)),
            0.041,
            dark,
        )
    for a, b in [(-0.64, 0.46), (0.44, 0.86)]:
        beam((x, y - 2.29, 7.99), (x + a, y - 2.29, 7.99 + b), 0.065, dark)
    cyl(x, y + 2, 9.85, 4, 1.1, blue, 4, 2.2)
    cyl(x, y + 2, 10.95, 2.26, 0.29, gold, 24)
    for i in range(8):
        cyl(x + 1.72 * cos(i * pi / 4), y + 2 + 1.72 * sin(i * pi / 4), 11.2, 0.15, 3.35, ivory)
    dome(x, y + 2, 14.55, 2.07, 1.55, gold)
    cyl(x, y + 2, 16.1, 0.22, 1.55, gold, 10, 0.04)


copper = mat("Gold leaf", "f9bd54", 0.28, 0.77, 0.49 if night else 0.045)
washed = mat("Grazing light", "ffcf91", 0.64, 0.06, 0.37 if night else 0.02, texture="Porcelain")


def shell(x, y, z, r, h):
    sides = 80

    def pt(i, j, scale=1):
        a = i * tau / sides
        u = j * pi / 48
        return x + r * scale * cos(a) * cos(u), y + r * scale * sin(a) * cos(u), z + h * sin(u)

    rings = [[pt(i, j) for i in range(sides)] for j in range(25)]
    geom(
        sum(rings, []),
        [
            (sides * j + i, sides * j + (i + 1) % sides, sides * (j + 1) + (i + 1) % sides, sides * (j + 1) + i)
            for i in range(sides)
            for j in range(24)
        ],
        copper,
    )
    for i in range(0, 80, 4):
        for j in range(23):
            beam(pt(i, j, 1.005), pt(i, j + 1, 1.005), r * 0.012, gold, 6)
    cyl(x, y, z + h - 0.2, 0.084 * r, 0.12 * r, washed, 16)
    cyl(x, y, z + h + 0.12 * r, 0.051 * r, 0.31 * r, copper, 16, 0.01)


def palace(x, y):
    for i in range(138):
        ang = tau * i / 138
        X = x + 183 * cos(ang)
        Y = y + 136 * sin(ang)
        cyl(X, Y, -1, 10, 31, stone, 12)
        cyl(X, Y, 30, 10.2, 1.5, washed, 12)
        bush(X, Y, 31, 7 + rnd() * 6)
        if i % 11 == 0:
            cyl(X, Y, 20, 11, 19, ivory, 12)
            cyl(X, Y, 38, 11.5, 1.2, glow, 12)
            dome(X, Y, 39, 10, 7, gold)
    for j in range(4):
        block(x, y, 9 * j, 302 - 12 * j, 217 - 10 * j, 8.5, stone)
        block(x, y, 9 * j + 8.48, 303 - 12 * j, 218 - 10 * j, 0.62, washed)
    block(x, y, 36, 201, 121, 13.98, walls[6])
    for i in [-1, 1]:
        for j in [-1, 1]:
            X = x + i * 99
            Y = y + j * 61
            cyl(X, Y, 34, 24, 20, ivory, 24)
            cyl(X, Y, 54, 24.6, 1.6, glow, 24)
            cyl(X, Y, 55.6, 23, 9, washed, 24)
            for k in range(16):
                cyl(X + 23 * cos(k * pi / 8), Y + 23 * sin(k * pi / 8), 55, 0.8, 10, gold, 8)
            shell(X, Y, 64, 22, 18)
        for n in range(2):
            a = 0 if n == 0 else 90
            length = 102 if n == 0 else 65
            for u in range(-length + 4, length, 6):
                X, Y = place(x, y, a, u, i * (64 if n == 0 else 103))
                cyl(X, Y, 36, 1.8, 18, washed, 12)
                if u % 12:
                    cyl(X, Y, 51, 2.3, 3, gold, 12)
            for Z, H, M in [(53.9, 1.7, ivory), (55.6, 0.6, glow), (56.2, 1, gold)]:
                block(*place(x, y, a, 0, i * (63 if n == 0 else 102)), Z, length * 2, 10, H, M, a)
        for k in range(12):
            block(x, y + i * (93 - 2.2 * k), 27 + k * 0.8, 44, 2.3, 0.82, ivory)
    cyl(x, y, 48, 25, 1.98, ivory, 64)
    for sgn in [-1, 1]:
        for i in range(16):
            X = x + sgn * 125
            Y = y + i * 8 - 60
            bush(X, Y, 36, 4.6, 8 + rnd() * 6)
            if i % 3 == 1:
                cyl(X, Y, 36, 1, 6, glow, 8)
    if illustration:
        cyl(x, y, 50, 29, 23, washed, 48)
        for i in range(24):
            cyl(x + 29 * cos(i * pi / 12), y + 29 * sin(i * pi / 12), 50, 1.5, 26, gold, 10)
        shell(x, y, 75, 33, 33)
        for j in range(2):
            for k in range(130):
                theta = tau * k / 130
                X = x + (177 - 12 * j) * cos(theta)
                Y = y + (135 - 10 * j) * sin(theta)
                kit("TC_Tree", X, Y, 29 + 6 * j, 360 * rnd(), 1.12 + rnd())
                if k % 2:
                    kit(
                        "TC_Vine",
                        x + 193 * cos(theta),
                        y + 146 * sin(theta),
                        31,
                        degrees(theta) + 90,
                        (2.65, 1.8, 1 + 2 * rnd()),
                    )
    if night:
        for i in range(8):
            a = i * pi / 4
            lamp("POINT", (x + 79 * cos(a), y + 79 * sin(a), 65), 18300, (1, 0.59, 0.28), 6)


def buildings():
    global state, transform
    for id, p in lots.items():
        state = p["variant"]
        x, y, z, w, d, a, t = [p[k] for k in ["x", "y", "z", "w", "d", "yaw", "type"]]
        h = 3 * p["storeys"]
        dist = hypot(x - eye.x, y - eye.y)
        if detail and dist > (
            185
            if shot in ("tray", "flora", "rib", "lip", "rack", "intake", "cooler")
            else 3350 if shot == "crown" else 1150
        ):
            continue
        if not in_frame(x, y, z + h * 0.5, max(w, d, h) * 0.82 + 26):
            continue
        if street and (dist > 1700 or ((x - eye.x) * look.x + (y - eye.y) * look.y < -50 and dist > 80)):
            continue
        if illustration:
            if bypass(p):
                continue
            stage_plot(p)
        installed(id, p)
        if t == "SuperTower":
            spire(p)
            continue
        if t == "Commons":
            hall(x, y + 7)
            continue
        if t == "NightMarket":
            if not market:
                for side in [-1, 1]:
                    X, Y = place(x, y, a, side * 13, 0)
                    for j in range(7):
                        XX, YY = place(X, Y, a, 0, -45 + 15 * j)
                        block(XX, YY, 0, 14, 14.96, 12, walls[2 + (j % 3)], a)
                        block(XX, YY, 12, 14.1, 15, 0.5, stone, a)
                        if j % 3 == 1:
                            cyl(XX, YY, 12, 1.5, 3, steel, 8)
            continue
        if t == "Palace":
            if not street:
                palace(x, y)
            continue
        if t == "Sunhouse":
            continue
        if t in ["Park", "Plaza", "Yard", "Plantation", "Paddy"]:
            if p["district"] == "DC":
                continue
            if shot in ("works", "plant") and p["district"] == "FU" and w >= 14 and d >= 14:
                service_yard(x, y, z, w, d, a, p["variant"])
                continue
            block(x, y, z - 1.04, w, d, 1, plaza if t in ["Plaza", "Yard"] else green[1], a)
            if not street and t != "Plaza":
                for i in range(12 if t == "Park" else 5):
                    bush(*place(x, y, a, (rnd() - 0.5) * w, (rnd() - 0.5) * d), z, 2 + rnd() * 4)
            continue
        if t in ("Stilt", "Shack", "Wharf", "BoatMarket"):
            if illustration and x > 1150 and y < 640:
                continue
            if shot in ("city", "survey") or (shot == "B3" and dist < 1500):
                cluster_decks(x, y, w, d, a, p["variant"])
                continue
            block(x, y, -0.2, w, d, 0.7, stone, a)
            for j in [-1, 1]:
                X, Y = place(x, y, a, j * w * 0.3, 0)
                for k in [-1, 1]:
                    X1, Y1 = place(X, Y, a, 0, k * d * 0.29)
                    block(X1, Y1, 0.5, w * 0.44, d * 0.44, 5.06, rust, a)
                    # Galvanised pitched sheets with a capped ridge, shaded hatch and projecting eave.
                    W = w * 0.232
                    L = d * 0.233
                    H = 5.55
                    rise = 0.72 + rnd() * 1.21

                    def local(u, v, h):
                        return (*place(X1, Y1, a, u, v), h)

                    skin = pick([steel, stone, blue, rust, ivory])
                    for side in (-1, 1):
                        geom(
                            [
                                local(side * W, -L, H),
                                local(side * W, L, H),
                                local(0, L, H + rise),
                                local(0, -L, H + rise),
                            ],
                            [(0, 1, 2, 3) if side == 1 else (3, 2, 1, 0)],
                            skin,
                        )
                        geom(
                            [local(-W, side * L, H), local(W, side * L, H), local(0, side * L, H + rise)],
                            [(0, 1, 2)],
                            rust,
                        )
                    block(X1, Y1, H + rise, 0.2, 2 * L, 0.13, steel, a)
                    block(*place(X1, Y1, a, 0, -d * 0.221), 1.07, W * 0.95, 0.17, 2.9, dark, a)
                    block(*place(X1, Y1, a, 0, -d * 0.25), 3.97, W * 1.27, d * 0.11, 0.15, skin, a)
                    if rnd() < 0.4:
                        block(*place(X1, Y1, a, 0, -d * 0.229), 3.52, W * 0.8, 0.16, 0.28, glow, a)
            if rnd() < 0.5:
                block(x, y, 5.8, 2, 1, 1, glow, a)
            for s in [-1, 1]:
                for j in [-1, 1]:
                    cyl(*place(x, y, a, s * w * 0.45, j * d * 0.44), -3, 0.4, 3.9, dark, 6)
            continue
        if t == "ShopRow":
            d = 14
        if t == "Resort":
            if shot in ("city", "survey") or (shot == "B3" and dist < 1500):
                flooded_hotel(x, y, w, d, h, a, p["variant"])
                continue
            lean = 0.28 + rnd() * 0.67
            for i in range(0, h // 3):
                X, Y = place(x, y, a, (i - h / 6) * lean, 0)
                block(X, Y, i * 3 - 5, w, d, 3, walls[1], a)
                block(X, Y, i * 3 - 2, w + 5, d + 5, 0.51, ivory, a)
                for s in (-1, 1):
                    for j in range(0, w, 5):
                        block(*place(X, Y, a, j - w / 2, s * (d / 2 + 1.4)), i * 3 - 5, 0.75, 1, 3, ivory, a)
            for i in range(16):
                bush(*place(X, Y, a, rnd() * w - w / 2, (rnd() - 0.5) * d), h - 5, 2 + rnd() * 4)
            for j in range(0, w, 4):
                if rnd() < 0.55:
                    continue
                X1, Y1 = place(X, Y, a, j - w / 2, -d / 2)
                cyl(X1, Y1, h - 5, 0.52, 2 + rnd() * 5, stone, 8)
            if w >= 20:
                block(X, Y, h - 5, 9, 8, 3.4, steel, a)

            continue
        face = (
            walls[1]
            if t in ("Exchange", "Office")
            else walls[0] if t == "HighRise" else pick([walls[2], walls[3], walls[4]])
        )
        if p["era"] == "Concord":
            face = ivory
        if street and t in ["Arcology", "VertFarm", "Megablock"]:
            if shot == "B3_street":
                for u in range(0, int(w), 4):
                    X, Y = place(x, y, a, u - w * 0.5, -d * 0.46)
                    block(X, Y, z, 1.32, 1.39, h + 1.2, stone, a)

        if t == "Checkpoint":
            block(x, y, z - 1, w, d, 1, asphalt, a)
            continue
        if t == "Resort":
            z = -2
        if t in ["Megablock", "VertFarm", "Arcology"]:
            if shot in ("flora", "rib", "tray") and dist < 85:
                # Inset the southern glass face by a quarter metre. Each 1 m mullion
                # is a real kit part with a raised sill and vertical pipe chase.
                block(*place(x, y, a, 0, 0.125), z - 1, w, d - 0.25, h + 1, dark, a)
                for level in range(0, h, 3):
                    if abs(level - eye.z) > 25:
                        continue
                    for i in range(w):
                        xx, yy = place(x, y, a, i + 0.5 - w / 2, -d / 2 + 0.125)
                        if in_frame(xx, yy, z + level, 5):
                            kit("UR_Curtain", xx, yy, z + level, a)
                    block(*place(x, y, a, 0, -d / 2 + 0.125), z + level + 2.8, w, 0.26, 0.2, stone, a)
            else:
                block(x, y, z - 1, w, d, h + 1, walls[6], a)
            for j in range(3, h, 3):
                block(x, y, z + j - 0.22, w + 0.18, d + 0.18, 0.22, ivory if j % 12 == 3 else steel, a)
            for end in (-1, 1):
                for side in (-1, 1):
                    block(
                        *place(x, y, a, (w * 0.5 - 0.25) * end, (d * 0.5 - 0.25) * side),
                        z,
                        0.91,
                        0.91,
                        h + 0.5,
                        ivory,
                        a
                    )
            block(x, y, z + h, w, d, 0.2, ivory, a)
            continue
        else:
            if t == "Garrison" and w >= 120:
                # Recess behind the assembled marble skin. Keep the elevation of the roof walk.
                block(*place(x, y, a, 0, 0.4), z - 3, w, d - 0.8, h + 3, face, a)
                for side in (-1, 1):
                    block(*place(x, y, a, 0, side * (d / 2 - 1)), z + h + 0.8, w - 2, 1, 1.3, ivory, a)
                    block(*place(x, y, a, side * (w / 2 - 1), 0), z + h + 0.8, 1, d - 2, 1.3, ivory, a)
                    for i in range(-5, 6):
                        X, Y = place(x, y, a, i * 9, side * 28)
                        block(X, Y, z + h + 0.8, 8.8, 6, 0.83, stone, a)
                        if i % 3:
                            bush(X, Y, z + h + 1.63, 3.25, 6)
                        else:
                            block(X, Y, z + h + 1.63, 7.6, 5, 2.6, steel, a)
                            for k in [-2, 0, 2]:
                                block(*place(X, Y, a, k, 0), z + h + 4.23, 1.7, 4.8, 0.18, blue, a)
                    for end in (-1, 1):
                        X, Y = place(x, y, a, end * (w / 2 - 9), side * (d / 2 - 9))
                        cyl(X, Y, z + h + 0.8, 7, 5.4, ivory, 16)
                        cyl(X, Y, z + h + 6.2, 7.32, 0.61, gold, 16)
                        dome(X, Y, z + h + 6.81, 6.95, 3.8, copper)
                for k in (-1, 1):
                    block(*place(x, y, a, k * 22, 0), z + h + 0.8, 12, 36, 0.5, blue, a)
            elif len(p["bands"]) > 1:
                for (j, r), (k, _) in zip(p["bands"], p["bands"][1:] + [[h / 3, 0]]):
                    block(x, y, z + 3 * j, w - 2 * r, d - 2 * r, 3 * (k - j), face, a)
                    block(x, y, z + 3 * k - 0.42, w - 2 * r + 0.42, d - 2 * r + 0.42, 0.42, ivory, a)
                w -= 2 * r
                d -= 2 * r
            else:
                block(x, y, z - 3, w, d, h + 3, face, a)
            if h >= 20 and not street and len(p["bands"]) == 1:
                for u in range(1 + int(w / 12)):
                    X, Y = place(x, y, a, -w * 0.44 + u * 10, d * 0.499)
                    block(X, Y, z, 1.3, 1.4, h + 1, stone, a)
                for j in range(2):
                    block(x, y, z + j * 4, w + 1.4, d + 1.4, 3.9, walls[3], a)
            if p["district"] in ("ST", "FU") and t != "Resort":
                for u in range(int(w / 12)):
                    X, Y = place(x, y, a, (u + 0.5) * 12 - w * 0.5, 0)
                    block(X, Y, z + h + 1, 11, d * 0.9, 2.6, steel, a)
            if h > 21 and len(p["bands"]) == 1:
                for j in range(9, h, 9):
                    block(x, y, z + j, w + 0.8, d + 0.8, 0.47, stone, a)
                for s in [-1, 1]:
                    for u in [-1, 1]:
                        block(*place(x, y, a, w * 0.48 * s, d * 0.48 * u), z, 1.5, 1.5, h + 1, stone, a)
        if shot == "B3_street" and dist < 157 and h > 15:
            for sgn in [-1, 1]:
                for i in range(2, w, 4):
                    X, Y = place(x, y, a, i - w * 0.5, d * 0.5 * sgn)
                    block(X, Y, z, 0.34, 0.93, h, stone, a)
                    for j in range(4, min(35, h), 6):
                        if (i + j) % 8 == 0:
                            continue
                        X, Y = place(x, y, a, i - w * 0.5 + 1, d * 0.5 * sgn)
                        block(X, Y, z + j, 2.71, 1.98, 0.21, stone, a)
                        block(*place(X, Y, a, 0, sgn * 0.72), z + j + 0.22, 2.71, 0.16, 0.8, steel, a)
                for i in range(2, d, 5):
                    block(*place(x, y, a, w * 0.5 * sgn, i - d * 0.5), z, 0.83, 0.41, h + 1, stone, a)
        lid = [stone, steel, stone, rust, stone, dark][p["variant"] % 6] if p["district"] == "HA" else stone
        block(
            x,
            y,
            z + h,
            w + 1,
            d + 1,
            0.2 if p.get("planting") and t in ("Office", "Apartments", "HighRise", "Tenement") else 0.8,
            lid,
            a,
        )
        if p["district"] == "FU" and shot in ("works", "plant") and w >= 26:
            for u in range(6, w - 5, 12):
                kit("TC_Condenser", *place(x, y, a, u - w * 0.5, 0), z + h + 3.6, a, near=False)
                kit("TC_Rack", *place(x, y, a, u - w * 0.5, d * 0.29), z + h + 3.6, a, (1.5, 1, 1), near=False)
        if p["district"] == "FU" and t in ("Refinery", "Factory", "PowerPlant"):
            for i in range(1 + (t == "PowerPlant")):
                X, Y = place(x, y, a, w * 0.28, i * 13)
                H = (36 if t != "Factory" else 11) + 26 * rnd()
                cyl(X, Y, z + h, 3.3, H, stone, 16, 1.9)
                cyl(X, Y, z + h + H, 2, 2, rust)
                cyl(X, Y, z + h + H + 2, 0.55, 1, red)
                for k in [5, 10, 15]:
                    cyl(X, Y, z + h + H - k, 2.3, 1.6, rust)
            for i in range(1 + int(rnd() * 3)):
                X, Y = place(x, y, a, -w * 0.25, (i - 1) * min(16, d * 0.29))
                H = 6 + rnd() * 11
                cyl(X, Y, z + h, 6, H, steel, 16)
                dome(X, Y, z + h + H, 5.9, 1.84, stone)
                cyl(X, Y, z + h + H - 0.68, 6.2, 0.49, gold, 16)
            for i in range(3):
                block(*place(x, y, a, -w * 0.12 + i * 1.7, 0), z + h + 3.56, 1.14, d * 0.96, 1.13, rust, a)
        if p["district"] == "HA" and not street:
            for side in [-1, 1]:
                for j in range(3, h, 6):
                    X, Y = place(x, y, a, (rnd() - 0.5) * w * 0.73, d * 0.5 * side)
                    block(X, Y, z + j, 3.56, 1.79, 0.26, stone, a)
                    block(X, Y, z + j + 2.3, 3.7, 1.45, 0.24, pick([rust, blue, steel]), a)
            for j in range(2):
                block(
                    *place(x, y, a, w * (rnd() - 0.5) * 0.6, 0),
                    z + h + 0.8,
                    3.5,
                    3,
                    1.6,
                    pick([rust, blue, stone]),
                    a
                )
            if rnd() < 0.42:
                cyl(*place(x, y, a, w * 0.34, d * 0.28), z + h + 0.8, 1.46, 3.16, blue, 12)
            if rnd() < 0.6:
                bush(*place(x, y, a, -w * 0.5, d * 0.46), z, 2.6 + rnd() * 2, 7)
        for i in range(
            0 if len(p["bands"]) > 1 or t in ("Office", "Apartments", "Tenement") else int(min(w / 5, 7))
        ):
            X, Y = place(x, y, a, (rnd() - 0.5) * w * 0.72, (rnd() - 0.5) * d * 0.72)
            block(X, Y, z + h + 0.8, 2 + rnd() * 4, 2 + rnd() * 4, 1 + rnd() * 4, pick([steel, dark, stone]), a)

        if h > 35 and w > 12:
            cyl(x, y, z + h, 1.2, 6, steel)
            cyl(x, y, z + h + 6, 0.31, 7 + 12 * rnd(), dark, 6)
            cyl(x, y, z + h + 13, 0.49, 1, red)
    transform = None


if street:
    exec(open("tools/street.py").read().split("# ASSEMBLE")[0])
farland()
ground()
if illustration:
    eastern_slope()
network()
buildings()
flush()
if street:
    exec(open("tools/street.py").read().split("# ASSEMBLE")[1])
build_instances()
light_budget()
flush()
import resource, atexit

atexit.register(lambda: print("Peak KiB", resource.getrusage(resource.RUSAGE_SELF).ru_maxrss, flush=True))
print("City assembled", len(D.objects), flush=True)
if light == "three":
    exec(open("tools/lights.py").read())
else:
    bpy.ops.render.render(write_still=True)
