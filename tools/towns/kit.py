"""The pieces of faction towns (docs/design/faction-towns.md), as game models.

  python3 tools/towns/kit.py <out folder> <sheets folder> [name or prefix ...]

Writes <out>/<Name>/<Name>.glb: TR_* for clan villages, PR_* for pirate dens, LR_* for the Party Line, CR_* for the Concord (laid by TownDress.cpp by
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
import numpy as np
from mathutils import Matrix, Vector, noise

HERE = os.path.dirname(os.path.abspath(__file__))
ARGS = sys.argv[1:]
sys.argv = [sys.argv[0], "--", "none", ARGS[0], ARGS[1]]
sys.path[:0] = [HERE, os.path.join(HERE, "..", "site_pieces")]
sys.path += [os.path.join(HERE, "..", "imperial"), os.path.join(HERE, "..")]
import build as B  # noqa: E402
import check_doubles  # noqa: E402
import places  # noqa: E402
import structure as S  # noqa: E402

# Metres one sheet covers (sheets.py makes them; its table needs numpy only, not Blender).
METRES = {"TN_Thatch": 2.0, "TN_Reed": 1.6, "TN_Cane": 1.6, "TN_Mat": 1.4, "TN_Mud": 2.0, "TN_Clay": 1.4, "TN_Fired": 1.1, "TN_Bark": 1.3, "TN_Log": 1.2, "TN_Wood": 2.0,
          "TN_Cloth": 0.7, "TN_Red": 0.9, "TN_Bone": 0.8, "TN_Leaf": 0.6, "TN_Iron": 1.7, "TN_Zinc": 1.9, "TN_Box": 2.6, "TN_Ochre": 2.1, "TN_Rust": 1.5, "TN_Rubber": 0.8,
          "TN_White": 2.2, "TN_Grey": 1.6, "TN_Dark": 1.4, "TN_Found": 1.0, "TN_Gold": 1.2, "TN_Marble": 2.4, "TN_Concrete": 2.4, "TN_Paving": 2.4,
          "TN_Glass": 2.4, "TN_Stone": 1.1, "TN_Rope": 0.8, "TN_Linen": 0.7, "TN_Tarp": 1.0, "TN_Faded": 0.9, "TN_Hide": 0.9, "TN_Burnt": 1.1, "TN_Green": 1.8, "TN_Peel": 1.8,
          "TN_Tread": 1.0, "TN_Slate": 2.0, "TN_Tar": 2.0, "TN_Tile": 2.4, "TN_Lead": 1.6, "TN_Brass": 0.9, "TN_Rubbed": 0.5, "TN_Wax": 0.6,
          "TN_Rubble": 2.2, "TN_Brick": 1.6, "TN_Beam": 2.0, "TN_Silver": 2.0, "TN_Field": 2.4, "TN_Lime": 2.2, "TN_Silt": 2.0, "TN_Turf": 1.6, "TN_Coal": 0.8,
          "TN_PaintRed": 1.8, "TN_PaintBlue": 1.8, "TN_PaintCream": 1.8, "TN_Navy": 0.9, "TN_DyeRed": 1.2, "TN_DyeWhite": 1.2, "TN_DyeOchre": 1.2, "TN_DyeBlack": 1.2,
          "TN_GlazeGreen": 1.3, "TN_GlazeBrown": 1.3, "TN_GlazeGold": 1.1}
S.SHEETS.update({k: (v, 1024) for k, v in METRES.items()})
THATCH, REED, CANE, MAT, MUD, CLAY, BARK, LOG, WOOD, CLOTH, RED, BONE, LEAF = ("TN_Thatch", "TN_Reed", "TN_Cane", "TN_Mat", "TN_Mud", "TN_Clay", "TN_Bark", "TN_Log",
                                                                              "TN_Wood", "TN_Cloth", "TN_Red", "TN_Bone", "TN_Leaf")
IRON, ZINC, BOX, OCHRE, RUST, RUBBER = "TN_Iron", "TN_Zinc", "TN_Box", "TN_Ochre", "TN_Rust", "TN_Rubber"
WHITE, GREY, DARK, GOLD, MARBLE, CONCRETE = "TN_White", "TN_Grey", "TN_Dark", "TN_Gold", "TN_Marble", "TN_Concrete"
PAVING, GLASS, STONE, SLATE = "TN_Paving", "TN_Glass", "TN_Stone", "TN_Slate"
ROPE, LINEN, TARP, FADED, HIDE = "TN_Rope", "TN_Linen", "TN_Tarp", "TN_Faded", "TN_Hide"
BURNT, GREEN, PEEL, TREAD = "TN_Burnt", "TN_Green", "TN_Peel", "TN_Tread"
TAR, TILE, LEAD, BRASS, RUBBED, WAX = "TN_Tar", "TN_Tile", "TN_Lead", "TN_Brass", "TN_Rubbed", "TN_Wax"
RUBBLE, BRICK, BEAM, SILVER, FIELD, LIME, SILT, TURF, COAL = "TN_Rubble", "TN_Brick", "TN_Beam", "TN_Silver", "TN_Field", "TN_Lime", "TN_Silt", "TN_Turf", "TN_Coal"
PAINT_RED, PAINT_BLUE, PAINT_CREAM, NAVY = "TN_PaintRed", "TN_PaintBlue", "TN_PaintCream", "TN_Navy"
FIRED = "TN_Fired"
GLAZE_GREEN, GLAZE_BROWN, GLAZE_GOLD = "TN_GlazeGreen", "TN_GlazeBrown", "TN_GlazeGold"
DYE_RED, DYE_WHITE, DYE_OCHRE, DYE_BLACK = "TN_DyeRed", "TN_DyeWhite", "TN_DyeOchre", "TN_DyeBlack"  # earth paint on TN_Log's own wood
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


def apart(bm):
    """No two faces lie in one another: what was drawn twice goes, and a side that lies in another part's side comes out of it by a
    millimetre. Two such faces flicker in the game and come out black in pictures (tools/check_doubles.py)."""
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    for _ in range(6):
        bm.faces.ensure_lookup_table()
        bm.verts.index_update()
        tris = np.array([[v.co[:] for v in f.verts] for f in bm.faces], np.float64)
        found = check_doubles.doubles(tris) if len(tris) else []
        if not found:
            return
        part = {}
        for v in bm.verts:
            if v in part:
                continue
            part[v], todo = v.index, [v]
            while todo:
                for e in todo.pop().link_edges:
                    for w in e.verts:
                        if w not in part:
                            part[w] = v.index
                            todo.append(w)
        twice, ways = set(), {}
        for i, j, _area in found:
            i, j = min(i, j), max(i, j)
            if all(min(np.abs(p - q).max() for q in tris[i]) < 5e-5 for p in tris[j]):
                twice.add(j)
                continue
            f, g = bm.faces[i], bm.faces[j]
            a, b = part[f.verts[0]], part[g.verts[0]]
            if a != b:
                late = g if b > a else f
                have = ways.setdefault(max(a, b), [])
                side = (late.normal.copy(), late.normal.dot(late.verts[0].co))
                if all(n.dot(side[0]) < 0.999 or abs(d - side[1]) > 0.0003 for n, d in have):
                    have.append(side)
        if not twice and not ways:
            return
        for v, p in part.items():
            at = v.co.copy()
            for n, d in ways.get(p, ()):
                if abs(n.dot(at) - d) < 0.0006:
                    v.co += n * 0.001
        bmesh.ops.delete(bm, geom=[bm.faces[i] for i in twice], context="FACES")


class K(S.Kit):
    def __init__(self, *args, **more):
        super().__init__(*args, **more)
        self.bm.verts.layers.float_vector.new("soft_normal")  # before the first corner: a layer made later loses hold of those there are

    def done(self, mirror=None):
        apart(self.bm)
        for name, flip in ((self.name, False), (mirror, True)):
            if name is None:
                continue
            bm = self.bm.copy()
            if flip:
                for v in bm.verts:
                    v.co.x = -v.co.x
                bmesh.ops.reverse_faces(bm, faces=bm.faces[:])
            bmesh.ops.triangulate(bm, faces=bm.faces[:])
            own = bm.faces.layers.float_vector.get("own_normal")
            bm.faces.ensure_lookup_table()
            own = [f[own].copy() for f in bm.faces] if own else []
            soft = bm.verts.layers.float_vector.get("soft_normal")
            soft = [v[soft].copy() for v in bm.verts] if soft else []
            me = bpy.data.meshes.new(name)
            bm.to_mesh(me)
            bm.free()
            me_face = {i: p.index for p in me.polygons for i in p.loop_indices} if soft else {}
            if any(n.length_squared for n in own) or any(n.length_squared for n in soft):
                corners = [c.vector.copy() for c in me.corner_normals]
                for loop in me.loops if soft else ():  # cut squares keep the roundness of the surface they were cut from
                    n = soft[loop.vertex_index]
                    if n.length_squared:
                        n = Vector((-n.x, n.y, n.z)) if flip else n
                        if n.dot(me.polygons[me_face[loop.index]].normal) > 0.2:
                            corners[loop.index] = n
                for p, n in zip(me.polygons, own):
                    if n.length_squared:
                        for i in p.loop_indices:
                            corners[i] = n
                me.normals_split_custom_set(corners)
            if "soft_normal" in me.attributes:
                me.attributes.remove(me.attributes["soft_normal"])
            if "own_normal" in me.attributes:
                me.attributes.remove(me.attributes["own_normal"])
            for s in self.slots:
                me.materials.append(S.glow_material(s, GLOWS[s]) if s in GLOWS else B.sheet_material(s))
            for o in list(bpy.data.objects):
                bpy.data.objects.remove(o)
            bpy.context.scene.collection.objects.link(bpy.data.objects.new(name, me))
            export(name)
        self.bm.free()

    def grid(self, at, nu, nv, sheet, round_=False, smooth=True, fine=False):
        """A surface through at(i, j); `sheet` a name or a function of the square's (i, j), None leaves it out. Where the function
        changes its mind the squares are cut along a smooth, hand-made line, never in steps (tools/check_edges.py finds those).
        `fine`: the function takes the places between, so that it is followed closely; else its squares are only its samples."""
        g = [[self.bm.verts.new(at(i, j)) for i in range(nu if round_ else nu + 1)] for j in range(nv + 1)]
        what = [[sheet(i, j) if callable(sheet) else sheet for i in range(nu)] for j in range(nv)]
        kind, look = None, set()
        if callable(sheet):
            kind = (lambda u, v: sheet(u - 0.5, v - 0.5)) if fine else self.between(what, nu, nv, round_)
            for j in range(nv):
                for i in range(nu):
                    near = {what[b][a % nu] for a in (i - 1, i, i + 1) for b in (j - 1, j, j + 1) if 0 <= b < nv and (round_ or 0 <= a < nu)}
                    if fine:
                        near |= {kind(i + a, j + b) for a in (0.02, 0.35, 0.65, 0.98) for b in (0.02, 0.35, 0.65, 0.98)}
                    if len(near) > 1:
                        look.add((i, j))
        by = {}
        for j in range(nv):
            for i in range(nu):
                s = what[j][i]
                if s is None or (i, j) in look:
                    continue
                k = (i + 1) % nu if round_ else i + 1
                f = self.bm.faces.new((g[j][i], g[j][k], g[j + 1][k], g[j + 1][i]))
                f.smooth = smooth
                by.setdefault(s, []).append(f)
        for s, fs in by.items():
            self.lay(fs, s)
        if look:
            self.cut(g, look, kind, nu, nv, round_, smooth)
        return g

    def between(self, what, nu, nv, round_):
        """What shows at any place (u, v) of a grid whose squares are samples: the kind most of the squares round it have, the line
        between two kinds drawn by a hand that shook a little."""
        off = Vector((len(self.bm.verts) * 0.013, 1.7, 4.1))

        def at(u, v):
            p = Vector((u * 1.9, v * 1.9, 0)) + off
            u, v = u - 0.5 + 0.11 * noise.noise(p) + 0.05 * noise.noise(p * 3.7), v - 0.5 + 0.11 * noise.noise(p + off * 3) + 0.05 * noise.noise(p * 3.7 + off)
            i, j = math.floor(u), math.floor(v)
            fu, fv, sums = u - i, v - j, {}
            for a, b, w in ((0, 0, (1 - fu) * (1 - fv)), (1, 0, fu * (1 - fv)), (0, 1, (1 - fu) * fv), (1, 1, fu * fv)):
                x, y = (i + a) % nu if round_ else min(nu - 1, max(0, i + a)), min(nv - 1, max(0, j + b))
                sums[what[y][x]] = sums.get(what[y][x], 0.0) + w
            return max(sums, key=lambda s: (sums[s], str(s)))
        return at

    def cut(self, g, look, kind, nu, nv, round_, smooth):
        """The squares `look`, cut where `kind` changes."""
        soft = self.bm.verts.layers.float_vector["soft_normal"]
        cols = nu if round_ else nu + 1

        def co(i, j):
            return g[j][i % cols if round_ else i].co

        def bent(i, j):  # the way the uncut surface looks at that corner
            a = co(i + 1, j) if round_ or i < nu else co(i, j)
            b = co(i - 1, j) if round_ or i > 0 else co(i, j)
            return (a - b).cross(co(i, min(nv, j + 1)) - co(i, max(0, j - 1)))
        for i, j in sorted(look):
            c = [co(i, j), co(i + 1, j), co(i + 1, j + 1), co(i, j + 1)]
            n = [v.normalized() for v in (bent(i, j), bent(i + 1 if not round_ else (i + 1) % nu, j), bent(i + 1 if not round_ else (i + 1) % nu, j + 1), bent(i, j + 1))]
            flat = (c[2] - c[0]).cross(c[3] - c[1])
            if flat.length < 1e-12:
                continue
            flat.normalize()
            N = max(2, min(12, math.ceil(max((c[1] - c[0]).length, (c[3] - c[0]).length) / 0.014)))
            made, seen = {}, {}

            def kd(u, v):
                q = (round(u, 5), round(v, 5))
                if q not in seen:
                    seen[q] = kind(i + min(max(u, 0.001), 0.999), j + min(max(v, 0.001), 0.999))
                return seen[q]

            def vert(u, v):
                q = (round(u, 4), round(v, 4))
                if q not in made:
                    w = ((1 - u) * (1 - v), u * (1 - v), u * v, (1 - u) * v)
                    x = made[q] = self.bm.verts.new(sum((p * k for p, k in zip(c, w)), Vector()))
                    if smooth:
                        m = sum((p * k for p, k in zip(n, w)), Vector())
                        x[soft] = m.normalized() if m.length > 1e-6 else flat
                return made[q]

            def middle(a, b):
                ka = kd(*a)
                lo, hi = 0.0, 1.0
                for _ in range(5):
                    t = (lo + hi) / 2
                    if kd(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t) == ka:
                        lo = t
                    else:
                        hi = t
                t = min(0.93, max(0.07, (lo + hi) / 2))
                return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
            by = {}

            def face(ps, s):
                if s is None:
                    return
                vs = [vert(*p) for p in ps]
                if len(set(vs)) < 3:
                    return
                try:
                    f = self.bm.faces.new(vs)
                except ValueError:
                    return
                f.smooth = smooth
                by.setdefault(s, []).append(f)
            cell = [[kd(a / N, b / N) for a in range(N + 1)] for b in range(N + 1)]
            if all(k == cell[0][0] for row in cell for k in row):
                face([(0, 0), (1, 0), (1, 1), (0, 1)], cell[0][0])
            else:
                for b in range(N):
                    a = 0
                    while a < N:
                        q = [(a / N, b / N), ((a + 1) / N, b / N), ((a + 1) / N, (b + 1) / N), (a / N, (b + 1) / N)]
                        k = [kd(*p) for p in q]
                        if len(set(k)) == 1:  # as far along the row as it stays the same
                            e = a + 1
                            while e < N and cell[b][e + 1] == k[0] == cell[b + 1][e + 1]:
                                e += 1
                            face([q[0], (e / N, b / N), (e / N, (b + 1) / N), q[3]], k[0])
                            a = e
                            continue
                        for tri in ((0, 1, 2), (0, 2, 3)):
                            p, h = [q[x] for x in tri], [k[x] for x in tri]
                            if len(set(h)) == 1:
                                face(p, h[0])
                            elif len(set(h)) == 2:
                                x = next(x for x in range(3) if h.count(h[x]) == 1)
                                p, h = p[x:] + p[:x], h[x:] + h[:x]
                                m1, m2 = middle(p[0], p[1]), middle(p[0], p[2])
                                face([p[0], m1, m2], h[0])
                                face([m1, p[1], p[2], m2], h[1])
                            else:
                                m = [middle(p[x], p[(x + 1) % 3]) for x in range(3)]
                                o = (sum(x[0] for x in p) / 3, sum(x[1] for x in p) / 3)
                                for x in range(3):
                                    face([p[x], m[x], o, m[x - 1]], h[x])
                        a += 1
            for s, fs in by.items():
                self.lay(fs, s, normal=flat)

    def lay(self, faces, sheet, turn=False, normal=None):
        """`normal`: laid from that side, all of them, as the one square they were cut from."""
        super().lay(faces, sheet, turn)
        if normal is None or sheet == S.CABLE:
            return
        size = S.SHEETS.get(sheet, (1.0, 0))[0]
        for f in faces:
            for l in f.loops:
                p = l.vert.co
                a, b = (p.x, p.y) if abs(normal.z) > 0.7 else ((p.x, p.z) if abs(normal.y) >= abs(normal.x) else (p.y, p.z))
                l[self.uv].uv = (a / size + self.shift[0], b / size + self.shift[1])

    def emblem(self, at, rad, kind="free", tris=2500, on=None, both=False):
        """The Concord's one emblem (tools/imperial/emblem.py), looking to -Y; `rad` its ring's outer radius. `kind`: "free", "medal"
        (on an engraved disc 1.72 rad wide) or "cloth" (woven). `on`: a bent ground, (x, up) -> (point, normal). `both`: a second one on
        its back. Its bumps are in its sheet, so its corners take the normal of the ground under it."""
        import emblem
        P, F, uv = emblem.mesh("medal" if kind == "medal" else "free", tris)
        layer = self.flat_layer()
        slot = self.slot({"free": "TN_Emblem", "medal": "TN_Medal", "cloth": "TN_EmblemCloth"}[kind])
        for back in ((False, True) if both else (False,)):
            points, normals = [], []
            for x, y, h in P.tolist():
                p, n = on(x * rad, y * rad) if on else (Vector((x * rad, 0, y * rad)), Vector((0, -1, 0)))
                q = p + n * ((h * 0.7 * rad if kind != "cloth" else 0.0) + 0.001)
                points.append((Vector((-q.x, -q.y, q.z)) if back else q) + Vector(at))
                normals.append(Vector((-n.x, -n.y, n.z)) if back else n)
            verts = [self.bm.verts.new(p) for p in points]
            for t in F.tolist():
                try:
                    f = self.bm.faces.new([verts[i] for i in t])
                except ValueError:  # two of its corners fell together
                    continue
                f.material_index, f.smooth = slot, True
                f[layer] = (normals[t[0]] + normals[t[1]] + normals[t[2]]).normalized()
                for l, i in zip(f.loops, t):
                    l[self.uv].uv = uv[i]

    def flat_layer(self):
        """Faces that take a normal of their own keep it here."""
        have = self.bm.faces.layers.float_vector
        return have.get("own_normal") or have.new("own_normal")

    def place(self, draw, turn=0.0, at=(0, 0, 0)):
        """What `draw` draws, turned about the upright axis and set down somewhere else."""
        layer = self.flat_layer()
        had, old = set(self.bm.verts), set(self.bm.faces)
        draw()
        m, o = rz(turn), Vector(at)
        for f in self.bm.faces:
            if f not in old and f[layer].length_squared > 0:
                f[layer] = m @ f[layer]
        soft = self.bm.verts.layers.float_vector.get("soft_normal")
        for v in self.bm.verts:
            if v not in had:
                v.co = m @ v.co + o
                if soft and v[soft].length_squared > 0:
                    v[soft] = m @ v[soft]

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

    def tie(self, at, way, rad, turns=3, sheet=ROPE):
        """Rope wound round a pole, its end hanging."""
        w = Vector(way).normalized()
        side = w.orthogonal().normalized()
        up = w.cross(side)
        n = turns * 9
        pts = [Vector(at) + w * ((i / n - 0.5) * turns * 0.02) + (side * math.cos(i * 0.698) + up * math.sin(i * 0.698)) * (rad + 0.005) for i in range(n + 1)]
        self.tube(pts, 0.0095, sheet, 5, True)
        a = pts[-1]
        self.tube([a, a + Vector((0.012, -0.006, -0.05)), a + Vector((0.004, -0.004, -0.11 - 0.05 * self.r.random()))], 0.006, sheet, 4, True)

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
        """A thing made on a wheel: (radius, height) from the bottom up. What is meant round is round up close too: more sides the
        wider it is, and a bend of under 50 degrees in the profile is a curve, a sharper one an edge."""
        if seg >= 10:
            seg = max(seg, min(48, 2 * round(5 + 60 * max(r for r, _ in profile) ** 0.5)))
            p = [Vector((r, z)) for r, z in profile]
            soft = [0 < i < len(p) - 1 and min((p[i] - p[i - 1]).length, (p[i + 1] - p[i]).length) > 1e-5 and
                    (p[i] - p[i - 1]).angle(p[i + 1] - p[i]) < math.radians(50) for i in range(len(p))]
            curve = [p[0]]
            for i in range(1, len(p)):
                a, b = p[i - 1], p[i]
                if soft[i - 1] or soft[i]:
                    long = (b - a).length
                    ta = (b - p[i - 2]).normalized() * long if soft[i - 1] else b - a
                    tb = (p[i + 1] - a).normalized() * long if soft[i] else b - a
                    for t in (0.25, 0.5, 0.75) if long > 0.02 else ():
                        q = a * (2 * t ** 3 - 3 * t * t + 1) + ta * (t ** 3 - 2 * t * t + t) + b * (3 * t * t - 2 * t ** 3) + tb * (t ** 3 - t * t)
                        curve.append(Vector((max(0.0005, q.x), q.y)))
                curve.append(b)
            profile = [(q.x, q.y) for q in curve]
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
        """A bleached skull looking to -Y: brow, sockets, nose, cheekbones, the upper teeth."""
        m = turn if turn is not None else Matrix.Identity(3)
        seed = Vector((at[0] * 3, at[1] * 5, at[2] * 7))
        nu, nv = 44, 34

        def g(x, w):
            return math.exp(-(x / w) ** 2)

        def shape(u, v):
            """Which way, how far, and how dark, at u round it (0.5: the face) and v up it."""
            az, el = (u - 0.5) * 2 * math.pi, (v - 0.5) * math.pi
            a, r, dark = abs(az), 1.0, False
            face = g(az, 1.15)
            r += 0.09 * g(el + 0.02, 0.13) * g(a - 0.42, 0.34)                                    # brow
            e = math.hypot((a - 0.40) / 0.25, (el + 0.26) / 0.21)
            r -= 0.40 * g(e, 0.85)
            dark = e < 0.72
            r += 0.13 * g(a - 0.86, 0.20) * g(el + 0.46, 0.15)                                     # cheekbone
            r -= 0.13 * g(a - 1.22, 0.24) * g(el + 0.12, 0.30)                                     # temple
            q = math.hypot(az / (0.17 * max(0.25, (-el - 0.36) / 0.34)), (el + 0.57) / 0.17) if el < -0.38 else 9
            r += 0.10 * g(az, 0.14) * g(el + 0.30, 0.12)                                           # bridge of the nose
            r -= 0.20 * g(q, 0.9)
            dark = dark or q < 0.75
            r += 0.30 * face * g(el + 0.86, 0.26) * g(az, 0.62)                                    # upper jaw
            if -1.04 < el < -0.80 and a < 0.62:                                                    # teeth, one here and there gone
                t = (az * 7.6 + 0.5) % 1.0
                gone = int(math.floor(az * 7.6 + 0.5 + seed.x * 3)) % 7 == 3
                r += (0.045 if 0.12 < t < 0.88 else -0.05) * (0 if gone else 1) - (0.10 if gone else 0)
                dark = dark or gone or not 0.07 < t < 0.93
            r -= 0.22 * g(a - 0.95, 0.30) * g(el + 0.85, 0.24)                                     # hollow under the cheek
            line = abs(math.sin(az * 0.5 + 0.02 * math.sin(el * 40)))
            r -= 0.010 * g(line, 0.015) * (1 if el > 0.3 else 0)                                   # the seam over the crown
            return az, el, r + 0.022 * noise.noise(Vector((az * 1.7, el * 2.3, 0)) + seed), dark

        def pt(i, j):
            az, el, r, _ = shape((i % nu) / nu, min(0.999, max(0.001, j / nv)))
            c = math.cos(el)
            p = Vector((math.sin(az) * c * 0.070, -math.cos(az) * c * 0.090 + 0.012, max(-0.062, math.sin(el) * 0.076))) * r
            return Vector(at) + m @ ((p + Vector((0, 0, 0.066))) * s)
        self.grid(pt, nu, nv, lambda i, j: DYE_BLACK if shape((i + 0.5) / nu, (j + 0.5) / nv)[3] else sheet, True, fine=True)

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


def door(name, frame, leaf):
    """A door in two parts, as the game wants it: what stays and what swings."""
    k = K(name + "__Frame")
    frame(k)
    n = len(k.bm.faces)
    leaf(k)
    meshes = []
    for part, keep in ((name + "__Frame", range(n)), (name + "_Leaf", range(n, len(k.bm.faces)))):
        bm = k.bm.copy()
        bm.faces.ensure_lookup_table()
        keep = set(keep)
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.index not in keep], context="FACES")
        apart(bm)
        me = bpy.data.meshes.new(part)
        bm.to_mesh(me)
        bm.free()
        for s in k.slots:
            me.materials.append(S.glow_material(s, GLOWS[s]) if s in GLOWS else B.sheet_material(s))
        meshes.append((part, me))
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    for part, me in meshes:
        bpy.context.scene.collection.objects.link(bpy.data.objects.new(part, me))
    k.bm.free()
    export(name)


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
    import more  # noqa: F401
    import interiors  # noqa: F401
    import belongings  # noqa: F401
    import line  # noqa: F401
    import wear  # noqa: F401
    import races  # noqa: F401
    import races_more  # noqa: F401
    import trades  # noqa: F401
    import sky  # noqa: F401
    import sky_inside  # noqa: F401
    import feast  # noqa: F401
    want = ARGS[2:]
    for name, f in MADE.items():
        if not want or any(name.startswith(w) for w in want):
            f()


if __name__ == "__main__":
    sys.modules["kit"] = sys.modules["__main__"]
    main()
