"""The inside of a carriage (docs/design/railway.md "Inside a carriage"): floor, panelled walls with real windows, bays of facing seats, tables,
luggage racks, rails to hold on to, lamps. rail_kit.py makes VN_RW_CarOpen and VN_RW_CarEndOpen of it: the carriage's own outside with clear glass, and this room
in it. The game swaps them in for the carriages near the player.

Metres; x along the carriage, z over the rails. The seats stand where the sim puts people (TrainSystem::seatAt): five bays of four, SEATS below. A test
(tools/tests/test_carriage.py) reads the same numbers from Trains.h.
"""
import math
import random

import detail
import venue_lamps
from venue_shapes import TAU, at, block, flat, lathe, rect, right, left, slab, stud, studs, emblem, tube_text, text_wide, front
from venue_station import back as back_

FLOOR = .66
BAYS, BAY0, BAY, FACING, SIDE = 5, -5.38, 2.08, 1.14, .93      # the first seat of bay b at BAY0 + b * BAY looks ahead, the one FACING on looks back
SEAT_H = .45
WAIST, HEAD = 1.60, 2.72                                       # wood below, painted steel between, the curved ceiling above
AISLE = .56


def fine(n):
    return (n, n * 2 // 3, max(1, n // 4), 1)[detail.LOD]


def seat_places():
    """(x, y, looks) of every seat, in the sim's order."""
    out = []
    for row in range(2 * BAYS):
        x = BAY0 + BAY * (row // 2) + (FACING if row % 2 else 0)
        for s in (-1, 1):
            out.append((x, s * SIDE, -1 if row % 2 else 1))
    return out


def pad(m, c, half, mat, tilt=0.0, e=.32, channels=0, axis=1, col=(1, 1, 1), n=26, k=12, sag=0.0):
    """An upholstered cushion: a soft-cornered block, its cover drawn in along stitched channels; tilt leans it back round y."""
    cs, sn = math.cos(tilt), math.sin(tilt)
    pw = lambda v: math.copysign(abs(v) ** e, v)

    def fn(u, v):
        a, b = TAU * u, math.pi * (v - .5)
        x, y, z = pw(math.cos(b)) * pw(math.cos(a)), pw(math.cos(b)) * pw(math.sin(a)), pw(math.sin(b))
        if channels:
            t = (y, z)[axis - 1] if axis in (1, 2) else x
            g = abs(math.sin(math.pi * channels * (t * .5 + .5)))
            x *= 1 - (.10 * (1 - g) ** 3 if axis != 3 else 0)
            if axis == 3 or axis == 1 and half[2] < half[0]:
                z *= 1 - .10 * (1 - g) ** 3
        z -= sag * max(0, 1 - x * x) * max(0, 1 - y * y) if z > 0 else 0
        X, Y, Z = half[0] * x, half[1] * y, half[2] * z
        return c[0] + X * cs - Z * sn, c[1] + Y, c[2] + X * sn + Z * cs
    m.grid(fn, fine(n), fine(k), mat, col, wrap=True)


def seat(m, r, x0, y0, looks):
    """One armchair of the train: crimson cover on a steel shell, wooden arms, a linen head cloth, on one foot and a bracket to the wall."""
    k0 = len(m.v)
    s = looks * (1 if y0 > 0 else -1)  # which side the wall is, seen by who sits here
    w = .295
    tone = r.uniform(.86, 1.05)
    red = (tone, tone * r.uniform(.94, 1.0), tone * r.uniform(.94, 1.0))
    # The foot, its flange with four bolts, the arm to the wall.
    lathe(m, 0, 0, 0, [(.13, 0), (.13, .012), (.05, .03), (.038, .06), (.036, .26), (.07, .30), (.0, .31)], "VN_STEEL", fine(18))
    if detail.LOD < 2:
        for q in range(4):
            stud(m, flat(.012), .1 * math.cos(TAU * q / 4 + .78), .1 * math.sin(TAU * q / 4 + .78), 0, .012)
    m.tube([(-.05, 0, .27), (-.05, s * .43, .27)], .022, "VN_STEEL", 8)
    m.tube([(.12, 0, .27), (.12, s * .43, .27)], .022, "VN_STEEL", 8)
    # Tray and shell.
    block(m, -.24, .27, -w, w, .285, .325, "VN_DARKM", .012)
    lean = -.17                      # the back's top goes to -x
    cs, sn = math.cos(lean), math.sin(lean)
    shell = lambda a, b, q: (-.265 + a * cs + (b - .4) * sn, q, b * cs + .02 - a * sn)

    def back_shell(u, v):
        q = (2 * u - 1) * (w + .012)
        b = .36 + .86 * v
        if b > 1.13:                 # its top corners are as round as the brass round it
            q *= (w + .012 - .09 * (1 - math.sqrt(max(0, 1 - ((b - 1.13) / .09) ** 2)))) / (w + .012)
        edge = .028 * (abs(2 * u - 1) ** 6)
        return shell(-.055 + edge, b, q)
    n = fine(12)
    m.grid(back_shell, n, n, "VN_ENAMEL", (.93, .92, .88))
    bend = [(w + .012 - .09 * (1 - math.cos(t * math.pi / 2 / fine(6))), 1.13 + .09 * math.sin(t * math.pi / 2 / fine(6))) for t in range(fine(6) + 1)]
    m.tube([shell(-.03, b, -w - .012) for b in (.36, .75)] + [shell(-.03, b, -q) for q, b in bend] + [shell(-.03, b, q) for q, b in bend[::-1]] +
           [shell(-.03, b, w + .012) for b in (.75, .36)], .013, "RAILBRASS", 9)
    # Cushions: seat, back, head.
    pad(m, (.03, 0, SEAT_H - .065), (.275, w - .012, .068), "VN_CRIMSON", -.05, .34, 5, 1, red, sag=.12)
    pad(m, shell(.012, .70, 0), (.058, w - .015, .245), "VN_CRIMSON", -lean, .34, 5, 1, red)
    pad(m, shell(.022, 1.075, 0), (.062, w - .03, .115), "VN_CRIMSON", -lean, .42, 0, 1, red)
    if detail.LOD < 2:               # the head cloth: linen over the top, a stitched hem

        def linen(u, v):
            q = (2 * u - 1) * .19
            t = v * .40
            a, b = (.088, 1.02 + t) if t < .15 else (.088 - (t - .15) * 1.17, 1.17 + .066 * math.sin(min(1, (t - .15) / .06) * math.pi / 2)) if t < .28 else (-.072, 1.236 - (t - .28))
            return shell(a + .004 + .003 * math.sin(9 * u + 5 * v), b - .006 * math.sin(7 * u) * (1 - v), q)
        m.grid(linen, fine(20), fine(28), "VN_PAPER", (1.0, .98, .93))
        m.tube([linen(i / 8, .03) for i in range(9)], .0028, "ROPE", 4)
    # Arms.
    for q in (-1, 1):
        y = q * (w + .035)
        m.tube([(-.2, y, .36), (-.2, y, .60), (.16, y, .60), (.2, y, .56), (.2, y, .34)], .014, "VN_STEEL", 7)
        block(m, -.23, .21, y - .03, y + .03, .612, .645, "VN_VENEER", .012)
        if detail.LOD < 2:
            for x in (-.17, .13):
                stud(m, flat(.645), x, y, 0, .007, "RAILBRASS")
    pad(m, shell(-.052, .98, 0), (.016, w - .06, .13), "VN_CRIMSON", -lean, .3, 0, 1, (tone * .85,) * 3, n=20, k=8)  # the back is covered too, kick plate below
    m.tube([shell(-.066, 1.115, -w + .05), shell(-.066, .845, -w + .05), shell(-.066, .845, w - .05), shell(-.066, 1.115, w - .05), shell(-.066, 1.115, -w + .05)], .006, "RAILBRASS", 6)
    # On the back: a handle for those who walk past, a net for papers.
    if detail.LOD < 2:
        g = -s
        m.tube([shell(-.05, 1.12, g * .17), shell(-.10, 1.13, g * .17), shell(-.10, 1.13, g * .27), shell(-.05, 1.12, g * .27)], .011, "RAILBRASS", 7)
        pad(m, shell(-.062, .60, 0), (.014, .20, .13), "VN_CRIMSON", -lean, .22, 0, 1, (tone * .7,) * 3, n=16, k=8)
        m.tube([shell(-.076, .735, -.2), shell(-.080, .735, 0), shell(-.076, .735, .2)], .007, "RAILBRASS", 6)
        if r.random() < .55:
            q = r.uniform(-.06, .06)
            m.face([shell(-.070, .62, q - .1), shell(-.072, .80, q - .1), shell(-.072, .80, q + .1), shell(-.070, .62, q + .1)], "VN_PAPER", (r.uniform(.7, 1), r.uniform(.7, 1), r.uniform(.65, .9)))
    f = looks
    m.v[k0:] = [(x0 + f * a, y0 + f * b, FLOOR + c) for a, b, c in m.v[k0:]] if f > 0 else [(x0 - a, y0 - b, FLOOR + c) for a, b, c in m.v[k0:]]


def table(m, r, x, s):
    """A leaf of wood hinged on the wall between two facing seats, brass round its edge."""
    y0, y1 = 1.33, .80
    block(m, x - .19, x + .19, *sorted((s * y0, s * y1)), FLOOR + .70, FLOOR + .728, "VN_VENEER", .009)
    m.tube([(x - .19, s * y0, FLOOR + .714), (x - .19, s * (y1 + .03), FLOOR + .714), (x - .16, s * y1, FLOOR + .714), (x + .16, s * y1, FLOOR + .714), (x + .19, s * (y1 + .03), FLOOR + .714), (x + .19, s * y0, FLOOR + .714)],
           .0135, "RAILBRASS", 7)
    m.tube([(x, s * (y1 + .12), FLOOR + .70), (x, s * (y1 + .16), FLOOR + .5), (x, s * y0, FLOOR + .3)], .016, "VN_STEEL", 8)
    top = FLOOR + .729
    if detail.LOD > 1:
        return
    k = r.random()
    if k < .45:                      # a cup on its saucer, a spoon
        a, b = x + r.uniform(-.09, .09), s * r.uniform(.98, 1.14)
        lathe(m, a, b, top, [(.03, 0), (.072, .008), (.076, .014), (.03, .006), (0, .005)], "VN_ENAMEL", 20)
        lathe(m, a, b, top + .006, [(.022, 0), (.032, .02), (.036, .055), (.033, .055), (.028, .02), (0, .012)], "VN_ENAMEL", 20)
        lathe(m, a, b, top + .006, [(.0, .043), (.033, .043)], "VN_OIL", 14)
    if .3 < k < .8:                  # yesterday's paper
        a, b, t = x + r.uniform(-.05, .05), s * 1.08, r.uniform(-.4, .4)
        for i in range(3):
            c, q = math.cos(t + .05 * i), math.sin(t + .05 * i)
            m.face([(a + u * c - v * q, b + u * q + v * c, top + .003 + .003 * i) for u, v in ((-.1, -.14), (.1, -.14), (.1, .14), (-.1, .14))], "VN_PAPER", (.93 - .06 * i, .9 - .06 * i, .82 - .06 * i))


def bag(m, r, x, y, z, kind):
    """What people carry: a case with straps, a soft bag, a rolled blanket."""
    if kind == 0:
        w, h, d = r.uniform(.46, .62), r.uniform(.16, .20), .30
        mat = r.choice(("VN_VENEER", "VN_DARKM", "VN_SACK"))
        pad(m, (x, y, z + h / 2), (w / 2, d / 2, h / 2), mat, 0, .16, 0, 1, (.62, .5, .42) if mat != "VN_DARKM" else (1, 1, 1), 28, 12)
        for q in (-.3, .3):
            m.tube([(x + q * w, y - d / 2 - .004, z + .01), (x + q * w, y - d / 2 - .004, z + h - .02), (x + q * w, y, z + h + .003), (x + q * w, y + d / 2 + .004, z + h - .02)], .009, "IRON", 5)
        m.tube([(x - .06, y - d / 2, z + h * .6), (x - .05, y - d / 2 - .03, z + h * .62), (x + .05, y - d / 2 - .03, z + h * .62), (x + .06, y - d / 2, z + h * .6)], .009, "RAILBRASS", 6)
    elif kind == 1:
        w = r.uniform(.22, .28)
        pad(m, (x, y, z + .13), (w, .15, .13), "VN_SACK", 0, .55, 0, 1, r.choice(((.55, .5, .4), (.42, .5, .4), (.62, .36, .26))), 26, 14, .1)
        m.tube([(x - .1, y - .05, z + .24), (x - .07, y - .06, z + .33), (x + .07, y - .06, z + .33), (x + .1, y - .05, z + .24)], .011, "ROPE", 6)
    else:
        for i in range(2):
            m.tube([(x - .25, y, z + .085), (x + .25, y, z + .085)], .085 - .004 * i, "VN_SACK", 16, (.5, .2, .16) if i == 0 else (.6, .55, .45))
        for q in (-.13, .13):
            m.tube([(x + q, y + .089 * math.cos(TAU * j / 12), z + .085 + .089 * math.sin(TAU * j / 12)) for j in range(13)], .007, "IRON", 5)


def rack(m, r, x0, x1, s, inner):
    """The luggage rack over the windows: brass rails on cast brackets, a net, and what people brought."""
    z, y0, y1 = 2.70, inner(2.70) - .01, .98
    for y in (y0 - .03, (y0 + y1) / 2 + .06, (y0 + y1) / 2 - .06, y1):
        m.tube([(x0, s * y, z), (x1, s * y, z)], .011 if y != y1 else .016, "RAILBRASS", 7)
    m.tube([(x0, s * y1, z + .075), (x1, s * y1, z + .075)], .011, "RAILBRASS", 7)
    n = max(2, round((x1 - x0) / 1.15) + 1)
    for i in range(n):
        x = x0 + (x1 - x0) * i / (n - 1)
        m.tube([(x, s * y0, z - .10), (x, s * (y0 - .1), z - .03), (x, s * (y1 + .02), z - .012), (x, s * y1, z + .08)], .013, "VN_STEEL", 7)
        slab(m, back_(inner(z)) if s > 0 else front(-inner(z)), rect(-x - .025 if s > 0 else x - .025, -x + .025 if s > 0 else x + .025, z - .15, z + .02), .03, "VN_STEEL", .006)
    if detail.LOD < 1:
        for i in range(int((x1 - x0) / .09)):
            x = x0 + .045 + .09 * i
            m.tube([(x, s * (y0 - .03), z), (x + .02, s * (y0 + y1) / 2, z - .012), (x, s * y1, z)], .0025, "ROPE", 3)
    if detail.LOD < 2:
        x = x0 + .4
        while x < x1 - .35:
            if r.random() < .5:
                bag(m, r, x, s * (y0 + y1) / 2 - s * .01, z + .014, r.choice((0, 0, 1, 2)))
            x += r.uniform(.68, 1.1)


def room(m, nose, L, xn, doors, dw, win, side_y):
    """Everything inside: `win` are the window openings of this carriage, `side_y(z)` half its width at a height."""
    r = random.Random(977 + nose)
    x0, x1 = -L + .06, 6.72 if nose else L - .06
    inner = lambda z: side_y(z) - .085
    door_at = lambda x: next((d for d in doors if abs(x - d) < dw), None)
    z_lo, z_hi = 1.72, 2.62
    cuts = sorted({x0, x1} | {c for a in win for c in a if x0 < c < x1} | {d + s * dw for d in doors for s in (-1, 1)})
    # Floor: dark rubber, a red runner between brass strips down the aisle, ribbed steel at the doors.
    m.face([(x0, -1.40, FLOOR), (x1, -1.40, FLOOR), (x1, 1.40, FLOOR), (x0, 1.40, FLOOR)], "VN_MAT", (1.0, .95, .9))
    runs = [(x0 + .05, doors[0] - dw - .08), (doors[0] + dw + .08, doors[1] - dw - .08), (doors[1] + dw + .08, x1 - .05)]
    for a, b in runs:
        if b - a < .3:
            continue
        k = max(2, int((b - a) / .25)) if detail.LOD < 2 else 1
        m.grid(lambda u, v: (a + (b - a) * u, -.40 + .80 * v, FLOOR + .008), k, 3 if detail.LOD < 2 else 1, "VN_CRIMSON", (.8, .78, .78))
        for s in (-1, 1):
            block(m, a, b, *sorted((s * .395, s * .43)), FLOOR, FLOOR + .014, "RAILBRASS", .004)
    for d in doors:
        block(m, d - dw - .04, d + dw + .04, -1.38, 1.38, FLOOR - .01, FLOOR + .008, "VN_STEEL", .003)
        for i in range(fine(20)):
            x = d - dw + .03 + (2 * dw - .06) * i / max(1, fine(20) - 1)
            block(m, x - .012, x + .012, -1.32, 1.32, FLOOR + .008, FLOOR + .013, "IRON", .002)
    for s in (-1, 1):
        fr = back_(0) if s > 0 else front(0)
        flip = -1 if s > 0 else 1    # fronts look to the middle: along x turns round on the far side

        def on(x, z, d=0.0, s=s):
            return x, s * (inner(z) - d), z

        def put(a, b, z0, z1, mat, d=0.0, col=(1, 1, 1), s=s, d1=None):
            q = [on(a, z0, d), on(b, z0, d), on(b, z1, d if d1 is None else d1), on(a, z1, d if d1 is None else d1)]
            m.face(q if s > 0 else q[::-1], mat, col)

        def strip(a, b, z, h, t, mat, b_=.004, s=s):
            """A moulding along the wall."""
            block(m, a, b, *sorted((s * (inner(z) + .004), s * (inner(z) - t))), z - h / 2, z + h / 2, mat, min(b_, .24 * min(t + .004, h)))  # wider bevels would cross each other
        for a, b in zip(cuts, cuts[1:]):
            if b - a < .01:
                continue
            c = (a + b) / 2
            d = door_at(c)
            glass = any(p - .001 <= c <= q + .001 for p, q in win)
            if d is not None:
                continue
            put(a, b, FLOOR, WAIST, "VN_DARKM")
            for z0, z1 in ((WAIST, z_lo), (z_hi, HEAD)) if glass else ((WAIST, 2.2), (2.2, HEAD)):
                put(a, b, z0, z1, "VN_ENAMEL", 0, (.97, .95, .88))
            if glass:                # the reveal, a brass bead, the pane's inner face, a wooden sill
                for p, q, z0, z1 in ((a, b, z_lo, z_lo), (a, b, z_hi, z_hi)):
                    f = [on(p, z0), on(q, z0), (q, s * (side_y(z0) - .03), z0), (p, s * (side_y(z0) - .03), z0)]
                    m.face(f if (s > 0) == (z0 == z_lo) else f[::-1], "VN_DARKM")
                for p, out in ((a, 1), (b, -1)):
                    f = [on(p, z_lo), on(p, z_hi), (p, s * (side_y(z_hi) - .03), z_hi), (p, s * (side_y(z_lo) - .03), z_lo)]
                    m.face(f if (s > 0) == (out < 0) else f[::-1], "VN_DARKM")
                put(a, b, z_lo, z_hi, "VN_LENS", -.045)
                m.tube([on(p, z, .004) for p, z in ((a + .04, z_lo), (b - .04, z_lo), (b, z_lo + .04), (b, z_hi - .04), (b - .04, z_hi), (a + .04, z_hi), (a, z_hi - .04), (a, z_lo + .04), (a + .04, z_lo))], .012, "RAILBRASS", 7)
                block(m, a - .03, b + .03, *sorted((s * (inner(z_lo) + .02), s * (inner(z_lo) - .06))), z_lo - .055, z_lo - .02, "VN_VENEER", .010)
                if detail.LOD < 2:   # a blind rolled up over it, its cord with a wooden drop
                    m.tube([on(a + .03, z_hi - .035, .03), on(b - .03, z_hi - .035, .03)], .024, "VN_SACK", 9, (.82, .74, .58))
                    low = r.choice((0, 0, .06, .1, .24))
                    if low:
                        put(a + .05, b - .05, z_hi - .04 - low, z_hi - .035, "VN_SACK", .012, (.82, .74, .58))
                        m.tube([on(a + .05, z_hi - .04 - low, .013), on(b - .05, z_hi - .04 - low, .013)], .007, "VN_VENEER", 6)
                    c2 = (a + b) / 2
                    m.tube([on(c2, z_hi - .04 - low, .014), on(c2 + .004, z_hi - .13 - low, .014)], .0025, "ROPE", 4)
                    m.ball(*on(c2 + .004, z_hi - .145 - low, .014), .009, .009, .016, "VN_VENEER", 8, 6)
        for d0, d1 in runs:          # the wood: framed panels with a bead, a heater's grille along the floor
            if d1 - d0 < .3:
                continue
            a0, b0 = max(x0, d0 - .08 if d0 > x0 + .1 else d0), min(x1, d1 + .08)
            n = max(1, round((b0 - a0) / .86))
            for i in range(n):
                p, q = a0 + (b0 - a0) * i / n, a0 + (b0 - a0) * (i + 1) / n
                tone = r.uniform(.9, 1.08)
                f2 = lambda u0, u1, v0, v1, t, mat, bb=.006, dd=0.0, col=(1, 1, 1): block(m, u0, u1, *sorted((s * (inner(1.0) + .03 - dd), s * (inner(1.0) - t - dd))), v0, v1, mat, bb)
                k0 = len(m.c)
                f2(p + .004, q - .004, .86, WAIST - .02, .010, "VN_VENEER")
                f2(p + .004, p + .075, .86, WAIST - .02, .022, "VN_VENEER")
                f2(q - .075, q - .004, .86, WAIST - .02, .022, "VN_VENEER")
                f2(p + .07, q - .07, .86, .94, .022, "VN_VENEER")
                f2(p + .07, q - .07, WAIST - .11, WAIST - .02, .022, "VN_VENEER")
                f2(p + .13, q - .13, 1.0, WAIST - .17, .017, "VN_VENEER", .012)
                m.c[k0:] = [(tone * .82, tone * .74, tone * .7)] * (len(m.c) - k0)
                if detail.LOD < 2:
                    for u in (p + .04, q - .04):
                        for v in (.9, WAIST - .065):
                            stud(m, fr, u * flip, v, -(inner(1.0) - .022) if False else -(inner(1.0) - .022), .006, "RAILBRASS")
            block(m, a0, b0, *sorted((s * 1.33, s * 1.27)), FLOOR + .02, .85, "VN_DARKM", .012)
            if detail.LOD < 2:
                for i in range(int((b0 - a0) / .05)):
                    x = a0 + .025 + .05 * i
                    block(m, x - .017, x + .017, *sorted((s * 1.272, s * 1.264)), FLOOR + .05, .82, "VN_STEEL", .003)
            strip(a0, b0, WAIST, .05, .032, "VN_VENEER", .012)
            strip(a0, b0, WAIST + .038, .012, .014, "RAILBRASS", .003)
            strip(a0, b0, HEAD, .035, .026, "RAILBRASS", .008)
            pillars = [w for w in cuts if a0 + .05 < w < b0 - .05]
            if detail.LOD < 2:       # seams and screws between the windows
                for (p, q), (u, v) in zip(win, win[1:]):
                    if u - q < .5 and p > a0 and v < b0 and .05 < u - q:
                        c = (q + u) / 2
                        for z in (1.8, 2.17, 2.54):
                            stud(m, fr, c * flip, z, -inner(z), .007, "RAILBRASS")
            rack(m, r, a0 + .12, b0 - .12, s, inner) if b0 - a0 > 1.5 else None
        # Doors: two leaves in a casing, a long pane each, handles, the lamp and the works above.
        for d in doors:
            for k in (-1, 1):
                a, b = sorted((d + k * .01, d + k * dw))
                p, q = a + .14, b - .14
                y = lambda z: s * (side_y(z) - .098)
                bits = ((a, b, FLOOR, 1.3), (a, b, 2.4, 2.62), (a, p, 1.3, 2.4), (q, b, 1.3, 2.4))
                for u0, u1, v0, v1 in bits:
                    f = [(u0, y(v0), v0), (u1, y(v0), v0), (u1, y(v1), v1), (u0, y(v1), v1)]
                    m.face(f if s > 0 else f[::-1], "VN_ENAMEL", (.95, .93, .87))
                f = [(p, y(1.3) + s * .02, 1.3), (q, y(1.3) + s * .02, 1.3), (q, y(2.4) + s * .02, 2.4), (p, y(2.4) + s * .02, 2.4)]
                m.face(f if s > 0 else f[::-1], "VN_LENS")
                m.tube([(u, y(v) - s * .004, v) for u, v in ((p + .05, 1.3), (q - .05, 1.3), (q, 1.35), (q, 2.35), (q - .05, 2.4), (p + .05, 2.4), (p, 2.35), (p, 1.35), (p + .05, 1.3))], .013, "RAILBRASS", 7)
                block(m, a + .06, b - .06, *sorted((y(.9) + s * .005, y(.9) - s * .008)), FLOOR + .05, .98, "RAILBRASS", .004)
                h = d + k * .10
                m.tube([(h, y(1.4), 1.12), (h, y(1.4) - s * .05, 1.12), (h, y(1.4) - s * .05, 1.62), (h, y(1.4), 1.62)], .014, "RAILBRASS", 8)
                e = d + k * (dw + .035)
                block(m, e - .035, e + .035, *sorted((s * 1.40, s * 1.30)), FLOOR, HEAD, "VN_VENEER", .014)
                # What to hold on to: a brass pole from floor to ceiling beside every door.
                pole = d + k * (dw + .10)
                m.tube([(pole, s * .72, FLOOR), (pole, s * .72, 3.36)], .019, "RAILBRASS", 12)
                for z, u in ((FLOOR, 1), (3.33, -1)):
                    lathe(m, pole, s * .72, z, [(.045, 0), (.045, u * .01), (.028, u * .03), (.02, u * .035)][::u], "RAILBRASS", 14)
                for z in (FLOOR + .42, FLOOR + 1.02):
                    m.tube([(pole, s * .72, z), (pole, s * 1.33, z)], .014, "RAILBRASS", 8)
                slab(m, right(pole - .008) if k > 0 else left(pole + .008), rect(*((s * .76, s * 1.31) if (s > 0) == (k > 0) else (-s * 1.31, -s * .76))[::1] if False else sorted((s * .76 * (1 if k > 0 else -1), s * 1.31 * (1 if k > 0 else -1))), FLOOR + .06, FLOOR + .98), .016, "VN_VENEER", .006)
            block(m, d - dw - .07, d + dw + .07, *sorted((s * 1.38, s * 1.22)), 2.62, 2.80, "VN_VENEER", .014)
            fr2 = back_(1.22) if s > 0 else front(-1.22)
            slab(m, fr2, rect(-.42 + d * flip, .42 + d * flip, 2.655, 2.765, .02), .006, "VN_DARKM", .003)
            word = "HARBOUR" if s > 0 else "RINGWAY"
            tube_text(m, fr2, word, d * flip - text_wide(word, .055) / 2, 2.683, .055, "VN_GOLD", .0042, .008, n=5)
            lathe(m, 0, 0, 0, [], "VN_NEON", 3) if False else None
            slab(m, fr2, rect(d * flip + .50, d * flip + .62, 2.66, 2.76), .012, "VN_STEEL", .004)
            m.ball(d + flip * .56, s * 1.20, 2.71, .018, .012, .018, "VN_REDPAINT", 10, 8)
    # The ceiling: a curve of painted panels, brass ribs at the joints, a flat middle with the lamps and the air's slots.
    arc = [(inner(HEAD), HEAD), (1.24, 2.96), (1.08, 3.16), (.84, 3.31), (.55, 3.385), (.30, 3.40)]
    ring = arc + [(-y, z) for y, z in arc[::-1]]
    n = max(3, round((x1 - x0) / 1.15)) if detail.LOD < 2 else 1
    for i in range(n):
        a, b = x0 + (x1 - x0) * i / n, x0 + (x1 - x0) * (i + 1) / n
        t = r.uniform(.93, 1.0)
        for (y0, z0), (y1, z1) in zip(ring, ring[1:]):
            m.face([(a, y0, z0), (a, y1, z1), (b, y1, z1), (b, y0, z0)][::-1], "VN_ENAMEL", (t, t * .98, t * .91))
        if i and detail.LOD < 2:
            m.tube([(a, y * .994, z - .004) for y, z in ring], .010, "RAILBRASS" if i % 2 else "VN_ENAMEL", 6, (1, 1, 1) if i % 2 else (.9, .88, .8))
            for y, z in ((1.16, 3.05), (.7, 3.345)):
                for s in (-1, 1):
                    for k in (-.03, .03):
                        m.ball(a + k, s * y, z - .003, .007, .007, .005, "RAILBRASS", 6, 4)
    for s in (-1, 1):
        block(m, x0, x1, *sorted((s * .30, s * .34)), 3.36, 3.41, "VN_VENEER", .010)
    span = 2.3
    k = max(1, int((x1 - x0) / span))
    for i in range(k):               # lamps down the middle, a grille between two
        c = x0 + (x1 - x0) * (i + .5) / k
        venue_lamps.tube(m, venue_lamps.down(3.40), c - .55, c + .55, 0, .002, .075)
        for q in range(fine(7)):
            x = c + .78 + .045 * q
            if x < x1 - .1:
                block(m, x, x + .02, -.2, .2, 3.385, 3.40, "VN_STEEL", .004)
        for s in (-1, 1):
            if door_at(c) is None and detail.LOD < 2:  # a reading lamp under the rack's bracket
                lathe(m, c, s * 1.0, 2.655, [(0, .035), (.045, .03), (.05, .012), (.043, .012), (.0, .016)], "RAILBRASS", 16)
                lathe(m, c, s * 1.0, 2.655, [(.0, .012), (.034, .012)], "VN_BULB", 12)
    for d in doors:                  # rails with straps over the doors
        for s in (-1, 1):
            m.tube([(d - .82, s * .42, 2.62), (d + .82, s * .42, 2.62)], .014, "RAILBRASS", 8)
            for e in (-.8, .8):
                m.tube([(d + e, s * .42, 2.62), (d + e, s * .42, 3.38)], .012, "RAILBRASS", 7)
            for i in range(4 if detail.LOD < 2 else 0):
                x = d - .54 + .36 * i
                sw = r.uniform(-.02, .02)
                block(m, x - .013, x + .013, s * .42 - .004, s * .42 + .004, 2.47, 2.635, "IRON", .002)
                m.tube([(x + sw + .055 * math.cos(TAU * j / 14), s * .42, 2.42 + .055 * math.sin(TAU * j / 14)) for j in range(15)], .009, "VN_BONE", 7)
    for i, (x, y, looks) in enumerate(seat_places()):
        seat(m, r, x, y, looks)
    for b in range(BAYS):
        for s in (-1, 1):
            table(m, r, BAY0 + BAY * b + FACING / 2, s)
    ends(m, r, nose, x0, x1, doors, dw, inner)


def end_wall(m, r, x, f, cab, inner):
    """The wall across the carriage; f +1 looks along +x. A door in the middle with its own pane; notices, a hatch, an extinguisher."""
    fr = right(x) if f > 0 else left(x)
    half = 1.36
    slab(m, fr, [(-half, FLOOR), (half, FLOOR), (half, HEAD), (1.27, 2.97), (1.10, 3.175), (.85, 3.325), (.56, 3.40), (.3, 3.415), (-.3, 3.415), (-.56, 3.40), (-.85, 3.325), (-1.10, 3.175), (-1.27, 2.97), (-half, HEAD)], .02, "VN_ENAMEL", .004, 0, col=(.97, .95, .88))
    for s in (-1, 1):
        a, b = sorted((s * .50, s * 1.33))
        slab(m, fr, rect(a, b, .74, WAIST), .02, "VN_VENEER", .008, .02, col=(.82, .74, .7))
        slab(m, fr, rect(a + .08, b - .08, .86, WAIST - .1), .014, "VN_VENEER", .010, .04, col=(.88, .8, .74))
        slab(m, fr, rect(a, b, WAIST, WAIST + .05), .035, "VN_VENEER", .012, .02)
        slab(m, fr, rect(s * .47 - .05, s * .47 + .05, FLOOR, 2.72), .045, "VN_VENEER", .012, .018)
    slab(m, fr, rect(-.52, .52, 2.72, 2.82), .05, "VN_VENEER", .012, .018)
    # The door.
    for q in (rect(-.42, .42, FLOOR + .01, 1.5), rect(-.42, .42, 2.45, 2.72), rect(-.42, -.27, 1.5, 2.45), rect(.27, .42, 1.5, 2.45)):
        slab(m, fr, q, .012, "VN_ENAMEL", .004, .02, col=(.80, .77, .70))
    slab(m, fr, rect(-.27, .27, 1.5, 2.45), .004, "DARK", .001, .018)
    slab(m, fr, rect(-.27, .27, 1.5, 2.45), .003, "VN_LENS", .001, .026)
    m.tube([at(fr, a, b, .034) for a, b in ((-.22, 1.5), (.22, 1.5), (.27, 1.55), (.27, 2.4), (.22, 2.45), (-.22, 2.45), (-.27, 2.4), (-.27, 1.55), (-.22, 1.5))], .013, "RAILBRASS", 7)
    slab(m, fr, rect(-.36, .36, FLOOR + .06, FLOOR + .30), .006, "RAILBRASS", .003, .032)
    m.tube([at(fr, .34, 1.15, .03), at(fr, .34, 1.15, .085), at(fr, .34, 1.42, .085), at(fr, .34, 1.42, .03)], .013, "RAILBRASS", 8)
    if cab:
        emblem(m, fr, 0, 1.17, .13, .034)
        slab(m, fr, rect(-.30, .30, 2.50, 2.60, .015), .008, "VN_DARKM", .003, .032)
        tube_text(m, fr, "CREW", -text_wide("CREW", .05) / 2, 2.525, .05, "VN_GOLD", .004, .042, n=5)
    # Notices behind glass: the line's map, the rules of the company.
    for a, b, w, h, kind in ((-1.22, 1.78, .56, .42, 0), (.66, 1.82, .36, .5, 1)):
        slab(m, fr, rect(a, a + w, b, b + h), .014, "RAILBRASS", .005, .02)
        slab(m, fr, rect(a + .018, a + w - .018, b + .018, b + h - .018), .002, "VN_PAPER", .0005, .034, col=(.98, .95, .86))
        if detail.LOD < 2 and kind == 0:
            pts = [(a + .06, b + .1), (a + .16, b + .2), (a + .3, b + .2), (a + .4, b + .31), (a + .5, b + .31)]
            m.tube([at(fr, *p, .037) for p in pts], .004, "VN_REDPAINT", 4)
            m.tube([at(fr, *p, .037) for p in ((a + .3, b + .2), (a + .38, b + .1), (a + .5, b + .1))], .004, "VN_NAVY", 4)
            for p in pts + [(a + .38, b + .1), (a + .5, b + .1)]:
                stud(m, fr, *p, .036, .010, "DARK")
        elif detail.LOD < 2:
            for q in range(11):
                slab(m, fr, rect(a + .05, a + w - .05 - r.uniform(0, .1) * (q % 4 == 3), b + h - .1 - .033 * q, b + h - .09 - .033 * q), .001, "DARK", .0002, .036)
    if detail.LOD < 2:               # the extinguisher in its clamp
        k0 = len(m.v)
        lathe(m, 0, 0, 0, [(.0, 0), (.055, .005), (.06, .02), (.06, .36), (.045, .41), (.02, .43), (.02, .46), (.0, .465)], "VN_REDPAINT", 18)
        m.tube([(0, 0, .46), (.05, 0, .475)], .009, "IRON", 6)
        m.tube([(-.02, 0, .45), (-.06, .01, .42), (-.07, .02, .2)], .009, "IRON", 6)
        p = at(fr, .98, 0, .10)
        m.v[k0:] = [(p[0] + a, p[1] + b, FLOOR + .28 + c) for a, b, c in m.v[k0:]]


def ends(m, r, nose, x0, x1, doors, dw, inner):
    """Past the doors: benches along the walls where people with much luggage sit, a shelf for the big cases, the end wall."""
    end_wall(m, r, x0, 1, False, inner)
    end_wall(m, r, x1, -1, nose, inner)
    zones = [(x0 + .1, doors[0] - dw - .2)] + ([] if nose else [(doors[1] + dw + .2, x1 - .1)])
    for i, (a, b) in enumerate(zones):
        for s in (-1, 1):
            if (s > 0) == (i % 2 == 0):  # a bench along the wall
                n = int((b - a - .2) / .62)
                p = (a + b - n * .62) / 2
                block(m, p - .02, p + n * .62 + .02, *sorted((s * 1.30, s * .86)), FLOOR + .27, FLOOR + .33, "VN_DARKM", .012)
                for q in range(n + 1):
                    x = p + q * .62
                    if q % 2 == 0:
                        m.tube([(x, s * .92, FLOOR), (x, s * .92, FLOOR + .28)], .02, "VN_STEEL", 8)
                        lathe(m, x, s * .92, FLOOR, [(.05, 0), (.05, .01), (.022, .025)], "VN_STEEL", 12)
                for q in range(n):
                    c = p + (q + .5) * .62
                    t = r.uniform(.88, 1.04)
                    pad(m, (c, s * 1.07, FLOOR + .39), (.298, .225, .065), "VN_CRIMSON", 0, .34, 4, 3, (t, t, t), sag=.1)
                    pad(m, (c, s * 1.285, FLOOR + .70), (.298, .052, .23), "VN_CRIMSON", 0, .34, 4, 3, (t, t, t))
                m.tube([(p, s * 1.24, FLOOR + .965), (p + n * .62, s * 1.24, FLOOR + .965)], .015, "RAILBRASS", 8)
            else:                    # two shelves of brass bars with trunks on them
                for z in (FLOOR + .06, FLOOR + .92):
                    for q in range(6):
                        y = s * (.78 + .1 * q)
                        m.tube([(a + .3, y, z), (b - .1, y, z)], .012, "RAILBRASS", 7)
                    x = a + .65
                    while x < b - .45:
                        if r.random() < .85:
                            bag(m, r, x, s * 1.04, z + .013, r.choice((0, 0, 1)))
                            if r.random() < .5:
                                bag(m, r, x + .02, s * 1.03, z + .22, 0) if detail.LOD < 2 else None
                        x += .74
                for x in (a + .3, (a + b) / 2 + .1, b - .1):
                    m.tube([(x, s * .78, FLOOR), (x, s * .78, FLOOR + 1.35), (x, s * .84, FLOOR + 1.42), (x, s * 1.3, FLOOR + 1.42)], .019, "RAILBRASS", 9)
                m.tube([(a + .3, s * .78, FLOOR + 1.1), (b - .1, s * .78, FLOOR + 1.1)], .013, "RAILBRASS", 8)
