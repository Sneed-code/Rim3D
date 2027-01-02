"""Shared fine shapes of the district kit: soft-cornered openings, moulded frames, sashes, sills, lamps with a bulb inside, clocks.

Every building of the city should take its windows, lamps and clocks from here, so that nothing reads as a square cut-out.
LOD says for which distance a piece is being made (0 close .. 3 far): the helpers then leave out what cannot be seen, which
keeps a far window at a handful of faces with the right outline instead of a chewed-up one. Metres, Z up, fronts look along -Y.
"""
import math

LOD = 0
TAU = 2 * math.pi


# ---- outlines ---------------------------------------------------------------------------------------------------------

def outline(x0, x1, z0, z1, r=.05, rise=0.0, n=3):
    """Corner points of an opening, seen from the front, turning left: soft corners, or a head that rises in an arc."""
    if LOD >= 2:
        r, rise_steps = 0, 4
    else:
        rise_steps = 10 if LOD == 0 else 6
        r, n = (r, n) if LOD == 0 else (r, 1)
    pts = []

    def corner(cx, cz, a0):
        if r <= 0:
            pts.append((cx, cz))
            return
        for k in range(n + 1):
            a = a0 + math.pi / 2 * k / n
            pts.append((cx + r * math.cos(a), cz + r * math.sin(a)))
    corner(x0 + r, z0 + r, math.pi)
    corner(x1 - r, z0 + r, 1.5 * math.pi)
    if rise > 0:
        half = (x1 - x0) / 2
        big = (half * half + rise * rise) / (2 * rise)
        g = math.asin(min(1.0, half / big))
        if rise > half:
            g = math.pi - g
        for k in range(rise_steps + 1):
            a = g - 2 * g * k / rise_steps
            pts.append(((x0 + x1) / 2 + big * math.sin(a), z1 - big + big * math.cos(a)))
    else:
        corner(x1 - r, z1 - r, 0)
        corner(x0 + r, z1 - r, math.pi / 2)
    return pts


def inset(pts, by):
    """The outline moved inwards by a distance, corners mitred."""
    out, n = [], len(pts)
    for i in range(n):
        (ax, az), (bx, bz), (cx, cz) = pts[i - 1], pts[i], pts[(i + 1) % n]
        ux, uz, vx, vz = bx - ax, bz - az, cx - bx, cz - bz
        lu, lv = math.hypot(ux, uz) or 1, math.hypot(vx, vz) or 1
        nx, nz = -uz / lu - vz / lv, ux / lu + vx / lv
        l = math.hypot(nx, nz) or 1
        nx, nz = nx / l, nz / l
        c = max(.35, nx * -uz / lu + nz * ux / lu)
        out.append((bx + nx * by / c, bz + nz * by / c))
    return out


def sweep(m, pts, profile, y, mat, col=(1, 1, 1)):
    """A moulding round an outline. profile: (how far in, how far out from y towards the street), from outside to inside."""
    rings = [([(x, z) for x, z in inset(pts, a)] if a else pts, y - o) for a, o in profile]
    n = len(pts)
    for (ra, ya), (rb, yb) in zip(rings, rings[1:]):
        for i in range(n):
            j = (i + 1) % n
            m.face([(ra[i][0], ya, ra[i][1]), (ra[j][0], ya, ra[j][1]), (rb[j][0], yb, rb[j][1]), (rb[i][0], yb, rb[i][1])], mat, col)


def pane(m, pts, y, mat, shift=0.0):
    """Glass that fills an outline; its UVs are metres, sideways from the middle of the room and up from the floor."""
    b = len(m.v)
    m.v += [(x, y, z) for x, z in pts]
    m.f.append(tuple(range(b, b + len(pts))))
    m.m.append(m.mat(mat))
    m.c.append((1, 1, 1))
    m.uv.append([(x - shift, z) for x, z in pts])
    m.smooth.append(False)


def head_fill(m, x0, x1, z1, rise, r, y, t, mat):
    """Wall between a square opening and its soft corners or arched head, reveals included."""
    if LOD >= 2 and rise <= 0:
        return
    pts = outline(x0, x1, z1 - max(rise, r) - 1.0, z1, r, rise)
    top = [p for p in pts if p[1] > z1 - max(rise, r) - .001]
    top.sort(key=lambda p: -p[0])
    for (ax, az), (bx, bz) in zip(top, top[1:]):
        m.face([(bx, y, bz), (ax, y, az), (ax, y, z1 + .001), (bx, y, z1 + .001)], mat)
        m.face([(ax, y, az), (bx, y, bz), (bx, y + t, bz), (ax, y + t, az)], mat)


def muntin(m, x0, x1, z0, z1, y, out, mat):
    """Glazing bar with bevelled sides (3 faces); upright or level by its proportions."""
    if x1 - x0 < z1 - z0:
        b = (x1 - x0) * .28
        q = [(x0, y), (x0 + b, y - out), (x1 - b, y - out), (x1, y)]
        for (ax, ay), (bx, by) in zip(q, q[1:]):
            m.face([(ax, ay, z0), (bx, by, z0), (bx, by, z1), (ax, ay, z1)], mat)
    else:
        b = (z1 - z0) * .28
        q = [(z0, y), (z0 + b, y - out), (z1 - b, y - out), (z1, y)]
        for (az, ay), (bz, by) in zip(q, q[1:]):
            m.face([(x0, ay, az), (x1, ay, az), (x1, by, bz), (x0, by, bz)], mat)


FRAME = {0: [(0, -.04), (0, .016), (.007, .024), (.036, .024), (.048, .01), (.05, -.012)], 1: [(0, -.04), (0, .022), (.04, .022), (.05, -.012)],
         2: [(0, .015), (.05, .0)], 3: [(0, .0), (.05, .0)]}
SASH = {0: [(0, -.012), (.004, .012), (.03, .012), (.036, -.008)], 1: [(0, .008), (.036, -.008)]}


def window(m, x0, x1, z0, z1, y, panes=2, rise=0.0, r=.05, frame="FRAME", glass="LITWIN", transom=.72, shift=None):
    """Outer frame, a sash for each pane with its own edge, a transom bar, a handle, and the lit room behind the glass."""
    pts = outline(x0, x1, z0, z1, r, rise)
    shift = (x0 + x1) / 2 if shift is None else shift
    sweep(m, pts, FRAME[LOD], y, frame)
    pane(m, inset(pts, .05) if LOD < 3 else inset(pts, .04), y + .03, glass, shift)
    if LOD >= 3:
        if panes > 1:
            x = (x0 + x1) / 2
            m.face([(x - .025, y, z0), (x + .025, y, z0), (x + .025, y, z1), (x - .025, y, z1)], frame)
        return
    f = .046
    zt = z0 + (z1 - z0) * transom if transom else z1 - max(rise, 0) - f
    if transom:
        muntin(m, x0 + f, x1 - f, zt - .024, zt + .024, y + .03, .042, frame)
    for i in range(1, panes):
        x = x0 + (x1 - x0) * i / panes
        muntin(m, x - .024, x + .024, z0 + f, z1 - (rise * .25 if rise else f), y + .03, .046, frame)
    if LOD >= 2:
        return
    for i in range(panes):
        a, b = x0 + (x1 - x0) * i / panes + (f if i == 0 else .024), x0 + (x1 - x0) * (i + 1) / panes - (f if i == panes - 1 else .024)
        sweep(m, [(a, z0 + f), (b, z0 + f), (b, zt - .024), (a, zt - .024)], SASH[LOD], y + .024, frame)
        if LOD == 0:
            h = b - .018 if i % 2 == 0 else a + .018
            zh = z0 + (zt - z0) * .45
            m.box(h - .011, h + .011, y + .002, y + .013, zh - .045, zh + .045, "STEEL")
            m.tube([(h, y + .004, zh), (h, y - .028, zh), (h, y - .03, zh - .075)], .0065, "STEEL", 6)
            for z in (z0 + f + .14, zt - .16):  # hinges
                q = x0 + f - .004 if i % 2 == 0 else x1 - f + .004
                if i in (0, panes - 1):
                    m.tube([(q, y - .018, z), (q, y - .018, z + .07)], .008, "STEEL", 6)


def bevel_box(m, x0, x1, y0, y1, z0, z1, mat, b=.02, col=(1, 1, 1)):
    """A box with its vertical and top edges broken, so light catches them."""
    if LOD >= 2 or min(x1 - x0, y1 - y0, z1 - z0) < 2.2 * b:
        m.box(x0, x1, y0, y1, z0, z1, mat, col)
        return
    b = min(b, min(x1 - x0, y1 - y0) / 4.2)  # on a thinner one the corners of the top would cross
    p = lambda o, z: [(x0 + o, y0, z), (x1 - o, y0, z), (x1, y0 + o, z), (x1, y1 - o, z), (x1 - o, y1, z), (x0 + o, y1, z), (x0, y1 - o, z), (x0, y0 + o, z)]
    lo, hi = p(b, z0), p(b, z1 - b)
    q = [(x + (b if x < (x0 + x1) / 2 else -b), y + (b if y < (y0 + y1) / 2 else -b), z1) for x, y, _ in hi]
    for a, c in ((lo, hi), (hi, q)):
        for k in range(8):
            m.face([a[k], a[(k + 1) % 8], c[(k + 1) % 8], c[k]], mat, col)
    m.face(q, mat, col)
    m.face([(x0 + b, y0, z0), (x0, y0 + b, z0), (x0, y1 - b, z0), (x0 + b, y1, z0), (x1 - b, y1, z0), (x1, y1 - b, z0), (x1, y0 + b, z0), (x1 - b, y0, z0)], mat, col)


def sill(m, x0, x1, z, y, out=.1, mat="CONC", brackets=0):
    """Sloping sill with a rounded nose and a drip edge under it; z is its top at the glass."""
    if LOD >= 2:
        prof = [(y, z), (y - out, z - .02), (y - out, z - .07), (y, z - .07)]
    else:
        prof = [(y, z), (y - out + .02, z - .016), (y - out + .006, z - .021), (y - out, z - .034), (y - out + .004, z - .05), (y - out + .02, z - .056),
                (y - out + .026, z - .072), (y, z - .078)]
    for (ay, az), (by, bz) in zip(prof, prof[1:]):
        m.face([(x0, by, bz), (x1, by, bz), (x1, ay, az), (x0, ay, az)], mat)
    for x, turn in ((x0, 1), (x1, -1)):
        q = [(x, a, b) for a, b in prof]
        m.v += q
        b = len(m.v) - len(q)
        ids = tuple(range(b, b + len(q)))
        m.f.append(ids if turn > 0 else ids[::-1])
        m.m.append(m.mat(mat))
        m.c.append((1, 1, 1))
        m.uv.append([(0, 0)] * len(q))
        m.smooth.append(False)
    if LOD == 0:
        for k in range(brackets):
            x = x0 + .1 + (x1 - x0 - .2) * k / max(1, brackets - 1)
            q = [(y, z - .078), (y - out * .75, z - .078), (y - out * .7, z - .1), (y - out * .28, z - .13), (y, z - .2)]
            for s in (-1, 1):
                p = [(x + s * .03, a, b) for a, b in q]
                b0 = len(m.v)
                m.v += p
                ids = tuple(range(b0, b0 + 5))
                m.f.append(ids if s < 0 else ids[::-1])
                m.m.append(m.mat(mat))
                m.c.append((1, 1, 1))
                m.uv.append([(0, 0)] * 5)
                m.smooth.append(False)
            for (ay, az), (by, bz) in zip(q[1:], q[2:]):
                m.face([(x - .03, by, bz), (x + .03, by, bz), (x + .03, ay, az), (x - .03, ay, az)], mat)


ARCHITRAVE = {0: [(0, 0), (0, .05), (.012, .066), (.05, .066), (.058, .052), (.09, .052), (.1, .04), (.1, -.004)], 1: [(0, 0), (.006, .06), (.09, .055), (.1, -.004)],
              2: [(0, 0), (.01, .06), (.1, .05)], 3: [(0, .05), (.1, .05)]}


def architrave(m, x0, x1, z0, z1, y, mat="CONC", w=.1, rise=0.0, r=.05, proud=1.0):
    """Moulded surround outside an opening x0..x1, z0..z1: its inner edge is exactly the opening's outline."""
    pts = outline(x0, x1, z0, z1, r, rise)
    sweep(m, pts, [(-a * w / .1, o * proud) for a, o in ARCHITRAVE[LOD][::-1]], y, mat)


# ---- weather ----------------------------------------------------------------------------------------------------------

NEVER_OLD = {"LITWIN", "LITPANE", "PANE", "GOODS", "LEAF", "FISH", "CLOTH", "TARP", "AWNING", "DARK", "INTERIOR", "MOSS"}
RUNOFF, WORN, NOTHING = (.1, .6, 3.0), .8, 1.0


def wear(v, faces, mats, names, smooth):
    """How the weather gets at a shape, one number for every corner of every face, kept in the vertex colours' alpha:
    1 nothing; .8 a broken edge that hands and carts rub bare; .1 to .6 a wall below something that drips, 0 to 3 m under it.
    Found from the shape alone, so every piece ages the same way: streaks start under its own sills, slabs and copings."""
    import numpy as np
    out = [[NOTHING] * len(f) for f in faces]
    v = np.array(v, dtype=float)
    ledges, walls = [], []
    for i, f in enumerate(faces):
        if names[mats[i]] in NEVER_OLD or len(f) < 3:
            continue
        p = v[list(f)]
        n = np.zeros(3)
        for a, b in zip(p, np.roll(p, -1, 0)):
            n += np.cross(a - p[0], b - p[0])
        area = np.linalg.norm(n) / 2
        if area < 1e-6:
            continue
        n /= 2 * area
        side = max(np.linalg.norm(np.roll(p, -1, 0) - p, axis=1))
        if not smooth[i] and side > .06 and .002 < area / side < .024:
            out[i] = [WORN] * len(f)
        elif abs(n[2]) < .2 and np.ptp(p[:, 2]) > .15 and area > .03 and not smooth[i]:
            walls.append((i, p, n))
        if n[2] < -.7 and side > .15:
            ledges.append(p)
    low, high, span = RUNOFF
    if ledges:  # all as one block of numbers, short faces filled up with their last corner, so each wall looks at all at once
        most = max(len(q) for q in ledges)
        block = np.array([np.concatenate([q, np.repeat(q[-1:], most - len(q), 0)]) for q in ledges])
        tops = block[:, :, 2].max(1)
    for i, p, n in walls:
        along = np.array([-n[1], n[0], 0])
        a0, a1 = min(p @ along), max(p @ along)
        top, best = max(p[:, 2]), None
        if ledges:
            some = np.nonzero((tops <= top + .6) & (tops >= top - .2))[0]
            if len(some):
                q = block[some]
                far, to = (q - p[0]) @ n, q @ along
                over = (far.max(1) >= .03) & (far.min(1) <= .04) & (np.minimum(a1, to.max(1)) - np.maximum(a0, to.min(1)) > .5 * (a1 - a0))
                best = tops[some][over].min() if over.any() else None
        if best is None:
            if top < 2.6 or names[mats[i]] != "FINISH":
                continue
            best = top + .7  # the floor above drips too, but less
        out[i] = [low + (high - low) * min(max(best - z, 0.0), span) / span for z in p[:, 2]]
    return out


# ---- lamps ------------------------------------------------------------------------------------------------------------

def turned(m, x, y, z, profile, mat, n=16, axis="z"):
    """Turned shape with metric UVs from bottom (0) to top (1); axis 'y' turns it to face the street."""
    if LOD:
        n = max(4, n >> LOD)
        profile = profile if LOD == 1 else [profile[0], *profile[2:-1:3 * LOD - 3], profile[-1]] if len(profile) > 4 else profile
    k = len(profile) - 1

    def at(u, v):
        r, h = profile[round(v * k)]
        c, s = r * math.cos(TAU * u), r * math.sin(TAU * u)
        return (x + c, y + s, z + h) if axis == "z" else (x + c, y - h, z + s)
    m.grid(at, n, k, mat)


def shade(m, x, y, z, r, h, mat="SHADE", n=20):
    """Tin lamp shade, open below, with an inside."""
    out = [(1, 0), (1.015, .06), (.98, .12), (.66, .58), (.24, .9), (.14, 1.0), (0, 1.02)]
    turned(m, x, y, z, [(p * r * .97, q * h * .96) for p, q in out[::-1]] + [(p * r, q * h) for p, q in out], mat, n)


def ring(m, x, y, z, r, t, mat, n=20, k=6):
    m.tube([(x + r * math.cos(TAU * i / n), y + r * math.sin(TAU * i / n), z) for i in range(n + 1)], t, mat, k)


PEAR = [(.0, 0), (.28, .02), (.52, .1), (.68, .24), (.74, .4), (.68, .56), (.52, .72), (.38, .84), (.33, 1.0)]


def bulb(m, x, y, z, r, h, n=14, glass="BULBGLASS", cap="RUST"):
    """Pear-shaped glass bulb hanging with its foot at z, in a ribbed socket."""
    turned(m, x, y, z - h, [(p * r / .74, q * h) for p, q in PEAR], glass, n)
    turned(m, x, y, z, [(r * .46, 0), (r * .52, h * .03), (r * .46, h * .08), (r * .52, h * .13), (r * .46, h * .18), (r * .52, h * .23), (r * .5, h * .4), (r * .3, h * .47), (0, h * .48)], cap, max(8, n - 4))


def street_lamp(m, H=6.2, reach=1.6):
    """Cast foot with a hatch and bolts, collars, a tapering shaft, a swept arm with a brace and a smooth head with a glass bowl."""
    turned(m, 0, 0, 0, [(.24, 0), (.24, .03), (.2, .05), (.185, .09), (.17, .12), (.165, .62), (.18, .66), (.185, .7), (.16, .74), (.12, .82), (.1, .9), (.105, .93), (.115, .95), (.105, .98), (.088, 1.01),
                         (.078, 1.6)], "IRON", 20)
    turned(m, 0, 0, 1.6, [(.078, 0), (.062, 2.1), (.074, 2.12), (.078, 2.16), (.074, 2.2), (.06, 2.22), (.048, H - 1.75), (.062, H - 1.73), (.066, H - 1.69), (.058, H - 1.65), (.05, H - 1.6)], "RUST", 16)
    for k in range(8):  # flutes on the foot
        a = TAU * (k + .5) / 8
        m.tube([(.168 * math.cos(a), .168 * math.sin(a), .16), (.168 * math.cos(a), .168 * math.sin(a), .58)], .013, "IRON", 5)
    for k in range(4):
        a = TAU * (k + .5) / 4
        turned(m, .212 * math.cos(a), .212 * math.sin(a), .03, [(.022, 0), (.022, .018), (.012, .02), (.012, .042), (0, .044)], "STEEL", 6)
    m.box(-.055, .055, -.176, -.15, .24, .5, "FRAME")  # hatch with a lock
    m.ball(.03, -.178, .37, .009, .006, .009, "STEEL", 8, 5)
    # Arm: rises out of the shaft and levels off over the road, with a thinner one under it and a tie.
    top = [(0, -reach * t, H + .1 + .46 * math.sin(min(1, t * 1.15) * math.pi / 2)) for t in [k / 14 for k in range(15)]]
    m.tube([(0, 0, H - .05)] + top, [.047] + [.042 - .012 * k / 14 for k in range(15)], "RUST", 10)
    low = [(0, -reach * .52 * t, H - .75 + (.46 * math.sin(.52 * 1.15 * math.pi / 2) + .82) * t ** 1.7) for t in [k / 10 for k in range(11)]]
    m.tube(low, .017, "RUST", 7)
    m.tube([(0, -.012 - .13 * math.sin(k * .52), H - .28 + .13 * math.cos(k * .52) * (1 - k / 16)) for k in range(12)], .012, "RUST", 6)
    for z in (H - .72, H - .1):
        turned(m, 0, 0, z, [(.055, 0), (.066, .01), (.066, .05), (.055, .06)], "IRON", 14)
    turned(m, 0, 0, H - .02, [(.05, 0), (.058, .03), (.045, .1), (.02, .15), (.026, .18), (0, .21)], "IRON", 12)
    # Head: a smooth pressed shell, cooling fins, a rim with clips, a ribbed glass bowl with the light inside.
    cy, cz = -reach - .3, H + .52
    L, W = .4, .17

    def shell(u, v):
        a, b = TAU * u, v * math.pi / 2
        s = 1 - .22 * max(0, math.sin(a))  # narrower at the arm
        return W * s * math.cos(a) * math.cos(b) ** .7, cy + L * math.sin(a) * math.cos(b) ** .8, cz + .125 * math.sin(b)
    m.grid(shell, 24, 6, "LAMPSHELL")

    def rim(u, v):
        a = TAU * u
        s = 1 - .22 * max(0, math.sin(a))
        g, dz = ((1.0, .006), (1.05, 0), (1.05, -.022), (.9, -.026))[round(v * 3)]
        return W * s * g * math.cos(a), cy + L * g * math.sin(a), cz + dz
    m.grid(rim, 24, 3, "IRON")

    def bowl(u, v):
        a, b = TAU * u, v * math.pi / 2
        s = (1 - .22 * max(0, math.sin(a))) * (1 + .012 * (-1) ** round(u * 24))
        return W * .88 * s * math.cos(a) * math.cos(b) ** .6, cy + L * .87 * math.sin(a) * math.cos(b) ** .6, cz - .02 - .085 * math.sin(b)
    m.grid(lambda u, v: bowl(u, 1 - v), 24, 6, "LAMPGLASS")
    for k in range(5):
        y = cy + .1 - .07 * k
        m.box(-.075, .075, y - .008, y + .008, cz + .085, cz + .138, "LAMPSHELL")
    turned(m, 0, cy - .22, cz + .08, [(.026, 0), (.026, .05), (.018, .065), (0, .07)], "CERAMIC", 10)  # light sensor
    for s in (-1, 1):
        m.box(s * W * 1.0 - .012, s * W * 1.0 + .012, cy - .03, cy + .03, cz - .035, cz + .02, "STEEL")
    # What hangs on every post: a cable box with a pipe, a banner arm, a number plate.
    m.box(-.1, .1, -.17, -.075, 2.25, 2.62, "FRAME")
    m.box(-.112, .112, -.182, -.16, 2.6, 2.63, "FRAME")
    m.ball(.07, -.174, 2.42, .008, .006, .014, "STEEL", 6, 4)
    m.tube([(.05, -.1, 2.25), (.055, -.09, 1.9), (.06, -.075, .9)], .012, "CABLE", 6)
    for z in (1.15, 1.75, 2.15):
        turned(m, 0, 0, z, [(.082, 0), (.086, .004), (.086, .02), (.082, .024)], "STEEL", 12)
    m.box(-.05, .05, -.094, -.084, 1.82, 1.94, "CERAMIC")
    m.tube([(.05, 0, 4.4), (.62, 0, 4.4)], .013, "IRON", 6)
    m.ball(.64, 0, 4.4, .022, .022, .022, "IRON", 8, 6)
    return cy, cz


# ---- clocks -----------------------------------------------------------------------------------------------------------

def lettering(m, text, x, y, z, size, depth, mat, bevel=.0):
    """Raised letters or figures standing upright on a wall that faces -y, centred on x, z."""
    import bpy
    cu = bpy.data.curves.new("t", "FONT")
    cu.body, cu.size, cu.align_x, cu.align_y = text, size, "CENTER", "CENTER"
    cu.extrude, cu.bevel_depth, cu.resolution_u = depth / 2, bevel, 3 if LOD == 0 else 1
    ob = bpy.data.objects.new("t", cu)
    me = ob.to_mesh()
    xs = [v.co.x for v in me.vertices]
    zs = [v.co.y for v in me.vertices]
    ox, oz = (min(xs) + max(xs)) / 2, (min(zs) + max(zs)) / 2
    b = len(m.v)
    m.v += [(x + v.co.x - ox, y - depth / 2 - v.co.z, z + v.co.y - oz) for v in me.vertices]
    k = m.mat(mat)
    for p in me.polygons:
        m.f.append(tuple(b + i for i in p.vertices))
        m.m.append(k)
        m.c.append((1, 1, 1))
        m.uv.append([(0, 0)] * len(p.vertices))
        m.smooth.append(False)
    ob.to_mesh_clear()
    bpy.data.objects.remove(ob)
    bpy.data.curves.remove(cu)


def clock_face(m, x, y, z, R, hour=7.0, minute=8.0, metal="IRON", rim="HALLGOLD", figures=True):
    """A public clock on a wall at y that faces -y; R is the radius of the glass. Domed opal glass lit from behind, a leaded
    web that holds it, a raised chapter ring with figures and minute blocks, a turned rim with bolts, shaped hands with a boss."""
    fine = LOD == 0
    n = 72 if fine else 36 if LOD == 1 else 20
    k = 6 if LOD < 2 else 1

    def glass(u, v):
        r = R * (1 - v)
        a = TAU * u
        return x + r * math.cos(a), y - .02 * R - .05 * R * (1 - (r / R) ** 2), z + r * math.sin(a)
    b = len(m.uv)
    m.grid(glass, n, k, "DIALGLASS")
    for f in range(b, len(m.uv)):  # UV: across the dial, 0..1
        m.uv[f] = [((m.v[i][0] - x) / (2 * R) + .5, (m.v[i][2] - z) / (2 * R) + .5) for i in m.f[f]]

    def on(r, a, up=0.0):
        """Point on the dial at clock angle a, a little above the glass."""
        return x + r * math.sin(a), y - .02 * R - .05 * R * (1 - (r / R) ** 2) - up, z + r * math.cos(a)
    prof = [(1.0, -.02), (1.0, .055), (1.015, .075), (1.045, .085), (1.075, .075), (1.09, .055), (1.12, .05), (1.13, .07), (1.17, .075), (1.2, .06), (1.21, .0)]
    if LOD >= 2:
        prof = [(1.0, .0), (1.03, .085), (1.18, .07), (1.21, 0)]
    turned(m, x, y, z, [(p * R, q * R) for p, q in prof[::-1]], rim, n, "y")
    marks = [(a, a % 5 == 0) for a in range(60)] if LOD < 2 else [(a, True) for a in range(0, 60, 5)]
    for q, big in marks:
        a = TAU * q / 60
        w, r0, r1, up = (.018, .885, .965, .012) if big else (.006, .915, .955, .008)
        t = [on(r * R, a, u * R) for r, u in ((r0, up), (r1, up))]
        c, s = math.cos(a) * w * R, math.sin(a) * w * R
        p = [(t[0][0] - c, t[0][1], t[0][2] + s), (t[0][0] + c, t[0][1], t[0][2] - s), (t[1][0] + c, t[1][1], t[1][2] - s), (t[1][0] - c, t[1][1], t[1][2] + s)]
        m.face(p, metal)
        if big and LOD < 2:
            for i in range(4):
                j = (i + 1) % 4
                m.face([(p[i][0], p[i][1] + up * R, p[i][2]), (p[j][0], p[j][1] + up * R, p[j][2]), p[j], p[i]], metal)
    if LOD < 2:
        for r in (.36, .6, .88, .975):  # the web of lead between the panes of opal glass
            m.tube([on(r * R, TAU * i / n, .004 * R) for i in range(n + 1)], (.0055 if r < .8 else .008) * R, metal, 4 if not fine else 5)
        for q in range(12):
            a = TAU * (q + .5) / 12
            m.tube([on(r * R, a, .003 * R) for r in (.36, .6, .75, .88)], .0045 * R, metal, 4)
        for q in range(6):
            a = TAU * q / 6
            m.tube([on(r * R, a, .003 * R) for r in (.08, .2, .36)], .0045 * R, metal, 4)
    if fine:
        for q in range(24):  # bolts round the rim
            a = TAU * (q + .5) / 24
            m.ball(x + 1.105 * R * math.sin(a), y - .056 * R, z + 1.105 * R * math.cos(a), .013 * R, .012 * R, .013 * R, metal, 7, 4)
    if figures and LOD < 2:
        for q in range(1, 13):
            a = TAU * q / 12
            p = on(.74 * R, a, .008 * R)
            lettering(m, str(q), p[0], p[1], p[2], .23 * R, .022 * R, metal)
    # Hands: a leaf with a ridge down its middle, a round eye, a tail with a weight.
    for turn, l, w, up in ((TAU * (hour + minute / 60) / 12, .56, .05, .05), (TAU * minute / 60, .9, .033, .075)):
        s, c = math.sin(turn), math.cos(turn)

        def at(r, d, h):
            return x + (r * s + d * c) * R, y - (.07 + h) * R, z + (r * c - d * s) * R
        line = [(-.2, w * .9), (-.13, w * .5), (0, w * .75), (l * .2, w * .45), (l * .62, w), (l * .74, w * .8), (l * .94, w * .22), (l, .004)]
        for (r0, w0), (r1, w1) in zip(line, line[1:]):
            m.face([at(r0, 0, up), at(r1, 0, up), at(r1, -w1, up - .014), at(r0, -w0, up - .014)][::-1], metal)
            m.face([at(r0, w0, up - .014), at(r1, w1, up - .014), at(r1, 0, up), at(r0, 0, up)][::-1], metal)
    turned(m, x, y - .07 * R, z, [(.06 * R, 0), (.055 * R, .06 * R), (.05 * R, .085 * R), (.03 * R, .1 * R), (0, .105 * R)], rim, 16, "y")
