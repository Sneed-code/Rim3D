"""Marl Longnoon's head and what was in it (docs/design/story.md, sneed 2026-12-25): for the scene TheChip and the bag.

    blender -b --factory-startup --python-exit-code 3 --python tools/story/longnoon.py -- <out> <raw kin folder> <makehuman folder> <scans> [view ...]

raw kin folder: assets/raw/kin of lizard_pack.zip (docs/status/klsapb.md); makehuman folder: base.obj and eyes.obj (data/eyes/high-poly) from
MakeHuman's repository (CC0); scans: ambientCG Leather026 and Metal012, 1K. First tools/story/longnoon_skin.py <out> <raw kin folder>.
Writes LongnoonHead (the head on its cord, a slit behind the left ear), LongnoonSlot (the chip as it sits in the slit) and LongnoonChip (the
chip out of it, on its wires). All stand about the point they are held at. Nose to -Y, metres. With views it renders them instead."""
import math
import os
import sys

import bpy
import mathutils.kdtree
import bmesh
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

out, raw, mh, scans, *views = sys.argv[sys.argv.index("--") + 1:]
rng = np.random.default_rng(11)
HANG = .088                     # from the crown to the fist
CROWN = np.array([0, -.062, 1.698])
HOLD = CROWN + [0, 0, HANG]     # the origin of every model here
SCAR = np.array([.0, .0, .0])   # set below, on the skin
SLIT = (.0024, .0068)           # half height, half width


def noise(p, scale, seed=0):
    from mathutils import noise as mn
    return np.array([mn.noise(Vector(q * scale + seed * 17.3)) for q in np.atleast_2d(p)])


def obj(name, v, f, mat, uv=None, col=None, smooth=True):
    me = bpy.data.meshes.new(name)
    me.from_pydata(np.asarray(v, float).tolist(), [], [tuple(map(int, q)) for q in f])
    me.polygons.foreach_set("use_smooth", np.full(len(me.polygons), smooth))
    if uv is not None:
        me.uv_layers.new(name="uv").data.foreach_set("uv", np.asarray(uv, "f4").ravel())
    if col is not None:
        me.color_attributes.new("Col", "FLOAT_COLOR", "POINT").data.foreach_set("color", np.c_[col, np.ones(len(col))].astype("f4").ravel())
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


def picture(path, data=False):
    im = bpy.data.images.load(path)
    im.colorspace_settings.name = "Non-Color" if data else "sRGB"
    return im


def material(name, colour=None, rough=.6, metal=0., height=None, tile=None, bump=.0004, scan=None, vertex=False, tint=None, noise_=None, emit=0., spec=.5):
    """A surface: a scan by the box round it or the points' own colours, with fine grain in its height."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links
    b = n["Principled BSDF"]
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    b.inputs["Specular IOR Level"].default_value = spec
    c = None
    if vertex:
        c = n.new("ShaderNodeVertexColor")
        c.layer_name = "Col"
        c = c.outputs[0]
    tc = n.new("ShaderNodeTexCoord")
    if scan:
        mp = n.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (1 / tile,) * 3
        l.new(tc.outputs["Object"], mp.inputs[0])
        def tex(kind, data):
            t = n.new("ShaderNodeTexImage")
            t.image = picture(f"{scans}/{scan}/{scan}_1K-JPG_{kind}.jpg", data)
            t.projection, t.projection_blend = "BOX", .3
            l.new(mp.outputs[0], t.inputs[0])
            return t.outputs[0]
        mul = n.new("ShaderNodeMix")
        mul.data_type, mul.blend_type = "RGBA", "MULTIPLY"
        mul.inputs["Factor"].default_value = 1
        l.new(tex("Color", False), mul.inputs["A"])
        if c:
            l.new(c, mul.inputs["B"])
        else:
            mul.inputs["B"].default_value = (*(tint or (1, 1, 1)), 1)
        c = mul.outputs["Result"]
        h = tex("Displacement", True)
        l.new(tex("Roughness", True), b.inputs["Roughness"])
    else:
        t = n.new("ShaderNodeTexNoise")
        t.inputs["Scale"].default_value = noise_ or 900
        t.inputs["Detail"].default_value = 6
        l.new(tc.outputs["Object"], t.inputs["Vector"])
        h = t.outputs[0]
        if c is None and colour:
            r = n.new("ShaderNodeValToRGB")
            r.color_ramp.elements[0].color = (*[x * .72 for x in colour], 1)
            r.color_ramp.elements[1].color = (*[min(1, x * 1.18) for x in colour], 1)
            r.color_ramp.elements[0].position, r.color_ramp.elements[1].position = .3, .7
            l.new(h, r.inputs[0])
            c = r.outputs[0]
    if c:
        l.new(c, b.inputs["Base Color"])
    if emit:
        b.inputs["Emission Strength"].default_value = emit
        b.inputs["Emission Color"].default_value = (*colour, 1)
    bp = n.new("ShaderNodeBump")
    bp.inputs["Distance"].default_value = bump
    l.new(h, bp.inputs["Height"])
    l.new(bp.outputs[0], b.inputs["Normal"])
    return m


def tube(path, r, sides=8, twist=0., ends=True):
    """A round cord along points; r one radius or one for each point."""
    p = np.asarray(path, float)
    r = np.broadcast_to(r, len(p)).astype(float)
    t = np.gradient(p, axis=0)
    t /= np.linalg.norm(t, axis=1)[:, None]
    a = np.cross(t[0], [0, 0, 1]) if abs(t[0][2]) < .9 else np.cross(t[0], [1, 0, 0])
    v, f = [], []
    for i in range(len(p)):
        a = a - t[i] * a.dot(t[i])
        a /= np.linalg.norm(a)
        b = np.cross(t[i], a)
        for k in range(sides):
            w = 2 * math.pi * k / sides
            v.append(p[i] + r[i] * (a * math.cos(w) + b * math.sin(w)))
    for i in range(len(p) - 1):
        for k in range(sides):
            j = (k + 1) % sides
            f.append((i * sides + k, i * sides + j, i * sides + sides + j, i * sides + sides + k))
    if ends:
        f += [tuple(range(sides))[::-1], tuple(range((len(p) - 1) * sides, len(p) * sides))]
    return np.array(v), f


def smooth_path(p, n):
    p = np.asarray(p, float)
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
    q = np.linspace(0, s[-1], n)
    x = np.stack([np.interp(q, s, p[:, k]) for k in range(3)], 1)
    for _ in range(max(2, n // 40)):
        x[1:-1] = (x[:-2] + 2 * x[1:-1] + x[2:]) / 4
    return x


def rope(path, r, turns, mat, name, seed=0):
    """Three twisted strands of rawhide."""
    n = max(24, int(np.linalg.norm(np.diff(path, axis=0), axis=1).sum() / .0011))
    p = smooth_path(path, n)
    t = np.gradient(p, axis=0)
    t /= np.linalg.norm(t, axis=1)[:, None]
    a = np.cross(t[0], [.3, .5, .81])
    A = []
    for i in range(n):
        a = a - t[i] * a.dot(t[i])
        a /= np.linalg.norm(a)
        A.append(a.copy())
    A = np.array(A)
    B = np.cross(t, A)
    length = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
    V, F, C = [], [], []
    for k in range(3):
        w = length * turns * 2 * math.pi + k * 2 * math.pi / 3
        c = p + (A * np.cos(w)[:, None] + B * np.sin(w)[:, None]) * r * .52
        v, f = tube(c, r * (.56 + .05 * noise(c, 260, seed + k)), 7)
        F += [tuple(i + sum(map(len, V)) for i in q) for q in f]
        tone = 1 + .30 * noise(v, 90, seed + 5 * k) - .1 * k
        V.append(v)
        C.append(np.array([2.6, 2.0, 1.45]) * tone[:, None])
    return obj(name, np.vstack(V), F, mat, col=np.clip(np.vstack(C), .02, 4))


def lump(centre, size, mat, name, col, seed=0, rough=.25):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=4, radius=1)
    v = np.array([q.co[:] for q in bm.verts])
    f = [[q.index for q in p.verts] for p in bm.faces]
    bm.free()
    v = v * (1 + rough * noise(v, 1.7, seed) + rough * .4 * noise(v, 5, seed))[:, None]
    return obj(name, v * size + centre, f, mat, col=np.array(col) * (1 + .25 * noise(v, 3, seed))[:, None])


bpy.ops.wm.read_factory_settings(use_empty=True)
Z = np.load(f"{raw}/kin_lizard_CreatorMale.npz")
S = np.load(f"{out}/skin.npz")
P, F, UV = S["P"], S["F"], S["UV"]

# ---- skin: the game's own outline (two rounds of smoothing), cut off across the neck with a torn edge
skin = bpy.data.materials.new("LongnoonSkin")
skin.use_nodes = True
nt = skin.node_tree
bs = nt.nodes["Principled BSDF"]
for kind, slot in (("Color", "Base Color"), ("Rough", "Roughness"), ("Normal", None)):
    if not os.path.exists(f"{out}/T_LongnoonSkin_{kind}.png"):
        continue
    t = nt.nodes.new("ShaderNodeTexImage")
    t.image = picture(f"{out}/T_LongnoonSkin_{kind}.png", kind != "Color")
    if slot:
        nt.links.new(t.outputs[0], bs.inputs[slot])
    else:
        nm = nt.nodes.new("ShaderNodeNormalMap")
        nm.uv_map = "uv"
        nt.links.new(t.outputs[0], nm.inputs["Color"])
        nt.links.new(nm.outputs[0], bs.inputs["Normal"])
used = np.unique(F)
at = np.full(len(P), -1)
at[used] = np.arange(len(used))
o = obj("Skin", P[used], at[F], skin, UV)
m = o.modifiers.new("s", "SUBSURF")
m.levels = m.render_levels = 2
m.boundary_smooth = "PRESERVE_CORNERS"
bpy.context.view_layer.update()
me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
V = np.empty(len(me.vertices) * 3, "f4")
me.vertices.foreach_get("co", V)
V = V.reshape(-1, 3).astype(float)
Q = np.empty(len(me.loops), "i4")
me.loops.foreach_get("vertex_index", Q)
Q = Q.reshape(-1, 4)
U = np.empty(len(me.loops) * 2, "f4")
me.uv_layers[0].data.foreach_get("uv", U)
U = U.reshape(-1, 4, 2)
bpy.data.objects.remove(o)
cut = lambda p: p[..., 2] - (1.522 + .30 * (p[..., 1] + .03)) - (.0045 * noise(p.reshape(-1, 3), 55, 1) + .003 * noise(p.reshape(-1, 3), 160, 2)).reshape(p.shape[:-1])
keep = cut(V[Q].mean(1)) > 0
# in one piece: what hangs on the biggest part only
Q, U = Q[keep], U[keep]
label = np.arange(len(V))
for _ in range(400):
    low = label[Q].min(1)
    new = label.copy()
    np.minimum.at(new, Q, low[:, None].repeat(4, 1))
    if (new == label).all():
        break
    label = new
root = label[Q[:, 0]]
big = np.bincount(root).argmax()
Q, U = Q[root == big], U[root == big]
used = np.unique(Q)
at = np.full(len(V), -1)
at[used] = np.arange(len(used))
V, Q = V[used], at[Q]
_n = {}
for q in Q:
    for i in range(4):
        a, b = sorted((int(q[i]), int(q[(i + 1) % 4])))
        _n[(a, b)] = _n.get((a, b), 0) + 1
rim = np.array([e for e, k in _n.items() if k == 1])
low_ = np.unique(rim[V[rim][..., 2].max(1) < 1.56])
for _ in range(3):                                      # torn, not stepped
    s_, k_ = np.zeros_like(V), np.zeros(len(V))
    for a, b in rim:
        s_[a] += V[b]
        s_[b] += V[a]
        k_[a] += 1
        k_[b] += 1
    ok = low_[k_[low_] == 2]
    V[ok] = V[ok] * .5 + s_[ok] / 2 * .5
tree = BVHTree.FromPolygons(V.tolist(), Q.tolist())
np.savez(f"{out}/cut.npz", V=V, Q=Q, U=U)

# where the chip is: behind and above the left ear's opening, on the side of the skull
hit, normal, _, _ = tree.ray_cast(Vector((.3, -.052, 1.660)), Vector((-1, 0, 0)))
SCAR = np.array(hit)
normal = np.array(normal)
upwards = np.array([0, 0, 1.]) - normal * normal[2]
upwards /= np.linalg.norm(upwards)
along = np.cross(upwards, normal)
print("SCAR", SCAR.round(4), normal.round(3), "from the hand", (SCAR - HOLD).round(4))
np.savez(f"{out}/scar.npz", at=SCAR, n=normal, up=upwards, along=along, slit=SLIT)

flesh = material("LongnoonFlesh", vertex=True, rough=.62, bump=.0010, noise_=420)
bone = material("LongnoonBone", vertex=True, rough=.6, bump=.0004, noise_=700)
hide = material("LongnoonCord", vertex=True, scan="Leather026", tile=.05, bump=.0003)
horn_ = material("LongnoonHorn", vertex=True, rough=.55, bump=.0004, noise_=600)
mouth = material("LongnoonMouth", vertex=True, rough=.42, bump=.0004, noise_=800)
o = obj("Skin", V, Q, skin, U.reshape(-1, 2))

# ---- the stump: the rim turned in, muscle in bundles, the neck bone, the windpipe
from collections import Counter
edges = Counter(tuple(sorted((int(q[i]), int(q[(i + 1) % 4])))) for q in Q for i in range(4))
nxt = {}
for q in Q:
    for i in range(4):
        a, b = int(q[i]), int(q[(i + 1) % 4])
        if edges[tuple(sorted((a, b)))] == 1:
            nxt[b] = a
rings = []
left = dict(nxt)
while left:
    s = next(iter(left))
    r = [s]
    while r[-1] in left:
        n_ = left.pop(r[-1])
        if n_ == s:
            break
        r.append(n_)
    rings.append(r)
ring = max(rings, key=lambda r: np.ptp(V[r][:, 1]))
R0 = V[ring]
C0 = R0.mean(0)
n = len(ring)
steps = 26
vs, fs, cs = [], [], []
ang = np.arctan2(R0[:, 0] - C0[0], R0[:, 1] - C0[1])
spine = np.array([0, C0[1] + .028])
pipe = np.array([0, C0[1] - .034])
flat = R0.copy()
for _ in range(60):
    flat[:, 2] = (np.roll(flat[:, 2], 1) + flat[:, 2] + np.roll(flat[:, 2], -1)) / 3
for k in range(steps):
    w = k / (steps - 1)
    p = C0 + (R0 - C0) * (1 - w * .985)
    p[:, 2] = R0[:, 2] * max(0, 1 - 5 * w) + (C0[2] + (flat[:, 2] - C0[2]) * (1 - w)) * min(1, 5 * w)
    q = np.c_[p[:, :2] * 1.0, np.zeros(n)]
    fibre = noise(np.c_[q[:, 0] * 1.4, q[:, 1] * 1.4, q[:, 2]], 70, 3)
    fine = noise(q, 260, 4)
    lift = .004 + .0065 * fibre + .0022 * fine            # up into the neck: the skin stands out over it
    lift *= min(1, w * 8)
    ds, dp = np.linalg.norm(p[:, :2] - spine, axis=1), np.linalg.norm(p[:, :2] - pipe, axis=1)
    lift += -.007 * np.exp(-(ds / .016) ** 4)              # the bone's muscles hold on to it
    lift += .020 * np.exp(-(dp / .0085) ** 4) - .004 * np.exp(-((dp - .0125) / .003) ** 2)
    p[:, 2] += lift
    vs.append(p)
    t = np.clip(.5 + .9 * fibre + .5 * fine, 0, 1)[:, None]
    c = np.array([.085, .016, .012]) * (1 - t) + np.array([.31, .070, .050]) * t
    rim = math.exp(-(w / .055) ** 2)
    c = c * (1 - rim) + np.array([.33, .23, .13]) * rim
    pale = np.exp(-((dp - .0125) / .0026) ** 2)[:, None]
    c = c * (1 - pale) + np.array([.42, .33, .27]) * pale
    dark = np.exp(-(dp / .009) ** 4)[:, None]
    cs.append(c * (1 - .85 * dark))
for k in range(steps - 1):
    for i in range(n):
        j = (i + 1) % n
        fs.append((k * n + i, k * n + j, k * n + n + j, k * n + n + i))
fs.append(tuple((steps - 1) * n + i for i in range(n)))
obj("Stump", np.vstack(vs), fs, flesh, col=np.vstack(cs))
# the neck bone: a body with a hole behind it and three broken spurs
z0 = C0[2] + .0035
bm = []
v, f = tube([(0, spine[1] - .004, z0 + .012), (0, spine[1] - .004, z0 + .002), (0, spine[1] - .004, z0 - .0022), (0, spine[1] - .004, z0 - .003), (0, spine[1] - .004, z0 - .0024), (0, spine[1] - .004, z0 + .003)], [.0135, .0135, .0130, .0112, .0080, .0060], 40)
v += normal[None] * 0 + (.0009 * noise(v, 240, 6))[:, None]
obj("Vertebra", v, f, bone, col=np.array([.36, .235, .150]) * (1 + .6 * noise(v, 160, 7))[:, None])
for k, (x, y, lean) in enumerate(((.019, .008, .5), (-.018, .010, -.6), (.001, .026, 0))):
    v, f = tube([(x * .5, spine[1] + y * .3, z0 + .008), (x, spine[1] + y, z0 + .001), (x * 1.18, spine[1] + y * 1.15, z0 - .0045)], [.0055, .0042, .0022], 14)
    v += (.0012 * noise(v, 330, 8 + k))[:, None]
    obj(f"Spur{k}", v, f, bone, col=np.array([.33, .20, .125]) * (1 + .6 * noise(v, 160, 9))[:, None])
for k in range(9):   # strings of sinew and vessels that came off longer than the rest
    a = rng.uniform(0, 2 * math.pi)
    r = rng.uniform(.018, .036)
    s = np.array([math.sin(a) * r, C0[1] + math.cos(a) * r * 1.0, z0 + .008])
    length = rng.uniform(.006, .017)
    path = [s, s + [0, 0, -.008], s + [rng.uniform(-.003, .003), rng.uniform(-.003, .003), -.008 - length]]
    v, f = tube(smooth_path(path, 14), np.linspace(.0019, .0006, 14) * rng.uniform(.7, 1.5), 8)
    tone = np.array([.19, .040, .032]) if k % 3 else np.array([.40, .29, .20])
    obj(f"String{k}", v + (.0004 * noise(v, 500, k))[:, None], f, flesh, col=tone * (1 + .3 * noise(v, 200, k))[:, None])

# ---- eyes, teeth, tongue, scales that stand up
EV, ET, EF, EFT = [], [], [], []
for line in open(f"{mh}/eyes.obj"):
    p = line.split()
    if p and p[0] == "v":
        EV.append(p[1:4])
    elif p and p[0] == "vt":
        ET.append([float(a) for a in p[1:3]])
    elif p and p[0] == "f":
        EF.append([int(a.split("/")[0]) - 1 for a in p[1:]])
        EFT.append([int(a.split("/")[1]) - 1 for a in p[1:]])
eye = bpy.data.materials.new("LongnoonEye")
eye.use_nodes = True
t = eye.node_tree.nodes.new("ShaderNodeTexImage")
t.image = picture(f"{out}/T_LongnoonEye_Color.png")
eye.node_tree.links.new(t.outputs[0], eye.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
eye.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = .07
ew = Z["eyes"] + Z["eyes_d"]
part = np.arange(len(ew))        # the clear shell in front has no picture of its own: it goes
for _ in range(80):
    for q in EF:
        part[q] = part[q].min()
shells = {part[np.where(ew[:, 0] * s > 0)[0][ew[ew[:, 0] * s > 0][:, 1].argmin()]] for s in (1, -1)}
clear = [part[q[0]] in shells for q in EF]
obj("Eyes", ew, [q for q, c in zip(EF, clear) if not c], eye, [ET[i] for q, c in zip(EFT, clear) if not c for i in q])
print("EYES", len(EF), "faces, clear", sum(clear))
OPEN = float(S["open"])
obj("Teeth", Z["teeth"] + OPEN * Z["teeth_open"], Z["teeth_t"], mouth, col=Z["teeth_c"] * [.86, .80, .68])
tongue = list(Z["tongue_f"]) + [tuple(e) for e in Z["tongue_ends"]]
obj("Tongue", Z["tongue"] + OPEN * Z["tongue_open"], tongue, mouth, col=Z["tongue_c"] * [.60, .62, .66])
hv, hf = Z["horn"].astype(float), Z["horn_f"]
hf = hf[(Z["horn_tail"][hf].max(1) < 0)]
# The lizard's record has some of the spines twice, all but in the same place: the second of each goes, whole.
mid_, piece = hv[hf].mean(1), np.arange(len(hv))
for _ in range(400):  # every point takes the lowest number it is joined to
    low = piece[hf].min(1)
    had = piece.copy()
    for k in range(hf.shape[1]):
        np.minimum.at(piece, hf[:, k], low)
    if (piece == had).all():
        break
piece = piece[hf[:, 0]]
near = mathutils.kdtree.KDTree(len(hf))
for i, c in enumerate(mid_):
    near.insert(c, i)
near.balance()
twin = np.array([any(piece[j] < piece[i] for _, j, _ in near.find_range(c, .0012)) for i, c in enumerate(mid_)])
once = np.array([twin[piece == p].mean() < .4 for p in piece])
print("SPINES", len(np.unique(piece)), "of them, there twice:", len(np.unique(piece[~once])), flush=True)
hf = hf[once]
hf = hf[cut(hv[hf].mean(1)) > .004]
used = np.unique(hf)
at = np.full(len(hv), -1)
at[used] = np.arange(len(used))
near = np.linalg.norm((hv[used] - SCAR) @ np.c_[along, upwards, normal] / [.010, .018, .02], axis=1)
C = S["horn"][used]
tip = Z["horn_t"][used].astype(float)[:, None]
C = (C * .62 + C.mean(1)[:, None] * .22) * (1 + .5 * noise(hv[used], 300, 12))[:, None]
C = C * (1 - tip ** 2 * .65)
ok = np.isin(at[hf], np.where(near < 1)[0]).sum(1) == 0
obj("Scales", hv[used], at[hf][ok], horn_, col=C)

# ---- the cord: two loops round the head, before and behind the ears, tied over the crown
def around(y0, tilt, r, wander, seed):
    """The way of a cord drawn tight round the head: over the bumps, not into the hollows."""
    c = np.array([0, y0, 1.615])
    pts, w = [], np.linspace(0, 2 * math.pi, 180, endpoint=False)
    reach = []
    for a in w:
        d = np.array([math.sin(a), math.sin(a * 3 + seed) * wander - math.cos(a) * tilt, math.cos(a)])
        far = 0
        for _ in range(1):
            h = tree.ray_cast(Vector(c + d / np.linalg.norm(d) * .3), Vector(-d))
            far = np.linalg.norm(np.array(h[0]) - c) if h[0] else .08
        reach.append(far)
        pts.append(d / np.linalg.norm(d))
    pts, reach = np.array(pts), np.array(reach)
    x = pts * reach[:, None] + c
    from scipy.spatial import ConvexHull
    q = np.c_[x[:, 0], x[:, 2]]
    hull = ConvexHull(q)
    for i in range(len(x)):      # out to the straight line between the points it lies on
        dd = np.array([math.sin(w[i]), math.cos(w[i])])
        s = min((-e[2] - e[:2] @ c[[0, 2]]) / (e[:2] @ dd) for e in hull.equations if e[:2] @ dd > 1e-6)
        reach[i] = max(reach[i], min(s, reach[i] + .006))
    x = pts * (reach + r * .72)[:, None] + c
    return np.vstack([x, x[:2]])


rc = .0027
front = around(-.100, -.34, rc, .015, 0)
back = around(-.022, .34, rc, .02, 1)
rope(front, rc, 95, hide, "CordFront", 1)
rope(back, rc, 95, hide, "CordBack", 2)
top = np.array([0, CROWN[1], max(front[0][2], back[0][2]) + .004])
for k, (a, b) in enumerate(((front[0], top), (back[0], top))):
    rope(smooth_path([a + [.003, 0, 0], a + [.002, 0, .004], (a + b) / 2 + [0, 0, .006], b], 30), rc, 95, hide, f"CordUp{k}", 4 + k)
for k in range(5):   # the knot
    a = np.linspace(0, 2 * math.pi, 40)
    tilt = Matrix.Rotation(k * 1.2, 3, "Z") @ Matrix.Rotation(.5 + .35 * k, 3, "X")
    x = np.stack([np.cos(a) * .0062, np.sin(a) * .0062, .0014 * np.sin(2 * a)], 1) @ np.array(tilt).T + top + [0, 0, .003]
    rope(x, rc * .95, 95, hide, f"Knot{k}", 8 + k)
# up on both sides of the hand and through the fist, which lies across
tie = top + [0, 0, .007]
way = [tie, tie * .45 + (HOLD + [-.040, .002, -.030]) * .55, HOLD + [-.047, .001, -.014], HOLD + [-.036, 0, -.001], HOLD, HOLD + [.036, 0, -.001],
       HOLD + [.047, -.001, -.014], tie * .45 + (HOLD + [.040, -.002, -.030]) * .55, tie + [.001, .001, 0]]
rope(smooth_path(way, 160), rc, 95, hide, "Loop", 21)
for k, s in enumerate((-1, 1)):                 # its two ends
    e = top + [0, 0, .004]
    path = [e, e + [s * .010, -.010, .006], e + [s * .024, -.020, -.006], e + [s * (.031 + .006 * k), -.026, -.030 - .012 * k]]
    rope(smooth_path(path, 40), rc * .9, 95, hide, f"End{k}", 30 + k)

head_parts = [o for o in bpy.data.objects if o.type == "MESH"]


# ---- the chip: a joywire's smooth capsule, cut open and built on by somebody else
white = material("ChipCeramic", (.62, .60, .55), .32, bump=.00002, noise_=2600)
gold = material("ChipGold", (.72, .47, .16), .30, 1., bump=.00002, noise_=3000)
board = material("ChipBoard", (.020, .055, .040), .45, bump=.00003, noise_=2500)
black = material("ChipBlack", (.018, .018, .020), .38, bump=.00002, noise_=3500)
solder = material("ChipSolder", (.42, .42, .44), .34, 1., bump=.00005, noise_=2400)
glue = material("ChipGlue", (.33, .17, .035), .22, bump=.00004, noise_=1500)
lamp = material("ChipLamp", (.10, .32, .46), .12, noise_=3000)


def block(size, at_, mat, name, b=.00025, turn=0.):
    bm_ = bmesh.new()
    bmesh.ops.create_cube(bm_, size=1)
    bmesh.ops.scale(bm_, vec=size, verts=bm_.verts)
    bmesh.ops.bevel(bm_, geom=bm_.edges[:] + bm_.verts[:], offset=min(b, min(size) * .45), segments=3, affect="EDGES", profile=.5)
    me_ = bpy.data.meshes.new(name)
    bm_.to_mesh(me_)
    bm_.free()
    me_.transform(Matrix.Translation(at_) @ Matrix.Rotation(turn, 4, "Z"))
    me_.polygons.foreach_set("use_smooth", np.ones(len(me_.polygons), bool))
    ob = bpy.data.objects.new(name, me_)
    bpy.context.scene.collection.objects.link(ob)
    me_.materials.append(mat)
    return ob


def chip(wires):
    """Its own frame: x across (11 mm), y along (20 mm, up out of the slit), z its thickness, the built-on side to +z."""
    made = []
    add = made.append
    add(block((.0052, .0205, .0024), (0, 0, 0), white, "Capsule", .00115))
    # its smooth side: a seam all round, what it said on it, and a number somebody scratched in later
    add(block((.00535, .00016, .00255), (0, .0048, 0), black, "Seam", .00005))
    for k in range(9):
        add(block((.00022, .0011 if k % 3 else .0017, .00008), (-.0013 + k * .00033, .0028, -.00121), glue, f"Mark{k}", .00003))
    for k, (x, y, lx, turn_) in enumerate(((-.0008, -.0004, .0016, 1.45), (-.0002, -.0005, .0015, 1.70), (.0006, .0000, .0009, .35), (.0008, -.0007, .0011, -.6), (.0006, -.0012, .0009, .2), (0, -.0022, .0026, .04))):
        add(block((lx, .00010, .00006), (x, y, -.00121), black, f"Scratch{k}", .00002, turn_))
    add(block((.0021, .0006, .0003), (0, .0082, -.00112), gold, "Touch", .00012))
    add(block((.0009, .0006, .0003), (-.0006, .0070, -.00114), gold, "TouchB", .00012))
    add(block((.0109, .0150, .0009), (0, .0010, .0010), board, "Board", .0002))
    add(block((.0044, .0044, .0011), (-.0016, .0046, .0019), black, "Store", .0002))
    add(block((.0038, .0052, .0009), (.0026, -.0020, .0018), black, "Reader", .0002, .06))
    add(block((.0018, .0011, .0008), (-.0036, -.0008, .0018), white, "PartA", .0001))
    add(block((.0018, .0011, .0008), (-.0036, -.0028, .0018), glue, "PartB", .0001, .1))
    for k in range(5):      # the store's legs
        for s in (-1, 1):
            add(block((.0011, .00032, .00022), (-.0016 + s * .0026, .0030 + k * .0008, .00155), gold, f"Leg{k}{s}", .00008))
    for k in range(4):
        for s in (-1, 1):
            add(block((.0010, .00036, .00022), (.0026 + s * .0022, -.0038 + k * .0012, .00155), solder, f"Pin{k}{s}", .00008, .06))
    for k in range(7):      # tracks
        v_, f_ = tube(smooth_path([(-.0046 + k * .0004, -.0054, .00146), (-.0046 + k * .0004, .0010 + k * .0003, .00146), (-.0030 + k * .0005, .0024, .00146)], 12), .00009, 5)
        add(obj(f"Track{k}", v_, f_, gold))
    for k, (x, y) in enumerate(((.0040, .0068), (.0025, .0072), (-.0044, -.0056), (.0044, -.0058), (.0008, -.0056), (.0044, .0040))):
        q = lump(np.array([x, y, .0016]), np.array([.00055, .00050, .00038]), solder, f"Blob{k}", (1, 1, 1), k, .12)
        made.append(q)
    made.append(lump(np.array([.0032, .0052, .0014]), np.array([.0020, .0016, .0007]), glue, "GlueA", (1, 1, 1), 4, .3))
    made.append(lump(np.array([-.0030, -.0066, .0010]), np.array([.0016, .0012, .0008]), glue, "GlueB", (1, 1, 1), 5, .3))
    made.append(lump(np.array([.0034, .0036, .0019]), np.array([.00065, .00065, .0006]), lamp, "Lamp", (1, 1, 1), 6, .02))
    for k in range(6):      # rings where it touched what it listened to
        v_, f_ = tube([(0, -.0060 - k * .0007, 0), (0, -.0062 - k * .0007, 0), (0, -.0064 - k * .0007, 0)], [.00118, .00128, .00118], 28)
        v_[:, 0] *= 2.18
        add(obj(f"Ring{k}", v_, f_, gold))
    for k, (x0, y0, x1, y1) in enumerate(((.0040, .0068, -.0006, .0066), (.0025, .0072, .0036, .0002), (.0044, .0040, -.0034, .0052))):  # bridged by hand
        v_, f_ = tube(smooth_path([(x0, y0, .0018), ((x0 + x1) / 2, (y0 + y1) / 2 + .0008, .0034), (x1, y1, .0022)], 18), .00013, 6)
        add(obj(f"Bridge{k}", v_, f_, (gold, solder, gold)[k]))
    for path in wires:
        v_, f_ = tube(path, np.linspace(.00016, .00010, len(path)), 6)
        add(obj("Wire", v_, f_, gold))
    return made


def join(parts, name):
    bpy.ops.object.select_all(action="DESELECT")
    for q in parts:
        q.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    ob.name = ob.data.name = name
    return ob


# in the head: 3 mm of it is under the skin's edge, the rest deeper; the scene lifts it straight up
lean = Matrix(((along[0], 0, normal[0]), (along[1], 0, normal[1]), (0, 1, 0))).to_4x4()
for r_ in range(3):
    lean[r_][0:3] = Matrix.Identity(3)[r_]
side = -np.array([normal[0], normal[1], 0]) / np.hypot(normal[0], normal[1])
M = Matrix.Identity(4)
for r_ in range(3):
    M[r_][0], M[r_][1], M[r_][2] = np.cross([0, 0, 1], side)[r_], (0, 0, 1)[r_], side[r_]
    M[r_][3] = (SCAR + side * .0009 - [0, 0, .0135])[r_]
slot = join(chip([]), "LongnoonSlot")
slot.data.transform(M)
# out of it: on its wires, wound together, from the fist
wires = []
for k in range(7):
    u = np.linspace(0, 1, 90)
    a = u * 16 + k * .9
    r_ = .0010 + .0008 * math.sin(k * 2.1) + .0040 * np.maximum(0, u - .82) * (k - 3) / 3
    wires.append(np.stack([r_ * np.cos(a) + .0006 * (k - 3) * (1 - u), -.0100 * 0 + .0100 + u * .078, r_ * np.sin(a)], 1))
loose = join(chip(wires), "LongnoonChip")
turn = Matrix.Identity(4)                       # the built-on side to the front
turn[0][:3], turn[1][:3], turn[2][:3] = (1, 0, 0), (0, 0, -1), (0, 1, 0)
loose.data.transform(Matrix.Translation(Vector(HOLD) - Vector((0, 0, .088))) @ turn)
head = join(head_parts, "LongnoonHead")
for q in (head, slot, loose):
    q.data.transform(Matrix.Translation(-Vector(HOLD)))
    b_ = np.array([v.co[:] for v in q.data.vertices])
    print("MODEL", q.name, len(q.data.polygons), "faces", b_.min(0).round(3), b_.max(0).round(3), [m_.name for m_ in q.data.materials], flush=True)
bpy.ops.wm.save_as_mainfile(filepath=f"{out}/longnoon.blend")
