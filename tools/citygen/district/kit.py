"""District kit (DX_*): the pieces the shop row and urban kits don't have, modelled in code for Blender.

Loggias, balconies, stalls, sagging tarps, blade signs, lanterns, washing, vines, flared towers. Metres, Z up, facade
pieces look along -Y with the wall plane at y = 0. Materials are only names here; materials.py gives them scans.
"FINISH" and "FAR" slots are swapped for one of eight wall finishes when a placement asks for "PIECE@3".
"""
import math
import random

import bpy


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

    def build(self, name):
        me = bpy.data.meshes.new(name)
        me.from_pydata(self.v, [], self.f)
        me.materials.clear()
        for n in self.mats:
            me.materials.append(bpy.data.materials.get(n) or bpy.data.materials.new(n))
        me.polygons.foreach_set("material_index", self.m)
        me.polygons.foreach_set("use_smooth", self.smooth)
        uv = me.uv_layers.new(name="UVMap")
        co, cu = [], []
        for f, c, u in zip(self.f, self.c, self.uv):
            for i in range(len(f)):
                co += (c[0], c[1], c[2], 1.0)
                cu += u[i] if i < len(u) else (0, 0)
        uv.data.foreach_set("uv", cu)
        at = me.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
        at.data.foreach_set("color", co)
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


def window(m, x0, x1, z0, z1, y, panes=3, frame="FRAME", glass="LITWIN", bars=True):
    f = .045
    for a, b, c, d in ((x0, x1, z0, z0 + f), (x0, x1, z1 - f, z1), (x0, x0 + f, z0, z1), (x1 - f, x1, z0, z1)):
        m.box(a, b, y - .02, y + .05, c, d, frame)
    for i in range(1, panes):
        x = x0 + (x1 - x0) * i / panes
        m.box(x - .02, x + .02, y - .015, y + .04, z0, z1, frame)
    if bars:
        z = z0 + (z1 - z0) * .72
        m.box(x0, x1, y - .012, y + .035, z - .015, z + .015, frame)
    m.face([(x0, y + .03, z0), (x1, y + .03, z0), (x1, y + .03, z1), (x0, y + .03, z1)], glass,
           uv=[(x0, z0), (x1, z0), (x1, z1), (x0, z1)])


def door(m, x0, x1, z0, z1, y, mat="PAINTWOOD", lit=True):
    m.box(x0, x0 + .05, y - .02, y + .05, z0, z1, "FRAME")
    m.box(x1 - .05, x1, y - .02, y + .05, z0, z1, "FRAME")
    if lit:
        m.face([(x0, y + .04, z0), (x1, y + .04, z0), (x1, y + .04, z1), (x0, y + .04, z1)], "LITWIN",
               uv=[(x0, z0), (x1, z0), (x1, z1), (x0, z1)])
        m.box(x0 - .02, x0 + .02, y - (x1 - x0) * .8, y, z0, z1 - .02, mat)  # leaf standing open
    else:
        m.box(x0, x1, y, y + .04, z0, z1, mat)


def sheet(m, x0, x1, z0, z1, y, mat, pitch=.09, depth=.022, lean=0.0):
    n = max(4, int((x1 - x0) / pitch * 6))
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
        opening(m, .25, 1.2, .85, 2.15, .05, 1.42, 0, 2.78, d - .1, .1, "FINISH")
        door(m, -1.05, -.15, 0, 2.15, d - .06)
        window(m, .25, 1.2, .85, 2.15, d - .05, 2)
    else:
        opening(m, -1.0, 1.0, 0, 2.3, -1.42, 1.42, 0, 2.78, d - .1, .1, "FINISH")
        window(m, -1.0, 1.0, 0.02, 2.3, d - .05, 4)
    m.tube([(.3, .8, 2.76), (.3, .8, 2.45)], .006, "CABLE", 5)
    m.ball(.3, .8, 2.38, .05, .05, .065, "GLOW", 10, 8)
    m.box(-1.3, -.95, .9, 1.25, 0, .8, "GOODS", (.32, .22, .14))
    m.box(.9, 1.3, .7, 1.1, 0, .45, "GOODS", (.2, .26, .3))
    m.box(.95, 1.25, .75, 1.05, .45, .8, "GOODS", (.45, .4, .3))
    return m


def door_wall():
    m = Mesh()
    opening(m, -1.1, -.2, 0, 2.2, -1.5, .1, 0, 2.8, 0, .2, "FINISH")
    opening(m, .3, 1.2, .9, 2.2, .1, 1.5, 0, 2.8, 0, .2, "FINISH")
    door(m, -1.1, -.2, 0, 2.2, .1)
    window(m, .3, 1.2, .9, 2.2, .09, 2)
    m.box(.25, 1.25, -.07, .02, .84, .9, "CONC")
    m.box(.02, .12, -.12, 0, 2.3, 2.42, "FRAME")
    m.ball(.07, -.12, 2.24, .05, .05, .06, "GLOW", 10, 8)
    return m


def window_a():
    m = Mesh()
    opening(m, -1.15, 1.15, .95, 2.3, -1.5, 1.5, 0, 2.8, 0, .2, "FINISH")
    window(m, -1.15, 1.15, .95, 2.3, .1, 4)
    m.box(-1.22, 1.22, -.08, .02, .88, .95, "CONC")
    return m


def window_b():
    m = Mesh()
    for s in (-1, 1):
        c = .72 * s
        opening(m, c - .38, c + .38, .85, 2.25, min(0, 1.5 * s), max(0, 1.5 * s), 0, 2.8, 0, .2, "FINISH")
        window(m, c - .38, c + .38, .85, 2.25, .1, 2)
        m.box(c - .44, c + .44, -.07, .02, .79, .85, "CONC")
        for q in (-1, 1):  # louvred shutters, not all square to the wall
            a = c + q * .38
            swing = .1 + .12 * (q * s + 1)
            for i in range(14):
                z = .88 + i * .097
                m.face([(a, -.01, z), (a + q * .34, -.01 - swing, z), (a + q * .34, -.05 - swing, z + .085), (a, -.05, z + .085)], "SHUTTERWOOD")
            for t in (0, 1):
                m.box(a + q * .33 * t - .015, a + q * .33 * t + .015, -.05 - swing * t, -.0 - swing * t, .86, 2.24, "SHUTTERWOOD")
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
    m.box(-.6, .6, 1.3, 1.36, 3.12, 3.18, "GLOW")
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
    m.box(-.12, .12, .06, .1, .35, .41, "RUST")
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
    m.box(-.3, -.1, .6, .66, 3.2, 3.26, "GLOW")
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
        m.box(-.5 + .2 * i + .05, -.5 + .2 * i + .15, -.03, .03, .3, .78, "CONC")
    m.box(-.5, .5, -.075, .075, .95, 1.0, "CONC")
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
    m.box(-1.5, 1.5, -1.15, .02, -.15, 0, "CONC")
    m.box(-1.5, 1.5, -1.17, -1.13, -.2, .03, "CONC")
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


def window_small():
    m = Mesh()
    m.box(-.6, .6, -.03, 0, .95, 2.3, "FRAME")
    window(m, -.55, .55, 1.0, 2.25, -.06, 2)
    m.box(-.68, .68, -.12, 0, .88, .95, "CONC")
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
    for x in (-1.45, 1.45):  # lashings
        m.tube([(x, -.0, 2.3), (x, 0, 2.4)], .042, "ROPE", 8)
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
    m.tube([(0, 0, 0), (0, 0, -.26)], .005, "CABLE", 5)
    m.tube([(0, 0, -.25), (0, 0, -.32)], .02, "RUST", 8)
    m.ball(0, 0, -.375, .045, .045, .06, "GLOW", 12, 10)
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
    m.ball(0, 0, -.38, .06, .06, .08, "GLOW", 12, 8)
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
    window(m, -.6, .5, .95, 2.0, -1.5, 2)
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
    m.box(-.5, .5, 0, .16, 0, .125, "KERB")
    m.box(-.5, .5, .16, 2.52, 0, .115, "PAVING")
    return m


def drain():
    m = Mesh()
    for i in range(9):
        m.box(-.34 + .08 * i, -.31 + .08 * i, -.2, .2, 0, .008, "RUST")
    m.box(-.38, .38, -.24, .24, -.01, .003, "DARK")
    return m


def lamp():
    m = Mesh()
    m.tube([(0, 0, 0), (0, 0, 1.0), (0, 0, 1.05), (0, 0, 6.2)], [.1, .09, .06, .045], "RUST", 12)
    m.tube([(0, 0, 6.2), (0, -.25, 6.55), (0, -.9, 6.68), (0, -1.6, 6.66)], .032, "RUST", 8)
    m.box(-.13, .13, -2.0, -1.4, 6.6, 6.72, "FRAME")
    m.box(-.1, .1, -1.95, -1.5, 6.585, 6.6, "LAMPGLOW")
    m.box(-.12, .12, -.13, -.06, 2.2, 2.6, "FRAME")
    return m


def cage_lamp():
    m = Mesh()
    m.tube([(0, 0, .3), (0, 0, 0)], .02, "RUST", 6)
    m.tube([(0, 0, .02), (0, 0, -.06)], .17, "RUST", 12)
    m.ball(0, 0, -.24, .11, .11, .16, "GLOW", 12, 8)
    for i in range(8):
        a = math.pi * i / 4
        m.tube([(.16 * math.cos(a), .16 * math.sin(a), -.05), (.18 * math.cos(a), .18 * math.sin(a), -.3), (.1 * math.cos(a), .1 * math.sin(a), -.46)], .008, "RUST", 4)
    for z, r in ((-.2, .178), (-.34, .172)):
        m.tube([(r * math.cos(math.pi * i / 8), r * math.sin(math.pi * i / 8), z) for i in range(17)], .008, "RUST", 4)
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

def tower(kind):
    """Flared concrete tower, 380 m: great ribs sweep out into the ground, the head is a broken frame drowned in plants."""
    r = random.Random(kind * 13 + 2)
    m = Mesh()
    H = 380.0
    ribs = [6, 5, 5, 6][kind]
    base, waist, top = [(128, 40, 47), (112, 36, 40), (120, 34, 42), (104, 33, 38)][kind]
    wz = [.60, .52, .66, .56][kind]
    twist = [.12, -.3, .38, .2][kind]
    phase = r.uniform(0, 6)
    cut = [r.uniform(.72, .95) for _ in range(ribs)]
    horn = r.randrange(ribs) if kind in (1, 2) else -1  # one tower in two keeps a pair of curved horns

    def rad(t):
        if t < wz:
            return waist + (base - waist) * (1 - t / wz) ** 3.0
        return waist + (top - waist) * ((t - wz) / (1 - wz)) ** 1.7

    def rib(i, t, side, inner, reach=1.0):
        a = phase + 2 * math.pi * i / ribs + twist * t
        rr = rad(t) * reach
        wide = (13.5 - 5.0 * min(1, t / wz)) * (1 + .5 * max(0, t - wz))
        rr -= inner * (9.5 - 4 * t)
        q = side * wide * (.5 if inner else 1)
        return rr * math.cos(a) - q * math.sin(a), rr * math.sin(a) + q * math.cos(a), H * t
    n = 54
    sides = (((-1, 0), (1, 0)), ((1, 0), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, 0)))
    for i in range(ribs):
        end = cut[i]
        for (s0, i0), (s1, i1) in sides:
            m.grid(lambda u, v: tuple(a + (b - a) * u for a, b in zip(rib(i, v * end, s0, i0), rib(i, v * end, s1, i1))), 1, n, "TOWERSHELL")
        m.face([rib(i, end, -1, 0), rib(i, end, 1, 0), rib(i, end, 1, 1), rib(i, end, -1, 1)], "TOWERSHELL")
        if horn in (i, (i - 1) % ribs):
            def tip(u, v, c0, c1):
                k = v
                t = end + .2 * k
                a, b = rib(i, end, *c0), rib(i, end, *c1)
                w = 1 - k ** 1.6
                cx = [sum(rib(i, end, sd, ins)[q] for sd in (-1, 1) for ins in (0, 1)) / 4 for q in range(3)]
                lean = 1 - .5 * k ** 2
                return tuple([(cx[q] + (a[q] + (b[q] - a[q]) * u - cx[q]) * w) * (lean if q < 2 else 1) for q in range(2)] + [H * t])
            for c0, c1 in sides:
                m.grid(lambda u, v: tip(u, v, c0, c1), 1, 16, "TOWERSHELL")
    # Body between the ribs: recessed floors, some lit, with a plate edge every few storeys.
    seg = 60
    for k in range(int(H * .86 / 3.6)):
        z = 3.6 * k
        t = z / H
        rr = min(rad(t), waist * 2.3) - 9.5
        plate = k % 4 == 0
        for q in range(seg):
            a0, a1 = [2 * math.pi * v / seg + twist * t + phase for v in (q, q + 1)]
            p = [(rr * math.cos(a0), rr * math.sin(a0)), (rr * math.cos(a1), rr * math.sin(a1))]
            m.face([(*p[0], z), (*p[1], z), (*p[1], z + 3.0), (*p[0], z + 3.0)], "TOWERGLASS", uv=[(q * 1.7, k), ((q + 1) * 1.7, k), ((q + 1) * 1.7, k + 1), (q * 1.7, k + 1)])
            o = 1 + (3.4 if plate else 1.0) / rr
            m.face([(*p[0], z + 3.0), (*p[1], z + 3.0), (p[1][0] * o, p[1][1] * o, z + 3.0), (p[0][0] * o, p[0][1] * o, z + 3.0)][::-1], "TOWERSHELL")
            m.face([(p[0][0] * o, p[0][1] * o, z + 3.0), (p[1][0] * o, p[1][1] * o, z + 3.0), (p[1][0] * o, p[1][1] * o, z + 3.6), (p[0][0] * o, p[0][1] * o, z + 3.6)], "TOWERSHELL")
            m.face([(*p[0], z + 3.6), (*p[1], z + 3.6), (p[1][0] * o, p[1][1] * o, z + 3.6), (p[0][0] * o, p[0][1] * o, z + 3.6)], "TOWERSHELL")
    # Head: slabs and columns left standing at every height, no two bays alike.
    bay, cells = 8.5, int(top * 2 / 8.5)
    heights = {}
    for i in range(cells):
        for j in range(cells):
            x, y = (i - cells / 2 + .5) * bay, (j - cells / 2 + .5) * bay
            d = math.hypot(x, y)
            if d < top * .98:
                heights[i, j] = max(3, int((19 - 9 * d / top) * r.uniform(.55, 1.25)) + (5 if r.random() < .12 else 0))
    z0 = H * .8
    for (i, j), levels in heights.items():
        x, y = (i - cells / 2) * bay, (j - cells / 2) * bay
        for k in range(levels):
            z = z0 + 5.2 * k
            if k == levels - 1 or r.random() < .85:
                m.box(x, x + bay, y, y + bay, z + 4.7, z + 5.2, "TOWERFRAME")
            solid = k < levels - 4 and r.random() < .72
            if solid:
                for a, b, c, d in ((x, x + bay, y, y + .3), (x, x + bay, y + bay - .3, y + bay), (x, x + .3, y, y + bay), (x + bay - .3, x + bay, y, y + bay)):
                    if r.random() < .6:
                        m.box(a, b, c, d, z, z + (4.7 if r.random() < .6 else 2.2), "TOWERSHELL")
            for px, py in ((x, y), (x + bay, y), (x, y + bay)):
                m.box(px - .4, px + .4, py - .4, py + .4, z, z + 4.8, "TOWERFRAME", skip="+z-z")
        for q in range(2):  # starter bars and dead scaffolding
            if r.random() < .5:
                m.box(x + q * 5, x + q * 5 + .3, y, y + .3, z0 + 5.2 * levels, z0 + 5.2 * levels + r.uniform(3, 9), "TOWERFRAME")

    def clump(x, y, z, s, flat=.6):
        p = r.uniform(0, 9)
        m.grid(lambda u, v: tuple(c + s * k * (1 + .38 * wobble(u * 6.283 * 2 + p, v * 9, p) + .22 * math.sin(u * 44 + v * 31 + p))
                                  for c, k in zip((x, y, z), (math.cos(2 * math.pi * u) * math.sin(math.pi * v), math.sin(2 * math.pi * u) * math.sin(math.pi * v),
                                                               -flat * math.cos(math.pi * v)))), 18, 10, "CANOPY", (r.uniform(.6, 1.25),) * 3, smooth=False)

    def trailer(x, y, z, length, w):
        for _ in range(9):
            ox, oy = r.uniform(-w, w), r.uniform(-w, w)
            l = length * r.uniform(.3, 1)
            m.tube([(x + ox, y + oy, z), (x + ox * 1.1 + r.uniform(-1, 1), y + oy * 1.1, z - l * .5), (x + ox * 1.1, y + oy * 1.1, z - l)],
                   [w * .3, w * .2, .1], "CANOPY", 5, (r.uniform(.6, 1.1),) * 3)
    for _ in range(120):
        a, q = r.uniform(0, 6.283), math.sqrt(r.uniform(.25, 1))
        x, y = q * top * math.cos(a), q * top * math.sin(a)
        i, j = int(x / bay + cells / 2), int(y / bay + cells / 2)
        levels = heights.get((i, j), 2)
        k = r.randint(max(0, levels - 7), levels)
        z = z0 + 5.2 * k
        clump(x, y, z, r.uniform(2.5, 6.5))
        if q > .78:
            trailer(x * 1.06, y * 1.06, z, r.uniform(16, 70), r.uniform(1.8, 4))
    for i in range(ribs):  # ledges down the ribs hold plants too
        for _ in range(3):
            t = r.uniform(.3, cut[i])
            x, y, z = rib(i, t, r.uniform(-.8, .8), 0, 1.01)
            clump(x, y, z, r.uniform(2, 4.5))
            trailer(x * 1.02, y * 1.02, z, r.uniform(10, 40), r.uniform(1.2, 2.6))
    for _ in range(130):
        a = r.uniform(0, 6.283)
        t = abs(r.gauss(0, .05))
        rr = rad(t) * r.uniform(.7, 1.15)
        clump(rr * math.cos(a), rr * math.sin(a), H * t + 3, r.uniform(5, 13), .75)
    for lvl, rr in ((0, base * 1.2), (1, base * 1.0), (2, base * .82)):
        m.tube([(0, 0, 14 * lvl), (0, 0, 14 * lvl + 11)], rr, "PODIUM", 48)
    return m


def block(kind):
    """A 25-storey tenement slab, 1 x 1 x 1 when built 20 m x 20 m x 75 m: real plates, piers, balconies, rooftop mess."""
    r = random.Random(kind + 70)
    m = Mesh()
    floors, h = 25, 3.0
    masses = [[(-10, 10, -10, 10, 25)], [(-10, 1, -10, 10, 25), (1, 10, -7, 9, 18)], [(-10, 10, -10, 0, 21), (-6, 8, 0, 10, 25)]][kind % 3]
    for x0, x1, y0, y1, top in masses:
        m.box(x0 + .5, x1 - .5, y0 + .5, y1 - .5, 0, top * h, "FAR")
        for k in range(1, top + 1):
            m.box(x0, x1, y0, y1, k * h - .28, k * h, "CONC")
        for (ax, ay), (bx, by), nx, ny in (((x0, y0), (x1, y0), 0, -1), ((x1, y0), (x1, y1), 1, 0), ((x1, y1), (x0, y1), 0, 1), ((x0, y1), (x0, y0), -1, 0)):
            l = math.hypot(bx - ax, by - ay)
            ux, uy = (bx - ax) / l, (by - ay) / l
            bays = max(2, int(l / 3.2))
            kinds = [r.random() for _ in range(bays)]

            def put(s0, s1, o0, o1, z0, z1, mat, col=(1, 1, 1)):
                xs = [ax + ux * s0 + nx * o0, ax + ux * s1 + nx * o1]
                ys = [ay + uy * s0 + ny * o0, ay + uy * s1 + ny * o1]
                m.box(min(xs), max(xs), min(ys), max(ys), z0, z1, mat, col)
            for b in range(bays + 1):
                put(l * b / bays - .2, l * b / bays + .2, -.5, .12, 0, top * h, "CONC")
            for k in range(1, top):
                for b in range(bays):
                    s0, s1 = l * b / bays + .25, l * (b + 1) / bays - .25
                    if kinds[b] < .42:
                        put(s0, s1, 0, 1.1, k * h - .15, k * h, "CONC")
                        put(s0, s1, 1.02, 1.1, k * h, k * h + r.choice((.9, 1.0, 1.0, 2.5 if r.random() < .3 else .9)), r.choice(("CONC", "SHEET", "RUST")))
                    elif r.random() < .3:
                        put(s0 + .4, s0 + 1.2, 0, .45, k * h + .3, k * h + .9, "FRAME")
                    if r.random() < .10:
                        put(s0, s1, .3, 1.2, k * h - .2, k * h + .5, "CANOPY", (r.uniform(.6, 1.2),) * 3)
                        put(s0 + .5, s1 - .7, .8, 1.25, k * h - 2.4, k * h, "CANOPY", (r.uniform(.5, 1.0),) * 3)
        for _ in range(16):
            x, y = r.uniform(x0 + .5, x1 - 3), r.uniform(y0 + .5, y1 - 3)
            m.box(x, x + r.uniform(1, 3.5), y, y + r.uniform(1, 3), top * h, top * h + r.uniform(1, 4.5), r.choice(("CONC", "SHEET", "CANOPY", "RUST", "PLANKS")))
        for _ in range(5):
            x, y = r.uniform(x0 + 1, x1 - 1), r.uniform(y0 + 1, y1 - 1)
            m.bar((x, y, top * h), (x, y, top * h + r.uniform(4, 9)), .07, "RUST")
    m.v = [(x / 20, y / 20, z / 75) for x, y, z in m.v]
    return m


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


def market_hall():
    """The old market hall that closes a commons: two lit arcades, a long tiled roof, a clock tower. 42 m wide, front at y = 0."""
    m = Mesh()
    W, D, FL, bays = 41.8, 12.0, 5.2, 11
    step = W / bays

    def arcade(x0, y, z0, width, open_w, spring, top, back, mat="HALL"):
        """One arched bay of wall, facing -y, `back` thick."""
        c, r0 = x0 + width / 2, open_w / 2
        m.box(x0, c - r0, y, y + back, z0, z0 + spring, mat)
        m.box(c + r0, x0 + width, y, y + back, z0, z0 + spring, mat)
        n = 12
        for k in range(n):
            a0, a1 = math.pi * (1 - k / n), math.pi * (1 - (k + 1) / n)
            p0, p1 = (c + r0 * math.cos(a0), z0 + spring + r0 * math.sin(a0)), (c + r0 * math.cos(a1), z0 + spring + r0 * math.sin(a1))
            q0, q1 = x0 + width * k / n, x0 + width * (k + 1) / n
            m.face([(p0[0], y, p0[1]), (p1[0], y, p1[1]), (q1, y, z0 + top), (q0, y, z0 + top)], mat)
            m.face([(p0[0], y + back, p0[1]), (p1[0], y + back, p1[1]), (p1[0], y, p1[1]), (p0[0], y, p0[1])], mat)
            for o, i in ((.22, .0),):  # raised hood round the arch
                g0, g1 = 1 + o / r0, 1 + i / r0
                e = [(c + (p[0] - c) * g, z0 + spring + (p[1] - z0 - spring) * g) for g in (g1, g0) for p in (p0, p1)]
                m.face([(e[0][0], y - .09, e[0][1]), (e[1][0], y - .09, e[1][1]), (e[3][0], y - .09, e[3][1]), (e[2][0], y - .09, e[2][1])], "HALLTRIM")
                m.face([(e[2][0], y - .09, e[2][1]), (e[3][0], y - .09, e[3][1]), (e[3][0], y, e[3][1]), (e[2][0], y, e[2][1])], "HALLTRIM")
        for x in (c - r0, c + r0):
            m.box(x - .22, x + .22, y - .1, y + back, z0 + spring - .18, z0 + spring + .06, "HALLTRIM")
        m.box(x0, x0 + width, y, y + back, z0 + top - .001, z0 + top, mat)

    for lvl in range(2):
        z = .3 + FL * lvl
        for b in range(bays):
            x0 = -W / 2 + b * step
            arcade(x0, 0, z, step, 2.7, 2.75, FL - .35, .55)
            m.box(x0 - .26, x0 + .26, -.2, .02, z, z + FL - .3, "HALLTRIM")
            m.box(x0 + .5, x0 + step - .5, 3.4, 3.5, z, z + 3.3, "LITWIN" if (b * 7 + lvl * 3) % 5 else "PAINTWOOD")
            m.ball(x0 + step / 2, 1.8, z + 3.7, .2, .2, .26, "LAMPGLOW", 10, 6)
            m.bar((x0 + step / 2, 1.8, z + 3.9), (x0 + step / 2, 1.8, z + FL - .4), .015, "DARK")
            if lvl:
                m.box(x0 + .5, x0 + step - .5, .1, .3, z + .95, z + 1.08, "HALLTRIM")
                for k in range(7):
                    x = x0 + .7 + k * (step - 1.4) / 6
                    m.tube([(x, .2, z), (x, .2, z + .3), (x, .2, z + .6), (x, .2, z + .95)], [.05, .1, .05, .07], "HALLTRIM", 6)
        m.box(W / 2 - .26, W / 2 + .26, -.2, .02, z, z + FL - .3, "HALLTRIM")
        m.box(-W / 2, W / 2, 3.5, 3.8, z, z + FL, "INTERIOR")
        m.box(-W / 2 - .3, W / 2 + .3, -.45, 3.6, z + FL - .36, z + FL - .02, "HALLTRIM")
        m.box(-W / 2 - .15, W / 2 + .15, -.25, 0, z + FL - .62, z + FL - .36, "HALLTRIM")
    H = .3 + 2 * FL
    m.box(-W / 2, W / 2, -.6, D, 0, .3, "KERB")
    m.box(-W / 2, W / 2, 3.8, D, .3, H, "HALL")
    m.box(-W / 2, -W / 2 + .4, .5, D, .3, H, "HALL")
    m.box(W / 2 - .4, W / 2, .5, D, .3, H, "HALL")
    ridge = H + 3.6  # hipped roof, eaves out over the front
    e = [(-W / 2 - .9, -1.0), (W / 2 + .9, -1.0), (W / 2 + .9, D + .8), (-W / 2 - .9, D + .8)]
    a, b = (-W / 2 + 5, D / 2, ridge), (W / 2 - 5, D / 2, ridge)
    e = [(*q, H - .05) for q in e]
    m.face([e[0], e[1], b, a], "HALLROOF")
    m.face([e[2], e[3], a, b], "HALLROOF")
    m.face([e[1], e[2], b], "HALLROOF")
    m.face([e[3], e[0], a], "HALLROOF")
    # Clock tower, standing proud of the front.
    cx, h = 5.7, 3.3

    def ring(z0, z1, o, mat="HALLTRIM"):
        m.box(cx - h - o, cx + h + o, 1.6 - h - o, 1.6 + h + o, z0, z1, mat)
    m.box(cx - h, cx + h, 1.6 - h, 1.6 + h, 5.0, 20.5, "HALL", skip="-z")
    for sx in (-1, 1):  # legs either side of a tall entrance arch
        m.box(cx + sx * (h - .8) - .8, cx + sx * (h - .8) + .8, 1.6 - h, 1.6 + h, 0, 5.0, "HALL")
    arcade(cx - h, 1.6 - h - .03, 0, 2 * h, 3.4, 3.2, 5.6, .4)
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = cx + sx * h, 1.6 + sy * h
            m.box(x - .35, x + .35, y - .35, y + .35, 0, 20.5, "HALLTRIM")
    for z, o in ((10.6, .4), (13.2, .3), (20.4, .7), (20.9, 1.0)):
        ring(z, z + .45, o)
    for ang in range(4):
        c, sn = [(1, 0), (0, 1), (-1, 0), (0, -1)][ang]

        def spin(x, y, z):
            return cx + x * c - y * sn, 1.6 + x * sn + y * c, z

        def disc(r, y, mat, r0=0.0, n=40):
            for k in range(n):
                g0, g1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
                q = [(r0 * math.sin(g0), r0 * math.cos(g0)), (r * math.sin(g0), r * math.cos(g0)), (r * math.sin(g1), r * math.cos(g1)), (r0 * math.sin(g1), r0 * math.cos(g1))]
                m.face([spin(u, y, 16.9 + v) for u, v in (q if r0 else q[1:] + q[:1])][::-1], mat)
        disc(2.15, -h - .16, "CLOCK")
        disc(2.5, -h - .24, "HALLTRIM", 2.12)
        for k in range(12):
            g = math.pi * k / 6
            u, v = math.sin(g), math.cos(g)
            w = .09 if k % 3 else .15
            m.face([spin(u * r + v * d, -h - .2, 16.9 + v * r - u * d) for r, d in ((1.5, -w), (1.5, w), (1.95, w), (1.95, -w))], "DARK")
        for g, l, w in ((4.1, 1.15, .13), (.72, 1.75, .08)):
            u, v = math.sin(g), math.cos(g)
            m.face([spin(u * r + v * d, -h - .22, 16.9 + v * r - u * d) for r, d in ((-.3, -w), (-.3, w), (l, w * .4), (l, -w * .4))], "DARK")
        for x in (-2.2, 0, 2.2):  # belfry columns
            m.tube([spin(x, -2.3, 21.3), spin(x, -2.3, 25.2)], .2, "HALLTRIM", 10)
    m.box(cx - 1.4, cx + 1.4, .2, 3.0, 21.3, 25.2, "LITWIN")
    m.box(cx - 2.9, cx + 2.9, -1.3, 4.5, 25.2, 25.7, "HALLTRIM")
    m.grid(lambda u, v: (cx + 2.6 * math.cos(6.2832 * u) * math.cos(v * 1.5) ** .8, 1.6 + 2.6 * math.sin(6.2832 * u) * math.cos(v * 1.5) ** .8,
                         25.7 + 3.0 * math.sin(v * 1.5)), 24, 10, "HALLROOF")
    m.tube([(cx, 1.6, 28.5), (cx, 1.6, 29.6), (cx, 1.6, 30.2), (cx, 1.6, 33.5)], [.55, .5, .15, .03], "HALLTRIM", 10)
    return m


def unit(mat, base=True):
    m = Mesh()
    m.box(-.5, .5, -.5, .5, 0, 1, mat, skip="-z")
    return m


def all_pieces():
    p = {
        "DX_LoggiaA3": lambda: loggia("A"), "DX_LoggiaB3": lambda: loggia("B"), "DX_DoorWall3": door_wall, "DX_WindowA3": window_a,
        "DX_WindowB3": window_b, "DX_Louvre3": louvre, "DX_Wall3": wall3, "DX_Shutter3": shutter, "DX_Entry3": entry,
        "DX_RailBars": rail_bars, "DX_RailMesh": rail_mesh, "DX_RailSheet": rail_sheet, "DX_RailConcrete": rail_concrete, "DX_RailSide": rail_side,
        "DX_BalconySlab3": balcony, "DX_Hood3": hood, "DX_Cage3": cage, "DX_Grille3": grille, "DX_WindowS": window_small,
        "DX_PipeV": lambda: pipe(.055, .014), "DX_PipeBig": lambda: pipe(.13, .025), "DX_PipeH": lambda: pipe(.09, .02, True),
        "DX_StallFrame": stall_frame, "DX_PlankTable": lambda: table("plank"), "DX_MetalTable": lambda: table("metal"), "DX_Bar": lambda: table("bar"),
        "DX_ProduceBox": produce_box, "DX_FoldedCloth": folded_cloth, "DX_Bulb": bulb, "DX_BasketLamp": basket_lamp, "DX_PaperLantern": paper_lantern,
        "DX_BladeSign": blade_sign, "DX_Steam": steam, "DX_Shack": shack, "DX_Pavement": pavement, "DX_Drain": drain, "DX_StreetLamp": lamp,
        "DX_UtilityPole": pole, "DX_Barrier": barrier, "TR_Car": car, "DX_CageLamp": cage_lamp, "DX_Planter": planter, "DX_MarketHall": market_hall, "DX_Shell": lambda: unit("FINISH"), "DX_Far": lambda: unit("FAR"), "HW_NoiseWallPanel": noise_panel,
    }

    def simple(*boxes):
        def f():
            m = Mesh()
            for b in boxes:
                m.box(*b)
            return m
        return f
    p["DX_Sheet3"] = lambda: (lambda m: (sheet(m, -1.46, 1.46, 0, 2.78, -.03, "SHEET"), m.box(-1.5, 1.5, .02, .1, 0, 2.78, "DARK"), m)[-1])(Mesh())
    p["DX_Column"] = simple((-.18, .18, -.11, .3, 0, 3, "FINISH"))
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
        p["DX_Tower%d" % i] = lambda i=i: tower(i)
        p["DX_Block%d" % i] = lambda i=i: block(i)
    for i in range(5):
        p["DX_Tarp%d" % i] = lambda i=i: tarp(i + 3)
    for i in range(3):
        p["DX_FishTray%d" % i] = lambda i=i: fish_tray(i)
    for i in range(8):
        p["DX_Cloth%d" % i] = lambda i=i: cloth(i)
    return p
