"""The Concord harbour garrison's pieces (VN_GA_*): plates over a dark core, ribs at even steps, corners cut at 45 degrees, gold used
sparingly, crimson cloth stretched between rails, the orbit star. Style: imperial-style.md. Placed by CityVenueGarrison.cpp.
Pieces look out along -Y; origin at the foot of their front unless said otherwise.
"""
import math
import random

from kit import Mesh
import venue_lamps
from venue_vehicle import carrier, ship_plate
from venue_shapes import (TAU, X, Y, Z, at, between, block, bulkhead_lamp, camera, cloth_panel, conduits, crate, downpipe, emblem, flat, front, hull, inset, lathe, left, lit_door, oblong_hull, pane, pipe_run, plates, prism, rect, right,
                          slab, star, stud, studs, sweep, tube_text, turn_about)

SKIN = [("VN_WHITE", 6), ("VN_GREY", 2)]
LOW = [("VN_GREY", 4), ("VN_DARKM", 1), ("VN_WHITE", 1)]


def octagon(R, turn=.5):
    return [(R * math.cos(TAU * (k + turn) / 8), R * math.sin(TAU * (k + turn) / 8)) for k in range(8)]


def lamp_slot(m, fr, x, z0, z1, w=.05, d=0.0):
    """A thin upright light sunk between two raised lips."""
    venue_lamps.tube(m, venue_lamps.turned(fr), z0, z1, -x, d, max(w, .025))
    for s in (-1, 1):
        a, b = sorted((x + s * w, x + s * (w + .045)))
        slab(m, fr, rect(a, b, z0 - .06, z1 + .06), .06, "VN_STEEL", .012, d)
    for a, b in ((z0 - .06, z0), (z1, z1 + .06)):
        slab(m, fr, rect(x - w, x + w, a, b), .06, "VN_STEEL", .012, d)


def cornice(m, x0, x1, y, z, y1, scale=1.0):
    """Stepped top: grey, gold line, a heavy white cap."""
    s = scale
    for o, a, b, mat in ((.06, 0, .10, "VN_GREY"), (.13, .10, .16, "VN_GOLD"), (.20, .16, .42, "VN_WHITE"), (.12, .42, .48, "VN_GREY")):
        block(m, x0, x1, y - o * s, y1, z + a * s, z + b * s, mat, .025)


def tall_window(m, fr, x, z0, z1, w=.42, d=0.0):
    """Narrow window in a deep splayed casing, cut top corners, one bar."""
    h, c = w / 2, w * .3
    slab(m, fr, rect(x - h - .16, x + h + .16, z0 - .16, z1 + .16, .12), .05, "VN_GREY", .015, d)
    o, i = rect(x - h - .11, x + h + .11, z0 - .11, z1 + .11, c * 1.2, "cd"), rect(x - h, x + h, z0, z1, c, "cd")
    n = len(o)
    for k in range(n):
        j = (k + 1) % n
        m.face([at(fr, *o[k], d + .13), at(fr, *o[j], d + .13), at(fr, *i[j], d + .055), at(fr, *i[k], d + .055)], "VN_WHITE")
        m.face([at(fr, *o[k], d + .04), at(fr, *o[j], d + .04), at(fr, *o[j], d + .13), at(fr, *o[k], d + .13)], "VN_WHITE")
    pane(m, fr, x - h, x + h, z0, z1 - c, d + .056)
    m.face([at(fr, *p, d + .056) for p in ((x - h, z1 - c), (x + h, z1 - c), (x + h - c, z1), (x - h + c, z1))], "VN_DARKM")
    slab(m, fr, rect(x - .015, x + .015, z0, z1), .03, "VN_STEEL", .006, d + .056)
    for q in (.36, .7):
        z = z0 + (z1 - z0) * q
        slab(m, fr, rect(x - h, x + h, z - .015, z + .015), .03, "VN_STEEL", .006, d + .056)
    slab(m, fr, rect(x - h - .2, x + h + .2, z0 - .24, z0 - .14), .2, "VN_WHITE", .025, d)
    slab(m, fr, rect(x - h - .17, x + h + .17, z1 + .13, z1 + .18), .24, "VN_GREY", .015, d)      # rain hood
    slab(m, fr, rect(x - h - .1, x + h + .1, z1 + .085, z1 + .11), .15, "VN_STEEL", .006, d)       # the armoured blind's roller
    for s in (-1, 1):
        slab(m, fr, rect(x + s * (h + .07) - .014, x + s * (h + .07) + .014, z0 - .02, z1 + .09), .15, "VN_STEEL", .004, d)
        slab(m, fr, [(x + s * h - .03, z0 - .36), (x + s * h + .03, z0 - .36), (x + s * h + .03, z0 - .22), (x + s * h - .03, z0 - .22)], .13, "VN_GREY", .01, d)
        for q in (.12, .5, .88):
            stud(m, fr, x + s * (h + .135), z0 + (z1 - z0) * q, d + .05, .014)


def rib_strip(m, fr, x, z0, z1, w=.17, d=.0, deep=.22):
    """A buttress rib: dark sides, white face with a groove, gold foot and head."""
    slab(m, fr, rect(x - w, x + w, z0, z1), deep, "VN_DARKM", .02, d)
    slab(m, fr, rect(x - w * .72, x + w * .72, z0 + .25, z1 - .2, w * .3), .05, "VN_WHITE", .015, d + deep)
    slab(m, fr, rect(x - .02, x + .02, z0 + .4, z1 - .4), .004, "DARK", .001, d + deep + .05)
    slab(m, fr, rect(x - w * 1.15, x + w * 1.15, z0, z0 + .2, .04, "cd"), deep + .07, "VN_GREY", .025, d)
    slab(m, fr, rect(x - w * 1.1, x + w * 1.1, z1 - .14, z1), deep + .06, "VN_GOLD", .025, d)


def wall(fin):
    """Four metres of curtain wall, 4.6 m high and a metre thick, both faces dressed; origin in its middle line."""
    r = random.Random(31 + fin)
    m = Mesh()
    w, t = 2.0, .5
    block(m, -w, w, -t, t, 0, 4.0, "VN_DARKM", .01)
    for side, fr in ((0, front(-t)), (1, ((0, t, 0), (-1, 0, 0), Z))):
        # battered foot in two steps
        slab(m, fr, rect(-w, w, 0, .5), .26, "VN_TREAD", .05)
        slab(m, fr, rect(-w, w, .5, .78), .17, "VN_GREY", .04)
        if fin and not side:
            plates(m, r, fr, -w, -1.05, .84, 3.9, SKIN, 1.1, deep=(.05, .10))
            plates(m, r, fr, 1.05, w, .84, 3.9, SKIN, 1.1, deep=(.05, .10))
            slab(m, fr, rect(-1.03, 1.03, .84, 3.9), .03, "VN_NAVY", .01)
            cloth_panel(m, fr, -.72, .72, 1.25, 3.55, d=.12, seed=4)
            for s in (-1, 1):
                lamp_slot(m, fr, s * .92, 1.3, 3.5, .022, .03)
        else:
            plates(m, r, fr, -w, w, .84, 3.9, SKIN if side == 0 else LOW + SKIN, 1.35, deep=(.04, .10))
        for s in (-1, 1):  # the joint between two panels is a rib; each brings a half
            k0 = len(m.v)
            rib_strip(m, fr, s * w, .5, 4.1, .2, 0, .24)
            m.v[k0:] = [(min(max(a, -w), w), b, c) for a, b, c in m.v[k0:]]
    for o, a, b, mat in ((.10, 3.95, 4.08, "VN_GREY"), (.17, 4.08, 4.15, "VN_GOLD"), (.26, 4.15, 4.42, "VN_WHITE"), (.16, 4.42, 4.6, "VN_GREY")):
        block(m, -w, w, -t - o, t + o, a, b, mat, .03)
    for i in range(3):  # sensor studs on the cap
        x = -1.4 + 1.4 * i
        lathe(m, x, 0, 4.6, [(.06, 0), (.06, .04), (.03, .06), (.03, .2), (.05, .22), (.05, .27), (.0, .29)], "VN_STEEL", 8)
    bk = ((0, t, 0), (-1, 0, 0), Z)
    pipe_run(m, r, bk, -w, w, 1.0, .16, .04)
    conduits(m, r, bk, -w, w, 3.3, .1, 3, 1.7)
    for x in (-w + .02, w - .02) if fin else (-w + .02,):  # sensor wires on leaning posts along the cap
        m.tube([(x, -.1, 4.6), (x, -.16, 4.95), (x, -.4, 5.3)], .022, "VN_STEEL", 6)
    for z, y in ((4.8, -.13), (4.95, -.16), (5.12, -.28), (5.28, -.385)):
        m.tube([(-w, y, z), (0, y, z - .02), (w, y, z)], .006, "IRON", 4)
    if fin:
        camera(m, front(-t), 1.5, 3.75, .1, -1)
        for i in range(9):  # rungs to the cap, inside
            z = .7 + .42 * i
            m.tube([at(bk, -.95, z, .06), at(bk, -.95, z, .22), at(bk, -.55, z, .22), at(bk, -.55, z, .06)], .014, "VN_STEEL", 5)
    else:
        downpipe(m, front(-t), -1.35, .5, 3.92, .1)
        bulkhead_lamp(m, bk, .9, 2.4, .1, s=1.2)
    oblong_hull(m, -w, w, -t - .26, t + .26, 0, 4.6)
    return m


def tower():
    """Corner tower: eight sides, two stacked drums and a gallery, 8.6 m to the platform."""
    r = random.Random(8)
    m = Mesh()
    for R, z0, z1, mat, b in ((3.15, 0, .5, "VN_TREAD", .06), (3.0, .5, .85, "VN_GREY", .05), (2.62, .85, 5.2, "VN_DARKM", .02), (2.9, 5.2, 5.34, "VN_GREY", .03), (3.0, 5.34, 5.42, "VN_GOLD", .02),
                              (3.12, 5.42, 5.75, "VN_WHITE", .05), (2.25, 5.75, 7.9, "VN_DARKM", .02), (2.55, 7.9, 8.02, "VN_GOLD", .02), (2.75, 8.02, 8.36, "VN_WHITE", .05), (2.6, 8.36, 8.6, "VN_GREY", .04)):
        prism(m, octagon(R), z0, z1, mat, b)
    for k in range(8):
        for R, z0, z1, lo in ((2.62, .9, 5.15, 1), (2.25, 5.8, 7.85, 0)):
            k0 = len(m.v)
            ap, h = R * math.cos(TAU / 16), R * math.sin(TAU / 16)
            fr = front(-ap)
            if lo and k % 2:
                plates(m, r, fr, -h + .14, h - .14, z0, 1.9, SKIN, 1.3, deep=(.04, .08))
                plates(m, r, fr, -h + .14, h - .14, 4.2, z1, SKIN, 1.6, deep=(.04, .08))
                tall_window(m, fr, 0, 2.35, 3.8, .36)
                for s in (-1, 1):
                    a, b = sorted((s * .42, s * (h - .14)))
                    plates(m, r, fr, a, b, 1.93, 4.17, SKIN, 1.5, deep=(.04, .08))
            else:
                plates(m, r, fr, -h + .14, h - .14, z0, z1, SKIN, 1.3, deep=(.04, .09))
                if not lo and k % 2 == 0:
                    slab(m, fr, rect(-.6, .6, 6.75, 7.15, .06), .14, "VN_GREY", .02)
                    venue_lamps.tube(m, fr, -.5, .5, 6.95, .14, .1)
            between(m, k0, turn_about(45 * k))
            c = octagon(R + .06)[k]
            k0 = len(m.v)
            rib_strip(m, front(0), 0, z0 - .02, z1, .13, 0, .16)
            g = math.degrees(math.atan2(c[1], c[0])) + 90
            f = turn_about(g)
            between(m, k0, lambda x, y, z: (lambda q: (q[0] + c[0] * .965, q[1] + c[1] * .965, z))(f(x, y, z)))
    for k in range(8):  # rail round the platform
        a, b = octagon(2.5)[k], octagon(2.5)[(k + 1) % 8]
        for z, q in ((9.0, .018), (9.5, .03)):
            m.tube([(*a, z), (*b, z)], q, "VN_STEEL", 7)
        m.tube([(*a, 8.6), (*a, 9.53)], .035, "VN_STEEL", 8)
    hull(m, octagon(3.1), 0, 8.6)
    return m


def gun():
    """Sky gun: turntable, yoke, armoured cheeks, two long barrels with jackets, ammunition drums, a sight."""
    r = random.Random(5)
    m = Mesh()
    lathe(m, 0, 0, 0, [(1.25, 0), (1.25, .12), (1.1, .16), (1.05, .3), (.8, .34), (.72, .62), (.0, .62)], "VN_GREY", 28)
    lathe(m, 0, 0, .16, [(1.12, 0), (1.12, .05), (1.06, .05)], "VN_GOLD", 28)
    for s in (-1, 1):
        fr = right(s * .5) if s > 0 else left(s * .5)
        q = [(-.6, .55), (.6, .55), (.5, 1.2), (.2, 1.75), (-.2, 1.75), (-.55, 1.25)]
        q = q if s > 0 else [(-a, b) for a, b in q][::-1]
        slab(m, fr, q, .16, "VN_WHITE", .035)
        for a, b in ((-.4, .7), (.4, .7), (0, 1.55), (-.35, 1.2), (.32, 1.2)):
            stud(m, fr, a, b, .16, .035)
        lathe_y(m, (s * .66, 0, 1.45), .2, .1, "VN_STEEL", s)
        k0 = len(m.v)
        x = s * .27
        lathe(m, 0, 0, 0, [(.17, -.9), (.19, -.85), (.19, .5), (.15, .55), (.15, .9), (.10, .95), (.10, 2.0), (.075, 2.05), (.06, 3.1), (.09, 3.12), (.09, 3.4), (.05, 3.4), (.045, 3.2)], "VN_STEEL", 16)
        for i in range(7):
            lathe(m, 0, 0, 1.05 + .13 * i, [(.10, 0), (.125, .01), (.125, .05), (.10, .06)], "VN_DARKM", 16)
        t = math.radians(52)
        between(m, k0, lambda a, b, c: (a + x, b * math.sin(t) - c * math.cos(t), 1.45 + b * math.cos(t) + c * math.sin(t)))
        k0 = len(m.v)
        lathe(m, 0, 0, 0, [(.0, 0), (.3, 0), (.34, .04), (.34, .34), (.3, .38), (.0, .38)], "VN_NAVY", 18)
        between(m, k0, lambda a, b, c: (s * (.78 + c), .28 + a, 1.0 + b))
    block(m, -.45, .45, -.2, .75, 1.15, 1.75, "VN_DARKM", .05)
    plates(m, r, ((0, .75, 0), (-1, 0, 0), Z), -.4, .4, 1.18, 1.72, SKIN, .5)
    block(m, -.16, .16, -.5, .0, 1.95, 2.2, "VN_GREY", .04)
    lathe_front(m, (0, -.5, 2.07), [(.1, 0), (.1, .1), (.08, .1), (.0, .04)], "VN_NEONBLUE")
    return m


def lathe_y(m, c, R, t, mat, s):
    k0 = len(m.v)
    lathe(m, 0, 0, 0, [(R, 0), (R, t * .6), (R * .7, t), (.0, t)], mat, 16)
    between(m, k0, lambda x, y, z: (c[0] + s * z, c[1] + s * x, c[2] + y))


def lathe_front(m, c, profile, mat, n=16):
    """Turned shape whose axis runs to -Y."""
    k0 = len(m.v)
    lathe(m, 0, 0, 0, profile, mat, n)
    between(m, k0, lambda x, y, z: (c[0] + x, c[1] - z, c[2] + y))


def dish():
    m = Mesh()
    lathe(m, 0, 0, 0, [(.8, 0), (.8, .15), (.5, .2), (.35, .9), (.42, .95), (.42, 1.1), (.0, 1.1)], "VN_GREY", 20)
    k0 = len(m.v)
    lathe(m, 0, 0, 0, [(.12, -.2), (.3, 0), (.8, .14), (1.25, .38), (1.6, .7), (1.63, .72), (1.6, .74), (1.22, .43), (.78, .19), (.3, .06), (.0, .04)], "VN_WHITE", 36)
    for k in range(3):
        g = TAU * k / 3
        m.tube([(1.1 * math.cos(g), 1.1 * math.sin(g), .36), (.06 * math.cos(g), .06 * math.sin(g), 1.5)], .025, "VN_STEEL", 6)
    lathe(m, 0, 0, 1.4, [(.05, 0), (.12, .03), (.12, .2), (.05, .26), (.0, .26)], "VN_GOLD", 12)
    for k in range(12):
        g = TAU * k / 12
        m.tube([(q * math.cos(g), q * math.sin(g), z - .03) for q, z in ((.3, 0), (.8, .14), (1.25, .38), (1.6, .7))], .02, "VN_STEEL", 5)
    t = math.radians(50)
    between(m, k0, lambda a, b, c: (a, b * math.sin(t) - c * math.cos(t), 1.5 + b * math.cos(t) + c * math.sin(t)))
    return m


def gatehouse():
    """Sixteen metres wide, the lane five metres clear, 9.5 m to the cap. Its front stands a metre before the wall's middle line."""
    r = random.Random(77)
    m = Mesh()
    y0, y1, lane, w = -1.0, 4.6, 2.5, 8.0
    for s in (-1, 1):
        # The block beside the lane: a wide foot, plated body, cut outer corner.
        a, b = (lane, w) if s > 0 else (-w, -lane)
        body = [(a, y0), (b - 1.0, y0), (b, y0 + 1.0), (b, y1), (a, y1)] if s > 0 else [(a + 1.0, y0), (b, y0), (b, y1), (a, y1), (a, y0 + 1.0)]
        prism(m, body, 0, 7.4, "VN_DARKM", .02)
        prism(m, inset(body, -.2), 0, .5, "VN_TREAD", .05)
        prism(m, inset(body, -.12), .5, .8, "VN_GREY", .04)
        fr = front(y0)
        x0, x1 = (lane + .05, w - 1.0) if s > 0 else (-w + 1.0, -lane - .05)
        c = 6.3 * s
        plates(m, r, fr, x0, x1, .86, 3.6, SKIN, 1.5, deep=(.05, .11), keep=lambda x, z: True)
        plates(m, r, fr, x0, x1, 3.62, 7.35, SKIN, 1.6, deep=(.03, .07))
        for x in (3.05 * s, 3.05 * s + 3.6 * s):
            rib_strip(m, fr, x, .8, 7.4, .2, .0, .3)
        # the cut corner
        k0 = len(m.v)
        cx, cy = s * (w - .5), y0 + .5
        fr2 = ((cx, cy, 0), ((.7071, .7071 * s, 0)), Z)
        plates(m, r, fr2, -.66, .66, .86, 7.35, SKIN, 1.4, deep=(.04, .09))
        # outer side and back
        sd = right(w) if s > 0 else left(-w)
        lo, hi = (y0 + 1.0, y1) if s > 0 else (-y1, -y0 - 1.0)
        plates(m, r, sd, lo, hi, .86, 7.35, SKIN, 1.7, deep=(.04, .09))
        bk = ((0, y1, 0), (-1, 0, 0), Z)
        lo, hi = (-w, -lane) if s > 0 else (lane, w)
        plates(m, r, bk, lo + .02, hi - .02, .86, 7.35, SKIN, 1.7, deep=(.04, .09))
        lit_door(m, bk, -s * 5.6, 1.4, 2.5, .1)
        tall_window(m, bk, -s * 5.6, 4.4, 6.2, .42, .1)
        # inside of the lane: ribbed, a sentry's window, a scanner post
        ln = right(-lane) if s < 0 else left(lane)
        sg = 1 if s < 0 else -1
        lo, hi = sorted((sg * y0, sg * y1))
        plates(m, r, ln, lo, hi, .3, 5.0, LOW, 1.6, deep=(.03, .06))
        for q in (.4, 2.2, 4.0):
            rib_strip(m, ln, sg * q, 0, 5.1, .14, .0, .14)
        for q in (1.3, 3.1):
            lamp_slot(m, ln, sg * q, 1.2, 3.6, .03, .06)
    # Bridge over the lane, a storey of command windows, stepped cap.
    block(m, -lane - .1, lane + .1, y0 - .35, y1, 5.1, 7.4, "VN_DARKM", .03)
    fr = front(y0 - .35)
    plates(m, r, fr, -lane, lane, 5.5, 5.95, SKIN, 1.4, deep=(.05, .09))
    slab(m, fr, rect(-lane - .1, lane + .1, 5.1, 5.42), .16, "VN_WHITE", .04)
    slab(m, fr, rect(-lane - .1, lane + .1, 5.42, 5.5), .12, "VN_GOLD", .02)
    for i in range(7):
        x = -2.1 + .7 * i
        slab(m, fr, rect(x - .29, x + .29, 6.1, 7.1, .08), .07, "VN_GREY", .02)
        pane(m, fr, x - .2, x + .2, 6.2, 7.0, .072)
        slab(m, fr, rect(x - .012, x + .012, 6.2, 7.0), .02, "VN_STEEL", .004, .072)
    for i in range(6):
        slab(m, fr, rect(-1.75 + .7 * i - .05, -1.75 + .7 * i + .05, 6.02, 7.2), .16, "VN_WHITE", .02)
    m.face([(-lane, y0 - .3, 5.09), (-lane, y1, 5.09), (lane, y1, 5.09), (lane, y0 - .3, 5.09)], "VN_GREY")
    for y in (.6, 2.6):
        block(m, -1.6, 1.6, y - .12, y + .12, 4.98, 5.1, "VN_DARKM", .02)
        venue_lamps.tube(m, venue_lamps.down(4.98), -1.5, 1.5, -y, 0, .08)
    bk = ((0, y1, 0), (-1, 0, 0), Z)
    plates(m, r, bk, -lane, lane, 5.1, 7.35, SKIN, 1.5)
    for x0, x1 in ((-w, -2.2), (-2.2, 2.2), (2.2, w)):
        o = .3 if abs(x0) < 3 and abs(x1) < 3 else 0
        cornice(m, x0, x1, y0 - o - .12, 7.4, y1 + .15, 1.5)
    block(m, -4.4, 4.4, y0 + .6, y1 - .5, 8.1, 9.1, "VN_DARKM", .03)
    plates(m, r, front(y0 + .6), -4.4, 4.4, 8.12, 9.08, SKIN, 1.7)
    cornice(m, -4.5, 4.5, y0 + .5, 9.05, y1 - .4, .9)
    # The orbit star on a shield of plate over the gate.
    fr = front(y0 - .75)
    slab(m, fr, rect(-1.35, 1.35, 6.85, 9.75, .5), .16, "VN_NAVY", .05, edge="VN_GOLD")
    slab(m, fr, rect(-1.2, 1.2, 7.0, 9.6, .45), .04, "VN_NAVY", .02, .16)
    emblem(m, fr, 0, 8.3, .62, .2, "medal")
    for s in (-1, 1):
        block(m, s * 1.1 - .12, s * 1.1 + .12, y0 - .76, y0 + .6, 8.3, 8.55, "VN_STEEL", .03)
        venue_lamps.beam(m, (s * 1.75, y0 - .62, 7.95), (-s * .1, -.62, -1), .19, .24, guard=3)
        venue_lamps.yoke(m, (s * 1.75, y0 - .62, 7.95), (-s * .1, -.62, -1), .19, (s * 1.75, y0 - .3, 8.12))
        m.tube([(s * 1.75, y0 - .3, 8.12), (s * 1.75, y0 + .2, 8.2)], .035, "VN_STEEL", 7)
    # What keeps it running: cameras, rain pipes, wiring in the lane, a call box, the unit's number, the leaf's rail in the ground
    fr = front(y0)
    for s in (-1, 1):
        camera(m, fr, s * 2.95, 5.0, .1, s)
        downpipe(m, fr, s * 6.75, .8, 7.3, .1)
        conduits(m, r, right(-lane) if s < 0 else left(lane), *sorted((-s * y0, -s * y1)), 4.35, .06, 3, 1.6 if s < 0 else None)
        conduits(m, r, ((0, y1, 0), (-1, 0, 0), Z), *sorted((s * (lane + .1), s * w)), 3.75, .1, 3, 2.0)
        bulkhead_lamp(m, fr, s * 6.05, 2.75, .12, s=1.5)
        for k in range(3):  # tie bolts down the sides of the lane
            for z in (.6, 1.6, 2.6, 3.6, 4.6):
                stud(m, right(-lane) if s < 0 else left(lane), -s * (.4 + 1.8 * k), z, .15, .03)
    slab(m, fr, rect(3.35, 3.8, 1.15, 1.75, .04), .16, "VN_GREY", .02, .05)
    pane(m, fr, 3.42, 3.73, 1.45, 1.68, .212, "VN_NEONBLUE")
    for i in range(6):
        slab(m, fr, rect(3.43 + .1 * (i % 3), 3.5 + .1 * (i % 3), 1.22 + .1 * (i // 3), 1.29 + .1 * (i // 3)), .012, "VN_STEEL", .004, .21)
    slab(m, fr, rect(-4.5, -3.35, 2.35, 2.8, .05), .05, "VN_NAVY", .012, .09, edge="VN_GOLD")
    tube_text(m, fr, "C-14", -4.36, 2.45, .25, "VN_GOLD", .014, .155, n=4)
    for y in (.95, 1.25):
        block(m, -lane, lane, y - .03, y + .03, 0, .025, "VN_STEEL", .006)
    for i in range(24):  # the grating across the lane
        x = -lane + 2 * lane * (i + .5) / 24
        block(m, x - .02, x + .02, -.35, .02, .0, .022, "IRON", .004)
    # Scanner arch at the walkers' side and a boom for wheels
    for s in (-1, 1):
        block(m, s * 2.28 - .1, s * 2.28 + .1, .15, .55, 0, 2.7, "VN_WHITE", .03)
        slab(m, right(s * 2.18 - .0) if s < 0 else left(s * 2.18), rect(*(sorted((.2 if s < 0 else -.2, .5 if s < 0 else -.5))), .3, 2.5), .02, "VN_NEONBLUE" if s < 0 else "VN_GREY", .004)
    lathe(m, 2.1, -.55, 0, [(.16, 0), (.16, .9), (.1, .95), (.1, 1.1), (.0, 1.1)], "VN_GREY", 12)
    m.tube([(2.1, -.55, 1.0), (1.7, -.55, 2.4), (1.0, -.55, 4.6)], .045, "VN_WHITE", 8)
    for t in (.2, .5, .8):
        p = [2.1 + (1.0 - 2.1) * t, -.55, 1.0 + 3.6 * t]
        m.ball(*p, .065, .065, .065, "VN_CRIMSON", 8, 6)
    for s in (-1, 1):
        oblong_hull(m, *sorted((s * 2.16, s * 8.1)), y0 - .1, y1 + .1, 0, 7.4)
    oblong_hull(m, -w, w, y0 - .4, y1, 5.1, 9.5)
    return m


def gate_leaf():
    """Armoured sliding leaf, pushed almost home into its block; 3 x 4.9 m, origin in the middle of its foot."""
    r = random.Random(14)
    m = Mesh()
    block(m, -1.5, 1.5, -.16, .16, .1, 4.9, "VN_DARKM", .03)
    for fr in (front(-.16), ((0, .16, 0), (-1, 0, 0), Z)):
        plates(m, r, fr, -1.42, 1.42, .2, 4.8, [("VN_GREY", 3), ("VN_WHITE", 1)], 1.3, deep=(.03, .06))
    for z in (1.0, 2.6, 4.2):
        block(m, -1.55, 1.55, -.24, .24, z - .1, z + .1, "VN_STEEL", .03)
    for x in (-1.1, 0, 1.1):
        k0 = len(m.v)
        lathe(m, 0, 0, 0, [(.0, -.1), (.12, -.1), (.12, .1), (.0, .1)], "VN_STEEL", 14)
        between(m, k0, lambda a, b, c, x=x: (x + a, c, .12 + b))
    oblong_hull(m, -1.5, 1.5, -.24, .24, 0, 4.9)
    return m


def panel():
    """Crimson cloth between two rails with the star on it, 1.5 x 3.2 m, hung on a wall; origin at its lower edge."""
    m = Mesh()
    cloth_panel(m, front(0), -.72, .72, .08, 3.2, d=.16, seed=2)
    hull(m, [], 0, 0)
    return m


def yard_banner():
    """Two posts, the cloth between their rails: stands free in the yard."""
    m = Mesh()
    for s in (-1, 1):
        prism(m, [(s * .98 + a, b) for a, b in octagon(.24)], 0, .22, "VN_GREY", .04)
        m.tube([(s * .98, 0, .2), (s * .98, 0, 4.9)], .06, "VN_STEEL", 10)
        lathe(m, s * .98, 0, 4.9, [(.07, 0), (.11, .04), (.11, .12), (.04, .2), (.0, .34)], "VN_GOLD", 10)
    m.tube([(-.98, 0, 1.02), (.98, 0, 1.02)], .035, "VN_GOLD", 8)
    m.tube([(-.98, 0, 4.72), (.98, 0, 4.72)], .035, "VN_GOLD", 8)
    cloth_panel(m, front(.0), -.74, .74, 1.12, 4.62, d=.0, seed=9)
    emblem(m, ((0, .02, 0), (-1, 0, 0), Z), 0, 2.95, .66, .02, "cloth")
    oblong_hull(m, -1.1, 1.1, -.14, .14, 0, 4.8)
    return m


def bay(level, kind="Bay"):
    """Four metres of barracks front: ribs at the joints, two tall windows, plates between; the ground floor is heavier."""
    low = level == "Ground"
    r = random.Random(41 + low * 7 + len(kind))
    m = Mesh()
    h, w = (4.4, 2.0) if low else (3.6, 2.0)
    fr = front(.0)
    foot = .7 if low else .3
    # The doors lead into the barracks (barracks_kit.py): nothing behind them, nor before.
    for a, b, z in ((-w, -.95, 0), (.95, w, 0), (-.95, .95, 2.7)) if kind == "Door" else ((-w, w, 0),):
        slab(m, fr, rect(a, b, z, h), .3, "VN_DARKM", .01, -.3)
        if z == 0:
            slab(m, fr, rect(a, b, 0, foot), .14, "VN_GREY" if low else "VN_WHITE", .04)
            if low:
                slab(m, fr, rect(a, b, 0, .32), .24, "VN_TREAD", .04)
    if kind == "Door":
        lit_door(m, fr, 0, 1.7, 2.7, .03, way=True)
        slab(m, fr, rect(-1.35, 1.35, 3.0, 3.16), .75, "VN_WHITE", .04)
        slab(m, fr, rect(-1.35, 1.35, 2.95, 3.0), .7, "VN_GOLD", .01)
        for s in (-1, 1):
            plates(m, r, fr, *sorted((s * 1.1, s * 1.8)), foot + .04, h - .5, SKIN, 1.1, deep=(.04, .08))
            bulkhead_lamp(m, fr, s * 1.42, 2.2, .1, s=1.2)
        plates(m, r, fr, -1.08, 1.08, 3.2, h - .5, SKIN, 1.4, deep=(.04, .08))
        slab(m, flat(0), [(-1.2, -.75), (1.2, -.75), (.95, .3), (-.95, .3)], .02, "VN_TREAD", .006)
    else:
        z0, z1 = foot + .55, h - .85
        for x in (-.85, .85):
            tall_window(m, fr, x, z0, z1, .46, .02)
        for a, b in ((-1.8, -1.28), (-.42, .42), (1.28, 1.8)):
            plates(m, r, fr, a, b, foot + .04, h - .5, SKIN, 1.0, deep=(.04, .09))
        for x in (-.85, .85):
            plates(m, r, fr, x - .42, x + .42, foot + .04, z0 - .26, SKIN, 1.0, deep=(.03, .06))
            plates(m, r, fr, x - .42, x + .42, z1 + .18, h - .5, SKIN, 1.0, deep=(.03, .06))
        if low:
            bulkhead_lamp(m, fr, 0, 2.3, .09)
    if kind == "Door":
        camera(m, fr, -1.95 + .25, h - .75, .06, 1)
        slab(m, fr, rect(1.22, 1.4, 1.15, 1.45, .02), .06, "VN_STEEL", .01, .08)
        slab(m, fr, rect(1.25, 1.37, 1.33, 1.42), .006, "VN_NEONBLUE", .002, .14)
        tube_text(m, fr, "H2", -1.62, h - 1.02, .22, "VN_GOLD", .013, .1, n=4)
    else:
        downpipe(m, fr, 1.62, foot if low else 0, h - .44, .05)
    conduits(m, r, fr, -w, w, h - .66, .06, 3, 1.5 if low else None)
    for i in range(9):  # brackets under the ledge
        x = -w + 2 * w * (i + .5) / 9
        slab(m, fr, [(x - .04, h - .62), (x + .04, h - .62), (x + .04, h - .44), (x - .04, h - .44)], .1, "VN_WHITE", .012, .0)
    for s in (-1, 1):
        k0 = len(m.v)
        rib_strip(m, fr, s * w, foot, h - .42, .19, 0, .26)
        m.v[k0:] = [(min(max(a, -w), w), b, c) for a, b, c in m.v[k0:]]
    cornice(m, -w, w, -.02, h - .45, .35)
    block(m, -w, w, -.1, .25, h, h + .45, "VN_WHITE", .03)
    block(m, -w, w, -.14, .29, h + .45, h + .52, "VN_GREY", .02)
    if kind == "Door":
        for s in (-1, 1):
            oblong_hull(m, *sorted((s * .95, s * w)), -.3, .35, 0, h + .5)
        oblong_hull(m, -.95, .95, -.3, .35, 2.7, h + .5)
    else:
        oblong_hull(m, -w, w, -.3, .35, 0, h + .5)
    return m


def corner(level):
    """The cut corner between two fronts: fills two metres each way from the corner; front-left as drawn."""
    low = level == "Ground"
    r = random.Random(3 + low)
    m = Mesh()
    h = 4.4 if low else 3.6
    c = 1.15
    plan = [(c, 0), (2.0, 0), (2.0, 2.0), (0, 2.0), (0, c)]
    prism(m, plan, 0, h, "VN_DARKM", .01)
    for q, z0, z1, mat in ((.14, 0, .7 if low else .3, "VN_GREY"), (.04, h - .45, h - .35, "VN_GREY"), (.11, h - .35, h - .29, "VN_GOLD"), (.18, h - .29, h - .03, "VN_WHITE"), (.10, h - .03, h + .45, "VN_WHITE"), (.14, h + .45, h + .52, "VN_GREY")):
        p = [(c + .4 * q, -q), (2.0, -q), (2.0, 2.0), (-q, 2.0), (-q, c + .4 * q)]
        prism(m, p, z0, z1, mat, .03)
    foot = .74 if low else .34
    plates(m, r, front(0), c, 1.8, foot, h - .5, SKIN, 1.1, deep=(.04, .08))
    plates(m, r, left(0), -1.8, -c, foot, h - .5, SKIN, 1.1, deep=(.04, .08))
    d = math.hypot(c, c) / 2
    fr = ((c / 2, c / 2, 0), (.7071, -.7071, 0), Z)
    plates(m, r, fr, -d + .1, d - .1, foot, h - .5, SKIN, 1.2, deep=(.04, .08))
    if not low:
        star(m, fr, 0, h * .55, .36, .03, "VN_GOLD", .1)
    for x in (-d, d):
        rib_strip(m, fr, x, foot - .1, h - .45, .1, -.03, .14)
    hull(m, plan, 0, h + .5)
    return m


def core():
    """Unit block that closes the house behind its plates (the rules stretch it)."""
    m = Mesh()
    m.box(-.5, .5, -.5, .5, 0, 1, "VN_DARKM")
    return m


def deck():
    """Unit roof slab; the rules stretch it."""
    m = Mesh()
    m.box(-.5, .5, -.5, .5, -.05, .06, "ROOF")
    return m


ROOM_TOP = 4.36


def ground_walls():
    """The command block's ground floor, wall by wall (plan drawings, counter-clockwise): front, cut corners, flanks with a way into the wings, back."""
    out = []
    for s in (-1, 1):
        a, b = sorted((s * 1.3, s * 5.6))
        out.append([(a, -1.4), (b, -1.4), (b, -1.1), (a, -1.1)])
    for s in (-1, 1):
        q = [(s * 5.6, -1.4), (s * 7.0, 0), (s * 6.75, .1), (s * 5.5, -1.12)]
        out.append(q if s > 0 else q[::-1])
    for s in (-1, 1):
        a, b = sorted((s * 6.72, s * 7.0))
        for y0, y1 in ((0, 1.45), (3.35, 13.0)):  # the doorways, 1.9 m wide, 2.4 m behind the front
            out.append([(a, y0), (b, y0), (b, y1), (a, y1)])
    out.append([(-7.0, 12.8), (7.0, 12.8), (7.0, 13.0), (-7.0, 13.0)])
    return out


def command():
    """The command block in the middle of the barracks: 14 m wide, 16.4 m high, in three set-backs, the way in under the star."""
    r = random.Random(101)
    m = Mesh()

    def tier(w, y0, y1, z0, z1, cut):
        p = [(-w + cut, y0), (w - cut, y0), (w, y0 + cut), (w, y1), (-w, y1), (-w, y0 + cut)]
        if z0 > 0:
            prism(m, p, z0, z1, "VN_DARKM", .02)
        else:  # its ground floor is the guard room and what lies behind it (barracks_kit.py)
            prism(m, p, ROOM_TOP, z1, "VN_DARKM", .02)
            for a in ground_walls():
                prism(m, a, 0, ROOM_TOP, "VN_DARKM", .01)
            prism(m, [(-1.35, y0), (1.35, y0), (1.35, y0 + .3), (-1.35, y0 + .3)], 3.3, ROOM_TOP, "VN_DARKM", .01)
        for q, a, b, mat in ((.06, z1 - .75, z1 - .6, "VN_GREY"), (.16, z1 - .6, z1 - .5, "VN_GOLD"), (.26, z1 - .5, z1 - .08, "VN_WHITE"), (.16, z1 - .08, z1 + .1, "VN_GREY")):
            prism(m, inset(p, -q), a, b, mat, .035)
        d = cut / math.sqrt(2)
        for s in (-1, 1):
            fr = ((s * (w - cut / 2), y0 + cut / 2, 0), (.7071, s * .7071, 0), Z)
            plates(m, r, fr, -d + .12, d - .12, z0 + .05, z1 - .8, SKIN, 1.5, deep=(.05, .1))
            sd = right(w) if s > 0 else left(-w)
            lo, hi = (y0 + cut, y1) if s > 0 else (-y1, -y0 - cut)
            plates(m, r, sd, lo + .02, hi - .02, max(z0, 4.9 if z0 == 0 else 0) + .05, z1 - .8, SKIN, 1.7, deep=(.05, .1))
        return front(y0)
    fr = tier(7.0, -1.4, 13.0, 0, 7.6, 1.4)
    for a in ground_walls()[:4]:
        x0, x1, y0 = min(x for x, _ in a), max(x for x, _ in a), min(y for _, y in a)
        if x1 - x0 > 2:
            prism(m, [(x0, y0 - .22), (x1, y0 - .22), (x1, y0 + .05), (x0, y0 + .05)], 0, .5, "VN_TREAD", .05)
        else:
            s = 1 if x0 > 0 else -1
            q = [(s * 5.55, -1.62), (s * 7.22, .05), (s * 7.0, .1), (s * 5.5, -1.36)]
            prism(m, q if s > 0 else q[::-1], 0, .5, "VN_TREAD", .05)
    # The way in: a deep mouth between two great ribs.
    slab(m, fr, rect(-2.3, 2.3, 3.32, 4.8, .7, "cd"), .22, "VN_WHITE", .06)
    for s in (-1, 1):
        slab(m, fr, rect(*sorted((s * 1.33, s * 2.3)), 0, 3.34), .22, "VN_WHITE", .06)
    slab(m, fr, rect(-1.95, 1.95, 3.35, 4.45, .6, "cd"), .05, "VN_NAVY", .02, .22, edge="VN_GOLD")
    for s in (-1, 1):
        slab(m, fr, rect(*sorted((s * 1.35, s * 1.95)), 0, 3.35), .05, "VN_NAVY", .02, .22, edge="VN_GOLD")
    lit_door(m, fr, 0, 2.6, 3.3, .24, cut=.5, way=True)
    emblem(m, fr, 0, 5.8, .56, .1, "medal")
    for s in (-1, 1):
        rib_strip(m, fr, s * 2.75, .4, 6.8, .3, 0, .5)
        rib_strip(m, fr, s * 5.35, .4, 6.8, .2, 0, .3)
        plates(m, r, fr, *sorted((s * 3.1, s * 5.1)), .55, 1.5, SKIN, 1.3, deep=(.04, .08))
        plates(m, r, fr, *sorted((s * 3.1, s * 5.1)), 4.9, 6.8, SKIN, 1.5, deep=(.04, .08))
        for x in (3.6, 4.6):
            tall_window(m, fr, s * x, 1.95, 4.45, .46, .02)
    plates(m, r, fr, -2.4, -.95, 4.95, 6.8, SKIN, 1.2)
    plates(m, r, fr, .95, 2.4, 4.95, 6.8, SKIN, 1.2)
    slab(m, flat(0), [(-3.2, -2.9), (3.2, -2.9), (2.4, -1.62), (1.3, -1.6), (1.3, -1.1), (-1.3, -1.1), (-1.3, -1.6), (-2.4, -1.62)], .022, "VN_TREAD", .006)
    fr = tier(5.4, .2, 12.0, 7.6, 12.4, 1.2)
    for x in (-3.4, -1.7, 0, 1.7, 3.4):
        tall_window(m, fr, x, 8.4, 11.0, .6, .02)
    for x in (-2.55, -.85, .85, 2.55):
        rib_strip(m, fr, x, 7.7, 11.6, .17, 0, .3)
    for s in (-1, 1):
        rib_strip(m, fr, s * 4.15, 7.7, 11.6, .17, 0, .3)
    fr = tier(3.6, 1.9, 10.6, 12.4, 16.4, .9)
    slab(m, fr, rect(-2.5, 2.5, 13.1, 14.9, .25), .16, "VN_GREY", .04)
    for i in range(6):  # the bridge: a band of screens and lit glass
        x = -2.05 + .82 * i
        pane(m, fr, x - .34, x + .34, 13.3, 14.7, .165, room=1 + i // 2)
        slab(m, fr, rect(x + .36, x + .46, 13.2, 14.8), .12, "VN_WHITE", .02, .16) if i < 5 else None
        slab(m, fr, rect(x - .34, x + .34, 13.98, 14.01), .02, "VN_STEEL", .004, .165)
    slab(m, fr, rect(-2.7, 2.7, 15.0, 15.14), .5, "VN_WHITE", .04)
    for s in (-1, 1):  # what closes the gap to the barracks' first bays
        for top in (4.4, 8.0):
            plates(m, r, front(0), *sorted((s * 7.02, s * 7.98)), top - 4.3 if top < 5 else 4.95, top - .5, SKIN, 1.4, deep=(.03, .07))
            cornice(m, *sorted((s * 7.0, s * 8.0)), -.02, top - .45, .35)
            block(m, *sorted((s * 7.0, s * 8.0)), -.1, .25, top, top + .5, "VN_WHITE", .03)
    for s in (-1, 1):
        fr = front(-1.4)
        camera(m, fr, s * 2.45, 4.9, .08, s)
        bulkhead_lamp(m, fr, s * 2.1, 1.0, .25, s=1.1)
        downpipe(m, fr, s * 4.88, .5, 6.75, .06)
        downpipe(m, front(.2), s * 3.78, 7.75, 11.55, .04)
        conduits(m, r, fr, *sorted((s * 3.05, s * 5.1)), 1.62, .08, 3, .9)
        for z in (4.2, 5.4, 6.4):
            stud(m, fr, s * 2.75, z, .56, .05)
        for i in range(9):  # brackets under the great ledges
            block(m, s * (.4 + .55 * i) - .05, s * (.4 + .55 * i) + .05, -1.62, -1.4, 6.72, 6.9, "VN_WHITE", .015)
            block(m, s * (.3 + .46 * i) - .04, s * (.3 + .46 * i) + .04, .02, .2, 11.52, 11.7, "VN_WHITE", .012)
        for z0, z1, x, y in ((7.7, 12.4, 5.48, 7.0), (12.5, 16.3, 3.68, 6.0)):  # rungs up the flanks
            n = int((z1 - z0) / .33)
            for q in (-.2, .2):
                m.tube([(s * x + s * .12, y + q, z0), (s * x + s * .12, y + q, z1 + .7)], .02, "VN_STEEL", 5)
            for i in range(n):
                m.tube([(s * x + s * .12, y - .2, z0 + .2 + .33 * i), (s * x + s * .12, y + .2, z0 + .2 + .33 * i)], .013, "VN_STEEL", 4)
    # flank floors behind the barracks' set-backs and the stair to the roof
    for s in (-1, 1):
        for z, y in ((7.72, .2), (12.52, 1.9)):
            w = 6.7 if z < 8 else 5.1
            m.tube([(s * w, y + 1.2, z + 1.0), (s * w, 11.5, z + 1.0)], .025, "VN_STEEL", 6)
            for k in range(6):
                q = y + 1.2 + (10.3 - y) * k / 5
                m.tube([(s * w, q, z), (s * w, q, z + 1.0)], .018, "VN_STEEL", 6)
    for a in ground_walls():
        hull(m, a, 0, ROOM_TOP)
    hull(m, [(-5.6, -1.6), (5.6, -1.6), (7.1, 0), (7.1, 13), (-7.1, 13), (-7.1, 0)], ROOM_TOP, 7.6)
    oblong_hull(m, -5.4, 5.4, .2, 12, 7.6, 12.4)
    oblong_hull(m, -3.6, 3.6, 1.9, 10.6, 12.4, 16.4)
    return m


def mast():
    """Sensor mast on the command block, 11 m: a plated foot, three fins, rings, two small dishes, a lamp at the tip."""
    m = Mesh()
    prism(m, octagon(1.25), 0, .6, "VN_GREY", .05)
    prism(m, octagon(.9), .6, 2.2, "VN_WHITE", .08)
    prism(m, octagon(1.0), 2.2, 2.34, "VN_GOLD", .03)
    m.tube([(0, 0, 2.3), (0, 0, 7), (0, 0, 11)], [.26, .17, .05], "VN_STEEL", 12)
    for k in range(3):
        g = TAU * k / 3 + .5
        c, s = math.cos(g), math.sin(g)
        fr = ((-s * .03, c * .03, 0), (c, s, 0), Z)
        slab(m, fr, [(.15, 2.4), (.85, 2.4), (.62, 3.4), (.4, 6.4), (.16, 7.4)], .06, "VN_WHITE", .02)
    for z, q in ((4.4, .7), (6.2, .52), (8.0, .36)):
        m.tube([(q * math.cos(TAU * k / 20), q * math.sin(TAU * k / 20), z) for k in range(21)], .035, "VN_GOLD", 7)
        for k in range(3):
            g = TAU * k / 3 + 1.5
            m.tube([(0, 0, z), (q * math.cos(g), q * math.sin(g), z)], .025, "VN_STEEL", 6)
    for s, z in ((-1, 5.3), (1, 7.0)):
        k0 = len(m.v)
        lathe(m, 0, 0, 0, [(.05, -.1), (.3, .02), (.5, .16), (.52, .18), (.3, .06), (.0, .03)], "VN_WHITE", 20)
        lathe(m, 0, 0, .03, [(.03, 0), (.02, .3), (.0, .32)], "VN_GOLD", 8)
        between(m, k0, lambda a, b, c, s=s, z=z: (s * (.45 + c), a, z + b))
        m.tube([(0, 0, z), (s * .4, 0, z)], .04, "VN_STEEL", 7)
    for k in range(4):
        z = 8.7 + .5 * k
        m.tube([(-.5 + .08 * k, 0, z), (.5 - .08 * k, 0, z)], .014, "VN_STEEL", 5)
    venue_lamps.beacon(m, 0, 0, 11.0, 1.3)
    return m


def wing_shell(m, r, w, deep=9.0, H=4.6):
    """Roof, back and joints of a wing's bay; the front is open for the caller."""
    m.box(-w, w, .0, deep, H, H + .22, "ROOF")
    m.face([(-w, deep, 0), (-w, deep, H), (w, deep, H), (w, deep, 0)], "VN_DARKM")
    m.face([(-w, 0, .02), (w, 0, .02), (w, deep, .02), (-w, deep, .02)], "VN_TREAD")
    m.face([(-w, 0, H - .01), (-w, deep, H - .01), (w, deep, H - .01), (w, 0, H - .01)], "VN_DARKM")
    fr = front(0)
    for s in (-1, 1):
        k0 = len(m.v)
        rib_strip(m, fr, s * w, 0, H, .3, 0, .4)
        slab(m, fr, rect(s * w - .34, s * w + .34, 0, H), .5, "VN_GREY", .03, -.5)
        m.v[k0:] = [(min(max(a, -w), w), b, c) for a, b, c in m.v[k0:]]
    block(m, -w, w, -.1, .5, H - .75, H, "VN_DARKM", .02)
    plates(m, r, front(-.1), -w + .32, w - .32, H - .7, H - .05, SKIN, 1.6, deep=(.04, .08))
    cornice(m, -w, w, -.12, H, .6, 1.1)
    conduits(m, r, front(-.1), -w + .3, w - .3, H - .92, -.02, 3)
    for y in (3.4, 3.62):  # ducts and cable trays under the roof
        m.tube([(-w, y, H - .42), (w, y, H - .42)], .09 if y < 3.5 else .04, "VN_STEEL", 9)
    k = max(2, int(w * 1.5))
    for i in range(k):
        x = -w + 2 * w * (i + .5) / k
        block(m, x - .02, x + .02, 3.28, 3.68, H - .54, H - .01, "IRON", .004)
        block(m, x - .16, x + .16, 1.05, 1.35, H - .24, H - .02, "VN_STEEL", .02)
        venue_lamps.beam(m, (x, 1.2, H - .4), (0, 0, -1), .13, .14, guard=2, fins=3)
    for y in (2.0, 5.0):
        block(m, -w, w, y - .12, y + .12, H - .3, H, "VN_GREY", .02)
        venue_lamps.tube(m, venue_lamps.down(H - .06), -w + .4, w - .4, -y - .36, 0, .08)


def wing_end():
    """What closes a wing at its end: nine metres of plating, 4.6 m high."""
    r = random.Random(52)
    m = Mesh()
    w, H = 4.75, 4.6
    fr = front(0)
    slab(m, fr, rect(-w, w, 0, H), .2, "VN_DARKM", .01, -.2)
    slab(m, fr, rect(-w, w, 0, .5), .14, "VN_GREY", .04)
    plates(m, r, fr, -w + .2, w - .2, .54, H - .1, SKIN, 1.7, deep=(.04, .09))
    for x in (-w + .1, -1.5, 1.5, w - .1):
        rib_strip(m, fr, x, .4, H - .05, .16, 0, .2)
    cornice(m, -w - .1, w + .1, -.04, H, .3, 1.1)
    bulkhead_lamp(m, fr, 0, 2.7, .09, s=1.4)
    conduits(m, r, fr, -w, w, 3.7, .08, 3, 1.6)
    downpipe(m, fr, -4.2, .5, H - .1, .08)
    camera(m, fr, 4.1, 3.9, .08, -1)
    oblong_hull(m, -w, w, -.2, .2, 0, H)
    return m


def rifle(m, x, y, z, lean=0.0, s=1.0):
    """A racked carbine, muzzle up."""
    k0 = len(m.v)
    block(m, -.03, .03, -.05, .05, .0, .26, "VN_DARKM", .012)
    block(m, -.028, .028, -.06, .035, .26, .62, "VN_GREY", .012)
    block(m, -.022, .022, -.13, -.06, .34, .5, "VN_DARKM", .01)
    block(m, -.024, .024, -.03, .03, .62, .86, "VN_DARKM", .01)
    m.tube([(0, 0, .86), (0, 0, 1.06)], .013, "VN_STEEL", 7)
    block(m, -.016, .016, .035, .065, .4, .56, "VN_GOLD", .006)
    c, q = math.cos(lean), math.sin(lean)
    between(m, k0, lambda a, b, h: (x + s * a, y + s * (b * c + h * q), z + s * (h * c - b * q)))


def armoury(kind):
    """The open armoury, four metres a bay: racks of carbines, armour on stands, the issue desk."""
    r = random.Random({"Rack": 1, "Suits": 2, "Desk": 3}[kind])
    m = Mesh()
    w, wall_y = 2.0, 4.2
    wing_shell(m, r, w)
    bk = front(wall_y)
    slab(m, bk, rect(-w, w, 0, 4.6), .1, "VN_DARKM", .01, -.1)
    plates(m, r, bk, -w, w, 2.5, 4.4, SKIN + [("VN_NAVY", 2)], 1.4)
    if kind == "Rack":
        for x in (-1.0, 1.0):  # wall racks, each with a lit header
            slab(m, bk, rect(x - .9, x + .9, .25, 2.4, .1), .1, "VN_GREY", .02)
            venue_lamps.tube(m, bk, x - .8, x + .8, 2.19, .02, .08)
            for i in range(7):
                if r.random() < .9:
                    rifle(m, x - .69 + .23 * i, wall_y - .26, .62)
            for z in (.55, 1.35):
                block(m, x - .8, x + .8, wall_y - .36, wall_y - .08, z - .06, z, "VN_STEEL", .01)
        crate(m, r, -1.1, 2.2, 0, 1.2, .7, .62)
        crate(m, r, -1.05, 2.2, .62, .8, .6, .42, "VN_NAVY")
        crate(m, r, 1.0, 1.9, 0, 1.0, .7, .55, "VN_WHITE")
        for i in range(4):
            lathe(m, .7 + .19 * i, 1.85, .55, [(.07, 0), (.07, .22), (.04, .27), (.0, .3)], "VN_GOLD" if i % 2 else "VN_GREY", 10)
    elif kind == "Suits":
        for x in (-1.25, 0, 1.25):
            slab(m, bk, rect(x - .5, x + .5, .1, 2.4, .14), .06, "VN_NAVY", .015, edge="VN_GOLD")
            prism(m, [(x + a, wall_y - .55 + b) for a, b in octagon(.42)], 0, .16, "VN_GREY", .03)
            armour_stand(m, x, wall_y - .55, .16)
            venue_lamps.tube(m, venue_lamps.down(2.46), x - .35, x + .35, -wall_y + .27, 0, .04)
        block(m, -1.6, 1.6, 1.4, 1.9, .42, .5, "PLANKS", .02)
        for x in (-1.3, 1.3):
            block(m, x - .05, x + .05, 1.45, 1.85, 0, .42, "VN_DARKM", .015)
    else:
        block(m, -w + .35, w - .35, .9, 1.6, 0, 1.02, "VN_DARKM", .03)
        plates(m, r, front(.9), -w + .38, w - .38, .1, .98, SKIN, 1.1, deep=(.03, .06))
        block(m, -w + .3, w - .3, .78, 1.68, 1.02, 1.1, "VN_STEEL", .02)
        rows = ((-1.2, .5), (0.1, .0), (1.1, .3))
        k0 = len(m.v)
        rifle(m, 0, 0, 0)
        between(m, k0, lambda a, b, c: (-1.3 + c, 1.2 + b, 1.13 + a))
        for x, _ in rows[1:]:
            slab(m, ((x, 1.4, 1.1), X, Z), rect(-.28, .28, .08, .5, .04), .04, "VN_DARKM", .012, edge="VN_STEEL")
            pane(m, ((x, 1.4, 1.1), X, Z), -.24, .24, .12, .46, .042, "VN_NEONBLUE")
        for i in range(3):  # shelves of boxes
            z = .4 + .7 * i
            block(m, -1.7, 1.7, wall_y - .5, wall_y, z, z + .05, "VN_STEEL", .01)
            x = -1.6
            while x < 1.4:
                q, h = r.uniform(.2, .45), r.uniform(.2, .5)
                block(m, x, x + q, wall_y - .45, wall_y - .08, z + .05, z + .05 + h, r.choice(("VN_GREY", "VN_NAVY", "VN_WHITE", "PLANKS")), .02)
                x += q + r.uniform(.03, .12)
        star(m, bk, 0, 3.45, .5, .05, "VN_GOLD", .08)
    for x in (-1, 1):
        oblong_hull(m, *sorted((x * w, x * (w - .32))), -.4, .5, 0, 4.0)
    oblong_hull(m, -w, w, 0, 9.0, 4.0, 4.8)
    oblong_hull(m, -w, w, wall_y - (1.0 if kind == "Suits" else .5), 9.0, 0, 4.0)
    if kind == "Desk":
        oblong_hull(m, -w + .3, w - .3, .78, 1.68, 0, 1.1)
    elif kind == "Suits":
        oblong_hull(m, -1.6, 1.6, 1.4, 1.9, 0, .5)
    else:
        oblong_hull(m, -1.7, -.5, 1.8, 2.6, 0, 1.04)
        oblong_hull(m, .5, 1.5, 1.5, 2.3, 0, .85)
    return m


def armour_stand(m, x, y, z):
    """City guard's plate on a post: greaves, coat, breastplate, shoulders, helmet with its slit."""
    m.tube([(x, y, z), (x, y, z + 1.55)], .03, "VN_STEEL", 8)
    for s in (-1, 1):
        lathe(m, x + s * .11, y, z, [(.07, 0), (.085, .05), (.075, .1), (.07, .42), (.085, .46), (.08, .56), (.05, .6)], "VN_WHITE", 12)
        lathe(m, x + s * .11, y, z + .5, [(.075, 0), (.095, .15), (.10, .35), (.08, .38)], "VN_NAVY", 12)
        for i in range(3):  # shoulder plates, one over the other
            m.grid(lambda u, v, i=i, s=s: (x + s * (.2 + (.15 + .012 * i) * math.sin(math.pi * .52 * v)), y + (.13 + .01 * i) * math.cos(math.pi * u) * (.5 + .5 * v), z + 1.42 - .07 * i - .16 * (1 - math.cos(math.pi * .52 * v)) + .02), 10, 5, "VN_WHITE" if i != 1 else "VN_GOLD")
        lathe(m, x + s * .34, y, z + .72, [(.05, 0), (.06, .05), (.055, .28), (.065, .3), (.06, .46), (.03, .5)], "VN_WHITE", 10)
    k0 = len(m.v)
    lathe(m, 0, 0, 0, [(.17, .72), (.2, .8), (.165, .98), (.2, 1.14), (.235, 1.3), (.2, 1.44), (.09, 1.5), (.08, 1.56)], "VN_WHITE", 20)
    lathe(m, 0, 0, 0, [(.185, .84), (.2, .86), (.2, .92), (.18, .94)], "VN_GOLD", 20)
    lathe(m, 0, 0, 0, [(.24, .42), (.215, .6), (.19, .8)], "VN_CRIMSON", 22)
    between(m, k0, lambda a, b, c: (x + a, y + b * .72, z + c))
    k0 = len(m.v)
    lathe(m, 0, 0, 1.55, [(.09, 0), (.125, .05), (.135, .14), (.125, .22), (.08, .29), (.0, .31)], "VN_WHITE", 18)
    between(m, k0, lambda a, b, c: (x + a * .9, y + b * 1.1, z + c))
    fr = front(y - .135, x)
    slab(m, fr, rect(-.09, .09, z + 1.68, z + 1.71), .02, "G_VISOR", .004)
    slab(m, fr, rect(-.012, .012, z + 1.58, z + 1.88), .03, "VN_GOLD", .006)
    star(m, front(y - .165, x), 0, z + 1.24, .075, .012, "VN_GOLD", .0)


def vehicle_bay(kind):
    """Seven metres: a great roller door shut, half up, or open on a carrier under repair."""
    r = random.Random({"Shut": 5, "Half": 6, "Open": 7}[kind])
    m = Mesh()
    w, H = 3.5, 4.6
    wing_shell(m, r, w)
    fr = front(.25)
    a, top = w - .62, 3.85
    for s in (-1, 1):
        slab(m, front(0), rect(*sorted((s * a, s * (w - .28))), 0, top), .12, "VN_WHITE", .03, -.1)
        for i in range(5):  # chevrons cut into the post in steel, no paint
            z = .5 + .65 * i
            slab(m, front(0), rect(*sorted((s * (a + .05), s * (w - .34))), z, z + .1), .03, "VN_STEEL", .01, .02)
    lift = {"Shut": 0, "Half": 1.9, "Open": 3.5}[kind]
    n = 8
    ph = top / n
    for i in range(n):
        z = lift + ph * i
        if z >= top - .05:
            break
        z1 = min(top, z + ph - .02)
        slab(m, fr, rect(-a, a, z, z1), .1, "VN_GREY", .025)
        for k in range(5):
            x = -a + 2 * a * (k + .5) / 5
            if z1 - z > .3:
                slab(m, fr, rect(x - .5, x + .5, z + .1, z1 - .08, .05), .03, "VN_WHITE" if i in (4, 5) else "VN_GREY", .012, .1)
    if kind == "Shut":
        star(m, fr, 0, 2.45, .95, .03, "VN_GOLD", .135)
    slab(m, fr, rect(-a, a, lift, lift + .12), .16, "VN_STEEL", .03)
    bk = front(8.6)
    plates(m, r, bk, -w, w, .1, 4.4, LOW + SKIN, 1.8)
    if kind != "Shut":
        carrier(m, r, 0.0, 4.9)
        crate(m, r, -2.55, 1.6, 0, .9, .7, .8, "VN_NAVY")
        for i in range(3):
            lathe(m, 2.45 + .1 * i, 1.4 + .62 * i, 0, [(.27, 0), (.29, .05), (.29, .3), (.3, .32), (.29, .34), (.29, .82), (.26, .87), (.0, .87)], "VN_GREY" if i else "VN_CRIMSON", 16)
        for i in range(3):  # hoses on the wall
            q = -2.9 + .5 * i
            m.tube([(q + .17 * math.cos(g), 8.45, 2.2 + .22 * math.sin(g)) for g in [TAU * k / 16 for k in range(17)]], .025, "CABLE", 6)
    if kind == "Open":
        for x in (-1, 1):
            oblong_hull(m, *sorted((x * w, x * a)), -.4, .5, 0, 4.0)
        oblong_hull(m, -w, w, 0, 9.0, 4.0, 4.8)
        oblong_hull(m, -w, w, 8.4, 9.0, 0, 4.0)
        oblong_hull(m, -1.5, 1.5, 2.0, 7.8, 0, 2.55)
        oblong_hull(m, -3.0, -2.1, 1.2, 2.0, 0, .8)
        oblong_hull(m, 2.1, 3.0, 1.0, 3.0, 0, .87)
    else:
        oblong_hull(m, -w, w, -.1, 9.0, 0, 4.8)
    return m


def floor_star():
    """The orbit star of the drill square: metal strips let into the stones, eight metres across."""
    m = Mesh()
    prism(m, octagon(4.9), .0, .045, "VN_TREAD", .012)
    for R0, R1, mat in ((4.55, 4.7, "VN_GOLD"), (4.05, 4.45, "VN_GREY")):
        a, b = octagon(R1), octagon(R0)
        for k in range(8):
            j = (k + 1) % 8
            slab(m, flat(.0), [b[k], a[k], a[j], b[j]], .058, mat, .008)
    emblem(m, flat(.0), 0, 0, 2.33, .046, "medal")
    for k in range(8):
        g = TAU * (k + .5) / 8
        fr = ((0, 0, 0), (math.cos(g), math.sin(g), 0), (-math.sin(g), math.cos(g), 0))
        slab(m, fr, [(5.05, -.12), (6.4, 0), (5.05, .12)], .05, "VN_GREY", .01)
    hull(m, [], 0, 0)
    return m


def dummy():
    """Striking post for the saber drill: a padded body on a spring, three arms, all of it hacked about."""
    r = random.Random(4)
    m = Mesh()
    prism(m, octagon(.45), 0, .1, "VN_GREY", .03)
    lathe(m, 0, 0, .1, [(.1, 0), (.1, .1), (.06, .14), (.06, .5)], "VN_STEEL", 12)
    for i in range(6):
        lathe(m, 0, 0, .16 + .06 * i, [(.075, 0), (.1, .015), (.1, .035), (.075, .05)], "VN_STEEL", 12)
    lathe(m, 0, 0, .55, [(.14, 0), (.2, .06), (.19, .4), (.23, .75), (.17, .95), (.08, 1.0)], "VN_SACK", 18)
    for z in (.72, .98, 1.24, 1.4):
        lathe(m, 0, 0, z, [(.215, 0), (.225, .01), (.225, .035), (.215, .045)], "VN_DARKM", 18)
    lathe(m, 0, 0, 1.55, [(.06, 0), (.11, .06), (.12, .16), (.09, .27), (.0, .31)], "VN_CRIMSON", 14)
    for g, z in ((.3, 1.3), (2.5, 1.12), (4.4, .85)):
        c, s = math.cos(g), math.sin(g)
        m.tube([(.15 * c, .15 * s, z), (.62 * c, .62 * s, z + .04)], .035, "WOODPOLE", 8)
        m.tube([(.5 * c, .5 * s, z + .03), (.6 * c, .6 * s, z + .04)], .046, "ROPE", 8)
    for i in range(14):  # cuts with straw standing out
        g, z = r.uniform(0, TAU), r.uniform(.8, 1.4)
        m.tube([(.2 * math.cos(g), .2 * math.sin(g), z), (.29 * math.cos(g + .1), .29 * math.sin(g + .1), z - .04)], .005, "WICKER", 4)
    return m


def rack():
    """Free-standing arms rack: practice sabers one side, carbines the other. 2 m."""
    r = random.Random(3)
    m = Mesh()
    for x in (-1.0, 1.0):
        block(m, x - .05, x + .05, -.32, .32, 0, .1, "VN_GREY", .02)
        block(m, x - .045, x + .045, -.05, .05, .1, 1.5, "VN_WHITE", .015)
        block(m, x - .06, x + .06, -.07, .07, 1.5, 1.56, "VN_GOLD", .015)
    for z in (.4, 1.2):
        block(m, -1.0, 1.0, -.16, .16, z - .04, z, "VN_STEEL", .01)
    block(m, -1.0, 1.0, -.03, .03, 1.38, 1.46, "VN_GREY", .012)
    for i in range(8):
        x = -.84 + .24 * i
        rifle(m, x, -.13, .4, .0, .95)
        if r.random() < .85:
            y = .13
            m.tube([(x, y, .42), (x + .01, y + .02, .8), (x, y, 1.2)], [.012, .016, .017], "VN_STEEL", 6)
            m.tube([(x - .06, y, 1.2), (x + .06, y, 1.2)], .012, "VN_GOLD", 6)
            m.tube([(x, y, 1.2), (x, y, 1.38)], .016, "VN_CRIMSON", 7)
    return m


def crate_piece():
    m = Mesh()
    crate(m, random.Random(1), 0, 0, 0, 1.15, .8, .78, "VN_GREY")
    star(m, front(-.39), 0, .42, .13, .012, "VN_GOLD", .02)
    return m


def bollard():
    """Knee-high lamp of the yard: a cut post with a light slot on each side."""
    m = Mesh()
    prism(m, octagon(.24), 0, .1, "VN_GREY", .03)
    prism(m, octagon(.17), .1, .92, "VN_WHITE", .02)
    prism(m, octagon(.2), .92, .98, "VN_GOLD", .015)
    prism(m, octagon(.22), .98, 1.1, "VN_GREY", .04)
    for k in range(4):
        k0 = len(m.v)
        lamp_slot(m, front(-.155), 0, .5, .84, .028)
        between(m, k0, turn_about(90 * k))
    return m


def roof_gear():
    """What stands on a barracks roof: air plant with fans, pipes, a water tank, aerials."""
    r = random.Random(19)
    m = Mesh()
    block(m, -2.4, .6, -1.2, 1.2, .15, 1.5, "VN_GREY", .05)
    for fr, a in ((front(-1.2), (-2.35, .55)), (((0, 1.2, 0), (-1, 0, 0), Z), (-.55, 2.35))):
        plates(m, r, fr, *a, .2, 1.45, LOW + SKIN, 1.0)
    for x in (-1.65, -.2):
        lathe(m, x, 0, 1.5, [(.62, 0), (.62, .16), (.56, .2), (.52, .1)], "VN_STEEL", 24)
        lathe(m, x, 0, 1.52, [(.0, .02), (.52, .02)], "DARK", 24)
        for k in range(6):
            g = TAU * k / 6
            m.face([(x, 0, 1.6), (x + .5 * math.cos(g), .5 * math.sin(g), 1.57), (x + .5 * math.cos(g + .5), .5 * math.sin(g + .5), 1.62)], "VN_DARKM")
    lathe(m, 1.9, .1, .1, [(.7, 0), (.75, .05), (.75, 1.6), (.66, 1.75), (.2, 1.95), (.0, 1.95)], "VN_WHITE", 24)
    for z in (.5, 1.1):
        lathe(m, 1.9, .1, z, [(.76, 0), (.78, .02), (.78, .06), (.76, .08)], "VN_STEEL", 24)
    m.tube([(.6, -.5, .6), (1.3, -.5, .6), (1.35, -.2, .6)], .07, "PIPE", 9)
    m.tube([(-2.2, 1.6, 0), (-2.2, 1.6, 4.2)], [.05, .02], "VN_STEEL", 8)
    for k in range(4):
        m.tube([(-2.6 + .06 * k, 1.6, 2.6 + .4 * k), (-1.8 - .06 * k, 1.6, 2.6 + .4 * k)], .012, "VN_STEEL", 5)
    return m


def carrier_piece():
    """The carrier parked in the yard, with what its crew hangs on it."""
    r = random.Random(12)
    m = Mesh()
    carrier(m, r, 0, 0)
    first = len(m.f)
    for s in (-1, 1):
        lathe(m, s * .95, 2.3, 1.92, [(.05, 0), (.05, .03), (.03, .05), (.03, .12), (.012, .14)], "VN_STEEL", 10)
        m.tube([(s * .95, 2.3, 2.05), (s * .97, 2.35, 2.8), (s * 1.05, 2.5, 3.9)], [.014, .01, .005], "VN_STEEL", 6)
    for x, mat in ((-.75, "VN_CRIMSON"), (-.1, "VN_SACK")):  # rolled packs before the grilles, each with two straps
        k0 = len(m.v)
        lathe(m, 0, 0, 0, [(.0, 0), (.06, .005), (.065, .02), (.12, .025), (.14, .05), (.15, .1), (.142, .13), (.152, .2), (.15, .32), (.142, .39), (.15, .43), (.14, .48), (.12, .505), (.0, .51)], mat, 20)
        for h in (.13, .39):
            lathe(m, 0, 0, h - .015, [(.146, 0), (.15, .005), (.15, .025), (.146, .03)], "VN_MAT", 20)
        between(m, k0, lambda a, b, c, x=x: (x + c - .25, 1.55 + a, 2.08 + b))
    crate(m, r, .6, 1.55, 1.93, .55, .32, .26, "VN_GREY")
    ship_plate(m, first, r)
    oblong_hull(m, -1.7, 1.7, -2.9, 2.8, 0, 2.55)
    return m


def drain():
    """Four metres of slot drain let into the yard, its grating between two steel lips."""
    m = Mesh()
    for s in (-1, 1):
        block(m, s * .16 - .03, s * .16 + .03, -2, 2, 0, .022, "VN_STEEL", .005)
    m.face([(-.14, -2, .004), (.14, -2, .004), (.14, 2, .004), (-.14, 2, .004)], "DARK")
    for i in range(50):
        y = -2 + .08 * i + .04
        block(m, -.135, .135, y - .016, y + .016, .006, .018, "IRON", .003)
    hull(m, [], 0, 0)
    return m


def flood_mast():
    """Lighting mast of the yard, 7.4 m: plated foot with its fuse box, ladder pegs, a bar with three floodlights, a loudspeaker."""
    m = Mesh()
    prism(m, octagon(.42), 0, .14, "VN_TREAD", .03)
    prism(m, octagon(.26), .14, 1.2, "VN_WHITE", .03)
    prism(m, octagon(.3), 1.2, 1.27, "VN_GOLD", .015)
    for k in range(8):
        a, b = octagon(.35)[k]
        lathe(m, a, b, .14, [(.03, 0), (.03, .03), (.015, .035), (.015, .08), (.0, .085)], "VN_STEEL", 6)
    slab(m, front(-.24), rect(-.11, .11, .4, .95, .03), .07, "VN_GREY", .01)
    m.tube([(0, 0, 1.2), (0, 0, 4.4), (0, 0, 7.3)], [.105, .085, .06], "VN_STEEL", 12)
    for z in (3.1, 5.2):
        lathe(m, 0, 0, z, [(.1, 0), (.12, .02), (.12, .1), (.09, .12)], "VN_GREY", 12)
    for i in range(14):
        s = 1 if i % 2 else -1
        m.tube([(0, 0, 2.2 + .33 * i), (s * .24, 0, 2.2 + .33 * i), (s * .24, 0, 2.25 + .33 * i)], .011, "VN_STEEL", 5)
    m.tube([(.12, .03, 1.0), (.13, .03, 3), (.1, .03, 6.9)], .014, "CABLE", 6)
    block(m, -.95, .95, -.05, .05, 7.0, 7.1, "VN_STEEL", .015)
    for x in (-.8, 0, .8):
        k0 = len(m.v)
        venue_lamps.beam(m, (0, -.02, 0), (0, -1, 0), .18, .2, guard=3, body="VN_GREY")
        slab(m, front(-.1), rect(-.23, .23, .21, .235), .16, "VN_GREY", .008)
        c, q = math.cos(.62), math.sin(.62)
        between(m, k0, lambda a, b, h, x=x: (x + a, b * c + h * q - .08, 7.3 - 0.0 + h * c + b * q))
        m.tube([(x, 0, 7.08), (x, .02, 7.25)], .025, "VN_STEEL", 6)
    k0 = len(m.v)
    lathe(m, 0, 0, 0, [(.05, 0), (.07, .1), (.16, .3), (.2, .34), (.2, .36), (.14, .3), (.0, .12)], "VN_WHITE", 16)
    between(m, k0, lambda a, b, h: (a, -.08 - h, 5.6 + b))
    oblong_hull(m, -.35, .35, -.35, .35, 0, 7.2)
    return m


def sandbags():
    """A low curved breastwork of filled bags, 2.6 m, three courses, sagging where they lean."""
    r = random.Random(21)
    m = Mesh()
    for row in range(4):
        n = 6 - (row % 2) - (row == 3)
        for i in range(n):
            g = (i - (n - 1) / 2) * .23
            R = 2.4
            x, y, z = R * math.sin(g), R * (1 - math.cos(g)), .095 + .165 * row
            w, d, h, t = .27 + r.uniform(-.015, .02), .16 + r.uniform(-.01, .015), .098, g + r.uniform(-.07, .07)
            seed = r.uniform(0, 9)

            def bag(u, v, x=x, y=y, z=z, w=w, d=d, h=h, t=t, seed=seed):
                a, b = TAU * u, math.pi * (v - .5)
                k = abs(math.cos(b)) ** .45
                p = w * math.copysign(abs(math.cos(a)) ** .55, math.cos(a)) * k
                q = d * math.copysign(abs(math.sin(a)) ** .7, math.sin(a)) * k
                c = h * math.copysign(abs(math.sin(b)) ** .8, math.sin(b)) + .008 * math.sin(9 * p / w + seed) * math.cos(7 * q / d) - .012 * (1 - abs(p / w))
                return (x + p * math.cos(t) - q * math.sin(t), y + p * math.sin(t) + q * math.cos(t), z + c)
            m.grid(bag, 16, 8, "VN_SACK")
            c, s = math.cos(t), math.sin(t)
            m.tube([(x + w * c, y + w * s, z), (x + (w + .05) * c, y + (w + .05) * s, z + r.uniform(-.03, .03))], [.03, .045], "VN_SACK", 7)
    oblong_hull(m, -1.45, 1.45, -.2, .62, 0, .72)
    return m


def genset():
    """Field generator on skids: louvred box, exhaust, gauges, its cable lying in loops."""
    r = random.Random(33)
    m = Mesh()
    for x in (-.75, .75):
        block(m, x - .06, x + .06, -.55, .55, 0, .12, "VN_STEEL", .02)
    block(m, -1.05, 1.05, -.48, .48, .12, 1.2, "VN_DARKM", .05)
    for fr, a in ((front(-.48), 1.0), (((0, .48, 0), (-1, 0, 0), Z), 1.0), (left(-1.05), .44), (right(1.05), .44)):
        plates(m, r, fr, -a, a, .17, 1.16, SKIN + [("VN_NAVY", 2)], .8, deep=(.02, .035))
    for i in range(8):
        slab(m, front(-.48), rect(-.9, -.25, .3 + .09 * i, .34 + .09 * i), .05, "VN_GREY", .008, .03)
    slab(m, front(-.48), rect(.3, .85, .6, 1.0, .03), .02, "VN_DARKM", .006, .035, edge="VN_STEEL")
    for x, mat in ((.42, "VN_WHITE"), (.58, "VN_WHITE"), (.74, "VN_NEONBLUE")):
        lathe_front(m, (x, -.535, .85), [(.055, 0), (.055, .02), (.045, .02), (.0, .012)], mat, 12)
    m.tube([(.6, .15, 1.2), (.6, .15, 1.65), (.6, .3, 1.8)], .05, "RUST", 9)
    for y in (-.3, .3):
        m.tube([(-.95, y, 1.2), (-.95, y, 1.3), (.35, y, 1.3), (.35, y, 1.2)], .018, "VN_STEEL", 6)
    for k in range(3):
        R = .3 + .05 * k
        m.tube([(1.55 + R * math.cos(TAU * i / 20), -.1 + R * math.sin(TAU * i / 20), .025 + .035 * k) for i in range(21)], .022, "CABLE", 6)
    m.tube([(1.05, 0, .35), (1.25, -.05, .06), (1.3, -.1, .03)], .022, "CABLE", 6)
    oblong_hull(m, -1.1, 1.1, -.55, .55, 0, 1.3)
    return m


def tool_cart():
    """Fitter's cart: three drawers, a tray of tools and oil cans, castors, a hanging rag; two fuel drums beside it."""
    r = random.Random(44)
    m = Mesh()
    for x in (-.42, .42):
        for y in (-.2, .2):
            k0 = len(m.v)
            lathe(m, 0, 0, -.025, [(.0, 0), (.07, 0), (.075, .02), (.075, .04), (.0, .05)], "VN_MAT", 12)
            between(m, k0, lambda a, b, c, x=x, y=y: (x + a, y + c, .075 + b))
            m.tube([(x, y, .08), (x, y, .18)], .02, "VN_STEEL", 6)
    block(m, -.5, .5, -.28, .28, .17, .78, "VN_CRIMSON", .025)
    for i in range(3):
        slab(m, front(-.28), rect(-.46, .46, .2 + .19 * i, .37 + .19 * i), .02, "VN_CRIMSON", .008)
        m.tube([(-.2, -.3, .32 + .19 * i), (-.2, -.34, .32 + .19 * i), (.2, -.34, .32 + .19 * i), (.2, -.3, .32 + .19 * i)], .009, "VN_STEEL", 6)
    block(m, -.52, .52, -.3, .3, .78, .8, "VN_STEEL", .006)
    for q in ((-.52, .52, -.3, -.285), (-.52, .52, .285, .3), (-.52, -.505, -.3, .3), (.505, .52, -.3, .3)):
        block(m, *q, .8, .87, "VN_STEEL", .004)
    for i in range(7):
        x, g = -.4 + .1 * i, r.uniform(-.4, .4)
        m.tube([(x - .1 * math.sin(g), -.16, .815), (x + .1 * math.sin(g), .1, .815)], r.choice((.008, .012)), r.choice(("VN_STEEL", "IRON")), 5)
        m.ball(x + .1 * math.sin(g), .12, .815, .022, .03, .01, "VN_STEEL", 8, 4)
    lathe(m, .36, .05, .8, [(.06, 0), (.06, .14), (.03, .2), (.012, .3), (.0, .3)], "RUST", 12)
    m.tube([(.5, -.2, .85), (.62, -.2, .95), (.62, .2, .95), (.5, .2, .85)], .014, "VN_STEEL", 7)
    m.grid(lambda u, v: (.62 + .02 * math.sin(9 * u), -.12 + .2 * u, .96 - .34 * v - .03 * math.sin(5 * u)), 6, 4, "VN_SACK")
    for x, y, mat in ((-1.0, .05, "VN_NAVY"), (-1.35, .55, "RUST")):
        lathe(m, x, y, 0, [(.28, 0), (.29, .02), (.28, .05), (.28, .29), (.295, .3), (.295, .32), (.28, .33), (.28, .57), (.295, .58), (.295, .6), (.28, .61), (.28, .86), (.29, .88), (.27, .885), (.26, .86), (.0, .86)], mat, 20)
        lathe(m, x + .14, y, .86, [(.035, 0), (.035, .03), (.0, .03)], "VN_STEEL", 8)
    oblong_hull(m, -1.65, .55, -.3, .85, 0, .88)
    return m


def wing_gear(kind):
    """What stands on the low roofs of the wings: a duct with cowls, or a hatch, a cooler and a dish."""
    r = random.Random(60 + kind)
    m = Mesh()
    if kind:
        for x in (-1.6, 0, 1.6):
            block(m, x - .05, x + .05, -.3, .3, 0, .3, "IRON", .01)
        block(m, -2.5, 2.5, -.28, .28, .28, .78, "VN_STEEL", .02)
        for i in range(6):
            x = -2.4 + .96 * i
            for q in (-.3, .3):
                block(m, x - .025, x + .025, *sorted((q, q * .9)), .26, .8, "VN_GREY", .004)
            block(m, x - .025, x + .025, -.3, .3, .78, .805, "VN_GREY", .004)
        for x in (-1.9, 1.2):
            m.tube([(x, 0, .75), (x, 0, 1.25), (x, -.14, 1.45), (x, -.4, 1.5)], [.17, .17, .19, .24], "VN_WHITE", 14)
            lathe_front(m, (x, -.4, 1.5), [(.235, 0), (.25, .02), (.25, .05), (.2, .05), (.0, -.12)], "DARK", 14)
    else:
        block(m, -.6, .6, -.5, .5, 0, .32, "VN_GREY", .03)
        block(m, -.66, .66, -.56, .56, .32, .4, "VN_WHITE", .03)
        m.tube([(-.2, -.3, .4), (-.2, -.3, .5), (.2, -.3, .5), (.2, -.3, .4)], .015, "VN_STEEL", 6)
        block(m, 1.3, 2.4, -.45, .45, .1, .95, "VN_GREY", .03)
        plates(m, r, front(-.45, 1.85), -.52, .52, .14, .92, SKIN, .6, deep=(.01, .02))
        lathe(m, 1.85, 0, .95, [(.36, 0), (.36, .08), (.31, .1), (.3, .04), (.0, .04)], "VN_STEEL", 18)
        for k in range(5):
            m.tube([(1.85, 0, 1.03), (1.85 + .3 * math.cos(TAU * k / 5), .3 * math.sin(TAU * k / 5), 1.04)], .02, "IRON", 4)
        m.tube([(1.3, .2, .3), (.6, .2, .16), (.1, .7, .06), (-2.4, .7, .06)], .035, "PIPE", 7)
        m.tube([(-1.8, 0, 0), (-1.8, 0, 1.0)], .04, "VN_STEEL", 8)
        k0 = len(m.v)
        lathe(m, 0, 0, 0, [(.05, -.1), (.3, .02), (.5, .16), (.52, .18), (.3, .06), (.0, .03)], "VN_WHITE", 18)
        between(m, k0, lambda a, b, c: (-1.8 + a, -.08 + b * .6 - c * .8, 1.1 + b * .8 + c * .6))
    oblong_hull(m, -2.5, 2.5, -.56, .56, 0, .9)
    return m


PIECES = {"VN_GA_Carrier": carrier_piece, "VN_GA_Drain": drain, "VN_GA_Flood": flood_mast, "VN_GA_Sandbags": sandbags, "VN_GA_Genset": genset, "VN_GA_Cart": tool_cart,
          "VN_GA_WingGearA": lambda: wing_gear(0), "VN_GA_WingGearB": lambda: wing_gear(1),
          "VN_GA_Wall": lambda: wall(0), "VN_GA_WallFin": lambda: wall(1), "VN_GA_Tower": tower, "VN_GA_Gun": gun, "VN_GA_Dish": dish, "VN_GA_Gatehouse": gatehouse, "VN_GA_GateLeaf": gate_leaf,
          "VN_GA_Panel": panel, "VN_GA_Banner": yard_banner, "VN_GA_Core": core, "VN_GA_Deck": deck, "VN_GA_Command": command, "VN_GA_Mast": mast, "VN_GA_Star": floor_star, "VN_GA_Dummy": dummy,
          "VN_GA_Rack": rack, "VN_GA_WingEnd": wing_end, "VN_GA_Crate": crate_piece, "VN_GA_Bollard": bollard, "VN_GA_Roof": roof_gear, "VN_GA_GroundDoor": lambda: bay("Ground", "Door")}
for _l in ("Ground", "Upper"):
    PIECES["VN_GA_%sBay" % _l] = lambda l=_l: bay(l)
    PIECES["VN_GA_%sCorner" % _l] = lambda l=_l: corner(l)
for _k in ("Rack", "Suits", "Desk"):
    PIECES["VN_GA_Armoury" + _k] = lambda k=_k: armoury(k)
for _k in ("Shut", "Half", "Open"):
    PIECES["VN_GA_Bay" + _k] = lambda k=_k: vehicle_bay(k)
import barracks_kit  # noqa: E402
PIECES.update(barracks_kit.PIECES)
