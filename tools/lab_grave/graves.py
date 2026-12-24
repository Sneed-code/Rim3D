"""Mass grave, pyre and the wrapped bodies that fill them (docs/design/lab-grave-art.md). Kit frame: x forward, y left, z up."""
import math
import os
import random

import numpy as np
from lab import AX, Matrix, R, T, Vector, bmesh, box, curve, cyl, frame, grain, kit, lathe, model, noise, patches, prism, strand, tube

SHROUDS = os.environ.get("LG_SHROUDS", "/home/user/w/shroud")


def fbm(x, y, s=0.0, oct_=5):
    return sum(noise.noise(Vector((x * 2 ** o + s, y * 2 ** o - s, s + o * 7.3))) * .5 ** o for o in range(oct_))


def land(h, half, n):
    """A square of ground, its height from h(x, y); its rim goes a little into the earth so no edge shows."""
    bm = bmesh.new()
    vs = {}
    for i in range(n + 1):
        for j in range(n + 1):
            x, y = (2 * i / n - 1) * half, (2 * j / n - 1) * half
            vs[i, j] = bm.verts.new((x, y, h(x, y)))
    for i in range(n):
        for j in range(n):
            q = [vs[i, j], vs[i + 1, j], vs[i + 1, j + 1], vs[i, j + 1]]
            if max(v.co.z for v in q) > -.035:
                bm.faces.new(q)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    return bm


def stone(g, s, flat=.7, sub=2, rough=.35):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=1)
    o = Vector([g.uniform(-9, 9) for _ in range(3)])
    d = (g.uniform(.8, 1.25), g.uniform(.7, 1.0), g.uniform(.6, 1.0) * flat)
    for v in bm.verts:
        k = 1 + rough * noise.noise(v.co * 1.3 + o) + rough * .4 * noise.noise(v.co * 3.1 + o)
        v.co = Vector((v.co.x * d[0], v.co.y * d[1], v.co.z * d[2])) * k * s
    return bm


def place(p, bm, x, y, z, g, mat, tilt=14):
    p.add(bm, T(x, y, z) @ R("z", g.uniform(0, 360)) @ R("x", g.uniform(-tilt, tilt)), mat)


def board(p, a, b, w, t, g, mat="plank", split=True):
    """A sawn, weathered plank from a to b: never quite straight, its ends split."""
    a, b = Vector(a), Vector(b)
    L = (b - a).length
    n = max(4, int(L / .06))
    bm = bmesh.new()
    rings, s = [], g.uniform(0, 99)
    for i in range(n + 1):
        u = i / n
        c = .5 * w * (1 + .05 * noise.noise(Vector((u * 5, s, 0))))
        bow = .012 * L * math.sin(math.pi * u) * noise.noise(Vector((s, 1, 2))) * 2
        e = 0 if 0 < i < n else 1
        prof = [(-c, -t / 2), (-c * .4, -t / 2 - .0008), (c * .35, -t / 2), (c, -t / 2), (c, t / 2), (c * .3, t / 2 + .001), (-c * .3, t / 2), (-c, t / 2)]
        rings.append([bm.verts.new((q[0], q[1] + bow, u * L + (e * g.uniform(-.014, .014) if split else 0))) for q in prof])
    for r0, r1 in zip(rings, rings[1:]):
        for k in range(8):
            bm.faces.new((r0[k], r0[(k + 1) % 8], r1[(k + 1) % 8], r1[k]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    es = [e for e in bm.edges if e.calc_face_angle(0) > math.radians(50)]
    bmesh.ops.bevel(bm, geom=es, offset=min(t, w) * .12, offset_type="OFFSET", segments=1, profile=.6, affect="EDGES", clamp_overlap=True)
    return bm


def names(p, g, y, z0):
    """The grave's marker: two posts, a cross plank, and one steel tag on wire for each of the twelve (only their names are kept)."""
    for x in (-.46, .46):
        a, b = Vector((x, y, z0 - .25)), Vector((x + g.uniform(-.02, .02), y + g.uniform(-.03, .03), 1.42 + g.uniform(-.05, .06)))
        p.add(board(p, a, b, .085, .075, g), frame(a, b - a, (0, 1, 0)), "plank_z")
    for z, h in ((1.24, .15), (1.02, .11)):
        a, b = Vector((-.62, y - .050, z + .02)), Vector((.63, y - .052, z - .015))
        m = frame(a, b - a, (0, 0, 1))
        p.add(board(p, a, b, h, .026, g), m, "plank_x")
        for x in (-.46, .46):
            for dz in (-.028, .03):
                p.add(lathe([(.0052, -.002), (.0052, .001), (.003, .003), (0, .003)], 8), T(x + g.uniform(-.01, .01), y - .066, z + dz) @ AX["-y"], "castiron")
    for x in (-.46, .46):  # lashed
        for k in range(5):
            z = 1.205 + k * .015
            p.add(tube([(x - .052, y - .066, z), (x + .052, y - .066, z + .006), (x + .054, y + .05, z + .006), (x - .054, y + .05, z), (x - .052, y - .066, z)], .0068, 7, 3), None, "rope")
    for k in range(12):
        x = -.40 + .80 * (k % 6) / 5 + g.uniform(-.018, .018)
        z = (1.185, .985)[k // 6]
        L = g.uniform(.035, .07)
        p.add(tube([(x, y - .067, z + .02), (x + .004, y - .075, z), (x, y - .070, z - L)], .0011, 5, 3), None, "steel")
        a = g.uniform(-14, 14)
        p.add(box((.030, .0022, .052), .0045, 2), T(x, y - .070, z - L - .024) @ R("y", a), "alloy")
        for u in range(3):
            p.add(box((.018 - .004 * u, .0008, .0030), 0), T(x, y - .0714, z - L - .018 - .009 * u) @ R("y", a), "gun")
        p.add(lathe([(0, -.002), (.004, -.002), (.004, .002), (0, .002)], 8), T(x, y - .067, z + .02) @ AX["-y"], "castiron")


def shovel(p, at, lean, g):
    m = T(*at) @ R("z", g.uniform(0, 360)) @ R("y", lean)
    p.add(strand([(0, 0, .02, .016), (.004, 0, .5, .0175), (0, 0, 1.0, .016), (0, 0, 1.13, .015)], 12, 6), m, "plank_z")
    p.add(tube([(0, -.055, 1.17), (0, -.03, 1.14), (0, 0, 1.12), (0, .03, 1.14), (0, .055, 1.17)], .010, 9, 4), m, "castiron")
    p.add(cyl(.015, .12, .003, 14), m @ T(0, 0, 1.175) @ AX["y"], "plank")
    p.add(strand([(0, 0, .22, .0195), (0, 0, .06, .021), (0, 0, -.02, .018)], 12, 4), m, "steel")
    bm = bmesh.new()
    W = [(-.02, .105), (-.10, .11), (-.20, .098), (-.27, .055), (-.30, .012)]
    top = [[bm.verts.new((.020 * (1 - (k / 3) ** 2) - .004 + s, w * k / 3, z)) for k in range(-3, 4)] for s in (0, -.0035) for z, w in W]
    n = len(W)
    for off, flip in ((0, 1), (n, -1)):
        for i in range(n - 1):
            for k in range(6):
                bm.faces.new([top[off + i][k], top[off + i][k + 1], top[off + i + 1][k + 1], top[off + i + 1][k]][::flip])
    rim = [(0, k) for k in range(7)] + [(i, 6) for i in range(1, n)] + [(n - 1, k) for k in range(5, -1, -1)] + [(i, 0) for i in range(n - 2, 0, -1)]
    for (i, k), (i2, k2) in zip(rim, rim[1:] + rim[:1]):
        bm.faces.new((top[i][k], top[n + i][k], top[n + i2][k2], top[i2][k2]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    p.add(bm, m, "steel")


def sst(x, a, b):
    t = min(1, max(0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def pit_height(x, y):
    d = max(abs(x) + .05 * fbm(y * 2, 3.3, 1), abs(y) + .05 * fbm(x * 2, 8.1, 2))
    d = .75 * d + .25 * (abs(x) ** 5 + abs(y) ** 5) ** .2
    crest = .36 + .10 * fbm(x * 1.4, y * 1.4, 4) + .36 * sst(y, .75, 1.2) * (1 - .5 * abs(x) ** 2 / 2.2)  # the spoil heap at the back
    wall = sst(d, .99, 1.17)
    e = (abs(x) ** 4 + abs(y) ** 4) ** .25 + .05 * fbm(x * 1.7, y * 1.7, 12)  # rounder outside than in: a heap, not a box
    fall = 1 - sst(e, 1.13, 1.47)
    z = .018 + .02 * fbm(x * 3, y * 3, 6) if d < 1.0 else 0
    return z * (1 - wall) + crest * wall * fall + .035 * fbm(x * 5, y * 5, 9, 4) * wall * fall - .06 * sst(e, 1.36, 1.47)


def mound_height(x, y):
    d = (abs(x / 1.40) ** 3.2 + abs(y / 1.40) ** 3.2) ** (1 / 3.2)
    h = (.80 + .10 * fbm(x * 1.1, y * 1.1, 14)) * max(0, 1 - d ** 2.4) ** .75
    lumps = .055 * fbm(x * 4, y * 4, 19, 4) * sst(1 - d, .0, .2)
    return h + lumps + .16 * sst(y, .6, 1.2) * max(0, 1 - d) - .06 * sst(d, .97, 1.05)


def filled_height(x, y):
    """The mound as it lies over the open grave: it swallows the pit, its boards and its low rim, and leaves the marker standing."""
    k = sst(max(abs(x), abs(y)), 1.12, 1.27)
    lid = (.41 + .05 * fbm(x * 3, y * 3, 31)) * (1 - k) - .06 * k  # over the boards, into the corners
    return max(mound_height(x, y), lid, pit_height(x, y) + .014 if max(abs(x), abs(y)) < 1.42 else -.06)


def scatter(p, h, g, n, half, lo=.05, stones=.35, sizes=(.012, .045)):
    k = 0
    while k < n:
        x, y = g.uniform(-half, half), g.uniform(-half, half)
        z = h(x, y)
        if z < lo:
            continue
        s = g.uniform(*sizes) * (.6 + .8 * g.random() ** 3)
        st = g.random() < stones
        place(p, stone(g, s, .75, 1 if s < .03 else 2, .3 if st else .5), x, y, z + s * .15, g, "stone" if st else g.choice(("earth", "earth2")), 40)
        k += 1


def leaf(g):
    """A dry leaf, folded a little along its rib."""
    L, w = g.uniform(.034, .058), g.uniform(.008, .013)
    bm = bmesh.new()
    top = [[bm.verts.new((L * t, s * w * math.sin(math.pi * min(1, t * .92 + .06)) ** .8, .35 * w * abs(s) + .18 * L * t * t)) for s in (-1, 0, 1)] for t in (0, .22, .45, .7, 1)]
    for a, b in zip(top, top[1:]):
        for k in (0, 1):
            bm.faces.new((a[k], b[k], b[k + 1], a[k + 1]))
    bmesh.ops.solidify(bm, geom=bm.faces[:], thickness=.0007)
    return bm


def mass_grave(filled):
    M = model("MassGraveFilled" if filled else "MassGrave", dirt=.35, chips=.05, palette={"soil": (62, 47, 35)}, mud=.0)
    p, g = M.part("Body"), random.Random(31 if filled else 30)
    h = filled_height if filled else pit_height
    bm = land(h, 1.49, 170)
    M.soft = [("earth", "earth2", patches(.55, .44, .60, 3, .10))]  # turned subsoil and darker trodden earth
    p.add(bm, None, "earth")
    scatter(p, h, g, 330, 1.42)
    if filled:
        for k in range(46):  # a kerb of field stones
            a = 2 * math.pi * k / 46 + g.uniform(-.03, .03)
            e = (abs(math.cos(a)) ** 3.2 + abs(math.sin(a)) ** 3.2) ** (-1 / 3.2)
            s = g.uniform(.062, .105)
            place(p, stone(g, s, .8, 3), 1.375 * e * math.cos(a), 1.375 * e * math.sin(a), max(0, h(1.375 * e * math.cos(a), 1.375 * e * math.sin(a))) + s * .40, g, "stone", 20)
        for k in range(3):  # wreaths of bent brush laid on it by those who came
            c = Vector(((-.42, .30, .02)[k], (.05, -.12, .42)[k], 0))
            c.z = h(c.x, c.y) + .022
            for u in range(9):  # sprigs with their small dry leaves on
                a0 = g.uniform(0, 6.28)
                for w in range(9):
                    t = a0 + w * .16
                    rr = .132 + g.uniform(-.02, .02)
                    q = Vector((c.x + rr * math.cos(t), c.y + rr * math.sin(t), h(c.x + rr * math.cos(t), c.y + rr * math.sin(t)) + g.uniform(.012, .045)))
                    p.add(leaf(g), T(*q) @ R("z", math.degrees(t) + 90 + g.uniform(-55, 55)) @ R("y", g.uniform(-50, 10)) @ R("x", g.uniform(-40, 40)), "leaf")
            for u in range(16):
                a0, r0 = g.uniform(0, 6.28), g.uniform(.115, .15)
                q = [c + Vector((r0 * math.cos(a0 + t), r0 * math.sin(a0 + t), g.uniform(-.012, .016) + h(c.x + r0 * math.cos(a0 + t), c.y + r0 * math.sin(a0 + t)) - h(c.x, c.y))) for t in (0, .5, 1.0, 1.5)]
                p.add(tube(q, g.uniform(.002, .0042), 6, 3), None, "bark2")
    else:
        for s, ax in ((-1, 0), (1, 0), (-1, 1)):  # boards hold the sides of the pit up
            for k in range(2):
                for e in range(2):
                    a = [0, 0, .10 + .165 * k]
                    b = list(a)
                    a[ax] = b[ax] = s * (1.055 + .012 * k)
                    a[1 - ax], b[1 - ax] = (-1.02, .04) if e == 0 else (.0, 1.03)
                    a[2] += g.uniform(-.012, .012)
                    d = Vector(b) - Vector(a)
                    out = Vector((0, 0, 1))
                    p.add(board(p, a, b, .15, .024, g), frame(a, d, out), grain("plank", a, b))
            for e in (-.85, -.02, .82):
                c = [e, e, 0]
                c[ax] = s * 1.025
                p.add(strand([(c[0], c[1], -.05, .027), (c[0], c[1], .2, .025), (c[0], c[1], .47 + g.uniform(-.03, .06), .021)], 9, 3), None, "bark2_z")
        names(p, g, 1.24, .30)
        shovel(p, (.86, 1.02, .52), 24, g)
        shovel(p, (-.98, 1.05, .50), -19, g)
        for k in range(7):  # a coil of rope and the last of the sheets
            r0 = .12 + .012 * math.sin(k * 2)
            z = h(-1.18, -1.15) + .02 + .010 * k
            p.add(tube([(-1.18 + r0 * math.cos(t * .7 + k), -1.15 + r0 * math.sin(t * .7 + k), z + .004 * math.sin(t)) for t in range(10)], .0085, 7, 3), None, "rope")
    M.relief, M.turn = .45, -90  # the marker stands at the north side
    return M


def log(p, a, b, r, seed, mat="bark", fat=0.0, burnt=False):
    """A felled log from a to b with its bark on: crooked, knotted, sawn ends."""
    g = random.Random(seed)
    a, b = Vector(a), Vector(b)
    if burnt:  # its charred skin closes over the sawn ends too
        a, b = a - (b - a).normalized() * .011, b + (b - a).normalized() * .011
    p.ends = getattr(p, "ends", []) + [(tuple(a), tuple(b))]
    mat = grain("char" if burnt else mat, a, b)
    d = (b - a).normalized()
    s = d.orthogonal().normalized()
    u = d.cross(s)
    L, n, m = (b - a).length, 30, 26
    o = seed * 3.7
    bm = bmesh.new()
    rings = []
    for i in range(n + 1):
        t = i / n
        c = a + d * (L * t) + s * (.016 * noise.noise(Vector((t * 2.2, o, 0)))) + u * (.016 * noise.noise(Vector((t * 2.2, o, 9))))
        ring = []
        for k in range(m):
            w = 2 * math.pi * k / m
            rr = r * (1 + .07 * noise.noise(Vector((math.cos(w) * 1.1, math.sin(w) * 1.1, t * L * 2.5 + o))) + .05 * noise.noise(Vector((math.cos(w) * 4.5, math.sin(w) * 4.5, t * L * 4 + o))) + .05 * math.sin(2 * w + o)) * (1.03 - .10 * t) + fat
            ring.append(bm.verts.new(c + (s * math.cos(w) + u * math.sin(w)) * rr))
        rings.append(ring)
    for r0, r1 in zip(rings, rings[1:]):
        for k in range(m):
            bm.faces.new((r0[k], r0[(k + 1) % m], r1[(k + 1) % m], r1[k]))
    for ring, e in ((rings[0], -1), (rings[-1], 1)):
        inner = [bm.verts.new(v.co.lerp(sum((q.co for q in ring), Vector()) / m, .09) + d * e * .004) for v in ring]
        mid = bm.verts.new(sum((q.co for q in ring), Vector()) / m + d * e * .003)
        for k in range(m):
            bm.faces.new((ring[k], ring[(k + 1) % m], inner[(k + 1) % m], inner[k])).material_index = 100 + kit.MI[mat]
            bm.faces.new((inner[k], inner[(k + 1) % m], mid)).material_index = 100 + kit.MI["char" if burnt else "endgrain"]
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    p.add(bm, None, mat)
    if not burnt:
        for _ in range(g.randrange(1, 4)):  # stubs of branches
            t, w = g.uniform(.12, .88), g.uniform(0, 6.28)
            q = s * math.cos(w) + u * math.sin(w)
            c = a + d * L * t
            p.add(strand([(*(c + q * r * .7), r * .30), (*(c + q * r * 1.1 + d * .006), r * .22), (*(c + q * r * 1.38 + d * .016), r * .19)], 9, 2), None, mat)


PYRE_TOP = .80


def pyre(burnt=False):
    M = model("PyreBurning" if burnt else "Pyre", dirt=.0 if burnt else .30, chips=0, palette={"soil": (70, 55, 40)})
    p, g = M.part("Body"), random.Random(8)
    fat = .010 if burnt else 0.0
    if burnt:
        M.soft = [(c, b, f) for c in ("char", "char_x", "char_y") for b, f in (("ash", patches(.12, .52, .74, 7, .16)), ("ember", glow(.62, .74, 3)))] + [("ash", "ember", glow(.70, .80, 11))]
    z = 0.0
    for lev in range(4):
        r = (.105, .098, .092, .088)[lev]
        z += r
        for k in range(4 if lev % 2 == 0 else 3):
            n = 4 if lev % 2 == 0 else 3
            o = (-.76 + 1.52 * k / (n - 1)) + g.uniform(-.04, .04)
            e0, e1 = g.uniform(-.98, -.90), g.uniform(.90, .98)
            w = g.uniform(-.03, .03)
            q = ((e0, o, z), (e1, o + w, z)) if lev % 2 == 0 else ((o, e0, z), (o + w, e1, z))
            log(p, *q, r * g.uniform(.93, 1.05), lev * 10 + k + 1, ("bark", "bark2")[(lev + k) % 3 == 0], fat, burnt)
        z += r * .93
    r = .060  # the bed: a close layer of thinner poles
    for k in range(13):
        o = -.86 + 1.72 * k / 12
        log(p, (g.uniform(-.96, -.88), o, z + r), (g.uniform(.88, .96), o + g.uniform(-.02, .02), z + r), r * g.uniform(.88, 1.05), 60 + k, ("bark2", "bark")[k % 3 == 0], fat, burnt)
    if not burnt:
        for k in range(46):  # split wood and brush pushed into the gaps
            lev = g.randrange(0, 3)
            zz = .06 + .19 * lev + g.uniform(0, .07)
            x, y = g.uniform(-.62, .62), g.uniform(-.62, .62)
            a = g.uniform(0, 360)
            m = T(x, y, zz) @ R("z", a) @ R("y", g.uniform(-12, 12))
            if k % 2:
                w = g.uniform(.022, .038)
                L = g.uniform(.32, .55)
                p.add(prism([(-w, -w * .6), (w, -w * .7), (w * .2, w * .9)], L, .002, 1), m, grain("endgrain", (0, 0, 0), m.to_3x3() @ Vector((1, 0, 0))))
            else:
                q = [m @ Vector((t, .03 * math.sin(t * 9 + k), .02 * math.cos(t * 7))) for t in (-.4, -.2, 0, .2, .42)]
                p.add(strand([(*v, r0) for v, r0 in zip(q, (.013, .012, .010, .007, .003))], 7, 4), None, "bark2")
                for u in range(3):
                    c = q[1 + u]
                    p.add(tube([c, c + Vector((g.uniform(-.1, .1), g.uniform(-.1, .1), g.uniform(0, .05)))], .0035, 5, 2), None, "bark2")
        for k in range(120):  # chips and bark on the ground
            x, y = g.uniform(-.97, .97), g.uniform(-.97, .97)
            p.add(box((g.uniform(.02, .06), g.uniform(.008, .022), .004), .001, 1), T(x, y, .004) @ R("z", g.uniform(0, 360)) @ R("x", g.uniform(-14, 14)), g.choice(("endgrain", "bark", "bark2")))
    else:
        def h(x, y):  # a drift of ash that thins out raggedly, never a square of it
            d = .55 * max(abs(x), abs(y)) + .45 * math.hypot(x, y) + .16 * fbm(x * 2.2, y * 2.2, 41) + .05 * fbm(x * 9, y * 9, 43, 3)
            return .085 * max(0, 1 - d / .95) ** .6 + .02 * fbm(x * 6, y * 6, 40) * (d < .85) - .06 * sst(d, .86, .98) - .012 * sst(d, .72, .9)
        bm = land(h, .98, 130)
        p.add(bm, None, "ash")
        for k in range(150):  # coals
            x, y = g.uniform(-.8, .8), g.uniform(-.8, .8)
            s = g.uniform(.014, .04)
            place(p, stone(g, s, .8, 1, .5), x, y, h(x, y) + s * .3 + g.choice((0, 0, 0, .19)), g, g.choice(("ember", "char", "char", "char")), 60)
    M.relief = .45
    if not burnt:
        M.soft = [("endgrain", "heart", rings(p.ends))]
    return M


def rings(ends):
    """For M.soft: the year rings on the sawn ends of the logs, off centre and never quite round."""
    def f(P, N, noise, step):
        out = np.zeros(len(P))
        best = np.full(len(P), 1e9)
        K = np.stack([-P[:, 1], P[:, 0], P[:, 2]], 1)  # back to the kit's frame
        for k, (a, b) in enumerate(ends):
            for c in (a, b):
                d = np.linalg.norm(K - np.array(c), axis=1)
                m = d < np.minimum(best, .14)
                best[m] = d[m]
                q = d[m] + .010 * noise(.05, 1)[m] + .003 * k % .004
                out[m] = np.clip(.5 + .5 * np.sin(q * 2 * np.pi / .0085 + 9 * noise(.03, 2)[m]) * 1.2, 0, 1) * .75 + .4 * step(q, .035, .0)
        return np.clip(out, 0, 1)
    return f


def settle(v, ties):
    """The simulated sheet made fit to look at: its crumples eased into folds, its two ends twisted shut. v: ring, place, xyz."""
    nx = len(v)
    tx = [float(t[:, 0].mean()) for t in ties]
    x = v[:, :, 0].mean(1)
    held = np.min([np.abs(x - t) for t in tx], 0)
    for _ in range(5):
        a = (np.roll(v, 1, 1) + np.roll(v, -1, 1)) / 2
        b = v.copy()
        b[1:-1] = (v[:-2] + v[2:]) / 2
        w = np.clip(held / .03, .25, 1)[:, None, None] * .55
        v = v * (1 - w) + (a + b) / 2 * w
    for end, t in ((0, min(tx)), (1, max(tx))):  # past the last rope it closes to a twist
        out = np.flatnonzero(x < t - .05) if end == 0 else np.flatnonzero(x > t + .13)
        if not len(out):
            continue
        far = abs((x[out[0]] if end == 0 else x[out[-1]]) - (x[out[-1]] if end == 0 else x[out[0]])) + 1e-6
        for i in out:
            k = abs(x[i] - (x[out[-1]] if end == 0 else x[out[0]])) / far
            c = v[i].mean(0)
            c[2] = c[2] * (1 - .35 * k)
            f = max(.10, (1 - k ** 2.2)) * (1 + .10 * k * np.sin(np.arange(v.shape[1]) * 2 * np.pi * 9 / v.shape[1]))
            v[i, :, 1:] = c[1:] + (v[i, :, 1:] - v[i].mean(0)[1:]) * f[:, None]
            v[i, :, 0] = v[i, :, 0] * (1 - k) + c[0] * k
    # drawn in where a rope goes round, with the small folds that fan out from it
    c = v.mean(1, keepdims=True)
    r = v[:, :, 1:] - c[:, :, 1:]
    a = np.linspace(0, 2 * np.pi, v.shape[1], endpoint=False)
    rings = []
    for u, t in enumerate(tx):
        d = np.abs(x - t)[:, None]
        fold = np.sin(a * 11 + 2.3 * np.sin(a * 3 + u) + u) + .6 * np.sin(a * 17 + 1.7 * np.sin(a * 2 - u))
        r = r * (1 - .075 * np.exp(-(d / .035) ** 2) + .022 * fold * np.exp(-d / .06) * (d > .012))[:, :, None]
    v[:, :, 1:] = c[:, :, 1:] + r
    v[:, :, 2] = np.maximum(v[:, :, 2], .003)
    for t in tx:
        i = int(np.argmin(np.abs(x - t)))
        q = v[i].copy()
        for _ in range(3):
            q = (np.roll(q, 1, 0) + 2 * q + np.roll(q, -1, 0)) / 4
        q[:, 0] = t
        rings.append(q)
    return v, rings


def glow(a, b, seed=0):
    """For M.soft: heat in the cracks, more of it underneath and inside, hardly any on top."""
    def f(P, N, noise, step):
        crack = 1 - np.abs(2 * noise(.045, seed) - 1) * 1.6
        n = .50 * crack + .30 * noise(.16, seed + 1) + .20 * noise(.012, seed + 2)
        r = np.maximum(np.abs(P[:, 0]), np.abs(P[:, 1]))
        return step(n - .16 * np.clip(N[:, 2], 0, 1) + .06 * np.clip(-N[:, 2], 0, 1) - .30 * step(r, .75, .98), a, b)
    return f


def shroud(kind, burnt=False):
    M = model(f"Shroud_{kind}" + ("_Burnt" if burnt else ""), dirt=.85, chips=0, palette={"soil": (74, 56, 40)} if not burnt else {
        "linen": dict(kit.PALETTE["linen"], tint=(26, 23, 21), scan="Rust004", rough=.95), "rope": dict(kit.PALETTE["rope"], tint=(34, 28, 22)), "soil": (60, 56, 52)})
    p = M.part("Body")
    D = np.load(os.path.join(SHROUDS, f"Shroud_{kind}.npz"))
    v, nx, na = D["v"], int(D["nx"]), int(D["na"])
    v, ties = settle(v.reshape(nx, na, 3).astype(float), D["ties"])
    v = v.reshape(-1, 3)
    bm = bmesh.new()
    V = [bm.verts.new(q) for q in v.tolist()]
    for i in range(nx - 1):
        for j in range(na):
            bm.faces.new((V[i * na + j], V[(i + 1) * na + j], V[(i + 1) * na + (j + 1) % na], V[i * na + (j + 1) % na]))
    for i in (0, nx - 1):  # the ends gathered in
        c = bm.verts.new(np.mean(v[i * na:(i + 1) * na], 0).tolist())
        for j in range(na):
            q = (V[i * na + j], V[i * na + (j + 1) % na], c)
            bm.faces.new(q if i == 0 else q[::-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=1, use_grid_fill=True, smooth=.6)
    M.smooth = True  # cloth has no hard edges
    if burnt:
        M.soft = [("linen", "ember", glow(.62, .74, ord(kind))), ("linen", "ash", patches(.10, .56, .72, 5))]
    p.add(bm, None, "linen")
    for u, ring in enumerate(ties):
        c = ring.mean(0)
        for w in range(3 if u in (1, 2) else 2):
            q = [Vector((float(r[0]) + (w - 1) * .013 + .003 * math.sin(k + w), *(c[1:] + (r[1:] - c[1:]) * 1.0 + (r[1:] - c[1:]) / max(1e-3, np.linalg.norm(r[1:] - c[1:])) * .0055))) for k, r in enumerate(ring[::2])]
            p.add(tube(q + [q[0]], .0062, 8, 2), None, "rope")
        top = ring[int(np.argmax(ring[:, 2]))]
        m = T(float(top[0]), float(top[1]), float(top[2]) + .013)
        p.add(tube([m @ Vector(q) for q in ((-.016, -.012, 0), (0, .014, .010), (.016, -.010, .006), (-.004, -.016, .012), (-.014, .012, .004))], .0062, 8, 4), None, "rope")
        for s in (-1, 1):
            p.add(tube([m @ Vector(q) for q in ((0, 0, .006), (s * .03, .02, .010), (s * .055, .045, -.004), (s * .07, .075, -.028))], .0058, 8, 4), None, "rope")
    return M
