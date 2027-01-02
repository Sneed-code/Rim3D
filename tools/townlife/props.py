"""The things town life needs (docs/design/town-ai.md "What is in the hand"): what people hold, carry and work at, put together
from parts of our own finished pieces and a few shapes made here.

    blender -b --factory-startup --python-exit-code 1 -P tools/townlife/props.py -- <pieces folder> <flowers folder> <new folder> [names]

Writes <new folder>/<Name>.glb (materials by name only, tools/townlife/pack.py gives them their pictures) and props.json: each
one's extents and, for what is held, how it lies. Metres, the front at -Y, z 0 the ground. Held things: the origin is where the
hand has them, axes as colony::holds::bear (HandHolds.cpp) turns them. Runs in the cloud, once."""
import json
import math
import os
import random
import sys

import bpy
import bmesh
from mathutils import Matrix, Vector

PIECES, FLOWERS, OUT = sys.argv[sys.argv.index("--") + 1:][:3]
ONLY = sys.argv[sys.argv.index("--") + 4:]
X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
TAU = 2 * math.pi
loaded = {}
rng = random.Random(7)


def mat(name):
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)


class Bit:
    """A mesh that can be moved about: every call changes it and gives it back."""

    def __init__(self, me):
        self.me = me

    def go(self, m):
        self.me.transform(m)
        if m.determinant() < 0:
            self.me.flip_normals()
        return self

    def box(self):
        c = [v.co for v in self.me.vertices]
        return Vector([min(v[i] for v in c) for i in range(3)]), Vector([max(v[i] for v in c) for i in range(3)])

    def scale(self, s):
        s = (s, s, s) if isinstance(s, (int, float)) else s
        return self.go(Matrix.Diagonal((*s, 1)))

    def fit(self, **size):
        """To this size along the axes named, the others as they come with it (the first one leads)."""
        lo, hi = self.box()
        d = hi - lo
        first = next(iter(size))
        k = size[first] / d["xyz".index(first)]
        return self.scale([size[a] / d[i] if a in size else k for i, a in enumerate("xyz")])

    def turn(self, axis, degrees):
        return self.go(Matrix.Rotation(math.radians(degrees), 4, axis))

    def at(self, x=0.0, y=0.0, z=0.0, by="bottom"):
        """Its middle over this point; `by`: what of its height is at z."""
        lo, hi = self.box()
        m = (lo + hi) / 2
        h = {"bottom": lo.z, "middle": m.z, "top": hi.z}[by]
        return self.go(Matrix.Translation((x - m.x, y - m.y, z - h)))

    def by(self, x=0.0, y=0.0, z=0.0):
        return self.go(Matrix.Translation((x, y, z)))

    def copy(self):
        return Bit(self.me.copy())

    def only(self, keep):
        """Just the faces whose middle `keep` likes."""
        bm = bmesh.new()
        bm.from_mesh(self.me)
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if not keep(f.calc_center_median())], context="FACES")
        bm.to_mesh(self.me)
        return self


def paint(me):
    """Its tint, whatever kind of colour layer it came in, as the one layer everything here has."""
    import numpy as np
    n = len(me.loops)
    c = np.ones((n, 4), np.float32)
    if me.color_attributes:
        a = me.color_attributes[0]
        v = np.empty(len(a.data) * 4, np.float32)
        a.data.foreach_get("color", v)
        v = v.reshape(-1, 4)
        if a.domain == "POINT":
            i = np.empty(n, np.int32)
            me.loops.foreach_get("vertex_index", i)
            v = v[i]
        c = v
    for a in list(me.color_attributes):
        me.color_attributes.remove(a)
    me.color_attributes.new("Color", "FLOAT_COLOR", "CORNER").data.foreach_set("color", c.ravel())


def part(piece, *names, drop=None):
    """Parts of a finished piece as they stand in it; '' is its main body, no names all of it but `drop`."""
    if piece not in loaded:
        old = set(bpy.data.objects)
        path = os.path.join(PIECES, piece + ".glb") if not os.path.isdir(os.path.join(FLOWERS, piece)) else os.path.join(FLOWERS, piece, piece + ".gltf")
        bpy.ops.import_scene.gltf(filepath=path)
        bpy.context.view_layer.update()
        got = {}
        for o in set(bpy.data.objects) - old:
            if o.type == "MESH":
                me = o.data.copy()
                me.transform(o.matrix_world)
                paint(me)
                key = o.name[len(piece):].lstrip("_")
                got[key] = me
        for o in set(bpy.data.objects) - old:
            bpy.data.objects.remove(o)
        loaded[piece] = got
    got = loaded[piece]
    pick = [n for n in got if n in names] if names else [n for n in got if not any(n.startswith(d) for d in drop or ())]
    assert pick and len(pick) >= len(names), (piece, names, sorted(got))
    return join([Bit(got[n].copy()) for n in pick])


def join(bits):
    mats, bm = [], bmesh.new()
    for b in bits:
        idx = []
        for m in b.me.materials:
            if m not in mats:
                mats.append(m)
            idx.append(mats.index(m))
        n = len(bm.faces)
        bm.from_mesh(b.me)
        bm.faces.ensure_lookup_table()
        for f in bm.faces[n:]:
            f.material_index = idx[f.material_index] if f.material_index < len(idx) else 0
    me = bpy.data.meshes.new("join")
    bm.to_mesh(me)
    for m in mats:
        me.materials.append(m)
    return Bit(me)


def made(bm, name, tile, tint=1.0, smooth=True, grain=None):
    """A shape made here: its picture laid on from the side each face looks to, `tile` metres a picture, the grain along `grain`."""
    uv = bm.loops.layers.uv.new("UVMap")
    col = bm.loops.layers.float_color.new("Color")
    bm.normal_update()
    for f in bm.faces:
        f.smooth = smooth
        n = f.normal
        k = max(range(3), key=lambda i: abs(n[i]))
        u, v = [(1, 2), (0, 2), (0, 1)][k]
        if grain == u:
            u, v = v, u
        for l in f.loops:
            l[uv].uv = (l.vert.co[u] / tile, l.vert.co[v] / tile)
            s = tint * (0.93 + 0.07 * math.sin(l.vert.co.x * 31 + l.vert.co.y * 47 + l.vert.co.z * 23))
            l[col] = (s, s, s, 1)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    me.materials.append(mat(name))
    return Bit(me)


def rod(a, b, r, name, r2=None, sides=14, rings=8, bend=0.0, tile=0.35, wobble=0.03, tint=1.0):
    """A round stick from a to b, never quite straight or round, its ends rounded off."""
    a, b = Vector(a), Vector(b)
    r2 = r if r2 is None else r2
    along = (b - a).normalized()
    s = along.cross(Z if abs(along.z) < 0.9 else X).normalized()
    t = along.cross(s)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    col = bm.loops.layers.float_color.new("Color")
    L = (b - a).length
    stops = [(0.0, 0.55), (min(0.3 * r / L, 0.1), 1.0)] + [(i / rings, 1.0) for i in range(1, rings)] + [(1 - min(0.3 * r2 / L, 0.1), 1.0), (1.0, 0.55)]
    rows = []
    for k, (u, w) in enumerate(stops):
        c = a + (b - a) * u + s * bend * math.sin(math.pi * u)
        q = (r + (r2 - r) * u) * w
        rows.append([bm.verts.new(c + (s * math.cos(TAU * i / sides) + t * math.sin(TAU * i / sides)) * q * (1 + wobble * math.sin(i * 2.1 + k * 1.7))) for i in range(sides)])
    for k in range(len(rows) - 1):
        for i in range(sides):
            f = bm.faces.new((rows[k][i], rows[k][(i + 1) % sides], rows[k + 1][(i + 1) % sides], rows[k + 1][i]))
            f.smooth = True
            for l, (du, dv) in zip(f.loops, ((0, 0), (1, 0), (1, 1), (0, 1))):
                l[uv].uv = ((i + du) / sides * max(1, round(TAU * r / tile)), stops[k + dv][0] * L / tile)
                g = tint * (0.92 + 0.08 * math.sin(k * 2.3 + i))
                l[col] = (g, g, g, 1)
    for row, turn in ((rows[0], True), (rows[-1], False)):
        f = bm.faces.new(row[::-1] if turn else row)
        for l in f.loops:
            l[uv].uv = (0.5 + (l.vert.co - a).dot(s) / tile, 0.5 + (l.vert.co - a).dot(t) / tile)
            l[col] = (tint * 0.8,) * 3 + (1,)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    me.materials.append(mat(name))
    return Bit(me)


def block(size, name, bevel=0.006, tile=0.6, grain=None, tint=1.0, cuts=0):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.transform(bm, matrix=Matrix.Diagonal((*size, 1)), verts=bm.verts)
    bmesh.ops.bevel(bm, geom=bm.edges[:], offset=bevel, segments=2, affect="EDGES", profile=0.6)
    if cuts:
        long = max(range(3), key=lambda i: size[i])
        edges = [e for e in bm.edges if abs((e.verts[0].co - e.verts[1].co).normalized()[long]) > 0.99]
        bmesh.ops.subdivide_edges(bm, edges=edges, cuts=cuts, use_grid_fill=True)
    for v in bm.verts:
        v.co += Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1))) * bevel * 0.12
    return made(bm, name, tile, tint, False, grain)


def lathe(profile, name, sides=32, tile=0.3, tint=1.0, rough=0.0):
    """Turned about z: [(radius, height)], from the outside foot up, over and in."""
    bm = bmesh.new()
    rows = []
    for r, z in profile:
        if r < 1e-4:
            rows.append([bm.verts.new((0, 0, z))])
        else:
            rows.append([bm.verts.new((r * math.cos(TAU * i / sides) * (1 + rough * math.sin(i * 1.9 + z * 40)), r * math.sin(TAU * i / sides) * (1 + rough * math.sin(i * 2.7 + z * 60)), z + rough * 0.3 * r * math.sin(i * 2.3))) for i in range(sides)])
    for a, b in zip(rows, rows[1:]):
        for i in range(sides):
            j = (i + 1) % sides
            q = [a[0]] if len(a) == 1 else [a[i], a[j]]
            q += [b[0]] if len(b) == 1 else [b[j], b[i]]
            bm.faces.new(q)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return made(bm, name, tile, tint)


def cloth(w, d, name, nx=28, ny=28, height=lambda u, v: 0.0, thick=0.004, tile=0.35, place=None):
    """A piece of cloth or paper w by d with two sides and folds in it."""
    bm = bmesh.new()
    g = [[bm.verts.new(place(i / nx, j / ny) if place else ((i / nx - 0.5) * w, (j / ny - 0.5) * d, height(i / nx, j / ny))) for j in range(ny + 1)] for i in range(nx + 1)]
    uv = bm.loops.layers.uv.new("UVMap")
    col = bm.loops.layers.float_color.new("Color")
    for i in range(nx):
        for j in range(ny):
            f = bm.faces.new((g[i][j], g[i + 1][j], g[i + 1][j + 1], g[i][j + 1]))
            f.smooth = True
            for l, (a, b) in zip(f.loops, ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))):
                l[uv].uv = (a / nx * w / tile, b / ny * d / tile)
                edge = 0.8 if min(a, nx - a, b, ny - b) == 0 else 1.0
                s = edge * (0.95 + 0.05 * math.sin(a * 0.9 + b * 1.3))
                l[col] = (s, s, s, 1)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    me.materials.append(mat(name))
    o = bpy.data.objects.new("c", me)
    bpy.context.scene.collection.objects.link(o)
    m = o.modifiers.new("s", "SOLIDIFY")
    m.thickness, m.offset = thick, 0
    bpy.context.view_layer.update()
    out = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    bpy.data.objects.remove(o)
    return Bit(out)


# ---- what stands about ----
def line(clothes):
    out = []
    for s in (-1, 1):
        x = s * 1.42
        out += [rod((x, 0, -0.25), (x + 0.015 * s, 0, 2.02), 0.042, "KD_Timber", 0.034, bend=0.02),
                block((0.07, 0.46, 0.06), "KD_Timber", 0.008, grain=1).by(x, 0, 1.93),
                lathe([(0.001, 0.05), (0.12, 0.045), (0.17, 0.0), (0.19, -0.1)], "KD_Soil", 18, rough=0.09).by(x, 0, 0)]
        for k in (-1, 1):  # the prop against its pull, and the lashing of the rope
            out.append(rod((x - s * 0.02, k * 0.03, 1.55), (x - s * 0.02, k * 0.2, 1.91), 0.012, "KD_Timber", sides=8))
        out.append(part("CP_Line_Work", "").only(lambda c: False) if False else rod((x - 0.05, -0.045, 1.965), (x + 0.05, 0.045, 1.975), 0.012, "KD_Cord", sides=8, rings=3))
    return join(out + [clothes])


def table_dressed(base, *on):
    return join([base, *on])


def quern():
    """Two stones on a low stand: the upper one with its eye and its peg."""
    lower = lathe([(0.0, 0.0), (0.245, 0.0), (0.262, 0.012), (0.265, 0.07), (0.25, 0.085), (0.0, 0.09)], "KD_Granite", 40, 0.4, rough=0.012)
    upper = lathe([(0.0, 0.002), (0.235, 0.0), (0.25, 0.012), (0.248, 0.065), (0.225, 0.088), (0.075, 0.098), (0.055, 0.09), (0.045, 0.02), (0.0, 0.018)], "KD_StoneGrey", 40, 0.35, rough=0.015).by(0, 0, 0.092)
    grooves = [rod((0.09 * math.cos(a), 0.09 * math.sin(a), 0.188), (0.21 * math.cos(a + 0.3), 0.21 * math.sin(a + 0.3), 0.181), 0.0045, "KD_Granite", sides=6, rings=2, tint=0.55) for a in [TAU * i / 12 for i in range(12)]]
    peg = [rod((0.175, 0.02, 0.16), (0.18, 0.02, 0.33), 0.016, "KD_Ash", 0.019, rings=5), lathe([(0.03, 0), (0.031, 0.012), (0.02, 0.016)], "KD_IronWorn", 14).by(0.176, 0.02, 0.178)]
    grain = [Bit(b.me) for b in [lathe([(0.001, 0.02), (0.03, 0.012), (0.05, 0.0)], "KD_Sand", 14, 0.1, rough=0.12).by(0, 0, 0.115)]]
    spill = [lathe([(0.001, 0.014), (0.05, 0.01), (0.085, 0.0)], "KD_Cotton", 20, 0.15, rough=0.16).scale((1.5, 0.6, 1)).by(0.02, -0.285, 0.0)]
    return join([lower, upper, *grooves, *peg, *grain, *spill])


def hand_mill():
    legs, top = [], 0.66
    for sx in (-1, 1):
        for sy in (-1, 1):
            legs.append(rod((sx * 0.33, sy * 0.29, 0), (sx * 0.25, sy * 0.22, top - 0.03), 0.03, "KD_Timber", 0.034, bend=0.01))
        legs.append(block((0.045, 0.5, 0.05), "KD_Timber", 0.006, grain=1).by(sx * 0.3, 0, 0.2))
    legs.append(block((0.56, 0.05, 0.045), "KD_Timber", 0.006, grain=0).by(0, 0, 0.215))
    boards = [block((0.76, 0.165, 0.045), "KD_Timber", 0.006, grain=0, tint=(1.0, 0.9, 0.96, 0.86)[i], cuts=2).by(0, -0.2585 + 0.1725 * i, top + (0.0, 0.002, -0.001, 0.001)[i]) for i in range(4)]
    pins = [lathe([(0.007, 0), (0.007, 0.004), (0.0, 0.006)], "KD_Ash", 8, tint=0.6).by(sx * 0.3, -0.2585 + 0.1725 * i + d, top + 0.0225) for i in range(4) for sx in (-1, 1) for d in (-0.05, 0.05)]
    sack = part("CP_Mkt_Scale_Floor", "Flour").fit(z=0.42).at(-0.1, 0.02, 0.0).turn(Z, 30).at(0.02, 0.02, 0.238)
    bowl = part("CP_Food_Soup", "Bowl2").fit(x=0.17).at(-0.28, -0.24, top + 0.0225)
    return join([*legs, *boards, *pins, quern().by(0.03, 0.03, top + 0.0225), bowl])


def shear_bench():
    base = []
    for i in range(4):
        base.append(block((1.5, 0.14, 0.045), "KD_Timber", 0.007, grain=0, tint=(0.95, 0.85, 1.0, 0.9)[i], cuts=3).by(0, -0.2175 + 0.145 * i, 0.5 + 0.001 * i))
    for sx in (-1, 1):
        base.append(block((0.06, 0.6, 0.06), "KD_Timber", 0.007, grain=1).by(sx * 0.58, 0, 0.448))
        for sy in (-1, 1):
            base.append(rod((sx * 0.66, sy * 0.3, 0), (sx * 0.56, sy * 0.24, 0.42), 0.032, "KD_Timber", 0.036))
            base.append(lathe([(0.011, 0), (0.01, 0.006), (0.0, 0.008)], "KD_IronWorn", 10).by(sx * 0.58, sy * 0.15, 0.5225))
        base.append(block((0.04, 0.5, 0.045), "KD_Timber", 0.006, grain=1).by(sx * 0.62, 0, 0.17))
    heap = part("CP_We_Carder", "Fleece").fit(x=0.78, z=0.2).at(-0.16, 0.02, 0.522)
    more = part("CP_We_Carder", "Batt").fit(x=0.5, z=0.12).turn(Z, 74).at(0.45, 0.0, 0.522)
    basket = part("CP_Goods_Baskets", "LinenBin").fit(x=0.44).at(0.28, 0.0, 0.0)
    tuft = part("CP_We_Carder", "Fleece").fit(x=0.36, z=0.14).turn(Z, 40).at(0.28, 0.0, 0.14)
    return join([*base, heap, more, basket, tuft])


def beg_mat():
    def wave(u, v):
        fold = 0.012 * math.sin(u * 9 + v * 3) * math.sin(v * 7) + 0.006 * math.sin(u * 23 + 2)
        lift = 0.03 * max(0.0, u - 0.86) / 0.14 * math.sin(v * 9)
        return 0.014 + max(-0.008, fold) + max(0.0, lift)
    rug = cloth(0.88, 0.72, "KD_Wool", height=wave, thick=0.008)
    roll = part("CP_Dock_Trunks", "Rug").turn(Y, 90).fit(x=0.66).fit(x=0.66, y=0.17, z=0.15).at(0.03, 0.27, 0.02)
    bowl = part("CP_Tm_Offer_Bowls", "RiceBowl").fit(x=0.2).at(-0.24, -0.36, 0.018)
    coins = [part("CP_Trd_Musician", f"Coin{i}").at(-0.24 + 0.045 * math.cos(i * 1.7), -0.36 + 0.045 * math.sin(i * 1.7), 0.033 + 0.0022 * i) for i in range(5)]
    return join([rug, roll, bowl, *coins])


def chest():
    """Shut, as it is carried: 1.0 m from handle to handle."""
    body = part("CP_Tr_Trunk_Waiting", "", "Lid")
    lo, hi = body.box()
    body.scale((0.86 / (hi.x - lo.x), 0.5 / (hi.y - lo.y), 0.5 / (hi.z - lo.z))).at()
    for c in body.me.color_attributes[0].data:  # dark leather and walnut, not soot
        c.color = [min(1.0, v * 1.9) for v in c.color[:3]] + [1.0]
    swap = {"KD_HideDark": "KD_HideWorn", "KD_Walnut": "KD_Cherry"}
    for i, m in enumerate(body.me.materials):
        body.me.materials[i] = mat(swap.get(m.name.split(".")[0], m.name))
    grips = []
    for s in (-1, 1):
        ring = [Vector((s * (0.452 + 0.053 * math.sin(math.pi * k / 8)), 0.125 * math.cos(math.pi * k / 8), 0.3 - 0.035 * math.sin(math.pi * k / 8))) for k in range(9)]
        grips += [rod(a, b, 0.0085, "KD_Hide", sides=8, rings=2) for a, b in zip(ring, ring[1:])]
        grips += [block((0.016, 0.05, 0.05), "KD_Brass", 0.004, 0.2).by(s * 0.437, k * 0.125, 0.3) for k in (-1, 1)]
    return join([body, *grips]).turn(Z, 90)  # an end to each of the two who carry it


STAND = {
    "TP_WashLine": lambda: line(part("CP_Line_Sheets").fit(x=2.84, y=0.15, z=1.34).at(0, 0, 2.0, "top")),
    "TP_WashLineShirts": lambda: line(part("CP_Line_Shirts").fit(x=2.84, y=0.11, z=1.05).at(0, 0, 2.0, "top")),
    "TP_LampPost": lambda: join([part("CP_We_Lamp_Night_Watch", "", "Lantern").scale((1.3, 1.3, 1.55)).at()]),
    "TP_Loom": lambda: part("CP_We_Loom", drop=("Bench",)).at().turn(Z, 180),
    "TP_HandMill": hand_mill,
    "TP_ShearBench": shear_bench,
    "TP_DoughTable": lambda: part("CP_Fd_Dough_Trough", drop=("Lid",)).at(),
    "TP_ScaleTable": lambda: join([part("CP_Shp_Fabric", "").at(), part("CP_Mkt_Cashbox", drop=("Coin3", "Tally")).turn(Z, 90).at(0.12, 0.04, 0.0).scale(1.15).at(0.12, 0.04, 0.875),
                                  part("CP_Mkt_Scale_Floor", "Flour").fit(z=0.42).at(-0.52, 0.02, 0.875), part("CP_Food_Soup", "Bowl0").at(0.55, 0.12, 0.875), part("CP_Tab_Coins", "Purse").at(0.55, -0.17, 0.875)]),
    "TP_SoupStand": lambda: part("CP_Food_Soup", drop=("Ladle",)).at(),
    "TP_BarCounter": lambda: join([part("CP_Shp_Counter_Pay", "").fit(x=1.8, y=0.62, z=0.98).at(), part("CP_Ln2_Bar_Bottles", "Bottle20").at(-0.72, 0.16, 0.972), part("CP_Ln2_Bar_Bottles", "Bottle22").at(-0.58, 0.18, 0.972),
                                   part("CP_Ln2_Bar_Bottles", "Bottle21").at(-0.66, 0.05, 0.972), part("CP_Home_Water", "Pitcher").at(0.62, 0.12, 0.972), part("CP_Tav_Table_Drunk", "Mug0").at(0.3, 0.16, 0.972),
                                   part("CP_Tav_Table_Drunk", "Mug1").at(0.17, 0.19, 0.972), part("CP_Tav_Table_Drunk", "Mug2").at(0.05, 0.14, 0.972), part("CP_Ln2_Bar_Bottles", "BarMop").fit(x=0.24, z=0.05).at(-0.25, 0.16, 0.972)]),
    "TP_BegMat": beg_mat,
    "TP_Brazier": lambda: part("CP_Law_Guard_Brazier").fit(x=0.8).at(),
    "TP_Steps": lambda: part("CP_Dr_Steps_Wood").fit(x=0.98, y=0.78, z=0.48).at(),
    "TP_Bench": lambda: part("CP_St_Bench").at(),
    "TP_Chest": chest,
}


# ---- what is held: the origin is in the hand ----
def grip(bit, at, up="z"):
    """Moved so that `at` is the origin, then turned so that the model's up runs along x (out of the fist at the thumb)."""
    bit.by(-at[0], -at[1], -at[2])
    return bit.turn(Y, 90) if up == "z" else bit


def vessel(bit, handle):
    """A mug or a jug by its handle: upright along x, the vessel itself on the palm's side (z)."""
    lo, hi = bit.box()
    m = (lo + hi) / 2
    bit.by(-handle[0], -handle[1], -handle[2])
    a = math.atan2(m.y - handle[1], m.x - handle[0])
    bit.turn(Z, -math.degrees(a))  # the vessel towards +x
    return bit.go(Matrix(((0, 0, 1, 0), (0, 1, 0, 0), (1, 0, 0, 0), (0, 0, 0, 1)))).scale((1, -1, 1))


def scroll():
    w, h = 0.3, 0.36

    def sheet(u, v):
        a = (v - 0.5) * h
        return ((u - 0.5) * w, 0.012 * math.sin(v * math.pi) + 0.003 * math.sin(u * 11 + v * 5), a)
    page = cloth(w, h, "KD_Paper", 16, 24, thick=0.0012, tile=0.4, place=sheet)
    ends = []
    for s in (-1, 1):
        ends.append(rod((-w / 2 - 0.002, 0.0, s * (h / 2 + 0.011)), (w / 2 + 0.002, 0.0, s * (h / 2 + 0.011)), 0.014, "KD_Paper", rings=4, sides=18, wobble=0.05))
        ends.append(rod((-w / 2 - 0.035, 0.0, s * (h / 2 + 0.011)), (w / 2 + 0.035, 0.0, s * (h / 2 + 0.011)), 0.0075, "KD_Walnut", rings=3))
        for k in (-1, 1):
            ends.append(lathe([(0.0, -0.012), (0.011, -0.008), (0.014, 0.0), (0.011, 0.008), (0.0, 0.012)], "KD_Brass", 14, 0.1).turn(Y, 90).by(k * (w / 2 + 0.042), 0, s * (h / 2 + 0.011)))
    seal = lathe([(0.0, 0.006), (0.014, 0.005), (0.019, 0.0)], "KD_Wax", 16, 0.1, rough=0.1).turn(X, 90).by(0.09, -0.001, -0.14)
    # Lines of writing: thin strokes of ink, each word its own length.
    words, z = [], 0.13
    while z > -0.11:
        x = -0.115
        while x < 0.1:
            n = rng.uniform(0.012, 0.035)
            v = z / h + 0.5
            words.append(cloth(n, 0.0032, "KD_Coal", 4, 1, thick=0.0004, tile=0.1, place=lambda u, q, x=x, n=n, v=v, z=z: (x + n * u, 0.012 * math.sin(v * math.pi) + 0.003 * math.sin(((x + n * u) / w + 0.5) * 11 + v * 5) - 0.0011, z + (q - 0.5) * 0.0032 + 0.0008 * math.sin(u * 9 + x * 90))))
            x += n + 0.008
        z -= 0.017
    return join([page, *ends, seal, *words])


def heads():
    """The two open gazanias that were photographed from above for the scan, cut out along their petals: face up, 1 across."""
    import numpy as np
    part("flower_gazania")
    im = next(i for i in bpy.data.images if "gazania" in i.name and "diff" in i.name)
    w, h = im.size
    px = np.array(im.pixels[:], np.float32).reshape(h, w, 4)[:, :, :3].max(2)
    out = []
    for cx, cy, r in ((0.174, 0.184, 0.168), (0.507, 0.148, 0.132)):
        around, rings = 144, (0.0, 0.16, 0.3, 0.5, 0.7, 0.88, 1.0)
        reach = []
        for i in range(around):
            a = TAU * i / around
            line = [k / 60 * r for k in range(15, 61) if px[int((cy + k / 60 * r * math.sin(a)) * h) % h, int((cx + k / 60 * r * math.cos(a)) * w) % w] > 0.22]
            reach.append(max(line, default=0.3 * r) * 0.985)
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        col = bm.loops.layers.float_color.new("Color")
        rows = []
        for k, q in enumerate(rings):
            row = []
            for i in range(around if k else 1):
                a = TAU * i / around
                d = reach[i] * q if k else 0.0
                u = d / r
                lift = 0.055 * max(0.0, 1 - (u / 0.3) ** 2) + 0.16 * u * u - 0.05 * u ** 4 + 0.03 * u * math.sin(a * 11 + 1.3) + 0.022 * u * math.sin(a * 5)
                row.append((bm.verts.new((d * math.cos(a) / r / 2, d * math.sin(a) / r / 2, lift * 0.6)), (cx + d * math.cos(a), cy + d * math.sin(a))))
            rows.append(row)
        for a, b in zip(rows, rows[1:]):
            for i in range(around):
                n = (i + 1) % around
                q = [a[0], b[i], b[n]] if len(a) == 1 else [a[i], b[i], b[n], a[n]]
                f = bm.faces.new([v for v, _ in q])
                f.smooth = True
                for l, (_, t) in zip(f.loops, q):
                    l[uv].uv = t
                    l[col] = (1, 1, 1, 1)
        me = bpy.data.meshes.new("head")
        bm.to_mesh(me)
        me.materials.append(mat("flower_gazania"))
        cup = lathe([(0.0, -0.1), (0.05, -0.09), (0.1, -0.02), (0.11, 0.045)], "flower_gazania", 16)
        for l in cup.me.uv_layers[0].data:
            l.uv = (0.4 + (l.uv.x % 1) * 0.01, 0.52 + (l.uv.y % 1) * 0.01)
        out.append(join([Bit(me), cup]))
    return out, Vector((0.6, 0.672))


def posy():
    """Cut flowers in the fist: open gazanias on their stems, a spray of small blue ones between them."""
    flowers, green = heads()
    assert len(flowers) == 2, len(flowers)
    out = []
    for i in range(9):
        a, lean = i * 2.4, 0.16 * math.sqrt(i / 8.0) + 0.02
        top = Vector((math.cos(a) * 0.075 * math.sqrt(i / 8.0), math.sin(a) * 0.075 * math.sqrt(i / 8.0), 0.2 - 0.045 * i / 8 + 0.012 * math.sin(i * 5)))
        foot = Vector((-top.x * 0.22, -top.y * 0.22, -0.1 + 0.008 * (i % 3)))
        up = (top - Vector((top.x * 0.1, top.y * 0.1, 0.02))).normalized()
        out.append(flowers[i % len(flowers)].copy().turn(Z, 70 * i).scale(0.066 + 0.006 * (i % 3)).go(Z.rotation_difference(up).to_matrix().to_4x4()).by(*top))
        stem = rod(foot, top, 0.0024, "flower_gazania", 0.0018, sides=7, rings=5, bend=0.004)
        for l in stem.me.uv_layers[0].data:
            l.uv = (green.x + (l.uv.x % 1) * 0.006, green.y + (l.uv.y % 1) * 0.006)
        out.append(stem)
    for k in range(2):
        f = part("flower_heliophila", "small").at().turn(Z, 130 * k)
        size = 0.27 - 0.03 * k
        f.scale(size / f.box()[1].z)
        wide = max(v.co.xy.length for v in f.me.vertices)
        for v in f.me.vertices:
            s = (0.016 + 0.085 * min(1.0, max(0.0, v.co.z / size)) ** 1.3) / wide
            v.co.x *= s
            v.co.y *= s
        out.append(f.by(0, 0, -0.1))
    wrap = [rod((0.021 * math.cos(a), 0.021 * math.sin(a), -0.012), (0.023 * math.cos(a), 0.023 * math.sin(a), 0.016), 0.006, "KD_Linen", sides=6, rings=2) for a in [TAU * i / 12 for i in range(12)]]
    band = lathe([(0.024, -0.014), (0.0285, -0.01), (0.0285, 0.012), (0.024, 0.017)], "KD_Linen", 20, 0.1, rough=0.03)
    return join(out + wrap + [band]).turn(Y, 90)


def lamp_pole():
    pole = rod((-0.6, 0, 0), (1.3, 0, 0), 0.0165, "KD_Ash", 0.013, rings=16, bend=0.006)
    head = [rod((1.26, 0, 0), (1.34, 0, 0), 0.0195, "KD_Brass", 0.017, rings=3), rod((1.33, 0, 0), (1.42, 0, 0.0), 0.007, "KD_Brass", rings=3)]
    hook = [Vector((1.36 + 0.035 * math.cos(a), 0.0, -0.035 + 0.035 * math.sin(a))) for a in [math.pi / 2 - k * 0.5 for k in range(8)]]
    head += [rod(a, b, 0.0048, "KD_Brass", sides=8, rings=2) for a, b in zip(hook, hook[1:])]
    wick = lathe([(0.0, 0.0), (0.011, 0.004), (0.014, 0.03), (0.01, 0.055), (0.0, 0.07)], "KD_Cord", 12, 0.05, rough=0.12, tint=0.5).turn(Y, 90).by(1.405, 0, 0)
    foot = rod((-0.62, 0, 0), (-0.57, 0, 0), 0.019, "KD_IronWorn", rings=2)
    wraps = [lathe([(0.0165, -0.0035), (0.0205, 0.0), (0.0165, 0.0035)], "KD_HideWorn", 14, 0.1).turn(Y, 90).by(-0.1 + 0.0072 * i, 0, 0) for i in range(28)]
    return join([pole, *head, wick, foot, *wraps])


def yoke():
    beam = part("CP_Home_Water", "").fit(x=1.16).at(0, 0, 0.0, "middle")
    out = [beam]
    for s, name in ((-1, "OakPail"), (1, "TinPail")):
        pail = part("CP_Home_Water", name).scale(0.88).at(s * 0.52, 0, -0.27, "top")
        out += [pail, rod((s * 0.52, 0, -0.3), (s * 0.52, 0, 0.0), 0.0085, "KD_Cord", rings=6, bend=0.004)]
        water = lathe([(0.0, 0.0), (0.125, 0.0), (0.128, -0.004)], "KD_Liquid", 24, 0.2)
        lo, hi = pail.box()
        out.append(water.by(s * 0.52, (lo.y + hi.y) / 2, lo.z + 0.21))
    return join(out)


def head_basket():
    bowl = part("CP_Goods_Baskets", "LinenBin").fit(x=0.56, y=0.5).at()
    lo, hi = bowl.box()
    h = hi.z
    top = [part("CP_Fd_Dough_Trough", n).turn(Z, 40 * i).at(x, y, h * 0.55 + z) for i, (n, x, y, z) in enumerate((("LoafRound", -0.13, 0.05, 0.0), ("LoafSeed", 0.09, 0.1, 0.01), ("LoafDark", 0.0, -0.11, 0.0), ("LoafCross", 0.13, -0.06, 0.02), ("LoafSplit", -0.02, 0.02, 0.085)))]
    bed = part("CP_Ct_Costermonger", "WipingRag").turn(X, 90).fit(x=0.5, y=0.44, z=0.07).at(0, 0, h * 0.42)
    ring = lathe([(0.075, 0.0), (0.105, -0.012), (0.115, -0.03), (0.1, -0.045), (0.07, -0.04), (0.06, -0.02), (0.075, 0.0)], "KD_Linen", 26, 0.15, rough=0.05).by(0, 0, 0.005)
    return join([bowl, bed, *top, ring])


def tray():
    base = part("CP_Pa_Tray_Feast", "Salver1").at()
    mugs = [part("CP_Tav_Table_Drunk", f"Mug{k}").turn(Z, 90 * i + 30).at(0.1 * math.cos(1.57 * i), 0.1 * math.sin(1.57 * i), 0.02) for i, k in enumerate((1, 2, 4, 1))]
    return join([base, *mugs])


def crate():
    return part("CP_Kb_Trunk_Move", "TeaChest").fit(x=0.56, y=0.4, z=0.33).at(0, 0, 0, "middle")


def middle(bit):
    return bit.at(0, 0, 0, "middle")


HOLD = {
    "Pail": lambda: part("CP_Home_Water", "OakPail").scale(0.88).at(0, 0, 0.012, "top"),
    "WetCloth": lambda: part("CP_Dry_Rack_Fold", "Towel1").scale((1.0, 0.55, 0.9)).at(0, 0, 0.03, "top"),
    "WashCloth": lambda: part("CP_Food_Soup", "Rag").turn(X, 78).scale((1.5, 1.2, 1.2)).at(0, 0, 0.03, "top"),
    "JuggleBall": lambda: middle(part("CP_Home_Toys", "RagBall").fit(x=0.068, y=0.066, z=0.067)),
    "Flute": lambda: part("CP_Trd_Musician", "Whistle").turn(Z, 0).fit(x=0.64, y=0.022, z=0.022).at(0.25, 0, 0.0, "middle"),  # its mouth hole is the origin
    "HandBell": lambda: middle(part("CP_Tab_Medicine", "Bell").scale(1.5)).turn(Y, -90).by(0.055),
    "Scroll": scroll,
    "Apple": lambda: middle(part("CP_Pa_Tray_Feast", "AppleRed").scale(0.82)),
    "Posy": posy,
    "Spear": lambda: middle(part("KG_Adv_Spear_H", drop=("Sheath",))).turn(Y, 90),
    "LampPole": lamp_pole,
    "PaintBrush": lambda: middle(part("CP_Bar_Tar", "PitchBrush").scale(0.8)).turn(Y, -90).by(0.085),
    "Knife": lambda: middle(part("CP_Goods_Knives", "Blade6").scale(0.85)).turn(Y, 90).turn(Z, 180).by(0.065),
    "Shears": lambda: middle(part("CP_Shp_Fabric", "Shears")).turn(Z, 180).by(0.06),
    "HeadBasket": head_basket,
    "Yoke": yoke,
    "Crate": crate,
    "Tray": tray,
    "Lantern": lambda: part("CP_B2_Smuggler", "ShutterLamp").scale(0.86).at(0, 0, 0.012, "top"),
    "Purse": lambda: middle(part("CP_Tab_Coins", "Purse").scale(0.72)),
    "Loaf": lambda: middle(part("CP_Fd_Dough_Trough", "LoafRound").fit(x=0.21, y=0.15, z=0.095)),
    "Paper": lambda: middle(part("CP_Trd_Scribe", "Letter1").scale(0.85)).turn(Z, 90).by(0.1),
    "Jug": lambda: part("CP_Home_Water", "Pitcher").scale(0.9),
    "Rag": lambda: middle(part("CP_Trd_Shoeshine", "BuffingRag").scale((0.8, 0.8, 1.2))),
    "Bowl": lambda: part("CP_Food_Soup", "Bowl3").scale(0.85).at(),
    "Coin": lambda: middle(part("CP_Trd_Musician", "Coin3")).by(0.016),
    "Chest": lambda: chest().by(0, 0, -0.25),
    "Tankard": lambda: part("CP_Tav_Cask_Seats", "Tankard0"),
    "SoupLadle": lambda: middle(part("CP_Food_Soup", "Ladle")).turn(Z, 180).by(0.17, 0, -0.05),
}


def handle_of(bit):
    """Where a mug's or jug's handle is: the middle of what sticks out furthest from its body's axis."""
    vs = [v.co.copy() for v in bit.me.vertices]
    c = sum(vs, Vector()) / len(vs)
    for _ in range(12):  # the body's axis: most of it is round
        near = sorted(vs, key=lambda p: (p.xy - c.xy).length)[:int(len(vs) * 0.7)]
        c = sum(near, Vector()) / len(near)
    r = sorted((p.xy - c.xy).length for p in vs)
    far = [p for p in vs if (p.xy - c.xy).length > r[-1] * 0.93]
    return sum(far, Vector()) / len(far)


def finish(name, bit):
    me = bit.me
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.calc_area() < 1e-12], context="FACES_ONLY")
    bm.to_mesh(me)
    for c in list(me.color_attributes)[1:]:
        me.color_attributes.remove(c)
    if me.color_attributes:
        me.color_attributes.active_color_index = 0
        me.color_attributes.render_color_index = 0
    lo, hi = bit.box()
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, name + ".glb"), export_format="GLB", use_selection=True, export_image_format="NONE", export_apply=True,
                              export_vertex_color="ACTIVE", export_all_vertex_colors=False, export_tangents=False, export_animations=False)
    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    bpy.data.objects.remove(o)
    print("MADE", name, [round(v, 3) for v in lo], [round(v, 3) for v in hi], tris, sorted(m.name for m in me.materials))
    return {"lo": [round(v, 4) for v in lo], "hi": [round(v, 4) for v in hi], "tris": tris, "materials": sorted(m.name for m in me.materials)}


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, "props.json")
    report = json.load(open(path)) if os.path.exists(path) else {}
    for name, make in {**STAND, **{"Tool_Town" + k: v for k, v in HOLD.items()}}.items():
        if ONLY and name not in ONLY:
            continue
        bit = make()
        if name in ("Tool_TownJug", "Tool_TownTankard"):
            bit = vessel(bit, handle_of(bit))
        report[name] = finish(name, bit)
    with open(path, "w") as f:
        json.dump(report, f, indent=1)


main()
