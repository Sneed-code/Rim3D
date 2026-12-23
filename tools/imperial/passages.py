"""The ways between the imperial ship's rooms: straight runs, corners and crossings, the closed end, the doorway and its leaf.

A run starts at y = 0 and goes along +y, its middle at x = 0, z = 0 the deck: 3 m wide, 3.1 m high, eight sided. A doorway fills the
1 m between a passage and a room (y = 0 the passage's side, y = 1 the room's), 2 m wide and 2.3 m high. Metre cells, so what one
sees is what the game walks on (deck_plan.py puts them together).
"""
import math

import furniture as fur
import ornaments as orn
from islib import R, T, Kit, basis
from mathutils import Vector
from roomkit import DOOR_H, DOOR_W, ceiling, floor, lamp, wall
from ship import under

W, H, C = 1.5, 3.1, .75                                                                 # half width, height, the leaning shoulder
PIPES = ((.2, .07, "IS_Steel"), (.42, .045, "IS_Bronze"), (.58, .06, "IS_Dark"), (.76, .04, "IS_Steel"))


def grating(k, y0, y1):
    """Open grating down the middle with light under it."""
    n = max(1, round(y1 - y0))
    for i in range(n):
        y, d = y0 + (y1 - y0) * (i + .5) / n, (y1 - y0) / n
        k.box((0, y, .015), (.86, d - .06, .02), "IS_Dark", .005, .2)
        for j in range(9):
            k.box((-.36 + j * .09, y, .035), (.03, d - .08, .035), "IS_Steel", .004)
        if i % 2:
            k.box((0, y, .02), (.7, .05, .02), "IS_Lit", 0, .7)


def shoulder(k, s, y0, y1):
    """The leaning part between wall and ceiling on side s, pipes along it."""
    A = [Vector((s * W, y, H - C)) for y in (y0, y1)]
    B = [Vector((s * (W - C), y, H)) for y in (y0, y1)]
    Q = [A[0], A[1], B[1], B[0]] if s < 0 else [A[1], A[0], B[0], B[1]]
    under(k, Q)
    k.plates(Q, "IS_Grey", (.9, 1.8), t=(.03, .06), detail=.2, mats=[("IS_Dark", .3)])
    for t, r, m in PIPES:
        p = A[0].lerp(B[0], t) + Vector((-s, 0, -1)).normalized() * .14
        k.cyl(p, p + Vector((0, y1 - y0, 0)), r, m, 10, ch=0)


def arch(k, y):
    """One rib of the passage as an arch: x across, y up in its own frame."""
    with k.at(T(0, y, 0) @ R(90, 0, 0)):
        o, q = [(-W, 0), (-W, H - C), (-(W - C), H), (W - C, H), (W, H - C), (W, 0)], .24
        I = [(-W + q, 0), (-W + q, H - C - .1), (-(W - C) + .1, H - q), (W - C - .1, H - q), (W - q, H - C - .1), (W - q, 0)]
        for j in range(5):
            k.solid([(*p, z) for p in (o[j], o[j + 1], I[j + 1], I[j]) for z in (-.17, .17)], "IS_Dark", .03, .5)
            a, b = Vector(I[j]), Vector(I[j + 1])
            k.bar((*a, 0), (*b, 0), .16, .05, "IS_White" if j != 2 else "IS_Bronze", .015, (0, 0, 1))
            m = max(2, round((b - a).length / .3))
            o_ = Vector((-(b - a).y, (b - a).x)).normalized() * -.03
            for t in range(m):                                                          # bolts along the pale band
                p = a.lerp(b, (t + .5) / m)
                for e in (-.05, .05):
                    k.cyl((*p, e), (*(p + o_), e), .013, "IS_Steel", 6, ch=.004)
    for s in (-1, 1):
        k.box((s * (W - .14), y, .25), (.36, .44, .5), "IS_Bronze", .05)
        k.box((s * (W - .15), y, H - C - .05), (.38, .44, .3), "IS_Gold", .05)


def ceiling_lamp(k, y, watts=75):
    k.box((0, y, H - .02), (.7, 1.1, .1), "IS_Bronze", .03)
    k.box((0, y, H - .08), (.52, .92, .04), "IS_LitBig", .01, .95)
    for e in range(5):
        k.box((0, y - .36 + e * .18, H - .105), (.54, .018, .02), "IS_Steel", 0)
    lamp(k, (0, y, H - .14), .5, .9, (0, 0, -1), watts)


def fitting(k, n):
    """What hangs on one bay of wall, on z = 0 round x = 0, y up: a locker, a cloth or a switch panel with pipes."""
    if n == 0:
        with k.at(T(0, 1.5, 0)):
            k.box((0, 0, .01), (.86, 1.72, .06), "IS_Dark", .02)
            with k.at(T(0, 0, .02)):
                fur.locker(k)
        lamp(k, (0, 2.2, .42), .3, .3, (0, -.8, -1), 5)
    elif n == 1:
        with k.at(T(0, 2.12, 0)):
            fur.cloth_panel(k, .95, 1.75)
        lamp(k, (0, 2.3, .44), .5, .1, (0, -.9, -1), 5)
    else:
        k.box((-.35, 1.45, .12), (.5, .8, .24), "IS_Dark", .03)
        with k.at(T(-.35, 1.6, .24)):
            fur.display(k, .40, .32)
        for i in range(4):
            k.cyl((.05 + i * .13, .85, .06), (.05 + i * .13, 2.3, .06), .035, k.rng.choice(("IS_Steel", "IS_Bronze", "IS_Dark")), 8, ch=0)
        k.box((.25, 1.3, .06), (.62, .07, .12), "IS_Steel", .01)
        k.box((-.35, .4, .14), (.6, .55, .22), "IS_Grey", .03)
        for i in range(5):
            k.box((-.35, .24 + i * .08, .26), (.44, .025, .03), "IS_Steel", .005)


def run(name, L, doors=()):
    """A straight passage L long; doors: (side -1 or 1, how far along its middle is)."""
    k = Kit(name)
    k.fine = 2.6
    floor(k, [(-W, 0), (W, 0), (W, L), (-W, L)])
    grating(k, 0, L)
    for s in (-1, 1):
        a, b = ((s * W, 0), (s * W, L)) if s < 0 else ((s * W, L), (s * W, 0))
        wall(k, a, b, H - C, "IS_White", .8, size=(1.0, 1.9), doors=[y if s < 0 else L - y for q, y in doors if q == s])
        shoulder(k, s, 0, L)
    ceiling(k, [(-(W - C), 0), (W - C, 0), (W - C, L), (-(W - C), L)], H)
    at = [.17]                                                                          # ribs every 2 m, a pair of them beside each door
    for y in sorted({y for _, y in doors}) + [None]:
        to = L - .17 if y is None else y - DOOR_W / 2 - .62
        if to - at[-1] > .5:
            n, x = max(1, round((to - at[-1]) / 2)), at[-1]
            at += [x + (to - x) * (i + 1) / n for i in range(n)]
        if y is not None:
            at.append(y + DOOR_W / 2 + .62)
    for y in at:
        arch(k, y)
    for i, (a, b) in enumerate(zip(at, at[1:])):
        m = (a + b) / 2
        if b - a < 1.3:
            continue
        ceiling_lamp(k, m)
        for s in (-1, 1):
            if not any(q == s and abs(y - m) < 1.2 for q, y in doors):
                with k.at(basis((s * (W - .07), m, 0), (-s, 0, 0))):
                    fitting(k, (i + (s > 0) * 2) % 3)
    return k


def cross(name, shut=()):
    """A 3 m square where passages meet, its middle at (0, 0); shut: the sides that are walls ("x-", "x+", "y-", "y+")."""
    k = Kit(name)
    k.fine = 2.6
    floor(k, [(-W, -W), (W, -W), (W, W), (-W, W)], "IS_Deck", (1.0, 1.5))
    k.lathe([(.750, 0), (.750, .030), (.735, .036), (.720, .030), (.720, .010)], "IS_Bronze", 128, None, .5, False)
    with k.at(T(0, 0, .024)):                                                          # the emblem on its disc, let into the deck
        orn.orbit_star(k, .42, .050, "medal", 12000)
    ceiling(k, [(-W, -W), (W, -W), (W, W), (-W, W)], H)
    for side, a in (("y+", 0), ("x-", 90), ("y-", 180), ("x+", 270)):
        with k.at(R(0, 0, a)):                                                      # each side drawn as if it were the far one
            under(k, [(-W, W, H - .2), (W, W, H - .2), (W, W, H), (-W, W, H)])
            if side in shut:
                wall(k, (-W, W), (W, W), H, "IS_White", .8, size=(1.0, 1.9))
                with k.at(T(0, W - .07, 0) @ basis((0, 0, 0), (0, -1, 0))):
                    k.box((0, 1.55, .04), (1.5, 1.0, .1), "IS_Dark", .02)
                    with k.at(T(0, 1.55, .09)):
                        fur.display(k, 1.3, .82, "ship")
                    k.box((0, .55, .10), (1.3, .5, .2), "IS_Grey", .03)
                lamp(k, (0, W - .5, 2.3), 1.0, .1, (0, .9, -1), 9)
            else:                                                                   # what the passage's arch leaves open over the shoulders
                for s in (-1, 1):
                    k.solid([(s * x, y, z) for y in (W - .10, W) for x, z in ((W, H - C - .1), (W - C - .1, H), (W, H))], "IS_Grey", .02)
            k.box((0, W - .10, H - .10), (2 * W, .2, .2), "IS_Dark", .03)
            for s in (-1, 1):
                k.box((s * (W - .09), W - .09, H / 2), (.18, .18, H), "IS_Bronze", .03)
    k.cyl((0, 0, H + .1), (0, 0, H - .08), .62, "IS_Bronze", 32, ch=.03)
    k.cyl((0, 0, H - .08), (0, 0, H - .095), .50, "IS_LitBig", 32, ch=0)
    for i in range(4):
        with k.at(R(0, 0, 45 * i)):
            k.box((0, 0, H - .11), (1.02, .03, .04), "IS_Steel", .004)
    lamp(k, (0, 0, H - .16), .9, .9, (0, 0, -1), 110)
    return k


def end():
    """The closed end of a passage (its inner face at y = 0): bulkhead with a wheel, stripes, a lamp; a fire hose beside it."""
    k = Kit("IS_PassEnd")
    k.fine = 2.6
    P = [(-W, 0), (W, 0), (W, H - C), (W - C, H), (-(W - C), H), (-W, H - C)]
    k.solid([(x, y, z) for y in (.02, .20) for x, z in P], "IS_Dark", .02, .3)
    with k.at(basis((0, .02, 0), (0, -1, 0))):
        for x in (-1.02, 0, 1.02):
            fur.panel(k, x, 1.18, .98, 2.1, 0, "IS_White" if x else "IS_Grey", .05)
        fur.panel(k, 0, 2.66, 1.9, .56, 0, "IS_Grey", .05)
        k.box((0, .09, .08), (2 * W, .18, .16), "IS_Steel", .02)
        k.box((0, 2.30, .08), (2 * W, .09, .12), "IS_Gold", .02)
        k.cyl((0, 1.25, .05), (0, 1.25, .16), .10, "IS_Dark", 20, ch=.02)               # hand wheel of the hatch behind it
        k.tube([(.30 * math.cos(math.tau * i / 28), 1.25 + .30 * math.sin(math.tau * i / 28), .17) for i in range(29)], .022, "IS_Cloth", 8)
        for i in range(3):
            a = math.tau * i / 3 + .5
            k.bar((0, 1.25, .16), (.30 * math.cos(a), 1.25 + .30 * math.sin(a), .17), .035, .02, "IS_Steel", .004)
        for s in (-1, 1):
            k.box((s * .40, 1.25, .08), (.05, 1.7, .06), "IS_Bronze", .01)
        with k.at(T(1.0, 1.35, .05)):
            k.lathe([(.05, 0), (.05, .16), (.26, .16), (.27, .18), (.05, .18)], "IS_Bronze", 28, None, .5, False)
            k.tube([((.10 + .0052 * t) * math.cos(t * .45), (.10 + .0052 * t) * math.sin(t * .45), .10) for t in range(30)], .024, "IS_Cloth", 7)
        with k.at(T(-1.0, 1.55, .05)):
            fur.display(k, .5, .36, "hull")
        k.box((0, 2.30, .16), (1.2, .04, .03), "IS_Lit", 0, .85)
    lamp(k, (0, -.35, 2.26), 1.2, .1, (0, .6, -1), 10)
    return k


def doorway():
    """Fills the metre between a passage (y = 0) and a room (y = 1): deck, sides, lintel with the leaves' slot, a frame on both faces."""
    k = Kit("IS_Doorway")
    k.fine = 2.6
    w, h = DOOR_W / 2, DOOR_H
    k.plates([(-w, 0, -.02), (w, 0, -.02), (w, 1, -.02), (-w, 1, -.02)], "IS_Deck", (1.0, 1.0), t=(.02, .03), gap=.02, ch=.006, detail=0)
    under(k, [(-w - .36, -.12, -.05), (w + .36, -.12, -.05), (w + .36, 1.12, -.05), (-w - .36, 1.12, -.05)])      # out under the frames, no light through
    for s in (-1, 1):
        for a, b in ((-.04, .38), (.62, 1.04)):                                          # the side in two halves, the slot between them
            k.box((s * (w + .17), (a + b) / 2, h / 2), (.34, b - a, h), "IS_Dark", .015)
            k.box((s * (w + .005), (a + b) / 2, h / 2), (.03, b - a - .10, h - .3), "IS_Grey", .008)
            for z in (.35, 1.0, 1.65):
                with k.at(basis((s * (w - .010), (a + b) / 2, z), (-s, 0, 0))):
                    k.bolt(.016)
        k.box((s * (w + .20), .5, h / 2), (.20, .24, h), "IS_Steel", .01)                # guide rail at the bottom of the slot
        k.box((s * (w - .012), .44, 1.25), (.012, .02, 1.7), "IS_Lit", 0, .85)
    for a, b in ((-.04, .38), (.62, 1.04)):
        k.box((0, (a + b) / 2, h + .20), (2 * w + .68, b - a, .40), "IS_Dark", .015)
        k.box((0, (a + b) / 2, h - .004), (1.2, .10, .02), "IS_LitBig", 0, .9)
    lamp(k, (0, .2, h - .04), 1.2, .1, (0, 0, -1), 9)
    lamp(k, (0, .8, h - .04), 1.2, .1, (0, 0, -1), 9)
    for f in (basis((0, -.02, 0), (0, -1, 0)), basis((0, 1.02, 0), (0, 1, 0))):          # frame of each face: x along, y up, z out
        with k.at(f):
            for s in (-1, 1):
                k.box((s * (w + .11), h / 2, .07), (.22, h + .1, .24), "IS_Bronze", .035)
                k.box((s * (w + .11), h / 2, .195), (.07, h, .03), "IS_Gold", .01)
                k.box((s * (w + .31), h / 2, .05), (.18, h + .1, .16), "IS_Dark", .03)
                for i in range(6):
                    y = .2 + i * (h - .4) / 5
                    k.cyl((s * (w + .045), y, .18), (s * (w + .045), y, .20), .020, "IS_Steel", 8, ch=.005)
            with k.at(T(w + .31, h * .56, .13)):
                fur.display(k, .14, .22, "log", crop=(.2, .75))
            k.box((-w - .31, h * .54, .14), (.10, .16, .04), "IS_Steel", .008)           # the hand plate that opens it
            k.box((-w - .31, h * .54, .163), (.06, .10, .008), "IS_Cyan", .002)
            k.box((0, h + .13, .08), (2 * w + .62, .26, .26), "IS_Bronze", .04)
            with k.at(T(0, h + .13, .20)):
                orn.nameplate(k, 1.3, .17, 1)
            for s in (-1, 1):
                k.box((s * .86, h + .13, .215), (.16, .07, .02), "IS_Lit", .004, .9)
    return k


def sill():
    """What stays on the deck of a leaf's cell when the leaf is up: the steel strip it closes on, warning stripes either side."""
    k = Kit("IS_DoorSill")
    k.fine = 2.6
    k.box((0, 0, .008), (1.0, .16, .016), "IS_Steel", .003)
    for e in (-.14, .14):
        k.box((0, e, .010), (1.0, .06, .014), "IS_Hazard", 0)
    return k


def leaf():
    """One of a doorway's two leaves, a metre cell wide: hung in the game's own door, it goes up into the lintel. x across, front to -y."""
    k = Kit("IS_DoorLeaf")
    k.fine = 2.6
    h = DOOR_H
    k.box((0, 0, h / 2), (.99, .11, h), "IS_Dark", .012)
    for s in (-1, 1):
        with k.at(basis((0, s * .055, 0), (0, s, 0))):
            for y, t, m in ((.30, .46, "IS_Grey"), (1.02, .84, "IS_White"), (1.83, .66, "IS_White")):
                fur.panel(k, 0, y, .90, t, 0, m, .028)
            k.box((0, 1.02, .034), (.30, .52, .02), "IS_Dark", .012)
            k.box((0, 1.02, .048), (.20, .40, .012), "IS_Bronze", .006)
            for i in range(5):
                k.box((0, .88 + i * .07, .058), (.15, .016, .012), "IS_Steel", .003)
            for x in (-.40, .40):
                k.box((x, h / 2, .036), (.045, h - .12, .03), "IS_Steel", .008)
                for i in range(7):
                    with k.at(T(x, .2 + i * (h - .4) / 6, .050)):
                        k.bolt(.011)
            k.box((0, 1.47, .036), (.80, .035, .024), "IS_Gold", .006)
            k.box((0, .055, .03), (.96, .09, .05), "IS_Hazard", .010)
    return k


def corridor():
    """A length of passage by itself, 16 m with two doorways, to look at."""
    k = run("IS_Corridor", 16.0, ((-1, 5.0), (1, 9.0)))
    return k


def cradle():
    """What the fighter in the hangar stands on."""
    k = Kit("IS_Cradle")
    for x, y in ((-3.6, 0), (2.6, -1.9), (2.6, 1.9)):
        k.box((x, y, .12), (1.3, .9, .24), "IS_Steel", .05)
        k.cyl((x, y, .2), (x, y, 1.15), .13, "IS_Steel", 12)
        k.box((x, y, 1.2), (.9, .5, .14), "IS_Hazard", .03)
    return k


PIECES = {
    "IS_Cradle": cradle,
    "IS_PassExt": lambda: run("IS_PassExt", 12.0, ((1, 6.0),)),                          # from a crossing out to a room, closed by IS_PassEnd
    "IS_PassFore": lambda: run("IS_PassFore", 10.0, ((-1, 5.0), (1, 5.0))),               # bridge on one side, armoury on the other
    "IS_PassAft": lambda: run("IS_PassAft", 10.0, ((1, 5.0),)),                           # engine room
    "IS_PassSide": lambda: run("IS_PassSide", 13.0),
    "IS_PassHangar": lambda: run("IS_PassHangar", 13.0, ((1, 4.0),)),
    "IS_PassTee": lambda: cross("IS_PassTee", ("x+",)),
    "IS_PassCorner": lambda: cross("IS_PassCorner", ("x+", "y-")),
    "IS_PassEnd": end,
    "IS_Doorway": doorway,
    "IS_DoorSill": sill,
    "IS_DoorLeaf": leaf,
}
