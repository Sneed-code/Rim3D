"""A finer coat, mane and tail for a real animal model (docs/design/riding.md "The horse").

    blender -b -P tools/animals/coat.py -- <model> [--size 4096] [--out FILE]

Reads the cleaned model (`coat.from` on its entry in assets/animal_art.json, made by wild_prep.py) and writes the entry's
`file`: the same body, bones and movements, with

- its skin laid out afresh on one map and baked over from the maker's maps (theirs is cut into thousands of scraps),
- the dark smears on chest, shoulders and flanks painted out with the coat colour round them (`clean`); the legs, muzzle,
  ears and the line along the back stay black,
- short hair over all of it, lying the way a horse's hair lies, in colour, bumps and shine,
- a mane, a forelock and a tail of hair cards in place of the few flat strips it came with.

Metres; the animal faces -Y, its left is +X, up is +Z.
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
WORK = os.path.join(ROOT, "assets", "raw", "coat_textures")


def ease(a, b, x):
    t = np.clip((np.asarray(x, dtype=np.float32) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def pixels(im):
    """An image as rows from the bottom up, RGBA, as stored (sRGB for colours)."""
    a = np.empty(im.size[0] * im.size[1] * 4, np.float32)
    im.pixels.foreach_get(a)
    return a.reshape(im.size[1], im.size[0], 4)


def picture(name, a, colour):
    h, w = a.shape[:2]
    im = bpy.data.images.new(name, w, h, alpha=a.shape[2] == 4)
    if not colour:
        im.colorspace_settings.name = "Non-Color"
    if a.shape[2] == 3:
        a = np.dstack([a, np.ones((h, w), np.float32)])
    im.pixels.foreach_set(np.clip(a, 0, 1).astype(np.float32).ravel())
    im.filepath_raw = os.path.join(WORK, name + ".png")
    im.file_format = "PNG"
    im.save()
    return im


# ---- The skin ----------------------------------------------------------------------------------------------------------------

def spread(edges, values, known, rounds):
    """Values where they are known, carried over the skin to where they aren't."""
    out = np.where(known[:, None], values, values[known].mean(0))
    a, b = edges[:, 0], edges[:, 1]
    n = len(values)
    deg = np.bincount(a, minlength=n) + np.bincount(b, minlength=n)
    for _ in range(rounds):
        s = np.stack([np.bincount(a, out[b, k], n) + np.bincount(b, out[a, k], n) for k in range(out.shape[1])], 1)
        s /= np.maximum(deg, 1)[:, None]
        out = np.where(known[:, None], out, s)
    return out


def blur(edges, x, rounds):
    a, b = edges[:, 0], edges[:, 1]
    n = len(x)
    deg = np.bincount(a, minlength=n) + np.bincount(b, minlength=n) + 1
    for _ in range(rounds):
        x = (x + np.bincount(a, x[b], n) + np.bincount(b, x[a], n)) / deg
    return x


def lie(p, t):
    """Which way the hair lies at each place: back along the trunk, down the legs, back and down the neck, down the face."""
    legs = 1 - ease(t["legs"][0], t["legs"][1], p[:, 2])
    head = ease(-t["head"][0], -t["head"][1], -p[:, 1]) * ease(t["head"][2], t["head"][2] + 0.15, p[:, 2])
    neck = ease(0.25, 0.45, -p[:, 1]) * (1 - head)
    d = np.array([[0, 1.0, -0.30]]) * ((1 - legs) * (1 - neck) * (1 - head))[:, None]
    d = d + np.array([[0, 0.65, -0.75]]) * (neck * (1 - legs))[:, None]
    d = d + np.array([[0, -0.65, -0.75]]) * head[:, None] + np.array([[0, 0.15, -1.0]]) * legs[:, None]
    # Not like combed cloth: it swirls a little.
    s = np.sin(p[:, 0] * 9 + p[:, 2] * 13) * np.cos(p[:, 1] * 11 - p[:, 2] * 5)
    return d + np.stack([0.18 * s, 0.10 * np.cos(p[:, 0] * 14 + p[:, 1] * 8), 0.16 * np.sin(p[:, 1] * 15)], 1)


def bake(body, faces_of, size, t):
    """Lays the skin out afresh and bakes, on the new layout, its colour, bumps, places and which way the hair lies."""
    me = body.data
    mat = me.materials[faces_of]
    n = len(me.vertices)
    p = np.empty(n * 3, np.float32)
    me.vertices.foreach_get("co", p)
    p = p.reshape(-1, 3)
    edges = np.empty(len(me.edges) * 2, np.int32)
    me.edges.foreach_get("vertices", edges)
    edges = edges.reshape(-1, 2)
    # The colour at each vertex, from the maker's map.
    base = [x for x in mat.node_tree.nodes if x.type == "BSDF_PRINCIPLED"][0].inputs["Base Color"].links[0].from_node.image
    tex = pixels(base)
    h, w = tex.shape[:2]
    uv = np.empty(len(me.loops) * 2, np.float32)
    me.uv_layers[0].data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2)
    vi = np.empty(len(me.loops), np.int32)
    me.loops.foreach_get("vertex_index", vi)
    mi = np.empty(len(me.polygons), np.int32)
    me.polygons.foreach_get("material_index", mi)
    ls = np.empty(len(me.polygons), np.int32)
    me.polygons.foreach_get("loop_total", ls)
    own = np.repeat(mi == faces_of, ls)
    c = tex[(np.clip(uv[:, 1] % 1, 0, 0.9999) * h).astype(int), (np.clip(uv[:, 0] % 1, 0, 0.9999) * w).astype(int), :3]
    cnt = np.maximum(np.bincount(vi[own], minlength=n), 1)
    colour = np.stack([np.bincount(vi[own], c[own, k], n) / cnt for k in range(3)], 1)
    skin = np.bincount(vi[own], minlength=n) > 0
    # The smears: darker than the coat, on the trunk, off the line along the back.
    dark = 1 - ease(0.30, 0.52, blur(edges, colour.max(1).astype(np.float64), 1))
    k = t["clean"]
    where = ease(k["over"][0], k["over"][1], p[:, 2]) * ease(k["behind"][0], k["behind"][1], p[:, 1])
    ridge = np.zeros(n)
    # (its back is where the skin looks up, near the middle; the crest of the neck is under the mane)
    no = np.empty(n * 3, np.float32)
    me.vertices.foreach_get("normal", no)
    no = no.reshape(-1, 3)
    side = np.abs(p[:, 0] - np.interp(-p[:, 1], k["middle"][0], k["middle"][1]))  # its head is turned a little
    ridge = (1 - ease(k["ridge"] * 0.4, k["ridge"], side)) * ease(0.35, 0.7, no[:, 2]) * ease(1.15, 1.3, p[:, 2])
    crest = ease(0.25, 0.45, -p[:, 1]) * ease(1.45, 1.6, p[:, 2]) * (1 - ease(0.05, 0.10, side)) * ease(0.0, 0.3, no[:, 1] + no[:, 2])
    keep = np.maximum(ridge, crest)
    mask = np.clip(dark * 1.6, 0, 1) * where * (1 - keep)
    wide = np.clip(blur(edges, (mask > 0.05).astype(np.float64), 6) * 2.4, 0, 1) * where * (1 - keep)  # the grey rim of a smear too
    known = (dark < 0.05) & (wide < 0.03) & (p[:, 2] > k["over"][0]) & (p[:, 1] > k["behind"][0]) & skin
    coat = spread(edges, colour, known, 500)
    print("COAT smears on %d of %d vertices, coat colour %s" % ((wide > 0.3).sum(), n, np.round(colour[known].mean(0), 2)))
    way = lie(p, t)
    for name, v in (("coat", coat), ("wide", np.repeat(wide[:, None], 3, 1)), ("way", way * 0.25 + 0.5), ("soft", np.stack([blur(edges, colour[:, k].astype(np.float64), 5) for k in range(3)], 1)), ("place", p / 4 + 0.5)):
        at = me.attributes.new(name, "FLOAT_VECTOR", "POINT")
        at.data.foreach_set("vector", np.asarray(v, np.float32).ravel())
    layer = me.uv_layers.new(name="Fresh", do_init=False)
    me.uv_layers.active = layer
    bpy.context.view_layer.objects.active = body
    bpy.ops.object.select_all(action="DESELECT")
    body.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_mode(type="FACE")
    bpy.ops.mesh.select_all(action="DESELECT")
    bpy.ops.object.mode_set(mode="OBJECT")
    me.polygons.foreach_set("select", mi == faces_of)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(72), island_margin=0.0016, correct_aspect=False, scale_to_bounds=False)
    bpy.ops.uv.average_islands_scale()
    bpy.ops.uv.pack_islands(rotate=True, margin_method="ADD", margin=0.0012, shape_method="CONCAVE")
    bpy.ops.object.mode_set(mode="OBJECT")
    # Only the skin is baked.
    others = {i: m for i, m in enumerate(me.materials) if i != faces_of}
    nt = mat.node_tree
    out = [x for x in nt.nodes if x.type == "OUTPUT_MATERIAL"][0]
    bsdf = [x for x in nt.nodes if x.type == "BSDF_PRINCIPLED"][0]
    col = bsdf.inputs["Base Color"].links[0].from_socket
    for x in nt.nodes:  # the maker's maps stay on the maker's layout
        if x.type == "TEX_IMAGE" and not x.inputs[0].links:
            u = nt.nodes.new("ShaderNodeUVMap")
            u.uv_map = me.uv_layers[0].name
            nt.links.new(u.outputs[0], x.inputs[0])
        if x.type == "NORMAL_MAP":
            x.uv_map = me.uv_layers[0].name
    emit = nt.nodes.new("ShaderNodeEmission")
    node = nt.nodes.new("ShaderNodeTexImage")

    def attribute(name):
        a = nt.nodes.new("ShaderNodeAttribute")
        a.attribute_name = name
        return a.outputs["Vector"]
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 4
    sc.render.bake.use_selected_to_active = False
    spare = bpy.data.images.new("spare", 8, 8)
    for m in others.values():
        m.use_nodes = True
        q = m.node_tree.nodes.new("ShaderNodeTexImage")
        q.image = spare
        q.name = "Spare"
        m.node_tree.nodes.active = q
    got = {}
    for role in ("colour", "normal", "coat", "wide", "way", "soft", "place"):
        im = bpy.data.images.new("bake_" + role, size, size, alpha=False, float_buffer=role != "colour")
        if role != "colour":
            im.colorspace_settings.name = "Non-Color"
        node.image = im
        nt.nodes.active = node
        if role == "normal":
            nt.links.new(bsdf.outputs[0], out.inputs[0])
        else:
            nt.links.new(col if role == "colour" else attribute(role), emit.inputs[0])
            nt.links.new(emit.outputs[0], out.inputs[0])
        bpy.ops.object.bake(type="NORMAL" if role == "normal" else "EMIT", margin=10, use_clear=True)
        got[role] = pixels(im)[:, :, :3].copy()
        print("COAT baked", role, flush=True)
        bpy.data.images.remove(im)
    for m in others.values():
        m.node_tree.nodes.remove(m.node_tree.nodes["Spare"])
    for a in ("coat", "wide", "way", "soft", "place"):
        me.attributes.remove(me.attributes[a])
    return got


def strokes(noise, du, dv, steps):
    """The noise drawn out along the way the hair lies (du, dv: that way on the map, one texel long)."""
    h, w = noise.shape
    y0, x0 = np.mgrid[0:h, 0:w].astype(np.float32)
    total = noise.copy()
    weight = 1.0
    for sign in (1, -1):
        x, y = x0.copy(), y0.copy()
        for k in range(steps):
            i = np.clip(y, 0, h - 1).astype(np.int32) * w + np.clip(x, 0, w - 1).astype(np.int32)
            x += sign * du.ravel()[i]
            y += sign * dv.ravel()[i]
            f = 1 - k / steps
            i = np.clip(y, 0, h - 1).astype(np.int32) * w + np.clip(x, 0, w - 1).astype(np.int32)
            total += noise.ravel()[i] * f
            weight += f
    total /= weight
    return (total - total.mean()) / total.std()


def soften(a, r):
    """A box blur of radius r, twice."""
    for _ in range(2):
        for ax in (0, 1):
            c = np.cumsum(np.pad(a, [(r + 1, r) if q == ax else (0, 0) for q in range(2)], mode="wrap"), axis=ax, dtype=np.float64)
            a = ((np.take(c, np.arange(2 * r + 1, c.shape[ax]), ax) - np.take(c, np.arange(0, c.shape[ax] - 2 * r - 1), ax)) / (2 * r + 1)).astype(np.float32)
    return a


def grow(got, t, size, name):
    """The finished maps: the cleaned colour, with hair in colour, bumps and shine."""
    rng = np.random.default_rng(7)
    place = (got["place"] - 0.5) * 4
    way = (got["way"] - 0.5) * 4
    # The way the hair lies, turned into a step on the map.
    pu = np.gradient(place, axis=1)
    pv = np.gradient(place, axis=0)
    a, b, c = (pu * pu).sum(2), (pu * pv).sum(2), (pv * pv).sum(2)
    d, e = (pu * way).sum(2), (pv * way).sum(2)
    det = np.maximum(a * c - b * b, 1e-16)
    du, dv = (c * d - b * e) / det, (a * e - b * d) / det
    length = np.maximum(np.hypot(du, dv), 1e-9)
    du, dv = (du / length).astype(np.float32), (dv / length).astype(np.float32)
    texel = float(np.median(np.sqrt(np.sqrt(det))[det > 1e-14]))
    print("COAT one texel is %.2f mm" % (texel * 1000))
    fine = strokes(rng.random((size, size), np.float32), du, dv, int(0.011 / texel))
    thick = strokes(soften(rng.random((size, size), np.float32), 2), du, dv, int(0.022 / texel))
    hair = 0.62 * fine + 0.38 * thick
    hair /= hair.std()
    # Broad, soft differences over the coat: no two places quite alike.
    def cloud(f, k):
        q = place * f
        return (np.sin(q[..., 0] * 1.7 + 1.3 * np.sin(q[..., 1] * 1.1 + k)) + np.sin(q[..., 1] * 1.9 + 1.1 * np.sin(q[..., 2] * 1.3 + k)) + np.sin(q[..., 2] * 2.1 + np.sin(q[..., 0] * 1.5 + 2 * k))) / 3
    col = got["colour"]
    wide = got["wide"][..., :1]
    was = np.maximum(col.max(2, keepdims=True), 0.02)
    shade = np.clip(was / np.maximum(got["soft"].max(2, keepdims=True), 0.05), 0.90, 1.10)  # the maker's fine drawing goes on over the cleaned places
    col = col * (1 - wide) + got["coat"] * shade * wide
    lum = col.max(2, keepdims=True)
    brown = ease(0.22, 0.45, lum) * (1 - ease(0.80, 0.95, col.min(2, keepdims=True)))
    mottle = 0.030 * cloud(6, 0.4) + 0.018 * cloud(19, 1.9)
    top = ease(1.25, 1.55, place[..., 2]) * 0.10 - (1 - ease(0.95, 1.15, place[..., 2])) * 0.05
    col = col * (1 + (mottle - top)[..., None] * brown)
    col = col * (1 + hair[..., None] * (0.048 * brown + 0.035))
    tips = np.clip(hair[..., None] - 1.1, 0, 1.5)
    col = col + tips * brown * np.array([[[0.032, 0.023, 0.014]]]) + tips * (1 - brown) * 0.012
    # Bumps of the hair over the maker's.
    gy, gx = np.gradient(hair)
    s = 0.13
    n = got["normal"] * 2 - 1
    n = np.stack([n[..., 0] - gx * s, n[..., 1] - gy * s, np.maximum(n[..., 2], 0.05)], 2)
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    rough = 0.56 - 0.05 * hair + 0.04 * cloud(7, 3.0) + 0.06 * (1 - brown[..., 0])
    orm = np.dstack([np.clip(0.96 + 0.05 * hair, 0.75, 1), np.clip(rough, 0.36, 0.85), np.zeros_like(rough)])
    return picture(name + "_Coat", col.astype(np.float32), True), picture(name + "_CoatNormal", (n * 0.5 + 0.5).astype(np.float32), False), picture(name + "_CoatOrm", orm.astype(np.float32), False)


# ---- Mane and tail -------------------------------------------------------------------------------------------------------------

def lock_maps(name, size=2048, columns=8):
    """Eight locks of drawn hairs side by side: colour with its see-through part, and bumps. Roots at the top."""
    rng = np.random.default_rng(11)
    w = size // columns
    alpha = np.zeros((size, size), np.float32)
    tone = np.zeros((size, size), np.float32)
    high = np.zeros((size, size), np.float32)
    rows = np.arange(size)
    s = rows / (size - 1)
    for c in range(columns):
        thick = 1.0 - 0.07 * c  # from a full lock to a wispy one
        clumps = rng.uniform(0.22, 0.78, 5)
        for h_ in range(int(330 * thick)):
            root = rng.uniform(0.10, 0.90)
            goal = clumps[np.argmin(np.abs(clumps - root + rng.normal(0, 0.08)))] + rng.normal(0, 0.055)
            ends = rng.uniform(0.62, 1.0) if rng.random() < 0.8 else rng.uniform(0.3, 0.7)
            x = root + (goal - root) * ease(0.05, 0.95, s) * 0.85 + rng.normal(0, 0.012) * np.sin(s * rng.uniform(3, 9) + rng.uniform(0, 6))
            half = rng.uniform(0.8, 1.7) * (1 - 0.75 * ease(ends * 0.55, ends, s))
            shade = rng.uniform(0.0, 1.0)
            level = rng.uniform(0.2, 1.0)
            live = s <= ends
            px = np.clip(x, 0.03, 0.97) * w + c * w
            for o in range(-2, 3):
                i = np.floor(px).astype(int) + o
                cover = np.clip(half + 0.5 - np.abs(i + 0.5 - px), 0, 1) * live
                ok = (i >= c * w) & (i < (c + 1) * w) & (cover > 0)
                r, q, v = rows[ok], i[ok], cover[ok]
                over = level + 0.15 * (1 - np.abs(i + 0.5 - px)[ok] / 2.5) >= high[r, q]
                alpha[r, q] = np.maximum(alpha[r, q], v)
                tone[r[over], q[over]] = shade
                high[r[over], q[over]] = (level + 0.15 * (1 - np.abs(i + 0.5 - px)[ok] / 2.5))[over]
    root = np.array([0.060, 0.048, 0.042])
    mid = np.array([0.125, 0.092, 0.072])
    tip = np.array([0.270, 0.185, 0.125])
    f = tone[..., None]
    g = (ease(0.35, 1.0, s)[:, None] * np.ones((1, size)))[..., None]
    col = root * (1 - f) + mid * f + (tip - mid) * g * f ** 2 * 0.8
    col = col * (0.62 + 0.38 * np.clip(high, 0, 1)[..., None]) * (0.7 + 0.3 * ease(0.0, 0.12, s))[:, None, None]
    # Hairless places take the colour of the hairs beside them, so no pale rim shows at a distance.
    m = alpha > 0.02
    fill = np.stack([soften(np.where(m, col[..., k], 0).astype(np.float32), 6) for k in range(3)], 2) / np.maximum(soften(m.astype(np.float32), 6), 1e-3)[..., None]
    col = np.where(m[..., None], col, np.where(fill > 1e-3, fill, root * 0.9))
    gx = np.gradient(soften(high, 1), axis=1)
    n = np.dstack([-gx * 2.2, np.zeros_like(gx), np.ones_like(gx)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    up = slice(None, None, -1)  # pictures are stored from the bottom up
    return picture(name + "_Locks", np.dstack([col, alpha])[up].astype(np.float32), True), picture(name + "_LocksNormal", (n * 0.5 + 0.5)[up].astype(np.float32), False)


class Cards:
    def __init__(self):
        self.verts, self.faces, self.uvs, self.normals, self.weights = [], [], [], [], []

    def lock(self, path, across, out, width, column, weigh, cup=0.18):
        """A strip along `path`, three points across, bent like a gutter, its light side out."""
        k = len(self.verts)
        n = len(path)
        for i, p in enumerate(path):
            u = i / (n - 1)
            wide = width[0] + (width[1] - width[0]) * u
            for j, s in enumerate((-0.5, 0.0, 0.5)):
                q = p + across[i] * (s * wide) - out[i] * (abs(s) * 2 * wide * cup)
                self.verts.append(q)
                self.normals.append((out[i] + across[i] * (s * 0.9)).normalized())
                self.uvs.append(((column + 0.5 + s * 0.96) / 8, 1 - u))
                self.weights.append(weigh(q, u))
        for i in range(n - 1):
            for j in range(2):
                a = k + i * 3 + j
                self.faces.append((a, a + 1, a + 4, a + 3))


def comb(p, d, length, steps, skin, off, pull, sway):
    """A lock from its root: it starts along d, gravity takes it down, the skin holds it off."""
    path, step = [p], length / steps
    for i in range(steps):
        d = (d * (1 - pull) + (Vector((0, 0, -1)) + sway) * pull).normalized()
        q = path[-1] + d * step
        at, n, _, dist = skin.find_nearest(q)
        gap = off * min(1.0, (i + 1) / 2)
        if at is not None and (q - at).dot(n) < gap and dist < 0.3:
            q = at + n * gap
            d = (q - path[-1]).normalized()
        if i > 1 and d.z > 0:  # nothing stands up on its own
            d = Vector((d.x, d.y, -0.2)).normalized()
        path.append(q)
    return path


def frame(path, skin, out_of=None):
    """Across and outward at each point of a lock."""
    across, out = [], []
    for i, p in enumerate(path):
        along = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
        o = out_of(p) if out_of else skin.find_nearest(p)[1]
        o = (o - along * o.dot(along)).normalized()
        across.append(along.cross(o).normalized())
        out.append(o)
    return across, out


def hang(body, arm, t, name, skin, groups, stand):
    """The mane, the forelock and the tail."""
    rng = np.random.default_rng(3)
    cards = Cards()
    bones = {b.name: arm.matrix_world @ b.head_local for b in arm.data.bones}

    # The mane is combed as the animal stands (its Idle), so it falls straight down there, and is taken back to the bind pose.
    bind_skin, bind_bones = skin, bones
    skin, bones, move = stand

    def on_skin(p, u=0.0):
        at, _, i, _ = skin.find_nearest(p)
        return groups[i]
    m = t["mane"]
    line = [move[t["forelock"]["bone"]] @ Vector(t["forelock"]["from"])] + [bones[b] for b in m["bones"]]
    lean = [Vector((1, 0, 0)).cross(line[min(i + 1, len(line) - 1)] - line[max(i - 1, 0)]).normalized() for i in range(len(line))]  # out of the crest
    count = m["locks"]
    side_ = m.get("side", -1)
    for k in range(count):
        u = (k + rng.uniform(0, 1)) / count * (len(line) - 1)
        i = min(int(u), len(line) - 2)
        f = u - i
        mid = line[i].lerp(line[i + 1], f)
        up = lean[i].lerp(lean[i + 1], f).normalized()
        jitter = float(np.clip(rng.normal(0, 0.012), -0.025, 0.025))
        hit = skin.ray_cast(mid + up * 0.6 + Vector((jitter, 0, 0)), -up, 0.6)[0]
        if hit is None:
            continue
        side = side_ if rng.random() < m.get("share", 1.0) else -side_
        layer = rng.uniform(0, 1)
        d = (up * rng.uniform(0.15, 0.5) + Vector((side, 0, 0)) * rng.uniform(0.7, 1.1)).normalized()
        long_ = np.interp(u / (len(line) - 1), [0, 0.15, 0.5, 0.75, 1], m["length"]) * rng.uniform(0.70, 1.15) * (1.0 if side == side_ else 0.72)
        path = comb(hit - up * 0.012, d, long_, 9, skin, 0.006 + 0.026 * layer, 0.42, Vector((0, rng.uniform(-0.05, 0.28), 0)))
        if (path[-1].x - mid.x) * side < 0.02:  # slid off the crest's other side
            continue
        across, out = frame(path, skin)
        cards.lock(path, across, out, (0.040, 0.030), int(rng.integers(0, 6)), on_skin)
    q = t["forelock"]
    for k in range(q["locks"]):
        a = move[q["bone"]] @ (Vector(q["from"]) + Vector((float(rng.uniform(-1, 1)) * q["wide"], float(rng.uniform(-0.02, 0.02)), 0.0)))
        hit = skin.ray_cast(a + Vector((0, 0, 0.2)), Vector((0, 0, -1)), 0.5)[0]
        if hit is None:
            continue
        d = Vector((float(rng.normal(0, 0.25)), -1, 0.25)).normalized()
        path = comb(hit - Vector((0, 0, 0.008)), d, q["length"] * rng.uniform(0.7, 1.1), 9, skin, 0.005 + 0.020 * rng.uniform(0, 1), 0.35, Vector((0, -0.45, 0)))
        across, out = frame(path, skin)
        head = {q["bone"]: 1.0}
        cards.lock(path, across, out, (0.032, 0.022), int(rng.integers(1, 7)), lambda p, u: head)
    for i, w in enumerate(cards.weights):
        total = sum(w.values())
        m4 = Matrix(((0,) * 4,) * 4)
        for g, x in w.items():
            m4 += move[g] * (x / total)
        back = m4.inverted()
        cards.verts[i] = back @ cards.verts[i]
        cards.normals[i] = (back.to_3x3() @ cards.normals[i]).normalized()
    skin, bones = bind_skin, bind_bones
    # The tail stands straight out behind in the bind pose; its bones let it fall.
    q = t["tail"]
    chain = [(b, bones[b]) for b in q["bones"]]
    ends = chain[-1][1] + (chain[-1][1] - chain[-2][1]) * q.get("beyond", 1.4)
    line = [c[1] for c in chain] + [ends]
    dist = np.cumsum([0] + [(line[i + 1] - line[i]).length for i in range(len(line) - 1)])

    def along(s):
        i = int(np.clip(np.searchsorted(dist, s) - 1, 0, len(line) - 2))
        return line[i].lerp(line[i + 1], float((s - dist[i]) / (dist[i + 1] - dist[i])))

    def tail_weights(s):
        i = int(np.clip(np.searchsorted(dist, s) - 1, 0, len(chain) - 1))
        f = float(np.clip((s - dist[i]) / (dist[i + 1] - dist[i]), 0, 1))
        j = min(i + 1, len(chain) - 1)
        return {chain[i][0]: 1.0} if i == j else {chain[i][0]: 1 - f, chain[j][0]: f}
    dock = dist[q["dock"]]
    for k in range(q["locks"]):
        first = dock * rng.uniform(0.0, 1.0) ** 0.8
        last = min(dist[-1] * rng.uniform(0.80, 1.0), first + dist[-1])
        turn = rng.uniform(0, 2 * math.pi)
        inside = rng.uniform(0.35, 1.0)
        n = 12
        path, places = [], []
        for i in range(n):
            u = i / (n - 1)
            s = first + (last - first) * u
            fat = (0.022 + q["fat"] * math.sin(min(1.0, s / dist[-1] * 1.25) * math.pi * 0.62) ** 1.5) * (1 - 0.55 * ease(0.70, 1.0, s / dist[-1]))
            r = float(fat) * inside * float(ease(-0.12, 0.2, u) * 0.4 + 0.6)
            w = turn + 0.5 * math.sin(u * 3 + k)
            path.append(along(s) + Vector((math.cos(w) * r, 0, math.sin(w) * r)))
            places.append(s)
        axis = {tuple(p): s for p, s in zip(path, places)}
        across, out = frame(path, skin, lambda p: (p - along(axis[tuple(p)])).normalized())
        it = iter([s for s in places for _ in range(3)])
        cards.lock(path, across, out, (0.034, 0.046), int(rng.integers(0, 8)), lambda p, u: tail_weights(next(it)), cup=0.1)
    me = bpy.data.meshes.new(name + "Hair")
    me.from_pydata([tuple(v) for v in cards.verts], [], cards.faces)
    layer = me.uv_layers.new(name=body.data.uv_layers[0].name)
    for loop in me.loops:
        layer.data[loop.index].uv = cards.uvs[loop.vertex_index]
    me.shade_smooth()
    me.normals_split_custom_set_from_vertices([tuple(n) for n in cards.normals])
    ob = bpy.data.objects.new(name + "Hair", me)
    bpy.context.scene.collection.objects.link(ob)
    made = {}
    for i, w in enumerate(cards.weights):
        total = sum(sorted(w.values())[-4:])
        for g, x in sorted(w.items(), key=lambda z: -z[1])[:4]:
            if g not in made:
                made[g] = ob.vertex_groups.new(name=g)
            made[g].add([i], x / total, "REPLACE")
    print("COAT hair: %d triangles" % (len(cards.faces) * 2))
    return ob


def weld(me):
    """The file tears the skin along every scrap of its map: one skin again, with the light falling on it as before."""
    import bmesh
    n = len(me.loops)
    light = np.empty(n * 3, np.float32)
    me.corner_normals.foreach_get("vector", light)
    was = len(me.vertices)
    b = bmesh.new()
    b.from_mesh(me)
    bmesh.ops.remove_doubles(b, verts=b.verts, dist=2e-5)
    b.to_mesh(me)
    b.free()
    print("COAT welded %d vertices into %d, %d corners lost" % (was, len(me.vertices), n - len(me.loops)))
    if len(me.loops) == n:
        me.normals_split_custom_set(light.reshape(-1, 3).tolist())


# ---- All of it -----------------------------------------------------------------------------------------------------------------

def look(name, colour, normal, orm=None, cut=False):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    p = nt.nodes["Principled BSDF"]

    def tex(im):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = im
        return t
    c = tex(colour)
    nt.links.new(c.outputs[0], p.inputs["Base Color"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(tex(normal).outputs[0], nm.inputs["Color"])
    nt.links.new(nm.outputs[0], p.inputs["Normal"])
    p.inputs["Metallic"].default_value = 0.0
    if orm:
        s = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(tex(orm).outputs[0], s.inputs[0])
        nt.links.new(s.outputs[1], p.inputs["Roughness"])
    else:
        p.inputs["Roughness"].default_value = 0.58
    if cut:  # seen or not seen, as the game draws it
        q = nt.nodes.new("ShaderNodeMath")
        q.operation = "GREATER_THAN"
        q.inputs[1].default_value = 0.33
        nt.links.new(c.outputs[1], q.inputs[0])
        nt.links.new(q.outputs[0], p.inputs["Alpha"])
    return mat


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    name = args[0]
    opt = {a: args[i + 1] for i, a in enumerate(args[:-1]) if a.startswith("--")}
    art = json.load(open(os.path.join(ROOT, "assets", "animal_art.json"), encoding="utf-8"))
    entry = [e for e in art["imports"] if e["model"] == name][0]
    t = entry["coat"]
    size = int(opt.get("--size", 4096))
    os.makedirs(WORK, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = 30
    bpy.ops.import_scene.gltf(filepath=os.path.join(ROOT, t["from"]))
    arm = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]
    body = [o for o in bpy.data.objects if o.type == "MESH" and any(m.type == "ARMATURE" for m in o.modifiers)][0]
    for o in list(bpy.data.objects):
        if o not in (arm, body):
            bpy.data.objects.remove(o)
    arm.data.pose_position = "REST"
    me = body.data
    while len(me.uv_layers) > 1:
        me.uv_layers.remove(me.uv_layers[-1])
    mats = [m.name for m in me.materials]
    skin_at = [i for i, m in enumerate(mats) if t["skin"] in m][0]
    hair_at = [i for i, m in enumerate(mats) if t["hair"] in m][0]
    # The strips it came with go, but for its eyelashes (the short hairs low on their map).
    import bmesh
    b = bmesh.new()
    b.from_mesh(me)
    uv = b.loops.layers.uv[0]
    gone = [f for f in b.faces if f.material_index == hair_at and max(l[uv].uv.y for l in f.loops) > t.get("lashes", 0.27)]
    print("COAT %d of the old hair's triangles taken off, %d lashes kept" % (len(gone), sum(f.material_index == hair_at for f in b.faces) - len(gone)))
    bmesh.ops.delete(b, geom=gone, context="FACES")
    b.to_mesh(me)
    b.free()
    weld(me)
    maps = grow(bake(body, skin_at, size, t), t, size, name)
    # One layout from here: the fresh one for the skin, the maker's for the rest.
    old, new = me.uv_layers[0], me.uv_layers["Fresh"]
    a = np.empty(len(me.loops) * 2, np.float32)
    c = a.copy()
    old.data.foreach_get("uv", a)
    new.data.foreach_get("uv", c)
    mi = np.empty(len(me.polygons), np.int32)
    me.polygons.foreach_get("material_index", mi)
    ls = np.empty(len(me.polygons), np.int32)
    me.polygons.foreach_get("loop_total", ls)
    own = np.repeat(np.repeat(mi == skin_at, ls), 2)
    old.data.foreach_set("uv", np.where(own, c, a))
    me.uv_layers.remove(new)
    me.uv_layers.active = me.uv_layers[0]
    me.materials[skin_at] = look(name + "_Coat_Mat", maps[0], maps[1], maps[2])
    # The hair is laid on the skin alone.
    verts = [body.matrix_world @ v.co for v in me.vertices]
    faces = [tuple(p.vertices) for p in me.polygons if p.material_index == skin_at]
    skin = BVHTree.FromPolygons(verts, faces)
    names = [g.name for g in body.vertex_groups]
    act = [x for x in bpy.data.actions if x.name.startswith("Idle")][0]
    arm.data.pose_position = "POSE"
    for tr in arm.animation_data.nla_tracks:
        tr.mute = True
    arm.animation_data.action = act
    if act.slots:
        arm.animation_data.action_slot = act.slots[0]
    bpy.context.scene.frame_set(int(act.frame_range[0]))
    bpy.context.view_layer.update()
    posed = body.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    w = arm.matrix_world
    stand = (BVHTree.FromPolygons([body.matrix_world @ v.co for v in posed.vertices], faces), {b.name: w @ b.head for b in arm.pose.bones},
             {b.name: w @ b.matrix @ arm.data.bones[b.name].matrix_local.inverted() @ w.inverted() for b in arm.pose.bones})
    arm.animation_data.action = None
    for tr in arm.animation_data.nla_tracks:
        tr.mute = False
    arm.data.pose_position = "REST"
    bpy.context.view_layer.update()
    first = [{names[g.group]: g.weight for g in me.vertices[f[0]].groups if g.weight > 0.01} for f in faces]
    hair = hang(body, arm, t, name, skin, first, stand)
    hair.data.materials.append(look(name + "_Hair_Mat", *lock_maps(name), cut=True))
    hair.parent = arm
    hair.modifiers.new("Armature", "ARMATURE").object = arm
    bpy.ops.object.select_all(action="DESELECT")
    hair.select_set(True)
    body.select_set(True)
    bpy.context.view_layer.objects.active = body
    bpy.ops.object.join()
    arm.data.pose_position = "POSE"
    for pb in arm.pose.bones:
        pb.matrix_basis = Matrix()
    out = opt.get("--out") or os.path.join(ROOT, entry["file"])
    os.makedirs(os.path.dirname(out), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_animations=True, export_animation_mode="NLA_TRACKS",
                              export_force_sampling=True, export_frame_range=False, export_image_format="JPEG", export_image_quality=90)
    print("COAT wrote", out, "%.1f MB" % (os.path.getsize(out) / 1e6), sum(len(p.vertices) - 2 for p in body.data.polygons), "triangles")


main()
