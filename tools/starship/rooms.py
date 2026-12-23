"""The colony starship's inside, room by room, on three heights that rise towards the bow: hold and reactor, crew deck, bridge.

Everything stands in one frame, the ship's own (hull.py: x to port, y from the bow aft) with z from the hold's floor, so the
rooms need no placing. The furniture is the cruiser's kit (tools/imperial/) in the colony's own sheets, without its emblems.
"""
import contextlib
import math
import os
import sys

from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hull  # noqa: E402
from hull import CU, DARK, DECK, H, P, PALE, RAW, SC, STEEL, TEAL, VOID, R, S, T, basis  # noqa: E402

hull.KEEP |= {"IS_Cloth", "SS_Linen", "SS_Wool", "IS_Leather", "IS_Display", "IS_Plasma", "IS_JetRim"}
hull.SWAP |= {"IS_Floor": DECK, "IS_Hazard": SC, "IS_LeatherRed": "IS_Leather", "IS_Gold": STEEL, "IS_White": PALE, "IS_Grey": H}

import decks  # noqa: E402  (tools/imperial, on the path through hull)
import furniture as fur  # noqa: E402
import passages  # noqa: E402
import roomkit  # noqa: E402
from roomkit import COOL, lamp  # noqa: E402
import parts  # noqa: E402  (tools/starship)

CREW, BRIDGE = 3.4, 4.65                                                                # how high the decks lie over the hold's floor
VIOLET = (.42, .50, 1.0)
MIXED = [(RAW, .16), (PALE, .10), (P, .10), (STEEL, .06)]


def floor_z(y):
    """The floor's height at y, all along the ship."""
    if y >= 38:
        return 0.0
    if y >= 33:
        return CREW * (38 - y) / 5
    if y >= 13:
        return CREW
    if y >= 11:
        return CREW + (BRIDGE - CREW) * (13 - y) / 2
    return BRIDGE


def wall(k, a, b, h, mat=H, base=.9, z0=0.0, size=(1.3, 2.4), ribs=0.0, doors=()):
    """The lined wall, with what a working ship has on it: cables in saddles under the ceiling and boxes they run through, small
    parts above head height of the furniture, boot marks along the foot, hand marks at the doors, runs from the cornice."""
    roomkit.wall(k, a, b, h, mat, base, z0, size, ribs, doors)
    a, b = Vector((*a[:2], z0)), Vector((*b[:2], z0))
    d, L, g = (b - a).normalized(), (b - a).length, k.rng
    n = d.cross(Vector((0, 0, 1)))
    runs, x = [], 0.0
    for m in sorted(doors):
        runs.append((x, m - roomkit.DOOR_W / 2))
        x = m + roomkit.DOOR_W / 2
    runs.append((x, L))
    k.wall = True
    with k.at(basis(a, n)):
        top = h - .42
        lines = [(top - i * .055, g.uniform(.011, .021), g.choice(("SS_Rubber", "SS_Rubber", CU, STEEL, DARK))) for i in range(g.randint(2, 5))]
        if doors:                                                                         # over the doorway, never across it
            up = max(0.0, roomkit.DOOR_H + .04 + (len(lines) - 1) * .055 + .03 - top)
            top, lines = top + up, [(y + up, r, m) for y, r, m in lines]
        for y, r, m in lines:
            k.tube([(.05 + (L - .1) * i / 12, y + g.uniform(-.006, .006), .095) for i in range(13)], r, m, 7)
        for i in range(max(1, int(L / .8))):
            k.box((.4 + i * .8, top - (len(lines) - 1) * .0275, .085), (.03, len(lines) * .055 + .05, .05), STEEL, .006)
        for x0, x1 in runs:
            if x1 - x0 < .7:
                continue
            x = x0 + g.uniform(.35, .8)
            while x < x1 - .3:
                with k.at(T(x, g.uniform(1.62, max(1.63, h - .82)), .055)):
                    f = g.choices((parts.panel, parts.conduit, parts.sockets, parts.louvre, parts.mend, parts.exchanger, parts.fan), (22, 14, 14, 12, 8, 6, 5))[0]
                    f(k, mat, .5, .5) if f is parts.conduit else f(k, mat, .5)
                if g.random() < .5:                                                       # a feed down from the cables
                    k.tube([(x, top, .10), (x + .03, top - .12, .085), (x + .02, 1.95, .075)], .013, g.choice(("SS_Rubber", CU)), 6)
                    k.box((x, top, .10), (.13, .16, .08), DARK, .01)
                x += g.uniform(1.1, 2.3)
            for i in range(max(1, int((x1 - x0) / 1.1))):
                k.mark("scuffs", (x0 + .5 + i * 1.1 + g.uniform(-.2, .2), .22), (1.5, .75), g.uniform(.55, 1.0))
                if g.random() < .45:
                    k.mark(g.choice(("water", "rust", "oil_thin", "water")), (x0 + .4 + i * 1.1, h - .3), (g.uniform(.5, 1.0), g.uniform(.7, 1.5)), g.uniform(.5, .9), top=True)
        for m in doors:
            for s in (-1, 1):
                k.mark("scuffs", (m + s * (roomkit.DOOR_W / 2 + .2), 1.15), (.6, .9), .8)


def tread(k, x0, y0, x1, y1, z=0.0, much=1.0):
    """The floor where it is walked on: bright scratches and dirt down the middle, spots of oil and spilt drink here and there."""
    g = k.rng
    with k.at(T(0, 0, z)):
        n = max(2, int((x1 - x0) * (y1 - y0) / 4.5 * much))
        for i in range(n):
            x, y = (x0 + x1) / 2 + g.gauss(0, .22) * (x1 - x0), (y0 + y1) / 2 + g.gauss(0, .30) * (y1 - y0)
            f = g.choices(("scuffs", "mud", "grease", "oil"), (10, 4, 4, 1))[0]
            q = g.uniform(1.0, 2.2) if f != "oil" else .9
            k.mark(f, (x, y), (q, q), g.uniform(.35, .75) if f == "mud" else g.uniform(.6, 1.0), turn=g.uniform(0, 360) if f != "mud" else 0.0, depth=.08)


def rect(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def lay(k, x0, y0, x1, y1, z=0.0, mat=DECK):
    with k.at(T(0, 0, z)):
        roomkit.floor(k, rect(x0, y0, x1, y1), mat, (1.0, 2.0), [(DARK, .12), (RAW, .10)])
    tread(k, x0, y0, x1, y1, z)


def roof(k, x0, y0, x1, y1, z):
    with k.at(T(0, 0, z)):
        roomkit.ceiling(k, rect(x0, y0, x1, y1), 0, DARK)


def lined(k, x0, y0, x1, y1, h, z=0.0, doors=(), mat=H, skip=()):
    """Four walls round a room; doors: (side "x-", "x+", "y-", "y+", where along it in the ship's metres)."""
    for side, a, b in (("x-", (x0, y0), (x0, y1)), ("y+", (x0, y1), (x1, y1)), ("x+", (x1, y1), (x1, y0)), ("y-", (x1, y0), (x0, y0))):
        if side in skip:
            continue
        way = [abs(c - (a[1] if side[0] == "x" else a[0])) for s, c in doors if s == side]
        wall(k, a, b, h, mat, .8, z0=z, size=(1.1, 1.9), doors=way)
    seal(k, x0, y0, x1, y1, z, h)


def seal(k, x0, y0, x1, y1, z, h):
    """Dark strips over the seams of walls with ceiling and floor, so that nothing outside shines through."""
    for lo, hi in ((z + h - .04, z + h + .22), (z - .25, z - .035)):
        P_ = [(x0 - .02, y0 - .02), (x1 + .02, y0 - .02), (x1 + .02, y1 + .02), (x0 - .02, y1 + .02)]
        for a, b in zip(P_, P_[1:] + P_[:1]):
            k.add([(*a, lo), (*b, lo), (*b, hi), (*a, hi)], [(0, 1, 2, 3), (3, 2, 1, 0)], DARK, .3)



def ribs(k, x0, x1, ys, h, z=0.0):
    """The hull's own frames showing: an upright at each side, a beam overhead, bolted knees, with pipes along the top."""
    for y in ys:
        for s, x in ((1, x0), (-1, x1)):
            k.box((x + s * .09, y, z + h / 2), (.18, .22, h), RAW, .02)
            k.solid([(x + s * a, y + e * .08, z + c) for e in (-1, 1) for a, c in ((.1, h - .2), (.1, h - .8), (.2, h - .8), (.72, h - .2))], STEEL, .015)
            for q in (.35, .5, .65):
                for e in (-.115, .115):
                    k.cyl((x + s * q * .8, y + e, z + h - .3 - q * .15), (x + s * q * .8, y + e * 1.12, z + h - .3 - q * .15), .018, STEEL, 6, ch=.003)
        k.bar((x0, y, z + h - .12), (x1, y, z + h - .12), .22, .22, RAW, .02)
    a, b = min(ys), max(ys)
    for s, x in ((1, x0), (-1, x1)):
        for j, (r, m) in enumerate(((.05, STEEL), (.032, CU), (.06, DARK), (.024, RAW))):
            k.cyl((x + s * (.30 + j * .13), a, z + h - .30), (x + s * (.30 + j * .13), b, z + h - .30), r, m, 9, ch=0)


def light(k, x, y, z, L=1.2, watts=90, along=True):
    with k.at(T(0, 0, z)):
        decks.strip(k, (x, y, -.05), L, watts * 1.35, along)


def fix(k, x, y, z, face, f, *a):
    """Something made to hang on z = 0 with y up, on a wall that faces `face`."""
    with k.at(basis((x, y, z), face)):
        f(k, *a)


def board(k, w=1.5, h=1.0):
    """A fuse board somebody made: open box, rows of breakers, loose looms, one cover off."""
    k.box((0, 0, .06), (w, h, .12), DARK, .02)
    k.ring([(-w / 2, -h / 2, .12), (w / 2, -h / 2, .12), (w / 2, h / 2, .12), (-w / 2, h / 2, .12)], .05, .03, RAW, .008)
    n = int(w / .13)
    for j in range(3):
        for i in range(n):
            x, y = -w / 2 + .12 + i * (w - .2) / n, -h * .3 + j * h * .3
            k.box((x, y, .15), (.07, .14, .06), PALE if k.rng.random() < .7 else STEEL, .006)
            k.box((x, y + k.rng.choice((-.02, .02)), .19), (.025, .05, .03), P if k.rng.random() < .2 else DARK, .003)
        k.tube([(-w / 2 + .05, -h * .3 + j * h * .3 + .11, .15), (0, -h * .3 + j * h * .3 + .125, .17), (w / 2 - .05, -h * .3 + j * h * .3 + .11, .15)], .016, "IS_Cloth" if j == 1 else CU, 6)
    for i in range(4):
        x = -w / 2 + .15 + i * .11
        k.tube([(x, h / 2, .08), (x + .02, h / 2 + .3, .07), (x, h / 2 + .7, .06)], .018, (CU, DARK, P, STEEL)[i], 6)


def load(k, x, y, a, b, c, mat, turn=0.0, z=0.0):
    """A crate with corner irons, a lid and two straps."""
    with k.at(T(x, y, z) @ R(0, 0, turn)):
        k.box((0, 0, c / 2 + .05), (a, b, c), mat, .03)
        k.box((0, 0, c + .04), (a + .05, b + .05, .07), STEEL, .015)
        for s in (-.42, .42):
            k.box((s * a, 0, .04), (.12, b, .08), DARK, .01)
            k.box((s * a * .75, 0, c / 2 + .06), (.06, b + .05, c + .08), DARK, .006)
        for s in (-1, 1):
            k.box((s * (a / 2 + .02), 0, c * .62), (.04, .26, .07), STEEL, .01)
            for e in (-1, 1):
                k.box((s * (a / 2 - .03), e * (b / 2 - .03), c / 2 + .05), (.10, .10, c + .01), RAW, .01)


# ---------------------------------------------------------------- hold

def hold():
    """12 x 7 m, 4.6 m high: the ramp's flap at the stern, room for a car on the deck between lashing rails, cargo down one side."""
    k = hull.Kit("SS_InHold")
    k.fine = 1.6
    x0, y0, x1, y1, h = -3.5, 52, 3.5, 64, 4.6
    lay(k, x0, y0, x1, y1)
    roof(k, x0, y0, x1, y1, h)
    lined(k, x0, y0, x1, y1, h, doors=(("y-", 0),), skip=("y+",))
    ribs(k, x0, x1, (52.3, 55, 57.7, 60.4, 63.2), h)
    # the ramp, up: a ribbed flap with its rams and lock pins
    k.plates([(x0, 63.95, 0), (x1, 63.95, 0), (x1, 63.95, h), (x0, 63.95, h)], DARK, (1.4, 2.4), t=(.03, .06), detail=.2)
    for i in range(7):
        k.box((0, 63.85, .45 + i * .62), (6.1, .16, .20), RAW if i % 2 else STEEL, .03)
    for s in (-1, 1):
        k.box((s * 3.1, 63.75, h / 2), (.34, .4, h), P, .05)
        k.cyl((s * 2.75, 63.6, .2), (s * 2.75, 63.6, 2.5), .11, DARK, 16)
        k.cyl((s * 2.75, 63.6, 2.5), (s * 2.75, 63.6, 4.2), .065, STEEL, 16)
        for z in (.8, 2.2, 3.6):
            k.cyl((s * 2.98, 63.7, z), (s * 2.55, 63.7, z), .07, STEEL, 12)
    # lashing rails, rings, a winch
    for x in (-1.25, 1.25):
        k.box((x, 58.4, .012), (.16, 10.6, .03), STEEL, .006)
        for i in range(9):
            k.ring([(x - .05, 53.8 + i * 1.15, .035), (x + .05, 53.8 + i * 1.15, .035), (x + .05, 53.95 + i * 1.15, .035), (x - .05, 53.95 + i * 1.15, .035)], .015, .02, CU, .004)
    with k.at(T(2.9, 53.2, 0)):
        k.box((0, 0, .3), (.8, .7, .6), P, .04)
        k.cyl((-.3, 0, .75), (.3, 0, .75), .22, STEEL, 20)
        for q in range(8):
            k.cyl((-.24 + q * .066, 0, .75), (-.2 + q * .066, 0, .75), .25, CU, 18, ch=.01)
    # cargo: down the starboard side, held by a net rail
    for x, y, a, b, c, m, t in ((-2.7, 54.6, 1.1, 1.5, 1.1, P, 2), (-2.75, 56.4, 1.0, 1.4, .8, TEAL, -3), (-2.72, 58.5, 1.1, 1.8, 1.3, H, 1), (-2.7, 60.6, 1.0, 1.3, 1.0, PALE, 4)):
        load(k, x, y, a, b, c, m, t)
    load(k, -2.75, 56.4, .8, .9, .6, RAW, 8, .92)
    load(k, -2.65, 54.6, .9, .8, .55, H, -6, 1.22)
    for z in (.95, 1.75):
        k.bar((-2.0, 53.7, z), (-2.0, 61.5, z), .05, .05, STEEL, .008)
    for y in (53.7, 56.3, 58.9, 61.5):
        k.bar((-2.0, y, 0), (-2.0, y, 1.8), .06, .06, STEEL, .008)
    for i, y in enumerate((55.4, 58.0, 60.8)):                                          # bottles and drums on the port wall
        for j in range(3 if i != 1 else 0):
            k.lathe([(.001, 0), (.17, 0), (.18, .04), (.18, 1.15), (.15, 1.28), (.05, 1.36), (.05, 1.46), (.001, 1.47)], (PALE, P, TEAL)[(i + j) % 3], 18, T(3.02, y - .42 + j * .42, .02), None, False)
        if i != 1:
            k.box((3.05, y, .9), (.46, 1.4, .06), DARK, .01)
    fix(k, 3.38, 58.0, 1.6, (-1, 0, 0), board, 1.7, 1.1)
    fix(k, -3.38, 62.3, 1.55, (1, 0, 0), fur.locker)
    # crane rail under the roof
    k.bar((.9, 52.4, h - .42), (.9, 63.4, h - .42), .18, .30, P, .02)
    k.box((.9, 57.2, h - .72), (.5, .7, .34), DARK, .03)
    k.cyl((.9, 57.2, h - .9), (.9, 57.2, 2.6), .012, STEEL, 6, ch=0)
    k.box((.9, 57.2, 2.5), (.12, .16, .24), P, .02)
    for y in (53.7, 56.4, 59.1, 61.8):
        light(k, -1.2, y, h - .28, 1.3, 170)
        light(k, 2.3, y, h - .28, 1.0, 90)
    return k


# ---------------------------------------------------------------- reactor and drive

def reactor():
    """11 x 9 m: the reactor in its magnets in the middle, the Threshold drive's three wound hoops round the room, consoles."""
    k = hull.Kit("SS_InReactor")
    k.fine = 1.6
    x0, y0, x1, y1, h = -4.5, 40, 4.5, 51, 4.6
    lay(k, x0, y0, x1, y1)
    roof(k, x0, y0, x1, y1, h)
    lined(k, x0, y0, x1, y1, h, doors=(("y-", 0), ("y+", 0)))
    with k.at(T(0, 45.5, 0)):
        k.lathe([(1.95, 0), (1.95, .16), (1.75, .24), (1.55, .55), (1.2, .7), (1.05, .95)], RAW, 40, None, .40, False)
        k.lathe([(1.05, 3.6), (1.3, 3.8), (1.6, 4.1), (1.7, h)], P, 40, None, .34, False)
        for r, z in ((1.98, .08), (1.30, .66), (1.33, 3.82), (1.63, 4.12)):                   # clamped bands round foot and head
            k.lathe([(r - .06, z - .06), (r, z - .05), (r, z + .05), (r - .06, z + .06)], STEEL, 40, None, .5, False)
            for i in range(20):
                a = math.tau * i / 20
                k.cyl((r * math.cos(a), r * math.sin(a), z), ((r + .035) * math.cos(a), (r + .035) * math.sin(a), z), .026, CU, 6, ch=.004)
        g = k.rng                                                                         # the burning gas: a thin white-hot thread, and many fine strands twisting round it
        waist = lambda z: .30 + .13 * math.sin((z - .95) * 6.8 - 1.2)                      # pinched where the magnets hold it
        k.lathe([(.045 + .10 * waist(z) + .012 * math.sin(z * 23), z) for z in [.95 + 2.65 * i / 36 for i in range(37)]], "IS_JetRim", 12, None, .5, False)
        for i in range(64):
            a, twist, far, w1, w2 = g.uniform(0, math.tau), g.choice((-1, 1, 1)) * g.uniform(.8, 2.6), g.uniform(.45, 1.35), g.uniform(4, 11), g.uniform(0, 6)
            run = []
            for t in range(41):
                z = .95 + 2.65 * t / 40
                r = waist(z) * far * (1 + .22 * math.sin(z * w1 + w2) + .07 * math.sin(z * 19 + w2 * 3))
                b = a + twist * (z - .95) + .30 * math.sin(z * w1 * .6 + w2)
                run.append((r * math.cos(b), r * math.sin(b), z))
            k.tube(run, g.choice((.004, .006, .006, .009, .013)), "IS_JetRim" if g.random() < .3 else "IS_Plasma", 5)
        for i in range(10):
            a = math.tau * i / 10
            k.bar((.95 * math.cos(a), .95 * math.sin(a), .9), (.95 * math.cos(a), .95 * math.sin(a), 3.65), .09, .07, STEEL, .012, (math.cos(a), math.sin(a), 0))
        for z in (1.35, 2.28, 3.2):
            decks.coil(k, .98, z)
        for i in range(12):
            a = math.tau * i / 12
            with k.at(R(0, 0, math.degrees(a))):
                k.solid([(x, y, z) for y in (-.09, .09) for x, z in ((1.5, .2), (1.9, .16), (1.9, .3), (1.5, .75), (1.2, .75))], RAW if i % 3 else P, .02)
                fur.hose(k, [(1.1, .2, .75), (1.4, .22, .85), (1.8, .26, .5), (2.15, .28, .06), (2.35, .3, .05)], .045 if i % 2 else .03, DARK, 8, 14, 6)
        for i in range(6):
            a = math.tau * (i + .5) / 6
            lamp(k, (1.15 * math.cos(a), 1.15 * math.sin(a), 2.3), .6, 1.6, (math.cos(a), math.sin(a), -.1), 95, (.45, .66, 1.0))
    # the drive's hoops: square ribs wound with voidstone wire, shining between the windings
    for n, y in enumerate((41.9, 45.5, 49.1)):
        w, t = 4.22, 4.32
        run = [(-w, .1), (-w, 3.3), (-w + 1.0, t), (w - 1.0, t), (w, 3.3), (w, .1)]
        for (a, b), (c, d) in zip(run, run[1:]):
            A, B = Vector((a, y, b)), Vector((c, y, d))
            L = (B - A).length
            k.bar(A, B, .52, .34, DARK, .04, (0, 1, 0))
            k.bar(A, B, .30, .42, VOID, .01, (0, 1, 0))
            e = (B - A) / L
            m = int(L / .26)
            for i in range(m):
                c0 = A + e * (L * (i + .5) / m)
                k.bar(c0 - e * .055, c0 + e * .055, .60, .47, (CU, CU, RAW)[i % 3], .015, (0, 1, 0))
            q = A.lerp(B, .5)
            inward = (Vector((0, y, 2.2)) - q).normalized()
            k.box(q + inward * .25, (.10, .30, .5) if abs(e.z) > .8 else (.5, .30, .10), "IS_Void", .01, .9)
            lamp(k, q + inward * .45, .5, .3, inward, 26, VIOLET)
    for y in (43.7, 47.3):                                                              # feed lines between the hoops
        for s in (-1, 1):
            for z in (.7, 1.0, 1.3):
                k.cyl((s * 4.3, y - 1.6, z), (s * 4.3, y + 1.6, z), .07, (CU, STEEL, DARK)[int(z * 10) % 3], 12, ch=0)
    for s, y, shows in ((1, 43.7, ("reactor", "waves")), (-1, 43.7, ("hull", "alarm")), (1, 47.3, ("log", "reactor"))):
        with k.at(T(s * 3.75, y, 0) @ R(0, 0, -90 * s)):
            rack(k, shows, 1.08, 2.3)
    fix(k, -4.36, 47.4, 1.5, (1, 0, 0), board, 1.5, 1.0)
    with k.at(T(-3.4, 50.2, 0) @ R(0, 0, 100)):
        decks.toolcart(k)
    for y in (41.0, 43.7, 47.3, 50.0):
        for s in (-1, 1):
            light(k, s * 2.9, y, h - .12, 1.1, 115)
    return k


# ---------------------------------------------------------------- stairs

def treads(k, y0, y1, z0, z1, w):
    n = max(3, round(abs(z1 - z0) / .19))
    for i in range(n):
        y, z = y0 + (y1 - y0) * (i + .5) / n, z0 + (z1 - z0) * (i + .5) / n
        k.box((0, y, z), (w, abs(y1 - y0) / n + .05, .05), DECK, .008)
        k.box((0, y + abs(y1 - y0) / n / 2, z - .01), (w, .025, .065), RAW, .004)
        k.box((0, y - abs(y1 - y0) / n / 2, z + .09), (w - .1, .015, .17), DARK, 0)
        run = abs(y1 - y0) / n
        for j in (-1, 0, 1):                                                              # grip strips, the middle one worn through to the steel
            k.box((j * w * .31, y + run * .18, z + .027), (w * .27, .05, .006), "SS_Rubber" if j or i % 3 else RAW, .002)
            k.box((j * w * .33, y - run / 2 + .010, z + .10), (w * .24, .008, .10), DARK, .003)
        for x in (-w / 2 + .12, w / 2 - .12):
            k.cyl((x, y + run * .1, z + .02), (x, y + run * .1, z + .034), .016, STEEL, 6, ch=.003)
        with k.at(T(k.rng.gauss(0, w * .12), y, z + .032)):
            k.mark(k.rng.choice(("scuffs", "scuffs", "mud")), (0, 0), (1.1, run * .95), .8, turn=0.0, depth=.04)
    lo = min(z0, z1) - .25                                                              # closed underneath and in front, or light comes up through it
    k.add([(-1.7, y0 + .3, lo), (1.7, y0 + .3, lo), (1.7, y1 - .2, lo), (-1.7, y1 - .2, lo)], [(0, 1, 2, 3)], DARK, .3)
    for x in (-1.62, 1.62):
        k.add([(x, y0 + .3, lo), (x, y1 - .2, lo), (x, y1 - .2, max(z0, z1) + .1), (x, y0 + .3, max(z0, z1) + .1)], [(0, 1, 2, 3)], DARK, .3)
    k.box((0, y0 + .02, z0 - .02), (3.2, .10, .06), STEEL, .01)
    for s in (-1, 1):
        k.bar((s * w / 2, y0 + .1, z0 - .06), (s * w / 2, y1 - .1, z1 - .06), .07, .30, P, .012)
        k.bar((s * (w / 2 + .06), y0, z0 + .95), (s * (w / 2 + .06), y1, z1 + .95), .05, .05, STEEL, .01)
        for i in range(5):
            f = i / 4
            y, z = y0 + (y1 - y0) * f, z0 + (z1 - z0) * f
            k.bar((s * (w / 2 + .06), y, z - .05), (s * (w / 2 + .06), y, z + .95), .04, .04, STEEL, .006)


def stairs():
    """From the reactor up to the crew deck: 5 m of open steps between pipes and cable trays, a landing at the foot."""
    k = hull.Kit("SS_InStairs")
    k.fine = 1.6
    h = CREW + 2.75
    lay(k, -1.5, 37.9, 1.5, 39)
    roof(k, -1.5, 33, 1.5, 39, h)
    for a, b in (((-1.5, 33), (-1.5, 39)), ((1.5, 39), (1.5, 33))):
        wall(k, a, b, h, H, .8, size=(1.1, 1.9))
    wall(k, (-1.5, 39), (1.5, 39), h, H, .8, size=(1.1, 1.9), doors=(1.5,))
    treads(k, 38, 33, 0, CREW, 2.6)
    for s in (-1, 1):
        for j, (r, m) in enumerate(((.05, STEEL), (.035, CU), (.05, P), (.028, DARK))):
            k.tube([(s * (1.38 - j * .02), 38.9, 1.7 + j * .16), (s * (1.38 - j * .02), 38.3, 1.8 + j * .16), (s * (1.38 - j * .02), 33.8, CREW + 1.5 + j * .16), (s * (1.38 - j * .02), 33.1, CREW + 1.6 + j * .16)], r, m, 9)
        lamp(k, (s * 1.25, 36, 3.0), .1, 1.4, (-s, 0, -.3), 22)
        a, b = Vector((s * 1.42, 37.5, 1.48)), Vector((s * 1.42, 34.5, 3.52))              # five caged tubes up the slope, a cable from each to the next
        e, side = (b - a).normalized(), Vector((-s, 0, 0))
        for i in range(5):
            p, q = a.lerp(b, (i + .12) / 5), a.lerp(b, (i + .88) / 5)
            k.bar(p, q, .025, .13, DARK, .006, side)
            k.tube([p + side * .045 + e * .05, q + side * .045 - e * .05], .020, "IS_Lit", 8)
            for c in (p + e * .03, q - e * .03):
                k.bar(c - e * .04 + side * .03, c + e * .04 + side * .03, .07, .10, RAW, .012, side)
            for n in range(5):
                c, u = p.lerp(q, (n + 1) / 6), e.cross(side)
                k.tube([c + u * .062, c + u * .055 + side * .06, c + side * .085, c - u * .055 + side * .06, c - u * .062], .0045, STEEL, 5)
            if i:
                k.tube([a.lerp(b, (i - .12) / 5) + side * .02, a.lerp(b, i / 5) + side * .03 - Vector((0, 0, .03)), p + side * .02], .009, "SS_Rubber", 6)
    for y in (34.4, 37.0):
        light(k, 0, y, h - .06, 1.1, 90)
    return k


def steps():
    """Seven steps from the crew deck up to the bridge."""
    k = hull.Kit("SS_InSteps")
    k.fine = 1.6
    for a, b in (((-1.5, 11), (-1.5, 13)), ((1.5, 13), (1.5, 11))):
        wall(k, a, b, BRIDGE + 2.5 - CREW, H, .8, z0=CREW - .3, size=(1.1, 1.9))
    roof(k, -1.5, 11, 1.5, 13, BRIDGE + 2.2)
    lo, hi = CREW + HC - .06, BRIDGE + 2.3                                              # the step in the ceiling, where the passage ends
    k.box((0, 13.08, (lo + hi) / 2), (3.2, .10, hi - lo), DARK, .01, .3)
    k.plates([(-1.5, 13.02, lo), (1.5, 13.02, lo), (1.5, 13.02, hi), (-1.5, 13.02, hi)], H, (.9, .8), t=(.02, .05), detail=.3, mats=MIXED)
    k.bar((-1.5, 12.98, lo + .05), (1.5, 12.98, lo + .05), .10, .10, RAW, .012)
    treads(k, 13, 11, CREW, BRIDGE, 2.6)
    light(k, 0, 12, BRIDGE + 2.12, .8, 45)
    return k


# ---------------------------------------------------------------- crew deck

HC = 2.7                                                                                # how high the crew deck is
DOORS = [(1.5, 27, 1), (1.5, 17, 1), (-1.5, 28, -1), (-1.5, 18, -1)]                    # x of the passage's wall, y of the middle, side


def crew():
    """The crew deck's passage, 3 m wide, 20 m long, with a door to each room."""
    k = hull.Kit("SS_InPassage")
    k.fine = 1.7
    z = CREW
    lay(k, -1.5, 13, 1.5, 33, z)
    roof(k, -1.5, 13, 1.5, 33, z + HC)
    wall(k, (-1.5, 13), (-1.5, 33), HC, H, .8, z0=z, size=(1.1, 1.9), doors=[y - 13 for x, y, _ in DOORS if x < 0])
    wall(k, (1.5, 33), (1.5, 13), HC, H, .8, z0=z, size=(1.1, 1.9), doors=[33 - y for x, y, _ in DOORS if x > 0])
    seal(k, -1.5, 13, 1.5, 33, z, HC)
    k.box((0, 23, z + .012), (1.0, 19.6, .02), STEEL, .004)                              # grating down the middle
    for i in range(98):
        k.box((0, 13.3 + i * .2, z + .024), (.92, .05, .02), DARK, 0)
    ribs(k, -1.5, 1.5, (13.2, 15.3, 19.6, 22.0, 24.5, 30.0, 32.8), HC, z)
    for y in (14.3, 17.5, 20.8, 23.2, 27.5, 31.4):
        light(k, 0, y, z + HC - .04, 1.0, 120)
    fix(k, 1.38, 22.6, z + 1.45, (-1, 0, 0), board, 1.3, .9)
    fix(k, -1.38, 24.0, z + 1.45, (1, 0, 0), fur.locker)
    fix(k, 1.38, 30.6, z + 1.45, (-1, 0, 0), fur.locker)
    for y, s in ((20.4, -1), (31.4, -1)):
        with k.at(basis((s * 1.36, y, z + 1.5), (-s, 0, 0))):
            fur.display(k, .46, .32, "log" if y > 25 else "hull")
            for i in range(4):
                k.cyl((-.5 + i * .09, -1.4, .06), (-.5 + i * .09, 1.0, .06), .025, (CU, STEEL, DARK, P)[i], 8, ch=0)
    return k


def shell(k, x0, y0, x1, y1, door):
    """A room beside the passage: walls, deck, the hull's slope over the outer side, and windows."""
    z, s = CREW, 1 if x0 > 0 else -1
    out = x1 if s > 0 else x0
    lay(k, x0, y0, x1, y1, z)
    roof(k, x0, y0, x1, y1, z + HC)
    lined(k, x0, y0, x1, y1, HC, z, doors=(("x-" if s > 0 else "x+", door),))
    P_ = [(out, y0, z + 1.75), (out, y1, z + 1.75), (out - s * .85, y1, z + HC), (out - s * .85, y0, z + HC)]
    k.plates(P_ if s < 0 else P_[::-1], H, (1.0, 1.8), t=(.03, .06), detail=.2, mats=MIXED)
    n = max(2, round((y1 - y0) / 2.4))
    for i in range(n + 1):
        y = min(y1 - .12, max(y0 + .12, y0 + (y1 - y0) * i / n))
        k.bar((out - s * .06, y, z + 1.72), (out - s * .92, y, z + HC - .06), .18, .16, RAW, .02, (0, 1, 0))
        k.box((out - s * .08, y, z + .9), (.16, .18, 1.8), RAW, .02)
    return z, s, out


USED = []                                                                               # furniture one can use: what the game puts there (deck_plan.py)


@contextlib.contextmanager
def use(k, name, x, y, size=(1, 1), face="South", inside=False):
    """The model made in here is that thing of the game (data/defs/Things/StarshipDeck.json): the middle of its cells, how many of
    them across and along the ship, and which way it faces on the map. `inside`: people get into its cells, so its shape is the
    thing's own and not the ship's."""
    a = len(k.v)
    yield
    USED.append(dict(name=name, at=(x, y), size=size, face=face, kit=k.name, own=(a, len(k.v)) if inside else None))


def port_hole(k, out, s, y, z):
    """A window in the hull's side, looked at from inside: deep frame, thick pane, a shutter half down."""
    with k.at(basis((out - s * .07, y, z + 1.38), (-s, 0, 0))):
        k.box((0, 0, 0), (1.0, .60, .06), DARK, .02)
        k.box((0, 0, .02), (.80, .40, .03), "IS_Glass", 0)
        k.ring([(-.44, -.24, .03), (.44, -.24, .03), (.44, .24, .03), (-.44, .24, .03)], .08, .07, STEEL, .015)
        for x in (-.44, .44):
            for y_ in (-.24, .24):
                k.cyl((x, y_, .09), (x, y_, .115), .026, CU, 8, ch=.004)


def casket(k, n):
    """A cryosleep casket leaning in its rack, foot at the origin, front to -y, 0.9 wide: shell, thick window, frost pipes, a lamp."""
    with k.at(T(0, .30, .12) @ R(-9, 0, 0)):
        k.solid([(x, y, z) for x, y, z in ((-.40, 0, .1), (.40, 0, .1), (.42, .52, 0), (-.42, .52, 0), (-.36, -.04, 1.05), (.36, -.04, 1.05), (-.42, .52, 2.02), (.42, .52, 2.02), (-.28, .02, 1.98), (.28, .02, 1.98))],
                (PALE, H, PALE, RAW)[n % 4], .05)
        k.box((0, -.03, 1.36), (.50, .10, .78), DARK, .04)
        k.box((0, -.085, 1.36), (.40, .02, .66), "IS_Glass", .01)
        k.box((0, -.055, 1.36), (.38, .01, .64), "IS_Screen", 0, .22)
        k.ring([(-.25, -.09, .98), (.25, -.09, .98), (.25, -.09, 1.74), (-.25, -.09, 1.74)], .06, .05, STEEL, .015)
        for s in (-1, 1):
            for z in (1.05, 1.67):
                k.cyl((s * .30, -.10, z), (s * .30, -.04, z), .035, CU, 10, ch=.006)
            k.tube([(s * .36, .05, .2), (s * .42, .0, .6), (s * .42, .03, 1.4), (s * .36, .2, 1.95)], .026, STEEL, 8)
        k.box((0, -.04, .62), (.34, .06, .22), DARK, .012)
        k.box((-.08, -.074, .64), (.12, .01, .08), "IS_Screen", 0, .8)
        k.box((.09, -.074, .64), (.03, .01, .03), "IS_Lit", 0, .9)
        k.box((0, -.02, .28), (.52, .05, .26), P if n % 5 == 0 else STEEL, .012)
    k.box((0, .42, .07), (.90, .8, .14), DARK, .02)
    fur.hose(k, [(.2, .7, 2.0), (.22, .72, 2.2), (.25, .74, 2.45)], .05, DARK, 8, 8, 5)


def cryo():
    """The cryo bay: twenty caskets in two rows, coolant along the roof, a tank and a desk."""
    k = hull.Kit("SS_InCryo")
    k.fine = 1.7
    x0, y0, x1, y1 = 2.5, 21, 6.5, 33
    z, s, out = shell(k, x0, y0, x1, y1, 27)
    n = 0
    for i in range(12):
        with use(k, "SS_CryoCasket", 6, y0 + .5 + i), k.at(T(out - 1.05, y0 + .5 + i * 1.0, z) @ R(0, 0, -90)):
            casket(k, n)
        n += 1
    for y in (21.5, 22.5, 23.5, 24.5, 29.5, 30.5, 31.5, 32.5):
        with use(k, "SS_CryoCasket", 3, y), k.at(T(x0 + .95, y, z) @ R(0, 0, 90)):
            casket(k, n)
        n += 1
    for x, r, m in ((3.9, .09, PALE), (4.2, .06, CU), (4.95, .09, STEEL)):
        k.cyl((x, y0 + .1, z + HC - .28), (x, y1 - .1, z + HC - .28), r, m, 14, ch=0)
        for i in range(6):
            k.cyl((x, y0 + 1 + i * 2, z + HC - .28), (x, y0 + 1.1 + i * 2, z + HC - .28), r + .03, DARK, 14, ch=.006)
    for y in (22.2, 24.9, 27.6, 30.3, 32.4):
        light(k, 4.55, y, z + HC - .10, 1.0, 75)
        lamp(k, (4.5, y, z + .5), .6, 1.2, (0, 0, 1), 10, COOL)
    return k


def rack(k, shows, w, h):
    """The cruiser's instrument rack, two covers and an air grille on each side."""
    fur.rack(k, shows, w, h)
    q = h / 2.2
    for sx in (-1, 1):
        with k.at(basis((sx * (w / 2 + .005), .02, h / 2), (sx, 0, 0))):
            for y, m in ((-.55 * q, RAW), (.55 * q, H)):
                k.box((0, y, .004), (.52, .98 * q, .012), m, .004)
                for a in (-.23, .23):
                    for b in (-.44 * q, 0, .44 * q):
                        k.cyl((a, y + b, .008), (a, y + b, .016), .010, STEEL, 6, ch=.002)
            for i in range(7):
                k.box((0, (-.86 + i * .04) * q, .014), (.34, .014, .012), DARK, .002)


def berth(k):
    """The cruiser's bunk with washed linen and grey wool on it: its sheets are for lacquer and steel, not for beds."""
    pad, loft = fur.pad, fur.loft
    fur.pad = lambda k, f, a, b, c, d, m, *r, **q: pad(k, f, a, b, c, d, "SS_Linen" if m == "IS_White" else m, *r, **q)
    fur.loft = lambda k, rows, m, *r, **q: loft(k, rows, "SS_Wool" if m == "IS_Dark" else m, *r, **q)
    decks.bunk(k)
    fur.pad, fur.loft = pad, loft


def locker(k):
    """The cruiser's crew locker, its sides pressed and riveted."""
    decks.tall_locker(k)
    for s in (-1, 1):
        with k.at(basis((s * .281, .02, 1.05), (s, 0, 0))):
            for x in (-.225, .225):
                k.box((x, 0, .003), (.05, 2.04, .008), RAW, .002)
                for i in range(9):
                    k.cyl((x, -.94 + i * .235, .006), (x, -.94 + i * .235, .011), .008, STEEL, 6, ch=.002)
            for y in (-.98, -.02, .98):
                k.box((0, y, .003), (.40, .06, .007), RAW, .002)
            for y in (-.50, .48):
                k.box((0, y, .002), (.32, .80, .006), H if y > 0 else P, .004)
            k.mark("scuffs", (0, -.72), (.40, .45), .9, depth=.03)


def quarters():
    """Berths for twelve, lockers, a table with stools."""
    k = hull.Kit("SS_InQuarters")
    k.fine = 1.7
    x0, y0, x1, y1 = -6.5, 23, -2.5, 33
    z, s, out = shell(k, x0, y0, x1, y1, 28)
    beds = [(-5.95, y, 90, (1, 2), "South") for y in (25, 27, 29, 31)] + [(-3.5, y0 + .5, 180, (2, 1), "East"), (-3.5, y1 - .5, 0, (2, 1), "West")]
    for x, y, a, size, face in beds:                                                      # each over its own two cells
        with use(k, "SS_Berth", round(x * 2) / 2, y, size, face, True), k.at(T(x, y, z) @ R(0, 0, a) @ S(.925, .94, 1)):
            berth(k)
    for y in (24.9, 25.5, 26.1, 30.2, 30.8):
        with k.at(T(x1 - .34, y, z) @ R(0, 0, -90)):
            locker(k)
    with k.at(T(-4, 28, z)):
        with use(k, "SS_MessTable", -4, 28, (1, 2)):
            k.box((0, 0, .74), (.75, 1.7, .045), STEEL, .012)
            k.box((0, 0, .765), (.68, 1.62, .012), "IS_Leather", .004)
            for y in (-.6, .6):
                k.cyl((0, y, 0), (0, y, .72), .05, DARK, 12)
                k.box((0, y, .02), (.4, .3, .04), DARK, .01)
        for x, y in ((0, -1.5), (-1, -.5), (0, 1.5)):
            with use(k, "SS_Stool", -4 + x, 28 + y, inside=True), k.at(T(x, y * .87 if x == 0 else y, 0)):
                decks.stool(k)
        for x, y in ((-.15, -.5), (.18, .2)):
            with k.at(T(x, y, .772)):
                fur.cup(k)
        with k.at(T(.1, -.15, .772) @ R(0, 0, 30)):
            fur.slate(k)
    for y in (24.6, 28, 31.4):
        light(k, -4.3, y, z + HC - .10, 1.0, 115)
    return k


def mess():
    """Galley: paste machine, counter with a stove, one table, stools, a window."""
    k = hull.Kit("SS_InMess")
    k.fine = 1.7
    x0, y0, x1, y1 = 2.5, 14, 6.5, 20
    z, s, out = shell(k, x0, y0, x1, y1, 17)
    with use(k, "SS_PasteMachine", 3.5, y1 - .5, (2, 1)), k.at(T(3.5, y1 - .55, z)):
        with k.at(S(.92, .95, .92)):
            decks.paste_machine(k, screen="log", gauge=lambda g: parts.level_glass(g, .26, .35 + .5 * g.rng.random()))
            for i, m in enumerate((RAW, H, P)):                                           # covers over the works, each screwed on, one from another machine
                k.box((-.555 + i * .555, -.380, 1.905), (.53, .014, .50), m, .005)
                for a in (-.235, 0, .235):
                    for b in (-.215, .215):
                        k.cyl((-.555 + i * .555 + a, -.386, 1.905 + b), (-.555 + i * .555 + a, -.394, 1.905 + b), .012, STEEL, 6, ch=.002)
            for a in (-.81, .81):
                k.box((a, -.382, 1.10), (.05, .016, 1.05), RAW, .004)
                for i in range(6):
                    k.cyl((a, -.388, .66 + i * .18), (a, -.396, .66 + i * .18), .010, STEEL, 6, ch=.002)
            for sx in (-1, 1):
                with k.at(basis((sx * .853, .05, 1.1), (sx, 0, 0))):
                    for y in (-.55, .52):
                        k.box((0, y, .003), (.70, .98, .010), H if y > 0 else RAW, .004)
            with k.at(basis((-.272, -.40, 1.0), (0, -1, 0))):
                k.mark("oil_thin", (0, .22), (.7, .5), .9, top=True)
                k.mark("grease", (.05, -.05), (.6, .3), .7)
    with use(k, "SS_Stove", 5.5, y1 - .5, (2, 1)), k.at(T(5.45, y1 - .42, z)):                                                    # counter with sink, hob and shelf
        k.box((0, .03, .44), (1.7, .62, .88), H, .02)
        k.box((0, 0, .90), (1.76, .70, .05), STEEL, .012)
        for i in range(3):
            k.box((-.56 + i * .56, -.30, .48), (.50, .03, .70), (PALE, RAW, PALE)[i], .01)
            k.box((-.56 + i * .56, -.325, .74), (.2, .02, .03), DARK, .004)
        for x in (-.55, -.2):
            k.lathe([(.13, 0), (.14, .015), (.05, .018), (.001, .018)], DARK, 20, T(x, 0, .925), None, False)
        k.lathe([(.12, 0), (.125, .13), (.13, .135), (.115, .13), (.11, .02), (.001, .02)], STEEL, 20, T(-.55, 0, .945), None, False)
        k.lathe([(.22, 0), (.225, .012), (.20, .014), (.17, -.05), (.001, -.06)], STEEL, 24, T(.45, 0, .925), None, False)
        k.tube([(.45, .22, .92), (.45, .22, 1.12), (.45, .16, 1.18), (.45, .04, 1.13)], .014, CU, 8)
        k.solid([(x, y, zz) for x, w_, zz in ((-.38, .30, 1.62), (-.38, .30, 1.68), (-.38, .12, 1.95)) for x, y in ((x - w_, -.24), (x + w_, -.24), (x + w_, .26), (x - w_, .26))], RAW, .008)   # a hood over the stove
        k.cyl((-.38, .10, 1.93), (-.38, .10, HC - .1), .075, STEEL, 16, ch=.004)
        k.cyl((-.38, .10, 2.2), (-.38, .10, 2.25), .085, CU, 16, ch=.004)
        with k.at(T(-.38, .02, 1.625) @ R(180, 0, 0)):
            parts.tube_lamp(k, .42, .8)
        lamp(k, (-.38, -.02, 1.58), .35, .1, (0, -.2, -1), 9)
        k.tube([(.10, .27, 1.52), (.80, .27, 1.52)], .010, STEEL, 7)                        # a rail with what one cooks with
        for i in range(5):
            x, q = .17 + i * .14, k.rng.uniform(.16, .27)
            k.tube([(x, .265, 1.53), (x, .245, 1.515), (x, .25, 1.48), (x, .25, 1.50 - q)], .006, k.rng.choice((STEEL, CU)), 6)
            k.lathe([(.001, -.012), (.025, -.010), (.042, .012), (.040, .014), (.001, -.004)], k.rng.choice((STEEL, STEEL, DARK)), 14, T(x, .235, 1.49 - q) @ R(70, 0, 0), None, False)
        rag = [[Vector((.33 + .30 * i / 10, -.345 - .012 * math.sin(i * 1.7) * j / 6, .80 - .40 * j / 6 + .006 * math.sin(i * 2.3))) for i in range(11)] for j in range(7)]
        fur.loft(k, rag, "SS_Linen", .5)
        with k.at(T(-.38, 0, .932)):
            k.mark("grease", (0, 0), (.9, .6), .9, depth=.03)
    with k.at(T(5, 16, z)):
        with use(k, "SS_MessTable", 5, 16, (1, 2)):
            k.box((0, 0, .74), (.8, 1.9, .045), STEEL, .012)
            k.box((0, 0, .765), (.72, 1.82, .012), PALE, .004)
            for y in (-.7, .7):
                k.cyl((0, y, 0), (0, y, .72), .05, DARK, 12)
                k.box((0, y, .02), (.4, .3, .04), DARK, .01)
        for x, y in ((-1, -.5), (-1, .5), (1, -.5), (1, .5)):
            with use(k, "SS_Stool", 5 + x, 16 + y, inside=True), k.at(T(x * .88, y, 0)):
                decks.stool(k)
        for x, y, a in ((-.18, -.5, 90), (.18, .5, -90)):
            with k.at(T(x, y, .772) @ R(0, 0, a)):
                decks.tray(k)
        with k.at(T(.15, -.1, .772)):
            fur.cup(k)
    with k.at(T(5, y0 + .32, z)):                                                      # shelves with tins along the fore wall
        for h_ in (.5, .95, 1.4, 1.85):
            k.box((0, 0, h_), (2.6, .36, .03), RAW, .006)
            for i in range(11):
                if k.rng.random() < .8:
                    r, q = k.rng.uniform(.05, .085), k.rng.uniform(.14, .28)
                    k.cyl((-1.15 + i * .23, 0, h_ + .015), (-1.15 + i * .23, 0, h_ + .015 + q), r, k.rng.choice((PALE, P, TEAL, STEEL, CU)), 14, ch=.008)
        for x in (-1.3, 1.3):
            k.bar((x, 0, 0), (x, 0, 2.0), .05, .34, DARK, .008)
    for x in (4, 5, 6):                                                                    # the floor under the shelves: raw food for the machine
        with use(k, "SS_Larder", x, y0 + .5):
            pass
    port_hole(k, out, s, 16.4, z)
    for x, y in ((4.2, 15.4), (4.2, 18.4)):
        light(k, x, y, z + HC - .10, 1.0, 150)
    return k


def medbay():
    """Two operating beds with lamps on arms, a cabinet of medicine, a wash basin, a monitor rack."""
    k = hull.Kit("SS_InMedbay")
    k.fine = 1.7
    x0, y0, x1, y1 = -6.5, 14, -2.5, 22
    z, s, out = shell(k, x0, y0, x1, y1, 18)
    for y in (16.5, 18.5):
        with use(k, "SS_MedBed", -5.5, y, (2, 1), "West", True), k.at(T(-5.5, y, z)):
            k.box((0, 0, .30), (.7, .5, .5), H, .03)
            k.box((0, 0, .05), (1.2, .7, .10), DARK, .02)
            k.box((0, 0, .60), (2.0, .74, .08), STEEL, .02)
            k.box((.06, 0, .69), (1.55, .68, .11), "IS_Leather", .035)
            with k.at(T(-.82, 0, .74) @ R(0, -24, 0)):
                k.box((0, 0, 0), (.42, .62, .11), "IS_Leather", .035)
                fur.pad(k, lambda u, v, o: Vector((-.15 + .32 * u, .25 * v, .055 + o)), 0, 1, -1, 1, "SS_Linen", .060, 8, 10, .6)
            g, ph = k.rng, k.rng.uniform(0, 6)                                              # a sheet over it, hanging at the sides
            edge = [(-.385, .60 + g.uniform(-.03, .03)), (-.380, .67), (-.362, .735), (-.335, .757), (-.2, .757), (-.07, .755), (.07, .755), (.2, .757), (.335, .757), (.362, .735), (.380, .67), (.385, .59)]
            sheet = [[Vector((-.36 + 1.16 * i / 40, y_ * (1 + (.03 * math.sin(i * .9 + ph) if abs(y_) > .36 else 0)),
                              z_ + .004 * math.sin(i * .8 + y_ * 14 + ph) + .005 * math.sin(i * .37 - y_ * 9))) for i in range(41)] for y_, z_ in edge]
            fur.loft(k, sheet, "SS_Linen", .5)
            for x in (.02, .52):                                                            # straps with their buckles
                k.tube([(x, y_ * 1.05, z_ + .012) for y_, z_ in edge], .009, "SS_Rubber", 5)
                k.box((x, .12, .770), (.075, .055, .014), STEEL, .004)
            for q in (-1, 1):
                k.bar((-.5, q * .42, .84), (.6, q * .42, .84), .03, .03, STEEL, .008)
                for x in (-.5, .6):
                    k.bar((x, q * .42, .60), (x, q * .42, .84), .03, .03, STEEL, .006)
            k.tube([(.10, .95, HC - .1), (.10, .95, 2.35), (.06, .5, 2.15), (0, .1, 2.12)], .03, STEEL, 9)   # lamp on its arm
            k.lathe([(.001, .10), (.10, .10), (.30, .02), (.31, -.03), (.001, -.03)], H, 28, T(0, .1, 2.02), None, False)
            k.lathe([(.300, .022), (.322, .018), (.326, -.034), (.304, -.040)], RAW, 28, T(0, .1, 2.02), None, False)
            k.lathe([(.001, .125), (.06, .12), (.085, .095)], STEEL, 18, T(0, .1, 2.02), None, False)
            for i in range(12):
                a = math.tau * i / 12
                k.cyl((.324 * math.cos(a), .1 + .324 * math.sin(a), 2.012), (.332 * math.cos(a), .1 + .332 * math.sin(a), 2.012), .009, STEEL, 6, ch=.002)
            k.tube([(.05, .1, 1.985), (.05, .1, 1.90), (.02, .1, 1.87), (-.02, .1, 1.87), (-.05, .1, 1.90), (-.05, .1, 1.985)], .011, "SS_Rubber", 8)      # the grip one swings it by
            for i in range(6):
                a = math.tau * i / 6
                with k.at(T(.19 * math.cos(a), .1 + .19 * math.sin(a), 2.02) @ R(180, 0, 0)):      # six small bowls, each with its bulb
                    parts.headlamp(k, .058, STEEL, False)
            lamp(k, (0, .1, 1.96), .4, .4, (0, 0, -1), 55, (1, .95, .88))
            k.bar((.9, -.62, 0), (.9, -.62, 1.9), .03, .03, STEEL, .005)                 # drip stand
            k.box((.9, -.62, 1.7), (.14, .07, .22), PALE, .03)
            k.tube([(.9, -.62, 1.58), (.8, -.55, 1.1), (.5, -.35, .85)], .006, DARK, 5)
    with k.at(T(-5.0, y1 - .30, z)):                                                     # cabinet with bottles behind glass
        k.box((0, .04, 1.0), (1.9, .5, 2.0), PALE, .02)
        k.box((0, -.20, 1.45), (1.7, .04, .9), DARK, .01)
        for r_ in range(3):
            for i in range(13):
                if k.rng.random() < .85:
                    x = -.76 + i * .126
                    k.cyl((x, -.225, 1.06 + r_ * .29), (x, -.225, 1.06 + r_ * .29 + k.rng.uniform(.1, .2)), .04, k.rng.choice((TEAL, PALE, CU, P)), 10, ch=.008)
            k.box((0, -.22, 1.045 + r_ * .29), (1.7, .10, .02), STEEL, .003)
        for r_ in range(3):                                                               # a bar before each shelf, for rough flying
            k.tube([(-.84, -.30, 1.12 + r_ * .29), (.84, -.30, 1.12 + r_ * .29)], .008, STEEL, 7)
        for x in (-.84, 0, .84):
            k.box((x, -.29, 1.45), (.04, .035, .90), RAW, .005)
        with k.at(T(0, -.30, 1.955) @ R(180, 0, 0)):
            parts.tube_lamp(k, 1.6, .7)
        lamp(k, (0, -.42, 1.90), 1.2, .1, (0, .5, -1), 10)
        for i in range(3):
            k.box((-.6 + i * .6, -.225, .52), (.56, .03, .78), H if i == 1 else PALE, .01)
            k.box((-.6 + i * .6, -.25, .82), (.2, .02, .03), STEEL, .004)
    with use(k, "SS_Monitor", -6, 17.5), k.at(T(-6.0, 17.5, z) @ R(0, 0, 90)):           # between the two, so that it watches both
        rack(k, ("log", "waves"), .92, 1.8)
    with k.at(T(-3.4, y0 + .36, z) @ R(0, 0, 180)):
        k.box((0, .02, .44), (1.1, .55, .88), PALE, .02)
        k.box((0, 0, .90), (1.16, .62, .05), STEEL, .012)
        k.lathe([(.23, 0), (.235, .012), (.21, .014), (.10, -.03), (.001, -.034)], STEEL, 24, T(0, -.03, .925), None, False)
        k.tube([(0, .22, .92), (0, .22, 1.12), (0, .10, 1.16), (0, .06, 1.1)], .014, CU, 8)
    port_hole(k, out, s, 20.2, z)
    for y in (15.6, 18, 20.4):
        light(k, -4.2, y, z + HC - .10, 1.0, 135)
    return k


# ---------------------------------------------------------------- bridge

def shard(k):
    """The ship's mind: a Sleeper shard hung in a cage of the colony's own iron, its light shining out through the cables."""
    k.lathe([(.55, 0), (.55, .10), (.42, .16), (.30, .5), (.34, .62), (.30, .66), (.001, .66)], STEEL, 28, None, None, False)
    k.lathe([(.001, 2.3), (.34, 2.3), (.42, 2.12), (.30, 1.98), (.001, 1.98)][::-1], RAW, 28, None, None, False)
    k.solid([(.0, .02, .80), (.13, .05, 1.0), (-.11, .10, 1.06), (.03, -.14, 1.1), (.16, .0, 1.38), (-.14, -.05, 1.42), (.02, .15, 1.5), (.05, .02, 1.88)], VOID, .012)
    for a in range(5):
        t = math.tau * a / 5
        k.tube([(.10 * math.cos(t), .10 * math.sin(t), .9), (.17 * math.cos(t + .4), .17 * math.sin(t + .4), 1.25), (.09 * math.cos(t + .9), .09 * math.sin(t + .9), 1.7)], .007, "IS_Void", 5)
    for i in range(6):
        t = math.tau * i / 6
        k.tube([(.32 * math.cos(t), .32 * math.sin(t), .6), (.47 * math.cos(t), .47 * math.sin(t), 1.0), (.47 * math.cos(t), .47 * math.sin(t), 1.7), (.34 * math.cos(t), .34 * math.sin(t), 2.08)], .024, RAW if i % 2 else STEEL, 8)
        fur.hose(k, [(.3 * math.cos(t + .4), .3 * math.sin(t + .4), .35), (.55 * math.cos(t + .4), .55 * math.sin(t + .4), .2), (.8 * math.cos(t + .5), .8 * math.sin(t + .5), .04)], .03, DARK, 8, 10, 5)
    for z in (1.0, 1.7):
        k.tube([(.47 * math.cos(math.tau * i / 28), .47 * math.sin(math.tau * i / 28), z) for i in range(29)], .018, CU, 7)
    for i in range(3):
        t = math.tau * i / 3
        lamp(k, (.25 * math.cos(t), .25 * math.sin(t), 1.35), .3, .7, (math.cos(t), math.sin(t), 0), 16, VIOLET)


def bridge():
    """The bridge behind its slanted panes: two at the controls in front, a desk each side, the ship's mind in the middle aft."""
    k = hull.Kit("SS_InBridge")
    k.fine = 1.7
    z, h = BRIDGE, 2.25
    fs = [i / 24 for i in range(-24, 25)]
    ring_ = lambda q, zz: [Vector((*hull.cab_curve(q, f), zz)) for f in fs]                 # noqa: E731
    LO = [(x * .975, 3.0 + (y - 3.38) * .877) for x, y in hull.CAB_LO]                      # the same bend as outside, a wall's thickness in
    HI = [(x * .985, 4.4 + (y - 5.18) * .902) for x, y in hull.CAB_HI]
    A, B = ring_(LO, z), ring_(HI, z + h)
    MID = [(a[0] + (b[0] - a[0]) * .36, a[1] + (b[1] - a[1]) * .36) for a, b in zip(LO, HI)]
    S_ = ring_(MID, z + .81)
    with k.at(T(0, 0, z)):
        roomkit.floor(k, [(p.x, p.y) for p in A], DECK, (1.0, 2.0), [(DARK, .14), (RAW, .08)])
    tread(k, -3, 4, 3, 11, z)
    roomkit.ceiling(k, [(p.x, p.y) for p in B], z + h, DARK)
    for f0, f1 in hull.cab_panes():
        i0, i1 = round((f0 + 1) * 24), round((f1 + 1) * 24)
        for i in range(i0, i1):                                                           # wall under the panes, bent
            a, b, c, d = A[i + 1], A[i], S_[i], S_[i + 1]
            nn = hull.islib.newell([a, b, c, d])
            if nn.y * (a.y - 8) + nn.x * a.x > 0:
                a, b, c, d, nn = b, a, d, c, -nn
            k.add([p - nn * .05 for p in (b, a, d, c)], [(0, 1, 2, 3), (3, 2, 1, 0)], DARK, .3)      # nothing shines in at the seams
            k.plate([a, b, c, d], .03, RAW if i % 9 == 4 else H, .008, .5 + k.rng.uniform(-.06, .06))
            k.bar(a + nn * .04 + Vector((0, 0, .06)), b + nn * .04 + Vector((0, 0, .06)), .16, .12, STEEL, .02, (0, 0, 1))
            k.bar(d + nn * .07, c + nn * .07, .22, .05, STEEL, .012, (0, 0, 1))
            e, f = B[i], B[i + 1]
            w = (f - e).normalized() * .02
            k.bar(e - w + nn * .03, f + w + nn * .03, .16, .16, RAW, .02, (0, 0, 1))
            up = Vector((0, 0, .3))
            k.add([e - nn * .04, f - nn * .04, f - nn * .04 + up, e - nn * .04 + up], [(0, 1, 2, 3), (3, 2, 1, 0)], DARK, .3)
        G, nn = hull.cab_grid(MID, HI, z + .81, z + h, f0, f1, bow=.05)
        if f1 in (hull.cab_panes()[0][1], 1.0):
            q = [G[0][0], G[0][-1], G[-1][-1], G[-1][0]]
            q = q if hull.islib.newell(q).dot(nn) < 0 else q[::-1]
            k.plates(q, H, (1, 1.4), t=(.03, .06), detail=.3, mats=MIXED)
            back = hull.islib.newell(q).normalized() * -.04                                # nothing shines in at the seams
            k.add([p + back for p in q], [(0, 1, 2, 3), (3, 2, 1, 0)], DARK, .3)
        else:
            hull.cab_glass(k, G, nn, .42, inside=True)
            hull.cab_seal(k, G, -nn)
    for f in [a for a, _ in hull.cab_panes()] + [1.0]:                                     # posts, with a grip on every other one
        a, b = Vector((*hull.cab_curve(MID, f), z + .81)), Vector((*hull.cab_curve(HI, f), z + h))
        o = (Vector((0, 8.0, a.z)) - a).normalized()
        k.bar(a + o * .02, b + o * .02, .13, .15, RAW, .02, o)
        k.bar(a + o * .10, b + o * .10, .07, .02, STEEL, .005, o)
        p, q = a.lerp(b, .3) + o * .10, a.lerp(b, .55) + o * .10
        k.tube([p, p + o * .07, q + o * .07, q], .014, "SS_Rubber", 7)
    # aft wall with the way down in its middle
    wall(k, (-4.5, 11), (4.5, 11), h, H, .8, z0=z, size=(1.0, 1.4), doors=(4.5,))
    # two pilots, side desks, seats
    for x, shows in ((-1, ("hull", "log")), (1, ("reactor", "waves"))):
        with k.at(T(x, 4.70, z) @ R(0, 0, 180) @ S(1, 1, .84)):
            fur.desk(k, 1.7, shows, hood=False)
        with use(k, "SS_CrewSeat", x, 5.5, face="South", inside=True), k.at(T(x, 5.62, z)):
            fur.crew_seat(k)
        with k.at(T(x + .02, 4.97, z + .72)):                                            # the stick between the knees
            k.cyl((0, .10, -.72), (0, .10, .0), .028, STEEL, 10)
            k.tube([(-.16, .12, .10), (-.17, .12, .0), (0, .10, -.02), (.17, .12, .0), (.16, .12, .10)], .018, DARK, 8)
    for s, shows in ((-1, ("guns", "alarm")), (1, ("coast", "log"))):
        with use(k, "SS_ResearchDesk", s * 3, 8.5, face="East" if s < 0 else "West"), k.at(T(s * 3.35, 8.5, z) @ R(0, 0, -90 * s)):
            fur.desk(k, 1.7, shows)
        with use(k, "SS_CrewSeat", s * 2, 8.5, face="West" if s < 0 else "East", inside=True), k.at(T(s * 2.15, 8.5, z) @ R(0, 0, -90 * s + 180)):
            fur.crew_seat(k)
    with k.at(T(0, 8.7, z)):
        shard(k)
    for s in (-1, 1):
        with k.at(T(s * 2.6, 10.55, z)):
            rack(k, ("ship", "waves") if s > 0 else ("log", "reactor"), 1.08, 2.0)
        for i, y in enumerate((6.2, 9.4)):
            light(k, s * 1.7, y, z + h - .06, .9, 85)
        for j, (r, m) in enumerate(((.05, STEEL), (.03, CU), (.045, DARK))):
            k.cyl((s * (.5 + j * .13), 5.0, z + h - .10), (s * (.5 + j * .13), 10.9, z + h - .10), r, m, 9, ch=0)
    return k


ROOMS = {"SS_InHold": hold, "SS_InReactor": reactor, "SS_InStairs": stairs, "SS_InPassage": crew, "SS_InCryo": cryo, "SS_InQuarters": quarters, "SS_InMess": mess, "SS_InMedbay": medbay,
         "SS_InSteps": steps, "SS_InBridge": bridge}


def door_parts():
    """The cruiser's doorway, sill and leaf in the colony's sheets, without writing on them."""
    old, plate = passages.Kit, passages.orn.nameplate
    passages.Kit = lambda name, seed=None: hull.Kit("SS_In" + name[3:], seed)
    passages.orn.nameplate = lambda *a, **kw: None
    out = {}
    for f in (passages.doorway, passages.sill, passages.leaf):
        roomkit.LAMPS.clear()
        k = f()
        out[k.name] = (k, list(roomkit.LAMPS))
    passages.Kit, passages.orn.nameplate = old, plate
    return out
