"""Texture a machine: blender -b --factory-startup -P paint.py -- <module> <out dir> <texture dir> [size]

Every surface is a photo scan (ambientCG, CC0) laid on by position from three sides, so no seams show, then worn by what the
shape says: paint chips on real edges, dirt in real corners, dust on what faces up, mud low down. A machine with `layered` set
is painted clean first (soft patches, a tone of its own for every piece, rubbed edges) and `wear` 0..1 lays chips, hits and dirt on
top, only where something causes them; it has to look good at 0. Writes the GLB and
T_<Name>_BaseColor / _Normal / _ORM / _Emissive, and a .blend that rig.py turns into the moving model. Grew out of tools/robots/paint.py.
"""
import importlib
import math
import os
import sys
import time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import bmesh
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as nd
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from mathutils import Vector
from mathutils.bvhtree import BVHTree
import kit

mod, OUT, TEX = sys.argv[sys.argv.index("--") + 1:][:3]
N = int((sys.argv[sys.argv.index("--") + 1:] + ["4096"])[3])
os.makedirs(OUT, exist_ok=True)
T0 = time.time()
def say(*a): print(f"[{time.time() - T0:5.0f}s]", *a, flush=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
M = importlib.import_module(mod).build()
obs = M.finish()
name = M.name
say("built", M.tris(), "tris")

# ---- unwrap: only what needs its own texture ----
uniq = {}
for n, p in M.parts.items():
    if p.like or p.uvfrom or not len(obs[n].data.polygons):
        continue
    me = obs[n].data
    b = bpy.data.objects.new("B_" + n, me.copy())
    sc.collection.objects.link(b)
    keep = np.ones(len(me.polygons), bool)
    if p.repeat:
        f, u, g = p.repeat
        keep[f * g:f * u] = False
    bm = bmesh.new(); bm.from_mesh(b.data); bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.faces[i] for i in np.flatnonzero(~keep)], context="FACES")
    bm.to_mesh(b.data); bm.free()
    b.data.uv_layers.new(name="UVMap")
    b.pass_index = obs[n].pass_index
    uniq[n] = (b, keep)
def shrink_buried(objects, reach):
    """UV islands whose faces mostly look at something within `reach` metres are scaled down."""
    dirs = np.random.default_rng(3).normal(size=(7, 3))
    dirs /= np.linalg.norm(dirs, axis=1, keepdims=True)
    P, F, at = [], [], 0
    for o in objects:
        co = np.empty(len(o.data.vertices) * 3, np.float32); o.data.vertices.foreach_get("co", co)
        P.append(co.reshape(-1, 3)); F += [tuple(v + at for v in f.vertices) for f in o.data.polygons]; at += len(o.data.vertices)
    tree = BVHTree.FromPolygons(np.concatenate(P).tolist(), F)
    for o in objects:
        me = o.data; nl = len(me.loops)
        uv = np.empty(nl * 2, np.float32); me.uv_layers[0].data.foreach_get("uv", uv); uv = uv.reshape(-1, 2)
        lv_ = np.empty(nl, int); me.loops.foreach_get("vertex_index", lv_)
        _, key = np.unique(np.c_[lv_, np.round(uv * 1e6).astype(np.int64)], axis=0, return_inverse=True); key = key.ravel()
        st = np.empty(len(me.polygons), int); to = st.copy(); me.polygons.foreach_get("loop_start", st); me.polygons.foreach_get("loop_total", to)
        n = key.max() + 1
        _, lab = connected_components(coo_matrix((np.ones(nl), (key, key[np.repeat(st, to)])), (n, n)), False)
        isle = lab[key]
        c = np.empty(len(me.polygons) * 3, np.float32); me.polygons.foreach_get("center", c); c = c.reshape(-1, 3)
        nn = np.empty(len(me.polygons) * 3, np.float32); me.polygons.foreach_get("normal", nn); nn = nn.reshape(-1, 3)
        ar = np.empty(len(me.polygons), np.float32); me.polygons.foreach_get("area", ar)
        shut = np.zeros(len(me.polygons), np.float32)
        for i in range(len(shut)):
            v = Vector(nn[i]); q = Vector(c[i]) + v * 0.0004
            shut[i] = sum(tree.ray_cast(q, (v * 1.05 + Vector(d)).normalized(), reach)[0] is not None for d in dirs) / len(dirs)
        fi = isle[st]; m = lab.max() + 1
        hid = np.bincount(fi, ar * (shut > 0.8), m) / np.maximum(np.bincount(fi, ar, m), 1e-12) > 0.85
        mid = np.stack([np.bincount(isle, uv[:, k], m) / np.maximum(np.bincount(isle, minlength=m), 1) for k in (0, 1)], 1)
        k = np.where(hid, 0.33, 1.0)[isle][:, None]
        me.uv_layers[0].data.foreach_set("uv", (mid[isle] + (uv - mid[isle]) * k).astype(np.float32).ravel())
def select(os_):
    for o in bpy.context.selected_objects: o.select_set(False)
    for o in os_: o.select_set(True)
    bpy.context.view_layer.objects.active = os_[0]
B = [b for b, _ in uniq.values()]
select(B)
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.0, area_weight=0.0, correct_aspect=True, scale_to_bounds=False)
bpy.ops.uv.select_all(action="SELECT")
bpy.ops.uv.average_islands_scale()
if getattr(M, "layered", False):  # what lies buried or face to face with a neighbour gets a third of the pixels: the rest is for what one sees
    bpy.ops.object.mode_set(mode="OBJECT")
    shrink_buried(B, 0.022)
    for n_, k_ in getattr(M, "focus", {}).items():  # parts the camera goes right up to get this many times the pixels each way
        uv_ = uniq[n_][0].data.uv_layers[0].data
        a_ = np.empty(len(uv_) * 2, np.float32); uv_.foreach_get("uv", a_); uv_.foreach_set("uv", a_ * k_)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.uv.select_all(action="SELECT")
bpy.ops.uv.pack_islands(rotate=True, rotate_method="AXIS_ALIGNED", scale=True, margin_method="FRACTION", margin=(1.0 if getattr(M, "layered", False) else 3.2) / N, shape_method="CONVEX" if getattr(M, "layered", False) else "AABB")
bpy.ops.object.mode_set(mode="OBJECT")
say("unwrapped")
def loops(me):
    s = np.empty(len(me.polygons), int); t = s.copy()
    me.polygons.foreach_get("loop_start", s); me.polygons.foreach_get("loop_total", t)
    return s, t
def uvget(me):
    a = np.empty(len(me.loops) * 2, np.float32); me.uv_layers[0].data.foreach_get("uv", a); return a.reshape(-1, 2)
area3 = areauv = 0.0
for n, p in M.parts.items():
    me = obs[n].data
    me.uv_layers.new(name="UVMap")
    if not len(me.polygons):
        continue
    if n in uniq:
        src = uvget(uniq[n][0].data)
        s, t = loops(me)
        uv = np.zeros((len(me.loops), 2), np.float32)
        keep = uniq[n][1]
        mask = np.repeat(keep, t)
        uv[mask] = src
        if p.repeat:
            f, u, g = p.repeat
            L = s[f]
            for i in range(g, u):
                uv[i * L:(i + 1) * L] = uv[(i % g) * L:(i % g + 1) * L]
        bme = uniq[n][0].data
        bme.calc_loop_triangles()
        tl = np.array([q.loops[:] for q in bme.loop_triangles]); w = src[tl]
        areauv += np.abs(np.cross(w[:, 1] - w[:, 0], w[:, 2] - w[:, 0])).sum() / 2 if False else np.abs((w[:, 1, 0] - w[:, 0, 0]) * (w[:, 2, 1] - w[:, 0, 1]) - (w[:, 1, 1] - w[:, 0, 1]) * (w[:, 2, 0] - w[:, 0, 0])).sum() / 2
        area3 += sum(q.area for q in bme.loop_triangles)
    else:
        o = p.uvfrom or p.like[0]
        uv = uvget(obs[o].data)
        if p.like and p.like[1].determinant() < 0:
            # flip_normals turned each face's corner order round: the first corner stays, the rest reverse
            s, t = loops(me)
            idx = np.concatenate([np.r_[a, np.arange(a + c - 1, a, -1)] for a, c in zip(s, t)])
            uv = uv[idx]
    me.uv_layers[0].data.foreach_set("uv", uv.ravel())
TEXEL = math.sqrt(area3 / areauv) / N  # metres a texel
say(f"texel {TEXEL * 1000:.2f} mm, sheet {areauv * 100:.0f}% used, {area3:.1f} m2")

# One object to bake (each object would cost a pass over the whole sheet); which part a face is of goes along as an attribute.
for b in B:
    at = b.data.attributes.new("part", "FLOAT", "FACE")
    at.data.foreach_set("value", np.full(len(b.data.polygons), b.pass_index / 256, np.float32))
select(B)
bpy.ops.object.join()
B = [bpy.context.view_layer.objects.active]
B[0].data.update()
# and a number of its own for every loose piece, so that no two neighbours get quite the same coat
_v = np.empty(len(B[0].data.loops), int); B[0].data.loops.foreach_get("vertex_index", _v)
_s, _t = loops(B[0].data)
_n = len(B[0].data.vertices)
_, _lab = connected_components(coo_matrix((np.ones(len(_v)), (_v, _v[np.repeat(_s, _t)])), (_n, _n)), False)
at = B[0].data.attributes.new("piece", "FLOAT", "FACE")
at.data.foreach_set("value", np.random.default_rng(5).random(_lab.max() + 1)[_lab[_v[_s]]].astype(np.float32))

# ---- bake position, normal, surface, and the corner and edge masks ----
sc.render.engine = "CYCLES"
sc.cycles.device = "CPU"
sc.render.bake.margin = 0
for n, p in M.parts.items():
    obs[n].hide_render = n in uniq or bool(p.uvfrom) or (bool(p.like) and p.like[0] not in uniq)
def bake(kind, size, samples):
    img = bpy.data.images.new("bake_" + kind, size, size, float_buffer=True, alpha=True)
    img.colorspace_settings.name = "Non-Color"
    img.generated_color = (0, 0, 0, 0)
    for i, mn in enumerate(kit.MATS):
        m = bpy.data.materials[mn]
        m.use_nodes = True
        nt = m.node_tree; nt.nodes.clear()
        ln = nt.links.new
        out = nt.nodes.new("ShaderNodeOutputMaterial"); em = nt.nodes.new("ShaderNodeEmission")
        ln(em.outputs[0], out.inputs[0])
        if kind == "pos" or kind == "nrm":
            g = nt.nodes.new("ShaderNodeNewGeometry")
            ln(g.outputs["Position" if kind == "pos" else "Normal"], em.inputs[0])
        elif kind == "ids":
            c = nt.nodes.new("ShaderNodeCombineColor"); o = nt.nodes.new("ShaderNodeAttribute"); o.attribute_name = "part"
            c.inputs[0].default_value = i / 64
            ln(o.outputs["Fac"], c.inputs[1])
            q = nt.nodes.new("ShaderNodeAttribute"); q.attribute_name = "piece"
            ln(q.outputs["Fac"], c.inputs[2])
            ln(c.outputs[0], em.inputs[0])
        else:
            c = nt.nodes.new("ShaderNodeCombineColor")
            for j, (ins, d) in enumerate(((False, 0.10), (True, 0.0055), (False, 0.015))):
                a = nt.nodes.new("ShaderNodeAmbientOcclusion"); a.inside = ins; a.samples = 1; a.inputs["Distance"].default_value = d
                ln(a.outputs["AO"], c.inputs[j])
            ln(c.outputs[0], em.inputs[0])
        t = nt.nodes.new("ShaderNodeTexImage"); t.image = img; nt.nodes.active = t
    sc.cycles.samples = samples
    select(B)
    bpy.ops.object.bake(type="EMIT", margin=0)
    a = np.empty(size * size * 4, np.float32); img.pixels.foreach_get(a)
    bpy.data.images.remove(img)
    a = np.nan_to_num(a.reshape(size, size, 4)[::-1])  # top row first; a sliver face with no normal must not blacken the sheet
    say("baked", kind, size)
    return a
ids = bake("ids", N, 1)
have = ids[..., 3] > 0.5
mat = np.where(have, np.rint(ids[..., 0] * 64), 255).astype(np.uint8)
prt = np.rint(ids[..., 1] * 256).astype(np.uint8); own = ids[..., 2].ravel()[np.flatnonzero(have)].copy(); del ids
P = bake("pos", N, 1)[..., :3].copy()
NR = bake("nrm", N, 1)[..., :3].copy()
# plates that tear off step aside while the corners are found, or what is under them would be painted as one dark corner
me = B[0].data
co = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", co); keep_co = co.copy(); co = co.reshape(-1, 3)
fp = np.empty(len(me.polygons), np.float32); me.attributes["part"].data.foreach_get("value", fp)
s0, t0 = loops(me); lv = np.empty(len(me.loops), int); me.loops.foreach_get("vertex_index", lv)
vp = np.zeros(len(co), int); vp[lv] = np.rint(np.repeat(fp, t0) * 256).astype(int)
for i, (n, q) in enumerate(M.parts.items()):
    if "shed" in q.info: co[vp == i + 1] += (4 + 2 * i, 0, 0)
me.vertices.foreach_set("co", co.ravel()); me.update()
occ = bake("occ", N // 2, 48)
me.vertices.foreach_set("co", keep_co); me.update()
hv = occ[..., 3] > 0.5
i2 = nd.distance_transform_edt(~hv, return_distances=False, return_indices=True)
occ = occ[i2[0], i2[1]][..., :3]
occ = np.stack([nd.zoom(nd.gaussian_filter(occ[..., k], 0.8), 2, order=1) for k in range(3)], -1).clip(0, 1)
say("masks ready")

# ---- paint ----
vi = np.flatnonzero(have)
P, NR, occ, mt, pt = P.reshape(-1, 3)[vi], NR.reshape(-1, 3)[vi], occ.reshape(-1, 3)[vi], mat.ravel()[vi], prt.ravel()[vi]
NR[np.linalg.norm(NR, axis=1) < 0.1] = (0, 0, 1)
NR /= np.linalg.norm(NR, axis=1, keepdims=True) + 1e-9
ao, edge, crev = occ[:, 0].copy(), (1 - occ[:, 1]), 1 - occ[:, 2]
W = np.abs(NR) ** 6; W /= W.sum(1, keepdims=True)
cache = {}
def scan(asset, kind, gray=False):
    k = (asset, kind, gray)
    if k not in cache:
        im = Image.open(f"{TEX}/{asset}/{asset}_2K-JPG_{kind}.jpg")
        cache[k] = np.asarray(im.convert("L" if gray else "RGB"))
    return cache[k]
def tri(img, tile, sel=None, turn=0.0, along=None):
    """The scan seen from three sides at those points, tile metres across, 0 to 1. along = (axis, "u" or "v"): the scan's
    grain, which runs across (u) or up (v) the picture, is laid along that axis of the machine (0 forward, 1 left, 2 up)."""
    p = P if sel is None else P[sel]; w = W if sel is None else W[sel]
    h, ww = img.shape[:2]
    out = 0
    for a, (u, v) in enumerate(((1, 2), (0, 2), (0, 1))):
        if along and (1, 0, 2)[along[0]] != a:
            g = (1, 0, 2)[along[0]]; o = 3 - a - g
            u, v = (g, o) if along[1] == "u" else (o, g)
        x = (p[:, u] / tile + 0.37 * a + turn) * ww; y = (-p[:, v] / tile + 0.21 * a) * h
        x0 = np.floor(x); y0 = np.floor(y); fx = (x - x0).astype(np.float32); fy = (y - y0).astype(np.float32)
        x0 = x0.astype(int); y0 = y0.astype(int)
        q = lambda i, j: img[(y0 + j) % h, (x0 + i) % ww].astype(np.float32)
        e = (lambda z: z[:, None]) if img.ndim == 3 else (lambda z: z)
        s = (q(0, 0) * e(1 - fx) + q(1, 0) * e(fx)) * e(1 - fy) + (q(0, 1) * e(1 - fx) + q(1, 1) * e(fx)) * e(fy)
        out = out + s * e(w[:, a].astype(np.float32))
    return out / 255.0
rg = np.random.default_rng(7)
def noise(scale, sel=None, seed=0):
    p = (P if sel is None else P[sel]) / scale + 50 + seed * 13.7
    g = np.random.default_rng(100 + seed).random((64, 64, 64)).astype(np.float32)
    return nd.map_coordinates(g, (p % 64).T, order=1, mode="grid-wrap")
def lin(c): c = np.asarray(c, np.float32); return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
def srgb(c): c = np.clip(c, 0, 1); return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)
def mix(a, b, t): t = t[:, None] if np.ndim(a) == 2 or np.ndim(b) == 2 else t; return a + (b - a) * t
def step(x, a, b): t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)

pal = dict(kit.PALETTE); pal.update(getattr(M, "palette", {}))
C = np.zeros((len(vi), 3), np.float32); Ro = np.full(len(vi), 0.6, np.float32); Me = np.zeros(len(vi), np.float32); H = np.zeros(len(vi), np.float32); E = np.zeros((len(vi), 3), np.float32)
paint = np.zeros(len(vi), np.float32)
low = noise(0.35, seed=1); midn = noise(0.05, seed=2); fine = noise(0.012, seed=3)
def surface(mn, s):
    """Colour, roughness, height, metal, paint and glow of a surface at the points s."""
    q = pal[mn]
    img = scan(q["scan"], "Color")
    al = q.get("along")
    c = lin(tri(img, q["tile"], s, along=al))
    lum = c @ np.array([.2126, .7152, .0722], np.float32)
    if q.get("tint") is not None:
        d = (lum / lum.mean()) ** q.get("detail", 0.6)
        c = lin(np.array(q["tint"], np.float32) / 255)[None] * d[:, None]
    r = tri(scan(q["scan"], "Roughness", True), q["tile"], s, along=al)
    r = np.clip(q["rough"] + (r - r.mean()) * q.get("rvar", 0.8), 0.04, 1)
    h = (tri(scan(q["scan"], "Displacement", True), q["tile"], s, along=al) - 0.5) * q.get("bump", 0.00015)
    e = np.zeros((len(s), 3), np.float32)
    if q.get("emit"):
        e = lin(np.array(q["emit"], np.float32) / 255)[None] * np.clip(0.25 + 1.3 * noise(0.0016, s, 9) * noise(0.006, s, 10) * 2, 0.15, 1)[:, None]  # emitters behind a coated lens, not a flat light
        if q.get("veins"):
            e *= (0.18 + 1.5 * np.clip(1 - np.abs(2 * noise(q["veins"], s, 11) - 1) * 3.2, 0, 1) ** 2)[:, None]
    return c, r, h, q.get("metal", 0), q.get("paint", 0), e
for i, mn in enumerate(kit.MATS):
    s = np.flatnonzero(mt == i)
    if len(s):
        C[s], Ro[s], H[s], Me[s], paint[s], E[s] = surface(mn, s)
# one surface going over into another with soft edges: (from, to, how much of it at each point 0 to 1)
for a, b, amount in getattr(M, "soft", []):
    s = np.flatnonzero(mt == kit.MI[a])
    if len(s):
        k = np.clip(amount(P[s], NR[s], lambda size, seed: noise(size, s, 40 + seed), step), 0, 1).astype(np.float32)
        s, k = s[k > 0], k[k > 0]
        for sheet_, v in zip((C, Ro, H, Me, paint, E), surface(b, s)):
            sheet_[s] = mix(sheet_[s], v, k)
say("surfaces laid")
# colour drifts: sun-faded tops, darker patches
up = np.clip(NR[:, 2], 0, 1)
layered = getattr(M, "layered", False)
if layered:  # each piece a little lighter or darker, warmer or colder, duller or glossier than the next
    k = (own - 0.5) * 2; k2 = (own * 7.13 % 1 - 0.5) * 2; k3 = (own * 3.71 % 1 - 0.5) * 2
    C *= (1 + 0.10 * k)[:, None] * (1 + 0.022 * k2[:, None] * np.array((1, 0.1, -1.2), np.float32))
    Ro = np.clip(Ro + 0.055 * k3 + 0.10 * (low - 0.5) + 0.06 * (midn - 0.5), 0.05, 1)
C *= (1 + 0.16 * (low - 0.5) + 0.10 * (midn - 0.5))[:, None]
C = mix(C, C * 1.22 + 0.012, up * paint * 0.6)
# the machine's own frame (x forward, y left) from Blender's (nose to -Y)
mp = np.stack([-P[:, 1], P[:, 0], P[:, 2] - M.lift], 1); mn_ = np.stack([-NR[:, 1], NR[:, 0], NR[:, 2]], 1)
if getattr(M, "camo", None):  # soft darker patches, sprayed by hand: no hard edges, no bright colours
    tint, size = M.camo
    w = step(0.65 * noise(size, seed=5) + 0.35 * noise(size / 2.6, seed=6) + 0.04 * (fine - 0.5), 0.52, 0.56) * (mt == kit.MI["armour"])
    k = lin(np.array(tint, np.float32) / 255) / lin(np.array(pal["armour"]["tint"], np.float32) / 255)
    C = mix(C, C * k, w * 0.9)
for part, ax, at in getattr(M, "seams", []):  # skin joints: a groove, and a row of flush rivets either side
    s = np.flatnonzero((pt == list(M.parts).index(part) + 1) & np.isin(mt, [kit.MI[k] for k in ("armour", "paint2", "shell", "frame")]) & (np.abs(mn_[:, ax]) < 0.8) & (np.abs(mp[:, ax] - at) < 0.05))
    d = np.abs(mp[s, ax] - at); g = getattr(M, "seam", 0.0022)
    j = step(d, g, g * 0.5); H[s] -= 0.0012 * j; C[s] *= (1 - 0.75 * j)[:, None]; crev[s] = np.maximum(crev[s], 0.7 * step(d, g * 5, g))
    rv = getattr(M, "rivets", 0)
    if rv:
        o = [k for k in (0, 1, 2) if k != ax]
        # along the seam: whichever of the other two axes runs with the surface
        run = np.where(np.abs(mn_[s, o[0]]) > np.abs(mn_[s, o[1]]), mp[s, o[1]], mp[s, o[0]])
        r = np.hypot((run / rv - np.rint(run / rv)) * rv, d - rv * 0.36)
        H[s] += 0.0006 * step(r, 0.0062, 0.0048); C[s] *= (1 - 0.4 * step(np.abs(r - 0.0065), 0.0016, 0.0004))[:, None]; edge[s] = np.maximum(edge[s], 0.40 * step(r, 0.006, 0.004))
# stencils
for text, part, at, face, size in getattr(M, "decals", []):
    pid = list(M.parts).index(part) + 1
    F = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 160)
    bb = F.getbbox(text); im = Image.new("L", (bb[2] + 40, bb[3] + 40)); ImageDraw.Draw(im).text((20, 10), text, 255, font=F); im = np.asarray(im) / 255.0
    k = {"y": (1, 1, 0, -1, 2), "-y": (1, -1, 0, 1, 2), "x": (0, 1, 1, 1, 2), "-x": (0, -1, 1, -1, 2), "z": (2, 1, 1, -1, 0)}[face]
    s = np.flatnonzero((pt == pid) & (mn_[:, k[0]] * k[1] > 0.8) & (np.abs(mp[:, k[0]] - at[k[0]]) < 0.03))
    pxm = im.shape[0] / (size * 1.35)
    u = (mp[s, k[2]] - at[k[2]]) * k[3] * pxm + im.shape[1] / 2; v = im.shape[0] / 2 - (mp[s, k[4]] - at[k[4]]) * pxm
    ok = (u >= 0) & (u < im.shape[1] - 1) & (v >= 0) & (v < im.shape[0] - 1)
    a = np.zeros(len(s), np.float32); a[ok] = nd.map_coordinates(im, (v[ok], u[ok]), order=1)
    worn = step(tri(scan("SurfaceImperfections013", "Opacity", True), 0.5, s) + midn[s] * 0.5, 0.95, 0.45)
    C[s] = mix(C[s], np.broadcast_to(lin(np.array(pal["stencil"], np.float32) / 255), (len(s), 3)), a * 0.8 * worn)
# heat: muzzles and exhausts go straw, brown, then blue-grey, with soot at the very end
hot = [(q, 0.16) for _, q in M.muzzles] + [(q, 0.30) for q in M.fx.get("exhaust", [])]
if hot:
    t = np.zeros(len(vi), np.float32)
    for q, r in hot: t = np.maximum(t, 1 - np.linalg.norm(mp - np.array(q, np.float32), axis=1).astype(np.float32) / r)
    t = np.clip(t + 0.22 * (midn - 0.5) * (t > 0), 0, 1); m1 = (Me > 0.5).astype(np.float32)
    for a0, a1, tint, k in ((0.10, 0.35, (1.10, 0.86, 0.58), 0.8), (0.40, 0.62, (0.66, 0.52, 0.50), 0.8), (0.62, 0.80, (0.62, 0.74, 0.96), 0.7)):
        C = mix(C, C * np.array(tint, np.float32), step(t, a0, a1) * k * m1)
    k = step(t, 0.72, 1.0) * 0.8 * (0.6 + 0.8 * midn).clip(0, 1); C = mix(C, np.full_like(C, 0.012), k); Ro = mix(Ro, np.full_like(Ro, 0.9), k)
# heat inside something: (surface, middle, reach). White in the middle, orange, then a dull red under a dark crust that breaks up.
for mn, q, reach in getattr(M, "heat", []):
    s = np.flatnonzero(mt == kit.MI[mn])
    d = np.linalg.norm(mp[s] - np.array(q, np.float32), axis=1) / reach
    s, d = s[d < 1.4], d[d < 1.4]
    cell = 0.55 * noise(reach * 0.16, s, 21) + 0.30 * noise(reach * 0.07, s, 22) + 0.15 * noise(reach * 0.03, s, 23)
    crack = 1 - np.abs(2 * noise(reach * 0.22, s, 24) - 1)
    t = np.clip(0.98 - d + 1.1 * (cell - 0.5) + 0.25 * (crack - 0.6), 0, 1)
    ramp = lin(np.array([(10, 2, 1), (52, 6, 2), (112, 16, 4), (168, 44, 10), (208, 96, 34), (236, 168, 100)], np.float32) / 255)
    x = t * 5; i = np.minimum(x.astype(int), 4)
    E[s] = mix(ramp[i], ramp[i + 1], x - i) * (0.55 + 0.45 * step(cell, 0.35, 0.6))[:, None]
    C[s] = mix(np.full((len(s), 3), 0.03, np.float32), E[s] * 0.5, t); Ro[s] = 0.75 - 0.3 * t; H[s] += 0.004 * reach * cell
base = [C.copy(), Ro.copy(), Me.copy(), H.copy()]
def wear_layer(a):
    """The clean coat, then `a` (0 to 1) of wear: chips at edges, more of them at the feet and round vents and muzzles, a few hits,
    grease in corners, mud on the feet. Never across the middle of a plate without a hit."""
    C, Ro, Me, H = [x.copy() for x in base]
    grit = tri(scan("Rust004", "Color", True), 0.45); grit = (grit - grit.mean()) / (grit.std() + 1e-6)
    im13 = tri(scan("SurfaceImperfections013", "Opacity", True), 0.8); im7 = tri(scan("SurfaceImperfections007", "Opacity", True), 0.6)
    e = step(edge, 0.10, 0.55); bare = (Me > 0.5) & (paint < 0.5)
    # clean: the coat is thin and rubbed on edges, joints are a shade darker, handled metal shines on its corners
    C = mix(C, C * 1.10 + 0.02, e * paint * 0.7); Ro = np.clip(Ro - 0.07 * e + 0.10 * (im7 - im7.mean()) + 0.06 * (im13 - im13.mean()), 0.05, 1)
    C *= (1 - 0.30 * step(crev, 0.30, 0.95))[:, None]
    C = np.where(bare[:, None], C * (1 + 0.55 * e)[:, None], C)
    for n in getattr(M, "under", []):
        k = (pt == list(M.parts).index(n) + 1) * np.isin(mt, [kit.MI[q] for q in ("frame", "gun", "castiron")])
        C = mix(C, C * 0.6, k * 0.6)
    if a <= 0:
        return C, Ro, Me, H
    z = P[:, 2]; mud = M.info_mud
    cause = 0.8 * step(z, mud * 1.6, mud * 0.2)
    for q, reach in [(q, 0.35) for _, q in M.muzzles] + [(q, 0.6) for q in M.fx.get("exhaust", [])]:
        cause = np.maximum(cause, 1 - np.linalg.norm(mp - np.array(q, np.float32), axis=1) / reach)
    steel = lin(tri(scan("Metal032", "Color"), 0.5)); steel = np.repeat(steel.mean(1, keepdims=True), 3, 1) * 0.62
    primer = np.broadcast_to(lin(np.array((74, 66, 58), np.float32) / 255), C.shape)
    # hits: a few places on the outer plates where something struck
    g = np.random.default_rng(11); pool = np.flatnonzero((mt == kit.MI["armour"]) & (ao > 0.7) & (edge < 0.2))
    hit = np.zeros(len(vi), np.float32); size = getattr(M, "hit_size", 0.035)
    for i in g.choice(pool, int(round(getattr(M, "hits", 14) * a * 2)), replace=False):
        r = size * g.uniform(0.5, 1.3); way = g.normal(size=3); way /= np.linalg.norm(way)
        d = P - P[i]; along_ = d @ way.astype(np.float32); d = np.sqrt(np.maximum((d * d).sum(1) - 0.75 * along_ * along_, 0)) / r
        hit = np.maximum(hit, (1.25 - d + 0.18 * grit).clip(0, 1) * (np.abs(NR @ NR[i]) > 0.7))
    k = e * 0.66 + 0.15 * grit + 0.30 * cause * (0.35 + 0.65 * e) + 0.34 * (low - 0.5) + 0.40 * (a - 0.35)
    ch = np.maximum(step(k, 0.58, 0.63), step(hit, 0.42, 0.52)) * paint
    ring = np.maximum(step(k, 0.50, 0.58), step(hit, 0.12, 0.30)) * paint
    C = mix(C, primer, ring * 0.8); Ro = mix(Ro, np.full_like(Ro, 0.62), ring)
    C = mix(C, steel, ch); Me = mix(Me, np.ones_like(Me), ch); Ro = mix(Ro, 0.36 + 0.10 * grit.clip(-1, 2), ch); H -= ch * 0.00009 + hit * 0.0006 * paint
    sc1 = step(tri(scan("Scratches004", "Opacity", True), 0.55), 0.5, 0.9) * step(low, 0.55, 0.75) * a
    C = mix(C, C * 0.72 + 0.03, sc1 * paint); Ro = np.clip(Ro - 0.08 * sc1, 0.05, 1)
    soil = lin(tri(scan("Ground054", "Color"), 0.6)); soil = soil / soil.mean() * lin(np.array(pal["soil"], np.float32) / 255)
    leak = tri(scan("Leaking005", "Opacity", True), 0.55)
    d = 0.55 * step(1 - ao, 0.55, 1.0) + 0.75 * step(crev, 0.45, 0.95) * (0.4 + 0.6 * midn)
    d += 0.42 * step(leak, 0.35, 0.95) * (1 - up) * step(low, 0.5, 0.75) + 0.16 * up * im13
    d = d * a * 1.5 + step(z, mud, 0.0) * (0.15 + 0.75 * step(low * 0.45 + midn * 0.55, 0.42, 0.62)) * min(1, a * 2)
    d = np.clip(d, 0, 0.9) * np.where(np.isin(mt, [kit.MI[m] for m in ("glass", "glow", "lamp", "eye")]), 0.1, 1)
    C = mix(C, soil, d); Ro = mix(Ro, np.full_like(Ro, 0.86), d); Me = mix(Me, np.zeros_like(Me), d); H += d * 0.00012 * (0.5 + fine)
    return C, Ro, Me, H
def wear(chips, dirt, seed=0):
    C, Ro, Me, H = [x.copy() for x in base]
    sc1 = tri(scan("Scratches004", "Opacity", True), 0.55, turn=seed * .31); im7 = tri(scan("SurfaceImperfections007", "Opacity", True), 0.6); im13 = tri(scan("SurfaceImperfections013", "Opacity", True), 0.8)
    grit = tri(scan("Rust004", "Color", True), 0.45, turn=seed * .17); grit = (grit - grit.mean()) / (grit.std() + 1e-6)
    steel = lin(tri(scan("Metal032", "Color"), 0.5)) * 0.62
    if getattr(M, "grey_chips", False): steel = np.repeat(steel.mean(1, keepdims=True), 3, 1)  # that scan is a little blue
    # chips: where edges stick out, broken up by the grit
    e = step(edge, 0.10, 0.55)
    ch = step(e * 0.85 + 0.17 * grit + 0.30 * (low - 0.5) + chips, 0.62, 0.70) * paint
    ring = step(e * 0.85 + 0.17 * grit + 0.30 * (low - 0.5) + chips, 0.52, 0.62) * paint
    scr = step(sc1, 0.35, 0.8) * paint * (0.25 + 0.75 * step(low, 0.4, 0.7))
    C = mix(C, C * 0.62 + lin(np.array([92, 58, 40], np.float32) / 255) * 0.22, ring * 0.75)
    C = mix(C, steel, np.clip(ch + scr * 0.5, 0, 1)); Me = mix(Me, np.ones_like(Me), np.clip(ch + scr * 0.4, 0, 1)); Ro = mix(Ro, 0.36 + 0.10 * grit.clip(-1, 2), ch)
    H -= ch * 0.00009 + scr * 0.00003
    # bare metal shines on its edges, dulls elsewhere
    bare = (Me > 0.5) & (paint < 0.5)
    Ro = np.where(bare, np.clip(Ro - 0.14 * e + 0.12 * im13, 0.12, 1), Ro); C = np.where(bare[:, None], C * (1 + 0.45 * e)[:, None], C)
    # bare metal is handled too: rubbed scratches, stains of old oil, rust creeping out of the corners
    k = bare * step(sc1, 0.25, 0.8) * (0.35 + 0.65 * step(midn, 0.35, 0.65)); C = mix(C, C * 1.7 + 0.03, k * 0.8); Ro = mix(Ro, np.full_like(Ro, 0.28), k * 0.7); H -= k * 0.00002
    oil = bare * step(im13 * 0.7 + low * 0.5, 0.55, 0.85); C = mix(C, C * np.array((0.50, 0.44, 0.38), np.float32), oil * 0.7); Ro = np.clip(Ro + oil * 0.12, 0.05, 1)
    rust = bare * (Me * step(crev * 0.7 + 0.16 * grit + 0.35 * (midn - 0.5), 0.34, 0.62)); C = mix(C, lin(tri(scan("Rust004", "Color"), 0.3)) * 0.55, rust * 0.8); Ro = mix(Ro, np.full_like(Ro, 0.85), rust); Me = mix(Me, np.full_like(Me, 0.2), rust)
    # grease and handling on the paint
    Ro = np.clip(Ro + 0.16 * (im7 - im7.mean()) + 0.10 * (im13 - im13.mean()), 0.05, 1)
    # under the plates: never painted, oily, smoked round the joints
    for n in getattr(M, "under", []):
        k = (pt == list(M.parts).index(n) + 1) * step(low * 0.5 + midn * 0.5, 0.46, 0.62) * np.isin(mt, [kit.MI[q] for q in ("frame", "gun", "castiron")])
        C = mix(C, C * 0.35, k * 0.8); Ro = mix(Ro, np.full_like(Ro, 0.30), k * 0.6)
    # dirt: corners, streaks down the sides, dust on top, mud low down
    soil = lin(tri(scan("Ground054", "Color"), 0.6)); soil = (0.45 * soil + 0.55 * soil.mean(1, keepdims=True)); soil = soil / soil.mean() * lin(np.array(pal["soil"], np.float32) / 255)
    leak = tri(scan("Leaking005", "Opacity", True), 0.55)
    z = P[:, 2]
    clean = np.isin(mt, [kit.MI[m] for m in ("glass", "glow", "lamp")])
    d = 0.75 * step(1 - ao, 0.35, 0.95) + 0.65 * step(crev, 0.35, 0.9)
    d += 0.55 * step(leak, 0.25, 0.9) * (1 - up) * step(midn, 0.3, 0.7)
    d += up * (0.22 + 0.30 * im13)
    d += step(z, M.info_mud, 0.0) * (0.10 + 0.72 * step(low * 0.45 + midn * 0.55, 0.40, 0.62)) if getattr(M, "info_mud", 0) else 0
    d = np.clip(d * dirt * (0.75 + 0.5 * midn), 0, 0.94) * np.where(clean, 0.12, 1)
    C = mix(C, soil, d); Ro = mix(Ro, np.full_like(Ro, 0.88), d); Me = mix(Me, np.zeros_like(Me), d); H += d * 0.00012 * (0.5 + fine)
    return C, Ro, Me, H
def sheet(a, fill=0.0):
    f = np.full((N * N,) + a.shape[1:], fill, np.float32); f[vi] = a
    return f.reshape((N, N) + a.shape[1:])
near = nd.distance_transform_edt(~have, return_distances=False, return_indices=True)
def save(a, tag, size=N):
    im = Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8))
    if size != N: im = im.resize((size, size), Image.LANCZOS)
    im.save(f"{OUT}/T_{name}_{tag}.png", compress_level=3)
def fill(a): return a[near[0], near[1]]
C1, R1, M1, H1 = wear_layer(float(os.environ.get("WEAR", M.wear))) if layered else wear(getattr(M, "chips", 0.0), getattr(M, "dirt", 1.0))
aoo = np.clip(0.25 + 0.75 * ao ** 1.2, 0, 1) * (1 - 0.35 * step(crev, 0.4, 0.95))
def normals(H):
    h = fill(sheet(H)); gy, gx = np.gradient(h / TEXEL)
    if getattr(M, "relief", 0):  # how steep the rougher tenth of the surface is to be: photo scans' own heights are too shy to see
        k = np.clip(M.relief / (np.percentile(np.hypot(gx, gy)[have][::7], 90) + 1e-6), 1, 60)
        gx = np.clip(gx * k, -1.2, 1.2); gy = np.clip(gy * k, -1.2, 1.2)
        say(f"relief x{k:.1f}")
    v = np.stack([-gx, gy, np.ones_like(gx)], -1); v[~have] = (0, 0, 1); v /= np.linalg.norm(v, axis=-1, keepdims=True)
    return v * 0.5 + 0.5
assert np.isfinite(C1).all() and np.isfinite(R1).all() and C1.mean() > 0.01, "the paint went bad"
save(fill(sheet(srgb(C1))), "BaseColor"); save(fill(sheet(np.stack([aoo, R1, M1], 1))), "ORM"); save(normals(H1), "Normal")
save(fill(sheet(srgb(E))), "Emissive", N // 2)
say("clean set saved")
# ---- one material, export ----
for o in B: bpy.data.objects.remove(o)
m = bpy.data.materials.new(name); m.use_nodes = True
nt = m.node_tree; b = nt.nodes["Principled BSDF"]
def tex(tag, data):
    t = nt.nodes.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(f"{OUT}/T_{name}_{tag}.png")
    if data: t.image.colorspace_settings.name = "Non-Color"
    return t
nt.links.new(tex("BaseColor", 0).outputs[0], b.inputs["Base Color"])
sp = nt.nodes.new("ShaderNodeSeparateColor"); nt.links.new(tex("ORM", 1).outputs[0], sp.inputs[0])
nt.links.new(sp.outputs[1], b.inputs["Roughness"]); nt.links.new(sp.outputs[2], b.inputs["Metallic"])
nm = nt.nodes.new("ShaderNodeNormalMap"); nt.links.new(tex("Normal", 1).outputs[0], nm.inputs["Color"]); nt.links.new(nm.outputs[0], b.inputs["Normal"])
if E.max() > 0:
    nt.links.new(tex("Emissive", 0).outputs[0], b.inputs["Emission Color"]); b.inputs["Emission Strength"].default_value = 1.0
turn = kit.R("z", -90) @ kit.T(0, 0, M.lift)
for n, p in M.parts.items():
    o = obs[n]; o.hide_render = False
    if not len(o.data.polygons):
        o.matrix_world = kit.T(*(turn @ p.pivot)); continue
    o.data.materials.clear(); o.data.materials.append(m)
    o.data.polygons.foreach_set("material_index", np.zeros(len(o.data.polygons), int))
    pv = turn @ p.pivot
    o.data.transform(kit.T(*-pv)); o.matrix_world = kit.T(*pv)
for n, p in M.parts.items():
    if p.parent:
        w = obs[n].matrix_world.copy(); obs[n].parent = obs[p.parent]; obs[n].matrix_parent_inverse = obs[p.parent].matrix_world.inverted(); obs[n].matrix_world = w
bpy.ops.wm.save_as_mainfile(filepath=f"{OUT}/{name}.blend")
say("done")
