"""The colony starship's outside. Every piece is a function that returns a Kit; `layout` says where they go.

Ship frame in metres: x to port, y from the bow (0) to the engines (70), z up from the ground it stands on. Real size:
70 m long, 28 m over the engines, 16 m to the fin tips. The sections are also the ones the colony builds in the dock:
keel, frame, reactor, engines, drive, computer, plating.
"""
import math
import os
import sys

import numpy as np
from mathutils import Vector, noise

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "imperial"))
import islib  # noqa: E402
from guns import barrel, flatring  # noqa: E402
from islib import R, S, T, basis  # noqa: E402
import parts  # noqa: E402

islib.TILE.update({n: 4.0 for n in ("SS_Hull", "SS_Primer", "SS_Raw", "SS_Pale", "SS_Teal", "SS_Dark", "SS_Steel", "SS_Scorch", "SS_Void", "SS_Bronze", "IS_White", "IS_Grey", "IS_Gold", "IS_Dark",
                                "IS_Steel", "IS_Bronze")} | {"SS_Tile": 6.0, "SS_Deck": 3.4, "IS_Deck": 3.4, "SS_Rubber": 1.0, "SS_Linen": 3.0, "SS_Wool": 2.0})        # 4K sheets over 4 m: about 1000 pixels a metre
KEEP = {"IS_Lit", "IS_LitBig", "IS_Cyan", "IS_Red", "IS_Glass", "IS_Screen", "IS_Hot", "IS_Void"}
CELLS = {n: i for i, n in enumerate(("soot", "soot_wide", "burn", "oil", "oil_thin", "rust", "water", "grease", "mud", "scuffs", "number", "text", "lift", "corners", "soot_thin", "wash"))}      # SS_Marks, marks.py
KEEP.add("IS_GlassClear")
SWAP = {"IS_White": "SS_Pale", "IS_Grey": "SS_Hull", "IS_Gold": "SS_Primer", "IS_Mark": "SS_Pale"}

H, P, RAW, PALE, TEAL, DARK, STEEL, SC, TILE, VOID, CU, DECK = ("SS_Hull", "SS_Primer", "SS_Raw", "SS_Pale", "SS_Teal", "SS_Dark", "SS_Steel", "SS_Scorch", "SS_Tile", "SS_Void",
                                                              "SS_Bronze", "SS_Deck")
MIX = [(P, .12), (RAW, .20), (PALE, .12), (STEEL, .08)]                 # what the colony had lying about
AFT = [(P, .10), (RAW, .22), (SC, .32), (STEEL, .08)]

MENDED = {P, RAW, PALE, STEEL, SC}


class Kit(islib.Kit):
    def box(self, c, s, mat, ch=.02, tone=None, rot=None):
        """The borrowed furniture has small square pilot lights: here each is a round glass bead in a metal collar."""
        flat = min(range(3), key=lambda i: s[i])
        wide = sorted(s)[1:]
        if mat not in ("IS_Cyan", "IS_Red", "IS_Lit") or wide[1] > .05 or wide[1] > wide[0] * 1.7 or wide[0] < .019:
            return super().box(c, s, mat, ch, tone, rot)
        axis, r = Vector([float(i == flat) for i in range(3)]), wide[0] * .42
        with self.at(T(*c) @ (R(*rot) if rot else T())):
            self.cyl(-axis * s[flat] * .5, axis * s[flat] * .5, r * 1.45, STEEL, 14, ch=.002)
            self.ball((0, 0, 0), max(r, s[flat] * .5 + r * .45), mat, 12)

    def plate(self, P, t, mat, *a, **kw):
        """Odd plates come in patches, where the hull was mended or hit, not sprinkled evenly over it."""
        if mat in MENDED and self.mend:
            c = self.M @ (sum((Vector(p) for p in P), Vector()) / len(P))
            if noise.noise(Vector((c.x * .16, c.y * .13, c.z * .2)) + Vector((3.1, 7.7, 1.3))) < .10:
                mat = self.mend
        super().plate(P, t, mat, *a, **kw)

    mend = None

    def armour(self, pts, mat, *a, **kw):
        self.mend = mat if mat == H else None
        super().armour(pts, mat, *a, **kw)
        self.mend = None

    wall = True

    def plates(self, P, mat, size=(2.2, 5.0), t=(.05, .16), gap=.035, ch=.025, spread=.12, detail=.25, **kw):
        """Uneven on purpose: some stretches of small plates, some of big ones, and working parts gathered on a few of them."""
        k = self.rng.choice((.55, .75, 1.0, 1.0, 1.25)) if self.mend else 1.0
        n = (self.M.to_3x3() @ islib.newell([Vector(p) for p in P])).normalized()
        self.wall = abs(n.z) < .85 and n.z > -.6
        super().plates(P, mat, (size[0] * k, size[1] * k), t, gap, ch, spread, min(.92, detail * 2.0), **kw)

    def trinket(self, w, h, mat, tone):
        parts.scatter(self, w, h, mat, tone)

    def mark(self, name, at, size, much=1.0, top=False, bottom=False, turn=0.0, depth=.30):
        """Dirt or writing laid over whatever is under it: `at` is its middle, or the middle of its upper or lower edge."""
        x, y = at
        y += -size[1] * .47 if top else size[1] * .47 if bottom else 0
        self.marks.append((self.M @ T(x, y, 0) @ R(0, 0, turn), CELLS[name], size, much, depth))

    def mark_on(self, name, o, n, size, much=1.0, up=(0, 0, 1), **kw):
        """The same by a point in space and the way the surface looks; `up` is where the mark's upper edge points."""
        with self.at(basis(o, n, up)):
            self.mark(name, (0, 0), size, much, **kw)

    def __init__(self, *a, **kw):
        super().__init__(*a, **kw)
        self.marks = []
        self.indoors = self.name.startswith("SS_In")

    def lay_marks(self):
        """Cuts every mark out of the faces under it and lays the copy 3 mm higher."""
        if not self.marks:
            return
        V = np.array(self.v, np.float32)
        L = np.fromiter((i for f in self.f for i in f), np.int32)
        at = np.concatenate([[0], np.cumsum([len(f) for f in self.f])[:-1]])
        ok = np.array([m not in KEEP and m != VOID and m != "SS_Rubber" for m in self.m])
        todo, self.marks = self.marks, []
        for M, cell, (w, h), much, depth in todo:
            I = np.array(M.inverted(), np.float32)
            q = V @ I[:3, :3].T + I[:3, 3]
            lo, hi = np.minimum.reduceat(q[L], at), np.maximum.reduceat(q[L], at)
            hit = ok & (lo[:, 0] < w / 2) & (hi[:, 0] > -w / 2) & (lo[:, 1] < h / 2) & (hi[:, 1] > -h / 2) & (lo[:, 2] < .25) & (hi[:, 2] > -depth)
            flip = M.to_3x3().determinant() < 0                                           # writing stays readable on the mirrored side
            for i in np.nonzero(hit)[0]:
                f = self.f[i]
                P = [Vector(q[j].tolist()) for j in f]
                n = islib.newell(P) * (-1 if flip else 1)
                if n.z < .4:
                    continue
                for ax, k in ((0, -w / 2), (0, w / 2), (1, -h / 2), (1, h / 2)):
                    if len(P) > 2:
                        P = islib.cut(P, ax, k)[k < 0]
                if len(P) < 3:
                    continue
                uv = [(p.x / w + .5, p.y / h + .5) for p in P]
                if flip:
                    uv = [(1 - a, b) for a, b in uv]
                uv = [((cell % 4 + a) / 4, 1 - (cell // 4 + 1 - b) / 4) for a, b in uv]
                base = len(self.v)
                self.v.extend(M @ (p + n * .003) for p in P)
                self.f.append(list(range(base, base + len(P))))
                self.m.append("SS_Marks")
                self.uv.append(uv)
                self.sm.append(self.sm[i])
                self.col.append((much, 0.0, 0.0))
                self.pl.append([(0, 0, 0, 0)] * len(P))

    def mesh(self):
        self.lay_marks()
        n = self.m.index("SS_Marks") if "SS_Marks" in self.m else len(self.m)
        self.col = [(.5 + (t - .5) * .7, e * .42, d) for t, e, d in self.col[:n]] + self.col[n:]                              # edges rubbed, not outlined
        self.m = [m if m in KEEP or not m.startswith("IS_") else SWAP.get(m, "SS" + m[2:]) for m in self.m]
        return super().mesh()


def sec(y, *half):
    """Closed section across the ship at y from its port half, bottom to top [(x, z)...]."""
    return [(x, y, z) for x, z in half] + [(-x, y, z) for x, z in reversed(half)]


def loft(k, a, b, mat=H, size=(1.7, 3.4), mats=MIX, ends=False, **kw):
    """Armoured block between two sections; the flat faces across the ship stay bare unless `ends`."""
    k.armour(a + b, mat, size, skip=None if ends else (lambda n, c: abs(n.y) > .985), mats=mats, t=kw.pop("t", (.05, .15)), detail=kw.pop("detail", .4), **kw)


def weld(k, a, b, r=.035):
    """A rough weld bead."""
    a, b = Vector(a), Vector(b)
    n = max(2, int((b - a).length / .22))
    k.tube([a.lerp(b, i / n) + Vector((k.rng.uniform(-1, 1), k.rng.uniform(-1, 1), k.rng.uniform(-1, 1))) * r * .4 for i in range(n + 1)], r, SC, 5)


def patch(k, o, n, w, h, mat, up=(0, 0, 1), t=.05):
    """Plate of another colour bolted and welded over a hole."""
    with k.at(basis(o, n, up) @ R(0, 0, k.rng.uniform(-3, 3))):
        c = k.rng.uniform(.1, .3) * min(w, h)
        Q = [(-w / 2, -h / 2, 0), (w / 2 - c, -h / 2, 0), (w / 2, -h / 2 + c, 0), (w / 2, h / 2, 0), (-w / 2, h / 2, 0)]
        k.plate(Q, t, mat, .015, k.rng.uniform(.4, .6))
        for i in range(5):
            weld(k, Vector(Q[i]) + Vector((0, 0, .02)), Vector(Q[(i + 1) % 5]) + Vector((0, 0, .02)), .022)
        for x in (-1, 0, 1):
            for y in (-1, 1):
                with k.at(T(x * (w / 2 - .14) * .9, y * (h / 2 - .13), t)):
                    k.bolt(.035)


def pipes(k, a, b, n=4, gap=.24, mats=(STEEL, CU, DARK, STEEL), r=(.05, .1), up=(0, 0, 1), clamps=2.2):
    """A run of pipes side by side with clamps."""
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    s = d.cross(Vector(up)).normalized()
    for i in range(n):
        q = s * (i - (n - 1) / 2) * gap
        k.cyl(a + q, b + q, k.rng.uniform(*r), k.rng.choice(mats), 10, ch=0)
    L = (b - a).length
    for j in range(1, max(2, int(L / clamps))):
        p = a.lerp(b, j / max(2, int(L / clamps)))
        k.bar(p - s * (n * gap / 2 + .05), p + s * (n * gap / 2 + .05), .09, .26, STEEL, .015, up)


# ---------------------------------------------------------------- sections of the hull (port half, bottom to top)
N0 = ((1.5, 4.7), (2.5, 5.3), (2.5, 6.2), (2.0, 6.8))
N1 = ((3.1, 3.7), (4.6, 4.9), (4.6, 7.1), (4.0, 7.9))
F0 = ((4.6, 3.0), (6.8, 4.9), (6.8, 8.7), (4.7, 11.3))
M1 = ((5.3, 2.9), (7.4, 4.9), (7.4, 9.0), (5.0, 11.9))
D0 = ((4.5, 3.3), (6.2, 5.1), (6.2, 8.8), (4.2, 11.0))
T0 = ((4.7, 3.1), (6.4, 5.0), (6.4, 9.0), (4.5, 11.7))
T1 = ((4.1, 3.3), (5.2, 5.0), (5.2, 8.7), (3.6, 10.5))


def mid(a, b, f):
    return tuple((p[0] + (q[0] - p[0]) * f, p[1] + (q[1] - p[1]) * f) for p, q in zip(a, b))


def grow(s, d, e=None):
    return tuple((x + d, z + (-1 if i < 1 else 1 if i > 2 else 0) * (d if e is None else e)) for i, (x, z) in enumerate(s))


def nose():
    """Lower jaw: blunt armoured prow with the sensor bay in it."""
    k = Kit("SS_Nose")
    # core, set back so a bay stays open in front
    loft(k, sec(1.6, *mid(N0, N1, .10)), sec(7, *N1), DARK, mats=[(STEEL, .3)], detail=.2, ends=True)
    loft(k, sec(7, *N1), sec(12, *mid(N1, F0, .5)), H)
    # heavy cheek plates left and right and a brow, leaving the sensor bay between them
    for s in (1, -1):
        with k.at(S(s, 1, 1)):
            pts = [(1.35, 0, 4.75), (2.65, 0, 5.25), (2.65, 0, 6.25), (1.35, 0, 6.6), (3.3, 7.2, 3.6), (4.85, 7.2, 4.8), (4.85, 7.2, 7.2), (3.3, 7.2, 7.7)]
            k.armour(pts, H, (1.4, 2.8), t=(.07, .16), mats=MIX, detail=.35)
            patch(k, (3.86, 3.9, 5.9), (1, -.30, 0), 1.7, 1.0, PALE, t=.09)
            k.bar((2.7, .15, 6.3), (4.9, 7.1, 7.24), .2, .2, STEEL, .04)
            for y in (2.2, 3.4):                                                         # manoeuvring jets
                nozzle(k, (2.72 + y * .31, y, 5.05), (1, -.25, -.25), .15)
                k.mark_on("soot_wide" if y > 3 else "soot", (3.30 + y * .27, y + 1.35, 5.42), (.92, -.27, -.28), (1.7, 3.0), 1.0, up=(0, 1, .12), depth=1.0)
                k.mark_on("burn", (2.76 + y * .31, y, 5.05), (.8, -.25, -.6), (1.1, 1.1), 1.0, depth=.8)
            for e in ((3.2, 1.6, 4.78), (4.72, 7.0, 4.72)):                                # where the pipes go in and come out
                k.box(e, (.30, .22, .46), DARK, .03)
            k.mark_on("number", (4.45, 5.95, 6.1), (1, -.30, 0), (1.9, 1.9), .85, depth=.7)
            k.mark_on("lift", (5.0, 9.0, 5.35), (1, -.12, 0), (.8, .8), .8, depth=.7)
            k.mark_on("mud", (2.3, .1, 5.2), (0, -1, 0), (1.5, 1.2), .8, depth=.8)
            pipes(k, (3.2, 1.6, 4.78), (4.72, 7.0, 4.72), 3, .11, r=(.022, .04), up=(1, -.3, -.4), clamps=.8)
    k.armour([(x, y, z) for x in (-1.5, 1.5) for y, z in ((-.35, 6.0), (-.35, 6.6), (2.4, 6.2), (2.4, 7.0))], P, (1.3, 2.4), t=(.05, .1), mats=[(RAW, .3)])
    # sensor bay: dish, camera balls, lidar drums, cables
    with k.at(T(0, .9, 5.35) @ R(90, 0, 0)):
        k.lathe([(.95, .42), (.8, .30), (.55, .16), (.2, .06), (.02, .05)], STEEL, 28, None, .6, False)
        k.lathe([(1.0, .30), (1.02, .44), (.95, .44)], DARK, 28, None, .5, False)
        k.cyl((0, 0, .05), (0, 0, .75), .05, STEEL, 8)
        k.cyl((0, 0, .72), (0, 0, .9), .15, DARK, 12)
        for i in range(3):
            a = math.tau * i / 3 + .5
            k.cyl((math.cos(a) * .9, math.sin(a) * .9, .38), (0, 0, .75), .025, STEEL, 6, ch=0)
    for x, z, r in ((-1.05, 6.0, .2), (1.05, 6.0, .16), (1.12, 5.1, .14)):
        k.ball((x, .7, z), r, DARK, 14)
        k.cyl((x, .55, z), (x, .7 - r - .05, z), r * .6, "IS_Glass", 14)
        k.box((x, .95, z), (r * 1.6, .4, r * 2.6), STEEL, .03)
    k.works([(-1.4, 1.5, 4.8), (1.4, 1.5, 4.8), (1.4, 1.5, 6.4), (-1.4, 1.5, 6.4)], .4, .9, (DARK, STEEL), .2)
    k.box((0, -.25, 4.62), (3.1, 1.5, .28), STEEL, .06)                                   # bumper bar with tow eyes
    for x in (-1.1, 1.1):
        with k.at(T(x, -1.0, 4.62) @ R(90, 0, 90)):
            k.lathe([(.22 + .06 * math.cos(q), .06 * math.sin(q)) for q in [math.tau * i / 8 for i in range(9)]], STEEL, 14, None, .5, False)
    for x in (-1.9, 1.9):                                                                 # landing lamps under the cheeks
        k.box((x, .2, 4.55), (.62, .5, .42), DARK, .05)
        for q in (-.14, .14):
            with k.at(T(x + q, -.04, 4.55) @ R(90, 0, 0)):
                parts.headlamp(k, .115)
        k.tube([(x, .4, 4.72), (x * .95, .7, 4.85), (x * .8, 1.1, 4.8)], .022, "SS_Rubber", 6)
    k.mark_on("scuffs", (0, -.95, 4.65), (0, -1, 0), (2.6, .5), 1.0, depth=.4)
    return k


CAB_LO = ((0, 3.38), (1.75, 3.55), (3.25, 4.30), (4.12, 6.0), (4.52, 8.6), (4.70, 12.5))      # half width, y: the cab's outline at the sill
CAB_HI = ((0, 5.18), (1.30, 5.30), (2.42, 5.90), (3.18, 7.25), (3.66, 9.4), (3.90, 12.5))      # ... and under the roof
CAB_PANES = (0.0, 3 / 24, 9 / 24, 14 / 24, 19 / 24, 1.0)                                                # joints along the half outline from the middle of the front


def cab_curve(Q, f):
    """Point on the smooth cab outline; f -1 starboard aft, 0 the middle of the front, 1 port aft."""
    P = [Vector(p) for p in Q]
    P = [Vector((-P[1].x, P[1].y))] + P + [P[-1] * 2 - P[-2]]
    t = min(abs(f), 1) * (len(Q) - 1)
    i = min(int(t), len(Q) - 2)
    t -= i
    a, b, c, d = P[i:i + 4]
    p = ((b * 2) + (c - a) * t + (a * 2 - b * 5 + c * 4 - d) * t * t + (b * 3 - a - c * 3 + d) * t ** 3) / 2
    return Vector((p.x if f >= 0 else -p.x, p.y))


def cab_panes():
    """[(f0, f1)] from starboard aft to port aft: one broad pane in front, four each side, the last of them armour."""
    j = [-f for f in CAB_PANES[:0:-1]] + list(CAB_PANES[1:])
    return list(zip(j, j[1:]))


def cab_grid(lo, hi, z0, z1, f0, f1, nu=10, nv=6, bow=.07, off=0.0, inside=False):
    """A pane as a bent sheet: follows the outline and swells a little in the middle. Points [row][column], and the outward normals."""
    G = []
    for j in range(nv + 1):
        v = j / nv
        row = []
        for i in range(nu + 1):
            u = i / nu
            a, b = cab_curve(lo, f0 + (f1 - f0) * u), cab_curve(hi, f0 + (f1 - f0) * u)
            row.append(Vector((*a.lerp(b, v), z0 + (z1 - z0) * v)))
        G.append(row)
    n = (G[0][-1] - G[0][0]).cross(G[-1][nu // 2] - G[0][nu // 2]).normalized()
    if n.y > .5 or n.dot(Vector((G[0][nu // 2].x, G[0][nu // 2].y - 9, 0))) < 0:
        n = -n
    for j in range(nv + 1):
        for i in range(nu + 1):
            u, v = i / nu, j / nv
            G[j][i] += n * (bow * 16 * u * (1 - u) * v * (1 - v) + off)
    return G, n


def cab_glass(k, G, n, dust=.5, inside=False):
    """The glass of one pane, once over SS_Glass, facing out (or in)."""
    nv, nu = len(G) - 1, len(G[0]) - 1
    V = [p for row in G for p in row]
    F, uv = [], []
    for j in range(nv):
        for i in range(nu):
            q = [(j, i), (j, i + 1), (j + 1, i + 1), (j + 1, i)]
            f = [a * (nu + 1) + b for a, b in q]
            if (islib.newell([V[x] for x in f]).dot(n) < 0) != inside:
                q, f = q[::-1], f[::-1]
            F.append(f)
            uv.append([(b / nu, a / nv) for a, b in q])
    k.add(V, F, "IS_GlassClear", dust, smooth=True, uvs=uv)


def cab_seal(k, G, n, r=.030, mat="SS_Rubber"):
    """Rubber all round the pane, and the screwed metal strip that holds it."""
    nv, nu = len(G) - 1, len(G[0]) - 1
    loop = G[0][:-1] + [G[j][-1] for j in range(nv)] + G[-1][:0:-1] + [G[j][0] for j in range(nv, 0, -1)]
    c = sum(loop, Vector()) / len(loop)
    k.tube([p + (c - p).normalized() * .055 + n * .006 for p in loop + loop[:1]], r, mat, 8)
    L = [p + (c - p).normalized() * -.005 + n * .018 for p in loop + loop[:1]]
    for a, b in zip(L, L[1:]):
        k.bar(a, b, .075, .030, STEEL, .008, n)
    d = 0
    for a, b in zip(L, L[1:]):
        m = max(1, round((b - a).length / .16))
        for i in range(m):
            with k.at(basis(a.lerp(b, (i + .5) / m) + n * .015, n)):
                k.bolt(.013)


def bridge():
    """The bridge on top of the prow: big bent panes in screwed frames round a lit cab, with the desks and seats seen inside."""
    k = Kit("SS_Bridge")
    ZS, ZT = 8.15, 10.15
    hi = [(2.35, 5.35), (3.35, 7.2), (3.9, 12.5)]
    base = [(3.4, 3.2), (4.5, 6.0), (4.9, 12.5)]
    # plinth
    pts = [(s * x, y, z) for x, y in base for s in (1, -1) for z in (7.0, ZS - .12)]
    k.armour(pts, H, (1.3, 2.6), t=(.05, .12), mats=MIX, detail=.5, face=lambda n_, c_: dict(detail=0) if n_.z > .9 else None)
    fs = [i / 24 for i in range(-24, 25)]
    A = [Vector((*cab_curve(CAB_LO, f), ZS)) for f in fs]
    B = [Vector((*cab_curve(CAB_HI, f), ZT)) for f in fs]
    n = len(A)
    # inside: deck, back wall, desks, seats, soft lamps
    k.add([(p.x * .985, p.y + .03, ZS - .06) for p in A], [tuple(range(n))], DECK, .5)
    k.add([(p.x, p.y, ZT + .02) for p in B], [tuple(range(n))[::-1]], DARK, .5)
    k.works([(3.7, 12.3, ZS - .1), (-3.7, 12.3, ZS - .1), (-3.7, 12.3, ZT), (3.7, 12.3, ZT)], .4, .9, (DARK, STEEL, H), .15)
    for x, y, a in ((-1.5, 5.75, 0), (1.5, 5.75, 0), (3.25, 8.6, 90), (-3.25, 8.6, -90), (0, 8.4, 0)):
        with k.at(T(x, y, ZS - .06) @ R(0, 0, a)):
            k.box((0, 0, .42), (1.35, .5, .84), DARK, .05)
            k.box((0, -.06, .86), (1.42, .62, .05), RAW, .012)
            for i in range(14):
                k.box((-.58 + i * .09, .1, .895), (.035, .05, .02), k.rng.choice((STEEL, PALE, P, DARK)), .004)
            for q in (-.36, .36):
                k.box((q, -.10, 1.10), (.62, .05, .40), DARK, .02, rot=(-18, 0, 0))
                k.box((q, -.068, 1.105), (.55, .012, .33), "IS_Screen", 0, .7, rot=(-18, 0, 0))
            k.box((0, 1.15, .45), (.52, .52, .12), "SS_Rubber", .05)
            k.box((0, 1.44, .92), (.50, .12, .85), "SS_Rubber", .05, rot=(-8, 0, 0))
            k.box((0, 1.52, 1.40), (.28, .10, .20), "SS_Rubber", .04)
            for q in (-.32, .32):
                k.box((q, 1.2, .68), (.07, .42, .05), DARK, .015)
            k.cyl((0, 1.2, 0), (0, 1.2, .4), .06, STEEL, 10)
            k.cyl((0, 1.2, 0), (0, 1.2, .04), .24, RAW, 14)
    for x in (-1.7, 1.7):
        for y in (7.75, 9.0, 10.25):
            with k.at(T(x, y, ZT) @ R(180, 0, 90)):
                parts.tube_lamp(k, 1.15, .6)
        k.cyl((x + .05, 7.2, ZT - .03), (x + .05, 10.8, ZT - .03), .014, "SS_Rubber", 7, ch=0)
    for i in range(5):                                                                    # cable runs under the ceiling
        k.cyl((-.5 + i * .25, 5.8, ZT - .06), (-.5 + i * .25, 12.2, ZT - .06), k.rng.uniform(.02, .045), k.rng.choice((STEEL, CU, "SS_Rubber")), 7, ch=0)
    # the window band
    for i, (f0, f1) in enumerate(cab_panes()):
        G, nn = cab_grid(CAB_LO, CAB_HI, ZS, ZT, f0, f1)
        if i in (0, 8):                                                                   # the last field aft is armour
            k.plate([G[0][0], G[0][-1], G[-1][-1], G[-1][0]], .12, RAW if i else H, .03, back=True)
            continue
        cab_glass(k, G, nn, .5 + k.rng.uniform(-.08, .12))
        cab_seal(k, G, nn)
        up = (G[-1][5] - G[0][5]).normalized()
        across = (G[0][-1] - G[0][0]).normalized()
        # wiper: motor box, spindle, arm and blade lying on the glass; the clean half round is in the sheet
        o = G[0][5] + nn * .06 - up * .05
        lean = 21 + (i * 7) % 4 if i > 4 else -21 - (i * 7) % 4
        with k.at(basis(o, nn, up)):
            k.box((0, -.03, .0), (.26, .15, .13), DARK, .02)
            k.cyl((0, 0, .02), (0, 0, .10), .035, STEEL, 10)
        L = .74 * (G[-1][5] - G[0][5]).length
        d = (up * math.cos(math.radians(lean)) + across * math.sin(math.radians(lean))).normalized()
        bow = lambda t: nn * (.045 + .07 * math.sin(math.pi * min(1, t)))                 # noqa: E731
        k.tube([o + d * L * t + bow(t) + nn * .035 for t in (0, .3, .6, .78)], .013, DARK, 6)
        k.tube([o + d * L * t + bow(t) for t in (.36, .55, .75, .95, 1.05)], .014, "SS_Rubber", 6)
        k.tube([o + d * L * t + bow(t) + nn * .018 for t in (.36, .7, 1.05)], .008, STEEL, 5)
        for q in (-.3, .3):                                                               # washer jets
            k.cyl(o + across * q - up * .02, o + across * q + nn * .05, .018, DARK, 7)
            k.tube([o + across * q - nn * .02, o + across * q - up * .06 + nn * .01, o - up * .06 + nn * .02], .008, "SS_Rubber", 5)
        k.mark_on("wash", G[0][5] - up * .28 + nn * .05, (nn.x, nn.y, max(0, nn.z * .2)), (1.5, .55), .8, depth=.5)
    j = [f for f, _ in cab_panes()] + [1.0]
    for i, f in enumerate(j):                                                             # posts between the panes
        a, b = Vector((*cab_curve(CAB_LO, f), ZS)), Vector((*cab_curve(CAB_HI, f), ZT))
        e = cab_curve(CAB_LO, min(1, f + .02)) - cab_curve(CAB_LO, max(-1, f - .02))
        o = Vector((e.y, -e.x, 0)).normalized()
        o = (o - (b - a).normalized() * o.dot((b - a).normalized())).normalized()
        k.bar(a - o * .02, b - o * .02, .17, .20, H if i % 3 else RAW, .03, o)
        k.bar(a + o * .075, b + o * .075, .085, .03, STEEL, .008, o)
        for q in range(12):
            with k.at(basis(a.lerp(b, (q + .5) / 12) + o * .09, o)):
                k.bolt(.017)
        k.mark_on("rust", a.lerp(b, .15) + o * .08, o, (.35, .7), .7)
    for q in range(n - 1):                                                                # sill, head rail and brow follow the bend
        a, b, c, d = A[q], A[q + 1], B[q + 1], B[q]
        o = Vector(((b - a).y, -(b - a).x, 0)).normalized()
        w = (b - a).normalized() * .02
        k.bar(a - w + o * .03, b + w + o * .03, .24, .20, STEEL, .03, (0, 0, 1))
        k.bar(a - w + o * .16 - Vector((0, 0, .07)), b + w + o * .16 - Vector((0, 0, .07)), .16, .04, RAW, .01, (0, 0, 1))
        o = Vector(((c - d).y, -(c - d).x, 0)).normalized()
        w = (c - d).normalized() * .02
        k.bar(d - w + o * .02, c + w + o * .02, .22, .20, STEEL, .03, (0, 0, 1))
        k.bar(d - w * 1.5 + o * .20 + Vector((0, 0, .11)), c + w * 1.5 + o * .20 + Vector((0, 0, .11)), .52, .07, H, .02, (0, 0, 1))      # brow against the sun
        if q % 3 == 0:
            k.bar(d + o * .05 + Vector((0, 0, .02)), d + o * .40 + Vector((0, 0, .08)), .04, .08, STEEL, .01, (0, 0, 1))
    # roof
    roof = [(s * x * 1.02, y - .1, ZT) for x, y in hi for s in (1, -1)] + [(s * x * .8, y + .7 if y < 12 else y, ZT + .75) for x, y in hi for s in (1, -1)]
    k.armour(roof, H, (1.2, 2.6), t=(.05, .11), mats=MIX, detail=.6)
    k.box((-1.4, 9.6, ZT + .95), (1.3, 1.6, .4), PALE, .06)
    k.cyl((1.2, 8.6, ZT + .7), (1.2, 8.6, ZT + 1.02), .5, STEEL, 16)                      # escape hatch with a wheel
    k.cyl((1.2, 8.6, ZT + 1.02), (1.2, 8.6, ZT + 1.1), .36, P, 16)
    for s in (1, -1):                                                                     # lamp bar on the brow
        k.box((s * 1.7, 5.2, ZT + .45), (.8, .3, .3), DARK, .04)
        for j in (-.2, .2):
            with k.at(T(s * 1.7 + j, 5.06, ZT + .45) @ R(90, 0, 0)):
                parts.headlamp(k, .15)
        k.tube([(s * 1.7, 5.3, ZT + .58), (s * 1.7, 5.5, ZT + .72), (s * 1.6, 5.9, ZT + .70)], .02, "SS_Rubber", 6)
        for q in (-.44, .44):                                                             # held by a bracket at each end
            k.box((s * 1.7 + q, 5.28, ZT + .36), (.05, .34, .5), STEEL, .01)
            k.cyl((s * 1.7 + q * 1.04, 5.2, ZT + .45), (s * 1.7 + q * 1.14, 5.2, ZT + .45), .045, RAW, 6, ch=.006)
    # fairing back into the hull
    k.armour([(s * x, y, z) for s in (1, -1) for x, y, z in ((4.8, 12.3, 7), (3.7, 12.3, ZT + .6), (4.9, 12.3, 8.4), (6.6, 17, 8.6), (4.6, 17, 11.2), (6.6, 17, 7))], H, (1.6, 3.2), t=(.05, .13), mats=MIX,
             skip=lambda n_, c_: abs(n_.y) > .98)
    return k


def nozzle(k, o, d, r, mat=SC):
    """Small manoeuvring jet: bell in a burnt patch."""
    with k.at(basis(o, d)):
        k.cyl((0, 0, -.1), (0, 0, .05), r * 1.9, SC, 14)
        k.lathe([(r * .6, .02), (r * .75, r * .5), (r * 1.1, r * 1.5), (r * 1.18, r * 1.5), (r * 1.18, r * 1.6), (r * 1.02, r * 1.6), (r * .6, r * .5), (.01, r * .2)], mat, 16, None, .4, False)


def hold():
    """The long middle: three decks high, cargo hold below, crew deck above. Belts, trench, side door, windows, tanks."""
    k = Kit("SS_Hold")
    ys = [12, 17, 25, 33, 40]
    cs = [mid(N1, F0, .5), F0, mid(F0, M1, .33), mid(F0, M1, .7), M1]
    for i in range(4):
        loft(k, sec(ys[i], *cs[i]), sec(ys[i + 1], *cs[i + 1]), H, (1.7, 3.6), detail=.5)
    # belly: heat shield bricks on their own thick slabs
    for i in range(5):
        y0, y1 = 9.5 + i * 6.05, 15.4 + i * 6.05
        w = 3.0 + min(1, i * .6 + .2) * 2.2
        k.plate([(-w, y1, 2.92), (w, y1, 2.92), (w, y0, 2.92), (-w, y0, 2.92)], .16, TILE, .05)
    for s in (1, -1):
        with k.at(S(s, 1, 1)):
            # armour belt low on the side, in separate slabs with gaps
            y = 17.6
            while y < 38.5:
                L = k.rng.uniform(2.6, 4.6)
                L = min(L, 39.6 - y)
                x = 6.8 + (y + L / 2 - 17) / 23 * .6
                if not (26.6 < y + L / 2 < 32.6 and s == 1):
                    m = k.rng.choice((H, H, H, P, RAW))
                    k.armour([(x - .1, yy, zz) for yy in (y + .05, y + L - .05) for zz in (4.7, 7.0)] + [(x + .42, yy, zz) for yy in (y + .2, y + L - .2) for zz in (5.05, 6.7)], m, (1.5, 3), t=(.04, .08), mats=[(RAW, .1)], detail=.5)
                y += L
            # sunk trench with pipes between belt and crew deck
            pipes(k, (7.02, 17.5, 7.42), (7.55, 39.6, 7.55), 4, .2, up=(1, 0, 0))
            k.bar((6.9, 17.3, 7.92), (7.5, 39.7, 8.05), .34, .12, STEEL, .03)
            # crew deck windows: deep frames, some dark, some shuttered
            for j, y in enumerate((19.0, 20.6, 24.4, 26.0, 33.8, 35.4, 37.0)):
                x = 6.86 + (y - 17) / 23 * .6
                k.box((x, y, 8.5), (.34, 1.15, .72), DARK, .08)
                k.box((x + .1, y, 8.5), (.24, 1.0, .58), STEEL, .05)
                if (j + (s > 0)) % 3:
                    k.box((x + .125, y, 8.5), (.01, .78, .40), "IS_LitBig", .0, .35 + .1 * (j % 4))       # the cabin behind, softly lit
                    k.box((x + .14, y + .2, 8.40), (.02, .16, .22), DARK, .01)
                    k.box((x + .14, y - .24, 8.52), (.02, .05, .40), DARK, .01)
                    G = [[Vector((x + .20 + .045 * 16 * u * (1 - u) * v * (1 - v), y - .40 + .80 * u, 8.29 + .42 * v)) for u in (0, .15, .35, .5, .65, .85, 1)] for v in (0, .2, .5, .8, 1)]
                    cab_glass(k, G, Vector((1, 0, 0)), .75)
                    k.tube([G[0][0], G[0][-1], G[-1][-1], G[-1][0], G[0][0]], .022, "SS_Rubber", 6)
                    k.box((x + .23, y, 8.78), (.1, .95, .1), RAW, .02)
                else:
                    for q in range(4):
                        k.box((x + .22, y, 8.32 + q * .12), (.06, .82, .07), RAW, .01, rot=(0, 25, 0))
                k.mark_on("water" if j % 2 else "rust", (x + .1, y, 7.75), (1, 0, 0), (1.1, 1.1), .9, depth=.6)
            # upper slope: handrail, ladder, vents, patches
            sl = Vector((6.8 - 4.7, 0, 8.7 - 11.3)).normalized()
            nn = Vector((-sl.z, 0, sl.x))
            for y, w, h, m in ((18.6, 1.9, 1.3, PALE), (22.8, 1.5, 1.7, RAW), (28.6, 2.4, 1.2, P), (35.6, 1.6, 1.6, PALE), (37.7, 1.3, 1.0, TEAL)):
                f = (y - 17) / 23
                o = Vector((5.75 + f * .45, y, 10.0 + f * .45)) + Vector((abs(nn.x), 0, abs(nn.z))) * .14
                patch(k, o, (abs(nn.x), 0, abs(nn.z)), w, h, m)
            for y in (20.8, 31.4):
                f = (y - 17) / 23
                for q in range(6):
                    k.bar((6.75 + f * .6 - q * .33, y - .22, 8.95 + f * .3 + q * .42), (6.75 + f * .6 - q * .33, y + .22, 8.95 + f * .3 + q * .42), .05, .05, STEEL, .01)
                for e in (-.24, .24):
                    k.bar((6.98 + f * .6, y + e, 8.75 + f * .3), (4.95 + f * .5, y + e, 11.35 + f * .5), .06, .06, STEEL, .01)
            k.rail([(4.45, 17.6, 11.35), (4.72, 39.4, 12.0)], .95, 2.4, STEEL)
            # strapped tanks under the belt
            for j, y in enumerate((22.2, 25.2) if s > 0 else (20.4, 23.4, 26.4, 29.4)):
                with k.at(T(6.5, y, 4.02) @ R(-90, 0, 0)):
                    m = (PALE, P, H, TEAL)[(j + (s > 0)) % 4]
                    k.lathe([(.05, -1.28), (.38, -1.18), (.55, -.95), (.6, -.7), (.6, .7), (.55, .95), (.38, 1.18), (.05, 1.28)], m, 20, None, None, False)
                    for z in (-.7, 0, .7):
                        k.lathe([(.6, z - .06), (.645, z - .05), (.645, z + .05), (.6, z + .06)], STEEL, 20, None, None, False)
                    k.cyl((0, 0, 1.2), (0, 0, 1.45), .1, STEEL, 8)
                k.tube([(6.5, y + 1.4, 4.02), (6.55, y + 1.55, 4.3), (6.7, y + 1.55, 4.8)], .05, CU, 6)
                k.mark_on("oil", (7.12, y + .9, 3.95), (1, 0, 0), (.9, 1.1), .9, depth=1.0)
            # cables and thin pipes laid over the slope, and along the edge of the belly
            for q, (za, r_, m) in enumerate(((.22, .030, "SS_Rubber"), (.26, .022, "SS_Rubber"), (.30, .034, CU), (.62, .026, STEEL), (.66, .022, "SS_Rubber"))):
                pts = []
                for i in range(24):
                    y = 17.4 + i * .95
                    f = (y - 17) / 23
                    e = za + (.05 if q > 2 else -.04) * math.sin(i * .7) * (i in (6, 7, 8, 15, 16)) + k.rng.uniform(-.002, .002)
                    pts.append(Vector((6.8 + f * .6 + (4.7 - 6.8 + f * -.3) * e, y, 8.7 + f * .3 + (2.6 + f * .3) * e)) + Vector((abs(nn.x), 0, abs(nn.z))) * .20)
                k.tube(pts, r_, m, 7)
            for za in (.26, .64):
                for i in range(12):
                    y = 18.0 + i * 1.8
                    f = (y - 17) / 23
                    o = Vector((6.8 + f * .6 + (4.7 - 6.8 + f * -.3) * za, y, 8.7 + f * .3 + (2.6 + f * .3) * za))
                    with k.at(basis(o, (abs(nn.x), 0, abs(nn.z)))):
                        k.box((0, 0, .11), (.05, .26 if za < .5 else .17, .22), STEEL, .008, rot=(0, 0, 0))
            for y in (17.8, 26.2, 39.0):                                                  # boxes the cables run through
                f = (y - 17) / 23
                with k.at(basis((6.8 + f * .6 + (4.7 - 6.8) * .27, y, 8.7 + f * .3 + 2.6 * .27), (abs(nn.x), 0, abs(nn.z)))):
                    k.box((0, 0, .16), (.55, .42, .22), k.rng.choice((DARK, PALE, RAW)), .02)
                    parts.screws(k, parts.around(.47, .34, .4), .013, .27)
                    k.mark("rust", (0, -.2), (.6, 1.1), .9, top=True)
            for y in (20.8, 31.4):
                f = (y - 17) / 23
                k.mark_on("scuffs", (6.6 + f * .6, y, 9.2 + f * .3), (abs(nn.x), 0, abs(nn.z)), (1.2, 2.2), 1.0, depth=.6)
            for i in range(7):                                                            # what the feet and the jets threw at the belly
                y = 14.5 + i * 3.6
                f = max(0, (y - 17) / 23)
                k.mark_on("mud", (5.75 + f * .6, y, 3.95), (.75, 0, -.66), (3.4, 1.9), .55 + .4 * (i % 3 == 0), depth=.7)
            k.mark_on("number", (6.05 + .3, 24.2, 9.45), (abs(nn.x), 0, abs(nn.z)), (1.5, 1.5), .75, depth=.6)
    # port side: cargo door with frame, crane beam and steps
    x = 7.22
    with k.at(T(x, 29.6, 5.9)):
        k.box((.05, 0, 0), (.4, 5.7, 3.3), DARK, .06)
        k.ring([(.26, -2.85, -1.65), (.26, 2.85, -1.65), (.26, 2.85, 1.65), (.26, -2.85, 1.65)], .3, .24, RAW, .05)
        for i in range(2):
            y0 = -2.5 + i * 2.52
            for j in range(5):
                k.box((.3, y0 + 1.24, -1.2 + j * .6), (.16, 2.4, .54), H if (i, j) != (1, 3) else P, .06)
            for yy in (y0 + .35, y0 + 2.1):
                k.box((.4, yy, 0), (.09, .12, 2.9), STEEL, .02)
        k.box((.42, .0, 0), (.12, .1, 2.9), DARK, .01)
        for z in (-.5, .5):
            k.cyl((.46, -.3, z), (.46, .3, z), .06, STEEL, 8)
        k.box((.9, 0, 2.02), (1.9, .26, .3), P, .04)
        k.box((1.5, 0, 1.75), (.4, .4, .35), DARK, .05)
        k.cyl((1.5, 0, 1.6), (1.5, 0, 1.0), .025, STEEL, 6, ch=0)
        k.box((1.5, 0, .95), (.14, .1, .22), STEEL, .03)
        for yy in (-3.3, 3.3):
            k.box((.34, yy, 1.4), (.3, .34, .3), DARK, .04)
            with k.at(T(.46, yy, 1.4) @ R(0, 90, 0)):
                parts.headlamp(k, .11)
            k.tube([(.34, yy, 1.25), (.36, yy * 1.01, .6), (.36, yy * .99, -.2), (.2, yy, -.5)], .02, "SS_Rubber", 6)
        side = (1, 0, 0)
        k.mark_on("corners", (.36, 0, 0), side, (5.3, 3.1), .8, depth=.5)
        k.mark_on("text", (.36, 1.25, .35), side, (.95, .95), .95, depth=.5)
        k.mark_on("lift", (.36, -1.3, .45), side, (.8, .8), .9, depth=.5)
        for yy in (-1.7, -.2, 1.5):
            k.mark_on("scuffs", (.36, yy, -1.15), side, (1.7, 1.2), 1.0, depth=.5)
        k.mark_on("scuffs", (.36, 0, .05), side, (1.0, 1.2), 1.0, depth=.5)
        for yy in (-2.2, .5, 2.1):
            k.mark_on("rust", (.36, yy, .75), side, (1.2, 1.7), .9, depth=.5)
        for yy in (-2.15, .37, 2.35):
            k.mark_on("grease", (.40, yy, .5 * (-1 if yy > 0 else 1)), side, (.7, .7), .9, depth=.5)
    # spine on the roof: raised service duct, hatches, boxes, loose cargo under netting straps
    k.armour([(s * x_, y, z) for s in (1, -1) for x_, y, z in ((1.5, 26.4, 11.5), (1.1, 26.7, 12.6), (1.6, 39.8, 11.8), (1.2, 39.8, 13.0))], H, (1.3, 2.6), t=(.05, .1), mats=MIX, detail=.7)
    for y in (28.2, 31.4, 34.6, 37.8):
        k.box((0, y, 12.85 + (y - 28) * .035), (1.7, 1.0, .16), STEEL, .04)
        for q in range(7):
            k.box((-.66 + q * .22, y, 12.95 + (y - 28) * .035), (.06, .8, .12), DARK, .01, rot=(0, 30, 0))
    for s in (1, -1):
        pipes(k, (s * 2.2, 26.5, 11.8), (s * 2.35, 39.6, 12.12), 3, .26, r=(.06, .12))
        for y, a, b, c, m in ((28.0, 1.3, 2.2, 1.0, P), (30.8, 1.2, 1.6, .7, DARK), (34.5, 1.35, 2.6, .85, TEAL if s > 0 else H), (37.6, 1.1, 1.3, 1.1, RAW)):
            zz = 11.55 + (y - 17) * .026
            k.box((s * 3.6, y, zz + c / 2), (a, b, c), m, .06)
            for q in (-.3, .3):
                k.box((s * 3.6, y + q * b, zz + c / 2), (a + .05, .08, c + .05), DARK, .01)
            for q in range(int(b / .3)):
                k.box((s * (3.6 + a / 2), y - b / 2 + .2 + q * .3, zz + c / 2), (.05, .05, c * .8), STEEL, .01)
    return k


def shoulder():
    """Port shoulder: sponson with the front lift engine in it, a gun seat on top (the starboard one is mirrored)."""
    k = Kit("SS_Shoulder")
    k.armour([(5.8, 14.6, 5.0), (5.8, 14.6, 8.4), (8.8, 17.4, 5.6), (8.6, 17.4, 8.0), (10.2, 19.2, 6.9), (10.0, 19.2, 8.1), (10.2, 25.2, 6.9), (10.0, 25.2, 8.1), (6.7, 28.2, 5.0), (6.7, 28.2, 8.5), (8.7, 26.6, 5.6), (8.5, 26.6, 8.1)],
             H, (1.4, 3), t=(.06, .15), mats=MIX, detail=.4, face=lambda n, c: dict(mat=DARK, mats=[(STEEL, .3)]) if n.z < -.6 else None)
    # intake over the lift engine
    k.box((8.6, 22.2, 8.2), (2.6, 4.2, .3), DARK, .06)
    for i in range(12):
        k.box((8.6, 20.4 + i * .33, 8.4), (2.3, .07, .26), STEEL, .01, rot=(28, 0, 0))
    k.ring([(7.2, 24.4, 8.34), (7.2, 20.0, 8.34), (10.0, 20.0, 8.34), (10.0, 24.4, 8.34)][::-1], .22, .24, RAW, .04)
    # lift engine: gimballed bell below
    with k.at(T(8.5, 22.2, 5.9)):
        k.cyl((0, 0, -.1), (0, 0, .7), 1.75, DARK, 28)
        for i in range(12):
            with k.at(R(0, 0, 30 * i)):
                k.box((1.55, 0, -.25), (.16, .22, .9), STEEL, .03)
                k.cyl((1.35, 0, -.9), (1.05, 0, -.1), .06, CU, 6, ch=0)
        bell(k, .62, 1.45, 1.9, down=True)
    k.mark_on("burn", (8.5, 22.2, 5.6), (0, 0, -1), (6.4, 6.4), 1.0, up=(0, 1, 0), depth=1.6)
    for y in (19.6, 22.2, 24.8):                                                          # what the lift jet throws back up the side
        k.mark_on("soot_wide", (10.1, y, 7.0), (1, 0, -.1), (2.6, 2.0), .9, depth=.8)
    for i, y in enumerate((20.6, 22.0, 23.3)):
        k.mark_on("oil_thin", (10.2, y, 7.6), (1, 0, 0), (.9, 1.1), .9, depth=.6)
    for y in (18.4, 26.0):
        k.box((9.3, y, 7.0), (.9, .5, .5), RAW, .05)
    for z in (6.1, 6.5):
        k.tube([(9.7, 18.6, z + .5), (10.35, 19.4, z + .75), (10.4, 24.8, z + .75), (9.7, 26, z + .4)], .07, k.rng.choice((CU, STEEL)), 7)
    k.box((10.2, 22.2, 7.5), (.12, 1.8, .7), PALE, .02)
    return k


def bell(k, r0, r1, L, down=False, seg=36, ribs=True):
    """Rocket bell along -z (down) or +z: cooling tubes, bands, soot, dark throat. Opening at the far end."""
    m = T() if not down else R(180, 0, 0)
    prof, mats = [], []
    n = 9
    for i in range(n + 1):
        t = i / n
        prof.append((r0 + (r1 - r0) * (1 - (1 - t) ** 1.9), L * t))
        mats.append(SC)
    with k.at(m):
        k.lathe(prof, SC, seg, None, .45, False)
        k.lathe([(r1, L), (r1 * 1.045, L - .06), (r1 * 1.045, L + .05), (r1 * .965, L + .05)], STEEL, seg, None, .4, False)
        k.lathe([(r * .965, z) for r, z in prof[::-1]], SC, seg, None, .62, False)
        q = seg // 2
        for i in range(q):
            a = math.tau * (i + .5) / q
            k.tube([((r * .955) * math.cos(a), (r * .955) * math.sin(a), z) for r, z in prof], .02 + r1 * .010, k.rng.choice((SC, STEEL, CU)), 4)
        k.cyl((0, 0, .0), (0, 0, .06), r0 * .97, RAW, seg)
        for i in range(9):
            a = math.tau * i / 9
            k.cyl((r0 * .62 * math.cos(a), r0 * .62 * math.sin(a), .05), (r0 * .62 * math.cos(a), r0 * .62 * math.sin(a), .16), r0 * .13, CU, 10)
        for t in (.22, .48, .74):
            rr = r0 + (r1 - r0) * (1 - (1 - t) ** 1.9)
            k.lathe([(rr, L * t - .07), (rr + .07, L * t - .05), (rr + .07, L * t + .05), (rr, L * t + .07)], RAW, seg, None, .45, False)
        if ribs:
            q = seg // 2
            for i in range(q):
                a = math.tau * i / q
                pts = [((r + .03) * math.cos(a), (r + .03) * math.sin(a), z) for r, z in prof]
                k.tube(pts, .035 + r1 * .008, k.rng.choice((SC, SC, STEEL, CU)), 5)


def drive():
    """The Threshold drive: three hoops wound with voidstone round a narrow waist of the hull, with coils and feed lines between them."""
    k = Kit("SS_Drive")
    loft(k, sec(39.8, *D0), sec(50.2, *D0), DARK, (1.3, 2.6), mats=[(STEEL, .3), (CU, .06)], detail=.8)
    for i in range(4):                                                                    # each side of the waist full of machinery
        pass
    for s in (1, -1):
        with k.at(S(s, 1, 1)):
            for y0, y1 in ((40.2, 41.2), (43.0, 44.0), (45.8, 46.8), (48.6, 49.8)):
                k.works([(6.24, y0, 5.2), (6.24, y1, 5.2), (6.24, y1, 8.7), (6.24, y0, 8.7)], .6, 1.0, (DARK, STEEL, CU), .12)
            for z, r, m in ((5.6, .13, CU), (6.05, .09, STEEL), (8.2, .13, CU), (7.8, .08, DARK)):
                k.cyl((6.75, 39.9, z), (6.75, 50.1, z), r, m, 10, ch=0)
    O = grow(D0, 1.05, .95)
    for i, y in enumerate((42.1, 44.9, 47.7)):
        ho = [(x, z) for x, _, z in sec(0, *O)]
        n = len(ho)
        c = (0, sum(z for _, z in ho) / n)
        for j in range(n):
            a, b = Vector((ho[j][0], 0, ho[j][1])), Vector((ho[(j + 1) % n][0], 0, ho[(j + 1) % n][1]))
            d = (b - a).normalized()
            L = (b - a).length
            out = Vector((-d.z, 0, d.x))
            if out.dot((a + b) / 2 - Vector((c[0], 0, c[1]))) < 0:
                out = -out
            o = Vector((0, y, 0))
            # clamps at the corners, voidstone blocks between them, a glowing seam under steel straps
            m = max(1, round(L / 1.45))
            for q in range(m):
                p0, p1 = a + d * (.42 + (L - .84) * q / m + .05), a + d * (.42 + (L - .84) * (q + 1) / m - .05)
                k.bar(o + p0 + out * .1, o + p1 + out * .1, 1.15, .95, VOID, .12, out)
                e = (p0 + p1) / 2
                k.bar(o + e - d * .09 + out * .12, o + e + d * .09 + out * .12, 1.3, 1.04, STEEL, .03, out)
            for yy in (-.62, .62):
                k.bar(o + a + d * .4 + out * .02 + Vector((0, yy, 0)), o + b - d * .4 + out * .02 + Vector((0, yy, 0)), .04, .07, "IS_Void", 0, out)
                k.bar(o + a + d * .3 + out * .34 + Vector((0, yy, 0)), o + b - d * .3 + out * .34 + Vector((0, yy, 0)), .12, .12, CU, .02, out)
                k.bar(o + a + d * .3 - out * .28 + Vector((0, yy, 0)), o + b - d * .3 - out * .28 + Vector((0, yy, 0)), .1, .1, CU, .02, out)
            v = (a - Vector((c[0], 0, c[1]))).normalized()                               # corner clamp
            k.bar(o + a - v * .75, o + a + v * .75, 1.5, 1.05, RAW if (i + j) % 3 else P, .12, (0, 1, 0))
            for yy in (-.45, .45):
                for q in (-.3, .3):
                    with k.at(basis(o + a + v * .75 + Vector((q, yy, 0)), v)):
                        k.bolt(.07)
            for yy in (-1, 1):                                                            # struts to the hull
                if (j + i) % 2:
                    k.cyl(o + a - v * .5 + Vector((0, yy * .6, 0)), o + a - v * 1.0 + Vector((0, yy * 1.3, 0)), .1, STEEL, 8)
    return k


def tail():
    """Behind the drive: reactor housing with radiators on top, hold's end with the frame of the ramp."""
    k = Kit("SS_Tail")
    loft(k, sec(50, *T0), sec(57, *mid(T0, T1, .45)), H, mats=AFT, detail=.45)
    a, b = mid(T0, T1, .45), T1
    # the last bay is a frame round the opening: sides, roof, floor
    for s in (1, -1):
        with k.at(S(s, 1, 1)):
            k.armour([(3.35, y, z) for y in (57, 64) for z in (3.4, 8.2)] + [(x, 57, z) for x, z in a] + [(x, 64, z) for x, z in b], H, (1.5, 3), t=(.05, .14), mats=AFT, detail=.4, skip=lambda n, c: n.x < -.9 or n.y < -.9)
            k.works([(3.3, 57.5, 3.6), (3.3, 63.6, 3.6), (3.3, 63.6, 8.0), (3.3, 57.5, 8.0)][::-1], .28, .8, (DARK, STEEL, H), .10)
            k.box((3.32, 64.05, 5.7), (.55, .4, 5.1), RAW, .06)
            k.cyl((3.75, 64.2, 4.2), (3.75, 64.2, 7.4), .1, STEEL, 10)
            k.box((3.4, 64.3, 7.9), (.45, .3, .45), DARK, .04)
            with k.at(T(3.4, 64.42, 7.9) @ R(-90, 0, 0)):
                parts.headlamp(k, .15)
    k.armour([(s * x, y, z) for s in (1, -1) for x, y, z in ((3.6, 57, 8.1), (4.4, 57, 11), (3.6, 64, 8.1), (3.5, 64, 10.4), (5, 57, 9), (4.6, 64, 8.9))], H, (1.5, 3), t=(.05, .13), mats=AFT, skip=lambda n, c: n.y < -.9)
    k.plates([(3.35, 64, 3.42), (3.35, 57, 3.42), (-3.35, 57, 3.42), (-3.35, 64, 3.42)][::-1], DECK, (1.5, 3), t=(.03, .06), detail=0)
    k.add([(-3.4, 57.2, 3.4), (3.4, 57.2, 3.4), (3.4, 57.2, 8.1), (-3.4, 57.2, 8.1)], [(0, 1, 2, 3)], DARK, .3)
    k.works([(3.3, 57.3, 3.5), (-3.3, 57.3, 3.5), (-3.3, 57.3, 8.0), (3.3, 57.3, 8.0)], .35, .7, (DARK, STEEL, H), .25)
    for y in (58.6, 60.6, 62.6):
        k.box((0, y, 8.02), (6.4, .3, .3), STEEL, .04)
        for x in (-1.8, 1.8):
            with k.at(T(x, y + .5, 8.05) @ R(180, 0, 0)):
                parts.tube_lamp(k, 1.2, .9, True)
    for x, y, a_, b_, c_, m in ((-2.2, 59, 1.4, 1.4, 1.3, P), (-2.3, 60.7, 1.2, 1.2, 1.0, H), (2.3, 59.2, 1.3, 1.8, 1.6, TEAL)):                # cargo in the hold
        k.box((x, y, 3.5 + c_ / 2), (a_, b_, c_), m, .06)
        for q in (-.4, .4):
            k.box((x + q * a_, y, 3.5 + c_ / 2), (.08, b_ + .06, c_ + .05), DARK, .01)
    # reactor radiators: two banks of fins, dark, standing up from the roof
    for s in (1, -1):
        for i in range(9):
            y = 51.2 + i * .62
            with k.at(T(s * 2.5, y, 11.5 - (y - 50) * .06) @ R(0, s * 24, 0)):
                k.box((0, 0, .75), (2.5, .09, 1.7), SC, .02)
                k.box((0, 0, 1.62), (2.56, .16, .12), CU, .02)
                for q in (-.8, 0, .8):
                    k.box((q, 0, .72), (.1, .15, 1.6), STEEL, .01)
        k.bar((s * 1.35, 50.8, 11.8), (s * 1.35, 56.6, 11.45), .3, .5, RAW, .05)
        k.bar((s * 3.75, 50.8, 11.55), (s * 3.75, 56.6, 11.2), .3, .4, RAW, .05)
        # fins: heavy, canted, with aerials
        with k.at(S(s, 1, 1)):
            k.armour([(3.7, 56.4, 10.2), (3.7, 64.2, 9.6), (4.3, 56.4, 10.0), (4.3, 64.2, 9.4), (5.6, 61.4, 15.6), (5.6, 65.8, 15.4), (5.85, 61.4, 15.5), (5.85, 65.8, 15.3)], H, (1.4, 3), t=(.05, .10), mats=AFT, detail=.3)
            k.bar((3.95, 56.2, 10.1), (5.72, 61.2, 15.6), .42, .34, STEEL, .06)
            k.box((5.75, 63.7, 15.65), (.3, 4.2, .3), RAW, .05)
            k.tube([(5.75, 65.4, 15.7), (5.8, 65.9, 16.6), (5.85, 66.3, 17.3)][:2], .025, STEEL, 5)
            k.cyl((5.75, 61.8, 15.75), (5.75, 61.8, 15.98), .1, "IS_Red", 10, tone=.7)
            patch(k, (4.98, 61.6, 12.7), (1, 0, -.29), 1.5, 1.2, PALE)
    for s in (1, -1):
        with k.at(S(s, 1, 1)):
            for y, w in ((52.0, 1.5), (54.8, 1.2), (59.0, 1.6), (62.2, 1.3)):
                k.mark_on(k.rng.choice(("rust", "water", "oil_thin")), (5.6, y, 7.6), (1, 0, .1), (w, 2.2), .9, depth=1.2)
            k.mark_on("soot_wide", (5.0, 62.6, 7.4), (1, .15, 0), (3.0, 2.6), 1.0, up=(0, -1, 0), depth=1.4)      # the main engine's heat
            k.mark_on("scuffs", (3.35, 63.9, 5.0), (-.2, 1, 0), (.9, 1.6), 1.0)
            k.mark_on("mud", (3.35, 64.1, 3.9), (0, 1, 0), (1.4, 1.2), 1.0)
            k.mark_on("text", (4.35, 63.9, 6.9), (0, 1, 0), (.7, .7), .9, depth=.6)
        k.mark_on("soot", (s * 1.3, 63.9, 8.55), (0, 1, 0), (2.2, 1.5), 1.0, up=(0, 0, -1), depth=.8)
    for x in (-1.3, 1.3):                                                                 # two small engines over the ramp
        with k.at(T(x, 63.9, 9.5) @ R(-90, 0, 0)):
            k.cyl((0, 0, -.1), (0, 0, .25), .95, STEEL, 24)
            bell(k, .45, .86, 1.5, seg=28)
    return k


def ramp():
    """The rear ramp let down to the ground, with its rams."""
    k = Kit("SS_Ramp")
    a, b = Vector((0, 64.1, 3.45)), Vector((0, 71.4, .1))
    d = (b - a).normalized()
    up = Vector((0, -d.z, d.y))
    with k.at(basis(a, up, (0, -1, 0))):                                                  # x across, y back up the ramp, z out of it
        L = (b - a).length
        for s in (-1, 1):
            k.box((s * 2.95, -L / 2, -.18), (.35, L, .42), RAW, .05)
            k.box((s * 1.0, -L / 2, -.3), (.2, L, .3), DARK, .04)
        k.box((0, -L / 2, -.17), (5.7, L - .1, .1), DARK, .02)
        k.plates([(-2.75, -L, -.1), (2.75, -L, -.1), (2.75, 0, -.1), (-2.75, 0, -.1)], DECK, (1.4, 2.4), t=(.05, .07), detail=0)
        for i in range(17):
            k.box((0, -.4 - i * .47, .0), (5.2, .07, .06), STEEL, .015)
        k.box((0, -L - .1, -.16), (5.9, .5, .16), STEEL, .04, rot=(-10, 0, 0))
        for i, (x, y) in enumerate(((-1.5, -6.7), (.3, -6.5), (1.8, -6.8), (-.7, -4.8), (1.1, -4.2))):      # dirt carried up by feet and wheels
            k.mark("mud", (x, y), (2.4, 2.4), 1.0 if i < 3 else .55, depth=.2)
        for x, y in ((-.9, -1.2), (.8, -2.6), (-.4, -3.8), (.9, -5.6)):
            k.mark("scuffs", (x, y), (2.2, 2.0), 1.0, depth=.2)
        k.mark("oil", (1.6, -1.6), (1.1, 1.6), .8, depth=.2)
    for s in (-1, 1):
        k.cyl((s * 3.15, 64.2, 6.4), (s * 3.05, 66.8, 3.6), .13, DARK, 12)
        k.cyl((s * 3.05, 66.8, 3.6), (s * 3.0, 68.2, 1.95), .075, STEEL, 12)
    return k


def nacelle():
    """Port main engine: armoured sleeve with the machinery showing in the middle, big bell, lift nozzle under it."""
    k = Kit("SS_Engine")
    X, Z, r = 10.55, 7.7, 3.0
    deca = lambda y, q, sx=1.0: [(X + q * sx * math.cos(math.tau * (i + .5) / 10), y, Z + q * math.sin(math.tau * (i + .5) / 10)) for i in range(10)]   # noqa: E731
    # intake: ring, cone, vanes
    with k.at(T(X, 42.4, Z) @ R(90, 0, 0)):
        k.lathe([(1.9, -.4), (2.45, .1), (2.6, .55), (2.45, .75), (2.2, .55), (2.05, -.6)], STEEL, 40, None, .5, False)
        k.lathe([(2.05, -.6), (.01, -.7)], DARK, 40, None, .2, False)
        k.lathe([(.85, -.6), (.8, -.1), (.55, .5), (.25, .95), (.01, 1.1)], RAW, 28, None, .4, False)
        for i in range(18):
            with k.at(R(0, 0, 20 * i)):
                k.box((1.45, 0, -.25), (1.25, .07, .5), DARK, .01, rot=(30, 0, 0))
    k.armour(deca(43, 2.75) + deca(47.5, r + .15), H, (1.3, 2.7), t=(.06, .15), mats=MIX, detail=.35, skip=lambda n, c: abs(n.y) > .9)
    # bare machinery band
    k.cyl((X, 47.3, Z), (X, 56.2, Z), 2.25, DARK, 28)
    for i in range(14):
        a = math.tau * i / 14
        c, s = math.cos(a), math.sin(a)
        q = k.rng.uniform(2.35, 2.75)
        k.cyl((X + c * q, 47.6, Z + s * q), (X + c * q, 55.9, Z + s * q), k.rng.uniform(.09, .2), k.rng.choice((STEEL, CU, CU, DARK)), 10, ch=0)
        for _ in range(3):
            y = k.rng.uniform(48.2, 55.2)
            with k.at(T(X, y, Z) @ R(0, -math.degrees(a + .22), 0)):
                k.box((2.5, 0, 0), (.55, k.rng.uniform(.6, 1.6), .7), k.rng.choice((DARK, STEEL, H, RAW)), .05)
    for y in (49.0, 51.6, 54.2):
        with k.at(T(X, y, Z) @ R(-90, 0, 0)):
            k.lathe([(2.6, -.16), (2.98, -.12), (2.98, .12), (2.6, .16)], RAW, 40, None, .45, False)
        for i in range(20):
            a = math.tau * i / 20
            with k.at(basis((X + 2.98 * math.cos(a), y, Z + 2.98 * math.sin(a)), (math.cos(a), 0, math.sin(a)))):
                k.bolt(.05)
    # cowl doors over the band: closed on the outside and top, one standing open
    D = deca(0, r + .12)
    for i in (0, 1, 2, 8, 9):
        a, b = D[i], D[(i + 1) % 10]
        for y0, y1 in ((47.6, 51.5), (51.7, 55.8)):
            if (i, y0) in ((1, 51.7), (8, 47.6)):
                continue
            P_ = [Vector((b[0], y0, b[2])), Vector((b[0], y1, b[2])), Vector((a[0], y1, a[2])), Vector((a[0], y0, a[2]))]
            if islib.newell(P_).dot(Vector((a[0] + b[0] - 2 * X, 0, a[2] + b[2] - 2 * Z))) < 0:
                P_ = P_[::-1]
            k.plates(P_, k.rng.choice((H, H, P, RAW)), (1.4, 3), t=(.06, .12), mats=[(RAW, .12), (SC, .1)], detail=.5)
    k.armour(deca(56.0, r + .15) + deca(60.2, 2.75), H, (1.3, 2.6), t=(.06, .15), mats=AFT, detail=.3, skip=lambda n, c: abs(n.y) > .9)
    k.armour(deca(60.1, 2.62) + deca(62.0, 2.3), SC, (1.0, 1.9), t=(.05, .1), mats=[(STEEL, .2), (RAW, .1)], detail=.15, skip=lambda n, c: n.y < -.9)
    with k.at(T(X, 62.0, Z) @ R(-90, 0, 0)):
        k.cyl((0, 0, -.1), (0, 0, .5), 1.75, STEEL, 32)
        for i in range(10):                                                               # gimbal rams
            a = math.tau * i / 10
            k.cyl((2.1 * math.cos(a), 2.1 * math.sin(a), -.1), (1.72 * math.cos(a + .2), 1.72 * math.sin(a + .2), 2.0), .085, STEEL, 8)
            k.cyl((2.1 * math.cos(a), 2.1 * math.sin(a), -.1), (1.9 * math.cos(a + .1), 1.9 * math.sin(a + .1), 1.0), .14, DARK, 8)
        with k.at(T(0, 0, .4)):
            bell(k, 1.05, 2.55, 5.3, seg=48)
    for i in range(10):                                                                   # soot creeps forward from the bell, oil runs out of the machinery
        a = math.tau * i / 10
        n_ = (math.cos(a), .08, math.sin(a))
        k.mark_on(("soot", "soot_wide", "soot_thin")[i % 3], (X + 2.75 * n_[0], 60.2, Z + 2.75 * n_[2]), n_, (2.0, 4.2), .95, up=(0, -1, 0), depth=.8)
        if n_[2] < .3 and abs(n_[0]) > .5:
            for y in (48.6, 52.6, 57.2):
                k.mark_on("oil" if i % 2 else "oil_thin", (X + 3.0 * n_[0], y, Z + 3.0 * n_[2]), n_, (1.4, 1.9), .95, depth=.6)
    k.mark_on("text", (X + 3.05, 44.9, Z + .1), (1, 0, 0), (.9, .9), .9, depth=.6)
    # lift nozzles under the sleeve
    for y in (45.4, 58.0):
        with k.at(T(X, y, Z - 2.75)):
            k.cyl((0, 0, -.1), (0, 0, .5), 1.25, DARK, 24)
            for i in range(8):
                with k.at(R(0, 0, 45 * i)):
                    k.box((1.12, 0, -.1), (.16, .2, .5), STEEL, .03)
            bell(k, .5, 1.05, 1.25, down=True, seg=28)
        k.mark_on("burn", (X, y, Z - 2.9), (0, 0, -1), (4.6, 4.6), 1.0, up=(0, 1, 0), depth=1.0)
        for s in (-1, 1):
            k.mark_on("soot_wide", (X + s * 2.55, y, Z - 1.7), (s, 0, -.75), (3.4, 2.0), .9, depth=.7)
    # pylons to the hull
    for y0, y1 in ((50.4, 54.6), (56.6, 60.4)):
        k.armour([(5.0, y, z) for y in (y0 - .5, y1 + .5) for z in (6.1, 9.4)] + [(8.3, y, z) for y in (y0, y1) for z in (6.7, 8.8)], H, (1.2, 2.4), t=(.05, .12), mats=AFT, detail=.4)
        pipes(k, (5.6, y0 + 1.2, 9.55), (8.6, y0 + 1.2, 9.0), 3, .3, r=(.08, .13))
    # box on top for the close defence gun, lamp on the outside
    k.armour([(X + a, y, z) for a, z in ((-1.3, 10.3), (1.3, 10.3), (-1.0, 11.0), (1.0, 11.0)) for y in (43.8, 47.0)], RAW, (1, 2), t=(.04, .08))
    k.cyl((X + 3.2, 45.2, Z), (X + 3.45, 45.2, Z), .16, "IS_Red", 12, tone=.8)
    return k


def mast():
    """An aerial mast on the bridge's roof: footplate, braced pole with a step bolt every hand's breadth, search dish, whips. 4 m."""
    k = Kit("SS_Mast")
    k.fine = 1.6
    k.box((0, 0, .03), (.62, .62, .06), RAW, .012)
    for x in (-.24, .24):
        for y in (-.24, .24):
            k.cyl((x, y, .06), (x, y, .10), .032, STEEL, 6, ch=.005)
            k.bar((x, y, .06), (x * .18, y * .18, .92), .045, .045, STEEL, .008)          # braces
    k.cyl((0, 0, .06), (0, 0, 1.9), .075, STEEL, 14, ch=.006)
    k.cyl((0, 0, 1.9), (0, 0, 3.0), .048, RAW, 12, ch=.005)
    for z, r in ((.95, .115), (1.88, .10), (2.45, .075)):                                 # clamped joints
        k.cyl((0, 0, z - .05), (0, 0, z + .05), r, DARK, 14, ch=.008)
        for i in range(4):
            a = math.tau * i / 4 + .4
            k.cyl((r * math.cos(a), r * math.sin(a), z), ((r + .025) * math.cos(a), (r + .025) * math.sin(a), z), .014, STEEL, 6, ch=.002)
    for i in range(5):
        s = 1 if i % 2 else -1
        k.cyl((s * .07, 0, 1.08 + i * .16), (s * .20, 0, 1.08 + i * .16), .011, STEEL, 6, ch=.002)
    with k.at(T(0, -.16, 2.05) @ R(72, 0, 14)):                                            # the dish: ribbed bowl, feed horn on three struts
        k.lathe([(.02, .02), (.16, .035), (.30, .085), (.40, .155), (.41, .165), (.395, .17), (.29, .105), (.15, .055), (.001, .045)], PALE, 28, None, .55, False)
        k.lathe([(.395, .150), (.425, .155), (.425, .175), (.395, .178)], STEEL, 28, None, .5, False)
        for i in range(8):
            a = math.tau * i / 8
            k.bar((.05 * math.cos(a), .05 * math.sin(a), -.005), (.38 * math.cos(a), .38 * math.sin(a), .125), .014, .03, RAW, .003)
        for i in range(3):
            a = math.tau * i / 3 + .3
            k.cyl((.36 * math.cos(a), .36 * math.sin(a), .15), (.02 * math.cos(a), .02 * math.sin(a), .42), .008, STEEL, 6, ch=0)
        k.cyl((0, 0, .36), (0, 0, .46), .035, DARK, 12, ch=.005)
        k.box((0, 0, -.06), (.16, .20, .14), DARK, .02)
    k.box((0, .12, 1.35), (.22, .14, .34), H, .02)                                       # amplifier box with its cooling ribs
    for i in range(6):
        k.box((0, .195, 1.23 + i * .045), (.18, .02, .014), DARK, .002)
    k.bar((-.55, 0, 2.62), (.55, 0, 2.62), .035, .05, RAW, .006)                         # cross arm with three whips and two blades
    for x, h in ((-.52, 1.25), (.0, 1.35), (.52, .95)):
        z = 2.64 if x else 3.0
        k.cyl((x, 0, z), (x, 0, z + .16), .022, DARK, 10, ch=.003)
        k.tube([(x, 0, z + .15), (x, .02, z + .15 + h * .5), (x, .09, z + .15 + h)], [.010, .008, .005], STEEL, 6)
    for x in (-.28, .28):
        k.solid([(x + a, b, z) for a in (-.010, .010) for b, z in ((-.07, 2.65), (.07, 2.65), (.03, 2.90), (-.03, 2.90))], PALE, .003)
    for a, b in (((.09, .05, .12), (.10, .16, 1.2)), ((-.06, .08, .12), (-.05, .15, 1.2))):     # its cables
        k.tube([a, ((a[0] + b[0]) / 2 + .03, .14, .65), b], .014, "SS_Rubber", 7)
    k.tube([(.05, .10, 1.52), (.07, .06, 1.9), (.05, -.05, 2.1)], .010, "SS_Rubber", 6)
    return k


def torn():
    """What is left where something was shot off, 2 m across, looking along +z: plate edges bent open, ribs snapped, pipes and cables hanging."""
    k = Kit("SS_Torn")
    k.fine = 1.3
    g = k.rng
    k.lathe([(1.06, 0), (1.0, .015), (.86, -.16), (.001, -.20)][::-1], DARK, 40, None, .3, False)      # the dark inside
    for i in range(7):                                                                   # decking and stringers broken through
        t = g.uniform(0, 180)
        with k.at(T(g.uniform(-.4, .4), g.uniform(-.4, .4), -.12 + i * .012) @ R(g.uniform(-9, 9), g.uniform(-9, 9), t)):
            k.box((0, 0, 0), (g.uniform(.5, .95), g.uniform(.07, .24), .03), (STEEL, RAW, DARK)[i % 3], .006)
    # the plates round it, bent open and torn into tongues, each with its own ragged end
    cuts, t = [], g.uniform(0, .4)
    while t < math.tau - .25:
        cuts.append(t)
        t += g.uniform(.42, 1.05)
    cuts.append(cuts[0] + math.tau)
    for i, (a0, a1) in enumerate(zip(cuts, cuts[1:])):
        long_, curl, lean, twist, n = g.uniform(.22, .62), g.uniform(20, 120), g.uniform(5, 45), g.uniform(-.25, .25), max(4, round((a1 - a0) / .09))
        ragged = [g.uniform(.72, 1.0) if 0 < j < n else g.uniform(.45, .8) for j in range(n + 1)]
        G = []
        for j in range(n + 1):
            a, row, r_, z = a0 + (a1 - a0) * j / n, [], 1.04, .0
            across = 1 - .35 * (2 * j / n - 1) ** 2                                        # a tongue bends most along its middle
            for q in range(7):
                row.append(Vector((r_ * math.cos(a + twist * q / 6 * z), r_ * .95 * math.sin(a + twist * q / 6 * z), z)))
                bend = math.radians((lean + curl * q / 5) * across)
                step = long_ * ragged[j] / 6
                r_, z = r_ - step * math.cos(bend), z + step * math.sin(bend)
            G.append(row)
        m, w = (H, RAW, P, H, SC)[i % 5], .5 + g.uniform(-.08, .08)
        for face, off in ((m, .007), (DARK, -.007)):                                     # painted outside, scorched inside
            V = [p + Vector((p.x, p.y, 0)).normalized() * off + Vector((0, 0, off)) for row in G for p in row]
            F = [(j * 7 + q, j * 7 + q + 1, (j + 1) * 7 + q + 1, (j + 1) * 7 + q) for j in range(n) for q in range(6)]
            uv = [[(i * .37 + q_ * long_ / 6 / 2.2, j_ * (a1 - a0) / n / 2.2) for j_, q_ in ((j, q), (j, q + 1), (j + 1, q + 1), (j + 1, q))] for j in range(n) for q in range(6)]
            k.add(V, F if off < 0 else [f[::-1] for f in F], face, w, smooth=True, uvs=uv if off < 0 else [u[::-1] for u in uv])
        for j in range(n):                                                                # the torn edge: bright metal
            p, q = G[j][6], G[j + 1][6]
            o = Vector((0, 0, .012))
            k.add([p - o, q - o, q + o, p + o], [(0, 1, 2, 3), (3, 2, 1, 0)], STEEL, .8)
        for j in range(1, n, 2):                                                          # rivets still in it
            p = G[j][1]
            k.cyl(p + Vector((0, 0, .012)), p + Vector((0, 0, .028)), .016, STEEL, 7, ch=.003)
    for x, y, h, t in ((-.45, -.25, .55, 9), (.12, .35, .42, -14), (.48, -.12, .60, 6), (-.10, -.45, .30, 20)):        # snapped ribs
        with k.at(T(x, y, -.12) @ R(t, t * .6, t * 3)):
            for q in (-.05, .05):
                k.box((0, q, h / 2), (.14, .018, h), STEEL, .004)
            k.box((0, 0, h * .45), (.02, .09, h * .9), STEEL, .003)
            k.solid([(-.07, -.05, h), (.07, -.05, h), (.07, .05, h), (-.07, .05, h), (.05, .03, h + .13), (-.02, -.03, h + .08)], RAW, .004)
    for x, y, r, h in ((-.62, .28, .075, .34), (.36, .40, .055, .28), (.62, .22, .06, .40), (-.25, .10, .09, .22)):      # pipes, broken open
        k.lathe([(r, 0), (r, h - .03), (r * 1.18, h), (r * 1.02, h + .012), (r * .8, h - .02), (r * .8, .05), (.001, .05)], CU if r < .07 else STEEL, 16, T(x, y, -.1) @ R(g.uniform(-14, 14), g.uniform(-14, 14), 0), None, False)
    for i in range(11):                                                                  # cables, bare copper at the ends
        a, r = g.uniform(0, math.tau), g.uniform(.15, .65)
        o = Vector((r * math.cos(a), r * math.sin(a), -.08))
        d = Vector((g.uniform(-.35, .35), g.uniform(-.35, .35), g.uniform(.25, .55)))
        e = o + d + Vector((0, -.18, -.12))
        k.tube([o, o + d * .6 + Vector((0, .03, .08)), o + d, e], g.uniform(.011, .022), ("SS_Rubber", DARK)[i % 2], 7)
        k.tube([e, e + Vector((.01, -.05, -.03))], .007, CU, 5)
    k.mark("soot", (0, 0), (2.6, 2.4), 1.0, depth=.9)
    k.mark("burn", (.1, .1), (1.9, 1.8), 1.0, depth=.9)
    return k


def leg(name="SS_Leg", h=3.0):
    """Landing leg; origin at the hull, foot on the ground h below it, knee outwards (+x)."""
    k = Kit(name)
    k.box((0, 0, .1), (1.5, 2.5, .7), DARK, .08)
    for s in (-1, 1):
        k.box((0, s * .95, -.45), (1.1, .28, 1.0), RAW, .06)
    k.cyl((0, -1.25, -.55), (0, 1.25, -.55), .24, STEEL, 16)
    foot = Vector((.55, 0, -h + .42))
    top = Vector((0, 0, -.55))
    m = top.lerp(foot, .56)
    k.cyl(top, m, .36, H, 20, ch=.05)
    k.cyl(m + (top - m) * .1, m, .43, RAW, 20, ch=.04)
    k.cyl(m, foot, .235, STEEL, 20, ch=.02)
    for s in (-1, 1):                                                                     # drag struts and hoses
        k.cyl((-.35, s * 1.0, -.35), m + Vector((.05, s * .3, -.05)), .11, DARK, 10)
        k.tube([(-.3, s * .3, -.4), (.55, s * .52, -h * .4), (.62, s * .35, -h * .62), foot + Vector((0, s * .25, .1))], .045, DARK, 6)
    k.bar(m + Vector((.5, 0, .1)), foot + Vector((.72, 0, .0)), .16, .1, STEEL, .02, (0, 1, 0))
    k.bar(m + Vector((.5, 0, .1)), m, .16, .1, STEEL, .02, (0, 1, 0))
    with k.at(T(foot.x, 0, -h)):
        k.cyl((0, -.5, .5), (0, .5, .5), .2, STEEL, 14)
        k.prism([(-.95, -1.0), (-.6, -1.4), (.6, -1.4), (.95, -1.0), (.95, 1.0), (.6, 1.4), (-.6, 1.4), (-.95, 1.0)], .0, .2, STEEL, .05)
        k.prism([(-.7, -1.0), (.7, -1.0), (.7, 1.0), (-.7, 1.0)], .18, .36, P, .05, top=[(-.45, -.7), (.45, -.7), (.45, .7), (-.45, .7)])
        for i in range(7):
            k.box((0, -1.05 + i * .35, .03), (1.75, .1, .1), DARK, .02)
        for x in (-.75, .75):
            for y in (-.9, 0, .9):
                with k.at(T(x, y, .2)):
                    k.bolt(.06)
        for s in (-1, 1):
            k.mark_on("mud", (s * .95, 0, .2), (s, 0, .4), (2.6, .55), 1.0)
            k.mark_on("mud", (0, s * 1.35, .2), (0, s, .4), (1.8, .5), 1.0)
        k.mark_on("mud", (0, 0, .3), (0, 0, 1), (2.0, 2.8), .8, up=(0, 1, 0))
    for s in (-1, 1):
        k.mark_on("grease", (0, s * 1.1, -.55), (0, s, 0), (1.0, 1.0), 1.0, depth=.4)
        k.mark_on("oil", m + Vector((s * .25, 0, -.35)), (s, 0, .2), (.5, 1.2), 1.0, depth=.4)
        k.mark_on("oil_thin", m + Vector((0, s * .3, .2)), (0, s, .1), (.6, 1.3), .9, depth=.4)
    k.plate([(.52, -.17, -.9), (.52, .17, -.9), (.42, .17, -.55), (.42, -.17, -.55)], .012, PALE, .003)
    return k


# ---------------------------------------------------------------- guns: rough, open mountings (parts as in tools/imperial/guns.py)
def gun_heavy(name="SS_GunHeavy"):
    """Twin 150 mm on the roof: a turret put together from tank plate. Body 4 x 4.6 x 2 m, barrels 6.6 m."""
    b, y, p = Kit(name), Kit(name + "_Yaw"), Kit(name + "_Pitch")
    flatring(b, 2.2, .6, seg=28)
    W = [(-1.5, -2.0, 0), (1.5, -2.0, 0), (2.1, -.6, 0), (2.1, 1.9, 0), (1.6, 2.5, 0), (-1.6, 2.5, 0), (-2.1, 1.9, 0), (-2.1, -.6, 0),
         (-1.2, -1.5, 1.7), (1.2, -1.5, 1.7), (1.6, -.4, 1.85), (1.6, 1.7, 1.85), (1.2, 2.1, 1.75), (-1.2, 2.1, 1.75), (-1.6, 1.7, 1.85), (-1.6, -.4, 1.85)]
    with y.at(T(0, 0, .55)):
        y.armour(W, H, (1.1, 2.4), t=(.05, .12), ch=.025, mats=MIX, detail=.4)
        y.box((0, -1.85, .95), (2.5, .8, .95), DARK, .08)
        for s in (-1, 1):                                                                 # spaced add-on plates, stowage basket
            y.box((s * 2.3, .3, .85), (.09, 1.9, 1.0), RAW if s > 0 else P, .02, rot=(0, -s * 13, 0))
            for q in (-.4, .9):
                y.cyl((s * 1.9, q, .85), (s * 2.35, q, .85), .05, STEEL, 8)
        y.rail([(-1.3, 2.55, .5), (1.3, 2.55, .5)], .7, .5, STEEL)
        y.box((0, 2.75, .75), (2.2, .5, .5), DARK, .05)
        y.cyl((.75, .7, 1.8), (.75, .7, 2.1), .48, RAW, 18)
        y.box((.75, .7, 2.15), (.6, .75, .09), H, .03)
        y.box((-.85, -.4, 2.0), (.6, .75, .5), DARK, .05)
        y.box((-.85, -.8, 2.05), (.4, .05, .26), "IS_Glass", 0)
        for s in (-1, 1):
            for i in range(3):
                y.cyl((s * 1.75, -1.2 + i * .3, 1.0 + i * .02), (s * 2.05, -1.55 + i * .3, 1.25), .075, DARK, 8)
    out = {"": (b, (0, 0, 0), None), "Yaw": (y, (0, 0, 0), ""), "Pitch": (p, (0, -1.4, 1.5), "Yaw")}
    p.cyl((-1.15, 0, 0), (1.15, 0, 0), .5, STEEL, 18, ch=.05)
    for i, x in enumerate((-.62, .62)):
        p.box((x, -.55, 0), (.72, .7, .8), RAW, .08)
        g = Kit(name + f"_Barrel{i + 1}")
        with g.at(T(x, -.6, 0)):
            barrel(g, 6.4, .2, .40, seg=16, gold=False)
        out[f"Barrel{i + 1}"] = (g, (0, 0, 0), "Pitch")
    return out


def gun_auto(name="SS_GunAuto"):
    """Twin autocannon on an open mount with a shield and drums: chin, shoulders. Barrels 2.6 m."""
    b, y, p = Kit(name), Kit(name + "_Yaw"), Kit(name + "_Pitch")
    flatring(b, 1.05, .34, seg=22)
    with y.at(T(0, 0, .3)):
        y.cyl((0, 0, 0), (0, 0, .2), .92, DARK, 22)
        for s in (-1, 1):
            y.box((s * .72, .05, .62), (.16, .9, 1.0), RAW, .04)
            y.box((s * .95, -.45, .72), (.5, .07, 1.05), H if s > 0 else P, .02, rot=(8, 0, s * 14))
            y.cyl((s * .42, .75, .55), (s * .42, 1.25, .55), .36, DARK, 18, ch=.04)
        y.box((0, .85, 1.12), (.5, .5, .3), DARK, .04)
        y.box((0, .58, 1.14), (.34, .05, .2), "IS_Glass", 0)
    out = {"": (b, (0, 0, 0), None), "Yaw": (y, (0, 0, 0), ""), "Pitch": (p, (0, 0, 1.02), "Yaw")}
    p.cyl((-.7, 0, 0), (.7, 0, 0), .17, STEEL, 12)
    p.box((0, .1, 0), (1.0, 1.3, .42), DARK, .06)
    for s in (-1, 1):
        p.tube([(s * .4, .75, .05), (s * .5, .9, -.2), (s * .42, .9, -.4)], .12, CU, 7)
    for i, x in enumerate((-.3, .3)):
        g = Kit(name + f"_Barrel{i + 1}")
        with g.at(T(x, -.5, 0)):
            barrel(g, 2.5, .075, .45, seg=12, gold=False)
        out[f"Barrel{i + 1}"] = (g, (0, 0, 0), "Pitch")
    return out


def gun_point(name="SS_GunPoint"):
    """Close defence: six rotating barrels with a small search dish. Barrels 1.3 m."""
    b, y, p = Kit(name), Kit(name + "_Yaw"), Kit(name + "_Pitch")
    flatring(b, .7, .26, seg=18)
    with y.at(T(0, 0, .24)):
        y.cyl((0, 0, 0), (0, 0, .5), .5, DARK, 18)
        for s in (-1, 1):
            y.box((s * .46, 0, .75), (.14, .6, .7), H, .04)
        y.cyl((0, .35, .4), (0, .35, 1.6), .06, STEEL, 8)
        with y.at(T(0, .2, 1.62) @ R(70, 0, 0)):
            y.lathe([(.34, .12), (.2, .04), (.01, .0)], PALE, 18, None, .5, False)
            y.cyl((0, 0, 0), (0, 0, .26), .02, STEEL, 6)
    p.cyl((-.42, 0, 0), (.42, 0, 0), .13, STEEL, 10)
    p.box((0, .25, 0), (.5, .85, .46), RAW, .05)
    g = Kit(name + "_Barrel1")
    B = basis((0, -.1, 0), (0, -1, 0))
    with g.at(B):
        for i in range(6):
            a = math.tau * i / 6
            g.cyl((.1 * math.cos(a), .1 * math.sin(a), 0), (.1 * math.cos(a), .1 * math.sin(a), 1.3), .034, STEEL, 8, ch=0)
        for z in (.1, .6, 1.15):
            g.cyl((0, 0, z), (0, 0, z + .08), .155, DARK, 14)
    return {"": (b, (0, 0, 0), None), "Yaw": (y, (0, 0, 0), ""), "Pitch": (p, (0, 0, 1.0), "Yaw"), "Barrel1": (g, (0, 0, 0), "Pitch")}


def missiles(name="SS_GunMissile"):
    """Eight-tube rack, raised out of the roof on two arms."""
    b, y, p = Kit(name), Kit(name + "_Yaw"), Kit(name + "_Pitch")
    flatring(b, 1.2, .3, seg=22)
    with y.at(T(0, 0, .28)):
        y.cyl((0, 0, 0), (0, 0, .22), 1.05, DARK, 22)
        for s in (-1, 1):
            y.box((s * 1.12, .3, .65), (.2, .8, 1.1), RAW, .05)
    with p.at(T(0, 0, .12)):
        for x in range(5):
            p.box((-.98 + x * .49, -.3, 0), (.05, 2.5, 1.06), STEEL, .01)
        for z in (-.53, 0, .53):
            p.box((0, -.3, z), (2.02, 2.5, .05), STEEL, .01)
        for y_ in (-1.3, .2, .85):
            p.box((0, y_, 0), (2.12, .16, 1.18), P if y_ < 0 else H, .03)
        for i in range(4):
            for z in (-.265, .265):
                x = -.735 + i * .49
                p.cyl((x, -1.5, z), (x, .95, z), .2, DARK, 14, ch=.02)
                p.cyl((x, -1.53, z), (x, -1.49, z), .165, PALE if (i + (z > 0)) % 3 else RAW, 14, ch=.01)
    p.cyl((-1.2, .3, 0), (1.2, .3, 0), .12, STEEL, 10)
    return {"": (b, (0, 0, 0), None), "Yaw": (y, (0, 0, 0), ""), "Pitch": (p, (0, 0, 1.25), "Yaw")}


def ribs(y0, y1, step, f):
    """[(y, section)] of a hull part."""
    n = max(1, round((y1 - y0) / step))
    return [(y0 + (y1 - y0) * i / n, f(i / n)) for i in range(n + 1)]


def keel():
    """What is laid first: a box keel with cross beams, on blocks."""
    k = Kit("SS_Keel")
    for s in (1, -1):
        k.bar((s * 1.1, 2, 4.6), (s * 1.1, 12, 3.35), .3, .7, RAW, .05)
        k.bar((s * 1.1, 12, 3.35), (s * 1.1, 64, 3.35), .3, .7, RAW, .05)
    y = 3.0
    while y < 64:
        z = 3.35 + max(0, 12 - y) * .125
        k.box((0, y, z), (2.2, .16, .55), P, .02)
        if y > 11:
            k.bar((-4.3, y, 3.4), (4.3, y, 3.4), .18, .4, P, .03)
        y += 2.0
    return k


def frame():
    """Ribs and stringers the plating hangs on."""
    k = Kit("SS_Frame")
    G = ribs(2, 7, 2.5, lambda f: mid(N0, N1, .3 + f * .7)) + ribs(7, 17, 2.5, lambda f: mid(N1, F0, f))[1:] + ribs(17, 40, 2.55, lambda f: mid(F0, M1, f))[1:] + ribs(41, 49.5, 2.8, lambda f: D0) + ribs(50, 64, 2.8, lambda f: mid(T0, T1, f))
    L = []
    for y, s in G:
        q = [(x, y, z) for x, z in grow(s, -.22)]
        ring_ = q + [(-x, y_, z) for x, y_, z in reversed(q)]
        for i in range(len(ring_)):
            k.bar(ring_[i], ring_[(i + 1) % len(ring_)], .16, .34, P if i % 3 else RAW, .03, (0, 1, 0))
            with k.at(T(*ring_[i])):
                k.box((0, 0, 0), (.5, .2, .5), STEEL, .04)
        L.append(ring_)
    for a, b in zip(L, L[1:]):
        for i in range(len(a)):
            k.bar(a[i], b[i], .14, .14, RAW, .02)
            p, q = (Vector(a[i]) + Vector(a[(i + 1) % 8])) / 2, (Vector(b[i]) + Vector(b[(i + 1) % 8])) / 2
            k.bar(p, q, .1, .1, P, .02)
    return k


PIECES = {"SS_Nose": nose, "SS_Bridge": bridge, "SS_Hold": hold, "SS_Shoulder": shoulder, "SS_Drive": drive, "SS_Tail": tail, "SS_Ramp": ramp, "SS_Engine": nacelle, "SS_Leg": leg, "SS_Mast": mast, "SS_Torn": torn, "SS_Keel": keel,
          "SS_Frame": frame}
GUNS = {"SS_GunHeavy": gun_heavy, "SS_GunAuto": gun_auto, "SS_GunPoint": gun_point, "SS_GunMissile": missiles}


def layout():
    """[(piece, matrix, build section)], [(gun, matrix, yaw limits, pitch limits, name)]"""
    M = S(-1, 1, 1)
    p = [("SS_Nose", T(), "plating"), ("SS_Bridge", T(), "computer"), ("SS_Hold", T(), "plating"), ("SS_Drive", T(), "drive"), ("SS_Tail", T(), "reactor"), ("SS_Ramp", T(), "plating")]
    for m in (T(), M):
        p.append(("SS_Mast", m @ T(2.45, 10.9, 10.87), "computer"))
        p += [("SS_Shoulder", m, "engines"), ("SS_Engine", m, "engines")]
        for x, y, h in ((3.6, 12.6, 3.45), (5.6, 34.6, 3.0), (4.6, 54.4, 3.2)):
            p.append(("SS_Leg", m @ T(x, y, 0) @ T(0, 0, h) @ S(1, 1, h / 3.0), "frame"))
    g = [("SS_GunHeavy", T(0, 21.8, 11.45) @ R(-1.5, 0, 0), (-180, 180), (-5, 55), "Roof"),
         ("SS_GunMissile", T(0, 60.2, 10.75) @ R(2, 0, 0), (-180, 180), (0, 70), "Missiles"),
         ("SS_GunAuto", T(0, 6.6, 3.75) @ R(0, 180, 0), (-180, 180), (-5, 88), "Chin")]
    for m, s in ((T(), "Port"), (M, "Starboard")):
        g += [("SS_GunAuto", m @ T(9.0, 17.9, 8.0) @ R(0, 0, 0), (-30, 150), (-10, 60), "Shoulder" + s), ("SS_GunPoint", m @ T(10.55, 45.4, 11.0), (-180, 180), (-10, 80), "Point" + s)]
    return p, g


def stumps():
    """[(what came off: a gun's name, or a piece and its side, where the torn place lies)]"""
    out = [(t, m @ S(q, q, q)) for t, m, q in (("Roof", T(0, 21.8, 11.40) @ R(-1.5, 0, 0), 1.15), ("Missiles", T(0, 60.2, 10.70) @ R(2, 0, 0), .8), ("Chin", T(0, 6.6, 3.80) @ R(0, 180, 0), .6))]
    for m, s in ((T(), "Port"), (S(-1, 1, 1), "Starboard")):
        out += [("Shoulder" + s, m @ T(9.0, 17.9, 7.95) @ S(.6, .6, .6)), ("SS_Mast" + s, m @ T(2.45, 10.9, 10.87) @ S(.30, .30, .30))]
        out += [("SS_Engine" + s, m @ T(5.9, y, 7.7) @ R(0, 90, 0) @ S(.95, 1.35, .8)) for y in (52.5, 58.5)]
    return out


def fires():
    """[(middle of the bell's mouth, its radius, how strong, which way the gas goes)], both sides."""
    f = []
    for s in (1, -1):
        f.append(((10.55 * s, 67.7, 7.7), 2.4, 1.0, "back"))
        f.append(((1.3 * s, 65.4, 9.5), .8, .8, "back"))
        f += [((10.55 * s, y, 3.8), 1.0, .8, "down") for y in (45.4, 58.0)]
        f.append(((8.5 * s, 22.2, 4.0), 1.38, .9, "down"))
    return f
