"""District kit (DX_*): the pieces the shop row and urban kits don't have, modelled in code for Blender.

Loggias, balconies, stalls, sagging tarps, blade signs, lanterns, washing, vines, flared towers. Metres, Z up, facade
pieces look along -Y with the wall plane at y = 0. Materials are only names here; materials.py gives them scans.
"FINISH" slots are swapped for one of eight wall finishes when a placement asks for "PIECE@3".
"""
import math
import os
import random

import bpy

import detail
import far_kit
import green_kit


class Mesh:
    def __init__(self):
        self.v, self.f, self.m, self.c, self.uv, self.smooth = [], [], [], [], [], []
        self.mats = []

    def mat(self, name):
        if name not in self.mats:
            self.mats.append(name)
        return self.mats.index(name)

    def face(self, pts, mat, col=(1, 1, 1), uv=None, smooth=False):
        b = len(self.v)
        self.v += [tuple(p) for p in pts]
        self.f.append(tuple(range(b, b + len(pts))))
        self.m.append(self.mat(mat))
        self.c.append(col)
        self.uv.append(uv or [(0, 0), (1, 0), (1, 1), (0, 1)][:len(pts)] + [(0, 0)] * max(0, len(pts) - 4))
        self.smooth.append(smooth)

    def box(self, x0, x1, y0, y1, z0, z1, mat, col=(1, 1, 1), skip=""):
        p = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
        for name, ids in (("-y", (0, 1, 5, 4)), ("+x", (1, 2, 6, 5)), ("+y", (2, 3, 7, 6)), ("-x", (3, 0, 4, 7)),
                          ("+z", (4, 5, 6, 7)), ("-z", (3, 2, 1, 0))):
            if name not in skip:
                self.face([p[i] for i in ids], mat, col)

    def grid(self, fn, nu, nv, mat, col=(1, 1, 1), keep=None, smooth=True, wrap=False):
        """fn(u, v) -> xyz over 0..1; shared vertices so it shades smooth."""
        b = len(self.v)
        for j in range(nv + 1):
            for i in range(nu + 1):
                self.v.append(tuple(fn(i / nu, j / nv)))
        k = self.mat(mat)
        w = nu + 1
        for j in range(nv):
            for i in range(nu):
                if keep and not keep((i + .5) / nu, (j + .5) / nv):
                    continue
                self.f.append((b + j * w + i, b + j * w + i + 1, b + (j + 1) * w + i + 1, b + (j + 1) * w + i))
                self.m.append(k)
                self.c.append(col)
                self.uv.append([(i / nu, j / nv), ((i + 1) / nu, j / nv), ((i + 1) / nu, (j + 1) / nv), (i / nu, (j + 1) / nv)])
                self.smooth.append(smooth)

    def tube(self, pts, r, mat, n=8, col=(1, 1, 1)):
        """Round bar through a list of points; r may be a list."""
        n = n if not detail.LOD else max(3, n >> detail.LOD)
        b = len(self.v)
        k = self.mat(mat)
        for i, p in enumerate(pts):
            a, c = pts[max(0, i - 1)], pts[min(len(pts) - 1, i + 1)]
            d = [c[q] - a[q] for q in range(3)]
            l = math.sqrt(sum(q * q for q in d)) or 1
            d = [q / l for q in d]
            up = (0, 0, 1) if abs(d[2]) < .9 else (1, 0, 0)
            s = [d[1] * up[2] - d[2] * up[1], d[2] * up[0] - d[0] * up[2], d[0] * up[1] - d[1] * up[0]]
            l = math.sqrt(sum(q * q for q in s))
            s = [q / l for q in s]
            t = [s[1] * d[2] - s[2] * d[1], s[2] * d[0] - s[0] * d[2], s[0] * d[1] - s[1] * d[0]]
            rr = r[i] if isinstance(r, (list, tuple)) else r
            for q in range(n):
                g = 2 * math.pi * q / n
                self.v.append(tuple(p[e] + rr * (math.cos(g) * s[e] + math.sin(g) * t[e]) for e in range(3)))
        for i in range(len(pts) - 1):
            for q in range(n):
                q1 = (q + 1) % n
                self.f.append((b + i * n + q, b + (i + 1) * n + q, b + (i + 1) * n + q1, b + i * n + q1))
                self.m.append(k)
                self.c.append(col)
                self.uv.append([(q / n, i), (q / n, i + 1), ((q + 1) / n, i + 1), ((q + 1) / n, i)])
                self.smooth.append(True)
        for e, rev in ((0, False), (len(pts) - 1, True)):
            ids = [b + e * n + q for q in range(n)]
            self.f.append(tuple(ids if not rev else ids[::-1]))
            self.m.append(k)
            self.c.append(col)
            self.uv.append([(0, 0)] * n)
            self.smooth.append(False)

    def bar(self, a, b, t, mat, col=(1, 1, 1)):
        self.tube([a, b], t, mat, 4 if t < .012 else 6, col)

    def ball(self, x, y, z, rx, ry, rz, mat, n=16, m=10, col=(1, 1, 1)):
        self.grid(lambda u, v: (x + rx * math.cos(2 * math.pi * u) * math.sin(math.pi * v),
                                y + ry * math.sin(2 * math.pi * u) * math.sin(math.pi * v), z - rz * math.cos(math.pi * v)), n, m, mat, col)

    def add(self, part, at=lambda x, y, z: (x, y, z)):
        """Another mesh put into this one, each point through at()."""
        base = len(self.v)
        self.v += [at(*p) for p in part.v]
        self.f += [tuple(i + base for i in f) for f in part.f]
        self.m += [self.mat(part.mats[k]) for k in part.m]
        self.c += part.c
        self.uv += part.uv
        self.smooth += part.smooth

    def build(self, name):
        if name.startswith(("CC_", "AV_", "CT_X_Mag", "CT_X_Road", "ST_", "PA_", "HG_", "FU_", "DO_", "DC_", "GB_", "RM_", "BR_Room", "DX_ShopFront", "DX_EntryOpen", "DX_Infill", "DX_AcBracket", "DX_Shutter3")):
            import mend
            mend.mend(self)
        me = bpy.data.meshes.new(name)
        me.from_pydata(self.v, [], self.f)
        me.materials.clear()
        for n in self.mats:
            me.materials.append(bpy.data.materials.get(n) or bpy.data.materials.new(n))
        me.polygons.foreach_set("material_index", self.m)
        me.polygons.foreach_set("use_smooth", self.smooth)
        uv = me.uv_layers.new(name="UVMap")
        co, cu = [], []
        import weather
        # The venues (VN_*) bake their own weather into their colours, and the far city wears photographs of old walls; twice would be too much.
        aged = [[detail.NOTHING] * len(f) for f in self.f] if name.startswith(("VN_", "DX_House", "DX_Slab")) else weather.kept(self, detail.wear)
        if name.startswith("RM_"):  # indoors: edges get rubbed bare, but nothing drips on the walls
            aged = [[w if w >= detail.WORN else detail.NOTHING for w in f] for f in aged]
        for f, c, u, w in zip(self.f, self.c, self.uv, aged):
            each = isinstance(c[0], (tuple, list))  # one colour for the face, or one per corner (weather.py)
            for i in range(len(f)):
                q = c[i] if each else c
                co += (q[0], q[1], q[2], w[i])
                cu += u[i] if i < len(u) else (0, 0)
        uv.data.foreach_set("uv", cu)
        at = me.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
        at.data.foreach_set("color", co)
        if name.startswith(("RM_", "BR_", "VN_GB_", "VN_GA_Command", "VN_GA_GroundDoor", "DX_Infill", "DX_AcBracket", "DX_Shutter3")):  # seen from very near: no two faces in one plane
            import bmesh
            import sys
            sys.path.insert(1, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
            import check_doubles
            bm = bmesh.new()
            bm.from_mesh(me)
            for _ in range(3):
                check_doubles.apart(bm)
            bm.to_mesh(me)
            bm.free()
        me.update()
        return bpy.data.objects.new(name, me)


def wobble(x, y, s=0):
    return (math.sin(x * 3.1 + s) + math.sin(y * 4.3 + s * 1.7 + x) + math.sin((x + y) * 7.7 + s * 2.3) * .5) / 2.5


# ---- facade ---------------------------------------------------------------------------------------------------

def opening(m, x0, x1, z0, z1, X0, X1, Z0, Z1, y, t, mat):
    """Wall X0..X1, Z0..Z1 at y (thickness t) with one opening, reveals included."""
    for a, b, c, d in ((X0, x0, Z0, Z1), (x1, X1, Z0, Z1), (x0, x1, Z0, z0), (x0, x1, z1, Z1)):
        if b - a > .004 and d - c > .004:
            m.box(a, b, y, y + t, c, d, mat)


def soft_opening(m, x0, x1, z0, z1, X0, X1, Z0, Z1, y, t, mat, rise=0.0, r=.05):
    """opening() with soft upper corners or an arched head."""
    opening(m, x0, x1, z0, z1, X0, X1, Z0, Z1, y, t, mat)
    detail.head_fill(m, x0, x1, z1, rise, r, y, t, mat)


def door(m, x0, x1, z0, z1, y, mat="PAINTWOOD", lit=True):
    """Door frame with a moulded edge; lit ones stand open on the room, the panelled leaf swung out."""
    pts = [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]
    detail.sweep(m, pts, detail.FRAME[detail.LOD], y, "FRAME")
    if not lit:
        m.box(x0, x1, y, y + .04, z0, z1, mat)
        return
    detail.pane(m, detail.inset(pts, .04), y + .04, "LITWIN", (x0 + x1) / 2 + .3)
    w = (x1 - x0) * .8
    m.box(x0 - .02, x0 + .02, y - w, y, z0 + .01, z1 - .02, mat)
    if detail.LOD < 2:
        for s in (-1, 1):  # panels and a handle on both sides of the leaf
            for a, b in ((.14, .92), (1.06, z1 - z0 - .16)):
                q = [(y - w + .09, z0 + a), (y - .09, z0 + a), (y - .09, z0 + b), (y - w + .09, z0 + b)]
                for d, o in ((.0, .008), (.035, .001)):
                    q = [(p[0] + (d if i in (0, 3) else -d), p[1] + (d if i < 2 else -d)) for i, p in enumerate(q)]
                    f = [(x0 + s * (.02 + o), *p) for p in q]
                    m.face(f if s > 0 else f[::-1], mat)
            if detail.LOD == 0:
                m.tube([(x0 + s * .02, y - w + .06, z0 + 1.0), (x0 + s * .06, y - w + .06, z0 + 1.0), (x0 + s * .062, y - w + .16, z0 + .995)], .009, "STEEL", 6)


def sheet(m, x0, x1, z0, z1, y, mat, pitch=.09, depth=.022, lean=0.0):
    if detail.LOD >= 2:  # ribs finer than a pixel from there
        n, depth = 1, 0.0
    else:
        n = max(4, int((x1 - x0) / pitch * (6, 4)[detail.LOD]))
    m.grid(lambda u, v: (x0 + (x1 - x0) * u, y + lean * v + depth * math.sin(2 * math.pi * u * (x1 - x0) / pitch), z0 + (z1 - z0) * v), n, 1, mat)


def loggia(kind):
    m = Mesh()
    d = 1.42
    m.box(-1.5, 1.5, 0, d, -.04, 0.0, "CONC")
    m.box(-1.5, 1.5, .1, d, 2.76, 2.8, "FINISH")
    m.box(-1.5, -1.42, .05, d, 0, 2.78, "FINISH")
    m.box(1.42, 1.5, .05, d, 0, 2.78, "FINISH")
    if kind == "A":
        opening(m, -1.05, -.15, 0, 2.15, -1.42, .05, 0, 2.78, d - .1, .1, "FINISH")
        soft_opening(m, .25, 1.2, .85, 2.15, .05, 1.42, 0, 2.78, d - .1, .1, "FINISH")
        door(m, -1.05, -.15, 0, 2.15, d - .06)
        detail.window(m, .25, 1.2, .85, 2.15, d - .05, 2, shift=-.1)
        detail.sill(m, .2, 1.25, .86, d - .1, .06)
    else:
        soft_opening(m, -1.0, 1.0, 0, 2.3, -1.42, 1.42, 0, 2.78, d - .1, .1, "FINISH", .22)
        detail.window(m, -1.0, 1.0, 0.02, 2.3, d - .05, 4, .22, .02, transom=.8)
    m.tube([(.3, .8, 2.76), (.3, .8, 2.5)], .006, "CABLE", 5)
    detail.shade(m, .3, .8, 2.44, .15, .075)
    detail.bulb(m, .3, .8, 2.46, .036, .1, 12)
    m.box(-1.3, -.95, .9, 1.25, 0, .8, "GOODS", (.32, .22, .14))
    m.box(.9, 1.3, .7, 1.1, 0, .45, "GOODS", (.2, .26, .3))
    m.box(.95, 1.25, .75, 1.05, .45, .8, "GOODS", (.45, .4, .3))
    return m


def door_wall():
    m = Mesh()
    opening(m, -1.1, -.2, 0, 2.2, -1.5, .1, 0, 2.8, 0, .2, "FINISH")
    soft_opening(m, .3, 1.2, .9, 2.2, .1, 1.5, 0, 2.8, 0, .2, "FINISH")
    door(m, -1.1, -.2, 0, 2.2, .1)
    detail.window(m, .3, 1.2, .9, 2.2, .1, 2, shift=0)
    detail.sill(m, .22, 1.28, .905, 0, .1, brackets=2)
    detail.sill(m, -1.2, -.1, 2.32, 0, .16)  # drip stone over the door
    # Bulkhead lamp: a cast back plate, domed glass, a wire guard.
    detail.turned(m, .07, 0, 2.28, [(.1, 0), (.1, .02), (.085, .034), (.07, .036)], "IRON", 18, "y")
    detail.turned(m, .07, -.03, 2.28, [(.07, 0), (.068, .03), (.05, .062), (.022, .078), (0, .08)], "BULBGLASS", 16, "y")
    for k in range(3 if detail.LOD == 0 else 0):
        a = math.pi * k / 3 + .5
        c, sn = math.cos(a), math.sin(a)
        m.tube([(.07 + .085 * c, -.03, 2.28 + .085 * sn), (.07 + .075 * c, -.085, 2.28 + .075 * sn), (.07, -.122, 2.28), (.07 - .075 * c, -.085, 2.28 - .075 * sn), (.07 - .085 * c, -.03, 2.28 - .085 * sn)], .005, "IRON", 5)
    return m


def window_a():
    m = Mesh()
    soft_opening(m, -1.15, 1.15, .95, 2.3, -1.5, 1.5, 0, 2.8, 0, .2, "FINISH", 0, .09)
    detail.window(m, -1.15, 1.15, .95, 2.3, .1, 4, r=.09)
    detail.sill(m, -1.25, 1.25, .955, 0, .11, brackets=4)
    detail.sill(m, -1.28, 1.28, 2.46, 0, .1)  # drip stone
    return m


def window_b():
    m = Mesh()
    for s in (-1, 1):
        c = .72 * s
        soft_opening(m, c - .38, c + .38, .85, 2.25, min(0, 1.5 * s), max(0, 1.5 * s), 0, 2.8, 0, .2, "FINISH", .13)
        detail.window(m, c - .38, c + .38, .85, 2.25, .1, 2, .13, .02, transom=.68, shift=0)
        detail.sill(m, c - .45, c + .45, .855, 0, .1, brackets=2)
        # A flat arch of cast stone over the head.
        if detail.LOD < 2:
            top = [p for p in detail.outline(c - .38, c + .38, .85, 2.25, .02, .13) if p[1] > 2.1]
            for (ax, az), (bx, bz) in zip(top, top[1:]):
                q = lambda x, z, o, up: (c + (x - c) * (1 + up), -o, z + up * .62)
                m.face([q(bx, bz, .035, .0), q(ax, az, .035, .0), q(ax, az, .035, .16), q(bx, bz, .035, .16)], "CONC")
                m.face([q(bx, bz, .035, .16), q(ax, az, .035, .16), q(ax, az, 0, .17), q(bx, bz, 0, .17)], "CONC")
                m.face([q(ax, az, .035, 0), q(bx, bz, .035, 0), q(bx, bz, 0, 0), q(ax, az, 0, 0)], "CONC")
        for q in (-1, 1):  # louvred shutters, not all square to the wall
            a = c + q * .38
            swing = .1 + .12 * (q * s + 1)
            at = lambda t, o: (a + q * .34 * t, -.02 - swing * t - o)
            if detail.LOD >= 2:
                f = [(*at(0, 0), .86), (*at(1, 0), .86), (*at(1, 0), 2.18), (*at(0, 0), 2.18)]
                m.face(f if q > 0 else f[::-1], "SHUTTERWOOD")
                continue
            for i in range(17):
                z = .93 + i * .072
                f = [(*at(.1, .02), z), (*at(.9, .02), z), (*at(.9, -.008), z + .062), (*at(.1, -.008), z + .062)]
                m.face(f if q > 0 else f[::-1], "SHUTTERWOOD")
            for t0, t1, z0, z1 in ((0, .12, .86, 2.2), (.88, 1, .86, 2.2), (.12, .88, .86, .93), (.12, .88, 2.13, 2.2), (.12, .88, 1.5, 1.56)):
                lo, hi = [(*at(t, .028), z) for t, z in ((t0, z0), (t1, z0), (t1, z1), (t0, z1))], [(*at(t, -.01), z) for t, z in ((t0, z0), (t1, z0), (t1, z1), (t0, z1))]
                for f in [lo, hi[::-1]] + [[hi[i], hi[(i + 1) % 4], lo[(i + 1) % 4], lo[i]] for i in range(4)]:
                    m.face(f if q > 0 else f[::-1], "SHUTTERWOOD")
            if detail.LOD == 0:
                for z in (1.0, 2.0):  # strap hinges
                    m.tube([(a, -.03, z), (*at(.3, .034), z)], .009, "IRON", 5)
    return m


def louvre():
    m = Mesh()
    opening(m, -1.3, 1.3, .3, 2.55, -1.5, 1.5, 0, 2.8, 0, .2, "FINISH")
    m.box(-1.3, 1.3, .18, .2, .3, 2.55, "DARK")
    for i in range(20):
        z = .32 + i * .112
        m.box(-1.3, 1.3, .0, .012, z, z + .02, "RUST")
        m.face([(-1.3, .0, z), (1.3, .0, z), (1.3, .13, z + .1), (-1.3, .13, z + .1)], "LOUVRE")
    for x in (-1.3, -.45, .42, 1.27):
        m.box(x, x + .035, -.02, .14, .3, 2.55, "RUST")
    return m


def wall3():
    m = Mesh()
    m.box(-1.5, 1.5, 0, .2, 0, 2.8, "FINISH")
    m.box(.5, .8, -.03, 0, 2.1, 2.35, "RUST")
    return m


def leaf_louvred(m, x0, x1, z0, z1, y, mat="SHUTTERWOOD"):
    """A louvred shutter leaf, shut: stiles, rails and slats."""
    for a, b, c, d in ((x0, x0 + .06, z0, z1), (x1 - .06, x1, z0, z1), (x0 + .06, x1 - .06, z0, z0 + .09), (x0 + .06, x1 - .06, z1 - .07, z1), (x0 + .06, x1 - .06, (z0 + z1) / 2 - .035, (z0 + z1) / 2 + .035)):
        detail.bevel_box(m, a, b, y - .036, y, c, d, mat, .006)
    m.box(x0 + .06, x1 - .06, y - .004, y, z0 + .09, z1 - .07, "DARK")
    n = (18, 12, 8, 5)[detail.LOD]
    for k in range(n):
        z = z0 + .1 + (z1 - z0 - .2) * k / n
        if abs(z + .03 - (z0 + z1) / 2) > .06:
            m.face([(x0 + .06, y - .03, z), (x1 - .06, y - .03, z), (x1 - .06, y - .006, z + .055), (x0 + .06, y - .006, z + .055)], mat)


def screws(m, x0, x1, z, y, step=.27):
    if detail.LOD == 0:
        for k in range(int((x1 - x0) / step) + 1):
            detail.turned(m, x0 + k * step, y, z, [(.017, 0), (.017, .004), (.009, .006), (.009, .013), (0, .014)], "STEEL", 6, "y")


def infill(kind):
    """What people build to close a balcony or an empty bay: always a wall of parts with an opening in it, never one sheet.
    0 parapet with casements, 1 corrugated iron in an angle-iron frame, 2 brick with a window (finish 1), 3 louvred shutters over boards, 4 steel glazing."""
    m = Mesh()
    if kind == 0:
        detail.bevel_box(m, -1.5, 1.5, 0, .2, 0, .9, "FINISH", .012)
        detail.sill(m, -1.5, 1.5, .955, 0, .09, brackets=0)
        for x in (-1.5, 1.42):
            m.box(x, x + .08, 0, .14, .9, 2.8, "FINISH")
        detail.window(m, -1.42, 1.42, .95, 2.16, .07, 5, r=.0, transom=.74, shift=0)
        detail.bevel_box(m, -1.5, 1.5, .0, .1, 2.16, 2.24, "FRAME", .01)
        sheet(m, -1.42, 1.42, 2.24, 2.76, .06, "SHEET", pitch=.076, depth=.014)
        m.box(-1.5, 1.5, .1, .14, 2.24, 2.8, "DARK")
        detail.bevel_box(m, -1.5, 1.5, -.01, .1, 2.72, 2.8, "FRAME", .01)
        for x in (-.72, .0, .72):
            m.box(x - .018, x + .018, .02, .05, 2.24, 2.73, "FRAME")
        screws(m, -1.35, 1.35, 2.3, .045)
        screws(m, -1.35, 1.35, 2.66, .045)
    elif kind == 1:
        m.box(-1.5, 1.5, .12, .16, 0, .96, "DARK")
        m.box(-1.5, 1.5, .12, .16, 2.12, 2.8, "DARK")
        for x0, x1, y in ((-1.46, -.46, .05), (-.52, .5, .03), (.44, 1.46, .05)):  # lapped sheets, none quite the same length
            sheet(m, x0, x1, .02, .96, y, "SHEET")
        for x0, x1, y in ((-1.46, .02, .03), (-.04, 1.46, .05)):
            sheet(m, x0, x1, 2.12, 2.77, y, "SHEET")
        for z, h in ((.0, .05), (.47, .04), (.93, .06), (2.1, .06), (2.74, .06)):  # angle iron across, posts behind and before
            m.box(-1.5, 1.5, -.012, .0, z, z + h, "RUST")
            m.box(-1.5, 1.5, -.012, .05, z + h - .008, z + h, "RUST")
            screws(m, -1.4, 1.4, z + h * .45, -.012)
        for x in (-1.5, .36, 1.45):
            m.box(x, x + .05, -.02, .1, 0, 2.8, "RUST")
        detail.window(m, -1.45, .36, .99, 2.1, .05, 3, r=0, transom=0, shift=-.3)
        m.box(.41, 1.45, .12, .14, .99, 2.1, "DARK")
        n = (12, 12, 8, 5)[detail.LOD]
        for k in range(n):
            z = 1.0 + 1.08 * k / n
            m.face([(.41, .0, z), (1.45, .0, z), (1.45, .09, z + .085), (.41, .09, z + .085)], "LOUVRE")
        m.box(.91, .94, -.01, .06, .99, 2.1, "RUST")
    elif kind == 2:
        x0, x1, z0, z1 = -1.22, .42, .92, 2.2
        opening(m, x0, x1, z0, z1, -1.5, 1.5, 0, 2.74, .03, .17, "FINISH")
        m.box(-1.5, 1.5, .04, .2, 2.74, 2.8, "CONC")  # mortar pushed in under the slab
        detail.bevel_box(m, x0 - .18, x1 + .18, .012, .2, z1, z1 + .17, "CONC", .012)
        detail.sill(m, x0 - .08, x1 + .08, z0 + .005, .03, .1, brackets=2)
        detail.window(m, x0, x1, z0, z1, .12, 3, r=0, transom=.7, shift=-.4)
        # Every tenth course a tie course of headers stands a finger proud; a small grate airs the kitchen.
        for z in (.42, 2.52):
            for k in range((26, 13, 1, 1)[detail.LOD]):
                w = 3.0 / (26, 13, 1, 1)[detail.LOD]
                m.box(-1.5 + k * w + .008, -1.5 + (k + 1) * w - .008, .015, .03, z, z + .07, "FINISH", (.86, .84, .82) if k % 3 else (.7, .66, .62))
        m.box(.78, 1.22, .0, .03, 2.0, 2.3, "RUST")
        m.box(.81, 1.19, -.004, .0, 2.03, 2.27, "DARK")
        for k in range(7):
            m.face([(.8, -.004, 2.035 + k * .034), (1.2, -.004, 2.035 + k * .034), (1.2, -.028, 2.03 + k * .034), (.8, -.028, 2.03 + k * .034)], "RUST")
    elif kind == 3:
        m.box(-1.5, 1.5, .12, .18, 0, .9, "DARK")
        n = 15
        for k in range(n):  # boards with gaps
            a = -1.46 + 2.92 * k / n
            t = .82 + .3 * ((k * 7) % 5) / 5
            detail.bevel_box(m, a + .004, a + 2.92 / n - .004, .03 + .006 * (k % 3), .07, .04, .84, "SHUTTERWOOD", .008, (t, t, t))
        for z in (.0, .84):
            detail.bevel_box(m, -1.5, 1.5, -.005, .16, z, z + .08, "FRAME", .01)
        for x in (-1.5, 1.42):
            detail.bevel_box(m, x, x + .08, -.005, .16, 0, 2.8, "FRAME", .01)
        detail.window(m, -1.42, 1.42, .92, 2.2, .1, 4, r=0, transom=0, shift=0)
        detail.bevel_box(m, -1.42, 1.42, -.005, .16, 2.2, 2.28, "FRAME", .01)
        detail.window(m, -1.42, 1.42, 2.28, 2.74, .08, 5, r=0, transom=0, shift=0)
        m.box(-1.5, 1.5, .0, .16, 2.74, 2.8, "FRAME")
        leaf_louvred(m, -1.42, -.72, .93, 2.19, .06)
        leaf_louvred(m, .72, 1.42, .93, 2.19, .06)
        for x, turn in ((-.72, -1), (.72, 1)):  # the inner leaves stand open over the outer ones
            leaf_louvred(m, min(x, x + turn * .62), max(x, x + turn * .62), .93, 2.19, .015)
    else:
        cols, rows = 5, ((0, .78), (.78, 1.62), (1.62, 2.24), (2.24, 2.8))
        w = 3.0 / cols
        for i in range(cols):
            a, b = -1.5 + i * w, -1.5 + (i + 1) * w
            q = [(a + .03, .06, .05), (b - .03, .06, .05), (b - .03, .06, .75), (a + .03, .06, .75)]
            mid = ((a + b) / 2, .02, .4)  # pressed panels, folded to a shallow point so that they stay stiff
            for k in range(4):
                m.face([q[k], q[(k + 1) % 4], mid], "SHEET")
        detail.pane(m, [(-1.47, .8), (1.47, .8), (1.47, 2.77), (-1.47, 2.77)], .075, "LITWIN", 0)
        for i in range(cols + 1):
            x = -1.5 + i * w
            m.box(max(-1.5, x - .022), min(1.5, x + .022), .0, .09, 0, 2.8, "FRAME")
        for z in (0, .78, 1.62, 2.24, 2.77):
            m.box(-1.5, 1.5, .01, .085, max(0, z - .02), min(2.8, z + .03), "FRAME")
        for i in (1, 3):  # hopper lights tilted out for air
            a, b = -1.5 + i * w + .03, -1.5 + (i + 1) * w - .03
            for u0, u1, v0, v1 in ((a, a + .035, 0, 1), (b - .035, b, 0, 1), (a, b, 0, .07), (a, b, .93, 1)):
                at = lambda u, v: (u, .0 - .2 * (1 - v), 1.66 + .55 * v)
                m.face([at(u0, v0), at(u1, v0), at(u1, v1), at(u0, v1)], "FRAME")
            m.tube([(a + .02, .0, 1.68), (a + .02, -.19, 1.68)], .006, "STEEL", 5)
            m.tube([(b - .02, .0, 1.68), (b - .02, -.19, 1.68)], .006, "STEEL", 5)
        screws(m, -1.4, 1.4, .8, .008, .3)
    return m


def ac_bracket():
    """Two steel brackets with a rail across, on wall plates: what a cooler stands on. Origin at the wall, under the cooler."""
    m = Mesh()
    for x in (-.28, .28):
        m.box(x - .05, x + .05, -.012, .0, -.36, .03, "STEEL")
        m.box(x - .022, x + .022, -.42, .0, -.04, .0, "STEEL")
        m.tube([(x, -.38, -.03), (x, -.012, -.33)], .014, "STEEL", 6)
        for z in (-.31, -.1):
            detail.turned(m, x + .03, -.012, z, [(.016, 0), (.016, .008), (.008, .01), (.008, .02), (0, .021)], "RUST", 6, "y")
    for y in (-.36, -.1):
        m.box(-.36, .36, y - .02, y + .02, .0, .02, "STEEL")
    return m


def shop(seed):
    r = random.Random(seed)
    m = Mesh()
    opening(m, -1.32, 1.32, 0, 2.75, -1.5, 1.5, 0, 3.6, 0, .25, "FINISH")
    m.box(-1.32, 1.32, .02, .3, 2.75, 3.05, "SHUTTERBOX")
    m.box(-1.5, 1.5, .25, 3.05, -.02, .01, "TILEFLOOR")
    m.box(-1.5, -1.44, .25, 3.05, 0, 3.3, "INTERIOR")
    m.box(1.44, 1.5, .25, 3.05, 0, 3.3, "INTERIOR")
    m.box(-1.5, 1.5, 3.0, 3.05, 0, 3.3, "INTERIOR")
    m.box(-1.5, 1.5, .25, 3.05, 3.2, 3.3, "INTERIOR")
    for y in (1.0, 1.9):  # twin tubes in a tin trough
        m.box(-.66, .66, y - .07, y + .07, 3.14, 3.19, "SHADE")
        for d in (-.035, .035):
            m.tube([(-.6, y + d, 3.115), (.6, y + d, 3.115)], .016, "TUBEGLASS", 8)
            for x in (-.62, .62):
                m.box(x - .02, x + .02, y + d - .02, y + d + .02, 3.09, 3.15, "CERAMIC")
    pal = [(.55, .12, .08), (.7, .45, .1), (.15, .3, .2), (.12, .22, .4), (.6, .55, .45), (.35, .2, .12), (.75, .7, .6), (.4, .08, .15)]
    for side, y0, y1 in ((-1, .5, 2.9), (1, .5, 2.9), (0, 2.6, 2.95)):
        for lvl in range(5):
            z = .25 + lvl * .5
            if side:
                xa, xb = (-1.42, -1.08) if side < 0 else (1.08, 1.42)
                m.box(xa, xb, y0, y1, z - .03, z, "WOOD")
                y = y0 + .03
                while y < y1 - .1:
                    w, h = r.uniform(.07, .24), r.uniform(.12, .38)
                    if r.random() < .85:
                        m.box(xa + .03, xb - .04, y, min(y1, y + w * .92), z, z + h, "GOODS", r.choice(pal))
                    y += w
            else:
                m.box(-1.08, 1.08, y0, y1, z - .03, z, "WOOD")
                x = -1.05
                while x < 1.0:
                    w, h = r.uniform(.07, .26), r.uniform(.12, .38)
                    if r.random() < .85:
                        m.box(x, x + w * .92, y0 + .04, y1, z, z + h, "GOODS", r.choice(pal))
                    x += w
    c = r.uniform(-.4, .4)
    m.box(c - .6, c + .6, .7, 1.2, 0, .95, "WOOD")
    m.box(c - .64, c + .64, .66, 1.24, .95, .99, "PAINTWOOD")
    for _ in range(9):
        x, y = c + r.uniform(-.5, .5), r.uniform(.72, 1.1)
        m.box(x, x + r.uniform(.06, .16), y, y + .1, .99, 1.05 + r.uniform(0, .2), "GOODS", r.choice(pal))
    return m


def shutter():
    m = Mesh()
    opening(m, -1.32, 1.32, 0, 2.75, -1.5, 1.5, 0, 3.6, 0, .25, "FINISH")
    m.box(-1.32, 1.32, -.02, .28, 2.72, 3.05, "SHUTTERBOX")
    n = 36
    m.grid(lambda u, v: (-1.3 + 2.6 * u, .12 - .018 * abs(math.sin(v * n * math.pi)), .02 + 2.72 * v), 1, n * 5, "SHUTTER", smooth=True)
    m.box(-1.3, 1.3, .08, .14, 0, .07, "RUST")
    for x in (-1.31, 1.27):
        m.box(x, x + .04, .05, .16, 0, 2.75, "RUST")
    # A post in the middle that can be lifted out, a band of open slats to see the shop through, lock bars with their padlocks.
    detail.bevel_box(m, -.045, .045, .03, .1, 0, 2.72, "RUST", .01)
    for a, b in ((-1.27, -.045), (.045, 1.27)):
        m.box(a, b, .09, .1, 1.5, 1.98, "DARK")
        for k in range(8):
            z = 1.5 + .062 * k
            m.box(a, b, .075, .094, z, z + .022, "SHUTTER", (.8, .8, .8))
        for i in range(1, 6):
            x = a + (b - a) * i / 6
            m.box(x - .008, x + .008, .07, .092, 1.5, 1.98, "RUST")
        m.box(a, b, .07, .104, .5, .56, "RUST")
        c = (a + b) / 2
        m.box(c - .11, c + .11, .05, .07, .49, .57, "STEEL")
        m.box(c - .03, c + .03, .03, .05, .42, .5, "RAILBRASS")
        m.tube([(c - .018, .04, .5), (c - .018, .04, .53), (c, .04, .545), (c + .018, .04, .53), (c + .018, .04, .5)], .005, "STEEL", 5)
        m.box(c - .09, c + .09, .04, .1, .09, .115, "RUST")
    return m


def entry():
    m = Mesh()
    opening(m, -.95, .55, 0, 2.5, -1.5, 1.5, 0, 3.6, 0, .25, "FINISH")
    m.box(-1.5, 1.5, 3.0, 3.1, 0, 3.6, "INTERIOR")
    m.box(-1.0, -.95, .25, 3.05, 0, 3.4, "INTERIOR")
    m.box(.55, .6, .25, 3.05, 0, 3.4, "INTERIOR")
    m.box(-1, .6, .25, 3.05, 3.3, 3.4, "INTERIOR")
    for i in range(9):
        m.box(-.95, .55, .9 + .25 * i, 3.05, .18 * i, .18 * (i + 1), "CONC")
    detail.turned(m, -.2, .7, 3.22, [(.12, 0), (.125, .02), (.12, .08)], "IRON", 16)
    detail.turned(m, -.2, .7, 3.15, [(0, 0), (.05, .006), (.09, .03), (.11, .07)], "BULBGLASS", 16)
    for i in range(7):  # gate folded back
        m.bar((-.93, .1 - .13 * i, .05), (-.93, .1 - .13 * i, 2.3), .009, "RUST")
    m.bar((-.93, .1, .1), (-.93, -.7, .1), .012, "RUST")
    m.bar((-.93, .1, 2.25), (-.93, -.7, 2.25), .012, "RUST")
    return m


def rail_bars():
    m = Mesh()
    for z, t in ((1.05, .02), (.12, .012), (.92, .009)):
        m.tube([(-.5, 0, z), (.5, 0, z)], t, "RUST", 6)
    for i in range(8):
        m.bar((-.44 + .125 * i, 0, 0.0 if i % 4 == 0 else .12), (-.44 + .125 * i, 0, 1.05), .008, "RUST")
    return m


def rail_mesh():
    m = Mesh()
    for z in (.06, 1.05):
        m.tube([(-.5, 0, z), (.5, 0, z)], .018, "RUST", 6)
    m.bar((-.49, 0, 0), (-.49, 0, 1.05), .016, "RUST")
    for i in range(-10, 11):
        x = i * .1
        for s in (1, -1):
            x0, x1, z0, z1 = x, x + s * .98, .07, 1.05
            pts = []
            for t in (0, 1):
                pts.append((x0 + (x1 - x0) * t, z0 + (z1 - z0) * t))
            (xa, za), (xb, zb) = pts
            lo, hi = 0.0, 1.0
            dx = xb - xa
            for lim in (-.5, .5):
                t = (lim - xa) / dx
                if (dx > 0) == (lim < 0):
                    lo = max(lo, t)
                else:
                    hi = min(hi, t)
            if hi - lo > .05:
                m.bar((xa + dx * lo, 0, za + (zb - za) * lo), (xa + dx * hi, 0, za + (zb - za) * hi), .004, "RUST")
    return m


def rail_sheet():
    m = Mesh()
    sheet(m, -.5, .5, .04, .98, 0, "SHEET")
    m.tube([(-.5, 0, 1.0), (.5, 0, 1.0)], .02, "RUST", 6)
    return m


def rail_concrete():
    m = Mesh()
    m.box(-.5, .5, -.05, .05, 0, .3, "CONC")
    m.box(-.5, .5, -.05, .05, .78, .95, "CONC")
    for i in range(5):
        x = -.4 + .2 * i
        if detail.LOD < 2:  # turned balusters
            detail.turned(m, x, 0, .3, [(.045, 0), (.045, .03), (.026, .05), (.05, .15), (.054, .2), (.03, .33), (.022, .4), (.042, .44), (.042, .48)], "CONC", 10)
        else:
            m.box(x - .045, x + .045, -.03, .03, .3, .78, "CONC")
    detail.bevel_box(m, -.5, .5, -.085, .085, .95, 1.02, "CONC", .016)
    return m


def rail_side():
    m = Mesh()
    for z in (.12, 1.05):
        m.tube([(0, 0, z), (0, -1.1, z)], .015, "RUST", 6)
    for i in range(9):
        m.bar((0, -.12 * i - .1, .0), (0, -.12 * i - .1, 1.05), .008, "RUST")
    return m


def balcony():
    m = Mesh()
    m.box(-1.5, 1.5, -1.13, .02, -.15, 0, "CONC")
    detail.bevel_box(m, -1.5, 1.5, -1.2, -1.12, -.2, .04, "CONC", .014)
    if detail.LOD < 2:
        m.box(-1.5, 1.5, -1.1, -1.06, -.165, -.15, "CONCDARK")  # drip bead
        m.tube([(-1.1, -1.08, -.02), (-1.1, -1.3, -.05)], .022, "RUST", 8)  # spout that wets the front below
        m.box(-1.5, 1.5, -.04, .0, 0, .09, "CONC")
        detail.bevel_box(m, -1.5, 1.5, -.07, .02, -.62, -.52, "CONC", .012)
    for x in (-1.3, 0, 1.3):
        m.face([(x - .06, 0, -.15), (x - .06, -.9, -.15), (x - .06, 0, -.5)], "CONC")
        m.face([(x + .06, 0, -.5), (x + .06, -.9, -.15), (x + .06, 0, -.15)], "CONC")
        m.face([(x - .06, 0, -.5), (x - .06, -.9, -.15), (x + .06, -.9, -.15), (x + .06, 0, -.5)], "CONC")
    return m


def hood():
    m = Mesh()
    n = 200
    m.grid(lambda u, v: (-1.5 + 3 * u, -1.05 * v, .22 - .3 * v + .02 * math.sin(2 * math.pi * u * 33) + .02 * math.sin(u * 9)), n, 2, "SHEET")
    for x in (-1.35, 0, 1.35):
        m.bar((x, 0, -.35), (x, -.95, -.08), .012, "RUST")
    return m


def cage():
    m = Mesh()
    d = .55
    for z in (0, .55, 1.1, 1.65, 2.2, 2.72):
        m.tube([(-1.48, 0, z), (-1.48, -d, z), (1.48, -d, z), (1.48, 0, z)], .009, "RUST", 5)
    for i in range(23):
        x = -1.48 + 2.96 * i / 22
        m.bar((x, -d, 0), (x, -d, 2.72), .007, "RUST")
    for s in (-1, 1):
        for i in range(4):
            m.bar((1.48 * s, -d * i / 4, 0), (1.48 * s, -d * i / 4, 2.72), .007, "RUST")
    m.box(-1.5, 1.5, -d - .05, 0, 2.72, 2.74, "SHEET")
    r = random.Random(5)
    for _ in range(9):
        x = r.uniform(-1.35, 1.2)
        m.box(x, x + r.uniform(.12, .35), -d + .05, -d + .35, .01, r.uniform(.15, .5), "GOODS",
              r.choice([(.3, .2, .12), (.15, .25, .3), (.5, .45, .35), (.4, .1, .08)]))
    return m


def grille():
    m = Mesh()
    for i in range(17):
        x = -1.2 + .15 * i
        m.bar((x, -.12, 0), (x, -.12, 1.5), .007, "RUST")
    for z in (0, .5, 1.0, 1.5):
        m.tube([(-1.2, 0, z), (-1.2, -.12, z), (1.2, -.12, z), (1.2, 0, z)], .009, "RUST", 5)
    return m


def window_small(kind=0):
    """A window set on a plain wall. 0 a casement in a moulded surround, 1 an arched one with a leaf standing open,
    2 one behind a bellied iron grille with pots on its floor."""
    m = Mesh()
    rise = .2 if kind == 1 else 0.0
    detail.architrave(m, -.52, .52, 1.0, 2.24, 0, "CONC", .1, rise, .04, 1.35)
    detail.window(m, -.52, .52, 1.0, 2.24, -.03, 2 if kind != 2 else 3, rise, .04, transom=.72 if kind != 2 else 0)
    detail.sill(m, -.7, .7, .96, 0, .15, brackets=2)
    if detail.LOD >= 2:
        return m
    if kind == 0:
        detail.sill(m, -.72, .72, 2.42, 0, .15)
    elif kind == 1:
        c, sn = math.cos(.95), math.sin(.95)  # the open leaf
        at = lambda u, o: (.5 + .47 * u * c, -.09 - .47 * u * sn - o)
        for u0, u1, z0, z1 in ((0, .1, 1.05, 1.88), (.9, 1, 1.05, 1.88), (.1, .9, 1.05, 1.1), (.1, .9, 1.83, 1.88)):
            f = [(*at(u0, 0), z0), (*at(u1, 0), z0), (*at(u1, 0), z1), (*at(u0, 0), z1)]
            g = [(x + .03 * sn, y + .03 * c, z) for x, y, z in f]
            for q in [f, g[::-1]] + [[g[i], g[(i + 1) % 4], f[(i + 1) % 4], f[i]] for i in range(4)]:
                m.face(q, "FRAME")
        f = [(*at(.1, -.015), 1.1), (*at(.9, -.015), 1.1), (*at(.9, -.015), 1.83), (*at(.1, -.015), 1.83)]
        m.face(f, "PANE")
        m.face(f[::-1], "PANE")
    else:
        n = 9 if detail.LOD == 0 else 7
        for i in range(n):
            x = -.6 + 1.2 * i / (n - 1)
            m.tube([(x, -.06, 2.3), (x, -.17, 2.24), (x, -.18, 1.75), (x, -.3, 1.3), (x, -.32, 1.06), (x, -.06, 1.0)], .0075, "IRON", 5)
        for y, z in ((-.17, 2.24), (-.18, 1.75), (-.31, 1.28), (-.32, 1.06)):
            m.tube([(-.6, 0, z), (-.6, y, z), (.6, y, z), (.6, 0, z)], .0085, "IRON", 5)
        r = random.Random(4)
        for x in (-.4, -.05, .33):
            detail.turned(m, x, -.2, 1.06, [(.05, 0), (.07, .11), (.078, .115), (.078, .135), (.066, .135), (.06, .12), (0, .12)], "CERAMIC", 12)
            for _ in range(16 if detail.LOD == 0 else 7):
                g, l = r.uniform(0, 6.283), r.uniform(.1, .24)
                tip = (x + l * .8 * math.cos(g), -.2 + l * .5 * math.sin(g), 1.18 + l * r.uniform(.4, 1.2))
                m.face([(x, -.2, 1.17), (x + .4 * l * math.cos(g) - .03 * math.sin(g), -.2 + .3 * l * math.sin(g) + .03 * math.cos(g), 1.2 + l * .5), tip,
                        (x + .4 * l * math.cos(g) + .03 * math.sin(g), -.2 + .3 * l * math.sin(g) - .03 * math.cos(g), 1.2 + l * .5)], "LEAF", (r.uniform(.7, 1.2),) * 3)
    return m


# ---- what fifty years leave on a wall: small pieces laid over any front by rule ------------------------------------------

def brick_patch(kind):
    """Render fallen off: a hollow ragged at its rim, the bricks behind it each set a little differently, some gone."""
    r = random.Random(40 + kind)
    m = Mesh()
    m.hulls = []  # flat on the wall, or over everybody's head
    W, H = ((.95, .7), (.6, 1.05), (1.25, .5))[kind]
    lobes = [(r.uniform(.05, .13), r.uniform(0, 6.3)) for _ in range(5)]
    n = {0: 34, 1: 20, 2: 12, 3: 8}[detail.LOD]

    def rim(a, k):
        s = 1 + sum(h * math.sin((q + 2) * a + g) for q, (h, g) in enumerate(lobes)) + (.05 * math.sin(a * 13 + kind) if detail.LOD < 2 else 0)
        return W / 2 * s * k * math.cos(a), H / 2 * s * k * math.sin(a)
    ring = [2 * math.pi * i / n for i in range(n)]
    steps = [(1.07, 0.0), (1.03, -.009), (1.0, -.014), (.985, -.003)] if detail.LOD < 2 else [(1.1, 0), (1.0, -.018)]
    for (ka, ya), (kb, yb) in zip(steps, steps[1:]):  # curled lip of old render
        for a, b in zip(ring, ring[1:] + ring[:1]):
            (ax, az), (bx, bz), (cx, cz), (dx, dz) = rim(a, ka), rim(b, ka), rim(b, kb), rim(a, kb)
            m.face([(ax, ya, az), (bx, ya, bz), (cx, yb, cz), (dx, yb, dz)], "CONC")
    m.face([(x, -.002, z) for x, z in (rim(a, .99) for a in ring)], "CONCDARK")  # mortar bed
    if detail.LOD < 3:
        z, row = -H * .75, 0
        while z < H * .75:
            x = -W * .8 + (.11 if row % 2 else 0)
            while x < W * .8:
                a = math.atan2((z + .032) / H, (x + .1) / W)
                ex, ez = rim(a, .93)
                if math.hypot(x + .1, z + .032) < math.hypot(ex, ez) - .05 and r.random() > .08:
                    o, t = r.uniform(.004, .013), r.uniform(-.003, .003)
                    detail.bevel_box(m, x, x + .205, -o, .01, z + t, z + .062 + t, "BRICK", .005) if detail.LOD == 0 else m.box(x, x + .205, -o, .01, z, z + .062, "BRICK", skip="+y")
                x += .22
            z += .075
            row += 1
    return m


def wall_vent():
    m = Mesh()
    m.hulls = []  # flat on the wall, or over everybody's head
    detail.bevel_box(m, -.17, .17, -.025, .01, -.12, .12, "CONC", .008)
    if detail.LOD < 2:
        for i in range(6):
            z = -.09 + .031 * i
            m.face([(-.14, -.03, z), (.14, -.03, z), (.14, -.045, z - .004), (-.14, -.045, z - .004)][::-1], "RUST")
            m.face([(-.14, -.045, z - .004), (.14, -.045, z - .004), (.14, -.027, z + .022), (-.14, -.027, z + .022)], "RUST")
    m.box(-.145, .145, -.0265, -.024, -.1, .1, "DARK")
    detail.bevel_box(m, -.19, .19, -.075, .01, .12, .145, "CONC", .008)
    return m


def tie_plate():
    """End of an iron rod that holds the old walls together: a cast star with a boss and a nut."""
    m = Mesh()
    m.hulls = []  # flat on the wall, or over everybody's head
    k = 5
    pts = [((.17 if i % 2 == 0 else .07) * math.sin(math.pi * i / k), (.17 if i % 2 == 0 else .07) * math.cos(math.pi * i / k)) for i in range(2 * k)]
    for i in range(2 * k):
        (ax, az), (bx, bz) = pts[i], pts[(i + 1) % (2 * k)]
        m.face([(0, -.04, 0), (bx, -.016, bz), (ax, -.016, az)][::-1], "RUST")
        m.face([(ax, -.016, az), (bx, -.016, bz), (bx, 0, bz), (ax, 0, az)][::-1], "RUST")
    if detail.LOD < 2:
        detail.turned(m, 0, -.03, 0, [(.045, 0), (.04, .02), (.03, .026)], "IRON", 14, "y")
        detail.turned(m, 0, -.05, 0, [(.024, 0), (.024, .022), (0, .024)], "RUST", 6, "y")
        m.tube([(0, -.06, 0), (0, -.1, 0)], .01, "RUST", 7)
    return m


def conduit():
    """Three metres of wiring in two thin pipes with clips, a bend and a box whose lid hangs by one screw."""
    m = Mesh()
    m.hulls = []  # flat on the wall, or over everybody's head
    for x, r_ in ((-.05, .013), (.0, .017)):
        m.tube([(x, -.03, 0), (x, -.03, 1.2), (x + .0, -.03, 2.35), (x + .02, -.03, 2.45), (x + .1, -.03, 2.52), (x + .5, -.03, 2.53 + x * .6)], r_, "PIPE", 8)
    if detail.LOD < 2:
        for z in (.25, .95, 1.75, 2.25):
            m.box(-.085, .035, -.052, -.046, z, z + .022, "RUST")
            for x in (-.085, .029):
                m.box(x, x + .006, -.052, 0, z, z + .022, "RUST")
    detail.bevel_box(m, -.13, .09, -.095, .0, 1.32, 1.62, "FRAME", .008)
    detail.bevel_box(m, -.14, .1, -.108, -.094, 1.31, 1.63, "FRAME", .006)
    if detail.LOD == 0:
        for x, z in ((-.12, 1.33), (.08, 1.33), (-.12, 1.61), (.08, 1.61)):
            m.ball(x, -.109, z, .007, .004, .007, "STEEL", 7, 4)
        m.tube([(-.03, -.05, 1.32), (-.06, -.07, 1.1), (-.12, -.05, .98), (-.2, -.035, 1.02)], .006, "CABLE", 5)
    return m


def rain_head():
    """Hopper at the top of a downpipe: folded tin, beads, straps, a lip where it has spilled over for years."""
    m = Mesh()
    m.hulls = []  # flat on the wall, or over everybody's head
    a, b = [(-.17, -.24), (.17, -.24), (.17, -.0), (-.17, -.0)], [(-.07, -.18), (.07, -.18), (.07, -.06), (-.07, -.06)]
    for (z0, p), (z1, q) in zip([(0, b), (.16, a), (.34, a)], [(.16, a), (.34, a), (.36, [(x * 1.06, y * 1.04) for x, y in a])]):
        for i in range(4):
            j = (i + 1) % 4
            m.face([(*p[i], z0), (*p[j], z0), (*q[j], z1), (*q[i], z1)], "PIPE")
    m.face([(x, y, .3) for x, y in a], "DARK")
    if detail.LOD < 2:
        for z in (.16, .345):
            m.tube([(-.17, 0, z), (-.17, -.24, z), (.17, -.24, z), (.17, 0, z)], .009, "PIPE", 6)
        m.box(-.24, .24, -.012, 0, .2, .235, "RUST")
    detail.turned(m, 0, -.12, -.12, [(.055, 0), (.055, .1), (.075, .11), (.075, .135)], "PIPE", 12)
    return m


def pipe(r, flange, horizontal=False):
    m = Mesh()
    t = (lambda z: (z - .5, 0, 0)) if horizontal else (lambda z: (0, 0, z))
    length = 1.0 if horizontal else 3.0
    m.tube([t(0), t(length)], r, "PIPE", 12)
    for z in ((.12,) if horizontal else (.35, 1.9)):
        m.tube([t(z), t(z + .05)], r + flange, "PIPE", 12)
        a = t(z + .025)
        m.box(a[0] - .02, a[0] + .02, 0, .17, a[2] - .02, a[2] + .02, "RUST")
    return m


# ---- stalls ---------------------------------------------------------------------------------------------------

def stall_frame():
    r = random.Random(3)
    m = Mesh()
    for x in (-1.45, 1.45):
        m.tube([(x, 0, 0), (x + .02, .01, 1.2), (x, 0, 2.42)], .032, "WOODPOLE", 8)
        m.tube([(x, 2.45, 0), (x, 2.45, 2.85)], .034, "WOODPOLE", 8)
        m.tube([(x, -.3, 2.32), (x, 2.55, 2.84)], .022, "WOODPOLE", 7)
    for y, z in ((-.02, 2.36), (1.2, 2.6), (2.45, 2.82)):
        m.tube([(-1.6, y, z), (0, y, z - .03), (1.6, y, z)], .022, "WOODPOLE", 7)
    m.tube([(-1.45, 0, 1.75), (-1.0, 0, 2.36)], .014, "WOODPOLE", 6)
    m.tube([(1.45, 0, 1.75), (1.0, 0, 2.36)], .014, "WOODPOLE", 6)
    for x in (-1.45, 1.45):  # lashings, wound turn by turn, and the knuckles of the pole
        for z0, turns in ((2.29, 8), (1.72, 5), (1.16, 6), (.34, 4)):
            m.tube([(x + .01 + .037 * math.cos(g), .004 + .037 * math.sin(g), z0 + .013 * g / 6.283) for g in [k * .7 for k in range(int(turns * 9))]], .0068, "ROPE", 5)
            m.tube([(x + .046, -.01, z0 + .03), (x + .06, -.03, z0 - .02), (x + .052, -.028, z0 - .07)], .004, "ROPE", 4)
        for z in (.2, .62, .98, 1.46, 1.98):
            m.tube([(x + .012, .006, z - .008), (x + .012, .006, z), (x + .012, .006, z + .008)], [.033, .038, .033], "WOODPOLE", 9)
    for _ in range(4):
        x = r.uniform(-1.3, 1.3)
        m.tube([(x, 0, 2.36), (x + .02, -.02, 2.1), (x + .01, -.01, r.uniform(1.7, 2.0))], .005, "ROPE", 4)
    return m


def tarp(seed):
    r = random.Random(seed)
    p = [r.uniform(0, 6.3) for _ in range(8)]
    amp = r.uniform(.06, .13)
    m = Mesh()

    def fn(u, v):
        x = -1.62 + 3.24 * u
        y = -.55 + 3.2 * v
        z = .02 + .53 * max(0, v - .06) / .94
        bay = abs(math.sin(math.pi * ((u * 3.24 - .17) / 2.9))) if 0.05 < u < .95 else 0
        z -= amp * 1.7 * bay * (math.sin(math.pi * min(1, v * 2.2)) if v < .45 else math.sin(math.pi * (v - .4) / .62) * .8)
        z += .025 * math.sin(u * 17 + p[0] + v * 3) * math.sin(v * 5 + p[1]) + .012 * math.sin(u * 41 + v * 23 + p[2]) + .008 * math.sin(v * 60 + u * 14 + p[6])
        if v < .1:  # front flap hangs and flutters
            k = (.1 - v) / .1
            z -= k * (.2 + .05 * math.sin(u * 9 + p[3]) + .03 * math.sin(u * 31 + p[4]))
            y += k * (.2 + .05 * math.sin(u * 21 + p[5]))
        for e, side in ((u, -1), (1 - u, 1)):
            if e < .05:
                k = (.05 - e) / .05
                z -= k * (.14 + .06 * math.sin(v * 11 + p[7]))
                x -= side * k * .1
        return x, y, z
    torn = [(r.uniform(.05, .95), r.uniform(0, .05), r.uniform(.01, .035)) for _ in range(6)]
    for k in range(1, 12):  # cord ends still tied in the eyelets
        if r.random() < .6:
            x, y, z = fn((k - .5) / 12, .01)
            ends = r.uniform(.06, .3)
            m.tube([(x, y - .012, z), (x + r.uniform(-.02, .02), y - .03, z - ends * .5), (x + r.uniform(-.04, .04), y - .02, z - ends)], .0045, "ROPE", 4)
    m.grid(fn, 110, 90, "TARP", keep=lambda u, v: not any(abs(u - a) < c * (1 - v / .09) for a, _, c in torn if v < .08))
    return m


def table(kind):
    r = random.Random(1)
    m = Mesh()
    h = {"plank": .8, "metal": .8, "bar": .98}[kind]
    d = {"plank": .46, "metal": .5, "bar": .34}[kind]
    if kind == "metal":
        m.box(-1.5, 1.5, -d, d, h - .05, h - .02, "STEEL")
        for a, b, c, e in ((-1.5, 1.5, -d, -d + .02), (-1.5, 1.5, d - .02, d), (-1.5, -1.48, -d, d), (1.48, 1.5, -d, d)):
            m.box(a, b, c, e, h - .1, h + .06, "STEEL")
    else:
        y = -d
        while y < d - .02:
            w = r.uniform(.12, .2)
            m.box(-1.5 + r.uniform(-.03, .03), 1.5 + r.uniform(-.03, .03), y, min(d, y + w - .008), h - .04 + r.uniform(-.004, .004), h, "WOOD")
            y += w
    if kind == "bar":
        x = -1.48
        while x < 1.45:
            w = r.uniform(.14, .22)
            m.box(x, x + w - .01, -d + .1, -d + .125, .04 + r.uniform(0, .04), h - .04, "PLANKS")
            x += w
        m.box(-1.5, 1.5, .02, .3, .5, .53, "WOOD")
        m.box(-1.5, 1.5, d - .1, d + .05, h, h + .02, "STEEL")
    else:
        for x in (-1.4, 0, 1.4):
            for y in (-d + .06, d - .06):
                m.box(x - .03, x + .03, y - .03, y + .03, 0, h - .04, "WOOD")
        m.box(-1.45, 1.45, -d + .1, d - .1, .22, .25, "WOOD")
        for _ in range(8):
            x = r.uniform(-1.4, 1.1)
            m.box(x, x + r.uniform(.2, .4), -.3, .25, .25, r.uniform(.4, .62), "GOODS", r.choice([(.3, .2, .12), (.1, .2, .28), (.5, .42, .3)]))
    return m


def fish(m, x, y, z, yaw, length, col, r):
    c, s = math.cos(yaw), math.sin(yaw)
    lie = r.uniform(-.25, .25)

    def at(a, w, h):  # a along body, w dorsal axis (lies flat), h up
        a *= length
        w *= length
        h *= length
        w += .06 * length * math.sin(a / length * 3 + lie * 6)
        return x + a * c - w * s, y + a * s + w * c, z + h
    prof = [(-.5, .004), (-.47, .035), (-.4, .075), (-.28, .118), (-.1, .138), (.08, .118), (.25, .068), (.36, .034), (.41, .03)]
    n = 14
    b = len(m.v)
    k = m.mat("FISH")
    for a, w in prof:
        for q in range(n):
            g = 2 * math.pi * q / n
            m.v.append(at(a, w * math.cos(g) * 1.12, .055 * length / length * (w / .138) ** .7 * math.sin(g) + .05))
    for i in range(len(prof) - 1):
        for q in range(n):
            q1 = (q + 1) % n
            m.f.append((b + i * n + q, b + i * n + q1, b + (i + 1) * n + q1, b + (i + 1) * n + q))
            m.m.append(k)
            m.c.append(col)
            va, vb = .5 + .5 * math.cos(2 * math.pi * q / n), .5 + .5 * math.cos(2 * math.pi * (q + 1) / n)
            ua, ub = prof[i][0] + .5, prof[i + 1][0] + .5
            m.uv.append([(ua, va), (ua, vb), (ub, vb), (ub, va)])
            m.smooth.append(True)
    fin = tuple(v * .8 for v in col)
    for pts in ([(.39, .02), (.53, .15), (.49, .0)], [(.39, -.02), (.49, .0), (.53, -.15)], [(-.2, .13), (.0, .215), (.2, .09)],
                [(.02, -.12), (.12, -.19), (.2, -.085)], [(-.24, -.01), (-.1, -.06), (-.09, .03)]):
        m.face([at(a, w, .062 + (.045 if a < -.05 and w < .1 else 0)) for a, w in pts], "FISH", fin, uv=[(.9, .5)] * 3)
    ex = at(-.41, .02, .092)
    m.ball(ex[0], ex[1], ex[2], .014 * length / .4, .014 * length / .4, .007, "EYE", 8, 6)


def fish_tray(seed):
    r = random.Random(seed)
    m = Mesh()
    for a, b, c, d in ((-.42, .42, -.46, -.44), (-.42, .42, .44, .46), (-.42, -.4, -.46, .46), (.4, .42, -.46, .46)):
        m.box(a, b, c, d, 0, .13, "STEEL")
    top = lambda x, y: .09 + .045 * (y + .45) + .012 * wobble(x * 9, y * 9, seed)
    m.grid(lambda u, v: (-.4 + .8 * u, -.44 + .88 * v, top(-.4 + .8 * u, -.44 + .88 * v)), 40, 44, "ICE", smooth=False)
    for _ in range(420):
        x, y = r.uniform(-.38, .38), r.uniform(-.42, .42)
        s = r.uniform(.008, .02)
        z = top(x, y)
        a = r.uniform(0, 3)
        c, q = math.cos(a) * s, math.sin(a) * s
        p = [(x + c, y + q, z - s * .3), (x - q, y + c, z), (x - c, y - q, z + s * .2), (x + q, y - c, z)]
        t = [(px + s * .2, py, pz + s * 1.1) for px, py, pz in p]
        for ids in ((0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7)):
            m.face([(p + t)[i] for i in ids], "ICE")
    pal = [[(.62, .13, .08), (.7, .2, .12)], [(.12, .28, .38), (.42, .4, .12)], [(.34, .36, .38), (.45, .42, .36), (.55, .3, .1)]][seed % 3]
    y = -.36
    while y < .38:
        x = r.uniform(-.03, .03)
        big = r.uniform(.42, .6) if seed % 3 != 2 else r.uniform(.3, .4)
        fish(m, x, y, top(0, y) - .012 * big, r.uniform(-.22, .22) + (math.pi if r.random() < .25 else 0), big, r.choice(pal), r)
        y += big * r.uniform(.24, .32)
    return m


def produce_box():
    m = Mesh()
    for a, b, c, d in ((-.23, .23, -.21, -.198), (-.23, .23, .198, .21), (-.23, -.218, -.21, .21), (.218, .23, -.21, .21)):
        for z in (0, .062):
            m.box(a, b, c, d, z, z + .055, "WOOD")
    m.box(-.23, .23, -.21, .21, 0, .012, "WOOD")
    return m


def folded_cloth():
    r = random.Random(2)
    m = Mesh()
    z = 0
    for i in range(7):
        h = r.uniform(.028, .05)
        w, d = r.uniform(.19, .23), r.uniform(.15, .19)
        z0 = z

        def fn(u, v, z0=z0, h=h, w=w, d=d):
            a = 2 * math.pi * v
            return (-w + 2 * w * u, d * max(-1, min(1, 1.25 * math.cos(a))), z0 + h * .5 + h * .5 * math.sin(a))
        m.grid(fn, 4, 14, "CLOTH", tuple(.6 + .4 * r.random() for _ in range(3)))
        z += h
    return m


def cloth(kind):
    r = random.Random(kind * 7 + 1)
    p = [r.uniform(0, 6) for _ in range(5)]
    w, h = [(.62, .8), (.7, 1.05), (.5, 1.0), (.9, .75), (.42, .55), (.66, .95), (1.05, 1.25), (.55, .62)][kind]
    shape = ["towel", "shirt", "trousers", "towel", "towel", "shirt", "towel", "shirt"][kind]
    m = Mesh()

    def keep(u, v):
        t = 1 - v  # from the top
        if shape == "shirt":
            body = .2 < u < .8
            sleeve = t < .42 and (u if u < .5 else 1 - u) > .02 + .22 * max(0, t - .1)
            neck = abs(u - .5) < .1 and t < .06
            return (body or sleeve) and not neck
        if shape == "trousers":
            return t < .28 or abs(u - .5) > .045 + .05 * (t - .28)
        return True

    def fn(u, v):
        t = 1 - v
        x = (u - .5) * w * (1 - .1 * math.sin(math.pi * t) * (1 if shape == "towel" else .4))
        y = (.012 + .05 * t) * math.sin(u * 19 + p[0] + 1.5 * t) + .03 * t * math.sin(u * 8 + p[1]) + .015 * math.sin(t * 6 + p[2])
        z = -h * t - .03 * math.sin(math.pi * u) * (1 - t) + .02 * math.sin(u * 12 + p[3]) * t
        return x, y, z
    m.grid(fn, 48, 44, "CLOTH", keep=keep)
    m.tube([(-w * .5 - .06, 0, .01), (w * .5 + .06, 0, .01)], .004, "ROPE", 4)
    return m


def vine(kind):
    r = random.Random(kind + 40)
    m = Mesh()
    strands = 34
    for i in range(strands):
        x = r.gauss(0, .3)
        y = r.uniform(-.14, .06)
        length = abs(r.gauss(.45, .5)) + .15
        z = r.uniform(-.02, .12)
        dx, dy = r.uniform(-.1, .1), r.uniform(-.14, .0)
        t = 0
        while t < length:
            sway = .03 * math.sin(t * 7 + i)
            px, py, pz = x + dx * min(1, t * 2) + sway, y + dy * min(1, t * 3), z + .1 * math.sin(min(math.pi, t * 9)) - t
            s = r.uniform(.028, .062) * (1.15 - .5 * t / length) * (1.5 if kind == 1 else 1)
            a = r.uniform(0, 6.28)
            dr = r.uniform(-.9, .1)
            c, q = math.cos(a), math.sin(a)
            shade = r.uniform(.55, 1.15)
            col = (shade * r.uniform(.9, 1.15), shade, shade * .9)
            tip = (px + c * s * 1.9, py + q * s * 1.9, pz + dr * s)
            mid = (px + c * s * .85, py + q * s * .85, pz + dr * s * .2 - .15 * s)
            for sd in (-1, 1):
                e = (px + c * s * .8 - q * s * .62 * sd, py + q * s * .8 + c * s * .62 * sd, pz + .22 * s + dr * s * .2)
                m.face([(px, py, pz), e, tip, mid] if sd > 0 else [(px, py, pz), mid, tip, e], "LEAF", col, smooth=True)
            t += r.uniform(.022, .05)
    return m


def bulb():
    m = Mesh()
    m.tube([(0, 0, 0), (0, 0, -.25)], .005, "CABLE", 5)
    detail.bulb(m, 0, 0, -.32, .046, .125, 14)
    return m


def basket_lamp():
    m = Mesh()
    prof = lambda v: (.1 + .19 * math.sin(math.pi * (.12 + .8 * v)) ** .8, -.62 + .5 * v)
    m.tube([(0, 0, 0), (0, 0, -.16)], .006, "ROPE", 5)
    for i in range(26):
        a = 2 * math.pi * i / 26
        pts = []
        for k in range(9):
            rr, z = prof(k / 8)
            w = 1 + .02 * (-1) ** (i + k)
            pts.append((rr * w * math.cos(a), rr * w * math.sin(a), z))
        m.tube(pts, .006, "WICKER", 4)
    for k in range(15):
        rr, z = prof(k / 14)
        m.tube([(rr * (1 + .025 * (-1) ** (i + k)) * math.cos(2 * math.pi * i / 52), rr * (1 + .025 * (-1) ** (i + k)) * math.sin(2 * math.pi * i / 52), z)
                for i in range(53)], .0055, "WICKER", 4)
    detail.bulb(m, 0, 0, -.27, .055, .15, 12)
    return m


def paper_lantern():
    m = Mesh()
    n = 13

    def fn(u, v):
        rr = .235 * math.sin(math.pi * (.13 + .74 * v)) ** .55
        rr *= 1 - .035 * abs(math.cos(v * n * math.pi)) ** 6
        a = 2 * math.pi * u
        return rr * math.cos(a), rr * math.sin(a), -.64 + .52 * v
    m.grid(fn, 28, n * 6, "LANTERN")
    for z in (-.66, -.12):
        m.tube([(0, 0, z), (0, 0, z + .035)], .125, "DARKWOOD", 14)
    m.tube([(0, 0, 0), (0, 0, -.1)], .005, "CABLE", 5)
    m.tube([(0, 0, -.66), (0, 0, -.86)], [.012, .02], "TASSEL", 6)
    return m


def blade_sign():
    m = Mesh()
    y0, y1, h, t, c = -1.12, -.2, 1.5, .1, .09
    ring = [(y0 + c, -h), (y1 - c, -h), (y1, -h + c), (y1, h - c), (y1 - c, h), (y0 + c, h), (y0, h - c), (y0, -h + c)]
    inner = [(y + (.055 if y < -.66 else -.055), z + (.055 if z < 0 else -.055)) for y, z in ring]
    for s in (-1, 1):
        pts = [(s * (t - .025), y, z) for y, z in inner]
        uv = [((y - y0) / (y1 - y0), (z + h) / (2 * h)) for y, z in inner]
        m.face(pts if s > 0 else pts[::-1], "SIGNGLOW", uv=uv if s > 0 else uv[::-1])
        for i in range(8):
            j = (i + 1) % 8
            q = [(s * t, *ring[i]), (s * t, *ring[j]), (s * t, *inner[j]), (s * t, *inner[i])]
            m.face(q if s > 0 else q[::-1], "SIGNFRAME")
            q = [(s * t, *inner[i]), (s * t, *inner[j]), (s * (t - .025), *inner[j]), (s * (t - .025), *inner[i])]
            m.face(q if s > 0 else q[::-1], "SIGNFRAME")
    for i in range(8):
        j = (i + 1) % 8
        m.face([(-t, *ring[i]), (-t, *ring[j]), (t, *ring[j]), (t, *ring[i])], "SIGNFRAME")
    for z in (-1.0, 1.0):
        m.tube([(0, 0, z), (0, y1, z)], .022, "RUST", 6)
        m.box(-.09, .09, -.02, .0, z - .1, z + .1, "RUST")
    m.tube([(0, 0, 1.75), (0, y0 + .2, 1.5)], .01, "RUST", 5)
    m.tube([(.03, y1, 1.2), (.04, -.1, .9), (.03, -.02, .2), (.03, 0, -1.2)], .012, "CABLE", 5)
    return m


def steam():
    m = Mesh()
    for i in range(3):
        a = i * math.pi / 3 + .4
        c, s = math.cos(a), math.sin(a)
        m.face([(-.5 * c, -.5 * s, 0), (.5 * c, .5 * s, 0), (.5 * c, .5 * s, 1.7), (-.5 * c, -.5 * s, 1.7)], "STEAM")
    return m


# ---- street ---------------------------------------------------------------------------------------------------

def shack():
    m = Mesh()
    sheet(m, -2, -.6, 0, 2.3, -1.5, "SHEET")
    sheet(m, .5, 2, 0, 2.3, -1.5, "SHEET")
    sheet(m, -.6, .5, 0, .95, -1.5, "SHEET")
    detail.window(m, -.6, .5, .95, 2.0, -1.51, 2, shift=0)
    m.box(-.6, .5, -1.52, -1.48, 2.0, 2.3, "PLANKS")
    m.box(-1.98, 1.98, 1.46, 1.5, 0, 2.6, "PLANKS")
    m.box(-2, -1.96, -1.48, 1.48, 0, 2.4, "PLANKS")
    m.box(1.96, 2, -1.48, 1.48, 0, 2.4, "PLANKS")
    m.grid(lambda u, v: (-2.25 + 4.5 * u, -1.9 + 3.7 * v, 2.28 + .35 * v + .02 * math.sin(2 * math.pi * u * 50)), 300, 2, "SHEET")
    for x, y in ((-1.2, -.6), (.8, .5), (.3, -1.2)):
        m.box(x, x + .3, y, y + .2, 2.45 + .09 * (y + 1.9), 2.62 + .09 * (y + 1.9), "CONC")
    return m


def pavement():
    m = Mesh()
    b = .022
    for (ya, za), (yb, zb) in zip(((0, 0), (0, .125 - b), (b, .125), (.16, .125)), ((0, .125 - b), (b, .125), (.16, .125), (.16, .115))):  # its edge is worn round
        m.face([(-.5, ya, za), (.5, ya, za), (.5, yb, zb), (-.5, yb, zb)], "KERB")
    for x, turn in ((-.5, -1), (.5, 1)):
        m.face([(x, *q) for q in ((0, 0), (.16, 0), (.16, .125), (b, .125), (0, .125 - b))][::turn], "KERB")
    m.box(-.5, .5, .16, 2.52, 0, .115, "PAVING", skip="-y")
    return m


def pavement_end(way):
    """Where a pavement stops at another street: the kerb swings in a quarter circle and drops to a finger's height, with studs for the feet of
    those who cannot see. Two that meet at a corner make one round corner. way 1: it ends at +x."""
    m = Mesh()
    n = max(2, 10 >> detail.LOD)
    top = lambda t: .02 + .105 * (1 - min(1, max(0, (t - .08) / .84)) ** 2 * (3 - 2 * min(1, max(0, (t - .08) / .84))))
    ring = lambda r, a: (r * math.sin(a), 1 - r * math.cos(a))
    put = lambda pts, mat, smooth=False: m.face([(way * (x - .5), y, z) for x, y, z in (pts if way > 0 else pts[::-1])], mat, smooth=smooth)
    arcs = [math.pi / 2 * i / n for i in range(n + 1)]
    lines = [[(*ring(1, a), -.03), (*ring(1, a), top(math.sin(a)) - .016), (*ring(.98, a), top(math.sin(a))), (*ring(.84, a), top(.84 * math.sin(a))), (*ring(.84, a), top(.84 * math.sin(a)) - .008)] for a in arcs]
    lines.append([(1, 2.52, -.03), (1, 2.52, .004), (.98, 2.52, .02), (.84, 2.52, top(.84)), (.84, 2.52, top(.84) - .008)])
    for p, q in zip(lines, lines[1:]):
        for k in range(4):
            put([p[k], q[k], q[k + 1], p[k + 1]], "KERB")
    flat = lambda x, y: (x, y, top(x) - .008)
    xs = [.84 * math.sin(a) for a in arcs]
    for a, c, x0, x1 in zip(arcs, arcs[1:], xs, xs[1:]):
        put([flat(*ring(.84, a)), flat(*ring(.84, c)), flat(x1, 2.52), flat(x0, 2.52)], "PAVING")
    put([(0, 2.52, 0), (0, 2.52, top(0) - .008), (.84, 2.52, top(.84) - .008), (.84, 2.52, 0)], "PAVING")
    if detail.LOD < 2:
        k = 8 if detail.LOD == 0 else 4
        for i in range(6):
            for j in range(18):
                x, y = .42 + .066 * i, 1.12 + .072 * j
                rim = [[(x + r * math.cos(math.tau * w / k), y + r * math.sin(math.tau * w / k), flat(x, y)[2] + h) for w in range(k)] for r, h in ((.017, -.002), (.0105, .006))]
                for w in range(k):
                    put([rim[0][w], rim[0][(w + 1) % k], rim[1][(w + 1) % k], rim[1][w]], "KERB")
                put(rim[1], "KERB")
    return m


def drain():
    m = Mesh()
    for i in range(9):
        m.box(-.34 + .08 * i, -.31 + .08 * i, -.2, .2, 0, .008, "RUST")
    m.box(-.38, .38, -.24, .24, -.01, .003, "DARK")
    return m


def lamp():
    m = Mesh()
    detail.street_lamp(m)
    return m


def cage_lamp():
    """Ship's lamp on a pole: cast cap, thick ribbed glass with the bulb showing through, a guard of round bars."""
    m = Mesh()
    m.tube([(0, 0, .3), (0, 0, .06)], .02, "RUST", 8)
    detail.turned(m, 0, 0, -.1, [(.15, 0), (.175, .008), (.178, .03), (.16, .045), (.13, .075), (.08, .105), (.06, .12), (.06, .15), (.035, .165), (0, .168)], "IRON", 22)
    detail.turned(m, 0, 0, -.42, [(0, 0), (.05, .004), (.09, .025), (.112, .07), (.118, .12), (.114, .16), (.12, .19), (.114, .22), (.12, .25), (.114, .28), (.118, .32)], "LAMPGLASS", 18)
    for i in range(8):
        a = math.pi * i / 4
        c, s = math.cos(a), math.sin(a)
        m.tube([(.155 * c, .155 * s, -.09), (.172 * c, .172 * s, -.15), (.174 * c, .174 * s, -.3), (.14 * c, .14 * s, -.41), (.05 * c, .05 * s, -.468)], .0075, "IRON", 6)
    for z, r in ((-.2, .174), (-.33, .17)):
        detail.ring(m, 0, 0, z, r, .0075, "IRON", 24)
    detail.turned(m, 0, 0, -.485, [(0, 0), (.04, .004), (.055, .014), (.05, .024), (0, .026)], "IRON", 14)
    for i in range(4):  # wing nuts on the cap
        a = math.pi * (i + .5) / 2
        m.ball(.16 * math.cos(a), .16 * math.sin(a), -.06, .013, .013, .016, "STEEL", 8, 5)
    return m


def planter():
    m = Mesh()
    n = 16
    for r0, r1, z0, z1, mat in ((.95, .95, 0, .5, "KERB"), (.95, .78, .5, .5, "KERB")):
        for i in range(n):
            a, b = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
            m.face([(r0 * math.cos(a), r0 * math.sin(a), z0), (r0 * math.cos(b), r0 * math.sin(b), z0), (r1 * math.cos(b), r1 * math.sin(b), z1), (r1 * math.cos(a), r1 * math.sin(a), z1)], mat)
    m.face([(.78 * math.cos(2 * math.pi * i / n), .78 * math.sin(2 * math.pi * i / n), .44) for i in range(n)], "YARD")
    r = random.Random(9)
    for _ in range(260):
        a, q = r.uniform(0, 6.283), .75 * math.sqrt(r.random())
        x, y, s, d = q * math.cos(a), q * math.sin(a), r.uniform(.12, .3), r.uniform(0, 6.283)
        k = r.uniform(.6, 1.2)
        w = s * .22
        tip = (x + s * math.cos(d) * .8, y + s * math.sin(d) * .8, .44 + s * r.uniform(.5, 1.5))
        m.face([(x, y, .44), (x - w * math.sin(d) + .4 * (tip[0] - x), y + w * math.cos(d) + .4 * (tip[1] - y), .44 + s * .6), tip,
                (x + w * math.sin(d) + .4 * (tip[0] - x), y - w * math.cos(d) + .4 * (tip[1] - y), .44 + s * .6)], "LEAF", (k, k, k), smooth=True)
    return m


def pole():
    m = Mesh()
    m.tube([(0, 0, 0), (.03, 0, 4), (0, 0, 8.6)], [.14, .125, .1], "WOODPOLE", 12)
    m.box(-.05, .05, -.95, .95, 7.45, 7.57, "WOODPOLE")
    m.box(-.05, .05, -.75, .75, 6.95, 7.05, "WOODPOLE")
    for y in (-.8, -.45, .45, .8):
        m.tube([(0, y, 7.57), (0, y, 7.72)], [.035, .05], "CERAMIC", 8)
    m.tube([(.3, 0, 5.7), (.3, 0, 6.6)], .22, "RUST", 14)
    m.box(-.14, .14, -.2, -.1, 1.5, 2.1, "FRAME")
    return m


def barrier():
    m = Mesh()
    prof = [(-.3, 0), (-.3, .08), (-.17, .33), (-.09, .85), (.09, .85), (.17, .33), (.3, .08), (.3, 0)]
    for (y0, z0), (y1, z1) in zip(prof, prof[1:]):
        m.face([(-.5, y0, z0), (.5, y0, z0), (.5, y1, z1), (-.5, y1, z1)][::-1], "CONC")
    return m


# ---- skyline --------------------------------------------------------------------------------------------------

# ---- highway pieces the road module names but nobody has modelled (stand-ins) ------------------------------------

def slab_box(x, y, z, z0=0.0):
    m = Mesh()
    m.box(-x / 2, x / 2, -y / 2, y / 2, z0, z0 + z, "CONC")
    return m


def noise_panel():
    m = Mesh()
    m.box(-2, 2, -.06, .06, 0, .5, "CONC")
    m.box(-1.94, 1.94, -.02, .02, .5, 2.9, "NOISEGLASS")
    for x in (-2, -.02, 1.94):
        m.box(x, x + .08, -.07, .07, 0, 3.0, "RUST")
    return m


def car():
    """Traffic on the raised road, only ever seen from far below."""
    m = Mesh()
    side = [(-2.1, .35), (-2.15, .75), (-1.9, .95), (-1.2, 1.0), (-.6, 1.42), (.9, 1.42), (1.5, 1.0), (2.05, .88), (2.15, .6), (2.1, .35)]
    for (x0, z0), (x1, z1) in zip(side, side[1:] + side[:1]):
        m.face([(x0, -.85, z0), (x0, .85, z0), (x1, .85, z1), (x1, -.85, z1)], "CARPAINT")
    for y in (-.85, .85):
        m.face([(x, y, z) for x, z in (side if y < 0 else side[::-1])], "CARPAINT")
        for x in (-1.35, 1.35):
            m.tube([(x, y - .1, .33), (x, y + .1, .33)], .33, "DARK", 12)
    for y in (-.6, .6):
        m.box(2.1, 2.18, y - .2, y + .2, .6, .76, "HEADLAMP")
        m.box(-2.2, -2.12, y - .24, y + .24, .62, .82, "TAILLAMP")
    return m


def palm(kind):
    """Coconut palm, 8 to 11 m, a string of lamps wound round the trunk."""
    r = random.Random(kind + 31)
    m = Mesh()
    H, lean = r.uniform(7.5, 10.5), r.uniform(.4, 1.6)

    def trunk(t):
        return lean * t ** 1.8, .25 * math.sin(3 * t), H * t
    n = 60
    m.tube([trunk(i / n) for i in range(n + 1)], [(.19 - .08 * i / n + .1 * max(0, .1 - i / n) * 10) * (1.05 if i % 2 else .95) for i in range(n + 1)], "WOODPOLE", 12)
    cx, cy, cz = trunk(1)
    for i in range(90):
        x, y, z = trunk(.05 + .72 * i / 90)
        g = i * .95
        m.ball(x + .21 * math.cos(g), y + .21 * math.sin(g), z, .022, .022, .022, "GLOW", 5, 4)
    for i in range(26):
        yaw, up = i * 2.39996, r.uniform(-.35, 1.25) if i > 5 else r.uniform(1.0, 1.4)
        size = r.uniform(2.7, 3.7)
        dry = up < -.15
        col = (1.2, .95, .5) if dry else (r.uniform(.75, 1.2),) * 3
        rib = []
        for k in range(17):
            t = k / 16
            a = up - 1.75 * t ** 1.4
            q = rib[-1] if rib else (0, 0)
            rib.append((q[0] + size / 16 * math.cos(a), q[1] + size / 16 * math.sin(a)))
        c, sn = math.cos(yaw), math.sin(yaw)

        def at(u, side, w):
            return cx + u * c - side * sn, cy + u * sn + side * c, cz + w
        m.tube([at(u, 0, w) for u, w in rib], [.035 - .03 * k / 16 for k in range(17)], "LEAF", 5, col)
        for k in range(44):
            t = .1 + .9 * k / 44
            j = min(15, int(t * 16))
            f = t * 16 - j
            u, w = [rib[j][q] + (rib[j + 1][q] - rib[j][q]) * f for q in (0, 1)]
            l = .78 * math.sin(math.pi * min(1, t * .92 + .1)) ** .6 * r.uniform(.8, 1.1)
            for side in (-1, 1):
                du, dw = l * .45, -l * r.uniform(.35, .75)
                b0, b1 = at(u, 0, w), at(u + .05, 0, w)
                mid = at(u + du * .5, side * l * .5, w + dw * .3)
                mid1 = at(u + du * .5 + .06, side * l * .5, w + dw * .3)
                m.face([b0, b1, mid1, mid], "LEAF", col)
                m.face([mid, mid1, at(u + du, side * l * .85, w + dw)], "LEAF", col)
    for i in range(7):
        g = i * .9
        m.ball(cx + .25 * math.cos(g), cy + .25 * math.sin(g), cz - .22, .11, .11, .14, "LEAF", 8, 6, (.9, .8, .4))
    return m


def unit(mat, base=True):
    m = Mesh()
    m.box(-.5, .5, -.5, .5, 0, 1, mat, skip="-z")
    return m


def all_pieces():
    import break_kit  # these use this module's Mesh
    import commons_kit
    import core_kit
    import estate_far
    import street_kit
    import street_set
    import palace_kit
    import stacks_kit
    import works_kit
    import shore_kit
    import landmarks
    import room_kit
    import home_kit
    import slave_market
    import venue_garrison
    import rail_kit
    import venue_stadium
    import venue_station
    import weather
    p = {
        "DX_LoggiaA3": lambda: loggia("A"), "DX_LoggiaB3": lambda: loggia("B"), "DX_DoorWall3": door_wall, "DX_WindowA3": window_a,
        "DX_WindowB3": window_b, "DX_Louvre3": louvre, "DX_Wall3": wall3, "DX_Shutter3": shutter, "DX_Entry3": entry,
        "DX_RailBars": rail_bars, "DX_RailMesh": rail_mesh, "DX_RailSheet": rail_sheet, "DX_RailConcrete": rail_concrete, "DX_RailSide": rail_side,
        "DX_BalconySlab3": balcony, "DX_Hood3": hood, "DX_Cage3": cage, "DX_Grille3": grille, "DX_WindowS": window_small, "DX_WindowS1": lambda: window_small(1), "DX_WindowS2": lambda: window_small(2),
        "DX_PipeV": lambda: pipe(.055, .014), "DX_PipeBig": lambda: pipe(.13, .025), "DX_PipeH": lambda: pipe(.09, .02, True),
        "DX_StallFrame": stall_frame, "DX_PlankTable": lambda: table("plank"), "DX_MetalTable": lambda: table("metal"), "DX_Bar": lambda: table("bar"),
        "DX_ProduceBox": produce_box, "DX_FoldedCloth": folded_cloth, "DX_Bulb": bulb, "DX_BasketLamp": basket_lamp, "DX_PaperLantern": paper_lantern,
        "DX_BladeSign": blade_sign, "DX_Steam": steam, "DX_Shack": shack, "DX_Pavement": pavement, "DX_PavementEnd_A": lambda: pavement_end(1), "DX_PavementEnd_B": lambda: pavement_end(-1), "DX_Drain": drain, "DX_StreetLamp": lamp,
        "DX_UtilityPole": pole, "DX_Barrier": barrier, "TR_Car": car, "DX_CageLamp": cage_lamp, "DX_Planter": planter, "DX_MarketHall": landmarks.market_hall, "DX_Shell": lambda: unit("FINISH"), "HW_NoiseWallPanel": noise_panel,
    }

    def simple(*boxes):
        def f():
            m = Mesh()
            for b in boxes:
                m.box(*b)
            return m
        return f
    for k in range(5):
        p["DX_Infill%d" % k] = lambda k=k: infill(k)
    p["DX_AcBracket"] = ac_bracket
    p["DX_Column"] = simple((-.18, .18, -.11, .3, 0, 3, "FINISH"))
    p.update({"DX_BrickPatch%d" % i: lambda i=i: brick_patch(i) for i in range(3)})
    p.update({"DX_WallVent": wall_vent, "DX_TiePlate": tie_plate, "DX_Conduit3": conduit, "DX_RainHead": rain_head})
    p["DX_Beam"] = simple((-.5, .5, -.15, .25, -.22, .02, "CONC"))
    p["DX_Strip"] = simple((-.5, .5, 0, .3, 0, 1, "FINISH"))
    p["DX_Roof"] = simple((-.5, .5, -.5, .5, -.1, .05, "ROOF"))
    p["DX_Parapet"] = simple((-.5, .5, -.1, .1, 0, .95, "FINISH"), (-.5, .5, -.14, .14, .95, 1.02, "CONC"))
    p["DX_Pole3"] = lambda: (lambda m: (m.tube([(-1.4, 0, 0), (1.4, 0, 0)], .012, "RUST", 6), [m.bar((x, .45, -.05), (x, 0, 0), .01, "RUST") for x in (-1.2, 1.2)], m)[-1])(Mesh())
    for name, mat in (("HW_HammerheadCap", "CONC"), ("HW_PortalStraddle", "CONC"), ("HW_GoreAttenuator", "FRAME"), ("HW_AbutmentWall", "CONC")):
        p[name] = lambda mat=mat: unit(mat)  # scaled to the size the road module asks for
    for i in range(4):
        p["DX_ShopOpen%d" % i] = lambda i=i: shop(i + 11)
        p["DX_Palm%d" % i] = lambda i=i: palm(i)
        p["DX_Vine%d" % i] = lambda i=i: vine(i)
        p["DX_Tower%d" % i] = lambda i=i: landmarks.tower(i)
    p.update(far_kit.pieces(Mesh))
    p.update(green_kit.pieces(Mesh))
    p.update(commons_kit.PIECES)
    p.update(core_kit.PIECES)
    LEVELLED.update(core_kit.PIECES)
    p.update(estate_far.pieces(Mesh))
    LEVELLED.update(estate_far.pieces(Mesh))
    p.update(street_kit.PIECES)
    LEVELLED.update(street_kit.PIECES)
    for more in (break_kit, stacks_kit, palace_kit, works_kit, shore_kit, room_kit, home_kit):
        p.update(more.PIECES)
        LEVELLED.update(more.PIECES)
    p.update(slave_market.PIECES)
    for place in (venue_stadium, venue_garrison, venue_station, rail_kit):
        for name, make in place.PIECES.items():
            p[name] = make if name.startswith("VN_Fan") else lambda make=make, name=name: weather.fewer(weather.age(make(), place_foot(name)))
    for i in range(5):
        p["DX_Tarp%d" % i] = lambda i=i: tarp(i + 3)
    for i in range(3):
        p["DX_FishTray%d" % i] = lambda i=i: fish_tray(i)
    for i in range(8):
        p["DX_Cloth%d" % i] = lambda i=i: cloth(i)
    p.update(street_set.pieces())
    return p


def place_foot(name):
    """How high over the street a storey's piece hangs, for the weather."""
    return next((z for k, z in (("Gallery", 5.2), ("Upper", 10.4), ("Low", 10.4), ("Fall", 10.4), ("Attic", 15.6)) if "VN_ST_" + k in name), 0.0)


# Pieces that are made afresh for each distance (detail.LOD) instead of being thinned out by the exporter.
LEVELLED = {"DX_Infill0", "DX_Infill1", "DX_Infill2", "DX_Infill3", "DX_Infill4", "DX_WindowA3", "DX_WindowB3", "DX_DoorWall3", "DX_WindowS", "DX_WindowS1", "DX_WindowS2", "DX_LoggiaA3", "DX_LoggiaB3", "DX_BalconySlab3", "DX_RailConcrete",
            "DX_BrickPatch0", "DX_BrickPatch1", "DX_BrickPatch2", "DX_WallVent", "DX_TiePlate", "DX_Conduit3", "DX_RainHead"} | set(far_kit.pieces(None)) | set(green_kit.pieces(None))
