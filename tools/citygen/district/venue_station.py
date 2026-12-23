"""Thalassa's railway station (VN_SN_*): a glazed train hall on steel ribs over stone arcades, the head house with its clock, what stands on
the platforms. Concord style (imperial-style.md): pale stone, white steel, thin gold, deep red cloth, the orbit star. Placed by
CityVenueStation.cpp; docs/design/railway.md. Bays are 8 m along x, the hall spans 28 m of y, its ribs spring at 7 m and close at 14 m.
Pieces look out along -Y with their foot at the origin unless said otherwise. The rails' tops lie .2 over the street, the platforms .38.
"""
import math
import random

import detail
import venue_lamps
from kit import Mesh
from venue_garrison import cornice, octagon, tall_window
from venue_shapes import (TAU, X, Y, Z, at, between, block, cloth_panel, conduits, crate, downpipe, emblem, flat, front, hull, lathe, left, lit_door, oblong_hull, pane, prism, rect,
                          right, slab, stud, studs, sweep, text_wide, tube_text, turn_about)

BAY, SPAN, SPRING, RISE = 8.0, 14.0, 7.0, 7.0
STONE = [(1.0, 1.0, 1.0), (.95, .94, .92), (.90, .89, .87), (1.04, 1.02, .98), (.97, .93, .88)]


def back(y, x=0.0, z=0.0):
    """Drawing on a wall that looks along +Y."""
    return (x, y, z), (-1, 0, 0), Z


def arc(t, grow=0.0):
    """The hall's curve seen from its end: (y, z) at angle t, grow metres outside it."""
    c, s = math.cos(t), math.sin(t)
    n = math.hypot(c / SPAN, s / RISE)
    return SPAN * c + grow * c / SPAN / n, SPRING + RISE * s + grow * s / RISE / n


def ashlar(m, r, fr, x0, x1, z0, z1, gaps=None, high=.46, long=1.05, t=.035, mat="VN_BONE"):
    """Dressed stone in courses, joints staggered, each stone its own tone, a few chipped or replaced. gaps(za, zb): what to leave out, (from, to)."""
    n = max(1, round((z1 - z0) / high))
    h = (z1 - z0) / n
    for i in range(n):
        a, b = z0 + h * i, z0 + h * (i + 1)
        runs, x = [], x0
        for p, q in sorted(gaps(a, b)) if gaps else []:
            if p > x + .04:
                runs.append((x, min(p, x1)))
            x = max(x, q)
        if x < x1 - .04:
            runs.append((x, x1))
        for p, q in runs:
            k = max(1, round((q - p) / long))
            w = (q - p) / k
            cuts = [p] + [p + w * (j + (.25 if i % 2 else -.25) * (k > 1)) for j in range(1, k)] + [q]
            for c, d in zip(cuts, cuts[1:]):
                if d - c < .03:
                    continue
                cut = .05 if r.random() < .06 else 0
                slab(m, fr, rect(c + .006, d - .006, a + .006, b - .006, min(cut, (d - c) * .3), r.choice("abcd")), t * r.uniform(.85, 1.1), "VN_TREAD" if r.random() < .05 else mat, .012,
                     col=r.choice(STONE))


def arch_gap(cx, half, spring, rise, more=0.0):
    """For ashlar(): the opening of an arched doorway with its ring of stones."""
    def f(a, b):
        z = (a if a > spring else spring) - spring
        w = half + more
        k = z / (rise + more)
        return [(cx - w * math.sqrt(1 - k * k), cx + w * math.sqrt(1 - k * k))] if k < 1 else []
    return f


def arch_wall(m, y0, y1, x0, x1, half, spring, rise, top, mat="VN_BONE", n=20):
    """A wall from x0 to x1 with one arch in its middle: both faces, the sides of the way through, and the underside."""
    for a, b in ((x0, -half), (half, x1)):
        if b - a > .01:
            m.box(a, b, y0, y1, 0, top, mat, skip="-z")
    pts = [(-half * math.cos(math.pi * i / n), spring + rise * math.sin(math.pi * i / n)) for i in range(n + 1)]
    for (a, p), (b, q) in zip(pts, pts[1:]):
        m.face([(a, y0, p), (b, y0, q), (b, y0, top), (a, y0, top)], mat)
        m.face([(b, y1, q), (a, y1, p), (a, y1, top), (b, y1, top)], mat)
        m.face([(a, y1, p), (b, y1, q), (b, y0, q), (a, y0, p)], mat)


def ring(m, r, fr, half, spring, rise, wide, t, n=15, mat="VN_BONE", key=True, d=0.0):
    """The arch's own stones, wedge by wedge, with a taller keystone, and square imposts under them."""
    for i in range(n):
        a, b = math.pi * (i + .04) / n, math.pi * (i + .96) / n
        mid = i == n // 2
        o = wide * (1.35 if mid and key else 1)
        p = [(half * math.cos(a), spring + rise * math.sin(a)), ((half + o) * math.cos(a), spring + (rise + o) * math.sin(a)),
             ((half + o) * math.cos(b), spring + (rise + o) * math.sin(b)), (half * math.cos(b), spring + rise * math.sin(b))]
        slab(m, fr, p, t * (1.7 if mid and key else 1), "VN_GREY" if mid and key else mat, .018, d, col=r.choice(STONE))
    for s in (-1, 1):
        a, b = sorted((s * (half - .05), s * (half + wide + .06)))
        slab(m, fr, rect(a, b, spring - .2, spring), t + .05, "VN_GREY", .02, d)
        slab(m, fr, rect(a, b, spring - .025, spring + .012), t + .08, "VN_GOLD", .008, d)


def rail_section(m, x0, x1, y, top, head="VN_STEEL", foot="RUST"):
    """One rail: foot, web, a head worn bright, .165 high."""
    pts = [(-.07, 0), (.07, 0), (.07, .012), (.012, .03), (.009, .115), (.034, .13), (.036, .155), (.026, .165), (-.026, .165), (-.036, .155), (-.034, .13), (-.009, .115), (-.012, .03), (-.07, .012)]
    z = top - .165
    for i in range(len(pts)):
        (a, p), (b, q) = pts[i], pts[(i + 1) % len(pts)]
        m.face([(x0, y + a, z + p), (x1, y + a, z + p), (x1, y + b, z + q), (x0, y + b, z + q)][::-1], head if 5 <= i <= 9 else foot)
    for x, s in ((x0, -1), (x1, 1)):
        c = [(x, y + a, z + p) for a, p in pts]
        m.face(c if s > 0 else c[::-1], foot)


GAUGE = 1.435


def ballast(m, r, x0, x1, half, z, stones=260, step=.16, slope=.55):
    """Broken stone between and beside the sleepers: a lumpy bed that falls away at its edges, loose stones on it, darker with oil between the rails."""
    nx, ny = max(1, round((x1 - x0) / step)), round(2 * (half + slope) / step)
    seed = r.random() * 100

    def bump(x, y):
        x = (x - x0) % (x1 - x0)  # the same at both ends: panels join
        return .018 * math.sin(41 * y + seed + 5 * math.sin(TAU * 3 * x / (x1 - x0))) + .014 * math.sin(TAU * 7 * x / (x1 - x0) + 23 * y + seed)

    def f(u, v):
        x, y = x0 + (x1 - x0) * u, (half + slope) * (2 * v - 1)
        out = max(0.0, abs(y) - half)
        return x, y, z + bump(x, y) - out * .62
    m.grid(f, nx, ny, "VN_BALLAST")
    for _ in range(stones):
        x, y = r.uniform(x0 + .05, x1 - .05), r.uniform(-half - slope * .8, half + slope * .8)
        s = r.uniform(.018, .042)
        g = r.uniform(.55, 1.0)
        p = f((x - x0) / (x1 - x0), (y / (half + slope) + 1) / 2)
        a = r.uniform(0, TAU)
        e = [(p[0] + s * math.cos(a + TAU * k / 5) * r.uniform(.8, 1.2), p[1] + s * math.sin(a + TAU * k / 5), p[2] + s * r.uniform(-.1, .5)) for k in range(5)]
        t = (p[0], p[1], p[2] + s * r.uniform(.7, 1.1))
        for k in range(5):
            m.face([e[k], e[(k + 1) % 5], t], "VN_BALLAST", (g, g * .98, g * .95))


def sleepers(m, r, x0, x1, y, top, gap=.6667):
    """Concrete sleepers with a baseplate, two clips and bolts to each rail; the rails on them, one bolted joint."""
    n = max(1, round((x1 - x0) / gap))
    for i in range(n):
        x = x0 + (x1 - x0) * (i + .5) / n
        g = r.uniform(.82, 1.05)
        z = top - .165 - .012
        slab(m, flat(z - .2, x, y), rect(-.13, .13, -1.28, 1.28, .03), .2, "CONC", .03, col=(g, g, g * .98))
        for s in (-1, 1):
            q = y + s * GAUGE / 2
            slab(m, flat(z, x, q), rect(-.09, .09, -.17, .17, .02), .014, "RUST", .004)
            for k in (-1, 1):
                m.tube([(x - .05, q + k * .135, z + .015), (x - .055, q + k * .10, z + .045), (x, q + k * .062, z + .04), (x + .055, q + k * .10, z + .045), (x + .05, q + k * .135, z + .015)], .009, "IRON", 5)
                lathe(m, x, q + k * .135, z + .012, [(.022, 0), (.022, .016), (.012, .022), (.012, .035), (.0, .037)], "IRON", 6)
    for s in (-1, 1):
        q = y + s * (GAUGE / 2 + .036)
        rail_section(m, x0, x1, q, top)
        if s * y > 0:  # a joint: fishplates and four bolts
            j = x0 + (x1 - x0) * .37
            for k in (-1, 1):
                fr = front(q - .012, j) if k < 0 else back(q + .012, j)
                slab(m, fr, rect(-.3, .3, top - .13, top - .055), .02, "IRON", .005)
                for b in (-.22, -.08, .08, .22):
                    stud(m, fr, b, top - .092, .02, .017, "VN_STEEL")
            m.box(j - .003, j + .003, q - .03, q + .03, top - .04, top + .0004, "DARK")


def bed():
    """Eight metres of the two tracks in the hall."""
    r = random.Random(61)
    m = Mesh()
    ballast(m, r, -4, 4, 3.35, .0, 420, .2, .3)
    for y in (-2.1, 2.1):
        sleepers(m, r, -4, 4, y, .2)
        m.face([(-4, y - .3, .035), (4, y - .3, .035), (4, y + .3, .035), (-4, y + .3, .035)], "VN_OIL")
    for i in range(8):  # the cable trough between the tracks, its lids not quite straight
        x = -4 + i + .5
        w = r.uniform(-.015, .015)
        slab(m, flat(.0, x, w), rect(-.49, .49, -.2, .2), .07 + r.uniform(0, .012), "CONC", .014)
        m.box(x - .1, x + .1, w - .02, w + .02, .06, .085, "DARK")
    hull(m, [], 0, 0)
    return m


def street_rails():
    """Eight metres of the line down the boulevard: a low kerbed bed of stone setts, grooved rails in it."""
    r = random.Random(62)
    m = Mesh()
    half = 4.5
    rails = [y + s * GAUGE / 2 for y in (-2.1, 2.1) for s in (-1, 1)]
    m.box(-4, 4, -half, half, -.1, .16, "CONCDARK", skip="-z")
    for s in (-1, 1):
        for i in range(8):
            x = -4 + i + .5
            fr = front(-half) if s < 0 else back(half)
            slab(m, fr, rect(x - .495, x + .495, -.05, .19 + r.uniform(-.004, .004)), .16, "VN_BONE", .03, -.14, col=r.choice(STONE))
    y = -half + .16
    while y < half - .17:  # courses of setts across, cut where a rail runs
        near = min(rails, key=lambda q: abs(q - y - .06))
        if abs(near - y - .06) < .11:
            y = near + .075
            continue
        for i in range(40):
            x = -4 + .2 * i + (.1 if round(y / .125) % 2 else 0)
            g = r.uniform(.7, 1.1)
            if x + .19 > 4:
                continue
            slab(m, flat(.12, x, y), rect(.004, .192, .004, .118), .072 + r.uniform(-.006, .007), "VN_SETT", .016, col=(g, g * r.uniform(.96, 1.0), g * r.uniform(.9, 1.0)))
        y += .125
    for q in rails:
        for a, b, h in ((-.045, .028, .2), (.028, .062, .165), (.062, .085, .198)):  # head, groove, guard
            m.box(-4, 4, q + a, q + b, .1, h, "VN_STEEL" if a < 0 else "RUST", skip="-z")
    for x in (-2.6, 2.6):  # tie bars show where setts sank; a drain across the line
        m.box(x - .02, x + .02, -2.1 - .7, -2.1 + .7, .1, .17, "RUST")
    for i in range(34):
        q = -half + .3 + (2 * half - .6) * i / 33
        if min(abs(q - k) for k in rails) > .12:
            m.box(.02, .2, q - .035, q + .035, .15, .196, "IRON")
    hull(m, [], 0, 0)
    return m


def rib():
    """One arch of the hall: two riveted chords laced together, a tie rod with its hangers, stone piers with gold caps in the arcade's line."""
    r = random.Random(63)
    m = Mesh()
    n = 40
    ts = [math.pi * i / n for i in range(n + 1)]
    outer, inner = [arc(t, .12) for t in ts], [arc(t, -.62) for t in ts]
    sweep(m, outer, [(.44, .1)] * (n + 1), "VN_WHITE")
    sweep(m, inner, [(.36, .1)] * (n + 1), "VN_WHITE")
    for x in (-.15, .15):
        sweep(m, [arc(t, .02) for t in ts], [(.025, .16)] * (n + 1), "VN_GREY", x)
        sweep(m, [arc(t, -.52) for t in ts], [(.025, .16)] * (n + 1), "VN_GREY", x)
        for i in range(n):  # lacing bars, a gusset at every second crossing
            a, b = (outer, inner) if i % 2 else (inner, outer)
            m.tube([(x, *a[i]), (x, *b[i + 1])], .024, "VN_WHITE", 5)
            if i % 2 == 0:
                for ring_, k in ((outer, i + 1), (inner, i)):
                    y, z = ring_[k]
                    fr = right(x + .012, y, z) if x > 0 else left(x - .012, y, z)
                    sg = 1 if ring_ is outer else -1
                    c, s = math.cos(ts[k]), math.sin(ts[k])
                    c = c if x > 0 else -c
                    q = [(-s * .2 + 0, c * .2), (s * .2, -c * .2), (s * .1 - sg * c * .22, -c * .1 - sg * s * .22), (-s * .1 - sg * c * .22, c * .1 - sg * s * .22)]
                    area = sum(q[j][0] * q[(j + 1) % 4][1] - q[(j + 1) % 4][0] * q[j][1] for j in range(4))
                    slab(m, fr, q if area > 0 else q[::-1], .014, "VN_GREY", .004)
                    for u, v in ((.0, .04), (.4, .5), (-.4, .5)):
                        stud(m, fr, -s * .3 * u - sg * c * .2 * v, c * .3 * u - sg * s * .2 * v, .014, .016)
    for i in range(0, n + 1, 1):  # rivets along the outer face of the lower chord
        y, z = arc(ts[i], -.675)
        for x in (-.12, .12):
            m.ball(x, y, z, .016, .016, .016, "VN_STEEL", 6, 4)
    m.tube([(0, -13.4, 7.35), (0, 13.4, 7.35)], .028, "VN_STEEL", 8)
    for y in (-7.5, 0, 7.5):
        z = SPRING + RISE * math.sqrt(1 - (y / SPAN) ** 2) - .66
        m.tube([(0, y, 7.35), (0, y, z)], .016, "VN_STEEL", 6)
        m.tube([(0, y - .1, 7.35), (0, y + .1, 7.35)], .055, "VN_GOLD", 10)
    for y in (-3.6, 3.6):  # turnbuckles
        for x in (-.035, .035):
            m.tube([(x, y - .22, 7.35), (x, y + .22, 7.35)], .012, "IRON", 5)
        for k in (-.22, .22):
            m.tube([(0, y + k - .03, 7.35), (0, y + k + .03, 7.35)], .05, "IRON", 8)
    for s in (-1, 1):
        k0 = len(m.v)
        w = .47
        block(m, -w - .1, w + .1, -w - .1, w + .1, 0, .5, "VN_GREY", .05)
        block(m, -w - .04, w + .04, -w - .04, w + .04, .5, .62, "VN_BONE", .04)
        m.box(-w + .03, w - .03, -w + .03, w - .03, .6, 6.5, "VN_BONE")
        for fr in (front(-w + .03), back(w - .03), left(-w + .03), right(w - .03)):
            ashlar(m, r, fr, -w + .03, w - .03, .62, 6.42, high=.58, long=2, t=.04)
        block(m, -w - .03, w + .03, -w - .03, w + .03, 6.42, 6.5, "VN_GOLD", .02)
        block(m, -w - .1, w + .1, -w - .1, w + .1, 6.5, 6.78, "VN_WHITE", .05)
        block(m, -.3, .3, -.42, .42, 6.78, 7.1, "VN_GREY", .04)  # the cast shoe the arch stands in
        for x in (-.2, .2):
            for y in (-.34, .34):
                lathe(m, x, y, 7.1, [(.045, 0), (.045, .04), (.025, .05), (.025, .09), (.0, .1)], "VN_STEEL", 6)
        inner_face = back(w + .012) if s < 0 else front(-w - .012)
        venue_lamps.bulkhead(m, inner_face, 0, 3.3, .0, 1.15)
        slab(m, inner_face, rect(-.17, .17, 1.35, 1.7, .03), .02, "VN_NAVY", .006)
        cloth_panel(m, inner_face, -.3, .3, 3.95, 6.1, d=.05, seed=5 + s)
        between(m, k0, lambda x, y, z, s=s: (x, y + s * SPAN, z))
        oblong_hull(m, -w - .1, w + .1, s * SPAN - w - .1, s * SPAN + w + .1, 0, 6.8)
    return m


def roof(kind):
    """Eight metres of glass over the hall: bars, panes lapped like slates, sheet metal and a gutter at the foot, the ridge with its louvres."""
    r = random.Random({"A": 71, "B": 72, "P": 73}[kind])
    m = Mesh()
    t0 = math.radians(16)
    top = math.radians(84.5)
    nt, nx = 11, 6
    for s in (1, -1):
        def p(x, t, g=0.0, s=s):
            y, z = arc(t, g)
            return x, s * y, z

        def quad(pts, mat, col=(1, 1, 1), s=s):
            m.face(pts if s > 0 else pts[::-1], mat, col)
        ts = [t0 + (top - t0) * i / nt for i in range(nt + 1)]
        for i in range(nt):
            for j in range(nx):
                a, b = -4 + 8 * j / nx + .025, -4 + 8 * (j + 1) / nx - .025
                k = r.random()
                lap = .02
                q = [p(a, ts[i], .20 + lap), p(b, ts[i], .20 + lap), p(b, ts[i + 1], .20), p(a, ts[i + 1], .20)]
                if kind == "P" and k < .16:  # a sheet screwed over a broken pane
                    quad([p(a, ts[i], .23), p(b, ts[i], .23), p(b, ts[i + 1], .22), p(a, ts[i + 1], .22)], "SHEET", (.8, .8, .8))
                    quad([p(a, ts[i + 1], .21), p(b, ts[i + 1], .21), p(b, ts[i], .22), p(a, ts[i], .22)], "SHEET", (.6, .6, .6))
                elif kind == "P" and k < .2:  # gone: shards left in the frame
                    for c, d in ((a, a + .3), (b - .22, b)):
                        quad([p(c, ts[i], .21), p(d, ts[i], .21), p((c + d) / 2, ts[i] + (ts[i + 1] - ts[i]) * r.uniform(.3, .8), .2)], "VN_ROOFGLASS")
                else:
                    quad(q, "VN_ROOFGLASS")
                    if k > .72:  # dirt the rain has left on the lower lip
                        e = ts[i] + (ts[i + 1] - ts[i]) * r.uniform(.05, .11)
                        quad([p(a, ts[i], .232), p(b, ts[i], .232), p(b, e, .23), p(a, e, .23)], "VN_GRIME")
        for i, t in enumerate(ts):  # purlins: every other one is a real beam
            deep = .2 if i % 2 == 0 else .08
            w = .05 if i % 2 == 0 else .025
            dt = w / 9
            for g0, g1, dd, mat in ((.18 - deep, .19, dt, "VN_WHITE"), (.19, .235, dt * .8, "VN_STEEL")):
                c = [p(-4, t - dd, g0), p(-4, t + dd, g0), p(-4, t + dd, g1), p(-4, t - dd, g1)]
                d = [(4, y, z) for _, y, z in c]
                for u, v in ((0, 1), (1, 2), (2, 3), (3, 0)):
                    m.face([c[u], d[u], d[v], c[v]][:: s], mat)
        for j in range(nx + 1):
            x = -4 + 8 * j / nx
            pts = [arc(t, .20) for t in ts]
            sweep(m, [(s * y, z) for y, z in pts], [(.04, .1)] * len(pts), "VN_WHITE", x)
            for t in ts[1::2]:
                m.ball(x, *(lambda q: (s * q[0], q[1]))(arc(t, .27)), .018, .018, .018, "VN_STEEL", 6, 4)
        # The foot: folded sheets with standing seams, a gutter on brackets.
        tl = [math.radians(2) + (t0 - math.radians(2)) * i / 3 for i in range(4)]
        for i in range(3):
            quad([p(-4, tl[i], .2), p(4, tl[i], .2), p(4, tl[i + 1], .2), p(-4, tl[i + 1], .2)], "VN_WHITE")
            quad([p(4, tl[i], .12), p(-4, tl[i], .12), p(-4, tl[i + 1], .12), p(4, tl[i + 1], .12)], "VN_GREY")
        for j in range(17):
            sweep(m, [(s * arc(t, .22)[0], arc(t, .22)[1]) for t in tl], [(.03, .05)] * 4, "VN_WHITE", -4 + .5 * j)
        gy = SPAN + .42
        L = [(-.16, .2), (-.16, .02), (-.1, -.06), (.1, -.06), (.16, .02), (.16, .17), (.19, .2)]
        for (a, b), (c, d) in zip(L, L[1:]):
            q = [(-4, s * (gy + a), 7.12 + b), (4, s * (gy + a), 7.12 + b), (4, s * (gy + c), 7.12 + d), (-4, s * (gy + c), 7.12 + d)]
            m.face(q, "VN_STEEL")
            m.face(q[::-1], "VN_DARKM")
        for j in range(8):
            x = -3.5 + j
            block(m, x - .02, x + .02, *sorted((s * (gy - .2), s * (gy + .2))), 7.02, 7.06, "IRON", .005)
        # A lamp over the platform on a long stem.
        y = s * 8.0
        zt = SPRING + RISE * math.sqrt(1 - (8 / SPAN) ** 2) + .05
        block(m, -.16, .16, y - .16, y + .16, zt - .1, zt, "VN_GREY", .02)
        k0 = len(m.v)
        venue_lamps.pendant(m, 0, y, zt - .1, 1.7, zt - .1 - 6.75)
        # Loudspeaker and its cable on the next bar.
        lx = 8 / nx
        hz = zt - .8
        m.tube([(lx, y, zt), (lx, y, hz + .15)], .012, "VN_STEEL", 5)
        for d in (-1, 1):
            m.tube([(lx + d * .04, y, hz), (lx + d * .16, y, hz - .03), (lx + d * .34, y, hz - .07)], [.06, .08, .17], "VN_GREY", 14)
        m.tube([(lx, y, zt - .05), (lx * .5, y, zt - .22), (0, y, zt - .12)], .008, "CABLE", 4)
        # A gangway up the outside for whoever cleans the glass.
        if s > 0:
            tt = [t0 + (top - t0) * i / 12 for i in range(13)]
            for d in (2.75, 3.3):
                sweep(m, [arc(t, .42) for t in tt], [(.04, .06)] * 13, "VN_STEEL", d)
            for i in range(44):
                yy, zz = arc(t0 + (top - t0) * (i + .5) / 44, .44)
                m.tube([(2.75, yy, zz), (3.3, yy, zz)], .014, "VN_STEEL", 5)
    # The ridge: louvres to let the heat out, a cap, lightning wire.
    w, z = 1.36, SPRING + RISE + .1
    for s in (-1, 1):
        fr = front(-w) if s < 0 else back(w)
        block(m, -4, 4, *sorted((s * w, s * (w - .1))), z, z + .16, "VN_WHITE", .02)
        block(m, -4, 4, *sorted((s * w, s * (w - .1))), z + .74, z + .84, "VN_WHITE", .02)
        for i in range(9):
            x = -4 + i
            slab(m, fr, rect(max(-4, x - .04), min(4, x + .04), z + .14, z + .76), .03, "VN_WHITE", .006, -.03)
        for i in range(8):
            for k in range(5):
                zz = z + .2 + .11 * k
                tilt = r.uniform(-.02, .02) + (.06 if r.random() < .05 else 0)
                a, b = -4 + i + .05, -4 + i + .95
                m.face([at(fr, a, zz, .02), at(fr, b, zz + tilt, .02), at(fr, b, zz + .1 + tilt, -.09), at(fr, a, zz + .1, -.09)], "VN_GREY")
                m.face([at(fr, a, zz + .1, -.095), at(fr, b, zz + .1 + tilt, -.095), at(fr, b, zz + tilt, .015), at(fr, a, zz, .015)], "VN_DARKM")
        m.face([(-4, 0, z + 1.22), (-4, s * (w + .2), z + .84), (4, s * (w + .2), z + .84), (4, 0, z + 1.22)][:: s], "VN_WHITE")
        m.face([(4, 0, z + 1.17), (4, s * (w + .2), z + .80), (-4, s * (w + .2), z + .80), (-4, 0, z + 1.17)][:: s], "VN_GREY")
        m.face([(-4, s * (w + .2), z + .84), (-4, s * (w + .2), z + .80), (4, s * (w + .2), z + .80), (4, s * (w + .2), z + .84)][:: s], "VN_GREY")
        for j in range(9):
            x = -4 + j
            m.tube([(x, 0, z + 1.235), (x, s * (w + .19), z + .855)], .02, "VN_WHITE", 5)
    m.tube([(-4, 0, z + 1.24), (4, 0, z + 1.24)], .05, "VN_GREY", 8)
    for x in (-3, -1, 1, 3):
        m.tube([(x, 0, z + 1.26), (x, 0, z + 1.42)], .008, "VN_STEEL", 4)
    m.tube([(-4, 0, z + 1.41), (4, 0, z + 1.41)], .006, "RUST", 4)
    hull(m, [], 0, 0)
    return m


def baluster(m, x, y, z0, h, mat="VN_BONE", n=12):
    k = h / .8
    lathe(m, x, y, z0, [(.085, 0), (.085, .06 * k), (.05, .09 * k), (.055, .14 * k), (.095, .28 * k), (.085, .38 * k), (.045, .56 * k), (.04, .64 * k), (.06, .68 * k), (.045, .71 * k), (.08, .74 * k), (.08, .8 * k)], mat, n)


def side(kind):
    """One bay of the arcade: an arch between the hall and the street. Way: steps and an open way through; Seat: a balustrade with a bench
    behind it; Window: glass in a gold frame with the timetable beside it."""
    r = random.Random({"Way": 81, "Seat": 82, "Window": 83}[kind])
    m = Mesh()
    half, spring, rise, top, d = 2.55, 3.5, 2.0, 6.5, .34
    arch_wall(m, -d, d, -3.5, 3.5, half, spring, rise, top)
    for fr in (front(-d), back(d)):
        gap = arch_gap(0, half, spring, rise, .42)
        outside = fr[0][1] < 0
        slab(m, fr, rect(-3.5, -half - .02, 0, .52), .12, "VN_GREY", .03)
        slab(m, fr, rect(half + .02, 3.5, 0, .52), .12, "VN_GREY", .03)
        ashlar(m, r, fr, -3.5, 3.5, .52, 6.1, gap, high=.465, long=.85 if outside else 1.2, t=.04 if outside else .022)
        ring(m, r, fr, half, spring, rise, .4, .09 if outside else .05)
        slab(m, fr, rect(-3.55, 3.55, 6.1, 6.22), .1, "VN_GREY", .02)
        slab(m, fr, rect(-3.55, 3.55, 6.22, 6.27), .13, "VN_GOLD", .01)
        for s in (-1, 1):  # sunk discs in the corners over the arch
            n = 24
            slab(m, fr, [(s * 2.78 + .34 * math.cos(TAU * k / n), 5.55 + .34 * math.sin(TAU * k / n)) for k in range(n)], .07, "VN_GREY", .02)
            slab(m, fr, [(s * 2.78 + .25 * math.cos(TAU * k / n), 5.55 + .25 * math.sin(TAU * k / n)) for k in range(n)], .03, "VN_WHITE", .012, .07)
            if outside:
                emblem(m, fr, s * 2.78, 5.55, .15, .1)
    cornice(m, -4, 4, -d - .04, 6.5, d, 1.0)
    # The parapet over the gutter: a low pierced wall.
    block(m, -4, 4, -d - .02, -d + .24, 6.98, 7.1, "VN_BONE", .02)
    for i in range(16):
        baluster(m, -3.75 + .5 * i, -d + .11, 7.1, .52, n=8)
    block(m, -4, 4, -d - .05, -d + .27, 7.62, 7.76, "VN_BONE", .03)
    downpipe(m, front(-d - .04), 3.28, .0, 6.45, .0)
    conduits(m, r, back(d + .03), -3.4, 3.4, 5.78, .0, 3, 1.6 if kind != "Way" else None)
    # Its floor: the step up from the street under the arch.
    m.box(-half, half, -d, d, 0, .38, "VN_TREAD", skip="-z")
    for i in range(5):
        x = -half + 2 * half * (i + .5) / 5
        slab(m, flat(.34, x, 0), rect(-half / 5 + .006, half / 5 - .006, -d - .03, d), .044 + r.uniform(-.002, .003), "VN_TREAD", .012, col=r.choice(STONE))
        slab(m, flat(.0, x, -d - .23), rect(-half / 5 + .006, half / 5 - .006, -.2, .2), .19 + r.uniform(-.002, .003), "VN_TREAD", .02, col=r.choice(STONE))
    for s in (-1, 1):
        a, b = sorted((s * (half - .0), s * 4.0))
        oblong_hull(m, a, b, -d - .1, d + .1, 0, 6.5)
    if kind == "Way":
        for s in (-1, 1):  # handrails, rubbed bright; lanterns either side
            x = s * (half - .12)
            m.tube([(x, -d - .5, 0), (x, -d - .5, .95), (x, -d, 1.3), (x, d, 1.3), (x, d, .38)], .024, "RAILBRASS", 8)
            venue_lamps.bulkhead(m, front(-d - .04), s * 3.0, 2.9, .0, 1.2)
        fr = front(0)
        m.tube([(-half, 0, spring), (half, 0, spring)], .035, "VN_GOLD", 8)
        for k in range(1, 12):  # a fan of bars in the head of the arch
            a = math.pi * k / 12
            m.tube([(.5 * math.cos(a), 0, spring + .4 * math.sin(a)), (half * math.cos(a), 0, spring + rise * math.sin(a))], .014, "VN_STEEL", 5)
        for q in (.2, .6, 1.0):
            m.tube([(half * q * math.cos(math.pi * k / 24), 0, spring + rise * q * math.sin(math.pi * k / 24)) for k in range(25)], .02 if q < 1 else .04, "VN_GOLD" if q < 1 else "VN_WHITE", 6)
    elif kind == "Seat":
        for i in range(12):
            baluster(m, -half + .22 + (2 * half - .44) * i / 11, -.1, .5, .62)
        block(m, -half, half, -.26, .06, .38, .5, "VN_BONE", .02)
        block(m, -half, half, -.28, .08, 1.12, 1.26, "VN_BONE", .03)
        for i in range(4):  # slats of the bench on the platform's side
            block(m, -half + .1, half - .1, .1 + .1 * i, .185 + .1 * i, .80, .84, "DARKWOOD" if r.random() < .2 else "PLANKS", .01)
        for x in (-2.2, -.75, .75, 2.2):
            block(m, x - .03, x + .03, .08, .5, .74, .8, "IRON", .01)
            m.tube([(x, .46, .76), (x, .4, .5), (x, .46, .39)], .022, "IRON", 6)
        oblong_hull(m, -half, half, -.28, .5, 0, 1.26)
        for s in (-1, 1):
            venue_lamps.bulkhead(m, back(d + .03), s * 3.0, 2.9, .0, 1.1)
    else:
        room = 1
        for s in (-1, 0, 1):
            a, b = -half + 2 * half * (s + 1) / 3, -half + 2 * half * (s + 2) / 3
            for z0, z1 in ((1.2, 2.32), (2.4, spring - .04)):
                m.face([(a, 0, z0), (b, 0, z0), (b, 0, z1), (a, 0, z1)], "VN_ROOFGLASS")
            slab(m, front(.03, 0), rect(a + .02, b - .02, .4, 1.14), .06, "VN_NAVY", .012)
            slab(m, front(-.03, 0), rect(a + .14, b - .14, .52, 1.02, .05), .02, "VN_NAVY", .008)
            slab(m, back(-.03, 0), rect(-b + .14, -a - .14, .52, 1.02, .05), .05, "VN_NAVY", .008)
        for x in (-half + .04, -half / 3, half / 3, half - .04):
            block(m, x - .045, x + .045, -.07, .07, .38, spring + .03, "VN_WHITE", .012)
            block(m, x - .014, x + .014, -.085, .085, .5, spring - .1, "VN_GOLD", .004)
        for z in (1.17, 2.36, spring):
            block(m, -half, half, -.06, .06, z - .04, z + .04, "VN_WHITE", .012)
        n = 18
        for k in range(n):  # glass in the head, bars like rays
            a, b = math.pi * k / n, math.pi * (k + 1) / n
            m.face([(0, 0, spring + .04), (half * math.cos(a), 0, spring + rise * math.sin(a)), (half * math.cos(b), 0, spring + rise * math.sin(b))], "VN_ROOFGLASS")
            if k % 3 == 0 and k:
                m.tube([(.4 * math.cos(a), 0, spring + .3 * math.sin(a)), (half * math.cos(a), 0, spring + rise * math.sin(a))], .025, "VN_WHITE", 6)
        m.tube([(.4 * math.cos(math.pi * k / 16), 0, spring + .32 * math.sin(math.pi * k / 16)) for k in range(17)], .03, "VN_GOLD", 6)
        oblong_hull(m, -half, half, -.1, .1, 0, spring)
        fr = front(-d - .035)  # the timetable in its case, and a notice pasted over an older one
        slab(m, fr, rect(-3.38, -2.98, 1.1, 2.1, .04), .06, "VN_DARKM", .012)
        m.face([at(fr, *q, .064) for q in ((-3.34, 1.15), (-3.02, 1.15), (-3.02, 2.05), (-3.34, 2.05))], "VN_PAPER")
        for k in range(16):
            z = 1.92 - .045 * k
            slab(m, fr, rect(-3.31, -3.31 + r.uniform(.12, .26), z, z + .014), .002, "DARK", .0005, .064)
        slab(m, fr, rect(-3.31, -3.05, 1.97, 2.01), .002, "VN_CRIMSON", .0005, .064)
    return m


def end():
    """The glass screen that closes the hall over the tracks: a riveted beam on four columns, a fan of mullions, the great medal, the city's name."""
    r = random.Random(91)
    m = Mesh()
    z0 = 6.35
    for y0, y1, a, b, mat in ((-.22, .22, z0, z0 + .12, "VN_WHITE"), (-.08, .08, z0 + .12, z0 + .92, "VN_GREY"), (-.22, .22, z0 + .92, z0 + 1.04, "VN_WHITE")):
        block(m, -SPAN + .4, SPAN - .4, y0, y1, a, b, mat, .02)
    for fr in (front(-.08), back(.08)):
        for i in range(19):
            x = -13.1 + 26.2 * i / 18
            slab(m, fr, rect(x - .035, x + .035, z0 + .12, z0 + .92), .1, "VN_WHITE", .012)
            for q in (.22, .5, .8):
                stud(m, fr, x + .085, z0 + .02 + q, 0, .018)
        slab(m, fr, rect(-13.3, 13.3, z0 + .5, z0 + .53), .014, "VN_GOLD", .004)
    zb = z0 + 1.04
    foot = max(0.0, zb - SPRING)

    def high(x):
        q = min(1.0, abs(x) / SPAN)
        return SPRING + RISE * math.sqrt(1 - q * q) - .5
    n = 18
    xs = [-12.9 + 25.8 * i / n for i in range(n + 1)]
    for i, x in enumerate(xs):
        main = i % 3 == 0
        w = .07 if main else .035
        if high(x) > zb + .1:
            block(m, x - w, x + w, -.1 if main else -.05, .1 if main else .05, zb, high(x), "VN_WHITE", .012)
            if main:
                block(m, x - .02, x + .02, -.118, .118, zb + .1, high(x) - .1, "VN_GOLD", .004)
    rows = [zb, 8.7, 10.0, 11.3, 12.6, 13.6]
    for a, b in zip(xs, xs[1:]):
        for z1, z2 in zip(rows, rows[1:]):
            ha, hb = high(a), high(b)
            if max(ha, hb) <= z1:
                continue
            pts = [(a, 0, z1), (b, 0, z1), (b, 0, max(z1, min(z2, hb))), (a, 0, max(z1, min(z2, ha)))]
            k = r.random()
            if k < .04:
                m.face([(x, -.01, z) for x, _, z in pts], "SHEET", (.8, .8, .8))
            m.face(pts, "VN_ROOFGLASS")
    for z in rows[1:-1]:
        x = SPAN * math.sqrt(max(0.0, 1 - ((z + .5 - SPRING) / RISE) ** 2))
        block(m, -x, x, -.05, .05, z - .03, z + .03, "VN_WHITE", .01)
    k = 30
    for (a, p), (b, q) in zip([arc(math.pi * i / k, -.3) for i in range(k)], [arc(math.pi * (i + 1) / k, -.3) for i in range(k)]):  # the white hood all round
        for g0, g1, y0, y1, mat in ((-.45, .1, -.35, .15, "VN_WHITE"), (-.5, -.45, -.4, -.2, "VN_GOLD")):
            pass
    ts = [math.pi * i / 40 for i in range(41)]
    for y, w, g, mat in ((-.12, .5, -.28, "VN_WHITE"), (-.4, .08, -.48, "VN_GOLD"), (-.42, .1, .02, "VN_WHITE")):
        k0 = len(m.v)
        sweep(m, [arc(t, g) for t in ts], [(w, .34 if w > .3 else .1)] * 41, mat)
        between(m, k0, lambda x, yy, z, y=y: (yy, x + y, z))
    emblem(m, front(-.16), 0, 10.55, 1.25, .0, "medal")
    h = .62
    text = "THALASSA"
    for fr in (front(-.24),):
        block(m, -3.6, 3.6, -.3, -.2, z0 + .1, z0 + .98, "VN_NAVY", .02)
        tube_text(m, front(-.3), text, -text_wide(text, h) / 2, z0 + .23, h, "VN_GOLD", .035, .04, n=6)
    for x in (-4.6, 4.6):  # columns clear of both tracks
        prism(m, [(x + a, b) for a, b in octagon(.42)], 0, .55, "VN_GREY", .05)
        lathe(m, x, 0, .55, [(.3, 0), (.3, .08), (.24, .14), (.2, .22), (.18, 2.8), (.165, 5.1), (.2, 5.16), (.2, 5.24), (.3, 5.5), (.32, 5.8)], "VN_WHITE", 20)
        for z in (.82, 5.68):
            lathe(m, x, 0, z, [(.26, 0), (.28, .03), (.26, .06)], "VN_GOLD", 20)
        for s in (-1, 1):  # brackets with a pierced web
            m.tube([(x + s * .2, 0, 5.1), (x + s * .5, 0, 5.75), (x + s * 1.2, 0, 6.3)], [.06, .05, .05], "VN_WHITE", 6)
            m.tube([(x + s * .42 + .16 * math.cos(TAU * q / 14), 0, 6.08 + .16 * math.sin(TAU * q / 14)) for q in range(15)], .02, "VN_GOLD", 5)
        oblong_hull(m, x - .4, x + .4, -.4, .4, 0, 6.3)
    for x in (-2.1, 2.1):  # signal heads under the beam, one a track
        block(m, x - .2, x + .2, -.42, -.24, 5.45, 6.25, "VN_DARKM", .03)
        for j, mat in enumerate(("VN_LENS", "VN_NEON", "VN_LENS")):
            z = 5.63 + .22 * j
            lathe_f = [(.085, .0), (.1, .02), (.1, .16), (.085, .16), (.08, .03), (.0, .02)]
            k0 = len(m.v)
            lathe(m, 0, 0, 0, lathe_f, "VN_DARKM", 16)
            lathe(m, 0, 0, .03, [(.075, 0), (.0, .03)], mat, 14)
            between(m, k0, lambda a, b, c, x=x, z=z: (x + a, -.42 - c, z + b))
    return m


def head():
    """The head house: a stone front of three storeys' height round one great arch, the clock over it, wings with tall windows, banners, the name."""
    r = random.Random(95)
    m = Mesh()
    F, B = -4.0, .36  # its front, and the arcade's inner face
    half, spring, rise = 3.5, 3.9, 2.9
    W, C, top = 12.0, 5.6, 9.2
    # The middle: a deep arched passage.
    k0 = len(m.v)
    arch_wall(m, F, B, -C, C, half, spring, rise, 11.4, n=28)
    n = 7
    for i in range(n):  # coffers under the vault, ribs between them
        y = F + (B - F) * (i + .5) / n
        m.tube([(half * math.cos(math.pi * k / 24) * .985, y, spring + rise * math.sin(math.pi * k / 24) * .985) for k in range(25)], .07, "VN_WHITE" if i % 3 else "VN_GOLD", 6)
    for s in (-1, 1):
        a, b = sorted((s * C, s * W))
        m.box(a, b, F + .5, B, 0, top, "VN_BONE", skip="-z")
    gap = arch_gap(0, half, spring, rise, .62)
    fr, wing = front(F), front(F + .5)
    slab(m, fr, rect(-C, -half - .02, 0, .7), .2, "VN_GREY", .04)
    slab(m, fr, rect(half + .02, C, 0, .7), .2, "VN_GREY", .04)
    ashlar(m, r, fr, -C, C, .7, 8.3, gap, .507, 1.0, .06)
    ring(m, r, fr, half, spring, rise, .6, .16, 19)
    emblem(m, fr, 0, spring + rise + .42, .4, .27, "medal")
    ashlar(m, r, back(B), -W, W, .38, 6.2, gap, .55, 1.3, .03)
    ring(m, r, back(B), half, spring, rise, .5, .08, 19)
    for s in (-1, 1):
        a, b = sorted((s * C, s * W))
        windows = [s * 7.55, s * 9.95]

        def holes(p, q, windows=windows):
            return [(x - .58, x + .58) for x in windows] if q > 1.3 and p < 5.1 else []
        slab(m, wing, rect(a, b, 0, .7), .16, "VN_GREY", .04)
        ashlar(m, r, wing, a, b, .7, 8.3, holes, .507, .95, .05)
        for x in windows:
            tall_window(m, wing, x, 1.55, 4.75, .78, .0)
            slab(m, wing, rect(x - .5, x + .5, 5.45, 7.2, .1), .03, "VN_WHITE", .012, .05)  # a carved panel over each
            emblem(m, wing, x, 6.35, .34, .08, "medal")
        side_ = right(W) if s > 0 else left(-W)
        lo, hi = sorted((F + .5, B)) if s > 0 else sorted((-F - .5, -B))
        ashlar(m, r, side_, lo, hi, .0, 8.3, None, .507, 1.1, .05)
        # Pilasters at the corners, their feet and caps.
        for x, f in ((s * (C - .42), F), (s * (W - .45), F + .5)):
            fp = front(f)
            slab(m, fp, rect(x - .42, x + .42, 0, .85), .34, "VN_GREY", .04)
            slab(m, fp, rect(x - .33, x + .33, .85, 7.7), .24, "VN_WHITE", .03)
            for q in (-.17, 0, .17):
                slab(m, fp, rect(x + q - .03, x + q + .03, 1.25, 7.3, .02), .005, "VN_GREY", .001, .24)
            slab(m, fp, rect(x - .37, x + .37, .85, .95), .3, "VN_GOLD", .02)
            slab(m, fp, rect(x - .37, x + .37, 7.6, 7.7), .3, "VN_GOLD", .02)
            slab(m, fp, rect(x - .44, x + .44, 7.7, 8.1), .36, "VN_WHITE", .05)
        cloth_panel(m, front(F - .0), *sorted((s * 3.98 - .42, s * 3.98 + .42)), 3.3, 7.3, d=.17, seed=11 + s) if False else None
        cloth_panel(m, wing, s * 8.75 - .52, s * 8.75 + .52, 2.2, 7.1, d=.12, seed=11 + s)
        downpipe(m, wing, s * 6.1, .0, 8.2, .05)
        # Lanterns on brackets beside the way in.
        x = s * 4.35
        k = at(fr, x, 3.55, .55)
        m.tube([at(fr, x, 3.2, .06), at(fr, x, 3.25, .4), at(fr, x, 3.5, .55), at(fr, x, 3.95, .5), at(fr, x, 4.05, .06)], .026, "VN_GOLD", 7)
        venue_lamps.pendant(m, k[0], k[1], 3.9, 1.35, .18, shade=False)
    # Entablature with the name, then the clock's storey and its scrolled shoulders.
    for a, b, f in ((-W, -C, F + .5), (C, W, F + .5), (-C, C, F)):
        block(m, a - (.0 if a > -W else .1), b + (.0 if b < W else .1), f - .12, B, 8.3, 8.42, "VN_GREY", .02)
        block(m, a - (.0 if a > -W else .05), b + (.0 if b < W else .05), f - .06, B, 8.42, 9.2, "VN_WHITE", .02)
        cornice(m, a - .0, b + .0, f - .06, 9.2, B, 1.25)
    h = .5
    for text, a, b, f in (("THALASSA", -C, C, F), ("ARRIVALS", C, W, F + .5), ("DEPARTURES", -W, -C, F + .5)):
        hh = h if f == F else .3
        c = (a + b) / 2
        tube_text(m, front(f - .06), text, c - text_wide(text, hh) / 2, 8.81 - hh / 2, hh, "VN_GOLD", .034 if f == F else .022, .035, n=6)
    for s in (-1, 1):  # balustrade over the wings
        a, b = sorted((s * (C + .1), s * W))
        block(m, a, b, F + .46, F + .74, 9.8, 9.92, "VN_BONE", .02)
        for i in range(12):
            baluster(m, a + .3 + (b - a - .6) * i / 11, F + .6, 9.92, .62, n=10)
        block(m, a, b, F + .42, F + .78, 10.54, 10.68, "VN_BONE", .03)
        x = s * (W - .3)
        block(m, x - .32, x + .32, F + .3, F + .94, 9.8, 10.9, "VN_BONE", .04)
        lathe(m, x, F + .62, 10.9, [(.26, 0), (.3, .06), (.2, .12), (.12, .2), (.28, .45), (.3, .62), (.2, .8), (.08, .88), (.1, .95), (.0, 1.1)], "VN_GOLD", 20)
        m.box(a, b, F + .7, B, 9.6, 9.75, "ROOF", skip="-z")
    K, z1, z2 = 2.9, 9.8, 14.0
    block(m, -K, K, F + .05, B - .4, z1, z2, "VN_BONE", .04)
    f2 = front(F + .05)
    ashlar(m, r, f2, -K, K, z1 + .1, z2 - .2, lambda a, b: [(-math.sqrt(max(0, 1.95 ** 2 - min((a - 11.95) ** 2, (b - 11.95) ** 2 if (a - 11.95) * (b - 11.95) > 0 else 0))),
                                                               math.sqrt(max(0, 1.95 ** 2 - min((a - 11.95) ** 2, (b - 11.95) ** 2 if (a - 11.95) * (b - 11.95) > 0 else 0))))]
           if min(abs(a - 11.95), abs(b - 11.95)) < 1.9 or (a - 11.95) * (b - 11.95) < 0 else [], .5, 1.0, .05)
    for i in range(24):
        a, b = TAU * (i + .03) / 24, TAU * (i + .97) / 24
        slab(m, f2, [(q * math.cos(t), 11.95 + q * math.sin(t)) for q, t in ((1.62, a), (1.95, a), (1.95, b), (1.62, b))], .16, "VN_WHITE" if i % 6 else "VN_GOLD", .025)
    detail.clock_face(m, 0, F + .0, 11.95, 1.32, 8, 34, rim="VN_GOLD")
    for s in (-1, 1):
        for i in range(3):  # stepped shoulders
            a, b = sorted((s * K, s * (K + .85 - .28 * i)))
            block(m, a, b, F + .25, B - .8, z1 + .75 * i, z1 + .75 * (i + 1), "VN_BONE", .05)
            block(m, a, b + (.05 if s > 0 else 0), F + .2, B - .75, z1 + .75 * (i + 1) - .08, z1 + .75 * (i + 1), "VN_GREY", .02)
        slab(m, f2, rect(s * 2.5 - .26, s * 2.5 + .26, z1 + .1, z2 - .1), .12, "VN_WHITE", .03)
    cornice(m, -K - .15, K + .15, F, z2, B - .4, 1.2)
    for i, (w, h_) in enumerate(((2.6, .4), (1.9, .4), (1.2, .5))):
        block(m, -w, w, F + .3 + .2 * i, B - .7, z2 + .56 + .4 * i, z2 + .56 + .4 * i + h_, "VN_WHITE", .05)
    emblem(m, front(F + .55), 0, z2 + 1.05, .42, .02)
    for s in (-1, 1):  # flagstaffs
        x = s * 4.5
        lathe(m, x, F + .9, 9.8, [(.16, 0), (.16, .2), (.08, .3), (.06, .5), (.045, 5.2), (.07, 5.25), (.07, 5.33), (.0, 5.45)], "VN_STEEL", 12)
        k1 = len(m.v)

        def flag(u, v, s=s):
            return x + s * (.05 + 1.9 * u), F + .9 + .16 * u * math.sin(5.5 * u + 2 * v + s), 13.6 + 1.25 * v - .18 * u * u
        m.grid(flag, 22, 10, "VN_CRIMSON")
    # Three broad steps, brass rails down them, a boot scraper; a worn runner of matting in the passage.
    for i in range(3):
        y = F - .3 - .36 * (2 - i)
        for j in range(8):
            a, b = -5.2 + 1.3 * j, -5.2 + 1.3 * (j + 1)
            slab(m, flat(0, (a + b) / 2, 0), rect(-.645, .645, y - .05, F + .02 if i == 2 else y + .4), .127 * (i + 1) + r.uniform(-.002, .003), "VN_TREAD", .02, col=r.choice(STONE))
    m.box(-half, half, F, B, 0, .38, "VN_TREAD", skip="-z")
    for i in range(9):
        for j in range(4):
            a, c = -half + 2 * half * i / 9, F + (B - F) * j / 4
            slab(m, flat(.35, a, c), rect(.006, 2 * half / 9 - .006, .006, (B - F) / 4 - .006), .034 + r.uniform(-.002, .002), "VN_TREAD" if (i + j) % 2 else "VN_GREY", .006, col=r.choice(STONE))
    block(m, -1.2, 1.2, F + .3, B - .3, .375, .398, "VN_MAT", .006)
    for x in (-3.3, 3.3):
        m.tube([(x, F - 1.05, 0), (x, F - 1.05, .92), (x, F - .1, 1.32), (x, B, 1.32), (x, B, .38)], .026, "RAILBRASS", 8)
    for s in (-1, 1):  # way in to the ticket halls from the passage
        fd = ((s * half, -1.9, .38), (0, -s, 0), Z)
        lit_door(m, fd, 0, 1.7, 2.6, .0)
        a, b = sorted((s * (half + .02), s * W))
        oblong_hull(m, a, b, F - .1, B, 0, 9)
    hull(m, [(-5.2, F - .35), (5.2, F - .35), (5.2, F), (-5.2, F)], 0, .38)
    venue_lamps.pendant(m, 0, -1.9, spring + rise - .05, 2.0, .75)
    return m


def platform(kind):
    """Four metres of platform: a coping with a nosing over the track, a ribbed warning strip, a worn line, paving with real joints. B has a drain
    and a lid, and paving mended with other stone. The track lies towards -Y."""
    r = random.Random(101 + ord(kind))
    m = Mesh()
    T, deep = .38, 9.42
    m.box(-2, 2, .05, deep, 0, T - .03, "CONCDARK", skip="-z")
    fr = front(.05)
    for i in range(4):
        x = -2 + i + .5
        slab(m, fr, rect(x - .494, x + .494, .0, T - .11), .02, "CONC", .006, col=r.choice(STONE))
        slab(m, flat(T - .12, x, 0), rect(-.496, .496, -.07, .62, .0), .12 + r.uniform(-.003, .003), "VN_BONE", .022, col=r.choice(STONE))
    for i in range(10):  # warning strip: pale plates with ribs
        x = -2 + .4 * i + .2
        slab(m, flat(T - .05, x, 0), rect(-.197, .197, .63, 1.03), .053, "VN_GOLDPAINT" if r.random() > .06 else "VN_TREAD", .005)
        for k in range(5):
            q = -.16 + .08 * k
            slab(m, flat(T + .003, x + q, 0), rect(-.017, .017, .66, 1.0, .008), .006, "VN_GOLDPAINT", .003)
    m.face([(-2, .5, T + .0045), (2, .5, T + .0045), (2, .58, T + .0045), (-2, .58, T + .0045)], "VN_LINE")
    y = 1.04
    row = 0
    while y < deep - .02:
        d = min(.6, deep - y)
        x = -2 - (.3 if row % 2 else 0)
        while x < 2 - .02:
            a, b = max(-2, x), min(2, x + .9)
            if b - a > .05 and not (kind == "B" and 3.4 < y < 4.5 and -.5 < (a + b) / 2 < .9):
                old = kind == "B" and (row * 7 + int(x * 3)) % 9 == 0
                slab(m, flat(T - .05, 0, 0), rect(a + .005, b - .005, y + .005, y + d - .005), .05 + r.uniform(-.004, .004), "VN_GREY" if old else "VN_TREAD", .008, col=r.choice(STONE))
            x += .9
        y += d
        row += 1
    if kind == "B":
        m.box(-1.0, 1.1, 3.4, 4.7, T - .05, T - .012, "CONC", skip="-z")
        slab(m, flat(T - .03, .2, 4.0), rect(-.45, .45, -.45, .45, .02), .032, "IRON", .006)
        for i in range(7):
            for k in range(7):
                slab(m, flat(T + .002, .2 - .36 + .12 * i, 4.0 - .36 + .12 * k), rect(-.035, .035, -.01, .01) if (i + k) % 2 else rect(-.01, .01, -.035, .035), .005, "IRON", .002)
        m.box(-2, 2, 7.62, 7.78, T - .04, T + .0005, "DARK", skip="-z")
        for i in range(40):
            m.box(-2 + .1 * i + .02, -2 + .1 * i + .06, 7.62, 7.78, T - .02, T + .003, "IRON", skip="-z")
    oblong_hull(m, -2, 2, -.07, deep, 0, T)
    return m


def bench():
    """Cast ends with the star, slatted seat for both sides, a brass plate."""
    r = random.Random(111)
    m = Mesh()
    for x in (-1.05, 0, 1.05):
        for s in (-1, 1):
            m.tube([(x, s * .36, 0), (x, s * .33, .2), (x, s * .22, .36), (x, s * .06, .42), (x, s * .05, .72), (x, s * .1, .95)], [.035, .028, .03, .035, .028, .024], "IRON", 8)
            lathe(m, x, s * .36, 0, [(.0, 0), (.055, 0), (.055, .015), (.03, .03)][::1], "IRON", 10)
        m.tube([(x, -.42, .4), (x, 0, .42), (x, .42, .4)], .026, "IRON", 7)
    for s in (-1, 1):
        for i in range(5):
            y = s * (.09 + .075 * i)
            block(m, -1.2, 1.2, y - .031, y + .031, .43, .462, "PLANKS", .008)
            for x in (-1.05, 0, 1.05):
                lathe(m, x, y, .461, [(.011, 0), (.008, .004), (.0, .005)], "RAILBRASS", 6)
        for i in range(4):
            z = .54 + .11 * i
            y = s * (.075 + .012 * i)
            block(m, -1.2, 1.2, y - .013, y + .013, z, z + .085, "PLANKS", .007)
        k = front(-.12) if s < 0 else back(.12)
        slab(m, k, rect(-.14, .14, .68, .74, .01), .006, "RAILBRASS", .002)
        m.tube([(s * 1.22, -.36, .66), (s * 1.22, -.2, .7), (s * 1.22, .2, .7), (s * 1.22, .36, .66)], .024, "IRON", 7)
        for q in (-.3, .3):
            m.tube([(s * 1.05, q, .42), (s * 1.22, q, .5), (s * 1.22, q, .68)], .018, "IRON", 6)
    oblong_hull(m, -1.25, 1.25, -.42, .42, 0, .48)
    oblong_hull(m, -1.2, 1.2, -.12, .12, .48, .98)
    return m


def clock():
    """The platform clock on its fluted post, a face to either side."""
    m = Mesh()
    lathe(m, 0, 0, .38, [(.3, 0), (.3, .06), (.24, .1), (.22, .32), (.13, .4), (.1, .5)], "VN_DARKM", 20)
    m.grid(lambda u, v: ((.085 - .02 * v + .007 * math.cos(TAU * 12 * u)) * math.cos(TAU * u), (.085 - .02 * v + .007 * math.cos(TAU * 12 * u)) * math.sin(TAU * u), .88 + 2.3 * v), 72, 4, "VN_DARKM")
    lathe(m, 0, 0, 3.18, [(.07, 0), (.12, .04), (.12, .1), (.06, .14), (.06, .22)], "VN_GOLD", 16)
    zc, R = 3.86, .4
    m.tube([(0, -.15, zc), (0, .15, zc)], R * 1.2, "VN_DARKM", 40)
    for turn in (0, 180):
        k0 = len(m.v)
        detail.clock_face(m, 0, -.15, zc, R, 8, 34, rim="VN_GOLD")
        between(m, k0, turn_about(turn))
    lathe(m, 0, 0, zc + R * 1.18, [(.13, -.02), (.13, .05), (.06, .09), (.05, .16), (.08, .22), (.0, .4)], "VN_GOLD", 14)
    for s in (-1, 1):
        m.tube([(s * .06, 0, 3.0), (s * .3, 0, 3.05), (s * .42, 0, 3.3), (s * .5, 0, 3.62)], .018, "VN_GOLD", 6)
    m.tube([(.05, .06, .5), (.075, .06, 1.6), (.07, .05, 3.2)], .01, "CABLE", 5)
    oblong_hull(m, -.24, .24, -.24, .24, 0, 3.4)
    return m


def board():
    """Departures: two white posts, a long dark case with a face to either side, amber lamps for letters."""
    r = random.Random(121)
    m = Mesh()
    for x in (-1.9, 1.9):
        prism(m, [(x + a, b) for a, b in octagon(.2)], .38, .7, "VN_GREY", .03)
        prism(m, [(x + a, b) for a, b in octagon(.1)], .7, 3.3, "VN_WHITE", .01)
        prism(m, [(x + a, b) for a, b in octagon(.14)], 3.22, 3.3, "VN_GOLD", .01)
        oblong_hull(m, x - .2, x + .2, -.2, .2, 0, 3.3)
    block(m, -2.2, 2.2, -.2, .2, 3.3, 4.75, "VN_DARKM", .03)
    block(m, -2.3, 2.3, -.3, .3, 4.75, 4.83, "VN_WHITE", .02)
    rows = [("8:45", "SALTREACH", "2"), ("9:10", "THE PORT", "1"), ("11:45", "ALL TOWNS", "2"), ("14:45", "SALTREACH", "1")]
    for turn in (0, 180):
        k0 = len(m.v)
        fr = front(-.2)
        slab(m, fr, rect(-2.12, 2.12, 3.36, 4.42), .012, "DARK", .004)
        slab(m, fr, rect(-2.12, 2.12, 4.46, 4.7), .02, "VN_NAVY", .006)
        tube_text(m, fr, "DEPARTURES", -text_wide("DEPARTURES", .13) / 2, 4.515, .13, "VN_GOLD", .009, .026, n=5)
        for i, (t, to, track) in enumerate(rows):
            z = 4.19 - .245 * i
            for x, s in ((-2.02, t), (-1.05, to), (1.78, track)):
                tube_text(m, fr, s, x, z, .13, "VN_BOARD", .0085, .018, n=4)
            slab(m, fr, rect(-2.1, 2.1, z - .06, z - .052), .004, "VN_STEEL", .001, .012)
        for x in (-2.14, 2.14):
            for z in (3.38, 3.88, 4.4):
                stud(m, fr, x, z, 0, .016)
        for i in range(9):
            slab(m, fr, rect(-.9 + .2 * i, -.78 + .2 * i, 3.315, 3.335), .008, "DARK", .002)
        between(m, k0, turn_about(turn))
    m.tube([(1.98, .05, .7), (2.0, .06, 2.0), (1.98, .05, 3.3)], .013, "CABLE", 5)
    return m


def name_sign():
    """The town's name on enamel between two posts, a lamp on a swan neck over it."""
    m = Mesh()
    for x in (-1.3, 1.3):
        lathe(m, x, 0, 0, [(.1, 0), (.1, .1), (.05, .14), (.045, 2.55), (.07, 2.6), (.07, 2.66), (.0, 2.78)], "VN_WHITE", 12)
        oblong_hull(m, x - .1, x + .1, -.1, .1, 0, 2.6)
    block(m, -1.34, 1.34, -.035, .035, 1.7, 2.4, "VN_STEEL", .01)
    for fr in (front(-.035), back(.035)):
        slab(m, fr, rect(-1.28, 1.28, 1.74, 2.36, .06), .012, "VN_NAVY", .005)
        for q in (rect(-1.22, 1.22, 1.79, 1.805), rect(-1.22, 1.22, 2.295, 2.31)):
            slab(m, fr, q, .003, "VN_GOLD", .001, .012)
        tube_text(m, fr, "THALASSA", -text_wide("THALASSA", .26) / 2, 1.92, .26, "VN_WHITE", .02, .018, n=6)
        studs(m, fr, -1.28, 1.28, 1.74, 2.36, .012, .6, .035, r=.011)
    for s in (-.6, .6):
        m.tube([(s, 0, 2.4), (s, -.05, 2.72), (s, -.25, 2.82), (s, -.4, 2.74)], .014, "VN_STEEL", 6)
        venue_lamps.beam(m, (s, -.42, 2.7), (0, .35, -1), .085, guard=0, cap=False, fins=2)
    return m


def kiosk():
    """Coffee, papers, fruit: an eight-sided wooden stand with a copper roof, its counter open to the platform."""
    r = random.Random(131)
    m = Mesh()
    R = 1.35
    o = octagon(R)
    prism(m, octagon(R + .06), 0, .12, "VN_GREY", .03)
    for k in range(8):
        a = 360 * (k + .5) / 8 - 90 + 22.5
        k0 = len(m.v)
        fr = front(-R * math.cos(math.pi / 8))
        w = R * math.sin(math.pi / 8)
        open_ = k in (0, 1, 7)
        slab(m, fr, rect(-w, w, .12, 1.02), .05, "VN_NAVY", .01, -.05)
        for q in (-.5, .5):
            slab(m, fr, rect(q * w - w * .4, q * w + w * .4, .24, .9, .03), .018, "VN_NAVY", .008)
        for x in (-w, w):
            slab(m, fr, rect(x - .045, x + .045, .12, 2.5), .06, "VN_WHITE", .012, -.05)
        if open_:
            slab(m, fr, rect(-w - .06, w + .06, 1.02, 1.07), .34, "PLANKS", .012, -.12)
            slab(m, fr, rect(-w, w, 2.14, 2.44), .05, "VN_WHITE", .01, -.05)
            for j in range(3):  # the awning's stripes
                x0, x1 = -w * 1.02 + 2.04 * w * j / 3, -w * 1.02 + 2.04 * w * (j + 1) / 3
                m.face([at(fr, x0 * 1.45, 2.05, .75), at(fr, x1 * 1.45, 2.05, .75), at(fr, x1, 2.42, .02), at(fr, x0, 2.42, .02)], "VN_CRIMSON" if j % 2 == 0 else "VN_PAPER")
                m.face([at(fr, x0, 2.41, .02), at(fr, x1, 2.41, .02), at(fr, x1 * 1.45, 2.04, .75), at(fr, x0 * 1.45, 2.04, .75)], "VN_CRIMSON" if j % 2 == 0 else "VN_PAPER")
                m.face([at(fr, x0 * 1.45, 1.93, .76), at(fr, x1 * 1.45, 1.93, .76), at(fr, x1 * 1.45, 2.05, .75), at(fr, x0 * 1.45, 2.05, .75)], "VN_CRIMSON" if j % 2 == 0 else "VN_PAPER")
            for j in range(5):
                x, y = r.uniform(-w * .8, w * .8), r.uniform(-.05, .16)
                q = at(fr, x, 1.07, y)
                c = r.random()
                if c < .4:
                    lathe(m, q[0], q[1], q[2], [(.03, 0), (.04, .09), (.036, .092), (.028, .01), (.0, .01)], "CERAMIC", 12)
                elif c < .7:
                    for i in range(6):
                        block(m, q[0] - .1, q[0] + .1, q[1] - .07, q[1] + .07, q[2] + .008 * i, q[2] + .008 * (i + 1), "VN_PAPER", .001)
                else:
                    for i in range(6):
                        m.ball(q[0] + .05 * math.cos(i * 1.05), q[1] + .05 * math.sin(i * 1.05), q[2] + .04, .035, .035, .034, "GOODS", 10, 7, r.choice(((.7, .25, .03), (.6, .05, .03), (.65, .5, .06))))
        else:
            pane(m, fr, -w + .06, w - .06, 1.1, 2.1, -.03)
            slab(m, fr, rect(-w, w, 1.02, 1.1), .02, "VN_WHITE", .006, -.03)
            slab(m, fr, rect(-w, w, 2.1, 2.44), .02, "VN_WHITE", .006, -.03)
            slab(m, fr, rect(-.012, .012, 1.1, 2.1), .02, "VN_WHITE", .004, -.03)
        slab(m, fr, rect(-w - .03, w + .03, 2.44, 2.5), .12, "VN_GOLD", .01, -.05)
        between(m, k0, turn_about(45 * k))
    sides = [(1.62, 0), (1.66, .05), (1.5, .16), (1.0, .42), (.5, .66), (.2, .95), (.12, 1.1), (.16, 1.16), (.05, 1.24), (.0, 1.5)]
    for (a, p), (b, q) in zip(sides, sides[1:]):
        for k in range(8):
            t0, t1 = TAU * (k + .5) / 8, TAU * (k + 1.5) / 8
            pts = [(a * math.cos(t0), a * math.sin(t0), 2.5 + p), (a * math.cos(t1), a * math.sin(t1), 2.5 + p), (b * math.cos(t1), b * math.sin(t1), 2.5 + q), (b * math.cos(t0), b * math.sin(t0), 2.5 + q)]
            m.face(pts if b > 0 else pts[:3], "VN_COPPER" if a < 1.65 or p > .01 else "VN_GOLD")
    for k in range(8):
        t = TAU * (k + .5) / 8
        m.tube([(a * math.cos(t), a * math.sin(t), 2.51 + p) for a, p in sides[1:7]], .022, "VN_COPPER", 6)
    m.face([(1.6 * math.cos(TAU * (k + .5) / 8), 1.6 * math.sin(TAU * (k + .5) / 8), 2.5) for k in range(8)][::-1], "PLANKS")
    venue_lamps.pendant(m, 0, -.5, 2.5, .8, .25)
    lathe(m, .45, .1, 1.07, [(.16, 0), (.16, .32), (.1, .4), (.05, .42), (.05, .5), (.0, .52)], "VN_COPPER", 18)  # the urn
    hull(m, [(q[0] * 1.02, q[1] * 1.02) for q in o], 0, 2.5)
    return m


def trolley():
    """A porter's flat trolley loaded with trunks, a mailbag and a crate."""
    r = random.Random(141)
    m = Mesh()
    for i in range(7):
        y = -.42 + .12 * i
        block(m, -.95, .95, y + .004, y + .116, .36, .395, "PLANKS", .006)
    for y in (-.43, .43):
        block(m, -.98, .98, y - .025, y + .025, .3, .36, "RUST", .008)
    for x in (-.62, .62):
        m.tube([(x, -.44, .16), (x, .44, .16)], .018, "IRON", 6)
        for s in (-1, 1):
            k0 = len(m.v)
            lathe(m, 0, 0, -.025, [(.0, 0), (.05, 0), (.05, .012), (.125, .012), (.13, 0), (.16, 0), (.16, .05), (.13, .05), (.125, .038), (.05, .038), (.05, .05), (.0, .05)], "IRON", 22)
            between(m, k0, lambda a, b, c, x=x, s=s: (x + a, s * .47 + c, .16 + b))
            block(m, x - .05, x + .05, s * .42 - .02, s * .42 + .02, .14, .32, "RUST", .005)
    m.tube([(-.95, -.36, .38), (-1.1, -.36, .95), (-1.1, .36, .95), (-.95, .36, .38)], .02, "VN_STEEL", 8)
    for z in (.55, .75):
        m.tube([(-1.0, -.36, z), (-1.0, .36, z)], .014, "VN_STEEL", 6)

    def trunk(x, y, z, w, d, h, mat, turn):
        k0 = len(m.v)
        block(m, -w / 2, w / 2, -d / 2, d / 2, 0, h, mat, .02)
        for q in (-.3, .3):
            for fr, t in ((front(-d / 2), h), (back(d / 2), h)):
                slab(m, fr, rect(q * w - .025, q * w + .025, 0, t), .006, "DARKWOOD", .002)
            slab(m, flat(h, q * w), rect(-.025, .025, -d / 2, d / 2), .006, "DARKWOOD", .002)
        slab(m, front(-d / 2), rect(-w / 2, w / 2, h * .68, h * .7), .004, "DARK", .001)
        for q in (-.18, .18):
            slab(m, front(-d / 2), rect(q * w - .03, q * w + .03, h * .6, h * .76, .006), .012, "RAILBRASS", .003)
        m.tube([(-.07, -d / 2, h * .5), (-.06, -d / 2 - .03, h * .47), (.06, -d / 2 - .03, h * .47), (.07, -d / 2, h * .5)], .01, "DARKWOOD", 6)
        for sx in (-1, 1):
            for sy in (-1, 1):
                for zz in (0, h):
                    m.ball(sx * w * .485, sy * d * .48, zz * .96 + .01, .028, .028, .028, "RAILBRASS", 8, 6)
        c, s_ = math.cos(turn), math.sin(turn)
        between(m, k0, lambda a, b, e: (x + a * c - b * s_, y + a * s_ + b * c, z + e))
    trunk(-.4, .02, .395, .9, .56, .38, "BLANKET", .04)
    trunk(.45, -.08, .395, .66, .44, .27, "PAINTWOOD", -.12)
    trunk(-.34, .05, .78, .6, .4, .2, "BANNER", .22)
    crate(m, r, .5, -.05, .67, .46, .36, .3)

    def sack(u, v):
        a = TAU * u
        q = math.sin(math.pi * min(1, v * 1.05)) ** .5
        w = .19 * q * (1 + .06 * math.sin(5 * a + 4 * v))
        return .78 + w * math.cos(a), .28 + w * .8 * math.sin(a), .4 + .5 * v
    m.grid(sack, 24, 14, "VN_SACK")
    oblong_hull(m, -1.0, 1.0, -.48, .48, 0, .9)
    return m


PIECES = {"VN_SN_Bed": bed, "VN_SN_StreetRails": street_rails, "VN_SN_Rib": rib, "VN_SN_RoofA": lambda: roof("A"), "VN_SN_RoofB": lambda: roof("B"), "VN_SN_RoofPatched": lambda: roof("P"),
          "VN_SN_SideWay": lambda: side("Way"), "VN_SN_SideSeat": lambda: side("Seat"), "VN_SN_SideWindow": lambda: side("Window"), "VN_SN_End": end, "VN_SN_Head": head,
          "VN_SN_PlatformA": lambda: platform("A"), "VN_SN_PlatformB": lambda: platform("B"), "VN_SN_Bench": bench, "VN_SN_Clock": clock, "VN_SN_Board": board, "VN_SN_NameSign": name_sign,
          "VN_SN_Kiosk": kiosk, "VN_SN_Trolley": trolley}
