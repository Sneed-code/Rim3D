"""Crown Centre (CC_*): the pieces tall buildings and their podiums are put together from, and what stands on the avenues.

A building is a stack of rings; every side of a ring is a row of bays 6 m wide. One bay piece is a ground floor (6 m high) or three
storeys (12 m), its wall plane at y = 0 and the street towards -Y. Where they go: CityDistrictEstates.cpp, by data/city/districts.json.
"""
import math
import random

import detail
from kit import Mesh

TAU = 2 * math.pi
STOREY = 4.0


# ---- shapes shared by the pieces ----------------------------------------------------------------------------------------

def leaf_quad(m, r, x, y, z, a, tilt, s, col):
    """One bent leaf: two halves along a middle rib."""
    c, q = math.cos(a), math.sin(a)
    tip = (x + c * s, y + q * s, z + s * tilt)
    mid = (x + c * s * .5, y + q * s * .5, z + s * tilt * .62)
    w = s * .27
    e = [(mid[0] - q * w * k, mid[1] + c * w * k, mid[2] + s * .09) for k in (-1, 1)]
    m.face([(x, y, z), e[0], tip, mid], "LEAF", col, smooth=True)
    m.face([(x, y, z), mid, tip, e[1]], "LEAF", col, smooth=True)


def tint(r):
    k = r.uniform(.5, 1.2)
    return k * r.uniform(.85, 1.25), k, k * r.uniform(.6, .95)


def share(n):
    return max(2, int(n * (1, .3, .09, .03)[detail.LOD]))


def grown(s):
    """Fewer leaves far off are bigger ones, so a hedge keeps its body."""
    return s * (1, 1.75, 3.0, 4.6)[detail.LOD]


def bush(m, r, x, y, z, rx, ry, rz, n, s=.2):
    """A shrub: leaves on the skin of a lump, looking outwards, darker inside."""
    for _ in range(share(n)):
        a, h = r.uniform(0, TAU), r.random() ** .7
        k = math.sqrt(max(0.0, 1 - h * h * .9)) * r.uniform(.72, 1.05)
        c = tint(r)
        deep = .45 + .55 * k
        leaf_quad(m, r, x + rx * k * math.cos(a), y + ry * k * math.sin(a), z + rz * h * r.uniform(.8, 1.1), a + r.uniform(-.8, .8), r.uniform(-.5, .55), grown(s) * r.uniform(.6, 1.25), tuple(q * deep for q in c))


def trail(m, r, x, y, z, length, s=.13):
    """A strand of creeper hanging over an edge."""
    t, step = 0.0, .075 * (1, 2.8, 7, 14)[detail.LOD]
    lean, sway = r.uniform(-.1, .1), r.uniform(0, 6)
    while t < length:
        px, py = x + lean * t + .05 * math.sin(t * 3 + sway), y - .06 - .05 * math.sin(t * 2.2 + sway)
        leaf_quad(m, r, px, py, z - t, -math.pi / 2 + r.uniform(-1.5, 1.5), r.uniform(-1.1, -.1), grown(s) * r.uniform(.6, 1.15) * (1.1 - .4 * t / length), tint(r))
        t += step * r.uniform(.6, 1.4)


def run(m, x0, x1, profile, mat, ends=True, col=(1, 1, 1)):
    """A section (y, z), listed from its top back round the front, drawn out along x."""
    if detail.LOD >= 2 and len(profile) > 5:
        profile = [profile[0], *profile[1:-1:2], profile[-1]]
    for (ay, az), (by, bz) in zip(profile, profile[1:]):
        m.face([(x0, by, bz), (x1, by, bz), (x1, ay, az), (x0, ay, az)], mat, col)
    if ends:
        for x, order in ((x0, 1), (x1, -1)):
            m.face([(x, a, b) for a, b in profile][::order], mat, col)


def fin(m, x, z0, z1, wide, out, y=0.0, mat="FINISH", foot=0.0, joint=4.0):
    """An upright blade with a soft nose; it swells towards its foot, and shadow joints cut it at every floor."""
    z = z0
    cuts = [z0]
    while z < z1 - .1:
        z = min(z1, z + joint)
        cuts.append(z)
    for lo, hi in zip(cuts, cuts[1:]):
        gap = .018 if detail.LOD < 2 else 0
        n = 5 if foot and lo < z0 + 5 and detail.LOD < 2 else 1
        for k in range(n):
            a, b = lo + gap + (hi - lo - 2 * gap) * k / n, lo + gap + (hi - lo - 2 * gap) * (k + 1) / n
            f = [1 + foot * max(0.0, 1 - (q - z0) / 5) ** 2.2 for q in (a, b)]
            sec = lambda g: [(-wide / 2 * g, y + .06), (-wide / 2 * g, y - out * .72 * g), (-wide * .2 * g, y - out * g), (wide * .2 * g, y - out * g), (wide / 2 * g, y - out * .72 * g), (wide / 2 * g, y + .06)]
            p, q = sec(f[0]), sec(f[1])
            for i in range(5):
                m.face([(x + p[i][0], p[i][1], a), (x + p[i + 1][0], p[i + 1][1], a), (x + q[i + 1][0], q[i + 1][1], b), (x + q[i][0], q[i][1], b)], mat)
        if detail.LOD < 2:
            m.box(x - wide * .4, x + wide * .4, y - out * .7, y + .05, hi - gap, hi + gap, "VN_DARKM")
    s = [(x + sx, sy, z1) for sx, sy in ((-wide / 2, y + .06), (-wide / 2, y - out * .72), (-wide * .2, y - out), (wide * .2, y - out), (wide / 2, y - out * .72), (wide / 2, y + .06))]
    m.face(s, mat)


def glazing(m, x0, x1, z0, z1, y, room, panes=2, frame="VN_DARKM", transom=0.0):
    """One storey's window: a real frame with sashes, and its own room (materials.lit_window: 8 m of UV to a room)."""
    mid = (x0 + x1) / 2
    b = len(m.uv)
    detail.window(m, x0, x1, z0, z1, y, panes, r=.055, frame=frame, transom=transom, shift=mid)
    k = m.mats.index("LITWIN") if "LITWIN" in m.mats else -1
    for i in range(b, len(m.uv)):
        if m.m[i] == k:  # up from this floor, not from the piece's foot
            m.uv[i] = [(u + 8.0 * room, v - z0 + .12) for u, v in m.uv[i]]


def panel(m, x0, x1, z0, z1, y, mat, bolts=False, gap=.012, thick=.05):
    """A wall plate with broken edges, standing clear of its neighbours by a shadow joint."""
    detail.bevel_box(m, x0 + gap, x1 - gap, y - thick, y + .02, z0 + gap, z1 - gap, mat, .012)
    if bolts and detail.LOD == 0:
        for x in (x0 + .09, x1 - .09):
            for z in (z0 + .09, z1 - .09):
                detail.turned(m, x, y - thick, z, [(.018, 0), (.018, .008), (.011, .012), (0, .013)], "VN_STEEL", 6, "y")


def rail(m, x0, x1, y, z, kind, r):
    """Balustrade of one bay, 1.05 m: bars, glass in shoes, or pierced sheet."""
    m.tube([(x0, y, z + 1.05), (x1, y, z + 1.05)], .028, "VN_STEEL", 8)
    if kind == "glass":
        n = max(1, round((x1 - x0) / 1.4))
        for i in range(n):
            a, b = x0 + (x1 - x0) * i / n + .03, x0 + (x1 - x0) * (i + 1) / n - .03
            m.box(a, b, y - .008, y + .008, z + .1, z + .98, "VN_ROOFGLASS")
            if detail.LOD < 2:
                for q in (a + .15, b - .15):
                    detail.bevel_box(m, q - .03, q + .03, y - .03, y + .03, z, z + .2, "VN_STEEL", .006)
    elif kind == "bars":
        m.box(x0, x1, y - .02, y + .02, z + .08, z + .115, "VN_DARKM")
        n = int((x1 - x0) / (.12 if detail.LOD == 0 else .24 if detail.LOD == 1 else .6))
        for i in range(n + 1):
            x = x0 + (x1 - x0) * i / n
            m.box(x - .009, x + .009, y - .009, y + .009, z + .1, z + 1.04, "VN_DARKM", skip="+z-z")
    else:
        m.box(x0, x1, y - .012, y + .012, z + .1, z + .92, "VN_GREY")
        if detail.LOD < 2:
            for i in range(int((x1 - x0) / .16)):
                x = x0 + .1 + .16 * i
                m.box(x - .02, x + .02, y - .02, y + .02, z + .22, z + .8, "DARK", skip="+z-z")
    for x in ([x0 + .03, x1 - .03] if detail.LOD < 3 else []):
        detail.bevel_box(m, x - .025, x + .025, y - .025, y + .025, z, z + 1.06, "VN_DARKM", .006)


def condenser(m, x, y, z, r):
    """An air conditioner on brackets: casing, slats, a round grille with its fan, pipes back into the wall."""
    detail.bevel_box(m, x - .42, x + .42, y - .34, y - .02, z, z + .62, "VN_GREY", .02)
    if detail.LOD >= 2:
        return
    detail.turned(m, x - .1, y - .34, z + .31, [(.26, 0), (.26, .02), (.235, .02), (.23, .004), (0, .004)], "VN_DARKM", 20, "y")
    if detail.LOD == 0:
        for k in range(5):
            q = .045 + .042 * k
            m.tube([(x - .1 + q * math.cos(TAU * i / 16), y - .36, z + .31 + q * math.sin(TAU * i / 16)) for i in range(17)], .004, "VN_STEEL", 4)
        for k in range(6):
            m.box(x + .24, x + .38, y - .352, y - .34, z + .1 + .08 * k, z + .13 + .08 * k, "VN_DARKM")
    for q in (-.3, .3):
        m.box(x + q - .02, x + q + .02, y - .36, y, z - .05, z, "VN_STEEL")
    m.tube([(x + .42, y - .15, z + .2), (x + .5, y - .15, z + .18), (x + .52, y - .08, z + .02), (x + .52, y + .02, z)], .018, "VN_GREY", 6)


# ---- three storeys of wall ----------------------------------------------------------------------------------------------

def face_fin(kind):
    """An office front: tall pale blades, sunk metal spandrels, strips of dark glass, a sun shelf over every window."""
    r = random.Random(300 + kind)
    m = Mesh()
    blades = [(-3.0, .26, .62), (-1.5, .13, .4), (0, .13, .4), (1.5, .13, .4)] if kind != 1 else [(-3.0, .26, .62), (-1.0, .13, .46), (1.0, .13, .46)]
    xs = [b[0] for b in blades] + [3.0]
    for s in range(3):
        z = s * STOREY
        run(m, -3, 3, [(.1, z + .34), (-.2, z + .34), (-.24, z + .3), (-.24, z + .06), (-.2, z + .02), (.1, z + .02)], "FINISH", False)
        for i, (a, b) in enumerate(zip(xs, xs[1:])):
            closed = kind == 2 and (i + s) % 4 == 0  # a room of machines, behind slats
            panel(m, a + .06, b - .06, z + .34, z + 1.02, .16, "VN_GREY" if (i + s) % 3 else "VN_COPPER", True)
            if closed:
                m.box(a, b, .3, .34, z + 1.0, z + STOREY, "DARK")
                n = (22, 11, 5, 2)[detail.LOD]
                for k in range(n):
                    q = z + 1.08 + 2.86 * k / n
                    m.face([(a + .08, .1, q), (b - .08, .1, q), (b - .08, .24, q + 2.4 / n), (a + .08, .24, q + 2.4 / n)], "VN_GREY")
            else:
                glazing(m, a + .07, b - .07, z + 1.04, z + STOREY - .04, .2, 1 + s * 4 + i, 1, transom=.72 if kind != 1 else 0)
                m.box(a, b, .19, .24, z + STOREY - .05, z + STOREY + .05, "VN_DARKM", skip="+y")
            m.box(a + .06, b - .06, .14, .3, z + 1.0, z + 1.05, "VN_DARKM")
        # A shelf that shades the glass, on two arms.
        run(m, -2.86, 2.98, [(.14, z + 3.24), (-.5, z + 3.2), (-.54, z + 3.18), (-.5, z + 3.15), (.14, z + 3.16)], "VN_WHITE", True)
        if r.random() < .4 and detail.LOD < 3:  # somebody keeps plants on the slab's edge
            a = r.choice(xs[:-1])
            detail.bevel_box(m, a + .2, a + 1.3, -.2, .1, z + .34, z + .62, "VN_COPPER", .02)
            bush(m, r, a + .75, -.06, z + .6, .55, .16, .5, 150, .16)
            for _ in range(5):
                trail(m, r, a + r.uniform(.25, 1.25), -.2, z + .62, r.uniform(.4, 1.5))
    for x, w, o in blades:
        fin(m, x, 0, 12, w, o)
    if detail.LOD < 2:  # a pipe chase behind the main blade, a lamp for the climbers who wash the glass
        m.tube([(-2.8, .02, 0), (-2.8, .02, 12)], .04, "VN_GREY", 8)
        for z in (1.2, 5.2, 9.2):
            m.box(-2.87, -2.73, -.03, .12, z, z + .05, "VN_STEEL")
    return m


def tray_edge(kind, s):
    """How far a planted floor swings out, along its bay: 0 at both ends, so any two bays meet."""
    a, b = ((.55, .25), (.25, .6), (.7, -.15))[(kind + s) % 3]
    return lambda u: a * math.sin(math.pi * u) ** 2 + b * math.sin(TAU * u) ** 2


def face_tray(kind):
    """An arcology's front: every floor a pale shell of earth that swells out over the street, green spilling from it, glass deep in
    its shade."""
    r = random.Random(330 + kind)
    m = Mesh()
    n = (24, 12, 6, 3)[detail.LOD]
    for s in range(3):
        z = s * STOREY
        swell = tray_edge(kind, s)
        front = lambda u, k: -.75 - swell(u) * k
        # The shell's section: under-side sweeps up and out to a rolled lip.
        sec = [(1.25, -.32, 0), (.2, -.36, 0), (-.35, -.2, .4), (-.75, .1, .8), (-.95, .5, 1), (-1.0, .92, 1), (-.96, 1.02, 1), (-.88, 1.05, 1), (-.8, 1.0, 1), (-.78, .8, 1)]
        if detail.LOD >= 2:
            sec = [sec[0], sec[2], sec[4], sec[6], sec[9]]
        for (ya, za, ka), (yb, zb, kb) in zip(sec, sec[1:]):
            m.grid(lambda u, v: (-3 + 6 * u, (ya - swell(u) * ka) * (1 - v) + (yb - swell(u) * kb) * v, z + za + (zb - za) * v), n, 1, "FINISH")
        m.grid(lambda u, v: (-3 + 6 * u, -.79 - swell(u) + (.95 + swell(u)) * v, z + .82 + .05 * math.sin(9 * u + 4 * v)), n, 3 if detail.LOD < 2 else 1, "SOIL")
        m.box(-3, 3, .14, .2, z - .3, z + 1.0, "FINISH")
        m.box(-3, 3, .2, 1.3, z - .06, z, "VN_TREAD", skip="-y")
        # Planting: a hedge of mixed heights and curtains over the lip.
        for i in range(7):
            u = (i + r.uniform(.2, .8)) / 7
            tall = r.uniform(.4, 1.25)
            bush(m, r, -3 + 6 * u, -.42 - swell(u) * .8, z + .82, .5, .3, tall, 90 + 60 * tall, .22)
        for i in range(16):
            u = r.random()
            trail(m, r, -3 + 6 * u, -1.0 - swell(u), z + 1.0, r.choice((.5, .9, 1.4, 2.6)) * r.uniform(.6, 1.2), .15)
        if detail.LOD < 2:  # drip pipe along the lip and drain spouts
            m.tube([(-3 + 6 * q / 12, -.72 - swell(q / 12), z + 1.0) for q in range(13)], .014, "CABLE", 5)
            for x in (-1.9, 1.4):
                u = (x + 3) / 6
                m.tube([(x, -.55 - swell(u) * .8, z - .02), (x, -.9 - swell(u) * .9, z - .1)], .035, "VN_DARKM", 8)
        # Behind it: a walk, glass doors, a pier at each bay line.
        for i, (a, b) in enumerate(((-2.8, -.95), (-.85, .95), (1.05, 2.8))):
            glazing(m, a, b, z + .03, z + 3.4, 1.12, 1 + s * 3 + i, 2, transom=.74)
        m.box(-3, 3, 1.1, 1.3, z + 3.4, z + 3.72, "FINISH")
        m.box(-3, -2.8, 1.0, 1.3, z, z + 3.7, "FINISH")
        m.box(2.8, 3, 1.0, 1.3, z, z + 3.7, "FINISH")
        for x in (-.9, 1.0):
            m.box(x - .06, x + .06, 1.05, 1.3, z, z + 3.45, "VN_DARKM")
        if detail.LOD < 2:
            detail.turned(m, 0, .7, z + 3.55, [(.1, 0), (.09, -.05), (0, -.06)], "LAMPGLASS", 12)
    fin(m, -3.0, 0, 12, .34, .9, .3)
    return m


def face_grid(kind):
    """Homes: a deep frame of cast stone, a balcony in every opening, and no two of them kept alike."""
    r = random.Random(360 + kind)
    m = Mesh()
    kinds = ("glass", "bars", "sheet")
    for s in range(3):
        z = s * STOREY
        detail.bevel_box(m, -3, 3, -.32, 1.4, z - .02, z + .36, "FINISH", .03)
        if detail.LOD < 2:
            m.box(-3, 3, -.33, -.3, z + .1, z + .13, "VN_DARKM")  # drip groove
        for i, x in enumerate((-1.5, 1.5)):
            a, b = x - 1.32, x + 1.32
            style = r.randrange(5)
            m.box(a, b, 1.3, 1.42, z + .36, z + 3.98, "FINISH") if style == 4 else None
            if style == 4:  # closed in by whoever lives here: windows flush with the frame
                panel(m, a, b, z + .36, z + 1.3, -.1, r.choice(("VN_WHITE", "VN_COPPER", "VN_GREY")), True)
                glazing(m, a, b, z + 1.32, z + 3.9, -.08, 1 + s * 2 + i, 3)
                m.box(a, b, -.1, 1.3, z + 3.9, z + 3.98, "FINISH")
                continue
            glazing(m, a + (.8 if style == 1 else .04), b - .04, z + .4, z + 3.5, 1.24, 1 + s * 2 + i, 3 if style != 1 else 2, transom=.76)
            if style == 1:
                panel(m, a, a + .78, z + .36, z + 3.5, 1.3, "VN_GREY")
            m.box(a, b, 1.2, 1.4, z + 3.5, z + 3.98, "FINISH")
            m.box(a, b, -.28, 1.3, z + .355, z + .37, "VN_TREAD")
            rail(m, a, b, -.2, z + .37, kinds[(kind + s + i * 2) % 3], r)
            if style == 2:  # sliding shutters in the frame
                w = r.uniform(.9, 1.3)
                q = a if r.random() < .5 else b - w
                m.box(q, q + w, -.12, -.08, z + .4, z + 3.94, "VN_DARKM", skip="+z-z")
                for k in range((26, 13, 5, 2)[detail.LOD]):
                    zz = z + .48 + 3.4 * k / (26, 13, 5, 2)[detail.LOD]
                    m.box(q + .05, q + w - .05, -.16, -.12, zz, zz + 2.2 / (26, 13, 5, 2)[detail.LOD], "SHUTTERWOOD")
            if style in (0, 3) and detail.LOD < 3:
                px = r.uniform(a + .4, b - .4)
                detail.bevel_box(m, px - .35, px + .35, -.1, .25, z + .37, z + .78, r.choice(("BRICK", "VN_WHITE", "VN_DARKM")), .02)
                bush(m, r, px, .05, z + .75, .5, .32, r.uniform(.5, 1.5), 170, .2)
                if style == 0:
                    for _ in range(8):
                        trail(m, r, r.uniform(a, b), -.2, z + .5, r.uniform(.5, 2.4))
            if r.random() < .5 and detail.LOD < 3:
                condenser(m, b - .6, 1.2, z + .5, r)
            if r.random() < .45 and detail.LOD < 2:  # washing
                y = .5
                m.tube([(a, y, z + 2.9), (b, y, z + 2.9)], .006, "CABLE", 4)
                for k in range(r.randrange(2, 5)):
                    q = a + .3 + .5 * k
                    dye = r.choice(((.6, .5, .4), (.3, .1, .09), (.5, .52, .5), (.12, .2, .3), (.62, .42, .2)))
                    m.grid(lambda u, v: (q + .4 * u, y + .03 * math.sin(7 * u + 3 * v), z + 2.88 - .75 * v), 6, 6, "GOODS", dye)
        if detail.LOD < 2:
            detail.turned(m, -1.5, .5, z + 3.92, [(.08, 0), (.07, -.05), (0, -.06)], "LAMPGLASS", 10)
    for x in (-3.0, 0.0):
        fin(m, x, 0, 12, .36 if x else .3, .4, 0)
        m.box(x - .15, x + .15, -.02, 1.4, 0, 12, "FINISH", skip="+z-z")
    return m


def face_shaft(kind):
    """Lifts, stairs and pipes: cast panels in courses, a slot of slats, a ladder of small windows, pipes in a chase."""
    r = random.Random(390 + kind)
    m = Mesh()
    m.box(-3, 3, .14, .26, 0, 12, "VN_DARKM", skip="+z-z")
    slot = (-.55, .55) if kind == 0 else (1.35, 2.55)
    for k in range(12):
        z = float(k)
        x = -3.0
        cuts = [-3.0, -3 + (1.5 if k % 2 else .75)]
        while cuts[-1] < 3:
            cuts.append(min(3.0, cuts[-1] + 1.5))
        for a, b in zip(cuts, cuts[1:]):
            for p, q in ((a, min(b, slot[0])), (max(a, slot[1]), b)):
                if q - p > .2:
                    panel(m, p, q, z, z + 1, .0, "FINISH", k % 4 == 1, .01, .07 + .015 * (r.random() < .2))
    for s in range(3):
        z = s * STOREY
        if kind == 0:
            for a, b in ((.7, 1.55), (2.3, 3.7)):
                glazing(m, slot[0] + .04, slot[1] - .04, z + a, z + b, .06, 1 + s * 2 + (a > 1), 1)
            panel(m, slot[0], slot[1], z, z + .66, .06, "VN_GREY", True)
            panel(m, slot[0], slot[1], z + 1.6, z + 2.26, .06, "VN_COPPER", True)
        else:
            for k in range((34, 17, 7, 3)[detail.LOD]):
                q = z + STOREY * k / (34, 17, 7, 3)[detail.LOD]
                m.face([(slot[0], -.05, q), (slot[1], -.05, q), (slot[1], .06, q + 3.2 / (34, 17, 7, 3)[detail.LOD]), (slot[0], .06, q + 3.2 / (34, 17, 7, 3)[detail.LOD])], "VN_GREY")
    for i, (x, w) in enumerate(((-2.3, .11), (-2.02, .07), (-1.84, .05))):
        if detail.LOD < 3:
            m.tube([(x, -.07 - w - .05, 0), (x, -.07 - w - .05, 12)], w, ("VN_COPPER", "VN_GREY", "RUST")[i], 10)
    if detail.LOD < 2:
        for z in (.9, 3.9, 6.9, 9.9):
            m.box(-2.46, -1.76, -.4, -.06, z, z + .06, "VN_STEEL")
        for k in range(30):  # rungs beside them
            m.tube([(-1.5, -.07, .2 + .4 * k), (-1.5, -.26, .2 + .4 * k), (-1.1, -.26, .2 + .4 * k), (-1.1, -.07, .2 + .4 * k)], .012, "VN_STEEL", 5)
    return m


# ---- the ground floor, 6 m: an arcade one walks through ------------------------------------------------------------------

def column(m, x, y=.0, H=6.0, r0=.42):
    """A cast column that opens like a palm where it takes the floor above."""
    prof = [(r0 * 1.35, 0), (r0 * 1.35, .16), (r0 * 1.22, .22), (r0 * 1.08, .3), (r0, .5), (r0 * .94, 2.2), (r0 * .96, 3.3), (r0 * 1.12, 4.1), (r0 * 1.5, 4.8), (r0 * 2.2, 5.35), (r0 * 2.75, 5.62)]
    n = (40, 20, 10, 6)[detail.LOD]

    def at(u, v):
        p, h = prof[round(v * (len(prof) - 1))]
        flute = 1 + (.035 if round(u * n) % 2 else -.02) * (0 if h < .4 else 1) if detail.LOD < 2 else 1
        return x + p * flute * math.cos(TAU * u), y + p * flute * math.sin(TAU * u), h * H / 6
    m.grid(at, n, len(prof) - 1, "FINISH")
    if detail.LOD < 2:
        detail.ring(m, x, y, .3, r0 * 1.1, .02, "VN_GOLD", 24, 5)
        detail.ring(m, x, y, 3.35, r0 * .99, .018, "VN_GOLD", 24, 5)


def arcade_hulls(back, a, b):
    """Its column and what lies behind the shopfront; the walk between them stays free (a measured shape would close it)."""
    box = lambda x0, x1, y0, y1, z1: [round(c, 2) for z in (0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)) for c in (x, y, z)]
    return [box(-3.45, -2.55, .1, 1.0, 5.3), box(a, b, back - .1, back + 3.2, 5.9)]


def arcade_turn(m, r, back, s):
    """The bay where the walk goes round a corner of the block (s: -1 the corner is at its left end): only the half away from it has a shop,
    its corner pier faces both streets."""
    at = lambda a, b: (min(s * a, s * b), max(s * a, s * b))  # a and b count from the bay's middle towards the corner
    far = -3.0
    lo, hi = at(-.02, far)
    m.hulls = arcade_hulls(back, lo, hi)
    m.box(lo, hi, back - .02, back + .2, 4.9, 5.7, "FINISH")
    a, b = at(-.02, -.5)
    detail.bevel_box(m, a, b, back - .1, back + .42, 0, 5.62, "FINISH", .03)
    detail.bevel_box(m, a - .05, b + .05, back - .16, back + .48, 0, .5, "VN_BONE", .025)
    m.box(a - .02, b + .02, back - .12, back + .44, 4.86, 4.92, "VN_GOLD")
    a, b = at(-2.72, far)
    m.box(a, b, back - .06, back + .25, 0, 4.9, "FINISH")
    a, b = at(-.5, -2.72)
    detail.bevel_box(m, a, b, back - .12, back + .2, 0, .55, "VN_BONE", .02)
    n = 10 if detail.LOD < 2 else 2
    m.grid(lambda u, v: (a + (b - a) * u, back - .02 - .03 * math.sin(math.pi * u), .57 + 3.5 * v), n, 1, "VN_ROOFGLASS")
    for z in (.56, 3.1, 4.06):
        m.box(a, b, back - .07, back + .03, z, z + .06, "BRONZE")
    for x in (a, (a + b) / 2 - .03, b - .06):
        m.box(x, x + .06, back - .07, back + .03, .56, 4.1, "BRONZE", skip="+z-z")
    panel(m, a, b, 4.1, 4.88, back - .06, "VN_NAVY", False, .0, .08)
    detail.sweep(m, [(a + .1, 4.2), (b - .1, 4.2), (b - .1, 4.78), (a + .1, 4.78)], [(0, 0), (.02, .03), (.05, .03), (.06, 0)], back - .14, "VN_GOLD")
    # The window's own small room.
    m.box(a, b, back + .2, back + 1.7, .5, .55, "DARKWOOD")
    m.box(a, b, back + 1.7, back + 1.76, .5, 4.9, "INTERIOR")
    m.box(a, a + .04, back + .2, back + 1.7, .55, 4.9, "INTERIOR")
    m.box(b - .04, b, back + .2, back + 1.7, .55, 4.9, "INTERIOR")
    m.box(a, b, back + .2, back + 1.7, 4.2, 4.26, "INTERIOR")
    pal = [(.5, .12, .08), (.6, .42, .16), (.14, .26, .2), (.62, .58, .48), (.7, .66, .58)]
    x = a + .3
    while x < b - .25:
        h = r.uniform(.4, 1.3)
        m.tube([(x, back + .9, .55), (x, back + .9, .55 + h * .3), (x, back + .9, .55 + h * .8), (x, back + .9, .55 + h)], [.13, .18, .11, .06], "GOODS", 12, r.choice(pal))
        x += r.uniform(.35, .6)
    for x in (a + .6, b - .6):
        m.tube([(x, back + .8, 4.2), (x, back + .8, 3.5)], .008, "CABLE", 4)
        detail.shade(m, x, back + .8, 3.3, .18, .16, "BRONZE")
        detail.bulb(m, x, back + .8, 3.38, .045, .11, 12)
    return m


def arcade_open(m, back):
    """A shop's front one can walk through: panes either side, two bronze leaves slid behind them, a sign board, a brass sill."""
    for a, b in ((-3, -2.72), (2.72, 3)):
        m.box(a, b, back - .06, back + .25, 0, 4.9, "FINISH")
    panel(m, -2.72, 2.72, 4.1, 4.88, back - .06, "VN_NAVY", False, .0, .08)
    m.box(-2.72, 2.72, back - .02, back + .22, 4.1, 4.9, "WOOD", (.45, .36, .32), skip="-y")
    detail.sweep(m, [(-2.6, 4.2), (2.6, 4.2), (2.6, 4.78), (-2.6, 4.78)], [(0, 0), (.02, .03), (.05, .03), (.06, 0)], back - .14, "VN_GOLD")
    n = 10 if detail.LOD < 2 else 2
    for a, b in ((-2.72, -1.2), (1.2, 2.72)):
        detail.bevel_box(m, a, b, back - .12, back + .2, 0, .55, "VN_BONE", .02)
        m.grid(lambda u, v: (a + (b - a) * u, back - .02 - .03 * math.sin(math.pi * u), .57 + 3.5 * v), n, 1, "VN_ROOFGLASS")
        for z in (.56, 3.1, 4.05):
            m.box(a, b, back - .07, back + .03, z, z + .06, "BRONZE")
        for x in (a, b - .06):
            m.box(x, x + .06, back - .07, back + .03, .56, 4.1, "BRONZE", skip="+z-z")
        s = -1 if a < 0 else 1  # the leaf, mostly behind its pane
        p, q = sorted((s * 1.12, s * 2.3))
        m.box(p, q, back + .1, back + .112, .6, 3.04, "VN_ROOFGLASS")
        for x in (p, q - .06):
            m.box(x, x + .06, back + .08, back + .13, .56, 3.1, "BRONZE", skip="+z-z")
        x = s * 1.15
        m.tube([(x, back + .08, .95), (x, back + .03, 1.0), (x, back + .03, 1.75), (x, back + .08, 1.8)], .016, "RAILBRASS", 8)
    m.box(-1.2, 1.2, back - .04, back + .16, 3.1, 3.2, "BRONZE")
    m.box(-1.2, 1.2, back, back + .02, 3.2, 4.1, "VN_ROOFGLASS")
    m.box(-3, 3, back, back + .27, -.02, .022, "VN_BONE")
    m.box(-1.2, 1.2, back - .02, back + .2, .02, .028, "RAILBRASS", skip="-z")
    box = lambda x0, x1, y0, y1, z1: [round(c, 2) for z in (0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)) for c in (x, y, z)]
    m.hulls = [box(-3.45, -2.55, .1, 1.0, 5.3), box(-3, -1.12, back - .12, back + .22, 5.9), box(1.12, 3, back - .12, back + .22, 5.9)]
    return m


def arcade(kind):
    """Six metres of covered walk with what lies behind it: a shop, a glazed lobby, a cafe, a counting house's blind wall."""
    r = random.Random(420 + ("shop", "lobby", "cafe", "wall", "shop2", "turn0", "turn1", "open").index(kind))
    m = Mesh()
    column(m, -3.0, .55)
    # The front beam: two steps, a gold line, a rolled soffit edge; behind it a coffered ceiling with lamps.
    run(m, -3, 3, [(1.1, 6.0), (-.1, 6.0), (-.14, 5.96), (-.14, 5.7), (-.06, 5.66), (-.06, 5.42), (-.02, 5.36), (1.1, 5.36)], "FINISH", False)
    m.box(-3, 3, -.155, -.135, 5.68, 5.72, "VN_GOLD", skip="+y")
    q = .004 if kind == "turn1" else 0  # two bays cross at a corner: never two faces in one plane
    m.box(-3, 3, 1.0, 3.2, 5.62 - q, 5.7 + q, "FINISH")
    for x in (-2.0, 0.0, 2.0):
        if detail.LOD < 3:
            m.box(x - .09, x + .09, 1.0, 3.1, 5.42, 5.62, "FINISH", skip="+z")
    m.box(-3, 3, 1.9, 2.1, 5.45, 5.62, "FINISH", skip="+z")
    for x in (-1.0, 1.0):
        detail.turned(m, x, 1.5, 5.62, [(.17, 0), (.17, -.05), (.14, -.07), (0, -.075)], "LAMPGLASS", 16)
        if detail.LOD < 2:
            detail.ring(m, x, 1.5, 5.57, .18, .018, "VN_DARKM", 18, 5)
    m.box(-3, 3, .0, 3.05, -.02, .015 + q, "VN_TREAD")
    m.box(-3, 3, .0, .3, .01, .024 + q, "VN_DARKM")
    back = 3.05
    if kind.startswith("turn"):
        return arcade_turn(m, r, back, -1 if kind == "turn0" else 1)
    m.hulls = arcade_hulls(back, -3, 3)
    m.box(-3, 3, back - .02, back + .2, 4.9, 5.7, "FINISH")
    if kind == "open":  # the same front, its doors slid back; the room behind it is the rule's (docs/design/city-rooms.md)
        return arcade_open(m, back)
    if kind in ("shop", "shop2", "cafe"):
        # Shopfront: stone stall-riser, bronze frame, big slightly bowed panes, door set back, sign board without letters.
        m.box(-3, -2.72, back - .06, back + .25, 0, 4.9, "FINISH")
        m.box(2.72, 3, back - .06, back + .25, 0, 4.9, "FINISH")
        panel(m, -2.72, 2.72, 4.1, 4.88, back - .06, "DARKWOOD" if kind == "cafe" else "VN_NAVY" if kind == "shop" else "VN_COPPER", False, .0, .08)
        detail.sweep(m, [(-2.6, 4.2), (2.6, 4.2), (2.6, 4.78), (-2.6, 4.78)], [(0, 0), (.02, .03), (.05, .03), (.06, 0)], back - .14, "VN_GOLD")
        panes = ((-2.7, -.55), (.65, 2.7)) if kind != "shop2" else ((-2.7, .9), (.0, .0))
        door = (-.5, .6) if kind != "shop2" else (1.2, 2.5)
        for a, b in panes:
            if b - a < .5:
                continue
            detail.bevel_box(m, a, b, back - .12, back + .2, 0, .55, "VN_BONE", .02)
            nn = 10 if detail.LOD < 2 else 2
            m.grid(lambda u, v: (a + (b - a) * u, back - .02 - .035 * math.sin(math.pi * u), .57 + 3.5 * v), nn, 1, "VN_ROOFGLASS")
            for z in (.56, 3.1, 4.06):
                m.box(a, b, back - .07, back + .03, z, z + .06, "BRONZE")
            for x in (a, (a + b) / 2, b - .06):
                m.box(x, x + .06, back - .07, back + .03, .56, 4.1, "BRONZE", skip="+z-z")
        a, b = door
        m.box(a, b, back + .45, back + .5, 0, 3.05, "VN_ROOFGLASS")
        for x in (a, b - .08):
            m.box(x, x + .08, back - .04, back + .52, 0, 4.1, "BRONZE", skip="+z-z")
        m.box(a, b, back - .04, back + .52, 3.05, 3.15, "BRONZE")
        m.box(a, b, back, back + .04, 3.15, 4.1, "VN_ROOFGLASS")
        m.tube([(a + .16, back + .42, .9), (a + .16, back + .38, .95), (a + .16, back + .38, 1.7), (a + .16, back + .42, 1.75)], .018, "RAILBRASS", 8)
        # The room: floor, walls, goods on stepped tables and shelves, lamps in it.
        deep = back + 3.2
        m.box(-3, 3, back + .2, deep, -.02, .02, "TILEFLOOR")
        m.box(-3, 3, deep, deep + .06, 0, 4.9, "INTERIOR")
        m.box(-3, -2.94, back + .2, deep, 0, 4.9, "INTERIOR")
        m.box(2.94, 3, back + .2, deep, 0, 4.9, "INTERIOR")
        m.box(-3, 3, back + .2, deep, 4.3, 4.36, "INTERIOR")
        pal = [(.5, .12, .08), (.6, .42, .16), (.14, .26, .2), (.12, .2, .34), (.62, .58, .48), (.32, .2, .13), (.7, .66, .58), (.36, .09, .14)]
        for lvl in range(6):
            z = .3 + .55 * lvl
            m.box(-2.7, 2.7, deep - .42, deep, z - .035, z, "DARKWOOD")
            x = -2.65
            while x < 2.55 and detail.LOD < 3:
                w, h = r.uniform(.1, .34), r.uniform(.14, .42)
                if r.random() < .85:
                    detail.bevel_box(m, x, x + w * .9, deep - .36, deep - .05, z, z + h, "GOODS", .01)
                    k = len(m.c)
                    dye = r.choice(pal)
                    for q in range(1, 19):
                        if q <= k and m.m[-q] == m.mats.index("GOODS"):
                            m.c[-q] = dye
                x += w * (1 if detail.LOD == 0 else 1.6)
        for a, b in (panes if kind != "cafe" else ()):
            if b - a > .5:
                detail.bevel_box(m, a + .1, b - .1, back + .3, back + .95, .02, .6, "DARKWOOD", .02)
                x = a + .25
                while x < b - .3:
                    h = r.uniform(.25, .9)
                    m.tube([(x, back + .6, .6), (x, back + .6, .6 + h * .3), (x, back + .6, .6 + h * .8), (x, back + .6, .6 + h)], [.13, .16, .1, .05], "GOODS", 12, r.choice(pal))
                    x += r.uniform(.3, .55)
        if kind == "cafe":
            detail.bevel_box(m, -1.6, 2.6, back + 1.5, back + 2.1, 0, 1.1, "DARKWOOD", .02)
            detail.bevel_box(m, -1.65, 2.65, back + 1.45, back + 2.15, 1.1, 1.16, "VN_BONE", .015)
            for x in (-1.2, -.3, .6, 1.5):
                detail.turned(m, x, back + 1.2, 0, [(.18, 0), (.18, .03), (.03, .06), (.03, .72), (.17, .75), (.17, .8), (0, .81)], "BRONZE", 14)
        for x in (-1.6, 0, 1.6):
            m.tube([(x, back + 1.2, 4.3), (x, back + 1.2, 3.35)], .008, "CABLE", 4)
            detail.shade(m, x, back + 1.2, 3.15, .2, .18, "BRONZE")
            detail.bulb(m, x, back + 1.2, 3.24, .05, .12, 12)
    elif kind == "lobby":
        for i, (a, b) in enumerate(((-2.9, -1.35), (1.35, 2.9))):
            glazing(m, a, b, .1, 4.86, back, 1 + i, 1, "BRONZE", transom=.62)
        m.box(-1.35, -1.2, back - .12, back + .3, 0, 4.9, "FINISH")
        m.box(1.2, 1.35, back - .12, back + .3, 0, 4.9, "FINISH")
        detail.architrave(m, -1.2, 1.2, 0, 3.7, back - .02, "VN_GOLD", .14)
        for s in (-1, 1):  # two leaves of bronze and glass
            a, b = (s * 1.16, s * .03) if s < 0 else (s * .03, s * 1.16)
            m.box(a, b, back + .1, back + .12, .02, 3.6, "VN_ROOFGLASS")
            for z0, z1 in ((.02, .5), (1.0, 1.08), (3.5, 3.62)):
                m.box(a, b, back + .07, back + .15, z0, z1, "BRONZE")
            for x in (a, b - .07):
                m.box(x, x + .07, back + .07, back + .15, .02, 3.62, "BRONZE", skip="+z-z")
            m.tube([(s * .14, back + .04, .8), (s * .14, back - .02, .85), (s * .14, back - .02, 1.9), (s * .14, back + .04, 1.95)], .022, "RAILBRASS", 8)
        m.box(-1.2, 1.2, back + .06, back + .12, 3.7, 4.86, "VN_ROOFGLASS")
        m.box(-3, 3, back + 2.6, back + 2.66, 0, 4.9, "VN_BONE")
        m.box(-3, 3, back + .2, back + 2.6, -.02, .02, "VN_TREAD")
        detail.bevel_box(m, -.9, .9, back + 1.7, back + 2.2, 0, 1.12, "VN_BONE", .03)
        for x in (-.8, .8):
            detail.turned(m, x, back + 1.6, 4.4, [(.0, 0), (.16, .02), (.2, .2), (.16, .38), (.02, .4)], "LAMPGLASS", 14)
        for s in (-1, 1):  # clipped bushes in stone tubs beside the door
            detail.turned(m, s * 1.75, back - .55, 0, [(.26, 0), (.3, .04), (.27, .1), (.36, .5), (.4, .56), (.4, .62), (.34, .62), (.33, .56)], "VN_BONE", 20)
            bush(m, r, s * 1.75, back - .55, .55, .42, .42, 1.2, 420, .13)
    else:
        for k in range(8):
            z = .62 * k
            cuts = [-3.0, -1.8 + .6 * (k % 2), -.0 + .6 * (k % 2), 1.8 + .4 * (k % 2), 3.0]
            for a, b in zip(cuts, cuts[1:]):
                panel(m, a, b, z, z + .62, back, "VN_BONE", False, .014, .09)
        m.box(-3, 3, back - .02, back + .1, 0, 4.95, "VN_DARKM")
        # A stone bench and a bronze wall lamp over it.
        detail.bevel_box(m, -1.6, 1.6, back - .62, back - .12, .36, .5, "VN_BONE", .025)
        for x in (-1.2, 1.2):
            detail.bevel_box(m, x - .14, x + .14, back - .56, back - .14, .02, .36, "VN_BONE", .02)
        for x in (-2.2, 2.2):
            detail.bevel_box(m, x - .07, x + .07, back - .2, back - .08, 2.1, 2.9, "BRONZE", .015)
            detail.turned(m, x, back - .24, 2.2, [(.0, 0), (.07, .02), (.09, .3), (.07, .58), (0, .6)], "LAMPGLASS", 12)
    return m


# ---- edges, roofs, corners ----------------------------------------------------------------------------------------------

def edge(kind):
    """The rim of a roof or terrace: coping, planter, rail; the green goes over it. z = 0 is the terrace's floor."""
    r = random.Random(450 + kind)
    m = Mesh()
    run(m, -3, 3, [(.0, 1.02), (-.2, 1.02), (-.26, .98), (-.26, .86), (-.2, .82), (-.16, .2), (-.3, .1), (-.3, -.24), (-.22, -.3), (.1, -.3)], "FINISH", False)
    if kind == 2:  # a plain edge with a rail behind it
        m.box(-3, 3, 0, .16, -.1, 1.02, "FINISH")
        rail(m, -3, 3, .5, .02, "glass", r)
        return m
    m.box(-3, 3, .95, 1.1, 0, .86, "FINISH")
    m.box(-3, 3, .0, .95, .5, .84, "SOIL", skip="-z")
    for i in range(9):
        x = -3 + 6 * (i + r.uniform(.2, .8)) / 9
        tall = r.uniform(.5, 1.0) if kind == 0 else r.uniform(.8, 2.4)
        bush(m, r, x, .4, .82, .5, .42, tall, 100 + 70 * tall, .22)
    for i in range(22):
        trail(m, r, r.uniform(-3, 3), -.26, 1.02, r.choice((.6, 1.2, 2.2, 4.0)) * r.uniform(.6, 1.2), .15)
    rail(m, -3, 3, 1.2, 0, "bars", r)
    return m


def screen():
    """Slats round the machines on a roof, 3.4 m, on raking posts."""
    m = Mesh()
    n = (24, 12, 5, 2)[detail.LOD]
    for k in range(n):
        z = .3 + 3.0 * k / n
        m.face([(-3, -.02, z), (3, -.02, z), (3, .1, z + 2.2 / n), (-3, .1, z + 2.2 / n)], "VN_GREY")
        m.face([(3, .0, z), (-3, .0, z), (-3, .12, z + 2.2 / n), (3, .12, z + 2.2 / n)], "VN_GREY")
    for x in (-3, -1, 1):
        detail.bevel_box(m, x - .05, x + .05, -.05, .16, 0, 3.4, "VN_DARKM", .01)
        m.tube([(x, .1, 2.6), (x, 1.5, .05)], .035, "VN_DARKM", 6)
    m.box(-3, 3, -.07, .16, 3.36, 3.44, "VN_DARKM")
    return m


def machines(kind):
    """What a tall building breathes with: coolers with fans in cowls, ducts, a tank, pipes on sleepers. About 6 x 4 m."""
    r = random.Random(480 + kind)
    m = Mesh()
    for i, x in enumerate((-1.7, .5) if kind == 0 else (-1.7,)):
        detail.bevel_box(m, x - .95, x + .95, -1.6, 1.2, .3, 2.3, "VN_GREY", .04)
        for q in (-1, 1):
            m.box(x + q * .7 - .08, x + q * .7 + .08, -1.6, 1.2, 0, .3, "VN_DARKM")
        for y in (-.9, .5):
            detail.turned(m, x, y, 2.3, [(.68, 0), (.62, .12), (.6, .42), (.64, .45), (.57, .45), (.56, .1), (0, .08)], "VN_WHITE", 24)
            for k in range(5 if detail.LOD < 2 else 0):
                a = TAU * k / 5 + i
                c, s = math.cos(a), math.sin(a)
                m.face([(x + .1 * c, y + .1 * s, 2.5), (x + .52 * c + .1 * s, y + .52 * s - .1 * c, 2.46), (x + .52 * c - .12 * s, y + .52 * s + .12 * c, 2.58), (x + .1 * c - .05 * s, y + .1 * s + .05 * c, 2.55)], "VN_DARKM")
            if detail.LOD == 0:
                for q in (.2, .36, .5):
                    detail.ring(m, x, y, 2.72, q, .008, "VN_STEEL", 20, 4)
        for k in range((14, 7, 3, 1)[detail.LOD]):
            z = .5 + 1.6 * k / (14, 7, 3, 1)[detail.LOD]
            m.box(x - .85, x + .85, -1.63, -1.59, z, z + .8 / (14, 7, 3, 1)[detail.LOD], "VN_DARKM")
        panel(m, x - .5, x + .5, .5, 1.9, 1.24, "VN_GREY", True)
    if kind == 1:
        detail.turned(m, 1.3, -.2, .5, [(1.0, 0), (1.1, .05), (1.1, 2.2), (1.02, 2.4), (.5, 2.62), (.12, 2.68), (0, 2.68)], "VN_WHITE", 28)
        for k in range(4):
            a = TAU * (k + .5) / 4
            m.box(1.3 + .8 * math.cos(a) - .08, 1.3 + .8 * math.cos(a) + .08, -.2 + .8 * math.sin(a) - .08, -.2 + .8 * math.sin(a) + .08, 0, .55, "VN_DARKM")
        for z in (1.1, 2.1):
            detail.ring(m, 1.3, -.2, z, 1.11, .025, "VN_STEEL", 28, 5)
    # A duct that turns down into the roof, and pipes over sleepers.
    m.tube([(-2.4, 1.6, .9), (1.8, 1.6, .9), (2.3, 1.6, .8), (2.5, 1.6, .4), (2.5, 1.6, 0)], .32, "VN_STEEL", 14)
    for x in (-1.8, -.6, .6, 1.6):
        m.box(x - .03, x + .03, 1.24, 1.96, .02, 1.26, "VN_DARKM")
    for k in range(3):
        m.tube([(-3, -1.95 - .16 * k, .22), (2.6, -1.95 - .16 * k, .22), (2.8, -1.95 - .16 * k, .16), (2.86, -1.95 - .16 * k, 0)], .05, ("VN_COPPER", "VN_GREY", "VN_WHITE")[k], 8)
    for x in (-2.5, -.8, 1.0, 2.3):
        m.box(x - .06, x + .06, -2.36, -1.85, 0, .16, "WOOD")
    return m


def mast():
    """A lattice mast, 22 m: aerials, two dishes, a ladder, a guard lamp."""
    m = Mesh()
    H = 22.0
    w = lambda z: .75 * (1 - z / H) + .12
    legs = [(math.cos(TAU * k / 3), math.sin(TAU * k / 3)) for k in range(3)]
    for c, s in legs:
        m.tube([(c * w(z), s * w(z), z) for z in (0, 6, 12, 18, H)], .055, "VN_WHITE", 6)
    n = (18, 12, 6, 3)[detail.LOD]
    for k in range(n):
        a, b = H * k / n, H * (k + 1) / n
        for i in range(3):
            p, q = legs[i], legs[(i + 1) % 3]
            m.bar((p[0] * w(a), p[1] * w(a), a), (q[0] * w(b), q[1] * w(b), b), .025, "VN_WHITE")
            m.bar((p[0] * w(b), p[1] * w(b), b), (q[0] * w(b), q[1] * w(b), b), .02, "VN_WHITE")
    for z, a in ((9.0, .3), (12.5, 2.4)):
        c, s = math.cos(a), math.sin(a)
        prof = [(0, 0), (.4, .05), (.75, .2), (.95, .38), (.97, .38), (.75, .16), (.4, .0), (0, -.05)]
        nn = (24, 14, 8, 6)[detail.LOD]
        m.grid(lambda u, v: (lambda p: (c * (w(z) + .35 + p[1]) - s * p[0] * math.cos(TAU * u), s * (w(z) + .35 + p[1]) + c * p[0] * math.cos(TAU * u), z + p[0] * math.sin(TAU * u)))(prof[round(v * 7)]), nn, 7, "VN_WHITE")
        m.bar((c * w(z) * .5, s * w(z) * .5, z), (c * (w(z) + .9), s * (w(z) + .9), z), .04, "VN_DARKM")
    for k in range(4):
        a = TAU * k / 4 + .4
        m.tube([(.3 * math.cos(a), .3 * math.sin(a), H - 4 + .8 * k), (.62 * math.cos(a), .62 * math.sin(a), H - 4 + .8 * k), (.62 * math.cos(a), .62 * math.sin(a), H - 1.6 + .8 * k)], .02, "VN_STEEL", 5)
    detail.turned(m, 0, 0, H, [(.1, 0), (.1, .15), (.14, .17), (.14, .42), (.06, .5), (0, .5)], "TAILLAMP", 10)
    return m


def post():
    """A round fluted pier that turns every corner; 3 m high, to be stretched."""
    m = Mesh()
    n = (28, 14, 8, 6)[detail.LOD]
    m.grid(lambda u, v: ((.4 + (.025 if round(u * n) % 2 else 0)) * math.cos(TAU * u), (.4 + (.025 if round(u * n) % 2 else 0)) * math.sin(TAU * u), 3 * v), n, 1, "FINISH")
    return m


# ---- the avenue ---------------------------------------------------------------------------------------------------------

def tree_grate():
    """A cast grate, a stone ring and the earth in it, for a street tree."""
    m = Mesh()
    n = (48, 24, 12, 8)[detail.LOD]
    m.grid(lambda u, v: ((lambda p: (p[0] * math.cos(TAU * u), p[0] * math.sin(TAU * u), p[1]))([(1.32, 0), (1.32, .06), (1.28, .09), (1.12, .09), (1.1, .05), (.32, .05), (.3, .0)][round(v * 6)])), n, 6, "VN_BONE")
    m.grid(lambda u, v: ((.3 + .8 * v) * math.cos(TAU * u), (.3 + .8 * v) * math.sin(TAU * u), .055), n, 1, "SOIL")
    if detail.LOD < 2:
        for k in range(36):
            a = TAU * k / 36
            m.bar((.34 * math.cos(a), .34 * math.sin(a), .07), (1.1 * math.cos(a + .12), 1.1 * math.sin(a + .12), .07), .014, "IRON")
        for q in (.34, .6, .86, 1.1):
            detail.ring(m, 0, 0, .072, q, .016, "IRON", 36, 5)
    return m


def tub(kind):
    """A long stone bed on the pavement with a seat along it; kept, but the tropics get in."""
    r = random.Random(510 + kind)
    m = Mesh()
    L = 1.9
    n = (28, 14, 8, 6)[detail.LOD]

    def shape(prof, mat):
        def at(u, v):
            o, z = prof[round(v * (len(prof) - 1))]
            a = TAU * u
            x = (L - .6) * (1 if math.cos(a) > 0 else -1) + (.6 + o) * math.cos(a)
            return x, (.6 + o) * math.sin(a), z
        m.grid(at, n, len(prof) - 1, mat)
    shape([(-.02, 0), (.0, .02), (-.03, .1), (.06, .5), (.09, .54), (.09, .62), (.06, .66), (-.06, .66), (-.08, .56)], "VN_BONE")
    shape([(-.08, .57), (-.3, .62), (-.6, .64)], "SOIL")
    for k in range(6):
        x = -1.5 + 3.0 * (k + .5) / 6
        tall = r.uniform(.4, 1.3)
        bush(m, r, x, r.uniform(-.12, .12), .6, .42, .4, tall, 170, .21)
    for k in range(14):
        a = r.uniform(0, TAU)
        trail(m, r, (L - .6) * (1 if math.cos(a) > 0 else -1) + .66 * math.cos(a), .66 * math.sin(a) * .98 + .06, .66, r.uniform(.2, .55), .1)
    for y in ([-1.02] if kind == 0 else []):  # slats of hardwood on bronze feet
        for k in range(5):
            detail.bevel_box(m, -1.3, 1.3, y - .14 + .075 * k, y - .08 + .075 * k, .43, .47, "WOOD", .008)
        for x in (-1.0, 0, 1.0):
            m.tube([(x, y - .1, .43), (x, y - .1, .2), (x, y + .02, .02)], .022, "BRONZE", 6)
            m.tube([(x, y + .16, .43), (x, y + .3, .34)], .022, "BRONZE", 6)
    return m


def totem():
    """An info pillar: two sheets of glass over the Concord's broadcast, a cast frame, a speaker and a camera on top."""
    m = Mesh()
    detail.bevel_box(m, -.75, .75, -.28, .28, 0, .16, "VN_BONE", .03)
    for s in (-1, 1):
        detail.bevel_box(m, s * .62 - .06, s * .62 + .06, -.15, .15, .16, 3.3, "VN_DARKM", .02)
        m.box(s * .55 - .012, s * .55 + .012, -.155, .155, .2, 3.2, "VN_GOLD", skip="+z-z")
        k = len(m.uv)
        m.face([(-.55 * s * -1, s * .1, 1.0), (.55 * s * -1, s * .1, 1.0), (.55 * s * -1, s * .1, 3.0), (-.55 * s * -1, s * .1, 3.0)], "VN_SCREEN", uv=[(.0, .0), (.27, .0), (.27, .92), (.0, .92)])
        m.box(-.55, .55, min(s * .02, s * .098), max(s * .02, s * .098), .16, 3.24, "VN_DARKM")
        m.box(-.55, .55, s * .13 - .004, s * .13 + .004, .98, 3.05, "VN_ROOFGLASS")
        panel(m, -.54, .54, .2, .95, s * .12 + (.05 if s > 0 else 0), "VN_GREY", True)
    detail.bevel_box(m, -.72, .72, -.19, .19, 3.24, 3.42, "VN_DARKM", .02)
    detail.turned(m, 0, 0, 3.42, [(.09, 0), (.08, .1), (.12, .14), (.12, .26), (.05, .34), (0, .35)], "VN_WHITE", 14)
    m.tube([(.4, 0, 3.42), (.4, 0, 3.62), (.4, -.12, 3.66)], .018, "VN_STEEL", 6)
    detail.bevel_box(m, .33, .47, -.34, -.1, 3.6, 3.74, "VN_WHITE", .015)
    return m


def shelter():
    """Where one waits for the bus: a curved glass roof on bronze ribs, a bench, a timetable case, the route on a disc."""
    m = Mesh()
    L = 2.6
    arc = [(1.0, .0), (1.02, 1.2), (.98, 1.9), (.8, 2.4), (.45, 2.66), (-.1, 2.74), (-.7, 2.66)]
    for x in (-L, -L / 3, L / 3, L):
        m.tube([(x, y, z) for y, z in arc], [.06, .055, .05, .05, .045, .04, .025], "BRONZE", 8)
        detail.turned(m, x, 1.0, 0, [(.13, 0), (.13, .03), (.08, .05), (.07, .12)], "VN_DARKM", 12)
    for (ya, za), (yb, zb) in zip(arc[1:], arc[2:]):
        m.face([(-L, ya, za), (L, ya, za), (L, yb, zb), (-L, yb, zb)], "VN_ROOFGLASS")
        m.face([(L, ya, za + .012), (-L, ya, za + .012), (-L, yb, zb + .012), (L, yb, zb + .012)], "VN_ROOFGLASS")
    m.tube([(-L - .1, -.72, 2.65), (L + .1, -.72, 2.65)], .04, "BRONZE", 8)
    m.box(-L, L, .98, 1.0, .25, 1.2, "VN_ROOFGLASS")
    for k in range(6):
        detail.bevel_box(m, -2.1, .9, .38 + .075 * k, .44 + .075 * k, .44, .48, "WOOD", .008)
    for x in (-1.9, -.6, .7):
        m.tube([(x, .4, .43), (x, .6, .1), (x, .62, 0)], .025, "BRONZE", 6)
        m.tube([(x, .8, .43), (x, .98, .4)], .025, "BRONZE", 6)
    detail.bevel_box(m, 1.35, 2.3, .9, .97, .9, 2.0, "VN_DARKM", .01)
    m.box(1.4, 2.25, .885, .9, .95, 1.95, "VN_PAPER")
    m.tube([(-L - .5, .0, 0), (-L - .5, .0, 3.0)], .04, "VN_DARKM", 8)
    detail.turned(m, -L - .5, -.05, 2.85, [(.3, 0), (.3, .05), (.27, .06), (.25, .05), (0, .05)], "VN_NAVY", 24, "y")
    detail.turned(m, -L - .5, -.105, 2.85, [(.2, 0), (.2, .008), (.15, .008), (.15, 0)], "VN_GOLD", 24, "y")
    detail.turned(m, 0, -.1, 2.6, [(.09, 0), (.08, -.05), (0, -.06)], "LAMPGLASS", 12)
    return m


def bollard():
    m = Mesh()
    detail.turned(m, 0, 0, 0, [(.13, 0), (.13, .04), (.1, .07), (.09, .7), (.11, .73), (.11, .78), (.09, .8)], "IRON", 16)
    detail.turned(m, 0, 0, .8, [(.085, 0), (.085, .09), (.08, .1)], "LAMPGLASS", 16)
    detail.turned(m, 0, 0, .9, [(.12, 0), (.12, .03), (.06, .08), (0, .09)], "IRON", 16)
    detail.turned(m, 0, 0, .72, [(.1, -.4), (.105, -.4), (.105, -.36), (.1, -.36)], "VN_GOLD", 16)
    return m


def lamp():
    """The core's lamp: a pale fluted mast with two swept arms, a gold collar and frosted bowls."""
    m = Mesh()
    H = 8.4
    detail.turned(m, 0, 0, 0, [(.3, 0), (.3, .05), (.25, .1), (.2, .16), (.17, .5), (.15, 1.1), (.17, 1.14), (.17, 1.2), (.13, 1.26)], "VN_BONE", 24)
    n = (24, 12, 6, 5)[detail.LOD]
    m.grid(lambda u, v: ((.125 - .055 * v) * (1.05 if round(u * n) % 2 else .97) * math.cos(TAU * u), (.125 - .055 * v) * (1.05 if round(u * n) % 2 else .97) * math.sin(TAU * u), 1.26 + (H - 1.26) * v), n, 4, "VN_WHITE")
    for z in (1.24, 5.6, H - .1):
        detail.turned(m, 0, 0, z, [(.12, 0), (.15, .02), (.15, .07), (.1, .1)], "VN_GOLD", 18)
    detail.turned(m, 0, 0, H, [(.08, 0), (.1, .06), (.05, .2), (.015, .7), (0, .72)], "VN_GOLD", 14)
    for s, reach, z in ((-1, 1.9, H - .35), (1, 1.1, 5.4)):
        pts = [(0, s * reach * t, z + .75 * math.sin(t * math.pi * .62) - .1 * t) for t in [k / 14 for k in range(15)]]
        m.tube(pts, [.055 - .03 * k / 14 for k in range(15)], "VN_WHITE", 10)
        _, y, h = pts[-1]
        detail.turned(m, 0, y, h - .22, [(.05, .26), (.07, .22), (.2, .14), (.27, .05), (.28, .0), (.25, .0)][::-1], "VN_WHITE", 22)
        detail.turned(m, 0, y, h - .22, [(.0, -.13), (.12, -.115), (.2, -.07), (.24, .0)], "LAMPGLASS", 20)
    if detail.LOD < 2:
        detail.bevel_box(m, -.06, .06, -.2, -.17, .3, .7, "VN_DARKM", .01)
        m.tube([(.0, 0, 4.2), (.85, 0, 4.2)], .018, "VN_GOLD", 6)
        m.tube([(.0, 0, 2.7), (.85, 0, 2.7)], .018, "VN_GOLD", 6)
    return m


def street_banner():
    """Deep red cloth between a lamp's two arms, hem weighted, a little wind in it; the order's star in the middle."""
    m = Mesh()
    at = lambda u, v: (.12 + .7 * u, .05 * math.sin(5 * v + 2 * u) * v + .02 * math.sin(14 * u), 4.18 - 1.46 * v)
    k = (18, 9, 4, 2)[detail.LOD]
    m.grid(at, k, 2 * k, "VN_CRIMSON")
    m.grid(lambda u, v: (lambda p: (p[0], p[1] + .006, p[2]))(at(1 - u, v)), k, 2 * k, "VN_CRIMSON")
    for u0, u1 in ((.04, .08), (.92, .96)):
        for s in (-.004, .01):
            m.grid(lambda u, v: (lambda p: (p[0], p[1] + s, p[2]))(at(u0 + (u1 - u0) * (u if s < 0 else 1 - u), .02 + .96 * v)), 1, 2 * k, "VN_GOLD")
    n = 16
    for s in (-1, 1):  # orbit and star
        for r0, r1, tilt in ((.2, .225, 0), (.13, .15, .5)):
            m.grid(lambda u, v: (lambda a, q: (lambda p: (p[0], p[1] + (-.007 if s > 0 else .013), p[2]))(at(.5 + q * math.cos(a) * s / .7, .46 + q * math.sin(a) * (1 - tilt * .5) / 1.46)))(TAU * u, r0 + (r1 - r0) * v), n, 1, "VN_GOLD")
        m.grid(lambda u, v: (lambda a, q: (lambda p: (p[0], p[1] + (-.008 if s > 0 else .014), p[2]))(at(.5 + q * math.cos(a) * s / .7, .46 + q * math.sin(a) / 1.46)))(TAU * u, (.1 if round(u * 16) % 4 == 0 else .03) * (1 - v)), n, 1, "VN_GOLD")
    m.tube([(.12, .0, 2.71), (.82, .0, 2.71)], .02, "VN_GOLD", 6)
    return m


def kiosk():
    """A round paper and flower stall, 3 m across, with a copper roof, a counter and its wares out."""
    r = random.Random(530)
    m = Mesh()
    n = (32, 16, 8, 6)[detail.LOD]
    ring = lambda prof, mat: m.grid(lambda u, v: (lambda p: (p[0] * math.cos(TAU * u), p[0] * math.sin(TAU * u), p[1]))(prof[round(v * (len(prof) - 1))]), n, len(prof) - 1, mat)
    ring([(1.36, 0), (1.36, .12), (1.3, .14), (1.3, .9), (1.42, .94), (1.42, 1.0), (1.2, 1.0)], "DARKWOOD")
    ring([(1.2, 1.0), (1.18, .9), (1.18, .05), (0, .05)], "INTERIOR")
    ring([(2.0, 2.58), (2.02, 2.66), (1.85, 2.78), (1.3, 3.05), (.7, 3.5), (.32, 4.0), (.2, 4.1), (.2, 4.35), (.27, 4.4), (.1, 4.62), (0, 5.0)], "VN_COPPER")
    ring([(0, 2.7), (1.9, 2.62), (2.0, 2.58)], "DARKWOOD")
    for k in range(8):
        a = TAU * (k + .5) / 8
        c, s = math.cos(a), math.sin(a)
        m.tube([(1.28 * c, 1.28 * s, .9), (1.28 * c, 1.28 * s, 2.2), (1.5 * c, 1.5 * s, 2.55), (1.8 * c, 1.8 * s, 2.64)], .035, "BRONZE", 8)
        m.tube([(1.99 * c, 1.99 * s, 2.67), (1.32 * c, 1.32 * s, 3.06), (.72 * c, .72 * s, 3.52), (.34 * c, .34 * s, 4.02)], .025, "VN_COPPER", 6)
    detail.turned(m, 0, 0, 2.3, [(0, 0), (.16, .05), (.2, .2), (.12, .36), (0, .38)], "LAMPGLASS", 16)
    pal = [(.6, .1, .08), (.75, .5, .1), (.65, .3, .4), (.7, .66, .56), (.2, .3, .45), (.8, .35, .12)]
    for k in range(share(46)):
        a = r.uniform(0, TAU)
        q = r.uniform(1.5, 1.8)
        x, y = q * math.cos(a), q * math.sin(a)
        if not k % 3:
            m.tube([(x, y, 0), (x, y, .32)], [.12, .15], "VN_STEEL", 10)
            bush(m, r, x, y, .3, .16, .16, .4, 40, .13)
            for _ in range(10):
                g = r.uniform(0, TAU)
                m.ball(x + .15 * math.cos(g), y + .15 * math.sin(g), r.uniform(.5, .78), .035, .035, .03, "GOODS", 7, 4, r.choice(pal))
        else:
            q = r.uniform(1.0, 1.32)
            x, y = q * math.cos(a), q * math.sin(a)
            m.box(x - .12, x + .12, y - .09, y + .09, 1.0, 1.0 + r.uniform(.03, .16), "GOODS", r.choice(pal))
    return m


# ---- the maglev ---------------------------------------------------------------------------------------------------------

def mag_track():
    """8 m of the elevated line's beam: a slim box girder, guide rails with coils, a cable tray, a walkway with a rail. z = 0 is its top."""
    m = Mesh()
    L = 4.0
    run(m, -L, L, [(1.45, .0), (-1.45, .0), (-1.5, -.06), (-1.5, -.3), (-1.2, -.5), (-.62, -1.55), (-.5, -1.62), (.5, -1.62), (.62, -1.55), (1.2, -.5), (1.5, -.3), (1.5, -.06), (1.45, 0)], "VN_BONE", True)
    for s in (-1, 1):
        detail.bevel_box(m, -L, L, s * .98 - .16, s * .98 + .16, 0, .34, "VN_WHITE", .02)
        m.box(-L, L, s * .98 - .05, s * .98 + .05, .34, .38, "VN_RAIL")
        n = (20, 10, 4, 2)[detail.LOD]
        for k in range(n):
            x = -L + 2 * L * (k + .5) / n
            m.box(x - 2.6 / n, x + 2.6 / n, s * .98 - s * .16 - .03, s * .98 - s * .16 + .03, .08, .28, "VN_COPPER")
        m.tube([(-L, s * 1.42, -.42), (L, s * 1.42, -.42)], .05, "CABLE", 6)
    m.box(-L, L, -.5, .5, 0, .03, "VN_DARKM")
    for x in (-L + .02,):
        run(m, x, x + .06, [(1.52, .02), (-1.52, .02), (-1.54, -.32), (-1.22, -.54), (-.64, -1.6), (.64, -1.6), (1.22, -.54), (1.54, -.32), (1.52, .02)], "VN_DARKM", True)
    return m


def cast_pier(m, prof, lifts, mat="VN_BONE", soft=3, wide=.09):
    """Concrete cast in lifts, with a joint between two of them, a shallow groove down each face and the holes of the ties. prof: (height,
    half depth, half width) from the street up; from row `soft` on it swings from one to the next. Returns half(z)."""
    def half(z):
        k = next(i for i in range(1, len(prof)) if z <= prof[i][0] + 1e-9)
        (z0, a0, b0), (z1, a1, b1) = prof[k - 1], prof[k]
        t = (z - z0) / (z1 - z0)
        t = t * t * (3 - 2 * t) if k > soft else t
        return a0 + (a1 - a0) * t, b0 + (b1 - b0) * t
    arc = (4, 2, 1, 1)[detail.LOD]

    def plan(z, off=0.0):
        """Flat faces with a shallow groove down the middle, round corners: the points of one level, all the way round."""
        a, b = half(z)
        a, b, r = a - off, b - off, .13
        out = []
        for sx, sy, g0 in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
            for q in range(arc + 1):
                g = math.radians(g0 + 90 * q / arc)
                out.append((sx * (a - r) + r * math.cos(g), sy * (b - r) + r * math.sin(g)))
            if detail.LOD < 2:  # the groove on the face that comes next
                (px, py) = ((0, sy * b) if g0 in (0, 180) else (sx * a, 0))
                tx, ty = (-sx, 0) if g0 in (0, 180) else (0, -sy)
                nx, ny = (0, -sy) if g0 in (0, 180) else (-sx, 0)
                w = wide
                out += [(px - tx * (w + .02), py - ty * (w + .02)), (px - tx * w + nx * .025, py - ty * w + ny * .025), (px + tx * w + nx * .025, py + ty * w + ny * .025),
                        (px + tx * (w + .02), py + ty * (w + .02))]
        return out

    def skin(z0, z1, o0=0.0, o1=0.0):
        lo, hi = plan(z0, o0), plan(z1, o1)
        n = len(lo)
        for k in range(n):
            q = (k + 1) % n
            m.face([(*lo[k], z0), (*lo[q], z0), (*hi[q], z1), (*hi[k], z1)], mat)
    step = (.25, .5, 1.5, 3.0)[detail.LOD]  # short rows: the weather is told by the corners of the faces
    for a, b in zip(lifts, lifts[1:]):
        rows = max(1, round((b - a - .04) / step))
        zs = [a + .02 + (b - a - .04) * k / rows for k in range(rows + 1)]
        for z0, z1 in zip(zs, zs[1:]):
            skin(z0, z1)
        if detail.LOD < 2 and b < lifts[-1]:  # the joint, 2 cm deep
            skin(b - .02, b - .012, 0, .02)
            skin(b - .012, b + .012, .02, .02)
            skin(b + .012, b + .02, .02, 0)
        elif b < lifts[-1]:
            skin(b - .02, b + .02)
    skin(lifts[-1] - .02, lifts[-1])
    top = plan(lifts[-1])
    m.face([(*q, lifts[-1]) for q in top], mat)
    skin(lifts[0] - .06, lifts[0] + .02)
    if detail.LOD < 2:
        for a, b in zip(lifts, lifts[1:]):  # tie holes, four to a lift on the broad faces
            for z in (a + .35, b - .35):
                for s in (-1, 1):
                    for y in (-.36, .36):
                        x = half(z)[0]
                        m.tube([(s * (x - .02), y, z), (s * (x + .003), y, z)], .028, "VN_DARKM", 10)
    return half


def mag_pier():
    """A pier for it, one piece from the street to the beam, 10 m high to be stretched: a slim blade that opens into a fork, with a
    cable duct and rungs."""
    m = Mesh()
    half = cast_pier(m, [(0, .56, .70), (.3, .56, .70), (5.6, .48, .60), (7.4, .48, .70), (8.8, .50, 1.04), (9.6, .54, 1.48), (10, .56, 1.54)], [.42, 1.9, 3.4, 4.9, 6.4, 7.9, 10.0])
    detail.bevel_box(m, -.80, .80, -.98, .98, 0, .36, "VN_GREY", .05)
    if detail.LOD < 2:
        for x in (-.66, .66):  # the foot is bolted down
            for y in (-.84, .84):
                m.tube([(x, y, .35), (x, y, .43)], .03, "VN_STEEL", 6)
                m.box(x - .06, x + .06, y - .06, y + .06, .355, .372, "VN_STEEL")
        duct = [(.2, -half(z)[1] - .07, z) for z in (.36, 2.0, 4.0, 5.6, 7.4, 8.1, 8.8, 9.6)]
        m.tube(duct, .05, "VN_GREY", 10)
        for z in (1.0, 2.6, 4.2, 5.8, 7.1):
            y = half(z)[1]
            detail.bevel_box(m, .12, .28, -y - .13, -y + .01, z - .03, z + .03, "VN_STEEL", .01)
        detail.bevel_box(m, .06, .34, -half(1.5)[1] - .16, -half(1.5)[1] + .02, 1.35, 1.75, "VN_GREY", .015)
        for k in range(17):  # rungs, from where a child can't reach
            z = 2.9 + .3 * k
            y = half(z)[1]
            m.tube([(-.38, -y + .02, z), (-.38, -y - .12, z), (-.06 - .02, -y - .12, z), (-.08, -y + .02, z)], .013, "VN_STEEL", 6)
    return m


def road_pier():
    """What carries the raised road: a broad shaft that opens into a hammer head, 10 m high to be stretched, 6 m across at the top. Its head
    lies along x. A drain comes down one face, a box for the lamps, old bills on the shaft, a rail round the foot against wheels."""
    m = Mesh()
    turned = Mesh()
    half = cast_pier(turned, [(0, .68, 1.2), (.3, .68, 1.2), (6.2, .66, 1.16), (7.2, .7, 1.3), (8.5, .86, 2.5), (9.2, .92, 2.9), (9.6, .92, 2.9)], [.62, 2.0, 3.5, 5.0, 6.5, 8.6, 9.6], "VN_BONE", 2, .14)
    m.add(turned, lambda x, y, z: (y, -x, z))
    detail.bevel_box(m, -1.5, 1.5, -1.0, 1.0, 0, .57, "VN_GREY", .06)
    for x in (-2.2, -.75, .75, 2.2):  # the beds the girders lie on
        detail.bevel_box(m, x - .32, x + .32, -.5, .5, 9.58, 9.84, "VN_GREY", .03)
        m.box(x - .26, x + .26, -.4, .4, 9.84, 9.93, "AV_TYRE")
        detail.bevel_box(m, x - .3, x + .3, -.44, .44, 9.93, 10.0, "VN_STEEL", .01)
    r = random.Random(71)
    if detail.LOD < 2:
        m.tube([(.72, -.42, 9.7), (.72, -1.02, 9.55), (.72, -1.02, 8.5), (.72, -half(7.0)[0] - .1, 7.1), (.72, -half(4.0)[0] - .1, 4.0), (.72, -half(1.0)[0] - .1, .9), (.72, -1.1, .72), (.72, -1.16, .3)], .075, "VN_STEEL", 12)
        for z in (1.4, 3.0, 4.6, 6.2):
            y = half(z)[0]
            detail.bevel_box(m, .6, .84, -y - .19, -y + .01, z - .035, z + .035, "VN_DARKM", .01)
        y = half(1.6)[0]
        detail.bevel_box(m, -.86, -.4, -y - .2, -y + .01, 1.25, 1.95, "VN_GREY", .02)
        detail.bevel_box(m, -.82, -.44, -y - .222, -y - .19, 1.3, 1.9, "VN_STEEL", .006)
        m.box(-.5, -.47, -y - .24, -y - .2, 1.55, 1.65, "VN_DARKM")
        m.tube([(-.63, -y - .09, 1.94), (-.63, -half(6.0)[0] - .05, 6.0), (-.63, -half(7.2)[0] - .06, 7.2)], .03, "VN_DARKM", 8)
        for s in (-1, 1)[:2 if detail.LOD < 1 else 0]:  # bills, one over the other
            for k in range(7):
                x, z = r.uniform(-.85, .7), r.uniform(1.0, 2.1)
                w, h, a = r.uniform(.2, .3), r.uniform(.3, .42), r.uniform(-.06, .06)
                if s < 0 and x < -.1:
                    continue
                c = r.choice(((1, .95, .85), (.9, .5, .35), (.55, .75, .8), (.95, .85, .5), (.8, .8, .8)))
                q = [(x + dx * math.cos(a) - dz * math.sin(a), z + dz * math.cos(a) + dx * math.sin(a)) for dx, dz in ((-w / 2, 0), (w / 2, 0), (w / 2, h), (-w / 2, h))]
                p = [(px, s * (half(pz)[0] + .003 + .0025 * k), pz) for px, pz in q if abs(px) < 1.0]
                if len(p) == 4 and all(abs(px) > .19 for px, _ in q) and q[0][0] * q[1][0] > 0:
                    m.face(p if s < 0 else p[::-1], "VN_PAPER", c)
    for s in (-1, 1):  # bent tube, let into the ground
        n = 3 if detail.LOD < 2 else 1
        for z in (.45, .85)[:n]:
            m.tube([(-1.75, s * 1.3, z), (1.75, s * 1.3, z)], .035, "VN_STEEL", 8)
        for x in (-1.75, 0, 1.75):
            m.tube([(x, s * 1.3, 0), (x, s * 1.3, .9)], .045, "VN_STEEL", 10)
            m.tube([(x, s * 1.3, 0), (x, s * 1.3, .03)], .1, "VN_DARKM", 10)
    return m


def mag_platform():
    """8 m of the elevated line's platform, 6 m deep, its edge to the front. z = 0 is where one stands; a blade pier under it reaches the street."""
    r = random.Random(77)
    m = Mesh()
    L = 4.0
    run(m, -L, L, [(3.0, 0), (-2.86, 0), (-3.0, -.03), (-3.0, -.2), (-2.8, -.34), (-1.2, -.62), (1.2, -.62), (2.8, -.34), (3.0, -.2), (3.0, 0)], "VN_BONE", True)
    m.box(-L, L, -2.2, 2.7, 0, .012, "VN_TREAD", skip="-z")
    m.box(-L, L, -2.98, -2.72, 0, .014, "VN_WHITE", skip="-z")
    for k in range((40, 20, 8, 0)[detail.LOD]):  # studs a blind foot finds
        x = -L + 8.0 * (k + .5) / (40, 20, 8, 1)[detail.LOD]
        for y in (-2.62, -2.5, -2.38):
            m.box(x - .05, x + .05, y - .035, y + .035, 0, .02, "VN_GOLD", skip="-z")
    for x in (-3, -1, 1, 3):
        run(m, x - .11, x + .11, [(2.86, -.3), (-2.86, -.3), (-1.2, -.86), (1.2, -.86), (2.86, -.3)], "VN_BONE", True)
    for y in (-2.4, 2.4):
        m.tube([(-L, y, -.5), (L, y, -.5)], .05, "VN_GREY", 8)
    n = (24, 14, 8, 6)[detail.LOD]
    bend = lambda q, e: math.copysign(abs(q) ** e, q)
    prof = [(-9.7, .62, .9), (-9.2, .62, .9), (-9.15, .5, .78), (-6, .42, .6), (-2.4, .42, .75), (-1.3, .5, 1.3), (-.8, .56, 1.7)]
    m.grid(lambda u, v: (prof[round(v * 6)][1] * bend(math.cos(TAU * u), .6), prof[round(v * 6)][2] * bend(math.sin(TAU * u), .6), prof[round(v * 6)][0]), n, 6, "VN_BONE")
    # the back: a parapet of glass between bronze posts, planted trough behind
    detail.bevel_box(m, -L, L, 2.72, 3.0, 0, .42, "VN_BONE", .02)
    for x in (-3.9, -2, 0, 2, 3.9):
        detail.bevel_box(m, x - .03, x + .03, 2.8, 2.88, .42, 1.3, "BRONZE", .006)
    m.box(-L, L, 2.835, 2.85, .46, 1.22, "VN_ROOFGLASS")
    m.tube([(-L, 2.84, 1.3), (L, 2.84, 1.3)], .035, "BRONZE", 8)
    # a bench, a bin, a case with the timetable
    for k in range(6):
        detail.bevel_box(m, -2.6, .1, 1.5 + .078 * k, 1.566 + .078 * k, .44, .48, "WOOD", .008)
    for k in range(3):
        detail.bevel_box(m, -2.6, .1, 1.99 + .02 * k, 2.02 + .02 * k, .6 + .12 * k, .69 + .12 * k, "WOOD", .008)
    for x in (-2.4, -1.25, -.1):
        m.tube([(x, 1.55, 0), (x, 1.62, .42), (x, 1.96, .42), (x, 2.05, .95)], .026, "BRONZE", 6)
    detail.turned(m, 1.0, 2.1, 0, [(.2, 0), (.2, .04), (.17, .06), (.17, .82), (.2, .85), (.2, .93), (.12, .95)], "VN_DARKM", 18)
    detail.bevel_box(m, 1.7, 2.9, 2.2, 2.32, .5, 2.05, "VN_DARKM", .015)
    m.box(1.78, 2.82, 2.185, 2.2, .6, 1.95, "VN_PAPER")
    for x in (1.78, 2.82):
        m.tube([(x, 2.26, 0), (x, 2.26, .5)], .035, "BRONZE", 8)
    return m


def mag_canopy():
    """The roof over it: two bronze trees a piece, a wing of white ribs and glass that lifts towards the train, lamps along its spine."""
    m = Mesh()
    L = 4.0
    wing = [(-3.9, 4.75), (-3.0, 4.5), (-1.6, 4.2), (0, 4.02), (1.2, 4.0), (2.4, 4.1), (3.2, 4.26)]
    for x in (-2, 2):
        detail.turned(m, x, 1.05, 0, [(.24, 0), (.24, .05), (.17, .1), (.15, .16), (.13, .6), (.105, 2.4), (.12, 2.9)], "VN_DARKM", 16)
        detail.turned(m, x, 1.05, 2.3, [(.135, 0), (.15, .03), (.15, .09), (.135, .12)], "VN_GOLD", 16)
        for dx, y in ((-1.2, -1.6), (1.2, -1.6), (-1.0, 2.4), (1.0, 2.4)):
            z = 4.2 if y < 0 else 4.1
            m.tube([(x, 1.05, 2.7), (x + dx * .25, 1.05 + (y - 1.05) * .2, 3.35), (x + dx, y, z - .06)], [.085, .065, .035], "BRONZE", 10)
    n = (8, 8, 4, 2)[detail.LOD]
    for k in range(n + 1):
        x = -L + 8.0 * k / n
        run(m, x - .035, x + .035, [(y, z) for y, z in wing] + [(y, z + .13) for y, z in reversed(wing)] + [wing[0]], "VN_WHITE", True)
    for (ya, za), (yb, zb) in zip(wing, wing[1:]):
        mat = "VN_WHITE" if ya == 0 else "VN_ROOFGLASS"
        m.face([(-L, ya, za + .1), (L, ya, za + .1), (L, yb, zb + .1), (-L, yb, zb + .1)], mat)
        m.face([(L, ya, za + .085), (-L, ya, za + .085), (-L, yb, zb + .085), (L, yb, zb + .085)], mat)
    for y, z in (wing[0], wing[-1]):
        m.tube([(-L, y, z + .07), (L, y, z + .07)], .075, "VN_WHITE", 10)
    run(m, -L, L, [(.3, 3.98), (.3, 3.86), (.45, 3.8), (.75, 3.8), (.9, 3.86), (.9, 3.98)], "BRONZE")
    for k in range((6, 6, 3, 2)[detail.LOD]):
        x = -L + 8.0 * (k + .5) / (6, 6, 3, 2)[detail.LOD]
        m.box(x - .3, x + .3, .5, .7, 3.785, 3.8, "LAMPGLASS")
    detail.bevel_box(m, -.9, .9, -.62, -.5, 2.95, 3.4, "VN_NAVY", .015)  # which train, where to
    m.box(-.82, .82, -.632, -.62, 3.02, 3.33, "VN_PAPER")
    for x in (-.75, .75):
        m.tube([(x, -.56, 3.4), (x, -.56, 4.1)], .014, "VN_DARKM", 6)
    return m


def mag_car(nose):
    """8 m of the train on it: a white shell with a dark band of windows and a gold line, skirts over the guide rails. z = 0 is the beam's top; `nose`: the end car."""
    m = Mesh()
    L = 4.0
    sec = [(-1.5, .12), (-1.6, .5), (-1.62, 1.2), (-1.6, 1.62), (-1.52, 2.62), (-1.36, 3.05), (-.95, 3.34), (0, 3.44), (.95, 3.34), (1.36, 3.05), (1.52, 2.62), (1.6, 1.62), (1.62, 1.2), (1.6, .5), (1.5, .12), (-1.5, .12)]
    n = (24, 14, 8, 5)[detail.LOD] if nose else 1

    def ring(t):  # the nose: lower and slimmer towards its end
        f = max(0.0, (t - .2) / .8) if nose else 0.0
        w, h = math.sqrt(max(0.0, 1 - f ** 2.3)) * .93 + .07, 1 - .68 * f ** 1.9
        return [(y * w, .12 + (z - .12) * h) for y, z in sec]
    for i in range(n):
        a, b = i / n, (i + 1) / n
        xa, xb = -L + 8 * a, -L + 8 * b
        ra, rb = ring(a), ring(b)
        for k in range(len(sec) - 1):
            glass = k in (3, 10)
            if nose and k in (4, 5, 6, 7, 8, 9) and .5 < a < .84:
                glass = True
            m.face([(xa, *ra[k]), (xa, *ra[k + 1]), (xb, *rb[k + 1]), (xb, *rb[k])] if False else [(xb, *rb[k]), (xb, *rb[k + 1]), (xa, *ra[k + 1]), (xa, *ra[k])], "TOWERGLASS" if k in (3, 10) else "VN_DARKM" if glass else "VN_ENAMEL" if k not in (0, 13, 14) else "VN_DARKM")
    if not nose:
        for s in (-1, 1):
            m.box(-L, L, s * 1.625 - .012, s * 1.625 + .012, 1.24, 1.32, "VN_GOLD", skip="+x-x")
            for x in (-2.35, 2.35):  # doors: two leaves in a frame
                for q in (-.68, 0, .68):
                    m.tube([(x + q, s * 1.615, .36), (x + q, s * 1.64, 1.25), (x + q, s * 1.545, 2.62)], .016, "VN_DARKM", 5)
                m.tube([(x - .68, s * 1.545, 2.63), (x + .68, s * 1.545, 2.63)], .018, "VN_DARKM", 5)
            for x in (-3.4, -1.2, 0, 1.2, 3.4):
                m.tube([(x, s * 1.61, 1.62), (x, s * 1.53, 2.62)], .02, "VN_DARKM", 5)
        for x in (-2.6, 0, 2.6):
            detail.bevel_box(m, x - .8, x + .8, -.62, .62, 3.36, 3.58, "VN_GREY", .04)
            for q in range((7, 4, 0, 0)[detail.LOD]):
                m.box(x - .66 + .2 * q, x - .58 + .2 * q, -.5, .5, 3.58, 3.6, "VN_DARKM")
        for x in (-L, L - .1):
            run(m, x, x + .1, [(y * 1.012, z * 1.004) for y, z in sec], "VN_DARKM", True)
    else:
        for s in (-1, 1):
            detail.bevel_box(m, 2.3, 2.62, s * 1.0 - .22, s * 1.0 + .22, .72, .82, "LAMPGLASS", .03)
    for s in (-1, 1):
        detail.bevel_box(m, -L + .05, 2.2 if nose else L - .05, s * 1.36 - .1, s * 1.36 + .1, -.18, .3, "VN_DARKM", .02)
    return m


def blocked(make, *box):
    """The piece with one oblong as its solid shape: enough for a wall."""
    def made():
        m = make()
        x0, x1, y0, y1, z0, z1 = box
        m.hulls = [[c for z in (z0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)) for c in (x, y, z)]]
        return m
    return made


PIECES = {}
for _k in range(3):
    PIECES["CC_FaceFin%d" % _k] = blocked(lambda k=_k: face_fin(k), -3, 3, -.05, .5, 0, 12)
    PIECES["CC_FaceTray%d" % _k] = blocked(lambda k=_k: face_tray(k), -3, 3, .0, 1.4, 0, 12)
    PIECES["CC_FaceGrid%d" % _k] = blocked(lambda k=_k: face_grid(k), -3, 3, -.3, 1.4, 0, 12)
    PIECES["CC_Edge%d" % _k] = blocked(lambda k=_k: edge(k), -3, 3, -.26, .16, -.3, 1.02)
for _k in range(2):
    PIECES["CC_FaceShaft%d" % _k] = blocked(lambda k=_k: face_shaft(k), -3, 3, -.05, .4, 0, 12)
    PIECES["CC_Machines%d" % _k] = lambda k=_k: machines(k)
    PIECES["CC_Tub%d" % _k] = lambda k=_k: tub(k)
for _n, _k in (("Shop0", "shop"), ("Shop1", "shop2"), ("Cafe", "cafe"), ("Lobby", "lobby"), ("Wall", "wall"), ("Turn0", "turn0"), ("Turn1", "turn1")):
    PIECES["CC_Arcade" + _n] = lambda k=_k: arcade(k)
PIECES.update({"CC_Screen": blocked(screen, -3, 3, -.1, .2, 0, 3.4), "CC_Mast": mast, "CC_Post": post, "CC_TreeGrate": tree_grate, "CC_Totem": totem, "CC_Shelter": shelter, "CC_Bollard": bollard,
               "CC_Lamp": lamp, "CC_Banner": street_banner, "CC_Kiosk": kiosk, "CT_X_MagTrack": mag_track, "CT_X_MagPier": mag_pier, "CT_X_RoadPier": road_pier, "CT_X_MagPlatform": mag_platform, "CT_X_MagCanopy": mag_canopy,
               "CC_MagCar": lambda: mag_car(False), "CC_MagNose": lambda: mag_car(True)})
