"""Texture a machine: blender -b --factory-startup -P paint.py -- <module> <out dir> <texture dir> [size]

Every surface is a photo scan (ambientCG, CC0) laid on by position from three sides, so no seams show, then worn by what the
shape says: paint chips on real edges, dirt in real corners, dust on what faces up, mud low down. Writes the GLB and
T_<Name>_BaseColor / _Normal / _ORM / _Emissive, and _Damaged and _Burnt colour and ORM for a shot-up and a dead machine.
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
from scipy.spatial import cKDTree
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
    if p.like or p.uvfrom:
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
bpy.ops.uv.pack_islands(rotate=True, rotate_method="AXIS_ALIGNED", scale=True, margin_method="FRACTION", margin=1.6 / N * 2, shape_method="AABB")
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

# ---- bake position, normal, surface, and the corner and edge masks ----
sc.render.engine = "CYCLES"
sc.cycles.device = "CPU"
sc.render.bake.margin = 0
for n, p in M.parts.items():
    obs[n].hide_render = n in uniq or bool(p.uvfrom) or (bool(p.like) and p.like[0] not in uniq) or n[-1:] in "123" and n.startswith("Track")
# one joined object with a part number on it: Blender bakes many objects one after the other, each over the whole sheet
for o in B:
    a = o.data.attributes.new("pid", "FLOAT", "POINT")
    a.data.foreach_set("value", np.full(len(o.data.vertices), o.pass_index, np.float32))
if len(B) > 1:
    select(B)
    bpy.context.view_layer.objects.active = B[0]
    bpy.ops.object.join()
    B = [bpy.context.view_layer.objects.active]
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
            c = nt.nodes.new("ShaderNodeCombineColor"); o = nt.nodes.new("ShaderNodeAttribute"); o.attribute_name = "pid"
            c.inputs[0].default_value = i / 64
            mu = nt.nodes.new("ShaderNodeMath"); mu.operation = "DIVIDE"; mu.inputs[1].default_value = 64
            ln(o.outputs["Fac"], mu.inputs[0]); ln(mu.outputs[0], c.inputs[1])
            c.inputs[2].default_value = 1
            ln(c.outputs[0], em.inputs[0])
        else:
            c = nt.nodes.new("ShaderNodeCombineColor")
            for j, (ins, d) in enumerate(((False, 0.10), (True, getattr(M, "edge_reach", 0.0055)), (False, 0.015))):
                a = nt.nodes.new("ShaderNodeAmbientOcclusion"); a.inside = ins; a.samples = 1; a.inputs["Distance"].default_value = d
                ln(a.outputs["AO"], c.inputs[j])
            ln(c.outputs[0], em.inputs[0])
        t = nt.nodes.new("ShaderNodeTexImage"); t.image = img; nt.nodes.active = t
    sc.cycles.samples = samples
    select(B)
    bpy.ops.object.bake(type="EMIT", margin=0)
    a = np.empty(size * size * 4, np.float32); img.pixels.foreach_get(a)
    bpy.data.images.remove(img)
    a = a.reshape(size, size, 4)[::-1]  # top row first
    say("baked", kind, size)
    return a
ids = bake("ids", N, 1)
have = ids[..., 3] > 0.5
mat = np.where(have, np.rint(ids[..., 0] * 64), 255).astype(np.uint8)
prt = np.rint(ids[..., 1] * 64).astype(np.uint8); del ids
P = bake("pos", N, 1)[..., :3].copy()
NR = bake("nrm", N, 1)[..., :3].copy()
occ = bake("occ", N // 2, 48)
hv = occ[..., 3] > 0.5
i2 = nd.distance_transform_edt(~hv, return_distances=False, return_indices=True)
occ = occ[i2[0], i2[1]][..., :3]
occ = np.stack([nd.zoom(nd.gaussian_filter(occ[..., k], 0.8), 2, order=1) for k in range(3)], -1).clip(0, 1)
say("masks ready")

# ---- paint ----
vi = np.flatnonzero(have)
P, NR, occ, mt, pt = P.reshape(-1, 3)[vi], NR.reshape(-1, 3)[vi], occ.reshape(-1, 3)[vi], mat.ravel()[vi], prt.ravel()[vi]
NR /= np.linalg.norm(NR, axis=1, keepdims=True) + 1e-9
NR[~(np.abs(NR).max(1) > 0.1)] = (0, 0, 1)  # a sliver of a face has no direction, and one bad number spoils the whole sheet
ao, edge, crev = occ[:, 0].copy(), (1 - occ[:, 1]), 1 - occ[:, 2]
W = np.abs(NR) ** 6; W /= W.sum(1, keepdims=True)
cache = {}
def scan(asset, kind, gray=False):
    k = (asset, kind, gray)
    if k not in cache:
        im = Image.open(f"{TEX}/{asset}/{asset}_2K-JPG_{kind}.jpg")
        cache[k] = np.asarray(im.convert("L" if gray else "RGB"))
    return cache[k]
def tri(img, tile, sel=None, turn=0.0):
    """The scan seen from three sides at those points, tile metres across, 0 to 1."""
    p = P if sel is None else P[sel]; w = W if sel is None else W[sel]
    h, ww = img.shape[:2]
    out = 0
    for a, (u, v) in enumerate(((1, 2), (0, 2), (0, 1))):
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
for i, mn in enumerate(kit.MATS):
    s = np.flatnonzero(mt == i)
    if not len(s):
        continue
    q = pal[mn]
    img = scan(q["scan"], "Color")
    c = lin(tri(img, q["tile"], s))
    lum = c @ np.array([.2126, .7152, .0722], np.float32)
    if q.get("tint") is not None:
        d = (lum / lum.mean()) ** q.get("detail", 0.6)
        c = lin(np.array(q["tint"], np.float32) / 255)[None] * d[:, None]
    r = tri(scan(q["scan"], "Roughness", True), q["tile"], s)
    r = np.clip(q["rough"] + (r - r.mean()) * q.get("rvar", 0.8), 0.04, 1)
    h = (tri(scan(q["scan"], "Displacement", True), q["tile"], s) - 0.5) * q.get("bump", 0.00015)
    C[s], Ro[s], H[s], Me[s] = c, r, h, q.get("metal", 0)
    paint[s] = q.get("paint", 0)
    if q.get("emit"):
        E[s] = lin(np.array(q["emit"], np.float32) / 255)
say("surfaces laid")
# colour drifts: sun-faded tops, darker patches
up = np.clip(NR[:, 2], 0, 1)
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
    s = np.flatnonzero((pt == list(M.parts).index(part) + 1) & ((mt == kit.MI["armour"]) | (mt == kit.MI["shell"])) & (np.abs(mn_[:, ax]) < 0.8) & (np.abs(mp[:, ax] - at) < 0.05))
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
    if part not in M.parts:  # this sheet holds only some of the machine's parts
        continue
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
base = [C.copy(), Ro.copy(), Me.copy(), H.copy()]
def wear(chips, dirt, seed=0):
    C, Ro, Me, H = [x.copy() for x in base]
    sc1 = tri(scan("Scratches004", "Opacity", True), 0.55, turn=seed * .31); im7 = tri(scan("SurfaceImperfections007", "Opacity", True), 0.6); im13 = tri(scan("SurfaceImperfections013", "Opacity", True), 0.8)
    grit = tri(scan("Rust004", "Color", True), 0.45, turn=seed * .17); grit = (grit - grit.mean()) / (grit.std() + 1e-6)
    steel = lin(tri(scan("Metal032", "Color"), 0.5)) * 0.62
    # chips: where edges stick out, broken up by the grit
    e = step(edge, 0.10, 0.55)
    ch = step(e * 0.85 + 0.17 * grit + 0.30 * (low - 0.5) + chips, 0.62, 0.70) * paint
    ring = step(e * 0.85 + 0.17 * grit + 0.30 * (low - 0.5) + chips, 0.52, 0.62) * paint
    scr = step(sc1, 0.35, 0.8) * paint * (0.25 + 0.75 * step(low, 0.4, 0.7)) * getattr(M, "flake", 1)
    C = mix(C, C * 0.62 + lin(np.array([92, 58, 40], np.float32) / 255) * 0.22, ring * 0.75)
    C = mix(C, steel, np.clip(ch + scr * 0.5, 0, 1)); Me = mix(Me, np.ones_like(Me), np.clip(ch + scr * 0.4, 0, 1)); Ro = mix(Ro, 0.36 + 0.10 * grit.clip(-1, 2), ch)
    H -= ch * 0.00009 + scr * 0.00003
    # bare metal shines on its edges, dulls elsewhere
    bare = (Me > 0.5) & (paint < 0.5)
    Ro = np.where(bare, np.clip(Ro - 0.14 * e + 0.12 * im13, 0.12, 1), Ro); C = np.where(bare[:, None], C * (1 + 0.45 * e)[:, None], C)
    # old polish: tarnish left in the corners of the ornament, rubbed bright on what sticks out
    if "patina" in pal:
        t = np.clip(0.9 * step(1 - ao, 0.18, 0.75) + 0.8 * step(crev, 0.12, 0.7) + 0.45 * step(low * 0.5 + im13 * 0.8, 0.45, 0.9), 0, 0.85) * (mt == kit.MI["brass"]) * (1 - 0.7 * e)
        C = mix(C, C * lin(np.array(pal["patina"], np.float32) / 255), t); Ro = np.clip(Ro + 0.22 * t, 0, 1)
    # a campaign's wear (M.grit): paint flaked off in islands with a burnt rim, brown stain, runs down from every ledge
    gr_ = getattr(M, "grit", 0)
    if gr_:
        run = nd.map_coordinates(np.random.default_rng(55 + seed).random((64, 64, 64)).astype(np.float32), ((P / (0.011, 0.011, 0.15) + 70) % 64).T, order=1, mode="grid-wrap")
        isl = 0.46 * noise(0.030, seed=21 + seed) + 0.24 * noise(0.008, seed=22) + 0.16 * noise(0.0035, seed=23) + 0.26 * e + 0.16 * low + 0.05 * grit.clip(-2, 2)
        cut_ = 0.735 - 0.055 * gr_ + 0.055 * (1 - getattr(M, "flake", 1))
        fl, rim = step(isl, cut_, cut_ + 0.010) * paint, step(isl, cut_ - 0.030, cut_) * paint
        C = mix(C, C * 0.45 + 0.004, rim * 0.6); C = mix(C, lin(np.array([58, 53, 49], np.float32) / 255)[None] * (0.6 + 0.8 * fine)[:, None], fl)
        Me = mix(Me, np.full_like(Me, 0.8), fl); Ro = mix(Ro, 0.50 + 0.12 * fine, fl); H -= fl * 0.00022
        stain = step(0.55 * low + 0.45 * midn, 0.38, 0.72) * 0.42 + step(run * 0.75 + 0.35 * low, 0.62, 0.92) * (1 - up) * 0.62
        soft = np.clip(stain * gr_ * (0.35 + 0.65 * np.maximum(paint, (mt == kit.MI["fabric"]) * 0.9)), 0, 0.85)
        C = mix(C, C * lin(np.array([176, 142, 104], np.float32) / 255), soft); Ro = np.clip(Ro + 0.12 * soft, 0, 1)
        # broad tone: plates darker towards the ground and in slow patches, so nothing is one flat colour
        C *= (1 - paint * (0.26 * step(0.55 * low + 0.45 * midn, 0.56, 0.36) + (0.24 * step(P[:, 2], 1.25, 0.25) if getattr(M, "info_mud", 0) else 0)))[:, None]
        # bare metal: rubbed bright along its edges, blotched dull and brown between, fine scratches everywhere
        mb = bare & ~np.isin(mt, [kit.MI[m] for m in ("glass", "glow", "lamp")])
        hot_ = step(e + 0.25 * (fine - 0.5), 0.25, 0.8); bl = step(0.6 * midn + 0.4 * fine, 0.42, 0.62); sx = step(sc1, 0.30, 0.8)
        C = np.where(mb[:, None], C * (0.72 + 0.40 * bl + 0.75 * hot_ + 0.35 * sx)[:, None], C); Ro = np.where(mb, np.clip(Ro + 0.16 * (1 - bl) - 0.10 * hot_, 0.1, 1), Ro)
        C *= (1 - (0.40 * step(crev, 0.10, 0.55) + 0.36 * step(1 - ao, 0.18, 0.75)) * np.where(mt == kit.MI["mesh"], 0.3, 1))[:, None].clip(0.15, 1)
    # grease and handling on the paint
    Ro = np.clip(Ro + 0.16 * (im7 - im7.mean()) + 0.10 * (im13 - im13.mean()), 0.05, 1)
    # dirt: corners, streaks down the sides, dust on top, mud low down
    soil = lin(tri(scan("Ground054", "Color"), 0.6)); soil = (0.45 * soil + 0.55 * soil.mean(1, keepdims=True)); soil = soil / soil.mean() * lin(np.array(pal["soil"], np.float32) / 255)
    leak = tri(scan("Leaking005", "Opacity", True), 0.55)
    z = P[:, 2]
    clean = np.isin(mt, [kit.MI[m] for m in ("glass", "glow", "lamp")])
    d = 0.75 * step(1 - ao, 0.35, 0.95) + 0.65 * step(crev, 0.35, 0.9)
    d += 0.55 * step(leak, 0.25, 0.9) * (1 - up) * step(midn, 0.3, 0.7)
    d += up * (0.22 + 0.30 * im13)
    d += step(z, M.info_mud, 0.0) * (0.55 + 0.6 * step(low * 0.5 + midn * 0.5, 0.35, 0.62)) if getattr(M, "info_mud", 0) else 0
    d = np.clip(d * dirt * (0.75 + 0.5 * midn), 0, 0.94) * np.where(clean, 0.12, 1) * np.where(mt == kit.MI["mesh"], 0.10, 1)
    if getattr(M, "grit", 0):  # cloth: sun-faded folds, dark sweat and oil, hems stiff with mud
        cl_ = (mt == kit.MI["fabric"]) | (mt == kit.MI["mesh"])
        blot = step(0.6 * noise(0.075, seed=31) + 0.4 * noise(0.020, seed=32), 0.44, 0.62)
        C = np.where(cl_[:, None], C * (0.62 + 0.62 * (1 - blot))[:, None], C)
        hem = step(z + 0.10 * (blot - 0.5) + 0.10 * (midn - 0.5), 0.80, 0.42) * cl_
        d = np.clip(d + hem * 0.55 * (0.5 + 0.7 * blot), 0, 0.92)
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
C1, R1, M1, H1 = wear(getattr(M, "chips", 0.0), getattr(M, "dirt", 1.0))
aoo = np.clip(0.25 + 0.75 * ao ** 1.2, 0, 1) * (1 - 0.35 * step(crev, 0.4, 0.95))
def normals(H):
    h = fill(sheet(H)); gy, gx = np.gradient(h / TEXEL)
    v = np.stack([-gx, gy, np.ones_like(gx)], -1); v[~have] = (0, 0, 1); v /= np.linalg.norm(v, axis=-1, keepdims=True)
    return v * 0.5 + 0.5
save(fill(sheet(srgb(C1))), "BaseColor"); save(fill(sheet(np.stack([aoo, R1, M1], 1))), "ORM"); save(normals(H1), "Normal")
save(fill(sheet(srgb(E))), "Emissive", N // 2)
say("clean set saved")
# ---- shot up: bullet strikes with torn paint, soot, more bare metal ----
s = np.flatnonzero(((paint > 0.5) | (mt == kit.MI["shell"])) & (ao > 0.6))
if not len(s): s = np.arange(len(P))  # a piece without paint, such as a scabbard
hits = P[rg.choice(s, 90)] ; rad = rg.uniform(0.006, 0.013, 90)
C2, R2, M2, H2 = wear(getattr(M, "chips", 0.0) + 0.09, getattr(M, "dirt", 1.0), 1)
dist, who = cKDTree(hits).query(P, workers=-1, distance_upper_bound=0.09); who = np.minimum(who, 89)
q = np.where(np.isfinite(dist), dist / rad[who], 99).astype(np.float32); jag = q * (1 + 0.7 * (fine - 0.5) + 0.5 * (midn - 0.5))
core, flake, sootm = step(jag, 1.0, 0.7), step(jag, 2.3, 1.9), step(jag, 6.5, 1.5)
steel = lin(np.array([150, 146, 140], np.float32) / 255)
C2 = mix(C2, C2 * 0.35, sootm * 0.75); C2 = mix(C2, np.broadcast_to(steel, C2.shape) * 0.8, flake); C2 = mix(C2, C2 * 0.12, core)
M2 = np.maximum(M2, flake); R2 = mix(R2, 0.42 + 0.2 * fine, flake); H2 += -0.004 * core + 0.0008 * step(jag, 1.5, 1.1) * (1 - core) - 0.0001 * flake
scorch = step(low * 0.6 + midn * 0.4, 0.56, 0.72) * 0.8
C2 = mix(C2, np.full_like(C2, 0.012), scorch); R2 = mix(R2, np.full_like(R2, 0.92), scorch); M2 *= 1 - scorch * 0.7
save(fill(sheet(srgb(C2))), "BaseColor_Damaged", N // 2); save(fill(sheet(np.stack([aoo, R2, M2], 1))), "ORM_Damaged", N // 2); save(normals(H2), "Normal_Damaged", N // 2)
# ---- burnt out: char, bared scaled steel, ash on top ----
rs = lin(tri(scan("Rust004", "Color"), 0.5)); g = tri(scan("Rust004", "Color", True), 0.35)
C3 = mix(np.full_like(C, 0.010) + 0.012 * g[:, None], rs * 0.30, step(low * 0.5 + g * 0.6, 0.52, 0.78) * 0.7)
C3 = mix(C3, np.full_like(C, 0.16), up * step(midn * 0.6 + fine * 0.4, 0.5, 0.75) * 0.5); C3 = mix(C3, C2 * 0.4, step(low, 0.72, 0.85) * 0.8)
save(fill(sheet(srgb(C3))), "BaseColor_Burnt", N // 2); save(fill(sheet(np.stack([aoo, np.clip(0.78 + 0.2 * g, 0, 1), 0.25 * (1 - up)], 1))), "ORM_Burnt", N // 2)
say("worn sets saved")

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
    o.data.materials.clear(); o.data.materials.append(m)
    o.data.polygons.foreach_set("material_index", np.zeros(len(o.data.polygons), int))
    pv = turn @ p.pivot
    o.data.transform(kit.T(*-pv)); o.matrix_world = kit.T(*pv)
for n, p in M.parts.items():
    if p.parent:
        w = obs[n].matrix_world.copy(); obs[n].parent = obs[p.parent]; obs[n].matrix_parent_inverse = obs[p.parent].matrix_world.inverted(); obs[n].matrix_world = w
bpy.ops.file.pack_all() if False else None
bpy.ops.wm.save_as_mainfile(filepath=f"{OUT}/{name}.blend")
bpy.ops.export_scene.gltf(filepath=f"{OUT}/{name}.glb", export_format="GLB", export_image_format="AUTO", export_tangents=False, export_animations=False)
say("done")
