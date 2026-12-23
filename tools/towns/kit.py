"""The pieces of faction towns (docs/design/faction-towns.md), as game models.

  python3 tools/towns/kit.py <out folder> <sheets folder> [name or prefix ...]

Writes <out>/<Name>/<Name>.glb: TR_* for clan villages, PR_* for pirate dens, CR_* for the Concord (laid by TownDress.cpp by
the names in data/defs/Rules/TownStyles.json) and TW_*, the things that stand about (data/defs/Things/FactionTowns.json).
In metres. A wall piece covers one metre with the wall's face at y = 0, its front to -Y, at most 0.37 m deep below 2.2 m. A
corner piece and a rampart piece sit in the middle of their cell; a corner's walls run on to +X and +Y. A roof piece has its
lower outer edge at the origin and rises towards +Y. All draw with the sheets of sheets.py. Always the same models.
"""
import math
import os
import random
import sys

import bpy  # first: it brings bmesh
import bmesh
from mathutils import Matrix, Vector, noise

HERE = os.path.dirname(os.path.abspath(__file__))
ARGS = sys.argv[1:]
sys.argv = [sys.argv[0], "--", "none", ARGS[0], ARGS[1]]
sys.path[:0] = [HERE, os.path.join(HERE, "..", "site_pieces")]
import build as B  # noqa: E402
import places  # noqa: E402
import structure as S  # noqa: E402

# Metres one sheet covers (sheets.py makes them; its table needs numpy only, not Blender).
METRES = {"TN_Thatch": 2.0, "TN_Reed": 1.6, "TN_Cane": 1.6, "TN_Mat": 1.4, "TN_Mud": 2.0, "TN_Clay": 1.4, "TN_Bark": 1.3, "TN_Log": 1.2, "TN_Wood": 2.0,
          "TN_Cloth": 0.7, "TN_Red": 0.9, "TN_Bone": 0.8, "TN_Leaf": 0.6, "TN_Iron": 2.0, "TN_Zinc": 2.0, "TN_Box": 2.6, "TN_Ochre": 2.6, "TN_Rust": 1.4, "TN_Rubber": 0.8,
          "TN_White": 2.2, "TN_Grey": 1.6, "TN_Dark": 1.4, "TN_Gold": 1.2, "TN_Marble": 2.4, "TN_Concrete": 2.4, "TN_Paving": 2.4}
S.SHEETS.update({k: (v, 1024) for k, v in METRES.items()})
THATCH, REED, CANE, MAT, MUD, CLAY, BARK, LOG, WOOD, CLOTH, RED, BONE, LEAF = ("TN_Thatch", "TN_Reed", "TN_Cane", "TN_Mat", "TN_Mud", "TN_Clay", "TN_Bark", "TN_Log",
                                                                              "TN_Wood", "TN_Cloth", "TN_Red", "TN_Bone", "TN_Leaf")
IRON, ZINC, BOX, OCHRE, RUST, RUBBER = "TN_Iron", "TN_Zinc", "TN_Box", "TN_Ochre", "TN_Rust", "TN_Rubber"
WHITE, GREY, DARK, GOLD, MARBLE, CONCRETE = "TN_White", "TN_Grey", "TN_Dark", "TN_Gold", "TN_Marble", "TN_Concrete"
WARM, FIRE = "TN_Warm_Glow", "TN_Fire_Glow"
GLOWS = {WARM: (1.0, 0.78, 0.46), FIRE: (1.0, 0.42, 0.10)}
MADE = {}


def kit(f):
    """Registers a maker under its pieces' names: the ones it writes, by its name and its `names`."""
    MADE[f.__name__] = f
    return f


def rx(a):
    return Matrix.Rotation(math.radians(a), 3, "X")


def ry(a):
    return Matrix.Rotation(math.radians(a), 3, "Y")


def rz(a):
    return Matrix.Rotation(math.radians(a), 3, "Z")


class K(S.Kit):
    def done(self, mirror=None):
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
                me.materials.append(S.glow_material(s, GLOWS[s]) if s in GLOWS else B.sheet_material(s))
            for o in list(bpy.data.objects):
                bpy.data.objects.remove(o)
            bpy.context.scene.collection.objects.link(bpy.data.objects.new(name, me))
            export(name)
        self.bm.free()

    # ---- parts used again and again ----
    def pole(self, a, b, rad, sheet, seg=8, bend=0.0, taper=1.0):
        """A round pole, never quite straight."""
        a, b = Vector(a), Vector(b)
        side = (b - a).orthogonal().normalized() * bend
        pts = [a.lerp(b, t) + side * math.sin(math.pi * t) for t in ((0, 1) if not bend else (0, 0.33, 0.67, 1))]
        self.tube(pts, rad, sheet, seg, True)
        if taper != 1.0:
            end = self.bm.verts[:]
            n = len(pts) * seg
            axis = (b - a).normalized()
            for v in end[-n:]:
                t = max(0.0, min(1.0, (v.co - a).dot(axis) / max(1e-6, (b - a).length)))
                c = a.lerp(b, t)
                v.co = c + (v.co - c) * (1 + (taper - 1) * t)

    def tie(self, at, way, rad, turns=3, sheet=CLOTH):
        """Rope wound round a pole."""
        w = Vector(way).normalized()
        for i in range(turns):
            self.disc(Vector(at) + w * (i - (turns - 1) / 2) * 0.019, way, rad + 0.007, 0.016, sheet, 8)

    def lump(self, at, size, sheet, rough=0.25, seed=0, sub=2):
        """A rounded lump; size per axis."""
        bm = bmesh.new()
        bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=1.0)
        off = Vector((seed * 7.1, seed * 3.3, 1.7))
        for v in bm.verts:
            v.co *= 1 + rough * noise.noise(v.co * 1.7 + off)
            v.co = Vector((v.co.x * size[0], v.co.y * size[1], v.co.z * size[2])) + Vector(at)
        return self.take(bm, sheet, True)

    def turned(self, at, profile, sheet, seg=14, turn=None):
        """A thing made on a wheel: (radius, height) from the bottom up."""
        bm = bmesh.new()
        rings = [[bm.verts.new((r * math.cos(2 * math.pi * k / seg), r * math.sin(2 * math.pi * k / seg), z)) for k in range(seg)] for r, z in profile]
        for a, b in zip(rings, rings[1:]):
            for k in range(seg):
                bm.faces.new((a[k], a[(k + 1) % seg], b[(k + 1) % seg], b[k]))
        bm.faces.new(list(reversed(rings[0])))
        bm.faces.new(rings[-1])
        m = Matrix.Translation(Vector(at)) @ (turn.to_4x4() if turn is not None else Matrix.Identity(4))
        bmesh.ops.transform(bm, matrix=m, verts=bm.verts)
        return self.take(bm, sheet, True)

    def skin(self, x0, x1, z0, z1, depth, sheet, nx=6, nz=12, bump=0.012, seed=0):
        """An uneven face over a wall, closed at its rims: hand-laid daub, beaten sheet."""
        off = Vector((seed * 5.3, 0, seed * 2.1))

        def at(i, j):
            x, z = x0 + (x1 - x0) * i / nx, z0 + (z1 - z0) * j / nz
            edge = 0 if i in (0, nx) else 1  # neighbours meet flush
            return Vector((x, -depth - edge * bump * (0.6 + noise.noise(Vector((x * 4, 0, z * 3)) + off) + 0.5 * noise.noise(Vector((x * 11, 3, z * 9)) + off)), z))
        g = [[self.bm.verts.new(at(i, j)) for i in range(nx + 1)] for j in range(nz + 1)]
        fs = []
        for j in range(nz):
            for i in range(nx):
                f = self.bm.faces.new((g[j][i], g[j][i + 1], g[j + 1][i + 1], g[j + 1][i]))
                f.smooth = True
                fs.append(f)
        self.lay(fs, sheet)
        for j, z in ((0, z0), (nz, z1)):
            for i in range(nx):
                a, b = at(i, j), at(i + 1, j)
                q = [a, b, Vector((b.x, 0, z)), Vector((a.x, 0, z))]
                self.poly(q if j else list(reversed(q)), sheet)
        for i, x in ((0, x0), (nx, x1)):
            self.poly([(x, 0, z0), (x, -depth, z0), (x, -depth, z1), (x, 0, z1)][::1 if i else -1], sheet)

    def cloth(self, x0, x1, z0, z1, y, sheet, sway=0.03, folds=3, ragged=0.0, seed=0, nx=10, nz=8):
        """A hanging cloth, both its sides."""
        r = random.Random(seed)
        low = [r.uniform(0, ragged) for _ in range(nx + 1)]

        def at(i, j):
            u, v = i / nx, j / nz
            z = z1 + (z0 + low[i] - z1) * v
            return Vector((x0 + (x1 - x0) * u, y - sway * v * (0.5 + 0.5 * math.sin(u * folds * 6.283 + seed)) - 0.004, z))
        for back in (0, 1):
            g = [[self.bm.verts.new(at(i, j) + Vector((0, 0.006 * back, 0))) for i in range(nx + 1)] for j in range(nz + 1)]
            fs = []
            for j in range(nz):
                for i in range(nx):
                    q = (g[j][i], g[j + 1][i], g[j + 1][i + 1], g[j][i + 1])
                    f = self.bm.faces.new(q if not back else q[::-1])
                    f.smooth = True
                    fs.append(f)
            self.lay(fs, sheet)

    def skull(self, at, s=1.0, turn=None, sheet=BONE):
        """A bleached skull looking to -Y."""
        a = Vector(at)
        m = turn if turn is not None else Matrix.Identity(3)
        self.lump(a + m @ Vector((0, 0.02 * s, 0.10 * s)), (0.075 * s, 0.095 * s, 0.08 * s), sheet, 0.06, 1)
        self.box(a + Vector((-0.045, -0.075, 0.005)) * s, a + Vector((0.045, 0.0, 0.07)) * s, sheet, 0.012, m, a)
        for x in (-0.032, 0.032):
            self.disc(a + m @ Vector((x * s, -0.071 * s, 0.092 * s)), m @ Vector((x * 2, -1, 0.1)), 0.022 * s, 0.012 * s, RUBBER, 8)
        self.disc(a + m @ Vector((0, -0.078 * s, 0.06 * s)), m @ Vector((0, -1, 0)), 0.01 * s, 0.01 * s, RUBBER, 5)

    def tyre(self, at, way, rad=0.3, wide=0.09):
        w = Vector(way).normalized()
        side = w.orthogonal().normalized()
        up = w.cross(side)
        c = Vector(at)
        ring = [c + (side * math.cos(t) + up * math.sin(t)) * (rad - wide) for t in [2 * math.pi * i / 16 for i in range(17)]]
        self.tube(ring, wide, RUBBER, 8)
        for t in [2 * math.pi * i / 16 for i in range(16)]:
            o = side * math.cos(t) + up * math.sin(t)
            p = c + o * (rad - 0.004)
            q = o.cross(w)
            self.plate([p - w * wide * 0.7 - q * 0.02, p - w * wide * 0.7 + q * 0.02, p + w * wide * 0.7 + q * 0.035, p + w * wide * 0.7 - q * 0.005], 0.018, RUBBER)

    def blade(self, a, way, long, wide, sheet=LEAF, droop=0.5, n=5):
        """A long leaf: thin, both sides."""
        a, w = Vector(a), Vector(way).normalized()
        side = w.cross(Vector((0, 0, 1)))
        side = side.normalized() if side.length > 0.05 else Vector((1, 0, 0))
        pts = []
        for i in range(n + 1):
            t = i / n
            c = a + w * long * t - Vector((0, 0, droop * long * t * t))
            pts.append((c - side * wide * math.sin(math.pi * (0.12 + 0.88 * t)) / 2, c + side * wide * math.sin(math.pi * (0.12 + 0.88 * t)) / 2))
        for p, q in zip(pts, pts[1:]):
            self.poly([p[0], p[1], q[1], q[0]], sheet, True)
            self.poly([p[1] - Vector((0, 0, 0.003)), p[0] - Vector((0, 0, 0.003)), q[0] - Vector((0, 0, 0.003)), q[1] - Vector((0, 0, 0.003))], sheet, True)

    def fern(self, at, n=9, long=0.4, wide=0.07, up=0.9, seed=0, half=False):
        r = random.Random(seed)
        for i in range(n):
            t = (math.pi if half else 2 * math.pi) * (i + r.uniform(0.1, 0.9)) / n + (math.pi if half else 0)
            self.blade(at, (math.cos(t), math.sin(t) * (0.55 if half else 1), up * r.uniform(0.7, 1.3)), long * r.uniform(0.7, 1.15), wide, droop=0.75)

    def bolts(self, points, way=(0, -1, 0), rad=0.011, sheet=GREY):
        for p in points:
            self.bolt(p, way, rad, sheet)


def export(name):
    d = os.path.join(B.OUT, name)
    os.makedirs(d, exist_ok=True)
    bpy.context.view_layer.update()
    tris = sum(len(o.data.polygons) for o in bpy.data.objects if o.type == "MESH")
    bpy.ops.export_scene.gltf(filepath=os.path.join(d, f"{name}.glb"), export_format="GLB", export_image_format="JPEG", export_jpeg_quality=88, export_animations=False)
    print("PIECE", name, tris, "triangles", flush=True)


def main():
    import clan  # noqa: F401
    import concord  # noqa: F401
    import pirate  # noqa: F401
    import yard  # noqa: F401
    want = ARGS[2:]
    for name, f in MADE.items():
        if not want or any(name.startswith(w) for w in want):
            f()


if __name__ == "__main__":
    sys.modules["kit"] = sys.modules["__main__"]
    main()
