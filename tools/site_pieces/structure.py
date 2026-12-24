"""The building parts ST_* (docs/design/structure-kit.md): pipes, beams, ceilings, tube lamps, kick plates and a ship's skin.

  blender -b --factory-startup -P tools/site_pieces/structure.py -- <out folder> <sheets folder>

Every piece covers one metre and is laid by the rules in data/defs/Rules/SiteDressRules.json (the lamps by SiteKinds). In
metres, z = 0 the floor, z = 3 the ceiling. A piece on a wall has the wall's face at y = 0 and stands out towards -Y, never
more than 0.37 m, so it stays inside the wall's own cell. Left and right (_L, _R) are as one looks at the wall. Pieces over
the roof are centred on their cell. All draw with the tiling sheets of structure_sheets.py. Always the same models.
"""
import math
import os
import random
import sys

import bpy  # first: it brings bmesh
import bmesh
from mathutils import Matrix, Vector

if __name__ == "__main__":
    ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    sys.argv = [sys.argv[0], "--", "none", ARGS[0], ARGS[1]]
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build as B  # noqa: E402
from places import SHEETS  # noqa: E402

CONCRETE, GREEN, BLUE, RUST, PLATE, STONE, TILE, HULL = ("ST_Concrete", "ST_Green", "ST_Blue", "ST_Rust", "ST_Plate", "ST_Stone", "ST_Tile", "ST_Hull")
CABLE = "SX_Litter"
REACH = 0.875  # from a wall's face to the middle of the cell before it


def glow_material(name, colour):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t = m.node_tree
    p = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
    im = bpy.data.images.new(f"T_{name}", 16, 16)
    im.pixels = [c for _ in range(256) for c in (*colour, 1.0)]
    im.pack()
    n = t.nodes.new("ShaderNodeTexImage")
    n.image = im
    t.links.new(n.outputs[0], p.inputs["Base Color"])
    t.links.new(n.outputs[0], p.inputs["Emission Color"])
    p.inputs["Emission Strength"].default_value = 1.0
    return m


class Kit:
    """One piece being put together, in parts of several sheets, each face laid on its sheet in metres."""

    def __init__(self, name, shift=0):
        B.reset()
        self.name = name
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.new("UV0")
        self.slots = []
        self.r = random.Random(name)
        self.shift = (0.37 * shift, 0.61 * shift)  # pieces that lie side by side start elsewhere on the sheet

    def slot(self, sheet):
        if sheet not in self.slots:
            self.slots.append(sheet)
        return self.slots.index(sheet)

    def lay(self, faces, sheet, turn=False):
        """Lays faces on their sheet from the side they look to."""
        size = SHEETS.get(sheet, (1.0, 0))[0]
        s = self.slot(sheet)
        for f in faces:
            f.material_index = s
            f.normal_update()
            n = f.normal
            for l in f.loops:
                p = l.vert.co
                a, b = (p.x, p.y) if abs(n.z) > 0.7 else ((p.x, p.z) if abs(n.y) >= abs(n.x) else (p.y, p.z))
                if turn:
                    a, b = b, a
                if sheet == CABLE:
                    l[self.uv].uv = B.litter_uv("cable", (a * 2) % 1, (b * 2) % 1)
                else:
                    l[self.uv].uv = (a / size + self.shift[0], b / size + self.shift[1])

    def box(self, lo, hi, sheet, bevel=0.004, turn=None, at=None):
        """A box, its edges broken; `turn` a matrix about `at`."""
        bm = bmesh.new()
        lo, hi = Vector(lo), Vector(hi)
        bmesh.ops.create_cube(bm, size=1.0, matrix=Matrix.Translation((lo + hi) / 2) @ Matrix.Diagonal((*(hi - lo), 1)))
        if bevel:
            bmesh.ops.bevel(bm, geom=bm.edges[:], offset=min(bevel, min(hi - lo) * 0.3), segments=1, affect="EDGES")
        if turn is not None:
            at = Vector(at if at is not None else (lo + hi) / 2)
            bmesh.ops.transform(bm, matrix=Matrix.Translation(at) @ turn.to_4x4() @ Matrix.Translation(-at), verts=bm.verts)
        return self.take(bm, sheet)

    def take(self, bm, sheet, smooth=False):
        verts = {v: self.bm.verts.new(v.co) for v in bm.verts}
        faces = []
        for f in bm.faces:
            g = self.bm.faces.new([verts[v] for v in f.verts])
            g.smooth = smooth
            faces.append(g)
        bm.free()
        self.lay(faces, sheet)
        return faces

    def tube(self, points, rad, sheet, seg=12, caps=False):
        """A pipe through the points; the sheet runs round it and along it."""
        size = SHEETS.get(sheet, (1.0, 0))[0]
        s = self.slot(sheet)
        pts = [Vector(p) for p in points]
        rings, far, side = [], 0.0, None
        for i, c in enumerate(pts):
            along = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
            side = (side - along * side.dot(along)).normalized() if side else along.orthogonal().normalized()
            up = along.cross(side)
            far += (c - pts[i - 1]).length if i else 0
            rings.append((far, [self.bm.verts.new(c + (side * math.cos(2 * math.pi * k / seg) + up * math.sin(2 * math.pi * k / seg)) * rad) for k in range(seg)]))

        def uv(d, k):
            if sheet == CABLE:
                return B.litter_uv("cable", (d * 1.5) % 1, k / seg)
            return ((2 * math.pi * rad * k / seg) / size + self.shift[0], (d + pts[0].x) / size + self.shift[1])
        for (da, a), (db, b) in zip(rings, rings[1:]):
            for k in range(seg):
                j = (k + 1) % seg
                f = self.bm.faces.new((a[k], a[j], b[j], b[k]))
                f.smooth, f.material_index = True, s
                for l, q in zip(f.loops, (uv(da, k), uv(da, k + 1), uv(db, k + 1), uv(db, k))):
                    l[self.uv].uv = q
        if caps:
            self.lay([self.bm.faces.new(list(reversed(rings[0][1]))), self.bm.faces.new(rings[-1][1])], sheet)

    def disc(self, at, way, rad, thick, sheet, seg=16):
        w = Vector(way).normalized()
        self.tube([Vector(at) - w * thick / 2, Vector(at) + w * thick / 2], rad, sheet, seg, True)

    def bolt(self, at, way, rad=0.009, sheet=PLATE):
        w = Vector(way).normalized()
        a = Vector(at)
        side = w.orthogonal().normalized()
        up = w.cross(side)
        low = [self.bm.verts.new(a + (side * math.cos(math.pi / 3 * k) + up * math.sin(math.pi / 3 * k)) * rad) for k in range(6)]
        top = [self.bm.verts.new(a + w * rad * 0.65 + (side * math.cos(math.pi / 3 * k) + up * math.sin(math.pi / 3 * k)) * rad * 0.7) for k in range(6)]
        fs = [self.bm.faces.new((low[k], low[(k + 1) % 6], top[(k + 1) % 6], top[k])) for k in range(6)] + [self.bm.faces.new(top)]
        self.lay(fs, sheet)

    def poly(self, points, sheet, smooth=False):
        f = self.bm.faces.new([self.bm.verts.new(p) for p in points])
        f.smooth = smooth
        self.lay([f], sheet)
        return f

    def plate(self, points, thick, sheet):
        """A flat plate with that outline, `thick` towards its normal and back."""
        pts = [Vector(p) for p in points]
        n = (pts[1] - pts[0]).cross(pts[2] - pts[0]).normalized() * thick / 2
        self.poly([p + n for p in pts], sheet)
        self.poly([p - n for p in reversed(pts)], sheet)
        for a, b in zip(pts, pts[1:] + pts[:1]):
            self.poly([a - n, b - n, b + n, a + n], sheet)

    def done(self, mirror=None):
        """Writes the piece; with `mirror` a second one, left for right."""
        for name, flip in ((self.name, False), (mirror, True)):
            if name is None:
                continue
            bm = self.bm.copy()
            if flip:
                for v in bm.verts:
                    v.co.x = -v.co.x
                bmesh.ops.reverse_faces(bm, faces=bm.faces[:])
            bmesh.ops.triangulate(bm, faces=bm.faces[:])
            me = bpy.data.meshes.new(name)
            bm.to_mesh(me)
            bm.free()
            for s in self.slots:
                me.materials.append(glow_material(s, (0.80, 0.95, 0.90)) if s.endswith("_Glow") else B.sheet_material(s))
            for o in list(bpy.data.objects):
                bpy.data.objects.remove(o)
            bpy.context.scene.collection.objects.link(bpy.data.objects.new(name, me))
            B.export(name)
        self.bm.free()


# ---- pipes along a wall, 2.2 m up and higher ----
def elbow(a, b, c, rad, n=6):
    """From a round the corner b to c."""
    a, b, c = Vector(a), Vector(b), Vector(c)
    u, v = (a - b).normalized(), (c - b).normalized()
    out = [a]
    for i in range(n + 1):
        t = math.pi / 2 * i / n
        out.append(b + u * rad * (1 - math.sin(t)) + v * rad * (1 - math.cos(t)))
    return out + [c]


def collar(k, x, y, z, rad, sheet, bolts=6):
    """Two flanges bolted together."""
    for s in (-1, 1):
        k.disc((x + s * 0.011, y, z), (1, 0, 0), rad * 1.55, 0.02, sheet, 16)
        for i in range(bolts):
            t = 2 * math.pi * (i + 0.5) / bolts
            k.bolt((x + s * 0.021, y + math.cos(t) * rad * 1.29, z + math.sin(t) * rad * 1.29), (s, 0, 0), 0.007)


def clamp(k, x, y, z, rad, sheet):
    """A strap round a pipe, held to the strut at y = -0.045."""
    pts = [(x, -0.045, z + rad + 0.006)] + [(x, y - math.sin(t) * (rad + 0.004), z + math.cos(t) * (rad + 0.004)) for t in [math.pi * i / 8 for i in range(9)]] + [(x, -0.045, z - rad - 0.006)]
    for a, b in zip(pts, pts[1:]):
        k.plate([(x - 0.014, a[1], a[2]), (x + 0.014, a[1], a[2]), (x + 0.014, b[1], b[2]), (x - 0.014, b[1], b[2])], 0.005, sheet)


def strut(k, x, z0, z1, sheet=PLATE):
    k.box((x - 0.021, -0.045, z0), (x + 0.021, 0.0, z1), sheet, 0.003)
    for z in (z0 + 0.03, z1 - 0.03):
        k.bolt((x, -0.045, z), (0, -1, 0), 0.01)


HEAVY = ((0.075, -0.2, 2.52, RUST), (0.05, -0.17, 2.345, GREEN), (0.02, -0.11, 2.245, PLATE))
CLEAN = ((0.055, -0.17, 2.56, HULL), (0.032, -0.13, 2.435, PLATE))


def straight(k, pipes, x0=-0.5, x1=0.5):
    for rad, y, z, sheet in pipes:
        k.tube([(x0 + (x1 - x0) * i / 4, y, z) for i in range(5)], rad, sheet, 16 if rad > 0.04 else 10)


def pipe_end(k, pipes, cut):
    """The left end: every pipe turns into the wall through a plate of its own."""
    for i, (rad, y, z, sheet) in enumerate(pipes):
        x = cut + 0.13 * i
        k.tube(elbow((0.5, y, z), (x, y, z), (x, 0.0, z), min(rad * 1.7, -y - 0.01)), rad, sheet, 16 if rad > 0.04 else 10)
        k.disc((x, -0.006, z), (0, 1, 0), rad * 1.6, 0.012, PLATE, 14)
        for t in (0.7, 2.3, 3.9, 5.5):
            k.bolt((x + math.cos(t) * rad * 1.35, -0.012, z + math.sin(t) * rad * 1.35), (0, -1, 0), 0.006)


def heavy():
    k = Kit("ST_PipesHeavy_A")
    straight(k, HEAVY)
    strut(k, 0.1, 2.19, 2.66)
    for rad, y, z, _ in HEAVY:
        clamp(k, 0.1, y, z, rad, PLATE)
    k.done()
    k = Kit("ST_PipesHeavy_B", 1)  # a valve
    straight(k, HEAVY)
    rad, y, z, sheet = HEAVY[1]
    collar(k, -0.13, y, z, rad, GREEN)
    collar(k, 0.13, y, z, rad, GREEN)
    k.tube([(-0.12, y, z), (-0.06, y, z), (0, y, z), (0.06, y, z), (0.12, y, z)], rad * 1.32, GREEN, 16)
    k.disc((0, y - 0.075, z), (0, 1, 0), 0.036, 0.05, GREEN, 12)
    k.disc((0, y - 0.13, z), (0, 1, 0), 0.01, 0.1, PLATE, 8)
    wheel = [(math.cos(t) * 0.082, -0.348, z + math.sin(t) * 0.082) for t in [2 * math.pi * i / 20 for i in range(21)]]
    k.tube(wheel, 0.009, RUST, 8)
    for i in range(3):
        t = math.pi * i / 3 + 0.3
        k.tube([(math.cos(t) * 0.08, -0.348, z + math.sin(t) * 0.08), (-math.cos(t) * 0.08, -0.348, z - math.sin(t) * 0.08)], 0.006, RUST, 6)
    k.done()
    k = Kit("ST_PipesHeavy_C", 2)  # bolted together, and a box on the conduit
    straight(k, HEAVY)
    collar(k, -0.18, HEAVY[0][1], HEAVY[0][2], HEAVY[0][0], RUST, 8)
    collar(k, 0.27, HEAVY[1][1], HEAVY[1][2], HEAVY[1][0], GREEN)
    k.box((-0.08, -0.15, 2.19), (0.08, 0.0, 2.3), PLATE, 0.006)
    k.box((-0.07, -0.158, 2.2), (0.07, -0.15, 2.29), GREEN, 0.003)
    for sx in (-1, 1):
        for z in (2.21, 2.28):
            k.bolt((sx * 0.06, -0.158, z), (0, -1, 0), 0.005)
    k.done()
    k = Kit("ST_PipesHeavy_End_L", 3)
    pipe_end(k, HEAVY, -0.2)
    k.done("ST_PipesHeavy_End_R")


def tray(k, x0, x1):
    """A cable tray on arms, with cables lying in it as they were thrown."""
    k.box((x0, -0.27, 2.24), (x1, -0.06, 2.243), PLATE, 0)
    for y in (-0.27, -0.063):
        k.box((x0, y, 2.24), (x1, y + 0.003, 2.29), PLATE, 0)
    n = 6
    for i in range(n):
        y0, rad = -0.245 + 0.03 * i, (0.009, 0.013, 0.007, 0.011, 0.008, 0.012)[i]
        k.tube([(x0 + (x1 - x0) * j / 8, y0 + (0.014 * math.sin(j * math.pi / 4 + i) if 0 < j < 8 else 0), 2.244 + rad + (0.01 if i % 2 else 0)) for j in range(9)], rad, CABLE, 6)


def clean():
    def arm(k, x):
        strut(k, x, 2.17, 2.66)
        k.box((x - 0.018, -0.28, 2.215), (x + 0.018, -0.03, 2.239), PLATE, 0.003)
        for rad, y, z, _ in CLEAN:
            clamp(k, x, y, z, rad, PLATE)
    k = Kit("ST_PipesClean_A")
    straight(k, CLEAN)
    tray(k, -0.5, 0.5)
    arm(k, 0.0)
    k.done()
    k = Kit("ST_PipesClean_B", 1)  # down to a box at hand height
    straight(k, CLEAN)
    tray(k, -0.5, 0.5)
    arm(k, -0.3)
    k.tube([(0.12, -0.03, 2.24), (0.12, -0.03, 1.62)], 0.014, PLATE, 8)
    k.tube([(0.17, -0.03, 2.24), (0.17, -0.03, 1.62)], 0.01, CABLE, 7)
    for z in (1.8, 2.08):
        k.box((0.09, -0.05, z), (0.2, 0.0, z + 0.02), PLATE, 0.002)
    k.box((0.03, -0.1, 1.3), (0.27, 0.0, 1.62), HULL, 0.008)
    k.box((0.045, -0.108, 1.315), (0.255, -0.1, 1.605), HULL, 0.003)
    k.box((0.07, -0.113, 1.5), (0.17, -0.107, 1.57), PLATE, 0.001)
    k.disc((0.215, -0.118, 1.535), (0, 1, 0), 0.016, 0.022, RUST, 12)
    for i in range(3):
        k.box((0.08 + 0.05 * i, -0.116, 1.42), (0.11 + 0.05 * i, -0.107, 1.455), PLATE, 0.002)
    for z in (1.33, 1.59):
        for x in (0.06, 0.24):
            k.bolt((x, -0.108, z), (0, -1, 0), 0.005)
    k.done()
    k = Kit("ST_PipesClean_C", 2)  # a joint, and a cable that has come out and hangs
    straight(k, CLEAN)
    tray(k, -0.5, 0.5)
    arm(k, 0.33)
    collar(k, -0.2, CLEAN[0][1], CLEAN[0][2], CLEAN[0][0], PLATE)
    k.tube([(-0.36 + 0.6 * t, -0.285 - 0.015 * math.sin(math.pi * t), 2.262 - 0.3 * 4 * t * (1 - t)) for t in [i / 12 for i in range(13)]], 0.009, CABLE, 7)
    k.tube([(0.05 + 0.02 * math.sin(3 * t), -0.28, 2.27 - 0.33 * t) for t in [i / 8 for i in range(9)]], 0.006, CABLE, 6)
    k.done()
    k = Kit("ST_PipesClean_End_L", 3)
    pipe_end(k, CLEAN, -0.2)
    tray(k, -0.12, 0.5)
    arm(k, 0.2)
    k.box((-0.16, -0.28, 2.2), (-0.11, 0.0, 2.33), HULL, 0.004)  # the cables go through the wall in a box
    k.box((-0.3, -0.285, 2.19), (-0.15, 0.0, 2.34), HULL, 0.006)
    for z in (2.21, 2.32):
        for x in (-0.28, -0.17):
            k.bolt((x, -0.285, z), (0, -1, 0), 0.005)
    k.done("ST_PipesClean_End_R")


# ---- beams, under the ceiling ----
def girder(k, y0, y1, sheet):
    k.box((-0.08, y0, 2.985), (0.08, y1, 3.0), sheet, 0.003)
    k.box((-0.08, y0, 2.72), (0.08, y1, 2.736), sheet, 0.004)
    k.box((-0.006, y0, 2.736), (0.006, y1, 2.985), sheet, 0)


def beams():
    for name, sheet in (("ST_BeamRust", GREEN), ("ST_BeamBlue", BLUE)):
        k = Kit(name)
        girder(k, -0.5, 0.5, sheet)
        for s in (-1, 1):
            k.box((s * 0.04 - 0.034, -0.006, 2.736), (s * 0.04 + 0.034, 0.006, 2.985), sheet, 0.002)
            for y in (-0.3, 0.3):
                k.bolt((s * 0.05, y, 2.72), (0, 0, -1), 0.011)
        k.done()
        k = Kit(name + "_End", 1)
        girder(k, -REACH, -0.012, sheet)
        # The post, the plate between the two, a gusset, and a foot.
        for x in (-0.074, 0.074):
            k.box((x - 0.006, -0.065, 0.012), (x + 0.006, 0.0, 2.72), sheet, 0.002)
        k.box((-0.08, -0.012, 0.012), (0.08, 0.0, 2.985), sheet, 0.002)
        k.box((-0.11, -0.09, 0.0), (0.11, 0.0, 0.014), sheet, 0.003)
        k.box((-0.08, -0.068, 2.705), (0.08, 0.0, 2.72), sheet, 0.003)
        k.plate([(0, -0.012, 2.72), (0, -0.25, 2.72), (0, -0.012, 2.42)], 0.012, sheet)
        for s in (-1, 1):
            k.bolt((s * 0.093, -0.045, 0.014), (0, 0, 1), 0.011)
            for z in (0.35, 1.2, 2.05, 2.6):
                k.bolt((s * 0.045, -0.012, z), (0, -1, 0), 0.01)
            for y in (-0.14, -0.21):
                k.bolt((s * 0.05, y, 2.72), (0, 0, -1), 0.011)
        k.done()
    # A ship's frame: a deep plate with holes to save weight, curving down into the wall.
    k = Kit("ST_BeamShip")
    frame(k, -0.5, 0.5)
    k.done()
    k = Kit("ST_BeamShip_End", 1)
    frame(k, -REACH, -0.375, 1)
    n = 8
    arc = [(-0.375 + 0.31 * math.sin(math.pi / 2 * i / n), 2.45 + 0.27 * math.cos(math.pi / 2 * i / n)) for i in range(n + 1)] + [(-0.065, 0.0)]
    outer = [(-0.375 + 0.375 * i / n, 3.0) for i in range(n + 1)]
    for (a, b) in zip(range(n), range(1, n + 1)):
        for s in (-1, 1):
            q = [(s * 0.008, arc[a][0], arc[a][1]), (s * 0.008, arc[b][0], arc[b][1]), (s * 0.008, outer[b][0], outer[b][1]), (s * 0.008, outer[a][0], outer[a][1])]
            k.poly(q if s < 0 else q[::-1], PLATE)
    k.box((-0.008, -0.065, 0.0), (0.008, 0.0, 2.45), PLATE, 0.001)
    k.poly([(-0.008, -0.065, 2.45), (-0.008, 0.0, 2.45), (-0.008, 0.0, 3.0)], PLATE)
    k.poly([(0.008, 0.0, 3.0), (0.008, 0.0, 2.45), (0.008, -0.065, 2.45)], PLATE)
    for a, b in zip(arc, arc[1:]):  # the flange along its inner edge
        d = Vector((0, b[0] - a[0], b[1] - a[1])).normalized()
        nrm = Vector((0, d.z, -d.y)) * 0.012
        p = [Vector((x, *q)) for q, xs in ((a, (-0.05, 0.05)), (b, (0.05, -0.05))) for x in xs]
        k.plate([v - nrm * 0.5 for v in p], 0.012, PLATE)
    k.box((-0.05, -0.375, 2.988), (0.05, 0.0, 3.0), PLATE, 0.002)
    k.box((-0.09, -0.1, 0.0), (0.09, 0.0, 0.012), PLATE, 0.003)
    for s in (-1, 1):
        for z in (0.5, 1.1, 1.7, 2.2):
            k.bolt((s * 0.034, -0.071, z), (0, -1, 0), 0.008, RUST)
    k.done()
    # Stone: a long block on a corbel.
    k = Kit("ST_BeamStone")
    block(k, (-0.15, -0.5, 2.7), (0.15, 0.5, 3.0), 0.02, 0.0)
    k.done()
    k = Kit("ST_BeamStone_End", 1)
    block(k, (-0.15, -REACH, 2.7), (0.15, 0.02, 3.0), 0.02, 0.0)
    block(k, (-0.17, -0.34, 2.52), (0.17, 0.02, 2.695), 0.03, 0.006)
    block(k, (-0.16, -0.2, 2.34), (0.16, 0.02, 2.515), 0.03, 0.006)
    k.done()


def frame(k, y0, y1, holes=2):
    """The straight part of a ship's frame, its web cut out in rounds."""
    k.box((-0.05, y0, 2.988), (0.05, y1, 3.0), PLATE, 0.002)
    k.box((-0.05, y0, 2.72), (0.05, y1, 2.732), PLATE, 0.002)
    w = (y1 - y0) / holes
    zc, rad, seg = 2.86, 0.085, 16
    for h in range(holes):
        c = y0 + w * (h + 0.5)
        ring = [(c + math.cos(2 * math.pi * i / seg) * rad, zc + math.sin(2 * math.pi * i / seg) * rad) for i in range(seg)]
        rim = []
        for i in range(seg):
            dy, dz = math.cos(2 * math.pi * i / seg), math.sin(2 * math.pi * i / seg)
            t = min(w / 2 / max(abs(dy), 1e-6), 0.128 / max(abs(dz), 1e-6))
            rim.append((c + dy * t, zc + dz * t))
        for i in range(seg):
            j = (i + 1) % seg
            quad = [ring[i], rim[i], rim[j], ring[j]]
            # The square's corners belong to the face that turns round them.
            if abs(rim[i][0] - rim[j][0]) > 1e-5 and abs(rim[i][1] - rim[j][1]) > 1e-5:
                quad.insert(2, (max((rim[i][0], rim[j][0]), key=lambda v: abs(v - c)), max((rim[i][1], rim[j][1]), key=lambda v: abs(v - zc))))
            k.poly([(0.008, *q) for q in quad], PLATE)
            k.poly([(-0.008, *q) for q in reversed(quad)], PLATE)
            a, b = ring[i], ring[j]
            k.plate([(-0.014, *a), (0.014, *a), (0.014, *b), (-0.014, *b)], 0.006, PLATE)


def block(k, lo, hi, bevel, rough, sheet=STONE, cuts=3):
    """A hewn stone: its faces not quite flat, its edges knocked off."""
    bm = bmesh.new()
    lo, hi = Vector(lo), Vector(hi)
    bmesh.ops.create_cube(bm, size=1.0, matrix=Matrix.Translation((lo + hi) / 2) @ Matrix.Diagonal((*(hi - lo), 1)))
    bmesh.ops.bevel(bm, geom=bm.edges[:], offset=bevel, segments=2, affect="EDGES")
    if rough:
        for v in bm.verts:
            v.co += Vector([k.r.uniform(-rough, rough) for _ in range(3)])
    k.take(bm, sheet)


# ---- ceilings: one metre square, their underside a little below 3 m ----
def ceilings():
    for i, letter in enumerate("ABC"):
        k = Kit(f"ST_CeilConcrete_{letter}", i * 1.3)
        if letter == "B":  # a piece has come off: the rods show, rusted
            r = k.r
            n = 14
            ring = [(0.08 + math.cos(2 * math.pi * a / n) * r.uniform(0.17, 0.3), -0.05 + math.sin(2 * math.pi * a / n) * r.uniform(0.13, 0.24)) for a in range(n)]
            edge = []
            for x, y in ring:
                dx, dy = x - 0.08, y + 0.05
                t = min((0.496 - (0.08 if dx > 0 else -0.08)) / max(abs(dx), 1e-6), (0.496 - (-0.05 if dy > 0 else 0.05)) / max(abs(dy), 1e-6))
                edge.append((0.08 + dx * t, -0.05 + dy * t))
            for a in range(n):
                b = (a + 1) % n
                quad = [ring[a], ring[b], edge[b], edge[a]]
                if abs(edge[a][0] - edge[b][0]) > 1e-4 and abs(edge[a][1] - edge[b][1]) > 1e-4:
                    quad.insert(3, (max((edge[a][0], edge[b][0]), key=abs), max((edge[a][1], edge[b][1]), key=abs)))
                k.poly([(*q, 2.965) for q in quad], CONCRETE)
                k.poly([(*ring[b], 2.965), (*ring[a], 2.965), (0.08 + (ring[a][0] - 0.08) * 0.82, -0.05 + (ring[a][1] + 0.05) * 0.82, 2.994), (0.08 + (ring[b][0] - 0.08) * 0.82, -0.05 + (ring[b][1] + 0.05) * 0.82, 2.994)], CONCRETE)
            k.poly([(0.08 + (x - 0.08) * 0.82, -0.05 + (y + 0.05) * 0.82, 2.994) for x, y in reversed(ring)], CONCRETE)
            for x in (-0.08, 0.06, 0.2):
                k.tube([(x, -0.26, 2.98), (x + 0.01, -0.05, 2.972), (x, 0.17, 2.98)], 0.007, RUST, 6)
            for y in (-0.13, 0.03):
                k.tube([(-0.18, y, 2.985), (0.08, y, 2.98), (0.33, y, 2.985)], 0.006, RUST, 6)
        else:
            k.box((-0.496, -0.496, 2.965), (0.496, 0.496, 3.0), CONCRETE, 0.006)
            for x in (-0.3, 0.3):
                for y in (-0.3, 0.3):
                    k.disc((x, y, 2.9655), (0, 0, 1), 0.016, 0.006, CONCRETE, 10)
        k.poly([(-0.5, 0.5, 2.985), (0.5, 0.5, 2.985), (0.5, -0.5, 2.985), (-0.5, -0.5, 2.985)] if letter != "B" else [(-0.5, 0.5, 2.997), (0.5, 0.5, 2.997), (0.5, -0.5, 2.997), (-0.5, -0.5, 2.997)], CONCRETE)
        k.done()
    # A hung ceiling: a metal grid and four fibre tiles, not all of them there.
    for i, letter in enumerate("ABCD"):
        k = Kit(f"ST_CeilTile_{letter}", i)
        for a, b in (((-0.5, -0.012), (0.5, 0.012)), ((-0.012, -0.5), (0.012, 0.5)), ((-0.5, -0.5), (0.5, -0.488)), ((-0.5, 0.488), (0.5, 0.5)), ((-0.5, -0.5), (-0.488, 0.5)), ((0.488, -0.5), (0.5, 0.5))):
            k.box((*a, 2.95), (*b, 2.956), HULL, 0)
        spots = [(-0.25, -0.25), (0.25, -0.25), (0.25, 0.25), (-0.25, 0.25)]
        for j, (x, y) in enumerate(spots):
            if (letter, j) in (("C", 2), ("D", 1), ("D", 2)):
                k.poly([(x - 0.25, y + 0.25, 2.998), (x + 0.25, y + 0.25, 2.998), (x + 0.25, y - 0.25, 2.998), (x - 0.25, y - 0.25, 2.998)], CONCRETE)
                continue
            tilt = Matrix.Rotation(k.r.uniform(0.012, 0.03) * k.r.choice((-1, 1)), 3, "X") if (letter, j) in (("B", 1), ("C", 0)) else None
            k.box((x - 0.238, y - 0.238, 2.957), (x + 0.238, y + 0.238, 2.972), TILE, 0.004, tilt)
        if letter == "C":
            k.tube([(0.2, 0.25, 2.99), (0.24, 0.22, 2.9), (0.27, 0.25, 2.8), (0.25, 0.27, 2.7), (0.27, 0.26, 2.62)], 0.006, CABLE, 6)
        if letter == "D":  # one swings by an edge, and what was behind it hangs out
            k.box((0.012, -0.488, 2.957), (0.488, -0.012, 2.972), TILE, 0.004, Matrix.Rotation(-0.62, 3, "X"), (0.25, -0.012, 2.96))
            for n, (x, low, rad) in enumerate(((0.12, 0.34, 0.008), (0.22, 0.24, 0.011), (0.3, 0.42, 0.006))):
                k.tube([(x + 0.06 * t, 0.06 + 0.4 * t, 2.985 - low * 4 * t * (1 - t)) for t in [q / 10 for q in range(11)]], rad, CABLE, 6)
        k.done()
    # A ship's deckhead: pressed plates between stiffeners.
    for i, letter in enumerate("ABC"):
        k = Kit(f"ST_CeilShip_{letter}", i * 0.9)
        k.box((-0.498, -0.498, 2.975), (0.498, 0.498, 3.0), PLATE, 0.003)
        for x in (-0.25, 0.25):
            if letter == "C" and x > 0:
                continue
            k.box((x - 0.03, -0.5, 2.945), (x + 0.03, 0.5, 2.976), PLATE, 0.01)
        for x in (-0.47, 0.47):
            for y in (-0.42, -0.21, 0.0, 0.21, 0.42):
                k.bolt((x, y, 2.975), (0, 0, -1), 0.007)
        if letter == "B":  # a hatch between them
            k.box((-0.17, -0.3, 2.955), (0.17, 0.2, 2.976), HULL, 0.008)
            k.box((-0.05, 0.1, 2.938), (0.05, 0.13, 2.956), RUST, 0.004)
            for x in (-0.14, 0.14):
                for y in (-0.27, 0.17):
                    k.bolt((x, y, 2.955), (0, 0, -1), 0.008)
        if letter == "C":  # a plate gone, its wiring down
            k.box((0.02, -0.32, 2.971), (0.44, 0.3, 2.9745), RUST, 0)
            for x, low, rad in ((0.1, 0.2, 0.01), (0.19, 0.3, 0.007), (0.3, 0.13, 0.012)):
                k.tube([(x, -0.3 + 0.6 * t, 2.965 - low * 4 * t * (1 - t)) for t in [q / 10 for q in range(11)]], rad, CABLE, 6)
        k.done()
    # Stone slabs.
    for i, letter in enumerate("ABC"):
        k = Kit(f"ST_CeilStone_{letter}", i * 1.1)
        k.poly([(-0.5, 0.5, 2.997), (0.5, 0.5, 2.997), (0.5, -0.5, 2.997), (-0.5, -0.5, 2.997)], STONE)
        cut = (0.04, -0.12, 0.17)[i]
        for a, b in ((-0.497, cut - 0.004), (cut + 0.004, 0.497)):
            block(k, (a, -0.497, 2.95 + 0.012 * k.r.random()), (b, 0.497, 3.03), 0.012, 0.003)
        k.done()


# ---- low on the walls ----
def kick():
    for name, x in (("ST_KickPlate", 0.5), ("ST_KickPlate_In", 0.875)):
        k = Kit(name)
        k.box((-0.5, -0.014, 0.0), (0.5, 0.0, 0.15), PLATE, 0.004)
        if x > 0.5:  # on into the corner, left and right
            for s in (-1, 1):
                k.box((min(s * 0.5, s * x), -0.012, 0.0), (max(s * 0.5, s * x), 0.0, 0.148), PLATE, 0.003)
        for a in (-0.42, -0.14, 0.14, 0.42):
            k.bolt((a, -0.014, 0.115), (0, -1, 0), 0.005)
        k.done()


# ---- a ship's skin ----
SIDE = ((0.0, 0.20), (0.12, 0.25), (0.35, 0.305), (0.7, 0.34), (1.1, 0.357), (1.5, 0.36), (1.9, 0.355), (2.3, 0.342), (2.65, 0.322), (3.0, 0.29))  # height, how far out
CURL = [(-0.5 + 0.915 * math.cos(math.pi / 2 * i / 8), 3.0 + 0.65 * math.sin(math.pi / 2 * i / 8)) for i in range(9)]  # out from the cell's middle, height


def at_height(z):
    for (a, p), (b, q) in zip(SIDE, SIDE[1:]):
        if z <= b:
            return p + (q - p) * (z - a) / (b - a)
    return SIDE[-1][1]


def side(k, left=None, right=None, low=0.0, hole=None, dent=0.0):
    """The plating of one metre of wall. `left`, `right`: where it ends at a height, else the piece's edge."""
    left, right = left or (lambda z, i: -0.5), right or (lambda z, i: 0.5)
    heights = [low + (3.0 - low) * i / 18 for i in range(19)] if low == 0 else [low + (3.0 - low) * i / 5 for i in range(6)]
    nx = 10
    bm = bmesh.new()
    grid = []
    for i, z in enumerate(heights):
        a, b = left(z, i), right(z, i)
        row = []
        for j in range(nx + 1):
            x = a + (b - a) * j / nx
            push = dent * math.exp(-((x - 0.05) ** 2 + (z - 1.15) ** 2) / 0.05) if dent else 0.0
            row.append(bm.verts.new((x, -at_height(z) + push, z)))
        grid.append(row)
    for i in range(len(heights) - 1):
        for j in range(nx):
            if hole and hole(i, j):
                continue
            bm.faces.new((grid[i][j], grid[i][j + 1], grid[i + 1][j + 1], grid[i + 1][j]))
    for v in [v for v in bm.verts if not v.link_faces]:
        bm.verts.remove(v)
    if hole:
        for e in [e for e in bm.edges if e.is_boundary]:
            for v in e.verts:
                if abs(v.co.x) < 0.45 and 0.2 < v.co.z < 2.8:
                    v.co += Vector((k.r.uniform(-0.02, 0.02), k.r.uniform(-0.03, 0.02), k.r.uniform(-0.02, 0.02)))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    if sum(f.normal.y for f in bm.faces) > 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces[:])
    bmesh.ops.solidify(bm, geom=bm.faces[:], thickness=0.012)
    k.take(bm, HULL, True)


def strap(k, x, z0=0.0, z1=3.0, step=0.13, lift=0.0):
    """A riveted joint running up the plating."""
    n = 14
    zs = [z0 + (z1 - z0) * i / n for i in range(n + 1)]
    for a, b in zip(zs, zs[1:]):
        p, q = -at_height(a) - 0.004 - lift, -at_height(b) - 0.004 - lift
        k.plate([(x - 0.032, p, a), (x + 0.032, p, a), (x + 0.032, q, b), (x - 0.032, q, b)], 0.008, HULL)
    z = z0 + step / 2
    while z < z1:
        for s in (-0.02, 0.02):
            k.bolt((x + s, -at_height(z) - 0.008 - lift, z), (0, -1, 0), 0.006, HULL)
        z += step


def lap(k, z, x0=-0.5, x1=0.5):
    k.box((x0, -at_height(z) - 0.009, z - 0.03), (x1, -at_height(z) + 0.004, z + 0.03), HULL, 0.003)
    x = x0 + 0.06
    while x < x1:
        k.bolt((x, -at_height(z) - 0.009, z), (0, -1, 0), 0.006, HULL)
        x += 0.12


def rib(k, x):
    """The frame behind the plating, seen where it is torn."""
    for a, b in zip(SIDE, SIDE[1:]):
        k.plate([(x, 0.0, a[0]), (x, -a[1] + 0.02, a[0]), (x, -b[1] + 0.02, b[0]), (x, 0.0, b[0])], 0.014, RUST)


def hull():
    k = Kit("ST_HullSide_A")
    side(k)
    strap(k, -0.46)
    lap(k, 1.5)
    k.done()
    k = Kit("ST_HullSide_B", 1)  # patched once
    side(k)
    lap(k, 1.5)
    k.box((-0.28, -at_height(0.9) - 0.012, 0.62), (0.3, -at_height(0.62) + 0.01, 1.16), GREEN, 0.004)
    for i in range(6):
        for z in (0.655, 1.125):
            k.bolt((-0.25 + 0.104 * i, -at_height(0.9) - 0.012, z), (0, -1, 0), 0.007, PLATE)
    for i in range(1, 4):
        for x in (-0.25, 0.27):
            k.bolt((x, -at_height(0.9) - 0.012, 0.655 + 0.1175 * i), (0, -1, 0), 0.007, PLATE)
    k.done()
    k = Kit("ST_HullSide_C", 2)  # an air grille
    side(k)
    strap(k, 0.46)
    lap(k, 1.5)
    y = -at_height(2.05)
    k.box((-0.33, y - 0.008, 1.86), (0.27, y + 0.02, 2.24), PLATE, 0.004)
    for i in range(7):
        z = 1.905 + 0.048 * i
        k.box((-0.29, y - 0.02, z), (0.23, y - 0.004, z + 0.02), RUST, 0.002, Matrix.Rotation(0.6, 3, "X"))
    for x in (-0.315, 0.255):
        for z in (1.875, 2.05, 2.225):
            k.bolt((x, y - 0.008, z), (0, -1, 0), 0.007, PLATE)
    k.done()
    k = Kit("ST_HullSide_D", 3)  # struck: a dent with a hole torn in it
    side(k, hole=lambda i, j: (i, j) in ((6, 5), (7, 4), (7, 5), (7, 6), (6, 6), (8, 5)), dent=0.09)
    rib(k, 0.12)
    k.poly([(-0.5, -0.03, 0.6), (0.5, -0.03, 0.6), (0.5, -0.03, 1.8), (-0.5, -0.03, 1.8)], RUST)
    lap(k, 2.3)
    k.done()
    # Its ends. Torn open: jagged plating and the frame behind it.
    k = Kit("ST_HullTorn_L", 4)
    cut = [k.r.uniform(-0.42, 0.12) for _ in range(40)]
    side(k, left=lambda z, i: cut[i])
    rib(k, -0.18)
    rib(k, 0.3)
    for z in (0.7, 1.6, 2.5):
        k.box((-0.4 + 0.2 * k.r.random(), -at_height(z) + 0.02, z - 0.025), (0.5, -at_height(z) + 0.06, z + 0.025), RUST, 0.004)
    lap(k, 1.5, 0.2)
    k.done("ST_HullTorn_R")
    # Round the outside of a corner, and into the inside of one: the two sides meet on the diagonal.
    k = Kit("ST_HullCorner_L", 5)
    side(k, left=lambda z, i: -(0.125 + at_height(z)))
    strap(k, 0.2)
    lap(k, 1.5, -0.47)
    k.done("ST_HullCorner_R")
    k = Kit("ST_HullInner_L", 6)
    side(k, left=lambda z, i: -REACH + at_height(z))
    lap(k, 1.5)
    k.done("ST_HullInner_R")
    # Over a door: the lintel, and the cut plating closed on both sides.
    k = Kit("ST_HullDoor", 7)
    side(k, low=2.4)
    k.box((-0.5, -0.36, 2.35), (0.5, 0.0, 2.41), PLATE, 0.006)
    for s in (-1, 1):
        for a, b in zip(SIDE, SIDE[1:]):
            k.plate([(s * 0.488, 0.0, a[0]), (s * 0.488, -a[1] - 0.012, a[0]), (s * 0.488, -b[1] - 0.012, b[0]), (s * 0.488, 0.0, b[0])], 0.022, PLATE)
        for z in (0.4, 0.9, 1.4, 1.9):
            k.bolt((s * 0.476, -0.18, z), (-s, 0, 0), 0.009)
    k.done()
    roof()


def curl(k, ends):
    """The shoulder between side and roof: at every height a line through the points ends(how far out)."""
    bm = bmesh.new()
    rows = [([Vector((*p, z)) for p in ends(out)]) for out, z in CURL]
    rows = [[bm.verts.new(p) for p in row] for row in rows]
    for a, b in zip(rows, rows[1:]):
        for i in range(len(a) - 1):
            q = [a[i], a[i + 1], b[i + 1], b[i]]
            f = bm.faces.new(q)
            if f.calc_area() < 1e-7:
                bm.faces.remove(f)
    bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=0.0005)
    for v in [v for v in bm.verts if not v.link_faces]:
        bm.verts.remove(v)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    if sum(f.normal.z for f in bm.faces) < 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces[:])
    bmesh.ops.solidify(bm, geom=bm.faces[:], thickness=0.02)
    k.take(bm, HULL, True)


def curl_strap(k, x):
    for (a, p), (b, q) in zip(CURL, CURL[1:]):
        n = Vector((0, q - p, a - b)).normalized() * 0.005
        n = n if n.z > 0 or n.y > 0 else -n
        k.plate([Vector((x + s, y, z)) + n for s, y, z in ((-0.032, a, p), (0.032, a, p), (0.032, b, q), (-0.032, b, q))], 0.008, HULL)
        for s in (-0.02, 0.02):
            k.bolt(Vector((x + s, (a + b) / 2, (p + q) / 2)) + n * 1.8, n, 0.006, HULL)


def roof():
    """Over the roof, 3.65 m up. The outer side is to +Y; a corner's second one to -X (the game turns that to the east)."""
    k = Kit("ST_HullEdge", 1)
    curl(k, lambda o: [(-0.5 + 0.25 * i, o) for i in range(5)])
    curl_strap(k, -0.3)
    k.done()
    k = Kit("ST_HullTopCorner", 2)
    curl(k, lambda o: [(0.5, o), ((0.5 - o) / 2, o), (-o, o), (-o, (o - 0.5) / 2), (-o, -0.5)])
    k.done()
    k = Kit("ST_HullTopHollow", 3)
    curl(k, lambda o: [(-0.5, o), ((-0.5 - o) / 2, o), (-o, o), (-o, (o + 0.5) / 2), (-o, 0.5)])
    k.done()
    for i, letter in enumerate("ABC"):
        k = Kit(f"ST_HullTop_{letter}", i + 4)
        k.box((-0.5, -0.5, 3.63), (0.5, 0.5, 3.65), HULL, 0)
        k.box((-0.5, -0.03, 3.65), (0.5, 0.03, 3.658), HULL, 0.002)
        for j in range(8):
            k.bolt((-0.44 + 0.125 * j, 0.0, 3.658), (0, 0, 1), 0.006, HULL)
        if letter == "B":
            k.box((-0.26, 0.1, 3.65), (0.26, 0.44, 3.72), PLATE, 0.012)
            for j in range(5):
                k.box((-0.22, 0.14 + 0.058 * j, 3.715), (0.22, 0.165 + 0.058 * j, 3.735), RUST, 0.003)
        if letter == "C":
            k.box((-0.33, -0.42, 3.65), (0.2, -0.1, 3.66), GREEN, 0.003)
            for j in range(6):
                for y in (-0.395, -0.125):
                    k.bolt((-0.3 + 0.094 * j, y, 3.66), (0, 0, 1), 0.007)
        k.done()


# ---- lamps ----
def lamps():
    for name, dead in (("ST_TubeLamp", False), ("ST_TubeLampDead", True)):
        k = Kit(name, 2 if dead else 0)
        lean = 0.09 if dead else 0.0
        z = 2.56
        k.box((-0.52, -0.075, z), (0.52, 0.075, z + 0.05), HULL, 0.012)
        for s in (-1, 1):  # wings that throw the light down
            k.plate([(-0.5, s * 0.07, z + 0.004), (0.5, s * 0.07, z + 0.004), (0.5, s * 0.115, z - 0.03), (-0.5, s * 0.115, z - 0.03)], 0.003, HULL)
            k.box((s * 0.5 - 0.018, -0.07, z - 0.05), (s * 0.5 + 0.018, 0.07, z + 0.02), PLATE, 0.005)
            k.tube([(s * 0.36, 0, z + 0.05), (s * 0.36, 0, 2.99)], 0.006, PLATE, 8)
            k.disc((s * 0.36, 0, 2.985), (0, 0, 1), 0.035, 0.014, PLATE, 14)
        for i, y in enumerate((-0.035, 0.035)):
            if dead and i == 1:
                k.tube([(-0.48, y, z - 0.025), (0.3, y - 0.05, z - 0.3)], 0.013, TILE, 10, True)  # come out at one end, held by the other
                continue
            k.tube([(-0.482, y, z - 0.025), (0.482, y, z - 0.025)], 0.013, TILE if dead else "ST_Tube_Glow", 10)
        for x in (-0.3, -0.1, 0.1, 0.3):  # the cage
            if dead and x > 0.2:
                continue
            k.tube([(x, -0.108, z - 0.025), (x, -0.09, z - 0.06), (x, 0, z - 0.07), (x, 0.09, z - 0.06), (x, 0.108, z - 0.025)], 0.0025, PLATE, 5)
        if not dead:
            k.tube([(-0.48, 0, z - 0.072), (0.48, 0, z - 0.072)], 0.0025, PLATE, 5)
        k.done()


def structure():
    B.CARRIED.add(CABLE)  # the litter's sheet goes with SX_Grit_A
    beams()
    ceilings()
    kick()
    heavy()
    clean()
    hull()
    lamps()


if __name__ == "__main__":
    structure()
