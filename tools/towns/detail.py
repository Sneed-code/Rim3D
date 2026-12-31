"""Shared small parts of the town pieces: carved masks and posts, torn cloth, windows, crates, pipes, chains, scrap, mouldings.

Everything takes the piece `k` (kit.K) it is added to. Fronts look to -Y. Nothing here is a game model by itself."""
import math
import random

from mathutils import Matrix, Vector, noise

from kit import (BONE, BOX, CLAY, CLOTH, CONCRETE, DARK, DYE_BLACK, DYE_OCHRE, DYE_RED, DYE_WHITE, FADED, FIRE, GLASS, GOLD, GREEN, GREY, IRON, LEAF, LOG, OCHRE, RED, ROPE, RUBBER, RUST, STONE, WHITE, WOOD, ZINC, rx, ry, rz)

TAU = 2 * math.pi


def bump(x, w):
    return math.exp(-(x / w) ** 2)


def paint_there(x, y, z, seed=0, left=0.62):
    """Whether hand-laid paint is still there after years of weather, by place: gone in patches with ragged rims."""
    p = Vector((x, y, z))
    n = 0.62 * noise.noise(p * 5.5 + Vector((seed, 0, 0))) + 0.30 * noise.noise(p * 19 + Vector((0, seed, 0))) + 0.13 * noise.noise(p * 60)
    return n < (left - 0.5) * 1.3


# ---- carving ----
def mask(k, at, wide, high, deep=0.12, seed=0, wood=LOG, paint=DYE_RED, fierce=1.0, turn=None):
    """A carved face, cut from one board: brow, sunk eyes, long nose, bared teeth, lines cut all over it."""
    r = random.Random(seed)
    nu, nv = 36, 60
    ex, ey = r.uniform(0.34, 0.42), r.uniform(0.16, 0.24)      # the eyes
    nose, chin = r.uniform(-0.18, -0.06), r.uniform(0.38, 0.52)
    my, mw, mh = r.uniform(-0.56, -0.48), r.uniform(0.30, 0.42), r.uniform(0.07, 0.13)
    slant = r.uniform(0.1, 0.35) * fierce
    m = turn if turn is not None else Matrix.Identity(3)
    c = Vector(at)

    def half(v):  # half its width at that height
        return (1 - max(0.0, v) ** 3 * 0.35) * math.sqrt(max(0.0, 1 - abs(v) ** 3.2)) * (1 - chin * max(0.0, -v) ** 1.6)

    def shape(u, v):
        """Depth, and what shows there: 0 wood, 1 paint, 2 dark, 3 tooth."""
        a, what = abs(u), 0
        d = 0.62 * (1 - a ** 2.4) ** 0.8 if a < 1 else 0.0
        brow = v - (ey + 0.17 + slant * (a - ex))
        d += 0.30 * bump(brow, 0.075) * bump(a - 0.4, 0.42)
        if abs(brow) < 0.045 and 0.1 < a < 0.8:
            what = 1
        e = math.hypot((a - ex) / 0.23, (v - ey - slant * 0.35 * (a - ex)) / 0.115)
        d -= 0.42 * bump(e, 1.05)
        d += 0.16 * bump(e - 1.05, 0.22)
        if e < 0.55:
            what = 2
            d -= 0.12
        n = max(0.0, 1 - ((v - (ey + nose) / 2) / ((ey - nose) / 2 + 0.03)) ** 4)
        flare = 0.10 + 0.10 * bump(v - nose, 0.08)
        d += 0.55 * n * bump(a, flare) * (0.65 + 0.35 * (ey - v) / (ey - nose + 0.01))
        if math.hypot((a - 0.1) / 0.05, (v - nose + 0.03) / 0.03) < 1:
            what, d = 2, d - 0.12
        d += 0.14 * bump(a - 0.62, 0.17) * bump(v - 0.0, 0.14)
        q = math.hypot(u / mw, (v - my - 0.10 * (u / mw) ** 2 * fierce) / mh)
        d += 0.22 * bump(q - 1.12, 0.22)
        if q < 0.95:
            d -= 0.30
            t = (u / mw * 5.5) % 1.0
            up = abs(v - my - 0.10 * (u / mw) ** 2 * fierce) / mh
            what = 3 if 0.14 < t < 0.86 and 0.12 < up < 0.92 else 2
            d += 0.18 if what == 3 else 0
        if what == 0 and e > 1.35 and q > 1.4:  # the cut lines: rings on the cheeks, rays on the brow
            line = math.sin(math.hypot(a - 0.62, v + 0.12) * 46) if v < ey + 0.1 else math.sin((v * 1.0 + a * a * 0.6) * 44)
            d += 0.035 * (1 if line > 0.1 else -1)
            if line > 0.1 and v > ey + 0.26 and int((v + a * a * 0.6) * 7) % 2 == 0:
                what = 1
        return d, what
    marks = {}

    def at_(i, j):
        v = -1 + 2 * j / nv
        u = -1 + 2 * i / nu
        d, _ = shape(u, v)
        d += 0.02 * noise.noise(Vector((u * 5, v * 9, seed)))
        if i in (0, nu) or j in (0, nv):
            d = -0.15
        return c + m @ Vector((u * half(v) * wide / 2, -d * deep, v * high / 2))

    def sheet(i, j):
        w = shape(-1 + 2 * (i + 0.5) / nu, -1 + 2 * (j + 0.5) / nv)[1]
        if w == 1 and not paint_there(i / nu * wide, 0, j / nv * high, seed + 9):
            w = 0  # the paint has gone here
        return (wood, paint, DYE_BLACK, BONE)[w]
    k.grid(at_, nu, nv, sheet, fine=True)
    return marks


def carved(k, x, y, z0, z1, rad, seed=0, wood=LOG, bands=None, taper=0.0, seg=56):
    """A post cut all round: rings, zigzags, diamonds, scales and grooves, one band over the other."""
    r = random.Random(seed)
    marks, z = [], z0
    while z < z1 - 0.02:
        kind = r.choice(bands or ("ring", "zig", "diamond", "scale", "groove", "plain", "zig", "ring"))
        h = min({"ring": 0.10, "zig": 0.26, "diamond": 0.34, "scale": 0.42, "groove": 0.3, "plain": 0.16}[kind] * r.uniform(0.85, 1.25), z1 - z)
        marks.append((z, z + h, kind))
        z += h
    nv = max(2, int((z1 - z0) / 0.012))

    def cut(t, z):
        for a, b, kind in marks:
            if a <= z < b or b == marks[-1][1] and z >= b:
                f, p = (z - a) / (b - a), t / TAU
                rim = 0.10 if min(f, 1 - f) * (b - a) < 0.014 else 0.0
                if kind == "ring":
                    return 0.15 * math.sin(math.pi * f), 1
                if kind == "zig":
                    s = abs(((p * 8) % 1) * 2 - 1)
                    d = math.sin((f * 2.2 - s) * TAU)
                    return 0.07 * max(-1, min(1, d * 2.5)) - rim, 1 if d > 0 else 0
                if kind == "diamond":
                    s = abs(((p * 6) % 1) * 2 - 1) + abs(f * 2 - 1)
                    return 0.11 - 0.18 * max(0, min(1, (s - 0.5) * 7)) + 0.12 * max(0, min(1, (s - 0.76) * 7)) - rim, 1 if s < 0.55 else 0
                if kind == "scale":
                    row = f * 4
                    s = (p * 9 + 0.5 * (int(row) % 2)) % 1
                    e = math.hypot((s - 0.5) * 2, (row % 1) - 1)
                    return (0.02 + 0.08 * (row % 1) if e < 1 else -0.05), 0
                if kind == "groove":
                    return 0.05 * max(-1, min(1, 2 * math.sin(p * TAU * 11))) - rim, 0
                return 0.0, 0
        return 0.0, 0

    def at_(i, j):
        t, z = TAU * i / seg, z0 + (z1 - z0) * j / nv
        w = rad * (1 - taper * (j / nv)) * (1 + 0.55 * cut(t, z)[0] + 0.04 * noise.noise(Vector((math.cos(t) * 2, math.sin(t) * 2, z * 3 + seed))))
        return Vector((x + math.cos(t) * w, y + math.sin(t) * w, z))

    def sheet(i, j):
        z = z0 + (z1 - z0) * (j + 0.5) / nv
        t = TAU * (i + 0.5) / seg
        if not cut(t, z)[1] or not paint_there(math.cos(t) * rad, math.sin(t) * rad, z, seed + 3):
            return wood
        band = next((n for n, (a, b, _) in enumerate(marks) if z < b), len(marks) - 1)  # one colour to a band
        return (DYE_OCHRE, DYE_WHITE, DYE_RED, DYE_BLACK, DYE_RED, DYE_WHITE)[(band * 5 + seed) % 6]
    k.grid(at_, seg, nv, sheet, True, fine=True)
    top = rad * (1 - taper)
    k.disc((x, y, z1), (0, 0, 1), top * 0.98, 0.03, wood, 16)


def rag(k, x0, x1, z0, z1, y, sheet, seed=0, strips=5, sway=0.05, holes=3, way=(1, 0, 0), nz=22):
    """Cloth that has hung in the wind for years: torn into strips from below, holes, its hem gone."""
    r = random.Random(seed)
    nx = strips * 5
    along = Vector(way)
    out = Vector((-along.y, along.x, 0)) * -1
    cut = [r.uniform(0.35, 0.9) for _ in range(strips + 1)]
    low = [r.uniform(0.0, 0.42) for _ in range(strips)]
    lean = [r.uniform(-0.05, 0.05) for _ in range(strips)]
    gaps = [(r.uniform(0.1, 0.9), r.uniform(0.15, 0.75), r.uniform(0.02, 0.055)) for _ in range(holes)]
    high = z1 - z0
    for s in range(strips):
        def at(i, j, s=s):
            u, v = (s + i / 5) / strips, j / nz * (1 - low[s] + 0.05 * math.sin(i * 1.7 + s * 5 + seed))
            free = max(0.0, v - min(cut[s], cut[s + 1]))
            narrow = 1 - 0.7 * free if v > 0 else 1
            mid = (s + 0.5) / strips
            u = mid + (u - mid) * narrow + lean[s] * free
            fold = sway * (0.25 + v) * (math.sin(u * 17 + seed) + 0.5 * math.sin(u * 31 + v * 4 + seed)) * 0.5
            sag = 0.02 * math.sin(math.pi * u) * (1 - v)
            return Vector((0, y, 0)) + along * (x0 + (x1 - x0) * u) + out * (0.01 + fold + sway * free * math.sin(s * 2.4 + v * 7)) + Vector((0, 0, z1 - high * v - sag))
        # Cuts between the strips close towards the top, where the cloth is whole.
        for back in (0, 1):
            def face(i, j, s=s):
                u, v = (s + (i + 0.5) / 5) / strips, (j + 0.5) / nz * (1 - low[s])
                return None if any((u - a) ** 2 * ((x1 - x0) / 0.6) ** 2 + (v - b) ** 2 < q * q for a, b, q in gaps) else sheet
            if back:
                k.grid(lambda i, j: at(5 - i, j) + out * 0.005, 5, nz, lambda i, j: face(4 - i, j), fine=True)
            else:
                k.grid(lambda i, j: at(i, j), 5, nz, face, fine=True)


def rope(k, a, b, sag=0.1, rad=0.008, sheet=ROPE, n=10, seg=5):
    a, b = Vector(a), Vector(b)
    pts = [a.lerp(b, i / n) - Vector((0, 0, sag * 4 * (i / n) * (1 - i / n))) for i in range(n + 1)]
    k.tube(pts, rad, sheet, seg)
    return pts


def chain(k, a, b, sag=0.0, size=0.045, sheet=GREY):
    a, b = Vector(a), Vector(b)
    long = (b - a).length + sag * 1.2
    n = max(2, int(long / (size * 1.45)))
    for i in range(n):
        t, q = (i + 0.5) / n, (i + 0.6) / n
        p = a.lerp(b, t) - Vector((0, 0, sag * 4 * t * (1 - t)))
        d = (a.lerp(b, q) - Vector((0, 0, sag * 4 * q * (1 - q))) - p).normalized()
        side = d.orthogonal().normalized()
        if i % 2:
            side = d.cross(side)
        k.tube([p + d * math.cos(t) * size + side * math.sin(t) * size * 0.55 for t in [TAU * j / 8 for j in range(9)]], size * 0.17, sheet, 5)


# ---- openings ----
def pane(k, x0, x1, z0, z1, y, cols=2, rows=3, frame=WHITE, bar=0.022, broken=0, sheet=GLASS):
    """Plain window glass behind its bars, each pane set a hair out of true so that they catch the sky one by one."""
    r = k.r
    for i in range(cols):
        for j in range(rows):
            a, b = x0 + (x1 - x0) * i / cols, x0 + (x1 - x0) * (i + 1) / cols
            c, d = z0 + (z1 - z0) * j / rows, z0 + (z1 - z0) * (j + 1) / rows
            t, u = r.uniform(-0.004, 0.004), r.uniform(-0.004, 0.004)
            what = RUBBER if (i * 7 + j * 3) % 11 < broken else sheet
            k.poly([(a, y + t, c), (b, y - t, c), (b, y - t + u, d), (a, y + t + u, d)], what)
    for i in range(1, cols):
        x = x0 + (x1 - x0) * i / cols
        k.box((x - bar / 2, y - 0.022, z0), (x + bar / 2, y + 0.004, z1), frame, 0.004)
    for j in range(1, rows):
        z = z0 + (z1 - z0) * j / rows
        k.box((x0, y - 0.018, z - bar / 2), (x1, y + 0.004, z + bar / 2), frame, 0.004)


def surround(k, x0, x1, z0, z1, w, d0, d1, sheet, bevel=0.006):
    """Four boards round an opening, the upright ones between the others."""
    k.box((x0 - w, -d1, z1), (x1 + w, -d0, z1 + w), sheet, bevel)
    k.box((x0 - w, -d1, z0 - w), (x1 + w, -d0, z0), sheet, bevel)
    k.box((x0 - w, -d1, z0), (x0, -d0, z1), sheet, bevel)
    k.box((x1, -d1, z0), (x1 + w, -d0, z1), sheet, bevel)


# ---- goods and junk ----
def crate(k, at, size, turn=0.0, sheet=WOOD, slats=4, band=None):
    """A nailed crate of boards."""
    x, y, z = at
    w, d, h = size
    m, o = rz(turn), Vector((x, y, z))
    r = k.r
    k.box((x - w / 2 + 0.012, y - d / 2 + 0.012, z), (x + w / 2 - 0.012, y + d / 2 - 0.012, z + h - 0.012), RUBBER, 0, m, o)
    for i in range(slats):
        a, b = z + h * i / slats + 0.005, z + h * (i + 1) / slats - 0.005
        for s in (-1, 1):
            t = r.uniform(-0.002, 0.004)
            k.box((x - w / 2, y + s * d / 2 - 0.009 - t, a), (x + w / 2, y + s * d / 2 + 0.009 + t, b), sheet, 0.003, m, o)
            k.box((x + s * w / 2 - 0.009, y - d / 2, a), (x + s * w / 2 + 0.009, y + d / 2, b), sheet, 0.003, m, o)
    for i in range(slats):
        a, b = -w / 2 + w * i / slats + 0.004, -w / 2 + w * (i + 1) / slats - 0.004
        k.box((x + a, y - d / 2, z + h - 0.012), (x + b, y + d / 2, z + h + 0.008), sheet, 0.003, m, o)
    for sx in (-1, 1):
        for sy in (-1, 1):
            c = Vector((x + sx * (w / 2 - 0.03), y + sy * (d / 2 + 0.014), z))
            k.box((c.x - 0.03, c.y - 0.008, z), (c.x + 0.03, c.y + 0.008, z + h), band or sheet, 0.003, m, o)
            k.bolts([o + m @ (Vector((c.x, c.y + sy * 0.008, z + h * f)) - o) for f in (0.12, 0.5, 0.88)], m @ Vector((0, sy, 0)), 0.006, RUST)


def drum(k, at, sheet, turn=None, rad=0.285, high=0.86, seed=0, lid=True):
    """A steel drum: pressed hoops, a rolled rim, two bungs, dents."""
    prof = [(rad, 0), (rad + 0.004, 0.012), (rad - 0.008, 0.03)]
    for z in (0.33, 0.66):
        for i in range(-3, 4):
            prof.append((rad - 0.008 + 0.018 * bump(i, 1.3), high * z + i * 0.012))
    prof += [(rad - 0.008, high - 0.03), (rad + 0.004, high - 0.014), (rad + 0.004, high), (rad - 0.012, high), (rad - 0.014, high - 0.022)]
    seg = 30
    m = turn if turn is not None else Matrix.Identity(3)

    def pt(i, j):
        t = TAU * i / seg
        d, z = prof[j]
        d += 0.022 * min(0.0, noise.noise(Vector((math.cos(t) * 1.6, math.sin(t) * 1.6, z * 3 + seed * 7.7))) + 0.12)
        return Vector(at) + m @ Vector((math.cos(t) * d, math.sin(t) * d, z))
    k.grid(pt, seg, len(prof) - 1, sheet, True)
    if lid:
        k.disc(Vector(at) + m @ Vector((0, 0, high - 0.03)), m @ Vector((0, 0, 1)), rad - 0.012, 0.012, sheet, 24)
        for x, w in ((0.17, 0.035), (-0.17, 0.02)):
            k.disc(Vector(at) + m @ Vector((x, 0.03, high - 0.016)), m @ Vector((0, 0, 1)), w, 0.022, GREY, 8)


def can(k, at, sheet, turn=0.0, s=1.0):
    """A jerry can."""
    m, o = rz(turn), Vector(at)

    def p(x, y, z):
        return o + m @ Vector((x * s, y * s, z * s))

    def b(lo, hi, what, bev=0.01):
        k.box(o + Vector(lo) * s, o + Vector(hi) * s, what, bev, m, o)
    b((-0.17, -0.075, 0), (0.17, 0.075, 0.40), sheet, 0.03)
    for q in (-1, 1):
        for a in (1, -1):
            k.tube([p(-0.11 * a, q * 0.078, 0.08), p(0.11 * a, q * 0.078, 0.31)], 0.009 * s, sheet, 6)
        k.tube([p(-0.12, q * 0.078, 0.07), p(0.12, q * 0.078, 0.07), p(0.12, q * 0.078, 0.32), p(-0.12, q * 0.078, 0.32), p(-0.12, q * 0.078, 0.07)], 0.008 * s, sheet, 6)
    for y in (-0.045, 0, 0.045):
        k.tube([p(-0.06, y, 0.39), p(-0.05, y, 0.45), p(0.05, y, 0.45), p(0.06, y, 0.39)], 0.01 * s, sheet, 6)
    k.disc(p(0.125, 0, 0.415), (0.3, 0, 1), 0.03 * s, 0.05 * s, GREY, 9)


def sack(k, at, size=(0.24, 0.17, 0.3), sheet=CLOTH, seed=0):
    """A full sack, tied at the neck."""
    x, y, z = at
    w, d, h = size

    def pt(i, j):
        t, v = TAU * i / 18, j / 12
        f = (0.8 + 0.5 * v - 0.55 * v * v) if v < 0.78 else 0.75 - (v - 0.78) * 4.2 if v < 0.9 else 0.28 + (v - 0.9) * 1.8
        f *= 1 + 0.12 * noise.noise(Vector((math.cos(t) * 2, math.sin(t) * 2, v * 3 + seed))) + 0.03 * math.sin(t * 7 + seed) * v
        return Vector((x + math.cos(t) * w * f, y + math.sin(t) * d * f, z + h * v * 1.15))
    k.grid(pt, 18, 12, sheet, True)
    k.tie((x, y, z + h * 1.0), (0, 0, 1), w * 0.26, 2)


def stone(k, at, size, seed=0, sheet=STONE):
    """A stone with flats and corners."""
    r = random.Random(seed)
    s = Vector((size * r.uniform(0.8, 1.25), size * r.uniform(0.7, 1.1), size * r.uniform(0.4, 0.7)))
    m = rz(r.uniform(0, 360))
    off = Vector((seed * 3.7, 1.1, seed * 1.9))
    seg = 11

    def pt(i, j):
        t, v = TAU * i / seg, math.pi * j / 7
        n = Vector((math.cos(t) * math.sin(v), math.sin(t) * math.sin(v), -math.cos(v)))
        f = 1 + 0.5 * noise.noise(n * 1.3 + off) + 0.18 * noise.noise(n * 4 + off)
        n = Vector([max(-0.78, min(0.78, a * f)) for a in n])
        q = m @ Vector((n.x * s.x, n.y * s.y, n.z * s.z))
        return Vector(at) + q
    k.grid(pt, seg, 7, sheet, True, False)


def bent(k, at, w, h, sheet, turn=None, seed=0, curl=0.35, ribs=0):
    """A piece of sheet metal nobody has flattened: curled, creased, its corners off."""
    r = random.Random(seed)
    m = turn if turn is not None else Matrix.Identity(3)
    a, b = r.uniform(-curl, curl), r.uniform(-curl, curl)
    n = 8
    lost = {(0, 0), (n - 1, n - 1)} if r.random() < 0.6 else {(0, n - 1), (0, n - 2), (1, n - 1)}

    def pt(i, j):
        u, v = i / n - 0.5, j / n - 0.5
        z = a * u * abs(u) * 2 * w + b * v * v * h + 0.05 * w * noise.noise(Vector((u * 3, v * 3, seed))) + (0.01 * math.sin(u * w * ribs * TAU) if ribs else 0)
        return Vector((u * w, z, v * h))
    for back in (0, 1):
        k.grid(lambda i, j: Vector(at) + m @ (pt(n - i if back else i, j) + Vector((0, 0.004 * back, 0))), n, n, lambda i, j: None if ((n - 1 - i if back else i), j) in lost else sheet)


def scraps(k, n, box, y, seed=0, sheets=(RUST, ZINC, IRON, OCHRE, BOX, GREEN), size=(0.18, 0.5), step=0.007, weld=0.4):
    """Offcuts bolted and welded one over the other on a wall. `box`: x0, x1, z0, z1."""
    r = random.Random(seed)
    x0, x1, z0, z1 = box
    for i in range(n):
        w, h = r.uniform(*size), r.uniform(*size)
        x, z = r.uniform(x0 + w / 2, max(x0 + w / 2, x1 - w / 2)), r.uniform(z0 + h / 2, max(z0 + h / 2, z1 - h / 2))
        d, t, what = y + step * i, r.uniform(-9, 9), sheets[r.randrange(len(sheets))]
        m, o = ry(t), Vector((x, -d, z))
        k.box((x - w / 2, -d - 0.006, z - h / 2), (x + w / 2, -d, z + h / 2), what, 0.002, m, o)
        c = [o + m @ Vector((sx * (w / 2 - 0.025), -0.006, sz * (h / 2 - 0.025))) for sx in (-1, 1) for sz in (-1, 1)]
        if r.random() < weld:  # a bead of weld along two sides
            for p, q in ((c[0], c[1]), (c[2], c[3])):
                p, q = p + (p - q).normalized() * 0.0, q
                e = Vector((-1 if p.x < x else 1, 0, 0)) * 0.025
                k.tube([p.lerp(q, j / 9) + e + Vector((r.uniform(-0.004, 0.004), 0, 0)) for j in range(10)], 0.008, GREY, 5)
        else:
            k.bolts(c + ([o + m @ Vector((0, -0.006, sz * (h / 2 - 0.025))) for sz in (-1, 1)] if w > 0.3 else []), rad=r.uniform(0.009, 0.014), sheet=r.choice((GREY, RUST)))


def cable(k, pts, rad=0.01, sheet=RUBBER, wob=0.012, seed=0):
    """A wire that was nailed up in a hurry, through these points."""
    r = random.Random(seed)
    out = []
    for a, b in zip(pts, pts[1:]):
        a, b = Vector(a), Vector(b)
        for i in range(5):
            t = i / 5
            out.append(a.lerp(b, t) + Vector((r.uniform(-wob, wob), 0, -0.05 * (b - a).length * 4 * t * (1 - t) + r.uniform(-wob, wob))))
    out.append(Vector(pts[-1]))
    k.tube(out, rad, sheet, 6)


def bottle(k, at, s=1.0, sheet=GREEN, turn=None):
    k.turned(at, [(0.034 * s, 0), (0.036 * s, 0.01 * s), (0.036 * s, 0.15 * s), (0.014 * s, 0.2 * s), (0.012 * s, 0.26 * s), (0.015 * s, 0.265 * s)], sheet, 10, turn)


def tuft(k, at, n=9, high=0.22, seed=0, sheet=LEAF, wide=0.014):
    """Grass that has come up in a corner."""
    r = random.Random(seed)
    for _ in range(n):
        t = r.uniform(0, TAU)
        k.blade(Vector(at) + Vector((math.cos(t), math.sin(t), 0)) * 0.03 * r.random(), (math.cos(t) * 0.5, math.sin(t) * 0.5, 1), high * r.uniform(0.5, 1.2), wide, sheet, r.uniform(0.3, 0.9), 4)


def shield(k, at, h, seed=0, turn=None):
    """A long shield of light wood, bound with cane, painted."""
    m = turn if turn is not None else Matrix.Identity(3)
    c = Vector(at)
    nu, nv = 18, 40

    def wide(v):
        return 0.40 * (1 - 0.28 * v * v) * (1 if abs(v) < 0.9 else 1 - (abs(v) - 0.9) * 4)

    def what(i, j):
        u, v = abs(-1 + 2 * (i + 0.5) / nu), -1 + 2 * (j + 0.5) / nv
        if not paint_there(i / nu * 0.4 * h, 0, j / nv * h, seed, 0.72):
            return LOG
        if u > 0.82:
            return DYE_OCHRE
        s = math.sin(v * 9 + u * (3 + seed % 3) * (1 if seed % 2 else -1))
        return DYE_WHITE if s > 0.55 else DYE_RED if s < -0.6 else LOG
    k.grid(lambda i, j: c + m @ Vector(((-1 + 2 * i / nu) * wide(-1 + 2 * j / nv) * h * 0.5, -0.05 * h * (1 - (-1 + 2 * i / nu) ** 2) - 0.012, (-1 + 2 * j / nv) * h / 2)), nu, nv, what, fine=True)
    k.grid(lambda i, j: c + m @ Vector(((1 - 2 * i / nu) * wide(-1 + 2 * j / nv) * h * 0.5, -0.05 * h * (1 - (1 - 2 * i / nu) ** 2) + 0.004, (-1 + 2 * j / nv) * h / 2)), nu, nv, LOG)
    k.lump(c + m @ Vector((0, -0.055 * h - 0.01, 0)), (0.05 * h, 0.03 * h, 0.08 * h), LOG, 0.05, seed)
    for v in (-0.55, 0.55):
        k.tube([c + m @ Vector((u * wide(v) * h * 0.5, -0.05 * h * (1 - u * u) - 0.02, v * h / 2)) for u in (-1, -0.5, 0, 0.5, 1)], 0.008, ROPE, 5)


# ---- mouldings and ornament for the Concord ----
def moulding(k, x0, x1, prof, sheet, close=True, mitre=False):
    """A run along x of a profile (out, up) from the bottom to the top. `mitre`: its ends go on as far as it stands out, to meet the
    next side's round a corner."""
    def ends(d):
        return (x0 - d, x1 + d) if mitre else (x0, x1)
    for (d, z), (e, w) in zip(prof, prof[1:]):
        (a, b), (c, f) = ends(d), ends(e)
        k.poly([(a, -d, z), (b, -d, z), (f, -e, w), (c, -e, w)], sheet)
    if close and not mitre:
        for x, turn in ((x0, 1), (x1, -1)):
            k.poly([(x, -d, z) for d, z in prof][::turn] + [(x, 0, prof[-1][1]), (x, 0, prof[0][1])][::turn], sheet) if turn > 0 else \
                k.poly([(x, 0, prof[0][1]), (x, 0, prof[-1][1])] + [(x, -d, z) for d, z in reversed(prof)], sheet)


def coffer(k, x0, x1, z0, z1, y, sheet=WHITE, inner=None, steps=2, step=0.035, deep=0.014):
    """A panel that steps back towards its middle."""
    for i in range(steps):
        a, d = i * step, y + deep * (steps - i)
        surround(k, x0 + a + step, x1 - a - step, z0 + a + step, z1 - a - step, step, 0.0, d, sheet, 0.004)
    a = steps * step
    k.box((x0 + a, -y, z0 + a), (x1 - a, 0, z1 - a), inner or sheet, 0)


def arc(k, c, rad, a0, a1, wide, y0, y1, sheet, n=None):
    """A flat curved bar, for relief: centre (x, z), degrees, standing from y0 out to y1."""
    n = n or max(3, int(abs(a1 - a0) / 9))
    ts = [math.radians(a0 + (a1 - a0) * i / n) for i in range(n + 1)]

    def p(t, r, y):
        return Vector((c[0] + math.cos(t) * r, -y, c[1] + math.sin(t) * r))
    a, b = rad - wide / 2, rad + wide / 2
    c_ = min(wide * 0.25, (y1 - y0) * 0.5)
    for s, t in zip(ts, ts[1:]):
        k.poly([p(s, a + c_, y1), p(s, b - c_, y1), p(t, b - c_, y1), p(t, a + c_, y1)], sheet)
        k.poly([p(s, b - c_, y1), p(s, b, y0), p(t, b, y0), p(t, b - c_, y1)], sheet)
        k.poly([p(t, a + c_, y1), p(t, a, y0), p(s, a, y0), p(s, a + c_, y1)], sheet)
    for t, turn in ((ts[0], 1), (ts[-1], -1)):
        k.poly([p(t, a, y0), p(t, b, y0), p(t, b - c_, y1), p(t, a + c_, y1)][::turn], sheet)


def frieze(k, x0, x1, z, h, y, sheet=GOLD, every=0.25):
    """The running ornament: a ring with its small body, and three bars, over and over."""
    n = max(1, round((x1 - x0) / every))
    w = (x1 - x0) / n
    for i in range(n):
        c = x0 + w * (i + 0.5)
        arc(k, (c, z), h * 0.36, 40, 390, h * 0.10, y, y + 0.012, sheet, 20)
        k.lump((c + h * 0.36 * math.cos(math.radians(15)), -y - 0.008, z + h * 0.36 * math.sin(math.radians(15))), (h * 0.09,) * 3, sheet, 0, 0, 1)
        k.disc((c, -y - 0.004, z), (0, -1, 0), h * 0.12, 0.012, sheet, 10)
        for j in (-1, 0, 1):
            k.box((x0 + w * i - 0.006 + (0.001 if i == 0 and x0 <= -0.5 else 0), -y - 0.012, z + j * h * 0.26 - 0.012), (x0 + w * i + 0.02, -y, z + j * h * 0.26 + 0.012), sheet, 0.002)


def dentils(k, x0, x1, z0, z1, y0, y1, sheet=WHITE, every=0.1):
    n = round((x1 - x0) / every)
    for i in range(n):
        x = x0 + (x1 - x0) * (i + 0.5) / n
        k.box((x - every * 0.3, -y1, z0), (x + every * 0.3, -y0, z1), sheet, 0.004)


def lantern(k, at, s=1.0, metal=GOLD, glow="TN_Warm_Glow"):
    """A lamp with its glass and the small light in it, out from a wall on an arm. Origin: on the wall."""
    x, y, z = at
    k.disc((x, y - 0.012, z), (0, 1, 0), 0.055 * s, 0.024, metal, 14)
    k.tube([(x, y - 0.02, z), (x, y - 0.10 * s, z + 0.05 * s), (x, y - 0.17 * s, z + 0.02 * s), (x, y - 0.17 * s, z - 0.02 * s)], 0.011 * s, metal, 8)
    c = (x, y - 0.17 * s, z - 0.34 * s)
    k.turned(c, [(0.02 * s, -0.03 * s), (0.045 * s, 0), (0.05 * s, 0.03 * s)], metal, 8)
    k.turned(c, [(0.05 * s, 0.262 * s), (0.095 * s, 0.27 * s), (0.055 * s, 0.31 * s), (0.02 * s, 0.33 * s)], metal, 8)
    for i in range(8):
        t = TAU * i / 8
        k.tube([(c[0] + math.cos(t) * 0.05 * s, c[1] + math.sin(t) * 0.05 * s, c[2] + 0.03 * s), (c[0] + math.cos(t) * 0.066 * s, c[1] + math.sin(t) * 0.066 * s, c[2] + 0.265 * s)], 0.0045 * s, metal, 5)
    k.turned(c, [(0.044 * s, 0.03 * s), (0.058 * s, 0.262 * s)], GLASS, 8)
    k.lump((c[0], c[1] - 0.0, c[2] + 0.13 * s), (0.056 * s, 0.056 * s, 0.03 * s), glow, 0, 0, 1)


def orbits(k, c, s, y, seed=0):
    """A relief of worlds on their orbits: what the Concord puts on its walls."""
    r = random.Random(seed)
    for i, rad in enumerate((0.24, 0.42, 0.60, 0.80)):
        a = r.uniform(0, 360)
        arc(k, c, rad * s, a, a + r.uniform(230, 330), 0.022 * s + 0.004, y, y + 0.012, (GOLD, WHITE, WHITE, GOLD)[i])
        t = math.radians(a - 18)
        k.lump((c[0] + math.cos(t) * rad * s, -y - 0.008, c[1] + math.sin(t) * rad * s), ((0.045 + 0.012 * i) * s,) * 3, (GOLD, WHITE)[i % 2], 0, 0, 2)
    k.lump((c[0], -y - 0.006, c[1]), (0.10 * s, 0.05 * s, 0.10 * s), GOLD, 0, 0, 2)
    for i in range(24):
        t = math.tau * i / 24
        a, b = (0.89, 0.97) if i % 2 else (0.87, 1.0)
        w = Vector((math.cos(t), 0, math.sin(t)))
        side = Vector((-w.z, 0, w.x)) * 0.012 * s
        o = Vector((c[0], -y - 0.008, c[1]))
        k.poly([o + w * a * s - side, o + w * b * s, o + w * a * s + side], WHITE)


def flutes(k, x0, x1, z0, z1, y, n=5, sheet=WHITE):
    """Square-cut fins side by side, deep dark between them, broken at uneven heights as cooling fins are."""
    w = (x1 - x0) / n
    k.box((x0, -y - 0.004, z0), (x1, -y + 0.004, z1), RUBBER, 0)
    for i in range(n):
        x = x0 + w * (i + 0.5)
        at = z0 + (z1 - z0) * (0.34 + 0.3 * ((i * 0.382 + z0) % 1))
        d = y + w * (0.55 if i % 2 else 0.35)
        k.box((x - w * 0.36, -d, z0), (x + w * 0.36, -y, at - 0.012), sheet, w * 0.1)
        k.box((x - w * 0.36, -d, at + 0.012), (x + w * 0.36, -y, z1), sheet, w * 0.1)


def grille(k, x0, x1, z0, z1, y):
    k.box((x0, -y + 0.03, z0), (x1, -y + 0.04, z1), RUBBER, 0)
    surround(k, x0, x1, z0, z1, 0.025, y - 0.04, y + 0.012, GREY, 0.004)
    n = int((z1 - z0) / 0.05)
    for i in range(n):
        z = z0 + (z1 - z0) * (i + 0.5) / n
        k.box((x0, -y - 0.002, z - 0.012), (x1, -y + 0.02, z + 0.006), GREY, 0.002, rx(-28))


__all__ = [n for n in globals() if not n.startswith("_")]
