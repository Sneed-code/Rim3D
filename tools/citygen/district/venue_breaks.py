"""How the casting of the stadium breaks: rough faces with stones in them, lumps, crumbs and dust, cracks, ribbed bars bent out of it.

Everything takes a random stream and gives the same break for the same seed. Slots: VN_BREAK is the raw inside, RUST the bars.
"""
import math

from mathutils import Vector, noise

TAU = 2 * math.pi


def rough(x, y, z=0.0, scale=1.0, seed=0.0):
    """-1 .. 1: facets a hand wide with grit on them."""
    p = Vector((x + seed, y - seed * .7, z + seed * .3)) * scale
    cell, at = noise.voronoi(p * 3.1)
    c = at[0]
    tilt = (noise.cell(c * 7.7 + Vector((.5, .5, .5))) - .5) * (p.x * 3.1 - c.x) + (noise.cell(c * 5.1) - .5) * (p.y * 3.1 - c.y)
    step = noise.cell(c * 3.3) - .5
    return .75 * step + .9 * tilt + .35 * noise.noise(p * 1.3) + .16 * noise.noise(p * 9.0) + .1 * noise.noise(p * 23.0)


def tone(x, y, z, seed=0.0, dark=1.0):
    """The raw inside: pale paste, darker and redder stones in it, damp in the hollows."""
    p = Vector((x, y, z)) * 21.0 + Vector((seed, 0, 0))
    stone = noise.voronoi(p)[0][0]
    c = (.98, .93, .86)
    if stone < .28:
        q = noise.cell(noise.voronoi(p)[1][0] * 9.0)
        c = (.55, .5, .46) if q < .5 else (.78, .6, .47) if q < .8 else (1.15, 1.1, 1.0)
    k = dark * (.82 + .3 * noise.noise(p * .11))
    return tuple(round(k * q, 3) for q in c)


def paint(m, start, seed=0.0, dark=1.0):
    """Colours the faces made since start point by point."""
    known = {}
    for i in range(start, len(m.f)):
        for q in m.f[i]:
            if q not in known:
                known[q] = tone(*m.v[q], seed, dark)
        m.c[i] = [known[q] for q in m.f[i]]


def lump(m, r, x, y, z, s, mat="VN_BREAK", flat=.75, n=16, skin=None):
    """A broken piece of about s across: a ball cut by random planes, sharp where they meet, with bites and grit; one side may still have its old skin."""
    cuts = []
    for _ in range(13):
        a, b = r.uniform(0, TAU), math.acos(r.uniform(-1, 1))
        cuts.append((math.cos(a) * math.sin(b), math.sin(a) * math.sin(b), math.cos(b), r.uniform(.3, .82)))
    turn, f0, sd = r.uniform(0, TAU), len(m.f), r.uniform(0, 90)
    ex, ey, ez = r.uniform(.8, 1.7), r.uniform(.65, 1.1), flat * r.uniform(.45, 1.15)
    nn = 6 if s < .07 else 9 if s < .14 else n

    def p(u, v):
        a, b = TAU * u, math.pi * v
        d = (math.cos(a) * math.sin(b), math.sin(a) * math.sin(b), -math.cos(b))
        q = 1.0
        for cx, cy, cz, h in cuts:
            w = d[0] * cx + d[1] * cy + d[2] * cz
            if w > 1e-3:
                q = min(q, h / w)
        q *= 1 + .16 * noise.noise(Vector(d) * 2.1 + Vector((sd, 3, 0))) + .09 * noise.noise(Vector(d) * 5.3 + Vector((sd, 0, 0)))
        px, py, pz = d[0] * q * ex * s * .75, d[1] * q * ey * s * .75, d[2] * q * ez * s * .75
        return x + px * math.cos(turn) - py * math.sin(turn), y + px * math.sin(turn) + py * math.cos(turn), z + pz
    m.grid(p, nn, max(4, nn * 2 // 3), mat, smooth=False)
    if mat == "VN_BREAK":
        paint(m, f0, sd, r.uniform(.8, 1.08))
    if skin and s > .12:
        turns = [i for i in range(f0, len(m.f)) if normal(m, i)[2] > .82]
        for i in turns:
            m.m[i] = m.mat(skin)
            m.c[i] = (1, 1, 1)


def normal(m, i):
    a, b, c = (Vector(m.v[q]) for q in (m.f[i][0], m.f[i][1], m.f[i][2]))
    q = (b - a).cross(c - a)
    if q.length < 1e-9 and len(m.f[i]) > 3:
        c = Vector(m.v[m.f[i][3]])
        q = (b - a).cross(c - a)
    return q.normalized() if q.length > 1e-12 else Vector((0, 0, 0))


def scree(m, r, place, count, big=.3, floor=0.0, skin="VN_BONE"):
    """Lumps, crumbs and dust where place(r) says: a few big ones, many small. Each lies in the ground a little."""
    for i in range(count):
        x, y = place(r)
        s = big * (r.random() ** 3.4 * .93 + .07)
        lump(m, r, x, y, floor + s * .22, s, skin=skin if r.random() < .5 else None)


def dust(m, r, x, y, a, b, h, floor=0.0, mat="VN_BREAK", turn=0.0, tint=(.8, .74, .66)):
    """A low heap of dust and crumbs that runs out to nothing."""
    sd = r.uniform(0, 80)
    c, s = math.cos(turn), math.sin(turn)

    def p(u, v):
        g = TAU * u
        q = v * (1 + .28 * noise.noise(Vector((math.cos(g) * 1.6 + sd, math.sin(g) * 1.6, 0))))
        px, py = a * q * math.cos(g), b * q * math.sin(g)
        z = h * max(0, 1 - v) ** 1.4 * (1 + .5 * noise.noise(Vector((px * 5, py * 5, sd)))) + .02 * h * rough(px, py, 0, 3, sd) * (1 - v) - .012 * v
        return x + px * c - py * s, y + px * s + py * c, floor + z
    m.grid(p, 30, 9, mat, tint)


def bar(m, r, p, d, length, thick=.0085, bend=None, tie=False):
    """A ribbed bar out of a break: straight where it is held, then bent where the load tore it. p where it leaves the casting, d its way out."""
    d = Vector(d).normalized()
    side = Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-.8, .3)))
    side = (side - d * side.dot(d)).normalized()
    bend = r.choice((.25, .7, 1.3, 1.9)) * r.uniform(.8, 1.2) if bend is None else bend
    start = r.uniform(.15, .55)
    pts, rad, at_, way, t = [], [], Vector(p) - d * .08, d.copy(), 0.0
    step = .022
    n = int((length + .08) / step)
    for i in range(n + 1):
        t = i / n
        pts.append(tuple(at_))
        rad.append(thick * (1.22 if i % 2 else .94))
        k = math.exp(-((t - start) / .16) ** 2)
        way = (way + side * bend * k * (step / max(.2, length)) * 3.4 + Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1, 1))) * .012).normalized()
        at_ = at_ + way * step
    rad[-1] *= .6  # necked where it tore
    m.tube(pts, rad, "RUST", 6, (.8, .62, .52))
    if tie:
        q = Vector(pts[min(4, n)])
        m.tube([tuple(q + Vector((math.cos(TAU * i / 8), math.sin(TAU * i / 8), .1 * i / 8)) * thick * 1.7) for i in range(10)], .0025, "IRON", 4)
    return pts


def hoop(m, r, x, y, z, R, share=.7, thick=.006, corners=0):
    """A stirrup round the bars, torn open."""
    a0 = r.uniform(0, TAU)
    n = 30
    pts = []
    for i in range(n + 1):
        t = i / n
        a = a0 + TAU * share * t
        q = R * (1 + .5 * max(0, t - .82) / .18 * r.uniform(.8, 1.2))
        pts.append((x + q * math.cos(a), y + q * math.sin(a), z + .02 * math.sin(3 * a) - .1 * max(0, t - .85)))
    m.tube(pts, thick, "RUST", 5, (.8, .62, .52))


def crack(m, r, fr, a, b, d, length, turn=None, wide=.012, forks=2, mat="DARK"):
    """A jagged crack on a face, running out thin at its end; fr as in venue_shapes."""
    from venue_shapes import at
    g = r.uniform(0, TAU) if turn is None else turn
    pts = [(a, b)]
    n = max(5, int(length / .07))
    for i in range(n):
        g += r.uniform(-.55, .55) - .35 * (g - (turn if turn is not None else g))
        pts.append((pts[-1][0] + length / n * math.cos(g), pts[-1][1] + length / n * math.sin(g)))
    for i in range(n):
        (x0, y0), (x1, y1) = pts[i], pts[i + 1]
        w0, w1 = (wide * (1 - (i + k) / n) ** .8 * (.7 + .3 * ((i + k) % 2)) for k in (0, 1))
        l = math.hypot(x1 - x0, y1 - y0) or 1
        nx, ny = -(y1 - y0) / l, (x1 - x0) / l
        m.face([at(fr, x0 - nx * w0, y0 - ny * w0, d), at(fr, x1 - nx * w1, y1 - ny * w1, d), at(fr, x1 + nx * w1, y1 + ny * w1, d), at(fr, x0 + nx * w0, y0 + ny * w0, d)], mat)
    if forks:
        for _ in range(forks):
            q = pts[r.randrange(1, max(2, n - 1))]
            crack(m, r, fr, *q, d, length * r.uniform(.25, .5), g + r.choice((-1, 1)) * r.uniform(.6, 1.2), wide * .55, 0, mat)


def spall(m, r, fr, a, b, d, w, h, deep=.03):
    """A shallow bite out of a face: the raw inside shows in a ragged patch, a little rim round it."""
    from venue_shapes import at
    sd, f0 = r.uniform(0, 90), len(m.f)

    def p(u, v):
        g = TAU * u
        q = v * (1 + .35 * noise.noise(Vector((math.cos(g) * 1.9 + sd, math.sin(g) * 1.9, 0))) + .1 * noise.noise(Vector((math.cos(g) * 7 + sd, math.sin(g) * 7, 0))))
        x, y = w * q * math.cos(g), h * q * math.sin(g)
        return at(fr, a + x, b + y, d + .004 + deep * .35 * (rough(x, y, 0, 2.2, sd) + .6) * (1 - v ** 3))
    m.grid(p, 26, 7, "VN_BREAK", smooth=False)
    paint(m, f0, sd, .85)


def bites(x, y, z, seed):
    """How deep the old skin is gone here, metres: a few hand-wide places, nothing between them."""
    p = Vector((x * 2.3 + seed, y * 2.3, z * 1.9 - seed))
    k = noise.noise(p) + .35 * noise.noise(p * 3.7)
    return max(0, k - .34) * .30 + (.012 * (1 + noise.noise(p * 11)) if k > .34 else 0)


def broken_top(m, r, outline, z0, height, mat="VN_BONE", rings=9, amp=.16, chip=.05, rows=6, wear=0.0, lid_mat="VN_BREAK"):
    """A shaft or stump over an outline (points around, evenly spaced, anticlockwise) from z0 up to a break: height(x, y) says where it broke.
    Its old skin outside, bitten through in places (wear) and chipped along the edge; the raw inside on top. Returns top(x, y) for bars to stand in."""
    n, sd = len(outline), r.uniform(0, 90)
    cx, cy = sum(p[0] for p in outline) / n, sum(p[1] for p in outline) / n
    top = lambda x, y: height(x, y) + (amp * rough(x, y, 0, 1.0, sd) if amp else 0)
    inn = [chip * max(0, .35 + noise.noise(Vector((p[0] * 3.1 + sd, p[1] * 3.1, 1)))) for p in outline]
    rim = [top(*p) - .5 * chip * (1 + noise.noise(Vector((p[0] * 6 + sd, p[1] * 6, 4)))) for p in outline]
    last = [0.0] * n
    f0, gone = len(m.f), {}

    def side(u, v):
        i = round(u * n) % n
        x, y = outline[i]
        z = z0 + (rim[i] - z0) * v
        q = wear * bites(x, y, z, sd) if wear else 0
        if wear and v > .999 and chip:
            q = max(q, .3 * inn[i])
        gone[len(m.v)] = q
        d = math.hypot(x - cx, y - cy) or 1
        if v > .999:
            last[i] = q
        return x - (x - cx) / d * q, y - (y - cy) / d * q, z
    m.grid(side, n, rows, mat, smooth=False)
    raw = m.mat("VN_BREAK")
    for k in range(f0, len(m.f)):
        if max(gone[q] for q in m.f[k]) > .008:
            m.m[k] = raw
            m.c[k] = [tone(*m.v[q], sd, max(.45, 1 - 4 * gone[q])) for q in m.f[k]]
    f0 = len(m.f)

    def lid(u, v):
        i = round(u * n) % n
        x, y = outline[i]
        d = math.hypot(x - cx, y - cy) or 1
        if v == 0:
            return x - (x - cx) / d * last[i], y - (y - cy) / d * last[i], rim[i]
        k = (1 - max(inn[i], last[i]) / d) * (1 - (v * rings - 1) / (rings - 1))
        px, py = cx + (x - cx) * k, cy + (y - cy) * k
        return px, py, top(px, py)
    m.grid(lid, n, rings, lid_mat, smooth=False)
    if lid_mat == "VN_BREAK":
        paint(m, f0, sd)
    return top


def around(pts, step):
    """A closed outline cut into even steps."""
    out = []
    for i, a in enumerate(pts):
        b = pts[(i + 1) % len(pts)]
        k = max(1, round(math.dist(a, b) / step))
        out += [(a[0] + (b[0] - a[0]) * j / k, a[1] + (b[1] - a[1]) * j / k) for j in range(k)]
    return out


def torn_end(m, r, x, y0, y1, z0, z1, way=1, reach=.22, mat="VN_BREAK"):
    """The raw end of a course of casting at x: bulges out along way (+1 or -1 in x), its edges eaten back."""
    sd, f0 = r.uniform(0, 90), len(m.f)
    nu, nv = max(4, round((y1 - y0) / .07)), max(4, round((z1 - z0) / .07))

    def p(u, v):
        y, z = y0 + (y1 - y0) * u, z0 + (z1 - z0) * v
        e = min(1, 5 * min(u, 1 - u)) * min(1, 4 * min(v, 1 - v))
        q = reach * (.55 + .7 * rough(y, z, x, 1.0, sd)) * (.25 + .75 * e) if 0 < u < 1 and 0 < v < 1 else 0
        return x + way * q, y, z
    m.grid(p if way > 0 else (lambda u, v: p(1 - u, v)), nu, nv, mat, smooth=False)
    paint(m, f0, sd)
