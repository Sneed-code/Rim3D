"""The dressing and the old machines of the places to explore (docs/design/explore-sites.md "Dressing"), as game models.

  blender -b --factory-startup -P tools/site_pieces/build.py -- <Rim3D_Codex folder> <out folder> [<sheets folder>]

Reads tools/site_pieces/atlas.py's two sheets, and the game's own ServerRack and GrowthVat models, and writes <out>/<Name>/
<Name>.glb for tools/codex_prep.py:
  SX_EdgeDirt, CornerDirt, Puddle, Stain, Crack, Leak   flat see-through marks, all on the sheet SX_Stains
  SX_Grit, Plaster, TileShards, Papers, Leaves, Cable, GlassShards   small solid litter, all on the sheet SX_Litter
  SX_RackOpen, SX_RackGutted, SX_VatDry   the game's rack and vat after years of neglect, on those models' own textures
A piece's back is at Blender +Y: against the wall, with y = 0 the wall's face. Always the same models.
"""
import math
import os
import random
import sys

import bpy  # first: it brings bmesh
import bmesh
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from places import LITTER, STAINS  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
CODEX, OUT = ARGS[0], ARGS[1]
SHEETS = ARGS[2] if len(ARGS) > 2 else None
R = random.Random(80)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


CARRIED = set()  # the sheets some model already brought along


def shard_glass():
    """Broken glass needs no picture: a pale green that is mostly see-through."""
    m = bpy.data.materials.new("SX_ShardGlass")
    m.use_nodes = True
    p = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    p.inputs["Base Color"].default_value = (0.2, 0.3, 0.26, 1)
    p.inputs["Alpha"].default_value = 0.4
    p.inputs["Roughness"].default_value = 0.06
    m.surface_render_method = "BLENDED"
    return m


def sheet_material(name, blend=False):
    """A material of one sheet. Only the first model that uses a sheet carries its pictures (codex_prep writes a shared
    slot's pictures once, from the first model in assets/codex_art.json that has them): 40 MB in one file, not in 18."""
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    if m.get("made"):
        return m
    m["made"] = 1
    m.use_nodes = True
    t = m.node_tree
    p = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
    if name in CARRIED:
        if blend:
            p.inputs["Alpha"].default_value = 0.5
            m.surface_render_method = "BLENDED"
        return m
    CARRIED.add(name)

    def picture(part, data):
        n = t.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(os.path.join(SHEETS, f"T_{name}_{part}.png"), check_existing=True)
        if data:
            n.image.colorspace_settings.name = "Non-Color"
        return n

    c = picture("BaseColor", False)
    t.links.new(c.outputs[0], p.inputs["Base Color"])
    if blend:
        t.links.new(c.outputs[1], p.inputs["Alpha"])
        m.surface_render_method = "BLENDED"
    o = t.nodes.new("ShaderNodeSeparateColor")
    t.links.new(picture("ORM", True).outputs[0], o.inputs[0])
    t.links.new(o.outputs[1], p.inputs["Roughness"])
    t.links.new(o.outputs[2], p.inputs["Metallic"])
    nm = t.nodes.new("ShaderNodeNormalMap")
    t.links.new(picture("Normal", True).outputs[0], nm.inputs["Color"])
    t.links.new(nm.outputs[0], p.inputs["Normal"])
    return m


class Piece:
    """A mesh being put together, each face with its place on a sheet."""

    def __init__(self, material):
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.new("UV0")
        self.mat = material

    def face(self, points, uvs, smooth=False):
        f = self.bm.faces.new([self.bm.verts.new(p) for p in points])
        for l, uv in zip(f.loops, uvs):
            l[self.uv].uv = uv
        f.smooth = smooth
        return f

    def object(self, name):
        bmesh.ops.triangulate(self.bm, faces=self.bm.faces[:])
        me = bpy.data.meshes.new(name)
        self.bm.to_mesh(me)
        self.bm.free()
        me.materials.append(self.mat)
        o = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(o)
        return o


def litter_uv(key, u, v, pad=0.03):
    x, y = LITTER[key]
    return ((x + pad + u * (1 - 2 * pad)) / 4, 1 - (y + pad + (1 - v) * (1 - 2 * pad)) / 4)


def export(name):
    d = os.path.join(OUT, name)
    os.makedirs(d, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    tris = 0
    for o in bpy.data.objects:
        if o.type == "MESH":
            o.data.calc_loop_triangles()
            tris += len(o.data.loop_triangles)
    bpy.ops.export_scene.gltf(filepath=os.path.join(d, f"{name}.glb"), export_format="GLB", export_image_format="AUTO", export_animations=False)
    print("PIECE", name, tris, "triangles", flush=True)


# ---- flat marks ----
def flat(key):
    reset()
    kind = key.split("_")[0]
    cx, cy, half = STAINS[key]
    e = 0.004
    u0, u1, v1 = (cx + e) / 4, (cx + 1 - e) / 4, 1 - (cy + e + (0.5 if half == "bottom" else 0)) / 4
    v0 = 1 - (cy + (0.5 if half else 1) + (0.5 if half == "bottom" else 0) - e) / 4
    p = Piece(sheet_material("SX_Stains", True))
    if kind == "EdgeDirt":
        box = (-0.62, -0.62, 0.62, 0.0)
    elif kind == "CornerDirt":  # its corner at 0, 0: walls at Blender +Y and -X, which the game's import and turn make north and east
        box = (0.0, -1.0, 1.0, 0.0)
        u0, u1 = u1, u0
    elif kind == "Leak":  # on a wall that faces -Y, its top edge at 0
        p.face([(-0.45, -0.02, -1.5), (0.45, -0.02, -1.5), (0.45, -0.02, 0), (-0.45, -0.02, 0)], [(u0, v0), (u1, v0), (u1, v1), (u0, v1)])
        p.object(f"SX_{key}")
        return export(f"SX_{key}")
    else:
        s = {"Puddle": 0.75, "Stain": 0.6, "Crack": 0.8}[kind]
        box = (-s, -s, s, s)
    z = {"Crack": 0.002, "Stain": 0.003, "EdgeDirt": 0.004, "CornerDirt": 0.005, "Puddle": 0.006}[kind]
    x0, y0, x1, y1 = box
    p.face([(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], [(u0, v0), (u1, v0), (u1, v1), (u0, v1)])
    p.object(f"SX_{key}")
    export(f"SX_{key}")


# ---- litter ----
def stone(p, at, size, key, flatness=0.6, points=11, r=R):
    """A broken lump: the hull of a few points."""
    bm = bmesh.new()
    for _ in range(points):
        a, z = r.uniform(0, 2 * math.pi), r.uniform(-1, 1)
        q = math.sqrt(1 - z * z)
        bm.verts.new(Vector((math.cos(a) * q, math.sin(a) * q * r.uniform(0.7, 1), z * flatness)) * size * r.uniform(0.75, 1.1))
    bmesh.ops.convex_hull(bm, input=bm.verts[:])
    low = min((v.co.z for v in bm.verts if v.link_faces), default=0)
    turn = Matrix.Rotation(r.uniform(0, 6.28), 3, "Z")
    ou, ov = r.uniform(0.2, 0.8), r.uniform(0.2, 0.8)
    scale = min(1.6, 0.4 / 0.05)
    for f in bm.faces:
        n = f.normal
        a, b = (0, 1) if abs(n.z) > 0.6 else ((1, 2) if abs(n.x) > abs(n.y) else (0, 2))
        pts = [turn @ v.co + Vector((at[0], at[1], at[2] - low * 0.85)) for v in f.verts]
        p.face(pts, [litter_uv(key, min(1, max(0, ou + v.co[a] * scale)), min(1, max(0, ov + v.co[b] * scale))) for v in f.verts])
    bm.free()


def grit(letter):
    """Crumbs swept up against a wall by years of draught: big ones few, small ones many."""
    reset()
    r = random.Random("grit" + letter)
    p = Piece(sheet_material("SX_Litter"))
    for _ in range(46):
        big = r.random() ** 4
        size = 0.004 + 0.022 * big
        y = -abs(r.gauss(0, 0.13)) - size
        stone(p, (r.gauss(0, 0.24), max(y, -0.5), 0), size, r.choice(("concrete", "concrete", "plaster", "paint", "tileback")), 0.55, 8, r)
    p.object(f"SX_Grit_{letter}")
    export(f"SX_Grit_{letter}")


def plaster(letter):
    """What came off the wall above: slabs with paint on one face, and crumbs."""
    reset()
    r = random.Random("plaster" + letter)
    p = Piece(sheet_material("SX_Litter"))
    for i in range(8):
        slab(p, (r.gauss(0, 0.22), -abs(r.gauss(0.05, 0.14)) - 0.05, 0.002 + 0.008 * (i % 3)), r.uniform(0.04, 0.13), r.uniform(0.008, 0.016), "paint", "plaster", r, r.uniform(-0.25, 0.25))
    for _ in range(26):
        stone(p, (r.gauss(0, 0.26), -abs(r.gauss(0, 0.17)) - 0.01, 0), 0.004 + 0.02 * r.random() ** 3, "plaster", 0.6, 8, r)
    p.object(f"SX_Plaster_{letter}")
    export(f"SX_Plaster_{letter}")


def slab(p, at, size, thick, top, side, r, tilt=0.0):
    """A flat broken piece with a jagged outline."""
    n = r.randrange(5, 9)
    base = r.uniform(0, 6.28)
    ring = []
    for i in range(n):
        a = base + (i + r.uniform(-0.3, 0.3)) / n * 2 * math.pi
        ring.append(Vector((math.cos(a), math.sin(a), 0)) * size * r.uniform(0.55, 1.05))
    turn = Matrix.Rotation(tilt, 3, Vector((r.uniform(-1, 1), r.uniform(-1, 1), 0.01)).normalized())
    lift = max(0.0, -min((turn @ q).z for q in ring))
    move = Vector(at) + Vector((0, 0, lift))
    lo = [turn @ q + move for q in ring]
    hi = [turn @ (q * 0.97 + Vector((0, 0, thick))) + move for q in ring]
    ou, ov = r.uniform(0.3, 0.7), r.uniform(0.3, 0.7)
    clamp = lambda t: min(1, max(0, t))
    p.face(hi, [litter_uv(top, clamp(ou + q.x * 3.0), clamp(ov + q.y * 3.0)) for q in ring])
    for i in range(n):
        j = (i + 1) % n
        t = i / n * 0.8
        p.face([lo[i], lo[j], hi[j], hi[i]], [litter_uv(side, t, 0.4), litter_uv(side, t + 0.12, 0.4), litter_uv(side, t + 0.12, 0.44), litter_uv(side, t, 0.44)])


def shards(letter):
    """A floor tile that came up and broke."""
    reset()
    r = random.Random("tile" + letter)
    p = Piece(sheet_material("SX_Litter"))
    for i in range(9):
        a, d = r.uniform(0, 6.28), 0.28 * math.sqrt(r.random())
        slab(p, (math.cos(a) * d, math.sin(a) * d, 0.001 + 0.004 * (i % 3)), r.uniform(0.03, 0.1), 0.009, r.choice(("tile", "tile2")), "tileback", r, r.choice((0, 0, r.uniform(-0.3, 0.3))))
    for _ in range(24):
        a, d = r.uniform(0, 6.28), 0.4 * math.sqrt(r.random())
        stone(p, (math.cos(a) * d, math.sin(a) * d, 0), 0.003 + 0.011 * r.random() ** 2, r.choice(("tile", "tileback", "tileback")), 0.5, 7, r)
    p.object(f"SX_TileShards_{letter}")
    export(f"SX_TileShards_{letter}")


def papers(letter):
    reset()
    r = random.Random("paper" + letter)
    p = Piece(sheet_material("SX_Litter"))
    for i in range({"A": 4, "B": 3, "C": 6}[letter]):
        at = Vector((r.gauss(0, 0.2), r.gauss(0, 0.2), 0.003 + 0.003 * i))
        turn = Matrix.Rotation(r.uniform(0, 6.28), 3, "Z")
        curl, warp, ph = r.uniform(0.0, 0.05), r.uniform(0.002, 0.008), r.uniform(0, 6)
        corner = r.choice(((1, 1), (-1, 1), (1, -1), (-1, -1)))
        key = r.choice(("form", "chart", "notes", "list"))
        nx, ny = 6, 8

        def point(i, j):
            x, y = i / nx * 2 - 1, j / ny * 2 - 1
            c = max(0.0, x * corner[0] + y * corner[1] - 0.75)
            return turn @ Vector((x * 0.105, y * 0.148, curl * c * c + warp * (1 + math.sin(3 * x + 2.2 * y + ph)))) + at
        for i2 in range(nx):
            for j2 in range(ny):
                q = ((i2, j2), (i2 + 1, j2), (i2 + 1, j2 + 1), (i2, j2 + 1))
                p.face([point(*c) for c in q], [litter_uv(key, c[0] / nx, c[1] / ny, 0.02) for c in q], True)
                back = tuple(reversed(q))
                p.face([point(*c) - Vector((0, 0, 0.0004)) for c in back], [litter_uv("list", c[0] / nx, c[1] / ny, 0.02) for c in back], True)
    bmesh.ops.remove_doubles(p.bm, verts=p.bm.verts, dist=0.0001)
    p.object(f"SX_Papers_{letter}")
    export(f"SX_Papers_{letter}")


def leaves(letter):
    """Blown in and lying against the wall."""
    reset()
    r = random.Random("leaf" + letter)
    p = Piece(sheet_material("SX_Litter"))
    for i in range(34 if letter == "A" else 22):
        long, wide = r.uniform(0.06, 0.15), r.uniform(0.3, 0.5)
        at = Vector((r.gauss(0, 0.26), -abs(r.gauss(0, 0.19)) - 0.03, 0.004 + 0.012 * r.random()))
        turn = Matrix.Rotation(r.uniform(0, 6.28), 3, "Z") @ Matrix.Rotation(r.uniform(-0.35, 0.35), 3, "X") @ Matrix.Rotation(r.uniform(-0.25, 0.25), 3, "Y")
        cup, bend = r.uniform(0.1, 0.7), r.uniform(-0.5, 0.9)
        key = r.choice(("leaf", "leaf", "leaf2", "leaf3"))
        n = 6
        rows = []
        for k in range(n + 1):
            t = k / n
            half = wide * 0.5 * math.sin(math.pi * t ** 0.8) ** 0.8 + 0.01
            z = bend * (t - 0.5) ** 2
            rows.append([(turn @ (Vector((t - 0.5, s * half, z + cup * half * abs(s) * 0.8)) * long) + at, litter_uv(key, t, 0.5 + 0.5 * s * half / (wide * 0.5 + 0.01))) for s in (-1, 0, 1)])
        low = min(c[0].z for row in rows for c in row)
        for row in rows:
            for c in row:
                c[0].z -= low - 0.002
        for a, b in zip(rows, rows[1:]):
            for s in (0, 1):
                q = (a[s], b[s], b[s + 1], a[s + 1])
                p.face([c[0] for c in q], [c[1] for c in q], True)
                p.face([c[0] - Vector((0, 0, 0.0004)) for c in reversed(q)], [c[1] for c in reversed(q)], True)
    p.object(f"SX_Leaves_{letter}")
    export(f"SX_Leaves_{letter}")


def tube(p, points, rad, uv_of, seg=7):
    """A cable through the points (Catmull-Rom)."""
    path = []
    pts = [points[0]] + list(points) + [points[-1]]
    for a, b, c, d in zip(pts, pts[1:], pts[2:], pts[3:]):
        for k in range(7):
            t = k / 7
            path.append(0.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    path.append(points[-1])
    rings, side = [], None
    for i, c in enumerate(path):
        along = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
        side = (side - along * side.dot(along)).normalized() if side else along.orthogonal().normalized()
        up = along.cross(side)
        rings.append([c + (side * math.cos(2 * math.pi * k / seg) + up * math.sin(2 * math.pi * k / seg)) * rad for k in range(seg)])
    for i, (a, b) in enumerate(zip(rings, rings[1:])):
        for k in range(seg):
            j = (k + 1) % seg
            p.face([a[k], a[j], b[j], b[k]], [uv_of(i / len(rings), k / seg), uv_of(i / len(rings), (k + 1) / seg), uv_of((i + 1) / len(rings), (k + 1) / seg), uv_of((i + 1) / len(rings), k / seg)], True)
    p.face(list(reversed(rings[0])), [uv_of(0, 0.5)] * seg)
    p.face(rings[-1], [uv_of(1, 0.5)] * seg)


def cable(letter):
    """Come out of the machine behind it and left on the floor in loops."""
    reset()
    r = random.Random("cable" + letter)
    p = Piece(sheet_material("SX_Litter"))
    for i in range(3 if letter == "A" else 2):
        rad = r.choice((0.006, 0.009, 0.013))
        at = Vector((r.uniform(-0.15, 0.15), 0.18, 0.12 + 0.1 * r.random()))
        pts = [at, Vector((at.x, 0.1, 0.05))]
        a = -math.pi / 2 + r.uniform(-0.5, 0.5)
        c = Vector((at.x, 0.03, rad + 0.002))
        spin = r.choice((-1, 1)) * r.uniform(0.5, 0.95)
        for k in range(9):
            pts.append(c.copy())
            a += spin * r.uniform(0.5, 1.2)
            c = c + Vector((math.cos(a), math.sin(a), 0)) * 0.12
            c.y = min(c.y, 0.06)
            c.z = rad + 0.002 + i * 0.012 + (0.01 if k % 3 == 0 else 0)
        tube(p, pts, rad, lambda t, k: litter_uv("cable", (t * 5) % 1, k))
        end = pts[-1]
        stone(p, (end.x, end.y, 0), rad * 2.2, "steel", 0.7, 9, r)
    bmesh.ops.remove_doubles(p.bm, verts=p.bm.verts, dist=0.00005)
    p.object(f"SX_Cable_{letter}")
    export(f"SX_Cable_{letter}")


def glass_shards(letter):
    reset()
    r = random.Random("glass" + letter)
    p = Piece(shard_glass())
    for i in range(38):
        a, d = r.uniform(0, 6.28), 0.42 * r.random() ** 0.7
        size = 0.008 + 0.085 * r.random() ** 3
        slab(p, (math.cos(a) * d, math.sin(a) * d, 0.001 + 0.002 * (i % 4)), size, 0.005, "glass", "glass", r, r.uniform(-0.2, 0.2))
    p.object(f"SX_GlassShards_{letter}")
    export(f"SX_GlassShards_{letter}")


# ---- the old machines ----
def load(name, slots):
    """One of the game's models, its materials given the names their textures already have in the game (codex_prep's slots)."""
    reset()
    bpy.ops.import_scene.gltf(filepath=os.path.join(CODEX, name, f"{name}.glb"))
    for m in bpy.data.materials:
        for part, slot in slots.items():
            if part in m.name:
                m.name = slot
    out = {}
    for o in list(bpy.data.objects):
        if o.type == "MESH":
            w = o.matrix_world.copy()
            o.parent = None
            o.matrix_world = w
            out[o.name] = o
    return out


def islands(o):
    """The connected pieces of a mesh: lists of face numbers with their box in the world."""
    bm = bmesh.new()
    bm.from_mesh(o.data)
    weld = {}
    for v in bm.verts:
        weld.setdefault(tuple(round(c, 4) for c in v.co), []).append(v)
    twin = {v.index: g for g in weld.values() for v in g}
    seen, out = set(), []
    for f in bm.faces:
        if f.index in seen:
            continue
        seen.add(f.index)
        stack, mine = [f], []
        while stack:
            a = stack.pop()
            mine.append(a.index)
            for v in a.verts:
                for w in twin[v.index]:
                    for b in w.link_faces:
                        if b.index not in seen:
                            seen.add(b.index)
                            stack.append(b)
        pts = [o.matrix_world @ v.co for i in mine for v in bm.faces[i].verts] if bm.faces.ensure_lookup_table() is None else []
        out.append((mine, Vector([min(q[k] for q in pts) for k in range(3)]), Vector([max(q[k] for q in pts) for k in range(3)])))
    bm.free()
    return out


def remove_faces(o, faces):
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.faces[i] for i in faces], context="FACES")
    bm.to_mesh(o.data)
    bm.free()


def shift_faces(o, faces, by):
    move = o.matrix_world.to_3x3().inverted() @ Vector(by)
    for i in {v for f in faces for v in o.data.polygons[f].vertices}:
        o.data.vertices[i].co += move


def strip_images():
    """These draw with the textures of the model they came from; nothing of their own goes with them."""
    for m in bpy.data.materials:
        if m.use_nodes:
            for n in [n for n in m.node_tree.nodes if n.type == "TEX_IMAGE"]:
                m.node_tree.nodes.remove(n)


if __name__ == "__main__":
    if SHEETS:
        for k in STAINS:
            flat(k)
        for l in "ABC":
            grit(l)
            shards(l)
            papers(l)
        for l in "AB":
            plaster(l)
            leaves(l)
            cable(l)
        glass_shards("A")
    from furniture import furniture
    from machines import machines
    if SHEETS:
        furniture(sys.modules[__name__])
    machines(sys.modules[__name__])
