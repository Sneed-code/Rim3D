"""The railway's own pieces (VN_RW_*), the same on every map: track, bridges, trains, small stops, and the port town's quay and cranes (VN_PO_*).
Origin of track, bridge and cars: the middle of the line (of the one track, for a car) at the top of the rails; x runs along the line.
Everything else stands with its foot at the origin and looks out along -Y. docs/design/railway.md.
"""
import math
import random

import carriage_kit
import venue_lamps
from kit import Mesh
from venue_garrison import octagon
from venue_shapes import (TAU, Z, at, between, block, bulkhead_lamp, conduits, crate, downpipe, emblem, flat, front, hull, lathe, left, oblong_hull, pane, pipe_run, prism, rect, right, slab, stud, studs,
                          sweep, text_wide, tube_text, turn_about)
from venue_station import GAUGE, STONE, back, ballast, rail_section, sleepers

LAY = .2  # the ballast's top under the top of the rails


# ---- Track --------------------------------------------------------------------------------------------------------------------

def track(kind):
    """Four metres of double track on its ballast. B: a cable box and weeds of rust; the shoulders fall to the land."""
    r = random.Random(201 + ord(kind))
    m = Mesh()
    ballast(m, r, -2, 2, 4.3, -LAY, 330, .16, .75)
    for y in (-2.1, 2.1):
        sleepers(m, r, -2, 2, y, 0)
        m.face([(-2, y - .26, -LAY + .036), (2, y - .26, -LAY + .036), (2, y + .26, -LAY + .036), (-2, y + .26, -LAY + .036)], "VN_OIL")
    for i in range(4):
        x, w = -1.5 + i, r.uniform(-.02, .02)
        slab(m, flat(-LAY - .02, x, 3.95 + w), rect(-.49, .49, -.19, .19), .09 + r.uniform(0, .012), "CONC", .014, col=r.choice(STONE))
        m.box(x - .1, x + .1, 3.95 + w - .02, 3.95 + w + .02, -LAY + .06, -LAY + .078, "DARK")
    if kind == "B":  # a balise between the rails, its cable, a spare length of rail beside the line
        block(m, -.2, .2, 2.1 - .16, 2.1 + .16, -.14, -.08, "VN_GOLDPAINT", .015)
        m.tube([(0, 2.26, -.1), (.1, 2.7, -.17), (.05, 3.4, -.18), (0, 3.8, -.13)], .014, "CABLE", 5)
        rail_section(m, -1.7, 1.5, -4.0, -.05, "RUST")
        for x in (-1.2, 1.0):
            block(m, x - .1, x + .1, -4.2, -3.8, -.3, -.21, "PLANKS", .01)
    hull(m, [], 0, 0)
    return m


def bridge():
    """Eight metres of deck bridge: two riveted plate girders, cross beams, a ballastless concrete trough, walkways with rails either side."""
    r = random.Random(211)
    m = Mesh()
    for s in (-1, 1):
        y = s * 2.9
        block(m, -4, 4, y - .02, y + .02, -2.0, -.42, "VN_GREY", .005)
        for z0, z1 in ((-2.06, -1.98), (-.44, -.36)):
            block(m, -4, 4, y - .24, y + .24, z0, z1, "VN_GREY", .01)
        for sd in (-1, 1):
            fr = front(y - .02) if sd < 0 else back(y + .02)
            for i in range(8):
                x = -3.5 + i
                slab(m, fr, rect(x - .02, x + .02, -1.98, -.44), .2, "VN_GREY", .005)
                for k in range(5):
                    stud(m, fr, x + .07, -1.8 + .3 * k, .0, .017, "VN_STEEL")
            slab(m, fr, rect(-4, 4, -1.98, -1.86), .016, "VN_GREY", .004)
            slab(m, fr, rect(-4, 4, -.56, -.44), .016, "VN_GREY", .004)
            for i in range(40):
                stud(m, fr, -3.9 + .2 * i, -1.92, .016, .015, "VN_STEEL")
                stud(m, fr, -3.9 + .2 * i, -.5, .016, .015, "VN_STEEL")
    for i in range(4):  # cross frames
        x = -3 + 2 * i
        block(m, x - .08, x + .08, -2.7, 2.7, -.75, -.44, "VN_GREY", .01)
        for s in (-1, 1):
            m.tube([(x, s * 2.75, -1.9), (x, -s * 2.75, -.7)], .05, "VN_GREY", 6)
        m.tube([(x, -2.75, -1.9), (x, 2.75, -1.9)], .05, "VN_GREY", 6)
    m.box(-4, 4, -4.7, 4.7, -.4, -.24, "CONC")
    for s in (-1, 1):
        for i in range(4):
            x = -3 + 2 * i
            slab(m, front(s * 4.7) if s < 0 else back(s * 4.7), rect(x - .995, x + .995, -.62, .1), .14, "CONC", .02, col=r.choice(STONE))
            sweep(m, [(s * 3.1, -1.3), (s * 4.6, -.45)], [(.12, .14)] * 2, "VN_GREY", x)
            m.tube([(x, s * 4.72, .05), (x, s * 4.72, 1.15)], .03, "VN_STEEL", 6)
            slab(m, flat(.1, x, s * 4.72), rect(-.09, .09, -.09, .09), .014, "VN_STEEL", .004)
        for z in (.45, .8, 1.15):
            m.tube([(-4, s * 4.72, z), (4, s * 4.72, z)], .022 if z < 1 else .03, "VN_STEEL", 6)
        for i in range(8):  # the walkway's gratings
            x = -3.5 + i
            slab(m, flat(-.12, x, s * 4.1), rect(-.49, .49, -.42, .42), .06, "IRON", .008)
            for k in range(9):
                m.box(x - .45 + .1 * k, x - .40 + .1 * k, s * 4.1 - .36, s * 4.1 + .36, -.062, -.056, "DARK", skip="-z")
    pipe_run(m, r, front(-4.86), -4, 4, -.2, .06, .05)
    conduits(m, r, back(4.86), -4, 4, -.35, .0, 3)
    for y in (-2.1, 2.1):  # rails on concrete plinths
        for s in (-1, 1):
            q = y + s * (GAUGE / 2 + .036)
            block(m, -4, 4, q - .2, q + .2, -.24, -.18, "CONC", .02)
            rail_section(m, -4, 4, q, 0)
            g = y + s * (GAUGE / 2 - .2)
            rail_section(m, -4, 4, g, .0, "RUST")  # guard rails keep a derailed train on the bridge
            for i in range(12):
                x = -3.67 + .6667 * i
                slab(m, flat(-.18, x, q), rect(-.09, .09, -.16, .16, .02), .016, "RUST", .004)
                for k in (-1, 1):
                    m.tube([(x - .05, q + k * .13, -.165), (x, q + k * .065, -.125), (x + .05, q + k * .13, -.165)], .01, "IRON", 5)
    hull(m, [], 0, 0)
    return m


def pier():
    """What carries a bridge: a concrete wall with rounded ends, one metre of it; the game stretches it down to the bed (PierCap goes on top)."""
    m = Mesh()
    n = 10
    pts = [(.7 * math.sin(math.pi * k / n), 2.6 + .7 * math.cos(math.pi * k / n)) for k in range(n + 1)] + [(-.7 * math.sin(math.pi * k / n), -2.6 - .7 * math.cos(math.pi * k / n)) for k in range(n + 1)]
    pts = pts[::-1]
    for i in range(len(pts)):
        a, b = pts[i], pts[(i + 1) % len(pts)]
        m.face([(*a, -1), (*b, -1), (*b, 0), (*a, 0)], "PIERCONC", smooth=True)
    m.face([(x, y, 0) for x, y in pts], "PIERCONC")
    oblong_hull(m, -.7, .7, -3.3, 3.3, -1, 0)
    return m


def pier_cap():
    m = Mesh()
    block(m, -.95, .95, -3.7, 3.7, -2.9, -2.35, "PIERCONC", .08)
    block(m, -1.05, 1.05, -3.8, 3.8, -2.35, -2.2, "CONC", .03)
    for s in (-1, 1):
        for x in (-.5, .5):  # bearings
            block(m, x - .25, x + .25, s * 2.9 - .3, s * 2.9 + .3, -2.2, -2.13, "IRON", .01)
            block(m, x - .2, x + .2, s * 2.9 - .24, s * 2.9 + .24, -2.13, -2.06, "RUST", .01)
    for k in range(7):
        m.tube([(-.97, -3.2 + k * .16, -2.4), (-1.0, -3.2 + k * .16, -3.4)], .012, "RUST", 4)
        if k > 1:
            break
    hull(m, [], 0, 0)
    return m


def crossing():
    """Four metres of road over the line: ribbed rubber mats between the rails, concrete beside them, a worn stop line."""
    r = random.Random(221)
    m = Mesh()
    rails = [y + s * (GAUGE / 2 + .036) for y in (-2.1, 2.1) for s in (-1, 1)]
    edges = [-5.4] + rails + [5.4]
    for i, (a, b) in enumerate(zip(edges, edges[1:])):
        a, b = a + (.05 if i else 0) + (.045 if i in (1, 3) else 0), b - (.05 if i < 4 else 0) - (.045 if i in (1, 3) else 0)
        for j in range(4):
            x = -1.5 + j
            mat = "VN_MAT" if i in (1, 3) else "CONC"
            slab(m, flat(-.16, x, 0), rect(-.494, .494, a, b), .16 + r.uniform(-.004, .002), mat, .02, col=r.choice(STONE))
            if mat == "VN_MAT":
                for k in range(int((b - a) / .12)):
                    slab(m, flat(-.004, x, 0), rect(-.46, .46, a + .06 + .12 * k, a + .1 + .12 * k), .012, mat, .004)
    for q in rails:
        rail_section(m, -2, 2, q, 0)
    for s in (-1, 1):
        q = [(-2, s * 5.4, -.005), (2, s * 5.4, -.005), (2, s * 6.6, -.24), (-2, s * 6.6, -.24)]
        m.face(q if s > 0 else q[::-1], "ASPHALT")
        for k in range(4):
            m.face([(-1.9 + k, s * 5.15 - .1, .004), (-1.2 + k, s * 5.15 - .1, .004), (-1.2 + k, s * 5.15 + .1, .004), (-1.9 + k, s * 5.15 + .1, .004)], "VN_LINE")
    hull(m, [], 0, 0)
    return m


def crossing_sign():
    """The warning post beside a road over the line: crossed boards, two red lamps, a bell."""
    m = Mesh()
    prism(m, octagon(.25), 0, .2, "CONC", .04)
    m.tube([(0, 0, .15), (0, 0, 3.7)], .055, "VN_ENAMEL", 10)
    for k in range(3):
        m.tube([(0, 0, .7 + .8 * k), (0, 0, 1.0 + .8 * k)], .058, "BANNER", 10)
    fr = front(-.07, 0, 3.15)
    for s in (-1, 1):
        c, q = math.cos(.62), s * math.sin(.62)
        k0 = len(m.v)
        slab(m, fr, rect(-.62, .62, -.09, .09), .02, "VN_ENAMEL", .005, .0 if s < 0 else .022)
        for e in (-1, 1):
            slab(m, fr, rect(*sorted((e * .36, e * .58)), -.06, .06), .004, "BANNER", .001, .02 if s < 0 else .042)
        between(m, k0, lambda x, y, z, c=c, q=q: (x * c - (z - 3.15) * q, y, 3.15 + x * q + (z - 3.15) * c))
        block(m, *sorted((s * .16, s * .5)), -.1, -.02, 2.2, 2.52, "VN_DARKM", .02)
        k1 = len(m.v)
        lathe(m, 0, 0, 0, [(.1, 0), (.115, .02), (.115, .15), (.1, .15), (.095, .03), (.0, .02)], "VN_DARKM", 18)
        lathe(m, 0, 0, .03, [(.09, 0), (.06, .025), (.0, .035)], "VN_NEON" if s > 0 else "VN_LENS", 16)
        between(m, k1, lambda a, b, d, s=s: (s * .33 + a, -.1 - d, 2.36 + b))
    m.tube([(-.4, -.02, 2.36), (.4, -.02, 2.36)], .025, "VN_STEEL", 6)
    lathe(m, 0, 0, 3.7, [(.05, 0), (.14, .02), (.13, .1), (.06, .17), (.0, .19)], "VN_STEEL", 16)
    oblong_hull(m, -.25, .25, -.25, .25, 0, 3)
    return m


def signal():
    """A line-side signal: lattice post, ladder, three lamps under hoods, its number, a relay box at the foot."""
    m = Mesh()
    block(m, -.35, .35, -.35, .35, -.3, .15, "CONC", .04)
    for x in (-.14, .14):
        for y in (-.14, .14):
            block(m, x - .025, x + .025, y - .025, y + .025, .15, 4.6, "VN_GREY", .005)
    for i in range(11):
        z = .2 + .4 * i
        for a, b in (((-.14, -.14), (.14, -.14)), ((.14, -.14), (.14, .14)), ((.14, .14), (-.14, .14)), ((-.14, .14), (-.14, -.14))):
            p, q = (a, b) if i % 2 else (b, a)
            m.tube([(*p, z), (*q, z + .4)], .011, "VN_GREY", 5)
    for x in (-.17, .17):
        m.tube([(x, .3, .1), (x, .3, 4.9)], .016, "VN_STEEL", 6)
    for i in range(16):
        m.tube([(-.17, .3, .3 + .29 * i), (.17, .3, .3 + .29 * i)], .012, "VN_STEEL", 5)
    slab(m, front(-.18), rect(-.3, .3, 4.55, 6.1, .12), .06, "DARK", .01)
    block(m, -.22, .22, -.17, .1, 4.65, 6.0, "VN_DARKM", .02)
    for i, mat in enumerate(("VN_LENS", "VN_LENS", "VN_BULB")):
        z = 5.78 - .45 * i
        k0 = len(m.v)
        lathe(m, 0, 0, 0, [(.12, 0), (.12, .03), (.1, .03), (.0, .03)], "VN_STEEL", 18)
        lathe(m, 0, 0, .03, [(.09, 0), (.0, .03)], mat, 16)
        for k in range(10):  # hood
            a, b = math.pi * (-.1 + 1.2 * k / 10), math.pi * (-.1 + 1.2 * (k + 1) / 10)
            for q in (.13, .124):
                f = [(q * math.cos(a), q * math.sin(a), 0), (q * math.cos(b), q * math.sin(b), 0), (q * math.cos(b), q * math.sin(b), .24), (q * math.cos(a), q * math.sin(a), .24)]
                m.face(f if q > .125 else f[::-1], "VN_DARKM")
        between(m, k0, lambda a, b, c, z=z: (a, -.24 - c, z + b))
    slab(m, front(-.17), rect(-.16, .16, 2.4, 2.75, .03), .02, "VN_ENAMEL", .005)
    tube_text(m, front(-.19), "T4", -.1, 2.49, .17, "DARK", .012, .006, n=4)
    block(m, .55, 1.25, -.25, .25, -.1, 1.25, "VN_GREY", .03)
    slab(m, front(-.25, .9), rect(-.3, .3, .1, 1.15, .03), .02, "VN_GREY", .006)
    slab(m, front(-.27, .9), rect(.2, .24, .55, .75), .04, "VN_STEEL", .008)
    for k in range(5):
        slab(m, front(-.27, .9), rect(-.2, .1, .9 + .04 * k, .92 + .04 * k), .006, "DARK", .002)
    m.tube([(.6, 0, .0), (.35, 0, -.05), (.14, .0, .1), (.14, 0, 4.7)], .02, "CABLE", 5)
    oblong_hull(m, -.35, .35, -.35, .35, -.3, 4.6)
    oblong_hull(m, .55, 1.25, -.25, .25, -.1, 1.25)
    return m


def buffer():
    """The end of the line: bent rails, a timber beam with red paint gone pink, two buffers, a sand drag of old ballast."""
    m = Mesh()
    for y in (-GAUGE / 2, GAUGE / 2):
        m.tube([(-1.6, y, 0), (-.7, y, .15), (0, y, .75), (.05, y, 1.25)], .05, "RUST", 6)
        m.tube([(1.5, y, .0), (.1, y, 1.0)], .05, "RUST", 6)
        lathe_at = len(m.v)
        lathe(m, 0, 0, 0, [(.0, .4), (.2, .38), (.21, .34), (.09, .32), (.08, .12), (.13, .1), (.13, 0)], "IRON", 18)
        between(m, lathe_at, lambda a, b, c, y=y: (-.1 - c, y * 1.2 + a, 1.08 + b))
    block(m, -.12, .18, -1.45, 1.45, .88, 1.28, "BANNER", .03)
    for k in range(6):
        stud(m, left(-.12), -1.2 + .48 * k, 1.0, 0, .03, "IRON")
    lamp = right(.0)
    venue_lamps.beacon(m, .03, 0, 1.28, 1.4)
    oblong_hull(m, -.5, .4, -1.5, 1.5, 0, 1.3)
    return m


# ---- Trains --------------------------------------------------------------------------------------------------------------------

BODY = [(1.30, .42), (1.40, .62), (1.45, 1.0), (1.46, 1.7), (1.44, 2.6), (1.38, 2.95), (1.22, 3.28), (.92, 3.52), (.5, 3.64), (0, 3.68)]  # half the section: across, over the rails


def shell(x, s=0.0):
    """The section at x; s 0..1 how far into the nose."""
    w, h = 1 - .34 * s ** 2.4, 1 - .40 * s ** 1.9
    return [(y * w, .42 + (z - .42) * h) for y, z in BODY]


def bogie(m, r, x):
    """Two axles in a cast frame: wheels with treads worn bright, axle boxes with springs, dampers, brake blocks, sand pipes."""
    R = .43
    for a in (-1.2, 1.2):
        m.tube([(x + a, -.95, R), (x + a, .95, R)], .075, "IRON", 10)
        for s in (-1, 1):
            k0 = len(m.v)
            lathe(m, 0, 0, 0, [(.0, .09), (.1, .09), (.13, .06), (.32, .045), (.37, .1), (R, .1), (R, .0), (R + .028, -.005), (R + .028, -.03), (.36, -.035), (.12, .0), (.0, .0)][::-1], "VN_STEEL", 32)
            between(m, k0, lambda p, q, c, a=a, s=s: (x + a + p, s * (GAUGE / 2 + .01 + c), R + q))
            block(m, x + a - .16, x + a + .16, *sorted((s * .92, s * 1.14)), R - .16, R + .17, "IRON", .03)
            fr = front(-1.14) if s < 0 else back(1.14)
            u = (x + a) if s < 0 else -(x + a)
            n = 12
            slab(m, fr, [(u + .1 * math.cos(TAU * k / n), R + .1 * math.sin(TAU * k / n)) for k in range(n)], .035, "RUST", .01)
            for k in range(4):
                stud(m, fr, u + .065 * math.cos(TAU * (k + .5) / 4), R + .065 * math.sin(TAU * (k + .5) / 4), .035, .014)
            for k in (-1, 1):  # coil springs either side of the box
                c = [(x + a + k * .24 + .055 * math.cos(TAU * q / 8), s * 1.03 + .055 * math.sin(TAU * q / 8), .47 + .0055 * q) for q in range(41)]
                m.tube(c, .014, "IRON", 5)
                block(m, x + a + k * .24 - .07, x + a + k * .24 + .07, *sorted((s * .95, s * 1.11)), .43, .47, "IRON", .008)
            for k in (-1, 1):
                block(m, x + a + k * (R + .07) - .05, x + a + k * (R + .07) + .05, *sorted((s * .68, s * .82)), R - .12, R + .14, "RUST", .015)
    for s in (-1, 1):
        path = [(-1.75, .56), (-1.45, .72), (-.8, .72), (-.55, .5), (.55, .5), (.8, .72), (1.45, .72), (1.75, .56)]
        for (a, p), (b, q) in zip(path, path[1:]):
            pts = [(x + a, p - .1), (x + b, q - .1), (x + b, q + .1), (x + a, p + .1)]
            fr = front(-1.09) if s < 0 else back(1.09)
            pts = pts if s < 0 else [(-u, v) for u, v in pts][::-1]
            slab(m, fr, pts, .12, "IRON", .015, -.13)
        m.tube([(x - .5, s * 1.16, .5), (x + .1, s * 1.18, .86)], [.05, .035], "VN_STEEL", 8)
        for k in (-.14, 0, .14):  # the big air spring's rings
            lathe(m, x + .0, s * .98, .64 + .1 * (k + .14) / .14, [(.2, 0), (.25, .05), (.2, .1)], "VN_MAT", 18)
        m.tube([(x - 1.75, s * .72, .58), (x - 1.78, s * .72, .25), (x - 1.68, s * .72, .09)], .018, "PIPE", 5)
    block(m, x - .28, x + .28, -.95, .95, .42, .64, "IRON", .03)
    m.tube([(x - .5, .4, .6), (x - .2, .5, .35), (x + .5, .4, .5), (x + .9, .3, .66)], .022, "CABLE", 5)


def underframe(m, r, x0, x1):
    """What hangs between the bogies: boxes with lids and louvres, air tanks, a tray of cables."""
    x = x0
    while x < x1 - .5:
        w = min(r.uniform(.8, 1.9), x1 - x)
        for s in (-1, 1):
            k = r.random()
            fr = front(-1.2) if s < 0 else back(1.2)
            u0, u1 = (x + .04, x + w - .04) if s < 0 else (-(x + w - .04), -(x + .04))
            if k < .28 and w > 1.2:
                for y in (.62, 1.0):
                    q = [(u, .0) for u in ()]
                    m.tube([(x + .1, s * y, .6), (x + .16, s * y, .6), (x + w - .16, s * y, .6), (x + w - .1, s * y, .6)], [.06, .15, .15, .06], "IRON", 14)
                for u in (x + .35, x + w - .35):
                    block(m, u - .02, u + .02, *sorted((s * .45, s * 1.17)), .43, .78, "RUST", .005)
                continue
            block(m, x + .04, x + w - .04, *sorted((s * .4, s * 1.2)), .3 + r.uniform(0, .08), .72, "VN_DARKM", .02)
            slab(m, fr, rect(u0 + .06, u1 - .06, .4, .68, .02), .015, "VN_GREY" if k > .7 else "VN_DARKM", .005)
            for u in (u0 + .14, u1 - .14):
                slab(m, fr, rect(u - .025, u + .025, .6, .7), .03, "VN_STEEL", .006)
            if k > .5:
                for q in range(6):
                    slab(m, fr, rect(u0 + .16, u1 - .16, .425 + .028 * q, .438 + .028 * q), .012, "DARK", .003, .012)
        x += w
    for k in range(3):
        m.tube([(x0 - 1, -.2 + .1 * k, .66), (x1 + 1, -.2 + .1 * k, .66)], .022, "PIPE" if k else "CABLE", 5)


def car(nose, inside=False):
    """A carriage 24 m from coupling to coupling: white plate on a dark frame, a red band between gold lines, a long run of windows, two
    double doors a side. The driving car has a nose at +x with its lamps, a split screen and the star. inside: clear glass and the room behind it
    (carriage_kit.py), for the carriages near the player."""
    r = random.Random(241 + nose)
    m = Mesh()
    L = 11.75
    xn = 8.15 if nose else L            # where the nose begins
    doors = (-6.6, 5.4) if nose else (-6.6, 6.6)
    dw = .72
    win = []                            # window openings (x0, x1)
    x = -L + 1.0
    end_ = xn - .5
    while x + 1.5 < end_ + .01:
        blocked = next((d for d in doors if x < d + dw + .28 and x + 1.5 > d - dw - .28), None)
        if blocked is not None:
            x = blocked + dw + .3
            continue
        win.append((x, x + 1.5))
        x += 1.66
    cuts = sorted({-L, xn} | {c for a in win for c in a} | {d + s * dw for d in doors for s in (-1, 1)} | {-L + 2.35 * k for k in range(1, 10) if -L + 2.35 * k < xn})
    z_lo, z_hi = 1.72, 2.62

    def side_y(z):
        for (a, p), (b, q) in zip(BODY, BODY[1:]):
            if p <= z <= q:
                return a + (b - a) * (z - p) / (q - p)
        return BODY[-1][0]
    levels = sorted({z for _, z in BODY[:-1]} | {z_lo, z_hi, 1.36, 1.40, 1.58, 1.62})
    for s in (-1, 1):
        def pt(x, z, out=0.0, s=s):
            return x, s * (side_y(z) + out), z

        def put(a, b, z0, z1, mat, out=0.0, col=(1, 1, 1), uv=None, s=s):
            p = [pt(a, z0, out), pt(b, z0, out), pt(b, z1, out), pt(a, z1, out)]
            m.face(p if s < 0 else p[::-1], mat, col, uv if s < 0 or uv is None else uv[::-1])
        for a, b in zip(cuts, cuts[1:]):
            if b - a < .004:
                continue
            c = (a + b) / 2
            door = any(abs(c - d) < dw for d in doors)
            glass = next((i for i, w in enumerate(win) if w[0] - .001 <= c <= w[1] + .001), None)
            tone = r.uniform(.94, 1.03)
            for z0, z1 in zip(levels, levels[1:]):
                zc = (z0 + z1) / 2
                if zc > 2.96:
                    continue
                if door and .62 < zc < 2.62:
                    continue
                if glass is not None and z_lo < zc < z_hi:
                    continue
                mat = "VN_GREY" if zc < .62 else "VN_GOLD" if 1.36 < zc < 1.40 or 1.58 < zc < 1.62 else "VN_REDPAINT" if 1.40 < zc < 1.58 else "VN_DARKM" if z_lo < zc < z_hi else "VN_ENAMEL"
                put(a, b, z0, z1, mat, col=(tone, tone, tone))
        for a, b in win:  # glass set back in a rubber seal, a hopper light at the top
            room = (win.index((a, b)) // 2) % 7 + 1
            c = (a + b) / 2 - 8 * room
            put(a + .05, b - .05, z_lo + .05, z_hi - .05, "VN_LENS" if inside else "LITWIN", -.035, uv=[(a - c, .9), (b - c, .9), (b - c, 1.8), (a - c, 1.8)])
            for q0, q1, w0, w1 in ((a, b, z_lo, z_lo + .05), (a, b, z_hi - .05, z_hi), (a, a + .05, z_lo, z_hi), (b - .05, b, z_lo, z_hi)):
                put(q0, q1, w0, w1, "DARK", .004)
            put(a + .05, b - .05, 2.32, 2.345, "VN_STEEL", -.015)
            m.tube([pt((a + b) / 2 - .06, 2.36, -.01), pt((a + b) / 2 - .05, 2.38, .015), pt((a + b) / 2 + .05, 2.38, .015), pt((a + b) / 2 + .06, 2.36, -.01)], .006, "VN_STEEL", 4)
        for d in doors:
            for k in (-1, 1):  # two leaves in a recess, a tall pane each
                a, b = sorted((d + k * .012, d + k * dw))
                p, q = a + .14, b - .14
                for q0, q1, w0, w1 in ((a, b, .62, 1.3), (a, b, 2.4, 2.62), (a, p, 1.3, 2.4), (q, b, 1.3, 2.4)) if inside else ((a, b, .62, 2.62),):
                    put(q0, q1, w0, w1, "VN_ENAMEL", -.07, (.95, .95, .95))
                put(p, q, 1.3, 2.4, "VN_LENS" if inside else "LITWIN", -.055, uv=[(0 + 8, .5), (.4 + 8, .5), (.4 + 8, 1.6), (0 + 8, 1.6)])
                for q0, q1, w0, w1 in ((p - .04, q + .04, 1.26, 1.3), (p - .04, q + .04, 2.4, 2.44), (p - .04, p, 1.3, 2.4), (q, q + .04, 1.3, 2.4)):
                    put(q0, q1, w0, w1, "DARK", -.052)
                put(a + .05, b - .05, .68, .95, "VN_STEEL", -.06)
                put(a, b, 1.10, 1.17, "VN_REDPAINT", -.064)
                put(d + k * .012 - .012, d + k * .012 + .012, .62, 2.62, "DARK", -.06)
                e = d + k * dw
                f = [pt(e, .62, 0), pt(e, .62, -.07), pt(e, 2.62, -.07), pt(e, 2.62, 0)]
                m.face(f if (k > 0) == (s < 0) else f[::-1], "VN_DARKM")
                g = e + k * .1
                m.tube([pt(g, 1.0, .0), pt(g, 1.0, .055), pt(g, 2.0, .055), pt(g, 2.0, .0)], .016, "RAILBRASS", 7)
            f = [pt(d - dw, .62, 0), pt(d + dw, .62, 0), pt(d + dw, .62, -.07), pt(d - dw, .62, -.07)]
            m.face(f if s < 0 else f[::-1], "VN_STEEL")
            block(m, d - dw - .08, d + dw + .08, *sorted((s * 1.36, s * 1.62)), .50, .54, "VN_STEEL", .01)  # the step
            for q in range(12):
                block(m, d - dw + .02 + .12 * q, d - dw + .06 + .12 * q, *sorted((s * 1.4, s * 1.6)), .54, .547, "IRON", .002)
            put(d - dw - .06, d + dw + .06, 2.66, 2.71, "VN_GREY", .03)
            k0 = len(m.v)
            lathe(m, 0, 0, 0, [(.05, 0), (.05, .02), (.03, .035), (.0, .04)], "VN_NEON", 10)
            between(m, k0, lambda a, b, c, d=d, s=s: (d + a, s * (side_y(2.8) + c), 2.8 + b))
        for i in range(1, 10):  # seams with their rivets
            x = -L + 2.35 * i
            if x > xn - .2 or any(abs(x - d) < dw + .05 for d in doors):
                continue
            for z0, z1 in ((.62, 1.36), (1.62, z_lo), (z_hi, 2.95)):
                put(x - .005, x + .005, z0, z1, "DARK", .001)
            for z in [.68 + .11 * k for k in range(6)] + [2.7, 2.8]:
                for k in (-.035, .035):
                    m.ball(*pt(x + k, z), .011, .007, .011, "VN_ENAMEL", 5, 4)
        text = "104" if nose else "207"
        fr = front(-1.462) if s < 0 else back(1.462)
        u = (-3.0 if s < 0 else 1.7)
        tube_text(m, fr, "THALASSA" if nose else "CONCORD", u, 1.05, .2, "VN_GOLD", .012, .004, n=4)
        tube_text(m, fr, text, (-10.9 if s < 0 else 10.2), 1.1, .15, "DARK", .009, .004, n=4)
        emblem(m, fr, u + (-.42 if s < 0 else -.42), 1.13, .17, .002)
    # The roof: ribbed, air plant, vents, a walkway, an aerial.
    top = [(y, z) for y, z in BODY if z >= 2.9]
    ring_ = [(y, z) for y, z in top] + [(-y, z) for y, z in top[::-1][1:]]
    xs = [-L] + [-L + .7833 * k for k in range(1, 31) if -L + .7833 * k < xn - .3] + [xn]
    for a, b in zip(xs, xs[1:]):
        for (y0, z0), (y1, z1) in zip(ring_, ring_[1:]):
            m.face([(a, y0, z0), (b, y0, z0), (b, y1, z1), (a, y1, z1)][::-1], "VN_GREY", smooth=False)
        sweep(m, [(y * 1.0, z + .012) for y, z in ring_], [(.035, .03)] * len(ring_), "VN_GREY", b) if b < xn else None
    for x in ((-8.2, -1.2, 4.6) if not nose else (-8.2, -.8)):
        block(m, x - 1.1, x + 1.1, -.85, .85, 3.55, 3.92, "VN_GREY", .06)
        for y in (-.42, .42):
            lathe(m, x + .5, y, 3.92, [(.34, 0), (.34, .04), (.29, .05), (.27, .0)], "VN_STEEL", 22)
            for k in range(5):
                a = TAU * k / 5 + y
                m.tube([(x + .5, y, 3.935), (x + .5 + .27 * math.cos(a), y + .27 * math.sin(a), 3.93)], .014, "IRON", 4)
            m.face([(x + .5 + .27 * math.cos(TAU * k / 16), y + .27 * math.sin(TAU * k / 16), 3.924) for k in range(16)], "DARK")
        for k in range(9):
            slab(m, flat(3.92, x - .55 + .0, 0), rect(-.36, .36, -.7 + .16 * k, -.6 + .16 * k), .015, "VN_DARKM", .004)
    for x in (-4.8, 1.9, 7.4 if not nose else 3.0):
        lathe(m, x, 0, 3.64, [(.16, 0), (.16, .12), (.22, .14), (.2, .2), (.0, .24)], "VN_GREY", 14)
    for s in (-1, 1):
        m.tube([(-L + .3, s * 1.06, 3.5), (xn - .4, s * 1.06, 3.5)], .02, "VN_GREY", 5)
    # Ends, or the nose.
    under = shell(0)
    loop = [(-y, z) for y, z in under] + [(y, z) for y, z in under[::-1][1:]]
    for x, s in ((-L, -1),) if nose else ((-L, -1), (L, 1)):
        c = [(x, y, z) for y, z in loop]
        m.face(c if s < 0 else c[::-1], "VN_GREY")
        for k in range(5):  # rubber gangway bellows
            for a in (.0,):
                w = .52 + (.035 if k % 2 else 0)
                q = x + s * (.05 + .05 * k)
                m.tube([(q, -w, .72), (q, -w, 2.7), (q, -w + .12, 2.84), (q, w - .12, 2.84), (q, w, 2.7), (q, w, .72), (q, -w, .72)], .045, "VN_MAT", 6)
        m.face([(x + s * .26, y, z) for y, z in ((-.46, .75), (.46, .75), (.46, 2.72), (-.46, 2.72))][:: s], "DARK")
        block(m, *sorted((x, x + s * .36)), -.14, .14, .52, .74, "IRON", .03)
        for y in (-1.0, 1.0):
            m.tube([(x, y * .5, .7), (x + s * .12, y * .5, .5), (x + s * .24, y * .5, .55)], .022, "CABLE", 5)
            for k in range(8):
                m.tube([(x + s * .05, y * 1.18 - .12, .9 + .28 * k), (x + s * .05, y * 1.18 + .12, .9 + .28 * k)], .011, "VN_STEEL", 5)
    if nose:
        N = 14
        rows = [[(xn + (L + .1 - xn) * (i / N), y, z) for y, z in [(-a, b) for a, b in shell(0, i / N)] + [(a, b) for a, b in shell(0, i / N)[::-1][1:]]] for i in range(N + 1)]
        q = len(rows[0])
        for i in range(N):
            s0 = (i + .5) / N
            for k in range(q - 1):
                e = min(k, q - 2 - k)  # 0 the skirt .. 8 the roof's middle
                mat = "VN_GREY" if e == 0 else "VN_ENAMEL"
                if e == 2:
                    mat = "VN_REDPAINT"
                if s0 > .40 and e >= 5:
                    mat = "PANE"
                elif .1 < s0 <= .38 and e == 3:
                    mat = "PANE"
                m.face([rows[i][k], rows[i][k + 1], rows[i + 1][k + 1], rows[i + 1][k]], mat, smooth=mat != "PANE")
        for i in (0, 5, 6, N):  # frames round the screen, seams
            m.tube([tuple(p) for p in rows[i]], .012 if i != 6 else .024, "DARK" if i != 6 else "VN_GOLD", 5)
        for k in (5, q - 6):
            m.tube([tuple(rows[i][k]) for i in range(6, N + 1)], .026, "VN_ENAMEL", 6)
        m.tube([tuple(rows[i][q // 2]) for i in range(6, N + 1)], .03, "VN_ENAMEL", 6)
        front_ = rows[N]
        c = (L + .13, 0, 1.25)
        for k in range(q - 1):
            m.face([front_[k], front_[k + 1], c], "VN_ENAMEL" if 1 < k < q - 3 else "VN_GREY")
        fr = right(L + .12)
        emblem(m, fr, 0, 1.62, .3, .02)
        for s in (-1, 1):
            venue_lamps.beam(m, (L + .1, s * .6, 1.12), (1, 0, -.04), .13, guard=0, cap=True, fins=2)
            venue_lamps.marker(m, right(L + .1), s * .6, .86, .02, .2, .07, (1, .2, .1))
            block(m, L, L + .32, s * .5 - .05, s * .5 + .05, .55, .65, "IRON", .015)
            k0 = len(m.v)
            lathe(m, 0, 0, 0, [(.07, 0), (.07, .16), (.17, .18), (.18, .22), (.0, .24)], "IRON", 16)
            between(m, k0, lambda a, b, d, s=s: (L + .1 + d, s * .72 + a, .74 + b))
            m.tube([(L - .3 + .1, s * .25, 2.45), (L - .55, s * .5, 2.62)], .012, "DARK", 4)  # wipers
        block(m, L, L + .3, -.13, .13, .5, .7, "IRON", .03)
        for k in range(9):  # the plough's bars
            y = -1.0 + .25 * k
            m.tube([(L - .25, y * .9, .5), (L + .18 - .18 * abs(y), y, .14)], .03, "RUST", 5)
        m.tube([(L - .27, -1.05, .15), (L + .16, -.3, .14), (L + .16, .3, .14), (L - .27, 1.05, .15)], .035, "RUST", 6)
        lathe(m, 6.4, 0, 3.66, [(.03, 0), (.02, .5), (.0, .52)], "VN_STEEL", 6)
    k0 = len(m.v)
    for y in (-.6, .6):
        block(m, -L + .1, xn, y - .08, y + .08, .56, .72, "IRON", .01)
    m.face([(-L, -1.3, .62), (-L, 1.3, .62), (xn + (2.6 if nose else 0), 1.1, .62), (xn + (2.6 if nose else 0), -1.1, .62)], "VN_DARKM")
    bogie(m, r, -8.3)
    bogie(m, r, 7.6 if nose else 8.3)
    underframe(m, r, -5.9, 5.3 if nose else 5.9)
    if inside:                      # nothing under the carriage comes up through its floor
        between(m, k0, lambda a, b, c: (a, b, min(c, .625)))
        carriage_kit.room(m, nose, L, xn, doors, dw, win, side_y)
    oblong_hull(m, -L - .1, L + .1, -1.46, 1.46, .3, 3.7)
    return m


# ---- A small town's stop --------------------------------------------------------------------------------------------------------

def edge():
    """Four metres of a small stop's platform: old concrete slabs, a coping gone round, a worn yellow line. The track towards -Y; 5 m deep."""
    r = random.Random(261)
    m = Mesh()
    T = .38
    m.box(-2, 2, .06, 5, -.1, T - .04, "VN_SLAB", skip="-z")
    fr = front(.06)
    for i in range(2):
        x = -1 + 2 * i
        slab(m, fr, rect(x - .99, x + .99, -.1, T - .1), .05, "VN_SLAB", .012, col=r.choice(STONE))
        slab(m, flat(T - .1, x, 0), rect(-.99, .99, -.06, .7, .02), .1 + r.uniform(-.006, .006), "VN_SLAB", .03, col=r.choice(STONE))
        for j in range(3):
            a, b = .71 + 1.43 * j, .71 + 1.43 * (j + 1)
            slab(m, flat(T - .06, x, 0), rect(-.99, .99, a + .01, b - .01, r.choice((0, 0, .08)), r.choice("abcd")), .06 + r.uniform(-.01, .008), "VN_SLAB", .012, col=r.choice(STONE))
    for i in range(7):
        a = -2 + .57 * i
        w = r.uniform(.3, .55)
        m.face([(a, .78, T + .006), (a + w, .78, T + .006), (a + w, .88, T + .006), (a, .88, T + .006)], "VN_GOLDPAINT")
    oblong_hull(m, -2, 2, -.06, 5, -.1, T)
    return m


def ramp():
    """The platform's end: a slope down with a rail. Down towards +x."""
    m = Mesh()
    n = 6
    for i in range(n):
        a, b = 3 * i / n, 3 * (i + 1) / n
        za, zb = .38 * (1 - a / 3), .38 * (1 - b / 3)
        m.face([(a, 0, za), (b, 0, zb), (b, 5, zb), (a, 5, za)], "VN_SLAB")
        m.box(a + .02, a + .06, .1, 4.9, za - .02, za + .008, "CONCDARK", skip="-z")
    for y, s in ((0, 1), (5, -1)):
        f = [(0, y, -.1), (3, y, -.1), (3, y, 0), (0, y, .38)]
        m.face(f if s > 0 else f[::-1], "VN_SLAB")
    for x, z in ((.1, .37), (1.5, .19), (2.9, .01)):
        m.tube([(x, .12, z - .1), (x, .12, z + .95)], .024, "RUST", 6)
    for k in (.5, .95):
        m.tube([(.1, .12, .37 + k), (2.9, .12, .01 + k)], .024, "VN_STEEL", 6)
    hull(m, [(0, 0), (1.5, 0), (1.5, 5), (0, 5)], 0, .28)
    return m


def shelter():
    """A small stop's roof: eight metres of corrugated iron on old rails for posts, a boarded back, a bench, the clock that has stopped, a notice board."""
    r = random.Random(271)
    m = Mesh()
    for x in (-3.6, 0, 3.6):
        for y in (-1.3, 1.1):
            block(m, x - .16, x + .16, y - .16, y + .16, 0, .14, "CONC", .02)
            m.box(x - .05, x + .05, y - .06, y + .06, .1, 3.1 if y > 0 else 3.3, "RUST")
        m.tube([(x, 1.1, 3.02), (x, -1.3, 3.22), (x, -2.1, 3.3)], .05, "RUST", 6)
        m.tube([(x, -1.3, 2.6), (x, -1.9, 3.24)], .03, "RUST", 5)
        m.tube([(x, -1.3, 2.7), (x, -.7, 3.14)], .03, "RUST", 5)
    for y, z in ((1.25, 3.03), (.2, 3.12), (-.9, 3.22), (-2.0, 3.32)):
        block(m, -4.2, 4.2, y - .04, y + .04, z, z + .09, "PLANKS", .008)
    for i in range(9):  # sheets, each lapped and a little askew
        x0 = -4.35 + .96 * i
        lift = r.uniform(0, .02) + .012 * (i % 2)
        g = r.uniform(.7, 1.05)
        for a, b, za in ((1.55, -.4, .0), (-.25, -2.35, .012)):
            m.grid(lambda u, v, a=a, b=b, za=za: (x0 + 1.02 * u, a + (b - a) * v, 3.115 - .09 * ((a + (b - a) * v) - 1.25) + lift + za + .02 * math.cos(TAU * 13 * u)), 52, 2, "SHEET", (g, g, g))
        for y in (1.2, .2, -.9, -2.0):
            for k in (.2, .7):
                m.ball(x0 + k, y, 3.115 - .09 * (y - 1.25) + lift + .034, .02, .02, .012, "RUST", 6, 4)
    for i in range(28):  # boards of the back wall, one gone
        if i == 19:
            continue
        x = -3.62 + .26 * i
        g = r.uniform(.7, 1.1)
        block(m, x, x + .25, 1.12, 1.145, .2 + r.uniform(-.03, .03), 2.9 + r.uniform(-.02, .04), "PAINTWOOD", .004) if r.random() < .9 else block(m, x, x + .25, 1.12, 1.145, .2, 2.86, "PLANKS", .004)
    for z in (.7, 1.6, 2.6):
        block(m, -3.65, 3.65, 1.06, 1.12, z, z + .09, "PLANKS", .006)
    for i in range(3):
        block(m, -3.0, 1.4, .55 + .14 * i, .67 + .14 * i, .44, .475, "PLANKS", .006)
    for x in (-2.7, -.8, 1.1):
        block(m, x - .04, x + .04, .56, 1.05, 0, .44, "PLANKS", .008)
        m.tube([(x, .6, .1), (x, 1.04, .4)], .018, "RUST", 5)
    slab(m, front(1.05), rect(2.0, 3.3, 1.1, 2.1, .02), .03, "PLANKS", .008)
    for k in range(6):
        a, b = 2.06 + .4 * (k % 3), 1.16 + .47 * (k // 3)
        w = r.uniform(.24, .34)
        h_ = r.uniform(.3, .42)
        q = r.uniform(-.02, .02)
        m.face([(a, 1.018, b + q), (a + w, 1.018, b), (a + w - q, 1.016, b + h_), (a - q, 1.016, b + h_ + q)], "VN_PAPER", (r.uniform(.7, 1), r.uniform(.7, 1), r.uniform(.6, .9)))
        for j in range(5):
            m.box(a + .03, a + w * r.uniform(.5, .9), 1.012, 1.015, b + .06 + .05 * j, b + .07 + .05 * j, "DARK")
    for x in (-1.9, 1.9):
        venue_lamps.pendant(m, x, -.2, 3.13, 1.1, .35)
    block(m, 3.8, 4.15, -1.0, -.5, 0, 1.0, "VN_NAVY", .03)  # a bin and a water butt under the gutter's end
    lathe(m, -4.05, 1.5, 0, [(.0, 0), (.3, 0), (.34, .3), (.34, .6), (.3, .92), (.27, .92), (.27, .84), (.0, .84)], "PLANKS", 18)
    for z in (.18, .72):
        lathe(m, -4.05, 1.5, z, [(.345, 0), (.355, .02), (.345, .05)], "RUST", 18)
    m.tube([(-4.3, 1.62, 3.0), (4.4, 1.62, 3.08)], .07, "VN_STEEL", 8)
    m.tube([(-4.2, 1.62, 3.0), (-4.12, 1.56, 2.6), (-4.05, 1.5, 1.0)], .035, "VN_STEEL", 7)
    oblong_hull(m, -3.7, 3.7, 1.0, 1.2, 0, 3)
    oblong_hull(m, -3.0, 1.4, .5, 1.0, 0, .48)
    for x in (-3.6, 0, 3.6):
        oblong_hull(m, x - .16, x + .16, -1.46, -1.14, 0, 3)
    return m


def name_board():
    """The stop's name goes on this by the game: two posts of old rail, a boarded face between them."""
    m = Mesh()
    for x in (-1.45, 1.45):
        m.box(x - .05, x + .05, -.05, .05, -.1, 2.5, "RUST")
        oblong_hull(m, x - .08, x + .08, -.08, .08, 0, 2.5)
    for i in range(4):
        block(m, -1.6, 1.6, -.085, -.055, 1.6 + .19 * i, 1.785 + .19 * i, "VN_ENAMEL", .006)
    for z in (1.58, 2.36):
        block(m, -1.64, 1.64, -.1, -.05, z - .03, z + .03, "VN_NAVY", .008)
    for x in (-1.45, 1.45):
        for z in (1.7, 2.25):
            stud(m, front(-.085), x, z, 0, .022, "IRON")
    m.tube([(0, .0, 2.4), (0, -.05, 2.75), (0, -.4, 2.85), (0, -.55, 2.72)], .016, "VN_STEEL", 6)
    venue_lamps.beam(m, (0, -.57, 2.68), (0, .4, -1), .1, guard=0, cap=False, fins=2)
    return m


def lamp():
    """A platform lamp: a tapered iron post, a cross bar, an enamelled shade."""
    m = Mesh()
    lathe(m, 0, 0, 0, [(.16, 0), (.16, .08), (.1, .14), (.09, .5), (.055, .6), (.045, 3.6), (.06, 3.64), (.06, 3.7), (.02, 3.8), (.0, 3.95)], "VN_NAVY", 14)
    m.tube([(0, 0, 3.4), (0, -.35, 3.72), (0, -.85, 3.7)], .022, "VN_NAVY", 7)
    m.tube([(0, 0, 3.05), (0, -.4, 3.5)], .014, "VN_NAVY", 6)
    venue_lamps.pendant(m, 0, -.82, 3.7, 1.1, .2)
    m.tube([(-.2, 0, 3.0), (.2, 0, 3.0)], .018, "VN_NAVY", 6)
    oblong_hull(m, -.14, .14, -.14, .14, 0, 3.7)
    return m


# ---- The port -----------------------------------------------------------------------------------------------------------------------

def quay():
    """Eight metres of quay wall: stone blocks down into the water, a coping, tyres for fenders, a ladder, a bollard, crane rails. The sea towards -Y; its top at 0."""
    r = random.Random(281)
    m = Mesh()
    m.box(-4, 4, .1, 6, -5, -.05, "CONCDARK", skip="-z")
    from venue_station import ashlar
    ashlar(m, r, front(.1), -4, 4, -5, -.32, None, .78, 1.6, .1, "PIERCONC")
    for i in range(5):
        x = -3.2 + 1.6 * i
        slab(m, flat(-.32, x, 0), rect(-.793, .793, -.08, .95), .32 + r.uniform(-.006, .006), "VN_BONE", .05, col=r.choice(STONE))
    for i in range(4):
        for j in range(3):
            slab(m, flat(-.06, -3 + 2 * i, 0), rect(-.99, .99, .96 + 1.68 * j + .01, .96 + 1.68 * (j + 1) - .01), .06 + r.uniform(-.008, .006), "VN_SLAB", .014, col=r.choice(STONE))
    for x in (-2.8, 0, 2.8):  # fenders: lorry tyres on chains
        for k in range(2):
            c = (x + r.uniform(-.05, .05), -.2, -1.0 - 1.15 * k)
            n, q = 28, 8
            m.grid(lambda u, v, c=c: (c[0] + (.42 + .16 * math.cos(TAU * v)) * math.cos(TAU * u), c[1] + .17 * math.sin(TAU * v), c[2] + (.42 + .16 * math.cos(TAU * v)) * math.sin(TAU * u)), n, q, "VN_MAT")
        for s in (-.18, .18):
            for k in range(9):
                z = -.12 - .075 * k
                m.tube([(x + s, -.12 - .03 * (k % 2), z), (x + s, -.12 - .03 * ((k + 1) % 2), z - .09)], .014, "RUST", 5)
    for x in (1.35, 1.75):
        m.tube([(x, .35, .02), (x, -.05, .35), (x, -.16, .0), (x, -.16, -4.8)], .025, "RUST", 6)
    for i in range(15):
        m.tube([(1.35, -.16, -.3 - .3 * i), (1.75, -.16, -.3 - .3 * i)], .017, "RUST", 5)
    k0 = len(m.v)
    lathe(m, -1.5, .55, 0, [(.3, 0), (.3, .05), (.2, .09), (.16, .3), (.2, .42), (.3, .5), (.28, .58), (.12, .62), (.0, .63)], "IRON", 20)
    for a in range(6):
        lathe(m, -1.5 + .25 * math.cos(TAU * a / 6), .55 + .25 * math.sin(TAU * a / 6), .05, [(.03, 0), (.03, .02), (.0, .03)], "RUST", 6)
    pts = []
    for k in range(40):  # a mooring line round it
        a = TAU * k / 13
        pts.append((-1.5 + .21 * math.cos(a), .55 + .21 * math.sin(a), .13 + .05 * (k / 13)))
    m.tube(pts + [(-1.2, .2, .2), (-1.1, -.15, .02), (-1.0, -.35, -1.5), (-.9, -.6, -4.8)], .03, "ROPE", 6)
    for y in (1.6,):
        for s in (-1, 1):
            m.box(-4, 4, y + s * .07 - .03, y + s * .07 + .03, -.03, .004, "RUST", skip="-z")
        m.box(-4, 4, y - .03, y + .03, -.03, .006, "VN_RAIL", skip="-z")
    oblong_hull(m, -4, 4, -.05, 6, -5, 0)
    oblong_hull(m, -1.8, -1.2, .25, .85, 0, .6)
    return m


def port_crane():
    """The harbour crane: a riveted portal on rails that a train passes under, a turning house with its counterweight, a lattice jib 26 m long, hook and slings.
    Its track runs along x, 8 m wide; the jib points to -Y, over the water."""
    r = random.Random(291)
    m = Mesh()
    B, H, D = 4.0, 6.4, 3.2

    def lattice(p, q, w0, w1, n, bar=.05, web=.028, mat="VN_NAVY", up=(0, 0, 1)):
        """A four-cornered truss from p to q, w0 wide at its foot and w1 at its head."""
        d = [q[i] - p[i] for i in range(3)]
        l = math.sqrt(sum(a * a for a in d))
        d = [a / l for a in d]
        a = (d[1] * up[2] - d[2] * up[1], d[2] * up[0] - d[0] * up[2], d[0] * up[1] - d[1] * up[0])
        l2 = math.sqrt(sum(v * v for v in a))
        a = [v / l2 for v in a]
        b = (a[1] * d[2] - a[2] * d[1], a[2] * d[0] - a[0] * d[2], a[0] * d[1] - a[1] * d[0])

        def c(k, t):
            w = (w0 + (w1 - w0) * t) / 2
            s, u = ((-1, -1), (1, -1), (1, 1), (-1, 1))[k]
            return tuple(p[i] + d[i] * l * t + a[i] * s * w + b[i] * u * w for i in range(3))
        for k in range(4):
            m.tube([c(k, 0), c(k, 1)], bar, mat, 6)
            for i in range(n):
                t0, t1 = i / n, (i + 1) / n
                e, g = (k, (k + 1) % 4) if i % 2 else ((k + 1) % 4, k)
                m.tube([c(e, t0), c(g, t1)], web, mat, 5)
                m.tube([c(k, t1), c((k + 1) % 4, t1)], web, mat, 5)
        return c
    for x in (-D, D):
        for y in (-B, B):
            for (a, p), (b, q) in (((1.0, .75), (.0, H)),):
                sweep(m, [(y * 1.0, .75), (y * .92, H)], [(.5, .5), (.38, .46)], "VN_NAVY", x)
            for s in (-1, 1):
                fr = left(x - .26, -0) if s < 0 else right(x + .26)
            k0 = len(m.v)
            block(m, x - 1.0, x + 1.0, y - .22, y + .22, .38, .8, "VN_NAVY", .03)  # the wheel bogie
            for w in (-.62, .62):
                k1 = len(m.v)
                lathe(m, 0, 0, -.1, [(.0, 0), (.12, 0), (.14, .03), (.26, .03), (.3, .0), (.35, .0), (.35, .05), (.3, .06), (.3, .17), (.12, .19), (.0, .19)], "IRON", 24)
                between(m, k1, lambda a, b, c, x=x, y=y, w=w: (x + w + a, y + c, .3 + b))
            block(m, x - 1.12, x - 1.0, y - .12, y + .12, .5, .68, "VN_GOLDPAINT", .02)
            block(m, x + 1.0, x + 1.12, y - .12, y + .12, .5, .68, "VN_GOLDPAINT", .02)
            oblong_hull(m, x - 1.1, x + 1.1, y - .3, y + .3, 0, 3)
    for x in (-D, D):
        block(m, x - .22, x + .22, -B, B, H - .25, H + .25, "VN_NAVY", .02)
        for fr in (left(x - .22), right(x + .22)):
            studs(m, fr, -B + .1, B - .1, H - .22, H + .22, 0, .4, .05, r=.02)
        for s in (-1, 1):
            m.tube([(x, s * B * .93, 4.6), (x, s * 1.8, H - .2)], .08, "VN_NAVY", 7)
    for y in (-B * .92, B * .92):
        block(m, -D, D, y - .2, y + .2, H - .25, H + .25, "VN_NAVY", .02)
        m.tube([(-D, y, 1.0), (D, y, H - .3)], .045, "VN_NAVY", 6) if y > 0 else None
        m.tube([(D, y, 1.0), (-D, y, H - .3)], .045, "VN_NAVY", 6) if y > 0 else None
    m.box(-D, D, -B * .9, B * .9, H + .2, H + .26, "IRON")
    for x in (-D - .1, D + .1):  # deck rail and the ladder up
        for z in (.55, 1.05):
            m.tube([(x, -B, H + .26 + z), (x, B, H + .26 + z)], .022, "VN_GOLDPAINT", 6)
        for k in range(7):
            y = -B + 2 * B * k / 6
            m.tube([(x, y, H + .2), (x, y, H + 1.31)], .022, "VN_GOLDPAINT", 6)
    for y in (-B, B):
        for z in (.55, 1.05):
            m.tube([(-D - .1, y, H + .26 + z), (D + .1, y, H + .26 + z)], .022, "VN_GOLDPAINT", 6)
    for x in (D + .28, D + .72):
        m.tube([(x, B * .6, .4), (x, B * .6, H + 1.3)], .024, "VN_GOLDPAINT", 6)
    for i in range(22):
        m.tube([(D + .28, B * .6, .6 + .3 * i), (D + .72, B * .6, .6 + .3 * i)], .015, "VN_STEEL", 5)
    z0 = H + .26
    lathe(m, 0, 0, z0, [(1.7, 0), (1.7, .22), (1.55, .3), (1.5, .55), (1.75, .6), (1.75, .75)], "IRON", 40)
    for k in range(60):
        a = TAU * k / 60
        block(m, 1.72 * math.cos(a) - .03, 1.72 * math.cos(a) + .03, 1.72 * math.sin(a) - .03, 1.72 * math.sin(a) + .03, z0 + .05, z0 + .18, "VN_STEEL", .005)
    z1 = z0 + .75
    block(m, -1.75, 1.75, -2.2, 3.6, z1, z1 + .3, "VN_NAVY", .03)
    for i in range(8):  # the house: boards of corrugated iron over a frame
        for x, fr in ((-1.7, left(-1.7)), (1.7, right(1.7))):
            y = -1.0 + .55 * i
            g = r.uniform(.75, 1.0)
            m.grid(lambda u, v, x=x, y=y: (x + .02 * math.cos(TAU * 7 * u) * (1 if x > 0 else -1), y + .55 * u * (1 if x > 0 else -1) + (0 if x > 0 else .55), z1 + .3 + 2.3 * v), 28, 1, "SHEET", (g, g, g))
    for y, s in ((-1.0, -1), (3.4, 1)):
        block(m, -1.7, 1.7, y - .04, y + .04, z1 + .3, z1 + 2.6, "VN_GREY", .01)
    for x in (-1.72, 1.72):
        for y in (-1.0, 1.2, 3.4):
            block(m, x - .06, x + .06, y - .06, y + .06, z1 + .3, z1 + 2.65, "VN_NAVY", .01)
    for s in (-1, 1):
        q = [(s * 1.95, -1.25, z1 + 2.6), (s * 1.95, 3.6, z1 + 2.6), (0, 3.6, z1 + 3.1), (0, -1.25, z1 + 3.1)]
        m.face(q if s > 0 else q[::-1], "ROOF")
        m.face([(a, b, c - .05) for a, b, c in (q[::-1] if s > 0 else q)], "VN_DARKM")
    block(m, -1.6, 1.6, 3.6, 4.7, z1 - .3, z1 + 1.7, "RUST", .06)  # counterweight
    tube_text(m, back(4.7, 0, 0), "3 T", -.8, z1 + .4, .7, "VN_LINE", .05, .02, n=5)
    k0 = len(m.v)
    block(m, .5, 1.75, -2.2, -1.0, z1 + .3, z1 + 2.4, "VN_ENAMEL", .03)  # the driver's cab
    for fr, a, b in ((front(-2.2), .6, 1.65), (right(1.75), -2.1, -1.1), (left(.5), 1.1, 2.1)):
        pane(m, fr, a, b, z1 + 1.15, z1 + 2.2, .004, "PANE")
        slab(m, fr, rect((a + b) / 2 - .02, (a + b) / 2 + .02, z1 + 1.15, z1 + 2.2), .03, "VN_ENAMEL", .006)
    block(m, .4, 1.85, -2.35, -.95, z1 + 2.4, z1 + 2.47, "VN_GREY", .02)
    tip = (0, -21.5, z1 + 17.5)
    for s in (-1, 1):
        lattice((s * .75, -2.2, z1 + .3), (s * .25, tip[1], tip[2]), .7, .34, 22, .045, .022, up=(1, 0, 0))
    for i in range(12):
        t = (i + 1) / 13
        y, z = -2.2 + (tip[1] + 2.2) * t, z1 + .3 + (tip[2] - z1 - .3) * t
        w = .75 - .5 * t
        m.tube([(-w, y, z), (w, y, z)], .03, "VN_NAVY", 5)
    mast = (0, 1.0, z1 + 6.6)
    for s in (-1, 1):
        m.tube([(s * 1.4, -.6, z1 + .3), (s * .3, mast[1], mast[2])], .08, "VN_NAVY", 7)
        m.tube([(s * 1.4, 3.2, z1 + .3), (s * .3, mast[1], mast[2])], .07, "VN_NAVY", 7)
        m.tube([(s * .3, mast[1], mast[2]), (s * .2, tip[1] + .5, tip[2] + .1)], .022, "IRON", 5)
        k1 = len(m.v)
        lathe(m, 0, 0, -.05, [(.0, 0), (.1, 0), (.12, .02), (.3, .02), (.34, .0), (.38, .0), (.34, .05), (.38, .1), (.3, .08), (.12, .08), (.0, .1)], "IRON", 24)
        between(m, k1, lambda a, b, c, s=s: (s * .3 + c, mast[1] + a, mast[2] + b))
    m.tube([(-.4, mast[1], mast[2]), (.4, mast[1], mast[2])], .06, "IRON", 8)
    k1 = len(m.v)
    lathe(m, 0, 0, -.05, [(.0, 0), (.1, 0), (.3, .02), (.4, .0), (.36, .05), (.4, .1), (.3, .08), (.1, .1), (.0, .1)], "IRON", 24)
    between(m, k1, lambda a, b, c: (c, tip[1] + a, tip[2] + b))
    hook = 5.0
    for x in (-.03, .03):
        m.tube([(x, tip[1] - .38, tip[2]), (x, tip[1] - .38, hook + .9)], .013, "IRON", 5)
    m.tube([(0, 2.0, z1 + 1.8), (0, mast[1], mast[2] + .3), (0, tip[1], tip[2] + .4)], .013, "IRON", 4)
    y = tip[1] - .38
    block(m, -.16, .16, y - .14, y + .14, hook + .3, hook + .95, "VN_GOLDPAINT", .03)
    m.tube([(0, y, hook + .3), (0, y, hook + .1), (0, y - .16, hook - .05), (0, y - .1, hook - .25), (0, y + .1, hook - .25), (0, y + .19, hook - .08)], [.045, .045, .05, .055, .045, .015], "IRON", 8)
    for s in (-1, 1):
        for q in (-1, 1):
            m.tube([(0, y, hook - .2), (s * .8, y + q * .5, hook - 1.6)], .014, "ROPE", 5)
    crate(m, r, 0, y, hook - 2.7, 1.7, 1.1, 1.1, "PLANKS")
    venue_lamps.beam(m, (0, -12.0, z1 + 8.2), (0, -.3, -1), .22, guard=2)
    venue_lamps.beacon(m, 0, tip[1], tip[2] + .4, 1.4)
    return m


def boxes(kind):
    """Goods on the quay: shipping boxes with ribs and doors, one on two; or bales, barrels and crates under a net."""
    r = random.Random(301 + ord(kind))
    m = Mesh()

    def container(x, y, z, mat, style):
        k0 = len(m.v)
        L, W, H = 6.06, 2.44, 2.59
        for sx in (-1, 1):
            for sy in (-1, 1):
                block(m, sx * L / 2 - .09, sx * L / 2 + .09, sy * W / 2 - .09, sy * W / 2 + .09, 0, H, mat, .02)
                for zz in (0, H - .12):
                    block(m, sx * L / 2 - .1, sx * L / 2 + .1, sy * W / 2 - .1, sy * W / 2 + .1, zz, zz + .12, "IRON", .02)
        for sy in (-1, 1):
            block(m, -L / 2, L / 2, sy * W / 2 - .05, sy * W / 2 + .05, 0, .16, mat, .01)
            block(m, -L / 2, L / 2, sy * W / 2 - .05, sy * W / 2 + .05, H - .1, H, mat, .01)
            n = 20
            for i in range(n):  # pressed ribs
                a = -L / 2 + .1 + (L - .2) * i / n
                w = (L - .2) / n
                P = [(a, .0), (a + w * .35, .0), (a + w * .5, .036), (a + w * .85, .036), (a + w, .0)]
                for (p, d), (q, e) in zip(P, P[1:]):
                    f = [(p, sy * (W / 2 - .06 + d), .16), (q, sy * (W / 2 - .06 + e), .16), (q, sy * (W / 2 - .06 + e), H - .1), (p, sy * (W / 2 - .06 + d), H - .1)]
                    m.face(f if sy < 0 else f[::-1], mat, style)
        m.box(-L / 2, L / 2, -W / 2, W / 2, H - .06, H - .02, mat, style)
        m.box(-L / 2 + .02, -L / 2 + .06, -W / 2, W / 2, .1, H - .05, mat, style)
        fr = right(L / 2 - .02)
        for s in (-1, 1):
            a, b = sorted((s * .015, s * 1.13))
            slab(m, fr, rect(a, b, .15, H - .12), .05, mat, .01, col=style)
            for q in (.28, .8):
                x_ = s * q
                m.tube([at(fr, x_, .1, .08), at(fr, x_, H - .06, .08)], .018, "VN_STEEL", 6)
                for zz in (.35, 1.2, 2.1):
                    slab(m, fr, rect(x_ - .05, x_ + .05, zz - .04, zz + .04), .1, "VN_STEEL", .008)
                m.tube([at(fr, x_, 1.05, .1), at(fr, x_ - s * .3, 1.02, .11)], .014, "VN_STEEL", 5)
        between(m, k0, lambda a, b, c: (x + a, y + b, z + c))
    if kind == "A":
        container(0, -1.3, 0, "SHEETBOX", (.42, .10, .07))
        container(.12, 1.32, 0, "SHEETBOX", (.09, .19, .27))
        container(-.15, -1.2, 2.6, "SHEETBOX", (.55, .52, .46))
        oblong_hull(m, -3.1, 3.1, -2.55, 2.55, 0, 2.6)
        oblong_hull(m, -3.2, 2.9, -2.45, .05, 2.6, 5.2)
    else:
        for i in range(3):
            for j in range(2):
                crate(m, r, -2.0 + 1.25 * i, -.7 + 1.2 * j, 0, 1.15, 1.05, .95, "PLANKS")
        crate(m, r, -1.4, -.1, .95, 1.1, 1.0, .85, "PLANKS")
        for i in range(5):
            x, y = 1.9 + .66 * (i % 3), -.9 + .68 * (i // 3)
            lathe(m, x, y, 0, [(.0, .02), (.29, .02), (.3, 0), (.3, .3), (.315, .31), (.3, .32), (.3, .58), (.315, .59), (.3, .6), (.3, .88), (.28, .88), (.27, .85), (.0, .85)], r.choice(("VN_NAVY", "RUST", "BANNER")), 22)
        for i in range(4):
            x, y, z = -.1 + .0 * i, 1.35, .0 + .5 * (i // 2)
            k0 = len(m.v)
            block(m, -.5, .5, -.32, .32, 0, .48, "VN_SACK", .06)
            for q in (-.25, .25):
                m.tube([(q, -.33, 0), (q, -.335, .48), (q, .335, .485), (q, .33, 0)], .014, "ROPE", 5)
            between(m, k0, lambda a, b, c, i=i: (2.0 + 1.08 * (i % 2) + a, .75 + b * 1.0, .0 + .5 * (i // 2) + c))
        oblong_hull(m, -2.6, 1.1, -1.25, 1.05, 0, 1.8)
        oblong_hull(m, 1.55, 3.6, -1.25, 1.1, 0, .95)
    return m


def ship():
    """A small coaster at the quay: riveted hull, hatches, derrick, a white deckhouse with its funnel. 34 m along x, bow at +x; the water's surface at 0, her quay side at -Y or +Y."""
    r = random.Random(311)
    m = Mesh()
    L, W = 17.0, 3.9

    def half(t):  # t -1..1 along
        return W * (1 - max(0, (t - .45) / .55) ** 2.0) ** .6 * (1 - .28 * max(0, (-t - .7) / .3) ** 2) if t < 1 else .02

    def deck(t):
        return 2.5 + 1.5 * max(0, t) ** 2.2 + .5 * max(0, -t) ** 2

    def side_(s):
        def f(u, v):
            t = -1 + 2 * u
            z = -2.2 + (deck(t) + .75 + 2.2) * v
            k = min(1, max(0, (z + 2.2) / 2.6))
            rake = 1.3 * max(0, (t - .6) / .4) * (z + 2.2) / 6
            return L * t + rake - (.8 if t < -.98 else 0) * 0, s * half(t) * (.72 + .28 * k ** .6), z
        return f
    for s in (-1, 1):
        f = side_(s)
        nu, nv = 60, 14
        for j in range(nv):
            for i in range(nu):
                p = [f(i / nu, j / nv), f((i + 1) / nu, j / nv), f((i + 1) / nu, (j + 1) / nv), f(i / nu, (j + 1) / nv)]
                z = (p[0][2] + p[2][2]) / 2
                m.face(p if s < 0 else p[::-1], "RUST" if z < .3 else "VN_ENAMEL" if .3 < z < .5 else "VN_NAVY", smooth=True)
                if j == nv - 1:
                    m.face([(a, b * .985, c) for a, b, c in (p[::-1] if s < 0 else p)], "VN_ENAMEL")
        for v in (.32, .52, .72, .9):  # plate laps with rivets
            m.tube([f(i / 60, v) for i in range(61)], .022, "VN_NAVY" if v > .45 else "RUST", 4)
        m.tube([f(i / 60, 1) for i in range(61)], .06, "PLANKS", 6)
        for i in range(9):
            p = f(.12 + .085 * i, .74)
            k0 = len(m.v)
            lathe(m, 0, 0, 0, [(.2, 0), (.2, .05), (.15, .05), (.14, .02), (.0, .02)], "RAILBRASS", 18)
            m.face([(.14 * math.cos(TAU * k / 14), .14 * math.sin(TAU * k / 14), .026) for k in range(14)], "PANE")
            between(m, k0, lambda a, b, c, p=p, s=s: (p[0] + a, p[1] + s * (c - .02), p[2] + b)) if i not in (3, 6) else between(m, k0, lambda a, b, c: (p[0], p[1] * .5, p[2]))
    stern = [[side_(s)(0, j / 14) for j in range(15)] for s in (-1, 1)]
    for j in range(14):  # the flat stern: its plates, her name and home port
        q = [stern[1][j], stern[0][j], stern[0][j + 1], stern[1][j + 1]]
        z = (q[0][2] + q[2][2]) / 2
        m.face(q, "RUST" if z < .3 else "VN_ENAMEL" if .3 < z < .5 else "VN_NAVY")
    for s in (-1, 1):
        m.tube([(x - .01, y, z) for x, y, z in stern[(s + 1) // 2]], .05, "VN_NAVY", 6)
    m.tube([(x - .01, y, z) for x, y, z in (stern[0][14], stern[1][14])], .06, "PLANKS", 6)
    tube_text(m, left(-L - .02), "PATIENCE", -1.35, 1.75, .42, "VN_ENAMEL", .03, .008)
    tube_text(m, left(-L - .02), "SALTREACH", -.86, 1.2, .24, "VN_ENAMEL", .018, .006)
    n = 40
    for i in range(n):
        a, b = -1 + 2 * i / n, -1 + 2 * (i + 1) / n
        m.face([(L * a, -half(a) * .98, deck(a)), (L * b, -half(b) * .98, deck(b)), (L * b, half(b) * .98, deck(b)), (L * a, half(a) * .98, deck(a))], "PLANKS")
    z = 2.55
    for x0, x1 in ((1.0, 5.6), (7.2, 10.8)):  # hatches under canvas
        block(m, x0, x1, -1.9, 1.9, z, z + 1.0, "VN_GREY", .04)
        m.grid(lambda u, v, x0=x0, x1=x1: (x0 - .06 + (x1 - x0 + .12) * u, -1.96 + 3.92 * v, z + 1.02 + .12 * math.sin(math.pi * v) + .012 * math.sin(31 * u) * math.sin(17 * v)), 26, 16, "TARP")
        for k in range(6):
            y = x0 + (x1 - x0) * (k + .5) / 6
            m.tube([(y, -1.98, z + .7), (y, -1.4, z + 1.12), (y, 0, z + 1.17), (y, 1.4, z + 1.12), (y, 1.98, z + .7)], .018, "ROPE", 5)
    x = 6.4
    lathe(m, x, 0, z, [(.3, 0), (.24, .2), (.2, 4), (.13, 9.0), (.18, 9.05), (.18, 9.2), (.0, 9.3)], "VN_ENAMEL", 16)
    for s in (-1, 1):
        m.tube([(x + s * .3, 0, z + 1.2), (x + s * 5.0, s * 1.2, z + 7.2)], .09, "VN_ENAMEL", 8)
        m.tube([(x, 0, z + 8.8), (x + s * 5.0, s * 1.2, z + 7.2)], .015, "IRON", 4)
        m.tube([(x + s * 5.0, s * 1.2, z + 7.2), (x + s * 5.0, s * 1.2, z + 2.2)], .012, "IRON", 4)
        for q in (-1, 1):
            m.tube([(x, 0, z + 8.6), (x + q * 1.6, s * 3.5, z + .4)], .015, "IRON", 4)
    # Deckhouse aft: two storeys, the bridge, boats, the funnel.
    for x0, x1, w, z0, z1 in ((-14.4, -4.6, 2.9, z, z + 2.4), (-12.6, -6.2, 2.5, z + 2.5, z + 4.8)):
        block(m, x0, x1, -w, w, z0, z1, "VN_ENAMEL", .05)
        block(m, x0 - .4, x1 + .4, -w - .45, w + .45, z1, z1 + .1, "PLANKS", .02)
        for s in (-1, 1):
            fr = front(-w) if s < 0 else back(w)
            nn = int((x1 - x0) / 1.25)
            for i in range(nn):
                a = x0 + .4 + 1.25 * i
                a, b = (a, a + .62) if s < 0 else (-a - .62, -a)
                if z0 > z + 1 or i % 4 != 2:
                    pane(m, fr, a, b, z0 + 1.1, z0 + 1.75, .01)
                    for q in (rect(a - .06, b + .06, z0 + 1.04, z0 + 1.1), rect(a - .06, b + .06, z0 + 1.75, z0 + 1.81), rect(a - .06, a, z0 + 1.1, z0 + 1.75), rect(b, b + .06, z0 + 1.1, z0 + 1.75)):
                        slab(m, fr, q, .03, "RAILBRASS", .006)
                else:
                    slab(m, fr, rect(a - .05, b + .15, z0 + .12, z0 + 2.0, .06), .05, "PLANKS", .01)
            y = s * (w + .42)
            for zz in (.5, 1.0):
                m.tube([(x0 - .35, y, z1 + .1 + zz), (x1 + .35, y, z1 + .1 + zz)], .018, "VN_ENAMEL", 5)
            for i in range(10):
                q = x0 - .35 + (x1 - x0 + .7) * i / 9
                m.tube([(q, y, z1 + .05), (q, y, z1 + 1.12)], .02, "VN_ENAMEL", 5)
    # The deckhouse's back: a storm door, portholes, a ladder to the bridge deck, pipes, a locker, a hose reel, a life ring.
    fr = left(-14.4)
    slab(m, fr, rect(-.42, .42, z + .12, z + 1.95, .08), .06, "PLANKS", .012)
    slab(m, fr, rect(-.5, .5, z + 1.98, z + 2.08), .16, "VN_ENAMEL", .01)
    for a in (-2.1, -1.1, 1.1, 2.1):
        k0 = len(m.v)
        lathe(m, 0, 0, 0, [(.23, 0), (.23, .05), (.17, .05), (.16, .02), (.0, .02)], "RAILBRASS", 18)
        m.face([(.16 * math.cos(TAU * k / 14), .16 * math.sin(TAU * k / 14), .026) for k in range(14)], "PANE")
        between(m, k0, lambda p, q, c, a=a: (-14.4 - c, a + p, z + 1.5 + q))
    for y in (.62, .98):
        m.tube([(-14.62, y, z + .1), (-14.62, y, z + 3.4)], .02, "VN_ENAMEL", 5)
    for i in range(10):
        m.tube([(-14.62, .62, z + .3 + .3 * i), (-14.62, .98, z + .3 + .3 * i)], .014, "VN_ENAMEL", 5)
    for y, q in ((-2.72, .05), (2.7, .035), (2.58, .025)):
        m.tube([(-14.47, y, z + .05), (-14.47, y, z + 2.38)], q, "VN_ENAMEL", 7)
    block(m, -15.2, -14.5, -2.4, -1.0, z, z + .7, "PLANKS", .03)
    fr = left(-12.6)
    slab(m, fr, rect(-1.9, -1.1, z + 2.7, z + 4.5, .08), .05, "PLANKS", .012)
    pane(m, fr, .3, 1.3, z + 3.5, z + 4.2, .01)
    for q in (rect(.22, 1.38, z + 3.42, z + 3.5), rect(.22, 1.38, z + 4.2, z + 4.28), rect(.22, .3, z + 3.5, z + 4.2), rect(1.3, 1.38, z + 3.5, z + 4.2)):
        slab(m, fr, q, .035, "RAILBRASS", .006)
    m.grid(lambda u, v: (-12.68 - .05 * math.sin(TAU * v), -.4 + (.3 + .06 * math.cos(TAU * v)) * math.cos(TAU * u), z + 3.7 + (.3 + .06 * math.cos(TAU * v)) * math.sin(TAU * u)), 24, 8, "BANNER")
    m.tube([(-12.66, 2.2, z + 2.6), (-12.66, 2.2, z + 4.7)], .04, "VN_ENAMEL", 7)
    fr = right(-6.2)
    for i in range(5):
        a = -2.2 + .9 * i
        pane(m, fr, a, a + .72, z + 3.6, z + 4.4, .012)
        slab(m, fr, rect(a + .72, a + .9, z + 3.5, z + 4.5), .03, "PLANKS", .008)
    zt = z + 4.9
    lathe(m, -10.4, 0, zt, [(.95, 0), (.95, .1), (.8, .16), (.78, 1.9), (.79, 1.9), (.79, 2.5), (.8, 2.5), (.8, 3.1), (.86, 3.16), (.8, 3.24), (.72, 3.2), (.72, 2.6)], "BANNER", 28)
    lathe(m, -10.4, 0, zt + 2.5, [(.805, 0), (.805, .6), (.865, .66), (.8, .75)], "IRON", 28)
    lathe(m, -10.4, 0, zt + 1.7, [(.79, 0), (.8, .02), (.8, .18), (.79, .2)], "VN_GOLD", 28)
    for s in (-1, 1):  # ventilators and boats
        m.tube([(-8.0, s * 1.4, zt), (-8.0, s * 1.4, zt + 1.1), (-7.9, s * 1.4, zt + 1.4), (-7.6, s * 1.4, zt + 1.5)], [.16, .16, .22, .34], "VN_ENAMEL", 14)
        k0 = len(m.v)
        m.grid(lambda u, v: (2.4 * (2 * u - 1), .75 * math.sin(math.pi * min(1, max(0, u))) ** .55 * math.cos(math.pi * v), .8 - .75 * math.sin(math.pi * v) * math.sin(math.pi * u) ** .4), 24, 12, "VN_ENAMEL")
        m.grid(lambda u, v: (2.4 * (2 * u - 1), .75 * math.sin(math.pi * u) ** .55 * (1 - 2 * v), .82 + .14 * math.sin(math.pi * v)), 24, 6, "TARP")
        between(m, k0, lambda a, b, c, s=s: (-12.4 + a, s * 2.9 + b, zt + .25 + c))
        for q in (-14.0, -10.8):
            m.tube([(q, s * 2.4, zt - .1), (q, s * 2.5, zt + 1.7), (q, s * 2.8, zt + 2.0), (q, s * 3.0, zt + 1.9)], .045, "VN_ENAMEL", 6)
            m.tube([(q, s * 3.0, zt + 1.9), (q, s * 2.95, zt + 1.05)], .012, "ROPE", 4)
    m.tube([(-8.8, 0, zt), (-8.8, 0, zt + 4.2)], .05, "VN_ENAMEL", 7)
    m.tube([(-8.8, -1.0, zt + 3.0), (-8.8, 1.0, zt + 3.0)], .025, "VN_ENAMEL", 5)
    venue_lamps.beacon(m, -8.8, 0, zt + 4.2, 1.5)
    block(m, 12.4, 13.6, -.7, .7, 3.3, 4.0, "IRON", .06)
    m.tube([(13.0, -1.1, 3.8), (13.0, 1.1, 3.8)], .26, "IRON", 14)
    m.tube([(15.6, 0, 3.8), (15.6, 0, 5.6)], .035, "VN_ENAMEL", 6)
    hull(m, [(-L, -W * .7), (-L + 3, -W), (6, -W), (13, -W * .75), (L + 1, 0), (13, W * .75), (6, W), (-L + 3, W), (-L, W * .7)], -2, 3.2)
    return m


def apron(rail):
    """Eight metres by nine of the paving behind the quay's edge: concrete slabs with sunk joints, a drain; the crane's other rail runs through one kind."""
    r = random.Random(285 + rail)
    m = Mesh()
    m.box(-4, 4, 0, 9, -.3, -.05, "CONCDARK", skip="-z")
    for i in range(4):
        for j in range(4):
            a, b = 9 * j / 4, 9 * (j + 1) / 4
            slab(m, flat(-.06, -3 + 2 * i, 0), rect(-.99, .99, a + .012, b - .012, r.choice((0, 0, 0, .12)), r.choice("abcd")), .06 + r.uniform(-.009, .005), "VN_SLAB", .014, col=r.choice(STONE))
    if rail:
        y = 3.6
        for s in (-1, 1):
            m.box(-4, 4, y + s * .07 - .03, y + s * .07 + .03, -.03, .004, "RUST", skip="-z")
        m.box(-4, 4, y - .03, y + .03, -.03, .006, "VN_RAIL", skip="-z")
    else:
        m.box(-4, 4, 1.0, 1.24, -.03, .002, "DARK", skip="-z")
        for i in range(40):
            m.box(-4 + .2 * i + .03, -4 + .2 * i + .13, 1.0, 1.24, -.02, .005, "IRON", skip="-z")
    for _ in range(3):  # oil that dripped from a lorry: a stain with drops round it
        x, y, big = r.uniform(-3, 3), r.uniform(1.5, 8), r.uniform(.12, .3)
        spots = [(x, y, big)] + [(x + r.gauss(0, .5), y + r.gauss(0, .3), big * r.uniform(.08, .35)) for _ in range(12)]
        for px, py, q in spots:
            p1, p2, p3 = (r.uniform(0, TAU) for _ in range(3))
            n = 26 if q > .1 else 10
            m.face([(px + 1.5 * q * w * math.cos(a), py + q * w * math.sin(a), .0068) for a, w in
                    ((TAU * i / n, 1 + .22 * math.sin(2 * TAU * i / n + p1) + .13 * math.sin(3 * TAU * i / n + p2) + .07 * math.sin(7 * TAU * i / n + p3)) for i in range(n))], "VN_OIL")
    oblong_hull(m, -4, 4, 0, 9, -.3, 0)
    return m


def shed():
    """The quay's goods shed, 18 m by 9: brick piers, boarded walls, big sliding doors one of them open, a saw of roof glass, its name in old paint."""
    r = random.Random(286)
    m = Mesh()
    L, W, H = 9.0, 4.5, 4.4
    for i in range(7):
        x = -L + 3 * i
        for y in (-W, W):
            block(m, x - .24, x + .24, y - .24, y + .24, 0, H, "BRICK", .015)
            block(m, x - .3, x + .3, y - .3, y + .3, 0, .4, "CONC", .03)
            block(m, x - .29, x + .29, y - .29, y + .29, H, H + .14, "CONC", .02)
    m.box(-L + .1, L - .1, -W + .1, W - .1, -.02, .06, "CONC", skip="-z")
    for i in range(6):
        x0, x1 = -L + 3 * i + .24, -L + 3 * i + 2.76
        for s in (-1, 1):
            fr = front(-W + .06) if s < 0 else back(W - .06)
            a, b = (x0, x1) if s < 0 else (-x1, -x0)
            door = s < 0 and i in (1, 4)
            slab(m, fr, rect(a, b, 0, .8), .12, "BRICK", .01) if not door else None
            if door:
                shift = 2.3 if i == 4 else .1
                d = -W - .14
                for k in range(9):
                    g = r.uniform(.75, 1.05)
                    block(m, a + shift + .28 * k, a + shift + .28 * k + .272, d - .03, d, .06, 3.3, "PAINTWOOD" if r.random() < .93 else "PLANKS", .004)
                for z in (.5, 1.75, 3.0):
                    block(m, a + shift, a + shift + 2.52, d - .07, d - .03, z, z + .16, "PAINTWOOD", .008)
                m.tube([(a + shift + .1, d - .05, .62), (a + shift + 2.4, d - .05, 1.8)], .05, "PAINTWOOD", 4)
                m.tube([(a - .2, d + .02, 3.42), (b + 2.4, d + .02, 3.42)], .035, "RUST", 6)
                for k in (.35, 2.1):
                    lathe_at = len(m.v)
                    lathe(m, 0, 0, 0, [(.0, .03), (.09, .03), (.1, 0), (.0, 0)][::-1], "IRON", 14)
                    between(m, lathe_at, lambda p, q, c, k=k, a=a, shift=shift, d=d: (a + shift + k + p, d - .02 - c, 3.42 + q))
                    m.box(a + shift + k - .03, a + shift + k + .03, d - .05, d - .035, 2.9, 3.42, "IRON")
                m.face([(a, -W + .3, .07), (b, -W + .3, .07), (b, -W + .3, 3.4), (a, -W + .3, 3.4)], "DARK") if i == 1 else None
                continue
            for k in range(9):  # boards over the brick, one or two sprung or patched
                g = r.uniform(.7, 1.08)
                u = a + (b - a) * k / 9
                slab(m, fr, rect(u + .003, u + (b - a) / 9 - .003, .8, 2.7 + r.uniform(-.0, .02)), .035 + (.03 if r.random() < .05 else 0), "PLANKS", .005, col=(g, g, g))
            slab(m, fr, rect(a, b, 2.7, 2.84), .08, "CONC", .012)
            room = i % 7 + 1
            for k in range(5):
                u = a + (b - a) * k / 5
                if r.random() < .12:
                    slab(m, fr, rect(u, u + (b - a) / 5, 2.84, 3.9), .03, "SHEET", .004)
                else:
                    pane(m, fr, u + .02, u + (b - a) / 5 - .02, 2.88, 3.86, .03, "PANE" if r.random() < .7 else "LITWIN", room=room)
                slab(m, fr, rect(u - .02, u + .02, 2.84, 3.9), .06, "RUST", .005)
            slab(m, fr, rect(a, b, 3.34, 3.38), .06, "RUST", .005)
            slab(m, fr, rect(a, b, 3.9, H), .1, "BRICK", .01)
    top = H + 2.3
    for x, fr in ((-L, left(-L - .02)), (L, right(L + .02))):
        for k in range(30):
            u = -W + .3 * k
            hh = lambda q: H + (top - H) * (1 - abs(q) / W)
            g = r.uniform(.7, 1.05)
            slab(m, fr, [(u + .003, .8), (u + .297, .8), (u + .297, hh(u + .297)), (u + .003, hh(u + .003))], .035, "PLANKS", .005, col=(g, g, g))
        slab(m, fr, rect(-W, W, 0, .8), .1, "BRICK", .01)
        for u in (-1.1, .1):
            pane(m, fr, u, u + 1.0, 3.2, 4.3, .05, "PANE")
            for q in (rect(u - .06, u, 3.14, 4.36), rect(u + 1.0, u + 1.06, 3.14, 4.36), rect(u - .06, u + 1.06, 3.14, 3.2), rect(u - .06, u + 1.06, 4.3, 4.36), rect(u + .48, u + .52, 3.2, 4.3)):
                slab(m, fr, q, .08, "PLANKS", .008)
        tube_text(m, fr, "PORT 3", -text_wide("PORT 3", .55) / 2, 4.75, .55, "VN_LINE", .045, .05, n=4)
    for s in (-1, 1):
        for i in range(18):
            x0, g, lift = -L - .3 + 1.034 * i, r.uniform(.65, 1.05), .012 * (i % 2)
            glass = i % 6 == 3
            a, b = (0, W + .6)
            f = lambda u, v, x0=x0, lift=lift: (x0 + 1.07 * u, s * (a + (b - a) * v), top + .1 + lift - (top - H) * (a + (b - a) * v) / W + .018 * math.cos(TAU * 12 * u))
            m.grid(f, 48, 2, "SHEET", (g, g, g))
            if glass:
                q = [f(.06, .25), f(.94, .25), f(.94, .75), f(.06, .75)]
                q = [(x, y, z + .06) for x, y, z in q]
                m.face(q if s < 0 else q[::-1], "PANE")
                for e in range(4):
                    m.tube([q[e], q[(e + 1) % 4]], .025, "RUST", 5)
        y = s * (W + .62)
        m.tube([(-L - .3, y, H - .28), (L + .3, y, H - .22)], .07, "RUST", 7)
        m.tube([(-L - .2, y, H - .3), (-L - .2, s * (W + .3), H - .8), (-L - .2, s * (W + .3), .1)], .045, "RUST", 7)
    block(m, -L - .32, L + .32, -.16, .16, top + .1, top + .16, "SHEET", .02)
    for x in (-5, 0, 5):
        lathe(m, x, 0, top + .1, [(.26, 0), (.26, .4), (.4, .46), (.12, .72), (.0, .74)], "RUST", 16)
    for x in (-6, 3):
        k = (x, -W - .06, 3.85)
        m.tube([k, (x, -W - .5, 4.15), (x, -W - .95, 4.0)], .02, "VN_STEEL", 6)
        venue_lamps.pendant(m, x, -W - .95, 4.0, 1.2, .12)
    for x0, x1 in ((-L - .25, -L + 3.2), (-L + 5.8, -L + 14.4), (L - .4, L + .25)):
        oblong_hull(m, x0, x1, -W - .25, -W + .25, 0, H)
    oblong_hull(m, -L - .25, L + .25, W - .25, W + .25, 0, H)
    for x in (-L, L):
        oblong_hull(m, x - .2, x + .2, -W, W, 0, H)
    return m


def boat():
    """A fishing launch, 9 m along x: planked hull, wheelhouse, nets and floats on the deck, tyres over her side. The water's surface at 0."""
    r = random.Random(287)
    m = Mesh()
    L, W = 4.6, 1.5
    half = lambda t: W * (1 - max(0, t) ** 2.4) ** .7 * (1 - .22 * max(0, -t) ** 2)
    sheer = lambda t: .85 + .55 * max(0, t) ** 2 + .12 * max(0, -t)
    for s in (-1, 1):
        def f(u, v, s=s):
            t = -1 + 2 * u
            z = -.6 + (sheer(t) + .6) * v
            return L * t + .7 * max(0, t - .5) * v, s * half(t) * (.35 + .65 * v ** .55), z
        for j in range(9):
            for i in range(30):
                p = [f(i / 30, j / 9), f((i + 1) / 30, j / 9), f((i + 1) / 30, (j + 1) / 9), f(i / 30, (j + 1) / 9)]
                z = (p[0][2] + p[2][2]) / 2
                m.face(p if s < 0 else p[::-1], "BANNER" if z < .02 else "VN_ENAMEL" if j < 7 else "VN_NAVY", smooth=True)
                if j > 5:
                    m.face([(a, b * .95, c) for a, b, c in (p[::-1] if s < 0 else p)], "PAINTWOOD")
        for j in range(1, 9):
            m.tube([f(i / 30, j / 9) for i in range(31)], .012, "VN_ENAMEL" if j < 7 else "VN_NAVY", 4)
        m.tube([f(i / 30, 1) for i in range(31)], .05, "PLANKS", 6)
        for u in (.3, .55):
            c = f(u, .75)
            m.grid(lambda a, b, c=c, s=s: (c[0] + (.24 + .09 * math.cos(TAU * b)) * math.cos(TAU * a), c[1] + s * (.08 + .09 * math.sin(TAU * b)), c[2] - .2 + (.24 + .09 * math.cos(TAU * b)) * math.sin(TAU * a)), 20, 8, "VN_MAT")
            m.tube([(c[0], c[1] + s * .06, c[2] + .05), (c[0], c[1] - s * .05, c[2] + .42)], .012, "ROPE", 4)
    for i in range(24):
        a, b = -1 + 2 * i / 24, -1 + 2 * (i + 1) / 24
        m.face([(L * a, -half(a) * .93, .45), (L * b, -half(b) * .93, .45), (L * b, half(b) * .93, .45), (L * a, half(a) * .93, .45)], "PLANKS")
    block(m, -1.3, .7, -.85, .85, .45, 2.2, "VN_ENAMEL", .05)
    block(m, -1.5, .95, -1.0, 1.0, 2.2, 2.27, "PLANKS", .02)
    for fr, a, b in ((right(.7), -.7, .7), (front(-.85), -1.1, .5), (back(.85), -.5, 1.1)):
        for k in range(2):
            u, v = a + (b - a) * k / 2 + .05, a + (b - a) * (k + 1) / 2 - .05
            pane(m, fr, u, v, 1.35, 1.95, .008, "PANE")
            for q in (rect(u - .04, v + .04, 1.31, 1.35), rect(u - .04, v + .04, 1.95, 1.99), rect(u - .04, u, 1.35, 1.95), rect(v, v + .04, 1.35, 1.95)):
                slab(m, fr, q, .025, "PLANKS", .005)
    m.tube([(-.6, 0, 2.25), (-.6, 0, 4.6)], .04, "PLANKS", 7)
    for y in (-.95, .95):
        m.tube([(-.6, 0, 4.5), (-2.5, y, 1.1)], .008, "IRON", 4)
    m.tube([(-.6, 0, 3.0), (-3.6, 0, 3.7)], .035, "PLANKS", 6)
    m.tube([(-.6, 0, 4.4), (-3.6, 0, 3.7)], .008, "ROPE", 4)
    m.grid(lambda u, v: (-3.0 + .9 * math.cos(TAU * u) * v, .1 + .7 * math.sin(TAU * u) * v, .46 + .42 * (1 - v * v) + .05 * math.sin(23 * u + 9 * v)), 40, 8, "VN_SACK")
    for i in range(16):
        a, q = r.uniform(0, TAU), r.uniform(.2, .75)
        m.ball(-3.0 + .9 * math.cos(a) * q, .1 + .7 * math.sin(a) * q, .5 + .42 * (1 - q * q) + .04, .07, .07, .07, r.choice(("BANNER", "VN_GOLDPAINT", "PLANKS")), 9, 7)
    crate(m, r, 1.6, -.4, .45, .7, .5, .35, "PLANKS")
    crate(m, r, 1.7, .4, .45, .7, .5, .35, "PLANKS")
    m.tube([(3.0, -.3, .5), (3.0, -.3, .85), (3.0, .3, .85), (3.0, .3, .5)], .05, "IRON", 7)
    hull(m, [(-L, -W * .8), (1.5, -W), (L + .3, 0), (1.5, W), (-L, W * .8)], -.6, 1.1)
    return m


def portal():
    """A tunnel's mouth for the double track: dressed blocks round an arch, buttresses, a cornice under the parapet, and a short dark bore behind it. Looks out along
    -Y; the origin is the middle of the line at the top of the rails. The hill hides everything behind y = 1.8."""
    r = random.Random(977)
    m = Mesh()
    fr = front(0)
    half, spring, foot, top, wide = 4.7, 2.9, -.9, 11.0, 13.0
    crown = spring + half
    arch = lambda a, q=0.0: ((half + q) * math.cos(a), spring + (half + q) * math.sin(a))
    ring = .95                                               # how far the arch stones reach out from the opening
    shade = lambda: tuple(c * r.uniform(.86, 1.04) for c in r.choice(STONE))
    # The bore: a lining of brick rings that goes dark, and black where the hill begins.
    path = [(half, foot)] + [arch(math.pi * k / 24) for k in range(25)] + [(-half, foot)]
    for i in range(len(path) - 1):
        (x0, z0), (x1, z1) = path[i], path[i + 1]
        for k, (y0, y1) in enumerate(((.0, .55), (.55, 1.1), (1.1, 1.7))):
            c = (.62, .34, .12)[k]
            m.face([(x0, y0, z0), (x0, y1, z0), (x1, y1, z1), (x1, y0, z1)], "BRICK", col=(c, c, c))
    m.face([(x, 1.68, z) for x, z in path], "DARK")
    # Wall blocks in courses, each its own stone; the joints are the dark core behind them.
    outer = lambda z: math.sqrt(max(0.0, (half + ring) ** 2 - (z - spring) ** 2)) if z > spring else half + ring
    inner = lambda z: math.sqrt(max(0.0, (half + .02) ** 2 - max(0.0, z - spring) ** 2))
    z, course = foot, 0
    while z < top - 1.02:
        h = min((.62, .54, .58)[course % 3], top - 1.0 - z)
        for s in (-1, 1):
            pts = [(s * inner(z), .1, z), (s * wide, .1, z), (s * wide, .1, z + h), (s * inner(z + h), .1, z + h)]
            m.face(pts if s > 0 else pts[::-1], "CONCDARK", col=(.5, .5, .5))
            x = max(outer(z), outer(z + h)) if z + h > spring else half + ring
            if z >= spring + half + ring - .02:
                x = 0.0
            elif z + h > spring + half + ring:
                x = outer(z)
            x += .012
            first = True
            while x < wide - .02:
                w = r.uniform(.8, 1.5) * (.55 if first and course % 2 else 1)
                w = wide - x if wide - x - w < .5 else w
                a, b = sorted((s * (x + .008), s * (x + w - .008)))
                if x < 9.75 or x + w > 11.15:                    # behind the buttress nobody sees one
                    wet = abs(x + w / 2 - 8.2) < .7 or r.random() < .08  # streaks run down beside the rain pipes
                    slab(m, fr, rect(a, b, z + .008, z + h - .008, .015), .1 + r.uniform(0, .035), "PIERCONC" if wet else "CONC", .022, -.1, col=shade())
                x += w
                first = False
        z += h
        course += 1
    # The arch stones, two sizes in turn, each cut to the circle, the keystone standing out.
    n = 25
    for i in range(n):
        a0, a1 = math.pi * i / n + .0025, math.pi * (i + 1) / n - .0025
        q = ring if i % 2 == 0 else ring * .78
        key = i == n // 2
        if key:
            q = ring + .28
        pts = [arch(a0, -.06), arch(a0, q), arch((a0 + a1) / 2, q), arch(a1, q), arch(a1, -.06), arch((a0 + a1) / 2, -.06)]
        slab(m, fr, pts, .34 if key else .2 + r.uniform(0, .03), "CONC", .035, -.02, col=shade())
        if not key and q < ring:                                 # a filling stone up to the wall blocks
            slab(m, fr, [arch(a0, q + .01), arch(a0, ring + .03), arch(a1, ring + .03), arch(a1, q + .01)], .09, "CONC", .015, -.08, col=shade())
    for s in (-1, 1):                                            # the jambs below it
        z, k = foot, 0
        while z < spring - .02:
            h = (spring - foot) / 6
            q = ring if k % 2 == 0 else ring * .7
            a, b = sorted((s * (half - .06), s * (half + q)))
            slab(m, fr, rect(a, b, z + .008, z + h - .008), .2 + r.uniform(0, .03), "CONC", .035, -.02, col=shade())
            if q < ring:
                a, b = sorted((s * (half + q + .012), s * (half + ring)))
                slab(m, fr, rect(a, b, z + .008, z + h - .008), .09, "PIERCONC", .015, -.08, col=shade())
            z += h
            k += 1
    # Buttresses with a slope to them, on a plinth, under capped heads.
    for s in (-1, 1):
        x = s * 10.45
        z, k = foot, 0
        while z < top - 1.3:
            h = min(.78, top - 1.03 - z)
            t = 1 - (z - foot) / (top - foot)
            deep = .34 + .75 * t
            w = .78 + .1 * t
            for a, b in ((-w, -.02 + .3 * (k % 2) - .15), (-.02 + .3 * (k % 2) - .15, w)):
                block(m, x + a + .006, x + b - .006, -deep - r.uniform(0, .02), .05, z + .006, z + h - .006, "CONC", .03)
            z += h
            k += 1
        block(m, x - 1.1, x + 1.1, -1.35, .03, foot - .5, foot + .25, "CONC", .05)
        block(m, x - 1.0, x + 1.0, -.62, .1, top - 1.03, top - .8, "CONC", .04)
    # Cornice, parapet and its coping in lengths, with open joints.
    for i in range(13):
        x0 = -wide + 2 * i
        block(m, x0 + .008, x0 + 1.992, -.42, .5, top - 1.0, top - .76, "CONC", .035)
        block(m, x0 + .02, x0 + 1.98, -.26, .1, top - 1.14, top - 1.0, "CONC", .03)
        block(m, x0 + .008, x0 + 1.992, -.1, .42, top - .76, top - .14, "PIERCONC", .02)
        block(m, x0 + .5 + .008, min(wide, x0 + 2.492), -.24, .56, top - .14, top + .06 + r.uniform(-.012, .012), "CONC", .04)
        slab(m, front(-.1), rect(x0 + .22, x0 + 1.78, top - .64, top - .26), .035, "CONC", .02, col=shade())
    block(m, -wide + .008, -wide + .492, -.24, .56, top - .14, top + .06, "CONC", .04)
    m.box(-wide + .02, wide - .02, .06, .4, top - 1.0, top - .1, "CONCDARK", (.5, .5, .5), skip="-z")
    # A name plate over the keystone: bronze, its frame, the tunnel's number.
    zp = crown + ring + .52
    slab(m, fr, rect(-1.5, 1.5, zp, zp + .92, .12), .07, "VN_STEEL", .015, .02)
    slab(m, fr, rect(-1.4, 1.4, zp + .1, zp + .82, .09), .03, "VN_DARKM", .008, .09)
    tube_text(m, fr, "CONCORD RAIL", -.5 * text_wide("CONCORD RAIL", .27), zp + .33, .27, "VN_BONE", .022, .14, n=5)
    studs(m, fr, -1.5, 1.5, zp, zp + .92, .09, step=.3, off=.05)
    # Rain comes down behind the parapet and out by two pipes; cables run in at shoulder height, a lamp and a telephone box beside the way in.
    for s in (-1, 1):
        downpipe(m, fr, s * 8.2, foot, top - 1.16, .06, "RUST")
        for k in range(3):                                       # weep holes, each with its iron lip
            x = s * (6.4 + 1.1 * k) + r.uniform(-.2, .2)
            m.tube([(x, .05, .55), (x, -.16, .5)], .055, "RUST", 8)
            m.tube([(x, -.1, .515), (x, -.163, .498)], .04, "DARK", 8)
        bulkhead_lamp(m, fr, s * (half + 1.55), 3.3, .04)
        m.tube([(s * (half + 1.55), -.07, 3.5), (s * (half + 1.55), -.07, top - 1.16)], .018, "VN_STEEL", 6)
        for k in range(6):
            slab(m, fr, rect(s * (half + 1.55) - .05, s * (half + 1.55) + .05, 4.0 + .9 * k, 4.05 + .9 * k), .05, "VN_STEEL", .006, .04)
        block(m, s * 5.9 - .55, s * 5.9 + .55, -1.05, -.35, foot - .4, foot + .22, "CONC", .03)   # the cable trough's end
        slab(m, flat(foot + .22, s * 5.9, -.7), rect(-.5, .5, -.3, .3), .05, "IRON", .01)
    conduits(m, r, fr, half + 1.0, 9.3, 1.75, .05, 3)
    conduits(m, r, fr, -9.3, -half - 1.0, 1.75, .05, 3)
    slab(m, fr, rect(6.7, 7.2, .55, 1.4), .24, "VN_GREY", .02, .05)
    slab(m, fr, rect(6.74, 7.16, .59, 1.36), .02, "VN_GREY", .008, .29)
    studs(m, fr, 6.74, 7.16, .59, 1.36, .31, step=.3, off=.04, r=.01)
    slab(m, fr, rect(-7.4, -6.5, 2.1, 2.7, .04), .02, "VN_ENAMEL", .006, .06)   # "no way through on foot"
    for a, b in ((-7.25, 2.25), (-7.25, 2.4), (-7.25, 2.55)):
        slab(m, fr, rect(a, a + .6, b - .03, b + .03), .004, "VN_DARKM", .001, .08)
    for s in (-1, 1):
        a, b = sorted((s * half, s * wide))
        oblong_hull(m, a, b, -.4, 1.8, foot - .5, top)
    hull(m, [(-half, -.3), (half, -.3), (half, 1.8), (-half, 1.8)], crown - .2, top)
    return m


PIECES = {"VN_RW_TrackA": lambda: track("A"), "VN_RW_TrackB": lambda: track("B"), "VN_RW_Bridge": bridge, "VN_RW_Pier": pier, "VN_RW_PierCap": pier_cap, "VN_RW_Crossing": crossing,
          "VN_RW_CrossingSign": crossing_sign, "VN_RW_Signal": signal, "VN_RW_Buffer": buffer, "VN_RW_Car": lambda: car(0), "VN_RW_CarEnd": lambda: car(1), "VN_RW_CarOpen": lambda: car(0, True), "VN_RW_CarEndOpen": lambda: car(1, True), "VN_RW_Edge": edge,
          "VN_RW_Ramp": ramp, "VN_RW_Shelter": shelter, "VN_RW_NameBoard": name_board, "VN_RW_Lamp": lamp, "VN_PO_Quay": quay, "VN_PO_Crane": port_crane, "VN_PO_BoxesA": lambda: boxes("A"),
          "VN_PO_BoxesB": lambda: boxes("B"), "VN_PO_Ship": ship, "VN_PO_Apron": lambda: apron(0), "VN_PO_ApronRail": lambda: apron(1),
          "VN_RW_Portal": portal, "VN_PO_Shed": shed, "VN_PO_Boat": boat}
