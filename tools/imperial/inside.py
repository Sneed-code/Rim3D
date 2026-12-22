"""First pieces of the imperial ship's inside: hangar, one corridor, the bridge. Same kit, sheets and rules as the outside.

Every room is its own set of pieces, so the game can load a section when somebody is near it. Metres, z = 0 the floor.
    python3 tools/imperial/inside.py <sheets> <out.png> --room hangar|corridor|bridge [--w 1000] [--spp 12] [--view 2]
"""
import argparse
import math
import os
import sys
import time

import bpy  # noqa: I001
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ornaments as orn  # noqa: E402
from islib import R, S, T, Kit, basis  # noqa: E402
from ship import under  # noqa: E402

LAMPS = []                                                                              # (place, size x, size y, facing, watts, colour)
WARM, COOL, SCREEN = (1.0, .80, .58), (.70, .85, 1.0), (.25, .75, 1.0)


def lamp(k, p, sx, sy, face, watts, colour=WARM):
    LAMPS.append((k.M @ Vector(p), sx, sy, (k.M.to_3x3() @ Vector(face)).normalized(), watts, colour))


def wall(k, a, b, h, mat="IS_Grey", base=.9, z0=0.0, size=(1.3, 2.4), ribs=0.0):
    """A lined wall from a to b (the room on the right hand), h tall: dark kick, bronze rail, plates, gold cornice."""
    a, b = Vector((*a[:2], z0)), Vector((*b[:2], z0))
    d = (b - a).normalized()
    up = Vector((0, 0, 1))
    n = d.cross(up)
    L = (b - a).length
    q = lambda x0, x1, y0, y1, o=0.0: [a + d * x0 + up * y0 + n * o, a + d * x1 + up * y0 + n * o, a + d * x1 + up * y1 + n * o, a + d * x0 + up * y1 + n * o]  # noqa: E731
    under(k, q(0, L, 0, h))
    k.plates(q(0, L, .12, base), "IS_Dark", (.9, 1.6), t=(.05, .09), detail=.3)
    k.plates(q(0, L, base + .1, h - .3), mat, size, t=(.03, .06), detail=.15, mats=[("IS_White", .12)] if mat == "IS_Grey" else [("IS_Grey", .1)])
    f = basis(a, n)
    f = f if f.col[0].to_3d().dot(d) > 0 else f @ R(0, 0, 180)
    with k.at(f):
        k.box((L / 2, .06, .07), (L, .12, .14), "IS_Steel", .02)
        k.box((L / 2, base + .05, .07), (L, .1, .13), "IS_Bronze", .025)
        k.box((L / 2, h - .24, .09), (L, .1, .18), "IS_Gold", .03)
        k.box((L / 2, h - .08, .12), (L, .16, .24), "IS_Dark", .03)
        if ribs:
            m = max(1, round(L / ribs))
            for i in range(m + 1):
                rib(k, min(L - .16, max(.16, L * i / m)), h)


def rib(k, x, h, w=.3, out=.26):
    """Upright pillar on a wall (x along, y up, z out): dark core, white face, gold cap and foot, slim lamp."""
    k.box((x, h / 2, out / 2), (w, h, out), "IS_Dark", .04)
    k.box((x, h / 2 + .05, out + .02), (w * .62, h - .9, .06), "IS_White", .02)
    for y, s in ((.22, .44), (h - .24, .4)):
        k.box((x, y, out / 2 + .03), (w + .1, s, out + .1), "IS_Gold" if y > 1 else "IS_Bronze", .04)
    k.box((x, h * .56, out + .06), (.06, h * .3, .03), "IS_Lit", 0, .8)


def door(k, w=1.7, h=2.35):
    """Two sliding leaves in a gold frame, name board and lamp over it. Drawn in the wall's frame: x along, y up, z out."""
    for s in (-1, 1):
        k.box((s * w / 4, h / 2, .05), (w / 2 - .02, h, .1), "IS_Grey", .03)
        k.box((s * w / 4, h * .7, .11), (w / 2 - .22, h * .42, .05), "IS_White", .025)
        k.box((s * w / 4, h * .24, .11), (w / 2 - .22, h * .3, .05), "IS_Dark", .025)
        k.box((s * .09, h * .47, .15), (.05, .42, .08), "IS_Bronze", .015)
        k.box((s * (w / 2 + .11), h / 2, .15), (.22, h + .1, .34), "IS_Bronze", .04)
        k.box((s * (w / 2 + .11), h / 2, .33), (.07, h, .03), "IS_Gold", .01)
        k.box((s * (w / 2 + .3), h / 2, .1), (.18, h + .3, .22), "IS_Dark", .04)
        k.box((s * (w / 2 + .3), h * .58, .22), (.12, .2, .04), "IS_Screen", .01)
        for i in range(6):
            k.cyl((s * (w / 2 + .11), .2 + i * (h - .4) / 5, .32), (s * (w / 2 + .11), .2 + i * (h - .4) / 5, .345), .028, "IS_Steel", 8, ch=.006)
    k.box((0, h + .14, .17), (w + .66, .28, .38), "IS_Bronze", .05)
    k.box((0, h + .14, .37), (w + .5, .08, .03), "IS_Gold", .01)
    k.box((0, .04, .3), (w + .5, .05, .6), "IS_Deck", .01)
    with k.at(T(0, h + .47, .08)):
        orn.nameplate(k, w, .3, 1)
    k.box((0, h - .02, .3), (w * .7, .05, .06), "IS_Lit", 0, .9)
    lamp(k, (0, h - .08, .5), w * .7, .1, (0, -1, .3), 14)


def crate(k, x, y, w=1.1, d=.8, h=.7, z=0.0, a=0.0, mat="IS_Dark"):
    with k.at(T(x, y, z) @ R(0, 0, a)):
        k.box((0, 0, h / 2), (w, d, h), mat, .04)
        for s in (-1, 1):
            k.box((s * w * .34, 0, h / 2), (.09, d + .05, h + .04), "IS_Steel", .02)
            k.box((s * (w / 2 + .01), 0, h * .62), (.04, .3, .06), "IS_Bronze", .01)
        k.box((0, -d / 2 - .012, h * .55), (w * .3, .02, h * .3), "IS_White", .004)
        for sx in (-1, 1):
            for sy in (-1, 1):
                k.box((sx * (w / 2 - .06), sy * (d / 2 - .06), h), (.12, .12, .05), "IS_Bronze", .012)


def console(k, w=1.6, tone=.5):
    """Standing desk with a slanted board of keys and two screens; the person stands at -y."""
    k.solid([(x * w / 2, y, z) for x in (-1, 1) for y, z in ((.05, 0), (.62, 0), (-.12, .86), (.62, 1.12), (.1, .3), (-.12, .78))], "IS_Dark", .03)
    k.box((0, .34, .06), (w + .06, .66, .12), "IS_Steel", .03)
    up = Vector((0, .74, .26)).normalized()
    with k.at(basis((0, .25, .995), Vector((0, -.26, .74)), up)):
        k.box((0, 0, .015), (w - .1, .62, .05), "IS_Grey", .02)
        for s in (-1, 1):
            k.box((s * w * .24, .1, .045), (w * .36, .3, .03), "IS_Screen", .005, k.rng.uniform(.3, .8))
            for i in range(int(w * 5)):
                for j in range(2):
                    x = -w * .43 + i * .17
                    if x < w * .43:
                        m = k.rng.choice(("IS_Steel", "IS_Steel", "IS_White", "IS_Bronze", "IS_Lit", "IS_Cyan"))
                        if s > 0:
                            k.box((x, -.15 - j * .09, .05), (.1, .055, .035), m, .008)
    k.box((0, .56, 1.13), (w + .04, .14, .1), "IS_Gold", .03)
    k.box((0, .64, .55), (w * .7, .05, .6), "IS_Steel", .02)
    for i in range(7):
        k.box((0, .672, .33 + i * .06), (w * .4, .02, .028), "IS_Dark", .004)
    for s in (-1, 1):
        k.box((s * w * .43, .635, .55), (.1, .06, .95), "IS_Bronze", .02)
        k.cyl((s * w * .3, .69, .02), (s * w * .3, .69, .8), .028, "IS_Dark", 8, ch=0)
        k.box((s * (w / 2 + .01), .3, .5), (.04, .4, .5), "IS_Grey", .015)
        k.box((s * (w / 2 + .035), .3, .62), (.02, .26, .1), "IS_Steel", .005)
    lamp(k, (0, .05, 1.2), w * .7, .25, (0, -.8, .6), 7, SCREEN)


def seat(k):
    k.cyl((0, 0, 0), (0, 0, .42), .09, "IS_Steel", 12)
    k.cyl((0, 0, 0), (0, 0, .05), .3, "IS_Dark", 16)
    k.box((0, 0, .48), (.56, .54, .13), "IS_Dark", .05)
    k.solid([(x * .27, y, z) for x in (-1, 1) for y, z in ((.2, .52), (.32, .52), (.34, 1.25), (.44, 1.25))], "IS_Dark", .04)
    k.box((0, .42, 1.3), (.4, .1, .2), "IS_Bronze", .03)
    for s in (-1, 1):
        k.box((s * .33, .02, .7), (.09, .42, .06), "IS_Steel", .02)
        k.box((s * .33, .15, .6), (.05, .05, .22), "IS_Steel", .01)


def throne(k):
    """The captain's seat on its two steps, facing -y."""
    for i, (r, z) in enumerate(((2.3, .18), (1.75, .36))):
        P = [(r * math.cos(math.radians(a)), r * math.sin(math.radians(a))) for a in range(22, 382, 45)]
        k.prism(P, z - .18, z, "IS_Floor", .03, .42)
        for a, b in zip(P, P[1:] + P[:1]):
            k.bar((*a, z - .03), (*b, z - .03), .09, .09, "IS_Gold", .02)
    with k.at(T(0, .2, .36)):
        k.solid([(x * .55, y, z) for x in (-1, 1) for y, z in ((-.5, 0), (.6, 0), (-.42, .42), (.6, .42))], "IS_Dark", .05)
        k.box((0, 0, .5), (.8, .78, .16), "IS_Dark", .07, .3)
        k.solid([(x * w, y, z) for x in (-1, 1) for w, y, z in ((.5, .3, .5), (.5, .62, .5), (.42, .48, 1.75), (.42, .76, 1.75), (.2, .56, 2.05), (.2, .74, 2.05))], "IS_Grey", .05)
        k.solid([(x * .3, y, z) for x in (-1, 1) for y, z in ((.24, .6), (.3, .6), (.4, 1.55), (.5, 1.55))], "IS_Dark", .03, .28)
        for s in (-1, 1):
            k.box((s * .56, .05, .74), (.2, .95, .14), "IS_Gold", .05)
            k.box((s * .56, .1, .52), (.16, .75, .36), "IS_Dark", .04)
            for z in (.14, .3):                                                         # gold bands and a fluted post at each front corner
                k.box((s * .3, -.5 + z * .19, z), (.5, .05, .045), "IS_Gold", .012)
            k.cyl((s * .56, -.42, 0), (s * .56, -.42, .7), .085, "IS_Bronze", 10, ch=.02)
            k.ball((s * .56, -.44, .84), .085, "IS_Gold", 10)
            k.bar((s * .5, .27, .6), (s * .42, .45, 1.75), .05, .07, "IS_Gold", .015, (0, 1, 0))
            k.bar((s * .42, .45, 1.75), (s * .2, .53, 2.05), .05, .07, "IS_Gold", .015, (0, 1, 0))
            k.box((s * .56, -.28, .83), (.14, .22, .04), "IS_Screen", .01)
            k.bar((s * .47, .5, .6), (s * .4, .68, 1.85), .07, .1, "IS_Gold", .02, (0, 1, 0))
        for z in (.62, .86, 1.1, 1.34, 1.58):                                           # ribs, spine and hoses down its back
            y = .66 + (z - .5) * .11
            k.box((0, y, z), (.78 - z * .08, .07, .07), "IS_Bronze", .02)
            k.box((0, y + .03, z + .11), (.16, .12, .15), "IS_Gold", .03)
        k.box((0, .66, .26), (.8, .14, .34), "IS_Dark", .03)
        for i in range(5):
            k.box((0, .74, .14 + i * .06), (.62, .03, .025), "IS_Steel", .005)
        for s in (-1, 1):
            k.tube([(s * .3, .84, 1.5), (s * .36, .92, 1.1), (s * .3, .95, .6), (s * .42, 1.0, .1), (s * .7, 1.25, .04)], [.035] * 5, "IS_Dark", 8)
            k.tube([(s * .2, .83, 1.3), (s * .22, .93, .9), (s * .2, .92, .4), (s * .1, 1.1, .04)], [.022] * 4, "IS_Bronze", 8)
        with k.at(basis((0, .43, 1.72), (0, -1, .12)) @ S(.085, .085, .085)):
            orn.medallion(k)
        with k.at(basis((0, .5, 2.08), (0, -1, .1))):
            orn.crown(k, .8, .3)


def star_table(k, r=1.35):
    """Round chart table with a lit globe of lines over it."""
    k.lathe([(r * .55, 0), (r * .6, .08), (r * .42, .2), (r * .42, .6), (r * .9, .8), (r, .84), (r, .95), (r * .93, .98), (r * .88, .93)], "IS_Dark", 28, None, .45, False)
    k.lathe([(r * 1.01, .84), (r * 1.03, .88), (r * 1.01, .94)], "IS_Gold", 28, None, .5, False)
    k.lathe([(r * .88, .935), (.01, .935)], "IS_Screen", 28, None, .15, False)
    for i in range(8):
        a = math.tau * i / 8
        k.box((r * .7 * math.cos(a), r * .7 * math.sin(a), .45), (.16, .16, .7), "IS_Bronze", .03)
    c = Vector((0, 0, 1.62))
    for i in range(6):                                                                  # meridians and parallels as thin threads of light
        a = math.pi * i / 6
        k.tube([c + Vector((math.cos(a) * math.sin(t), math.sin(a) * math.sin(t), math.cos(t))) * .52 for t in [math.tau * j / 28 for j in range(29)]], [.004] * 29, "IS_Cyan", 4)
    for z in (-.3, 0, .3):
        q = math.sqrt(.52 ** 2 - z * z)
        k.tube([c + Vector((q * math.cos(t), q * math.sin(t), z)) for t in [math.tau * j / 28 for j in range(29)]], [.004] * 29, "IS_Cyan", 4)
    lamp(k, (0, 0, 1.05), 1.6, 1.6, (0, 0, 1), 26, SCREEN)


def floor(k, P, mat="IS_Floor", size=(1.1, 2.0)):
    k.add([(x, y, -.03) for x, y in P], [tuple(range(len(P)))], "IS_Dark", .25)
    k.plates([(x, y, -.03) for x, y in P], mat, size, t=(.025, .035), gap=.025, ch=.008, detail=0, spread=.12)


def ceiling(k, P, z, mat="IS_Dark"):
    k.add([(x, y, z + .12) for x, y in P][::-1], [tuple(range(len(P)))], "IS_Dark", .2)
    k.plates([(x, y, z + .12) for x, y in P][::-1], mat, (1.2, 2.4), t=(.05, .1), detail=.2, mats=[("IS_Grey", .35)])


def banner(k, w=1.0, h=2.2, mark="shield"):
    """Crimson cloth with a gold hem on a pole, hung from its top edge at y = 0 and falling to -h; on z = 0, folds and a torn foot."""
    nx, ny, ph = 30, 16, k.rng.uniform(0, 6)
    foot = [k.rng.uniform(0, .05) + (.16 if k.rng.random() < .07 else 0) for _ in range(nx + 1)]

    def at(u, v, o=0.0):
        a = .3 + .7 * v
        z = .09 + a * (.030 * math.sin(u * 15 + ph) + .016 * math.sin(u * 31 + ph * 2 + v * 1.7) + .012 * math.sin(v * 4 + u * 5))
        i = u * nx
        f = foot[int(i)] * (1 - i % 1) + foot[min(nx, int(i) + 1)] * (i % 1)
        point = .30 * abs(u - .5) * 2                                                   # the foot hangs lowest in the middle
        return Vector(((u - .5) * w * (1 - .03 * math.sin(v * math.pi)), -v * (h - point - f * v), z + o))

    def sheet(us, vs, mat, o, tone):
        V = [at(u, v, o) for v in vs for u in us]
        n = len(us)
        F = [(j * n + i, j * n + i + 1, (j + 1) * n + i + 1, (j + 1) * n + i) for j in range(len(vs) - 1) for i in range(n - 1)]
        k.add(V, [q[::-1] for q in F], mat, tone, smooth=True)

    U, W = [i / nx for i in range(nx + 1)], [j / ny for j in range(ny + 1)]
    sheet(U, W, "IS_Cloth", 0, .5)
    for a in (.05, .92):
        sheet([a, a + .03], W, "IS_Gold", .004, .45)
        sheet([a + (.045 if a < .5 else -.02), a + (.052 if a < .5 else -.013)], W, "IS_Gold", .004, .45)
    sheet(U, [.955, .985], "IS_Gold", .004, .45)
    for i in range(nx):                                                                 # fringe
        p = at((i + .5) / nx, 1.0)
        k.bar(p, p + Vector((k.rng.uniform(-.006, .006), -.07, 0)), .012, .008, "IS_Gold", 0)
    k.cyl((-w / 2 - .1, .01, .09), (w / 2 + .1, .01, .09), .022, "IS_Bronze", 10, ch=.004)
    for s in (-1, 1):
        k.ball((s * (w / 2 + .12), .01, .09), .045, "IS_Gold", 10)
        k.box((s * w * .36, .03, .045), (.05, .08, .1), "IS_Bronze", .01)
    with k.at(T(0, -h * .36, .125) @ (S(.13 * w, .13 * w, .035) if mark == "shield" else S(w * .1, w * .1, w * .04))):
        orn.medallion(k) if mark == "shield" else orn.crown(k, 6)
    with k.at(T(0, -h * .62, .12)):
        orn.nameplate(k, w * .5, .12, 1)


# ---------------------------------------------------------------- rooms

def corridor(L=16.0):
    """Passage 3 m wide, 3.1 m high, eight sided; ribs every 2 m, grating down the middle, a door, shrines."""
    k = Kit("IS_Corridor")
    k.fine = 2.6
    w, h, c = 1.5, 3.1, .75
    floor(k, [(-w, 0), (w, 0), (w, L), (-w, L)])
    for i in range(int(L / 1.0)):                                                       # grating with light under it
        y = i + .5
        k.box((0, y, .015), (.86, .94, .02), "IS_Dark", .005, .2)
        for j in range(9):
            k.box((-.36 + j * .09, y, .035), (.03, .92, .035), "IS_Steel", .004)
        if i % 2:
            k.box((0, y, .02), (.7, .05, .02), "IS_Lit", 0, .7)
    for s in (-1, 1):
        a, b = ((s * w, 0), (s * w, L)) if s < 0 else ((s * w, L), (s * w, 0))
        wall(k, a, b, h - c, "IS_White", .8, size=(1.0, 1.9))
        A = [Vector((s * w, y, z)) for y, z in ((0, h - c), (L, h - c))]                 # leaning shoulder with pipes along it
        B = [Vector((s * (w - c), y, h)) for y in (0, L)]
        Q = [A[0], A[1], B[1], B[0]] if s < 0 else [A[1], A[0], B[0], B[1]]
        under(k, Q)
        k.plates(Q, "IS_Grey", (.9, 1.8), t=(.03, .06), detail=.2, mats=[("IS_Dark", .3)])
        for t, r, m in ((.2, .07, "IS_Steel"), (.42, .045, "IS_Bronze"), (.58, .06, "IS_Dark"), (.76, .04, "IS_Steel")):
            p = A[0].lerp(B[0], t) + Vector((-s, 0, -1)).normalized() * .14
            k.cyl(p, p + Vector((0, L, 0)), r, m, 10, ch=0)
    ceiling(k, [(-(w - c), 0), (w - c, 0), (w - c, L), (-(w - c), L)], h)
    n = round(L / 2)
    for i in range(n + 1):
        y = min(L - .16, max(.16, 2.0 * i))
        with k.at(T(0, y, 0) @ R(90, 0, 0)):                                             # the rib as one arch: x across, y up
            o, q = [(-w, 0), (-w, h - c), (-(w - c), h), (w - c, h), (w, h - c), (w, 0)], .24
            I = [(-w + q, 0), (-w + q, h - c - .1), (-(w - c) + .1, h - q), (w - c - .1, h - q), (w - q, h - c - .1), (w - q, 0)]
            for j in range(5):
                k.solid([(*p, z) for p in (o[j], o[j + 1], I[j + 1], I[j]) for z in (-.17, .17)], "IS_Dark", .03, .5)
                a_, b_ = Vector(I[j]), Vector(I[j + 1])
                k.bar((*a_, 0), (*b_, 0), .16, .05, "IS_White" if j != 2 else "IS_Bronze", .015, (0, 0, 1))
                m = max(2, round((b_ - a_).length / .3))
                o_ = Vector((-(b_ - a_).y, (b_ - a_).x)).normalized() * -.03
                for t in range(m):                                                      # bolts along the pale band
                    p_ = a_.lerp(b_, (t + .5) / m)
                    for e in (-.05, .05):
                        k.cyl((*p_, e), (*(p_ + o_), e), .013, "IS_Steel", 6, ch=.004)
        for s in (-1, 1):
            k.box((s * (w - .14), y, .25), (.36, .44, .5), "IS_Bronze", .05)
            k.box((s * (w - .15), y, h - c - .05), (.38, .44, .3), "IS_Gold", .05)
        if i < n:
            k.box((0, y + 1.0, h - .02), (.7, 1.1, .1), "IS_Bronze", .03)
            k.box((0, y + 1.0, h - .08), (.52, .92, .04), "IS_LitBig", .01, .95)
            lamp(k, (0, y + 1.0, h - .14), .5, .9, (0, 0, -1), 75)
    with k.at(basis((-w + .06, 5.0, 0), (1, 0, 0))):
        door(k)
    with k.at(basis((w - .06, 9.0, 0), (-1, 0, 0))):
        door(k)
    for s, y in ((1, 5.0), (-1, 9.0), (1, 13.0)):                              # shrines, and lockers with cables between
        with k.at(basis((s * (w - .07), y, 1.5), (-s, 0, 0))):
            k.box((0, 0, .02), (1.0, 1.35, .08), "IS_Dark", .03)
            for q in (-1, 1):
                k.box((q * .5, 0, .06), (.1, 1.45, .16), "IS_Bronze", .03)
                k.box((0, q * .7, .06), (1.1, .1, .16), "IS_Bronze", .03)
            with k.at(T(0, .14, .06) @ S(.21, .21, .21)):
                orn.medallion(k)
            with k.at(T(0, -.5, .06)):
                orn.nameplate(k, .7, .2, 2)
        lamp(k, (s * (w - .5), y, 2.2), .3, .3, (s, 0, -.8), 5)
    for s, y in ((1, 3.0), (-1, 7.0), (1, 11.0)):
        with k.at(basis((s * (w - .06), y, 2.12), (-s, 0, 0))):
            banner(k, .95, 1.75, "crown")
        lamp(k, (s * (w - .5), y, 2.3), .5, .1, (s, 0, -.9), 5)
    for s, y in ((-1, 3.0), (1, 7.0), (-1, 11.0), (-1, 13.0)):
        with k.at(basis((s * (w - .07), y, 0), (-s, 0, 0))):
            k.box((-.35, 1.45, .12), (.5, .8, .24), "IS_Dark", .03)
            k.box((-.35, 1.6, .25), (.34, .26, .03), "IS_Screen", .005)
            for i in range(4):
                k.cyl((.05 + i * .13, .85, .06), (.05 + i * .13, 2.3, .06), .035, k.rng.choice(("IS_Steel", "IS_Bronze", "IS_Dark")), 8, ch=0)
            k.box((.25, 1.3, .06), (.62, .07, .12), "IS_Steel", .01)
            k.box((-.35, .4, .14), (.6, .55, .22), "IS_Grey", .03)
            for i in range(5):
                k.box((-.35, .24 + i * .08, .26), (.44, .025, .03), "IS_Steel", .005)
    with k.at(basis((0, L, 0), (0, -1, 0))):                                             # end: the hangar's bulkhead door
        k.box((0, h / 2, -.05), (2 * w, h, .1), "IS_Dark", .02)
        door(k, 1.8, 2.3)
    return k


def hangar():
    """Hangar 23 m deep, 15 m wide, 7 m high: open to space at +x (doorway of force field), cradle, crane, control window."""
    k = Kit("IS_Hangar")
    k.fine = 1.8
    X, Y, H = 11.5, 7.5, 6.6
    floor(k, [(-X, -Y), (X, -Y), (X, Y), (-X, Y)], "IS_Floor", (1.8, 3.2))
    ceiling(k, [(-X, -Y), (X, -Y), (X, Y), (-X, Y)], H + .5)
    wall(k, (-X, -Y), (-X, Y), H + .5, "IS_White", 1.2, size=(1.6, 3))
    wall(k, (-X, Y), (X, Y), H + .5, "IS_White", 1.2, size=(1.6, 3))
    wall(k, (X, -Y), (-X, -Y), H + .5, "IS_White", 1.2, size=(1.6, 3))
    for i in range(6):                                                                  # great leaning ribs
        x = -X + .5 + i * (2 * X - 1) / 5
        for s in (-1, 1):
            P = [(s * Y, 0), (s * (Y - .7), 0), (s * (Y - .85), H * .5), (s * (Y - 2.4), H), (s * (Y - 2.4), H + .5), (s * Y, H + .5)]
            k.solid([(x + e, y, z) for y, z in (P[0], P[1], P[2], (s * Y, H * .5)) for e in (-.35, .35)], "IS_Grey", .06)
            k.solid([(x + e, y, z) for y, z in ((s * Y, H * .5), P[2], P[3], P[4], P[5]) for e in (-.35, .35)], "IS_Grey", .06)
            k.box((x, s * (Y - .55), .4), (.9, 1.0, .8), "IS_Bronze", .08)
            k.box((x, s * (Y - .75), H * .5), (.82, .5, .4), "IS_Gold", .07)
            for e in (-.38, .38):
                k.box((x + e, s * (Y - .5), 2.0), (.05, .14, 1.5), "IS_Lit", 0, .85)
            for z in (1.2, 2.8, 4.4):
                k.box((x, s * (Y - .82 - max(0, z - 3.3) * .5), z), (.5, .06, .5), "IS_Dark", .02)
        k.box((x, 0, H + .18), (.6, 2 * Y - 4.6, .55), "IS_Grey", .06)
        k.box((x, 0, H - .1), (.24, 2 * Y - 5.0, .06), "IS_Bronze", .02)
        if i < 5:
            for y in (-3.2, 0, 3.2):
                xx = x + (2 * X - 1) / 10
                k.box((xx, y, H + .42), (2.0, .7, .16), "IS_Dark", .04)
                k.box((xx, y, H + .33), (1.8, .5, .05), "IS_LitBig" if y else "IS_White", .01, .95)
                if y:
                    lamp(k, (xx, y, H + .25), 1.8, .5, (0, 0, -1), 330, COOL if i % 2 else WARM)
    for s in (-1, 1):                                                                   # machinery between the ribs
        for i in range(5):
            x0 = -X + 1.1 + i * 4.4
            Q = [(x0, s * (Y - .05), .3), (x0 + 3.2, s * (Y - .05), .3), (x0 + 3.2, s * (Y - .05), 2.9), (x0, s * (Y - .05), 2.9)]
            if (i + (s > 0)) % 2:
                k.works(Q if s > 0 else [Q[1], Q[0], Q[3], Q[2]], .55, .75, ("IS_Dark", "IS_Grey", "IS_Steel"), .12)
            else:
                for j in range(3):                                                      # racks of tanks
                    k.cyl((x0 + .6 + j * .8, s * (Y - .45), .15), (x0 + .6 + j * .8, s * (Y - .45), 1.9), .32, "IS_Bronze" if j == 1 else "IS_White", 16, ch=.08)
                    k.box((x0 + .6 + j * .8, s * (Y - .45), 2.0), (.16, .16, .2), "IS_Steel", .02)
                for z in (.5, 1.5):
                    k.box((x0 + 1.4, s * (Y - .82), z), (2.6, .06, .1), "IS_Steel", .01)
    # crane on two rails
    for y in (-4.4, 4.4):
        k.bar((-X, y, H - .25), (X, y, H - .25), .3, .4, "IS_Dark", .04)
        k.bar((-X, y, H - .5), (X, y, H - .5), .44, .08, "IS_Steel", .02)
    for e in (-.5, .5):
        k.bar((3.4 + e, -4.6, H - .85), (3.4 + e, 4.6, H - .85), .28, .5, "IS_Hazard", .04)
    k.box((3.4, 1.4, H - 1.05), (1.5, 1.2, .6), "IS_Grey", .08)
    for e in (-.2, .2):
        k.cyl((3.4 + e, 1.4, H - 1.3), (3.4 + e, 1.4, 4.0), .025, "IS_Steel", 6, ch=0)
    k.box((3.4, 1.4, 3.85), (.7, .4, .45), "IS_Hazard", .06)
    k.tube([(3.4, 1.4, 3.65), (3.4, 1.4, 3.45), (3.25, 1.4, 3.3), (3.35, 1.4, 3.12), (3.55, 1.4, 3.2)], [.05, .05, .05, .045, .03], "IS_Steel", 8)
    # back wall: door, control window, crown
    with k.at(basis((-X + .08, 0, 0), (1, 0, 0))):
        door(k, 2.6, 2.9)
        for s in (-1, 1):
            k.windows((s * 4.2 - 1.7, 3.5, .06), (s * 4.2 + 1.7, 3.5, .06), 1.1, 4, "IS_Gold", .16, "IS_LitBig", .08, (0, 1, 0), .16)
        with k.at(T(0, 4.35, .1)):
            orn.crown(k, 2.6, .5)
    with k.at(basis((-X + .1, 0, 0), (1, 0, 0))):
        for s in (-1, 1):
            with k.at(T(s * 2.05, 5.9, .05)):
                banner(k, .9, 2.6, "crown")
    for i in range(5):
        for s in (-1, 1):
            with k.at(basis((-X + 2.7 + i * 4.4, s * (Y - .08), 6.3), (0, -s, 0))):
                banner(k, 1.5, 2.7)
    for s in (-1, 1):                                                                   # walk along the back wall under the windows
        k.box((-X + .8, s * 4.6, 3.05), (1.5, 5.2, .14), "IS_Deck", .03)
        k.rail([(-X + 1.5, s * 2.05, 3.12), (-X + 1.5, s * 7.0, 3.12)], 1.05, 1.2)
        for y in (2.6, 6.4):
            k.bar((-X + .1, s * y, 2.0), (-X + 1.4, s * y, 3.0), .12, .16, "IS_Steel", .02)
    # floor marks
    for y in (-3.9, 3.9):
        k.box((0, y, .008), (2 * X - 1.6, .14, .008), "IS_Mark", 0)
    for i in range(9):
        k.box((-X + 2.2 + i * 2.4, 0, .008), (1.1, .12, .008), "IS_Mark", 0)
    k.box((X - .5, 0, .012), (.7, 2 * Y - 1.8, .012), "IS_Hazard", 0)
    for i in range(4):                                                                  # tie-downs
        for y in (-2.4, 2.4):
            k.cyl((-6 + i * 3.6, y, 0), (-6 + i * 3.6, y, .03), .16, "IS_Steel", 14, ch=.01)
            k.cyl((-6 + i * 3.6, y, .03), (-6 + i * 3.6, y, .036), .09, "IS_Dark", 12, ch=0)
    # work places
    for x, y, a in ((-8.2, -5.0, 8), (-7.0, -5.3, -4), (-7.6, -5.1, 12), (6.6, 5.4, 5), (7.9, 5.2, -9)):
        crate(k, x, y, 1.1, .8, .7, .7 if (x, y) == (-7.6, -5.1) else 0, a, "IS_Dark" if x < 0 else "IS_Grey")
    crate(k, -9.6, 5.2, 1.6, 1.0, 1.1, 0, 90, "IS_White")
    with k.at(T(4.6, -4.6, 0) @ R(0, 0, 14)):                                            # tool trolley
        for z in (.35, .75, 1.05):
            k.box((0, 0, z), (1.3, .65, .06), "IS_Steel", .02)
        for sx in (-.6, .6):
            for sy in (-.28, .28):
                k.box((sx, sy, .6), (.05, .05, .95), "IS_Dark", .01)
                k.cyl((sx, sy - .03, .09), (sx, sy + .03, .09), .09, "IS_Dark", 12, ch=.01)
        for i in range(7):
            k.box((-.5 + i * .16, k.rng.uniform(-.12, .12), 1.11), (.05, .3, .05), k.rng.choice(("IS_Steel", "IS_Bronze", "IS_White")), .01, None, (0, 0, k.rng.uniform(-20, 20)))
        k.box((.1, 0, .5), (.9, .5, .24), "IS_White", .03)
    with k.at(T(-3.6, 5.1, 0) @ R(0, 0, 180)):
        console(k)
    k.tube([(-4.2, 6.9, 1.2), (-4.0, 5.9, .06), (-3.0, 4.6, .05), (-1.4, 4.3, .05), (-.4, 3.0, .05), (-.2, 2.2, .5), (-.1, 1.9, 1.1)], [.05] * 7, "IS_Dark", 8)   # fuel hose
    for s in (-1, 1):
        k.box((0, s * (Y - .2), 3.35), (2 * X - 1, .22, .16), "IS_Steel", .03)
        for i in range(5):
            x = -X + 2.7 + i * 4.4
            k.box((x, s * (Y - .33), 3.33), (2.4, .05, .08), "IS_Lit", 0, .95)
            lamp(k, (x, s * (Y - .45), 3.3), 2.4, .1, (0, -s, -.7), 45)
    for x, y, a in ((-2.2, -4.7, 35), (5.0, 3.9, 200)):                                  # work lamps on stands
        for i in range(3):
            t = math.radians(a + 120 * i)
            k.bar((x + .45 * math.cos(t), y + .45 * math.sin(t), .02), (x, y, .7), .04, .04, "IS_Steel", .005)
        k.cyl((x, y, .5), (x, y, 2.0), .025, "IS_Steel", 8, ch=0)
        d = Vector((-x * .3, -y, -.2)).normalized()
        for e in (-.22, .22):
            c = Vector((x, y, 2.05)) + d.cross(Vector((0, 0, 1))).normalized() * e
            with k.at(basis(c, d)):
                k.box((0, 0, 0), (.36, .28, .14), "IS_Hazard", .03)
                k.box((0, 0, .075), (.3, .22, .02), "IS_LitBig", .004, .95)
        lamp(k, Vector((x, y, 2.05)) + d * .2, .7, .25, d, 90)
    # frame of the way out, with the field's emitters
    for s in (-1, 1):
        k.box((X - .15, s * (Y - .5), H / 2), (.5, 1.1, H + 1), "IS_Dark", .08)
        k.box((X - .45, s * (Y - 1.1), H / 2), (.14, .18, H), "IS_Gold", .04)
        k.box((X - .45, s * (Y - 1.24), H / 2), (.06, .06, H - .4), "IS_Cyan", 0)
        lamp(k, (X - .6, s * (Y - 1.4), H / 2), .3, H - 1, (-.6, -s, 0), 60, SCREEN)
    k.box((X - .2, 0, H + .1), (.6, 2 * Y - 2, .9), "IS_Dark", .08)
    with k.at(basis((X - .52, 0, H + .1), (-1, 0, 0))):
        orn.nameplate(k, 6, .5, 1)
    return k


def bridge():
    """The bridge deck: same plan as the outside piece, a band of tall panes, two rows of desks, throne and chart table."""
    k = Kit("IS_BridgeIn")
    k.fine = 2.6
    P = [(-4.4, 0), (4.4, 0), (8.6, 4.2), (8.6, 9.4), (12.6, 9.4), (13.4, 10.6), (13.4, 17.4), (12.6, 18.6), (8.6, 18.6), (7.0, 21.5), (-7.0, 21.5), (-8.6, 18.6), (-12.6, 18.6), (-13.4, 17.4), (-13.4, 10.6), (-12.6, 9.4), (-8.6, 9.4), (-8.6, 4.2)]
    A = [(x * .84, 11 + (y - 11) * .90) for x, y in P]                                    # inside the walls of the outside piece
    H, n = 3.5, len(A)
    centre = [A[i] for i in (17, 0, 1, 2, 3, 8, 9, 10, 11, 16)]
    wings = [[A[i] for i in (3, 4, 5, 6, 7, 8)], [A[i] for i in (11, 12, 13, 14, 15, 16)]]
    for Q in (centre, *wings):
        floor(k, Q, "IS_Dark", (1.2, 2.4))
        ceiling(k, Q, H)
    for i in range(n):
        a, b = Vector(A[i]), Vector(A[(i + 1) % n])
        L = (b - a).length
        if i in (9,):                                                                   # the back wall: door and crown
            wall(k, b, a, H, "IS_Grey", .9, ribs=2.4)
            continue
        d = (b - a) / L
        nn = Vector((-d.y, d.x))                                                        # into the room
        f = basis((*b, 0), (*nn, 0))
        with k.at(f):                                                                   # x from b to a, y up, z into the room
            k.box((L / 2, .5, .0), (L, 1.0, .3), "IS_Dark", .04)
            k.box((L / 2, 1.0, .06), (L, .1, .5), "IS_Bronze", .03)
            k.box((L / 2, 2.62, .02), (L, .16, .34), "IS_Gold", .04)
            k.box((L / 2, 3.1, .0), (L, .9, .3), "IS_Grey", .04)
            m = max(1, round(L / 1.45))
            for j in range(m + 1):
                x = L * j / m
                k.box((x, 1.8, .0), (.16, 1.6, .3), "IS_Bronze", .04)
                k.box((x, 1.8, .17), (.07, 1.5, .06), "IS_Gold", .015)
            for j in range(m):
                x = L * (j + .5) / m
                k.box((x, .5, .17), (L / m - .22, .72, .06), k.rng.choice(("IS_Grey", "IS_Grey", "IS_Steel", "IS_White")), .025)
                k.box((x, 3.05, .17), (L / m - .16, .55, .06), "IS_White", .025)
                k.box((x, 2.72, .26), (L / m - .5, .05, .06), "IS_Lit", 0, .8)
                if j % 2 == 0 and L > 2:
                    k.box((x, .6, .22), (.5, .3, .06), "IS_Dark", .02)
                    k.box((x, .62, .255), (.36, .18, .02), "IS_Screen", .004)
            lamp(k, (L / 2, 2.6, .35), L * .8, .1, (0, -1, .5), 9 * L / 2)
    c = Vector((0, 9.6))
    for i in range(10):                                                                 # ceiling beams to a gold ring
        q = Vector(centre[i])
        k.bar((*c.lerp(q, .16), H - .08), (*c.lerp(q, .99), H - .08), .3, .26, "IS_Dark", .04)
        k.bar((*c.lerp(q, .2), H - .23), (*c.lerp(q, .97), H - .23), .1, .05, "IS_Gold", .012)
        z_ = c.lerp((q + Vector(centre[(i + 1) % 10])) / 2, .56)
        k.cyl((*z_, H + .04), (*z_, H - .1), .44, "IS_Bronze", 20, ch=.03)
        k.cyl((*z_, H - .1), (*z_, H - .112), .33, "IS_LitBig", 20, ch=0)
        for e in range(-3, 4):                                                          # grille over the lamp
            u = 2 * math.sqrt(max(.01, .35 ** 2 - (e * .095) ** 2))
            k.box((z_[0], z_[1] + e * .095, H - .135), (u, .022, .05), "IS_Bronze", .005)
        k.box((z_[0], z_[1], H - .14), (.03, .7, .06), "IS_Gold", .005)
        for e in range(8):
            v = (z_[0] + .4 * math.cos(e * math.pi / 4), z_[1] + .4 * math.sin(e * math.pi / 4))
            k.cyl((*v, H - .1), (*v, H - .125), .022, "IS_Steel", 6, ch=.005)
        lamp(k, (*z_, H - .16), .6, .6, (0, 0, -1), 80)
        lamp(k, (*c.lerp(q, .75), H - .4), .3, .3, (0, 0, 1), 7)
        u_ = (Vector(centre[(i + 1) % 10]) - q).normalized()
        for e in (-.34, -.24, .3):                                                      # pipes along each beam
            k.cyl((*(c.lerp(q, .22) + u_ * e), H - .02), (*(c.lerp(q, .97) + u_ * e), H - .02), .045 if e > 0 else .03, "IS_Steel" if e > 0 else "IS_Bronze", 8, ch=0)
        for f_ in (.3, .5, .72, .9):
            k.box((*c.lerp(q, f_), H - .1), (.46, .46, .2), "IS_Grey", .04)
    for s in (-1, 1):                                                                   # second row: low desks with their crew seats facing the chart table
        for x, y, a in ((3.3, 6.2, -78), (2.7, 9.0, -115)):
            with k.at(T(s * x, y, 0) @ R(0, 0, a * s + 180)):
                console(k, 1.5)
            d_ = Vector((math.sin(math.radians(a * s + 180)), -math.cos(math.radians(a * s + 180))))
            with k.at(T(s * x + d_.x * .75, y + d_.y * .75, 0) @ R(0, 0, a * s)):
                seat(k)
    k.lathe([(1.5, 0), (1.5, .16), (1.3, .26), (1.15, .16), (1.15, 0)], "IS_Gold", 36, basis((*c, H + .02), (0, 0, -1)), .5, False)
    with k.at(basis((*c, H + .04), (0, 0, -1))):
        orn.medallion(k, 1.05)
    with k.at(T(0, 12.4, 0)):
        throne(k)
    lamp(k, (0, 10.9, 3.1), .5, .3, (0, .7, -1), 45)                                    # on the throne
    with k.at(T(0, 7.2, 0)):
        star_table(k)
    for s in (-1, 1):
        for x, y, a in ((2.2, 2.5, 0), (4.5, 3.9, -40), (5.7, 6.6, -80)):
            with k.at(T(s * x, y, 0) @ R(0, 0, a * s)):
                console(k, 1.7)
        for y in (12.0, 15.0):
            with k.at(T(s * 9.2, y, 0) @ R(0, 0, -90 * s)):
                console(k, 1.9)
            with k.at(T(s * 8.1, y, 0) @ R(0, 0, 90 * s + 180)):
                seat(k)
        for x, y in ((3.6, 9.6), (4.6, 13.2)):                                            # tall pillars
            k.cyl((s * x, y, 0), (s * x, y, H), .24, "IS_Dark", 12, ch=.02)
            for z, h_ in ((.2, .4), (H - .3, .5)):
                k.cyl((s * x, y, z - h_ / 2), (s * x, y, z + h_ / 2), .34, "IS_Gold" if z > 1 else "IS_Bronze", 12, ch=.05)
            for q in range(4):
                a = math.tau * q / 4 + .4
                k.box((s * x + .25 * math.cos(a), y + .25 * math.sin(a), 1.8), (.05, .05, 1.5), "IS_Lit", 0, .8)
        k.rail([(s * 2.6, 10.2, 0), (s * 2.6, 14.6, 0)], 1.0, 1.1)
    for s in (-1, 1):                                                                   # wall of instruments either side of the way in
        for i in range(3):
            with k.at(T(s * (2.6 + i * 1.15), A[10][1] - .55, 0)):
                k.box((0, 0, 1.15), (1.05, .6, 2.3), "IS_Dark", .05)
                k.box((0, -.31, 1.7), (.86, .06, .8), "IS_Steel", .03)
                k.box((0, -.345, 1.72), (.74, .02, .64), "IS_Screen", .006)
                for r_ in range(4):
                    for c_ in range(6):
                        k.box((-.35 + c_ * .14, -.32, .72 + r_ * .13), (.09, .04, .07), k.rng.choice(("IS_Steel", "IS_White", "IS_Bronze", "IS_Lit", "IS_Cyan", "IS_Steel")), .008)
                k.box((0, -.31, .32), (.86, .05, .42), "IS_Grey", .02)
                k.box((0, 0, 2.36), (1.12, .68, .12), "IS_Gold", .03)
                lamp(k, (0, -.45, 1.7), .7, .6, (0, -1, 0), 6, SCREEN)
    for r_, w_ in ((3.1, .1), (3.35, .04)):                                             # gold line let into the floor round the throne
        for i in range(8):
            q = [(r_ * math.cos(math.radians(t)), 12.4 + r_ * math.sin(math.radians(t)), .008) for t in (22.5 + 45 * i, 67.5 + 45 * i)]
            k.bar(*q, w_, .012, "IS_Gold", 0)
    for s in (-1, 1):
        for x, y in ((3.6, 9.6), (4.6, 13.2)):
            d = Vector((-s * .75, -.66, 0)).normalized()
            with k.at(basis(Vector((s * x, y, 2.95)) + d * .24, d)):
                banner(k, .62, 1.9)
            lamp(k, Vector((s * x, y, 3.2)) + d * 1.0, .4, .2, -d + Vector((0, 0, -1.2)), 14)
    back = A[10]
    with k.at(basis((0, back[1] - .12, 0), (0, -1, 0))):
        door(k, 2.0, 2.3)
        for s in (-1, 1):
            with k.at(T(s * 6.6, 1.85, .05) @ S(.3, .3, .15)):
                orn.relic(k, 4.4)
    return k


ROOMS = {"corridor": corridor, "hangar": hangar, "bridge": bridge}
VIEWS = {"corridor": [((.35, .7, 1.68), (-.1, 9, 1.45), 68), ((-.7, 10.5, 1.68), (.5, 3, 1.4), 65)],
         "hangar": [((9.6, -4.9, 1.7), (-7, 1.4, 2.6), 72), ((-9.4, 3.2, 4.8), (7, -1.2, 1.6), 70)],
         "bridge": [((-1.7, 18.6, 1.72), (.6, 5, 1.55), 72), ((3.1, 3.4, 1.72), (-1.2, 13.5, 1.45), 74)]}


def screens():
    """Screens show lines of writing and bars instead of one flat glow."""
    m = bpy.data.materials.get("IS_Screen")
    if not m:
        return
    t = m.node_tree
    b = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
    N, K = t.nodes.new, t.links.new
    g, s3 = N("ShaderNodeNewGeometry"), N("ShaderNodeSeparateXYZ")
    K(g.outputs["Position"], s3.inputs[0])

    def M(op, a_, b_):
        n = N("ShaderNodeMath")
        n.operation = op
        for i, v in enumerate((a_, b_)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                K(v, n.inputs[i])
        return n.outputs[0]

    u = M("ADD", s3.outputs[0], M("MULTIPLY", s3.outputs[1], .8))                       # across and up, whatever way the screen faces
    v = M("MULTIPLY", M("ADD", s3.outputs[2], M("MULTIPLY", s3.outputs[1], .23)), 48)
    row, vec, nz, blk = M("FLOOR", v, 0), N("ShaderNodeCombineXYZ"), N("ShaderNodeTexNoise"), N("ShaderNodeTexNoise")
    K(M("MULTIPLY", u, 60), vec.inputs[0])
    K(M("MULTIPLY", row, 7.3), vec.inputs[1])
    K(vec.outputs[0], nz.inputs["Vector"])
    nz.inputs["Scale"].default_value, nz.inputs["Detail"].default_value = 1, 0
    K(g.outputs["Position"], blk.inputs["Vector"])
    blk.inputs["Scale"].default_value, blk.inputs["Detail"].default_value = 5, 0
    line = M("MULTIPLY", M("GREATER_THAN", nz.outputs[0], .5), M("LESS_THAN", M("FRACT", v, 0), .5))
    K(M("ADD", M("MULTIPLY", M("MULTIPLY", line, M("GREATER_THAN", blk.outputs[0], .47)), 4.5), .3), b.inputs["Emission Strength"])


def main():
    import scene
    p = argparse.ArgumentParser()
    p.add_argument("tex")
    p.add_argument("out")
    p.add_argument("--room", required=True)
    p.add_argument("--view", type=int, default=1)
    p.add_argument("--w", type=int, default=1000)
    p.add_argument("--spp", type=int, default=12)
    a = p.parse_args()
    t0 = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    k = ROOMS[a.room]()
    scene.put(k.mesh(), T(), k.name)
    if a.room == "hangar":
        scene.put(scene.piece("fighter")[0], T(.4, 0, 1.95) @ R(0, 0, 90), "fighter")
        c = Kit("IS_Cradle")                                                            # what it stands on
        for x, y in ((-3.6, 0), (2.6, -1.9), (2.6, 1.9)):
            c.box((x, y, .12), (1.3, .9, .24), "IS_Steel", .05)
            c.cyl((x, y, .2), (x, y, 1.15), .13, "IS_Steel", 12)
            c.box((x, y, 1.2), (.9, .5, .14), "IS_Hazard", .03)
        scene.put(c.mesh(), T(), "cradle")
    scene.LIT.update({"IS_LitBig": ((1.0, .78, .5), 2.6), "IS_Lit": ((1.0, .62, .25), 4.0), "IS_Screen": ((.16, .55, .8), 1.6), "IS_Cyan": ((.25, .8, 1.0), 3.0)})
    scene.materials(a.tex)
    screens()
    for q, sx, sy, d, w, c in LAMPS:
        ld = bpy.data.lights.new("l", "AREA")
        ld.shape, ld.size, ld.size_y, ld.energy, ld.color = "RECTANGLE", sx, sy, w, c
        lo = bpy.data.objects.new("l", ld)
        lo.location, lo.rotation_euler = q, d.to_track_quat("-Z", "Y").to_euler()
        sc.collection.objects.link(lo)
    w = sc.world = bpy.data.worlds.new("w")
    w.use_nodes = True
    t = w.node_tree
    bg = t.nodes["Background"] if "Background" in t.nodes else t.nodes.new("ShaderNodeBackground")
    g, sx, rp = t.nodes.new("ShaderNodeTexCoord"), t.nodes.new("ShaderNodeSeparateXYZ"), t.nodes.new("ShaderNodeValToRGB")
    t.links.new(g.outputs["Generated"], sx.inputs[0])
    mr = t.nodes.new("ShaderNodeMath")
    mr.operation = "MULTIPLY_ADD"
    mr.inputs[1].default_value = mr.inputs[2].default_value = .5
    t.links.new(sx.outputs[2], mr.inputs[0])
    t.links.new(mr.outputs[0], rp.inputs[0])
    e = rp.color_ramp.elements                                                          # outside: planet below, its thin air, black sky
    e[0].position, e[0].color = .30, (.10, .22, .40, 1)
    e[1].position, e[1].color = .62, (.002, .003, .006, 1)
    for p_, c in ((.46, (.30, .42, .55, 1)), (.485, (.22, .5, .95, 1)), (.52, (.01, .03, .09, 1))):
        e.new(p_).color = c
    t.links.new(rp.outputs[0], bg.inputs[0])
    if not any(n.type == "OUTPUT_WORLD" for n in t.nodes):
        t.links.new(bg.outputs[0], t.nodes.new("ShaderNodeOutputWorld").inputs[0])
    eye, at, fov = VIEWS[a.room][a.view - 1]
    cd = bpy.data.cameras.new("c")
    co = bpy.data.objects.new("c", cd)
    sc.collection.objects.link(co)
    sc.camera = co
    co.location, co.rotation_euler, cd.angle, cd.clip_start = eye, (Vector(eye) - Vector(at)).to_track_quat("Z", "Y").to_euler(), math.radians(fov), .05
    r, c = sc.render, sc.cycles
    r.engine = "CYCLES"
    r.resolution_x, r.resolution_y = a.w, round(a.w * 9 / 16)
    c.device, c.samples, c.use_adaptive_sampling, c.use_light_tree = "CPU", a.spp, True, True
    c.max_bounces, c.diffuse_bounces, c.glossy_bounces, c.sample_clamp_indirect = 4, 3, 2, 4
    c.use_denoising, c.denoiser = True, "OPENIMAGEDENOISE"
    sc.view_settings.view_transform, sc.view_settings.look, sc.view_settings.exposure = "AgX", "AgX - Medium High Contrast", .6
    r.image_settings.file_format, r.filepath = "PNG", a.out
    print(a.room, "own triangles", k.tris(), "lamps", len(LAMPS), "built in", round(time.time() - t0), "s", flush=True)
    bpy.ops.render.render(write_still=True)
    print("done", a.out, round(time.time() - t0), "s", flush=True)


if __name__ == "__main__":
    main()
