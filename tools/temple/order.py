"""The great order and the walls of the great temple: columns, capitals, beams, wall bays, the round hall and its dome.

One bay is 6 m wide; columns stand 15 m high with a beam of 2.6 m on them (TempleGen.cpp has the same numbers).
"""
import math

import numpy as np

from shapes import Kit, turn

BAY, ORDER, BEAM, ROUND = 6.0, 15.0, 2.6, 23.0
TOP = ORDER + BEAM


def arc(cx, cz, r, a0, a1, n):
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cz + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


# ---- mouldings: (out, up) from the bottom ---------------------------------------------------------------------------------------------
def torus(o, z0, z1, n=6):
    h = (z1 - z0) / 2
    return [(o + h * math.cos(a), z0 + h + h * math.sin(a)) for a in np.linspace(-math.pi / 2, math.pi / 2, n + 1)]


def cyma(o0, z0, o1, z1, n=6):
    return [(o0 + (o1 - o0) * (t - math.sin(2 * math.pi * t) / (2 * math.pi) * .8), z0 + (z1 - z0) * t) for t in np.linspace(0, 1, n + 1)]


def cornice(o, z, h, reach):
    """A crowning moulding, h high and standing out by reach."""
    return [(o, z), (o + .02, z), *cyma(o + .03, z + .05 * h, o + reach * .45, z + .4 * h), (o + reach * .5, z + .42 * h), (o + reach * .5, z + .62 * h),
            (o + reach * .56, z + .65 * h), *cyma(o + reach * .6, z + .67 * h, o + reach, z + .93 * h), (o + reach, z + h), (o, z + h)]


# ---- the acanthus capital ---------------------------------------------------------------------------------------------------------------
def leaf(k, h, w, base, lean, curl, slot, m):
    """One acanthus leaf standing at the bell: lobed edge, deep midrib and veins, its tip curled over."""
    rows, nv, nu = [], 16, 12
    for i in range(nv + 1):
        t = i / nv
        lobe = 1 - .30 * abs(math.sin(t * math.pi * 3.5)) ** 1.5
        wide = w * (.62 + .55 * math.sin(math.pi * min(1, t * .95 + .12))) * lobe * (1 - max(0, t - .82) * 3.2)
        c = max(0.0, t - .66) / .34
        out = base + lean * t ** 2 + curl * math.sin(c * math.pi * .62) * (1.0 if c else 0)
        z = h * (min(t, .66) + .34 * math.sin(min(1, c) * math.pi * .72) * .86)
        row = []
        for j in range(nu + 1):
            u = j / nu * 2 - 1
            rib = -.10 * w * math.exp(-(u / .13) ** 2)
            vein = .05 * w * math.cos(abs(u) * 9 + t * 21) * (1 - abs(u) * .4)
            cup = -.35 * w * u * u
            row.append((u * wide * .5, -(out + cup * .5 - rib + vein), z))
        rows.append(row)
    leafy = Kit("leaf", k.rng.random())
    leafy.grid(rows, slot)
    back = [[(q[0] * .96, q[1] + .035 * w + .01, q[2]) for q in r] for r in rows]
    leafy.grid(back, slot, flip=True)
    k.join(leafy, m)


def capital(k, z0, r=.80, h=1.75, slot="GT_Pale", half=False):
    """Corinthian: two rings of leaves round a bell, volutes under the corners, a hollow-sided slab on top."""
    bell = [(r * .98, z0), (r * 1.07, z0 + .03), (r * 1.09, z0 + .08), (r * 1.02, z0 + .11), (r * .95, z0 + .13), (r * .93, z0 + .7 * h), (r * 1.18, z0 + .86 * h)]
    k.lathe(bell, slot, 40)
    for ring, (n, hh, off, base) in enumerate(((8, .40, 0, .96), (8, .66, 22.5, .95))):
        for i in range(n):
            leaf(k, hh * h, r * .80, r * base, r * .10, r * .34, slot, turn(i * 45 + off, 0, 0, z0 + .10))
    for i in range(4):  # corner volutes and the smaller pair between them
        a = 45 + 90 * i
        for s in (-1, 1):
            pts, rad = [], []
            for j in range(40):
                t = j / 39
                if t < .45:
                    q = t / .45
                    pts.append((s * (.30 - .22 * q), -(r * 1.0 + r * .42 * q ** 1.7), .50 * h + .36 * h * q))
                else:
                    q = (t - .45) / .55
                    an, ra = math.pi * .5 - q * math.pi * 3.2, .135 * (1 - q * .75)
                    pts.append((s * .08, -(r * 1.42 + .02 + ra * math.cos(an)), .86 * h - .135 + ra * math.sin(an)))
                rad.append(.035 + .02 * min(1, t * 2) - .012 * max(0, t - .5))
            v = Kit("volute")
            v.tube(pts, rad, slot, 7)
            k.join(v, turn(a, 0, 0, z0))
    ab = []
    for i in range(4):  # the slab: four hollow sides between cut corners
        for t in np.linspace(-1, 1, 11):
            d = r * (1.12 + .36 * abs(t) ** 2.2)
            w = r * 1.30 * t
            c, s = math.cos(math.radians(90 * i)), math.sin(math.radians(90 * i))
            ab.append((c * w - s * -d, s * w + c * -d))
    ab = np.array(ab)
    rows = [[(x * q, y * q, z0 + z) for x, y in ab] for q, z in ((.88, .86 * h), (.93, .875 * h), (.95, .90 * h), (.96, .925 * h), (1.0, .95 * h), (1.0, h))]
    k.grid(rows, slot, close_u=True)
    k.poly([(x, y, z0 + h) for x, y in ab], slot, (0, 0, 1))
    k.poly([(x * .88, y * .88, z0 + .86 * h) for x, y in ab], slot, (0, 0, -1))
    for i in range(4):
        fl = Kit("flower", i)
        fl.lathe([(.001, 0), (.16, .02), (.19, .07), (.13, .11), (.07, .10), (.05, .15), (.001, .17)], slot, 20, wobble=lambda t, z, q: q * (1 + .22 * math.cos(t * 5)))
        m = turn(90 * i) @ np.array([[1, 0, 0, 0], [0, 0, -1, -r * 1.13], [0, 1, 0, z0 + .93 * h], [0, 0, 0, 1]], float)
        k.join(fl, m)


def base(k, r=.90, slot="GT_Pale"):
    k.box(-r * 1.32, -r * 1.32, 0, r * 1.32, r * 1.32, .30, slot, .02, "b")
    k.lathe([(r * 1.2, .30), *torus(r * 1.16, .30, .52), (r * 1.12, .54), (r * 1.06, .57), *[(r * (1.02 + .05 * math.cos(t)), .66 - .09 * math.sin(t + .2)) for t in np.linspace(-.6, .8, 4)][::-1],
             (r * 1.08, .74), *torus(r * 1.06, .75, .90), (r * 1.03, .92), (r * 1.02, .97)], slot, 56)


def shaft(k, z0, z1, r0, r1, slot, flutes=0, cut=None):
    """Swollen a little in the lower third, as they all are. cut(angle) gives a broken top."""
    n = 26
    prof = []
    for i in range(n + 1):
        t = i / n
        prof.append((r0 + (r1 - r0) * (t ** 1.7) + .012 * math.sin(math.pi * min(1, t * 1.6)), z0 + (z1 - z0) * t))
    prof[0] = (r0 * 1.05, z0)
    prof.insert(1, (r0 * 1.05, z0 + .07)), prof.insert(2, (r0, z0 + .16))

    def wob(t, z, r):
        if not flutes or z < z0 + .25 or z > z1 - .22:
            return r
        fill = .45 if z < z0 + (z1 - z0) / 3 else 1.0  # the lower third is filled with rods, so shoulders don't chip it
        q = (t * flutes / (2 * math.pi)) % 1.0
        d = max(0.0, 1 - ((q - .5) / .42) ** 2)
        return r - .062 * fill * math.sqrt(d)
    start = len(k.v)
    k.lathe(prof, slot, flutes * 10 if flutes else 56, wobble=wob)
    if cut:
        k.move(start, lambda q: q if q[2] < z0 + .5 else np.array([q[0], q[1], min(q[2], cut(math.atan2(q[1], q[0]), math.hypot(q[0], q[1])))]))


def column(name, slot, flutes):
    k = Kit(name)
    base(k)
    shaft(k, .97, 13.25, .86, .74, slot, flutes)
    capital(k, 13.25)
    return k


def stump():
    k = Kit("GT_ColumnStump")
    base(k)

    def cut(a, r=1.0):
        return 2.75 + .35 * math.sin(a + .6) + .12 * math.sin(3 * a) + .07 * math.sin(7 * a + 1) + .04 * math.sin(17 * a)
    shaft(k, .97, 3.4, .86, .85, "GT_Pale", 24, cut)
    rows = []
    for i in range(9):  # the broken face: rough, higher at one side
        q = 1 - i / 8
        rows.append([(q * .84 * math.cos(a), q * .84 * math.sin(a), cut(a) * q + 2.8 * (1 - q) + (.05 * math.sin(31 * a + i * 9) + .06 * math.sin(11 * a - i * 5)) * (0 < i < 8)) for a in np.linspace(0, 2 * math.pi, 48, endpoint=False)])
    k.grid(rows, "GT_Rough", close_u=True)
    return k


def drum():
    k = Kit("GT_Drum")
    r = .80

    def wob(t, z, q):
        a = (t * 24 / (2 * math.pi)) % 1.0
        chip = .10 * max(0, math.sin(2.3 * t + 1.2 * z)) ** 8 * min(1.0, max(0.0, (q - .66) / .1))
        return q - (.055 * math.sqrt(max(0, 1 - ((a - .5) / .42) ** 2)) if .05 < z < 1.65 else 0) - chip
    k.lathe([(.001, 0), (.12, .0), (.121, .05), (.62, .05), (.66, .0), (r - .04, 0), (r, .04), *[(r, .04 + .27 * i) for i in range(1, 6)], (r, 1.66), (r - .05, 1.7), (.66, 1.7), (.62, 1.65), (.12, 1.65), (.001, 1.65)], "GT_Pale", 240, wobble=wob)
    k.move(0, lambda q: np.array([q[2] - .85, q[1], r - .06 + q[0]]))  # it lies on its side
    return k


# ---- the beam: three bands, a frieze, teeth, brackets, a crown -----------------------------------------------------------------------------
def beam_face(k, x0, x1, o, seg=1, z=ORDER):
    """One face of the beam, o metres in front of the wall line."""
    b = [(-.02, z), (o, z), (o, z + .24), (o + .03, z + .25), (o + .03, z + .52), (o + .06, z + .53), (o + .06, z + .80), *cyma(o + .07, z + .82, o + .17, z + .95), (o + .17, z + .98), (o + .02, z + .98)]
    k.run(b, x0, x1, "GT_Pale", seg, False)
    k.run([(o + .02, z + .98), (o + .02, z + 1.52)], x0, x1, "GT_Red", seg, False)
    c = [(o + .02, z + 1.52), *cyma(o + .05, z + 1.55, o + .13, z + 1.66), (o + .14, z + 1.68), (o + .14, z + 1.86), (o + .17, z + 1.87), (o + .17, z + 2.10), (o + .62, z + 2.10), (o + .62, z + 2.30),
         (o + .65, z + 2.32), *cyma(o + .66, z + 2.34, o + .82, z + 2.56), (o + .82, z + BEAM), (-.05, z + BEAM)]
    k.run(c, x0, x1, "GT_Pale", seg, False)
    n = int(round((x1 - x0) / .20))
    w = (x1 - x0) / n
    for i in range(n):  # teeth
        x = x0 + (i + .5) * w
        k.box(x - w * .3, -(o + .25), z + 1.69, x + w * .3, -(o + .13), z + 1.85, "GT_Pale", .006, "k")
    n = int(round((x1 - x0) / .75))
    w = (x1 - x0) / n
    for i in range(n):  # brackets under the crown, a rose between each two
        x = x0 + (i + .5) * w
        side = [(o + .16, z + 1.88), (o + .24, z + 1.88), (o + .34, z + 1.95), (o + .48, z + 1.96), (o + .56, z + 2.00), (o + .57, z + 2.10), (o + .16, z + 2.10)]
        k.run(side, x - .11, x + .11, "GT_Pale", 1, True)
        fl = Kit("rose", i)
        fl.lathe([(.11, 0), (.12, .02), (.06, .035), (.045, .03), (.03, .05), (.001, .055)], "GT_Gold", 15, wobble=lambda t, q, r: r * (1 + .18 * math.cos(5 * t)))
        k.join(fl, np.array([[1, 0, 0, x + w / 2], [0, -1, 0, -(o + .39)], [0, 0, -1, z + 2.10], [0, 0, 0, 1]], float))


def beam():
    """Over a row of columns: two faces and the underside. Runs along x."""
    k = Kit("GT_Beam")
    beam_face(k, -3, 3, .72)
    other = Kit("other")
    beam_face(other, -3, 3, .72)
    k.join(other, turn(180))
    k.poly([(-3, -.72, ORDER), (3, -.72, ORDER), (3, .72, ORDER), (-3, .72, ORDER)], "GT_Pale", (0, 0, -1))
    soffit = Kit("soffit")
    soffit.frame(-2.0, -.45, 2.0, .45, [(0, 0), (.05, .03), (.10, .03), (.13, 0), (.16, -.02)], "GT_Pale")
    k.join(soffit, np.array([[1, 0, 0, 0], [0, 0, 1, 0], [0, 1, 0, ORDER - .001], [0, 0, 0, 1]], float) @ np.diag([1, 1, 1, 1.0]))
    return k


# ---- walls of the great order -----------------------------------------------------------------------------------------------------------------
def pilaster(k, x0, x1, slot="GT_Pale", o=.28):
    """Half or whole flat column at the wall, x0 to x1."""
    w = x1 - x0
    half = abs(x0) > 2.9 or abs(x1) > 2.9
    b = [(o + .16, 0), (o + .16, .30), *torus(o + .06, .30, .52, 4), (o + .06, .57), (o + .03, .70), *torus(o + .02, .75, .90, 4), (o, .97), (0, .97)]
    k.run(b, x0 - (0 if x0 < -2.9 else .10), x1 + (0 if x1 > 2.9 else .10), "GT_Pale", back=0)
    z0, z1, n = .97, 13.25, 3 if half else 7
    fl = w / n
    k.poly([(x0, 0, z0), (x0, -o, z0), (x0, -o, z1), (x0, 0, z1)], slot, (-1, 0, 0))
    k.poly([(x1, 0, z0), (x1, -o, z0), (x1, -o, z1), (x1, 0, z1)], slot, (1, 0, 0))
    xs, ys = [], []
    for i in range(n):  # shallow flutes
        c, q = x0 + (i + .5) * fl, fl * .36
        for t in np.linspace(-1, 1, 7):
            xs.append(c + q * t), ys.append(-o + .05 * math.sqrt(max(0, 1 - t * t)))
    xs, ys = [x0] + xs + [x1], [-o] + ys + [-o]
    k.grid([[(x, -o, z) for x in xs] for z in (z0, z0 + .2)] + [[(x, y, z) for x, y in zip(xs, ys)] for z in (z0 + .32, z1 - .3)] + [[(x, -o, z) for x in xs] for z in (z1 - .18, z1)], slot)
    # its capital: the leaves of the round one, flattened to the wall
    h = ORDER - z1
    k.run([(o * .9, z1), (o + .06, z1 + .04), (o + .06, z1 + .09), (o - .02, z1 + .13), (o - .02, z1 + .8 * h), (o + .12, z1 + .87 * h)], x0, x1, "GT_Pale", back=0)
    for hh, sh in ((.40, 0), (.66, .5)):
        m = 2 if half else 4
        for i in range(m + (0 if not sh else (0 if half else -1))):
            leaf(k, hh * h, w / m * 1.05, o - .03, .06, .2, "GT_Pale", turn(0, x0 + (i + .5 + sh * (0 if half else 1)) * w / m, 0, z1 + .1))
    k.run([(o + .10, z1 + .86 * h), (o + .20, z1 + .88 * h), (o + .22, z1 + .94 * h), (o + .26, z1 + .95 * h), (o + .26, z1 + h), (o, z1 + h)], x0, x1, "GT_Pale", back=0)


FRAME = [(0, 0), (0, .05), (.04, .09), (.09, .09), (.12, .05), (.16, .05), (.20, .02), (.22, -.02)]


def panel(k, x0, z0, x1, z1, slot, y=0.0, frame="GT_Pale"):
    """A slab of another stone in a moulded frame, a little proud of the wall's face at y."""
    k.frame(x0, z0, x1, z1, FRAME, frame, y)
    k.poly([(x0 + .21, y - .015, z0 + .21), (x1 - .21, y - .015, z0 + .21), (x1 - .21, y - .015, z1 - .21), (x0 + .21, y - .015, z1 - .21)], slot, (0, -1, 0))


def holed(k, x0, z0, x1, z1, hole, slot, y=0.0):
    """Wall face round an opening whose outline runs from its lower left corner over the top to its lower right one."""
    s = k.shift()
    n = len(hole)
    for i in range(n - 1):
        (ax, az), (bx, bz) = hole[i], hole[i + 1]
        cx = (hole[0][0] + hole[-1][0]) / 2

        def out(x, z):  # the outer edge straight out from the middle of the opening
            dx, dz = x - cx, z - z0
            t = min([q for q in (((x1 if dx > 0 else x0) - cx) / dx if abs(dx) > 1e-6 else 1e9, (z1 - z0) / dz if dz > 1e-6 else 1e9)])
            return cx + dx * t, z0 + dz * t
        (ox, oz), (px, pz) = out(ax, az), out(bx, bz)
        pts = [(ax, y, az), (ox, y, oz)]
        if abs(ox - px) > 1e-6 and abs(oz - pz) > 1e-6:
            pts.append((x0 if ox < cx else x1, y, z1))
        pts += [(px, y, pz), (bx, y, bz)]
        k.poly(pts, slot, (0, -1, 0), s)


def sweep(k, outline, prof, slot):
    """A moulding round an opening: prof = [(outwards from the edge, out of the wall)]."""
    o = np.array(outline, float)
    d = np.gradient(o, axis=0)
    nrm = np.stack([-d[:, 1], d[:, 0]], -1)
    nrm /= np.linalg.norm(nrm, axis=1)[:, None] + 1e-9
    k.grid([[(p[0] + n[0] * a, -b, p[1] + n[1] * a) for p, n in zip(o, nrm)] for a, b in prof], slot)


def reveal(k, outline, depth, slot, y=0.0):
    k.grid([[(x, y, z) for x, z in outline], [(x, y + depth, z) for x, z in outline]], slot, flip=False)


def niche_hole(w, z0, h, n=20):
    """Straight sides, round head."""
    r = w / 2
    return [(-r, z0), (-r, z0 + (h - r) * .5)] + [(-r * math.cos(a), z0 + h - r + r * math.sin(a)) for a in np.linspace(0, math.pi, n + 1)] + [(r, z0 + (h - r) * .5), (r, z0)]


def niche_inside(k, w, z0, h, slot, shell="GT_Gold"):
    """The hollow behind the hole: half a drum and a ribbed shell over it."""
    r = w / 2
    a = np.linspace(math.pi, 0, 25)
    k.grid([[(r * math.cos(t), r * math.sin(t), z) for t in a] for z in np.linspace(z0, z0 + h - r, 4)], slot)
    rows = []
    for e in np.linspace(0, math.pi / 2, 12):
        rows.append([(r * math.cos(t) * math.cos(e) * (1 - .05 * abs(math.sin(9 * t)) * math.sin(e * 1.6)), r * math.sin(t) * math.cos(e) * (1 - .05 * abs(math.sin(9 * t))), z0 + h - r + r * math.sin(e)) for t in np.linspace(math.pi, 0, 73)])
    k.grid(rows, shell)
    k.poly([(r * math.cos(t), r * math.sin(t), z0) for t in a], "GT_Pale", (0, 0, 1))


def pediment(k, w, z, h, o, slot="GT_Pale", field="GT_Red"):
    """A low gable over a door or shrine, o metres out of the wall."""
    k.run(cornice(o - .02, z, .26, .22), -w / 2, w / 2, slot)
    k.poly([(-w / 2, -o, z + .26), (w / 2, -o, z + .26), (0, -o, z + h)], field, (0, -1, 0))
    a = math.atan2(h - .26, w / 2)
    L = math.hypot(h - .26, w / 2)
    for s in (-1, 1):
        r = Kit("rake", s)
        r.run(cornice(o - .02, 0, .24, .22), 0, L + .05, slot)
        c, n = math.cos(a), math.sin(a)
        k.join(r, np.array([[c, 0, -n, -w / 2], [0, 1, 0, 0], [n, 0, c, z + .26], [0, 0, 0, 1]], float) if s < 0 else
               np.array([[-c, 0, n, w / 2], [0, 1, 0, 0], [n, 0, c, z + .26], [0, 0, 0, 1]], float))
    k.box(-w / 2, -o, z, w / 2, .1, z + .28, slot, .01, "kf")


def bay_frame(k, x=3.0):
    """What every bay of the great order has: half a flat column at each side, foot, dado and beam."""
    pilaster(k, -x, -x + .85), pilaster(k, x - .85, x)
    beam_face(k, -x, x, .30, 6)


def foot(k, x0, x1, rail=True):
    k.run([(.12, 0), (.12, .42), *cyma(.11, .44, .02, .60), (0, .62)], x0, x1, "GT_Dark", 4)
    if not rail:
        return
    k.run([(0, 2.42), *cyma(.02, 2.44, .11, 2.56), (.12, 2.58), (.12, 2.68), (0, 2.72)], x0, x1, "GT_Pale", 4)


def wall_plain(name="GT_WallT_Plain"):
    k = Kit(name)
    bay_frame(k)
    foot(k, -2.17, 2.17)
    k.grid([[(x, 0, z) for x in np.linspace(-2.15, 2.15, 5)] for z in (.6, 2.44)], "GT_Pale")
    panel(k, -1.8, .82, 1.8, 2.28, "GT_Green")
    k.grid([[(x, 0, z) for x in np.linspace(-2.15, 2.15, 5)] for z in (2.7, 6, 9, 12, ORDER + .1)], "GT_Blocks")
    panel(k, -1.7, 3.2, 1.7, 8.3, "GT_Yellow", -.02)
    panel(k, -.95, 4.1, .95, 7.4, "GT_Red", -.03)
    k.run([(0, 8.8), *cyma(.02, 8.82, .10, 8.94), (.11, 9.04), (0, 9.08)], -2.1, 2.1, "GT_Pale", 4)
    panel(k, -1.7, 9.5, 1.7, 12.6, "GT_Purple", -.02)
    d = Kit("disc")
    d.lathe([(1.12, 0), (1.12, .06), (1.05, .10), (.98, .10), (.93, .05), (.90, .03)], "GT_Pale", 64)
    d.poly([(.91 * math.cos(t), .91 * math.sin(t), .03) for t in np.linspace(0, 2 * math.pi, 48, endpoint=False)], "GT_Green", (0, 0, 1))
    k.join(d, np.array([[1, 0, 0, 0], [0, 0, -1, 0], [0, 1, 0, 11.05], [0, 0, 0, 1]], float))
    return k


def aedicule(k, w, z0, h, deep=.75):
    """A small shrine front: two little columns on a shelf, a gable over them."""
    k.box(-w / 2 - .25, -deep - .12, .0, w / 2 + .25, .05, z0 - .22, "GT_Pale", .02, "bk")
    panel(k, -w / 2 + .1, .35, w / 2 - .1, z0 - .4, "GT_Green", -deep - .125)
    k.run(cornice(deep + .10, z0 - .22, .22, .12), -w / 2 - .27, w / 2 + .27, "GT_Pale")
    k.box(-w / 2 - .27, -deep - .1, z0 - .2, w / 2 + .27, .05, z0, "GT_Pale", .01, "k")
    s = h / ORDER
    for x in (-w / 2, w / 2):
        c = Kit("small")
        base(c), shaft(c, .97, 13.25, .86, .74, "GT_Red" if w < 3 else "GT_Yellow"), capital(c, 13.25)
        m = turn(0, x, -deep + .15, z0)
        m[0, 0] = m[1, 1] = .27
        m[2, 2] = s
        k.join(c, m)
    z = z0 + h
    k.box(-w / 2 - .3, -deep - .1, z, w / 2 + .3, .05, z + .42, "GT_Pale", .01, "k")
    k.box(-w / 2 - .28, -deep - .115, z + .16, w / 2 + .28, -deep - .09, z + .34, "GT_Red", .004, "k")
    pediment(k, w + 1.0, z + .42, 1.15, deep + .12)


def wall_niche(name="GT_WallT_Niche"):
    k = Kit(name)
    bay_frame(k)
    foot(k, -2.17, 2.17)
    hole = niche_hole(1.9, 1.5, 4.2)
    k.grid([[(x, 0, z) for x in np.linspace(-2.15, 2.15, 5)] for z in (.6, 1.5)], "GT_Pale")
    holed(k, -2.15, 1.5, 2.15, 9.0, hole, "GT_Blocks")
    niche_inside(k, 1.9, 1.5, 4.2, "GT_Purple")
    sweep(k, hole, [(0, 0), (.02, .06), (.10, .08), (.16, .05), (.22, .05), (.24, 0)], "GT_Pale")
    aedicule(k, 2.6, 1.5, 4.9)
    k.grid([[(x, 0, z) for x in np.linspace(-2.15, 2.15, 5)] for z in (9.0, 12, ORDER + .1)], "GT_Blocks")
    panel(k, -1.7, 9.5, 1.7, 12.6, "GT_Yellow", -.02)
    return k


def portal(k, w, h, big=False):
    """Moulded frame round a straight-headed door, a gable on brackets over it."""
    f = .42 if not big else .6
    hole = [(-w / 2, 0), (-w / 2, h * .5), (-w / 2, h), (w / 2, h), (w / 2, h * .5), (w / 2, 0)]
    for x0, x1 in ((-w / 2 - f, -w / 2), (w / 2, w / 2 + f)):
        k.box(x0, -.16, 0, x1, .3, h + f, "GT_Pale", .015, "kb")
        k.box(x0 + .1, -.20, .0, x1 - .1, -.1, h + f - .12, "GT_Pale", .02, "kb")
    k.box(-w / 2 - f, -.165, h, w / 2 + f, .3, h + f, "GT_Pale", .015, "k")
    k.box(-w / 2 - f + .1, -.205, h + .1, w / 2 + f - .1, -.1, h + f - .12, "GT_Pale", .02, "k")
    for s in (-1, 1):
        x = s * (w / 2 + f + .16)
        k.run([(.02, h - .1), (.10, h - .06), (.12, h + .1), (.18, h + .3), (.34, h + f), (.34, h + f + .1), (0, h + f + .1)], x - .12, x + .12, "GT_Pale")
    pediment(k, w + 2 * f + .9, h + f + .1, .95 if not big else 1.5, .36)
    return hole


def wall_door(name="GT_WallT_Door"):
    k = Kit(name)
    bay_frame(k)
    foot(k, -2.17, -1.42), foot(k, 1.42, 2.17)
    portal(k, 2.0, 4.0)
    for x0, x1 in ((-2.15, -1.0), (1.0, 2.15)):
        k.grid([[(x, 0, z) for x in (x0, x1)] for z in (.6, 4.0)], "GT_Blocks")
    k.grid([[(x, 0, z) for x in np.linspace(-2.15, 2.15, 5)] for z in (4.0, 7, 9.2, 12, ORDER + .1)], "GT_Blocks")
    panel(k, -1.7, 9.5, 1.7, 12.6, "GT_Purple", -.02)
    k.box(-1.0, -.0, -.02, 1.0, 1.0, .02, "GT_Dark", .01, "b")
    return k


def big_arch(k, w, h):
    hole = niche_hole(w, 0, h, 32)
    sweep(k, hole, [(-.0, 0), (-.0, .10), (.06, .14), (.20, .14), (.24, .20), (.42, .20), (.48, .12), (.62, .12), (.66, 0)], "GT_Pale")
    k.grid([[(x, -.0, z) for x, z in hole], [(x, .02, z) for x, z in hole]], "GT_Pale", flip=True)
    r = w / 2
    n = 15
    for i in range(n):  # the arch stones
        a0, a1 = math.pi * i / n + .012, math.pi * (i + 1) / n - .012
        ro = r + 1.35
        c = h - r
        q = [(-r * math.cos(a0) * 1.05, c + r * 1.05 * math.sin(a0)), (-ro * math.cos(a0), c + ro * math.sin(a0)), (-ro * math.cos(a1), c + ro * math.sin(a1)), (-r * 1.05 * math.cos(a1), c + r * 1.05 * math.sin(a1))]
        k.poly([(x, -.05, z) for x, z in q], "GT_Yellow" if i % 2 else "GT_Red", (0, -1, 0))
        for (ax, az), (bx, bz) in zip(q, q[1:] + q[:1]):
            k.poly([(ax, -.05, az), (bx, -.05, bz), (bx, .02, bz), (ax, .02, az)], "GT_Pale", (az - bz, 0, bx - ax))
    k.box(-.34, -.42, h - .15, .34, .02, h + 1.6, "GT_Pale", .04, "k")
    return hole


def wall_gate():
    """Two bays with one great arch between them."""
    k = Kit("GT_WallT_Gate")
    pilaster(k, -6, -5.15), pilaster(k, 5.15, 6)
    beam_face(k, -6, 6, .30, 12)
    foot(k, -5.05, -3.7), foot(k, 3.7, 5.05)
    hole = big_arch(k, 6.0, 11.0)
    holed(k, -5.15, 0, 5.15, ORDER + .1, hole, "GT_Blocks")
    return k


# ---- the round hall -------------------------------------------------------------------------------------------------------------------------------
W = ROUND * math.radians(15)  # one of 24 bays along the wall


def round_bay(name, inner):
    k = Kit(name)
    inner(k)
    k.bend(ROUND)
    return k


def r_plain(k):
    x = W / 2
    pilaster(k, -x, -x + .85), pilaster(k, x - .85, x)
    beam_face(k, -x, x, .30, 8)
    foot(k, -2.17, 2.17)
    X = np.linspace(-2.2, 2.2, 7)
    k.grid([[(q, 0, z) for q in X] for z in (.6, 2.44)], "GT_Pale")
    panel(k, -1.8, .82, 1.8, 2.28, "GT_Green")
    k.grid([[(q, 0, z) for q in X] for z in (2.7, 6, 9, 12, ORDER + .1)], "GT_Yellow")
    panel(k, -1.75, 3.1, 1.75, 6.4, "GT_Purple", -.02)
    panel(k, -1.75, 6.8, 1.75, 9.4, "GT_Red", -.02)
    panel(k, -1.75, 9.8, 1.75, 12.8, "GT_Pale", -.02)
    panel(k, -.8, 10.5, .8, 12.1, "GT_Green", -.03)


def r_shrine(k):
    x = W / 2
    pilaster(k, -x, -x + .6), pilaster(k, x - .6, x)
    beam_face(k, -x, x, .30, 8)
    foot(k, -2.45, 2.45)
    X = np.linspace(-2.45, 2.45, 7)
    hole = niche_hole(2.0, 1.75, 4.4)
    k.grid([[(q, 0, z) for q in X] for z in (.6, 1.75)], "GT_Pale")
    holed(k, -2.45, 1.75, 2.45, 9.3, hole, "GT_Yellow")
    niche_inside(k, 2.0, 1.75, 4.4, "GT_Green")
    sweep(k, hole, [(0, 0), (.02, .06), (.10, .08), (.16, .05), (.22, .05), (.24, 0)], "GT_Pale")
    aedicule(k, 2.9, 1.75, 5.1, .95)
    k.grid([[(q, 0, z) for q in X] for z in (9.3, 12, ORDER + .1)], "GT_Yellow")
    panel(k, -1.9, 9.8, 1.9, 12.8, "GT_Red", -.02)


def r_niche(k):
    """A deep chapel cut into the wall behind two columns."""
    x = W / 2
    w, h, d = 4.9, ORDER, 3.9
    for s in (-1, 1):
        k.box(min(s * x, s * w / 2), -.02, 0, max(s * x, s * w / 2), .4, ORDER, "GT_Pale", .01, "kb")
    beam_face(k, -x, x, .30, 8)
    k.poly([(-w / 2, 0, ORDER), (w / 2, 0, ORDER), (w / 2, d, ORDER), (-w / 2, d, ORDER)], "GT_Pale", (0, 0, -1))
    inner = Kit("back")
    foot(inner, -w / 2, w / 2)
    inner.grid([[(q, 0, z) for q in np.linspace(-w / 2, w / 2, 5)] for z in (.6, 4, 8, 12, ORDER)], "GT_Purple")
    panel(inner, -1.7, .8, 1.7, 2.3, "GT_Green"), panel(inner, -1.9, 3.1, 1.9, 9.6, "GT_Red", -.02), panel(inner, -1.9, 10.0, 1.9, 13.6, "GT_Yellow", -.02)
    k.join(inner, turn(0, 0, d, 0))
    for s in (-1, 1):
        side = Kit("side", s)
        foot(side, -d / 2, d / 2)
        side.grid([[(q, 0, z) for q in np.linspace(-d / 2, d / 2, 3)] for z in (.6, 4, 8, 12, ORDER)], "GT_Purple")
        panel(side, -1.4, .8, 1.4, 2.3, "GT_Green"), panel(side, -1.5, 3.1, 1.5, 9.6, "GT_Yellow", -.02), panel(side, -1.5, 10.0, 1.5, 13.6, "GT_Red", -.02)
        k.join(side, turn(-90 * s, s * w / 2, d / 2, 0))
    k.box(-w / 2, -.35, 0, w / 2, d, .35, "GT_Pale", .02, "bk")
    k.box(-1.3, .8, .35, 1.3, 3.2, 1.2, "GT_Dark", .05, "b")


def r_door(k):
    x = W / 2
    pilaster(k, -x, -x + .85), pilaster(k, x - .85, x)
    beam_face(k, -x, x, .30, 8)
    foot(k, -2.17, -1.42), foot(k, 1.42, 2.17)
    portal(k, 2.0, 4.0)
    for x0, x1 in ((-2.2, -1.0), (1.0, 2.2)):
        k.grid([[(q, 0, z) for q in (x0, x1)] for z in (.6, 4.0)], "GT_Yellow")
    k.grid([[(q, 0, z) for q in np.linspace(-2.2, 2.2, 7)] for z in (4.0, 7, 9.2, 12, ORDER + .1)], "GT_Yellow")
    panel(k, -1.75, 6.8, 1.75, 9.4, "GT_Red", -.02), panel(k, -1.75, 9.8, 1.75, 12.8, "GT_Purple", -.02)


def r_open(k):
    x = W / 2
    hole = big_arch(k, 5.5, 11.0)
    beam_face(k, -x, x, .30, 8)
    holed(k, -x, 0, x, ORDER + .1, hole, "GT_Pale")


def r_upper(k):
    """The storey between the beam and the dome: blind windows and coloured slabs."""
    x = W / 2
    h = ROUND - TOP
    X = np.linspace(-x, x, 9)
    k.grid([[(q, 0, z) for q in X] for z in (0, .5, h)], "GT_Pale")
    k.run([(0, 0), (.14, 0), (.14, .34), *cyma(.13, .36, .02, .5), (0, .52)], -x, x, "GT_Pale", 8, False)
    k.box(-1.0, -.10, .75, 1.0, .02, 4.45, "GT_Pale", .02, "k")
    panel(k, -.8, .95, .8, 3.6, "GT_Dark", -.105)
    for i in range(3):  # bronze lattice in the blind window
        k.box(-.55 + .55 * i - .03, -.16, 1.2, -.55 + .55 * i + .03, -.09, 3.4, "GT_Bronze", .008, "k")
        k.box(-.6, -.165, 1.5 + .7 * i - .03, .6, -.09, 1.5 + .7 * i + .03, "GT_Bronze", .008, "k")
    q = Kit("gable")
    pediment(q, 2.3, 3.78, .85, .14)
    k.join(q)
    for s in (-1, 1):
        panel(k, min(s * 1.25, s * 2.85), .8, max(s * 1.25, s * 2.85), 4.4, "GT_Yellow" if s < 0 else "GT_Yellow", -.01)
        panel(k, min(s * 1.6, s * 2.5), 1.5, max(s * 1.6, s * 2.5), 3.7, "GT_Purple", -.02)
    k.run(cornice(.0, h - .62, .62, .55), -x, x, "GT_Pale", 8, False)
    n = 16
    for i in range(n):
        c = -x + (i + .5) * 2 * x / n
        k.box(c - .12, -.30, h - .52, c + .12, -.02, h - .36, "GT_Pale", .006, "k")


EYE = 4.5
RINGS = [(5.5, 16.5), (18.0, 28.0), (29.3, 38.3), (39.5, 47.5), (48.6, 55.4)]  # degrees up, each ring of coffers a little smaller


def dome():
    """One of 24 slices: five stepped coffers, then smooth to the eye. Its frame: the middle of the sphere at the origin."""
    k = Kit("GT_Dome")
    half = math.radians(7.5)
    s = k.shift()

    def at(a, e, r=ROUND):
        return r * math.cos(e) * math.sin(a), r * math.cos(e) * math.cos(a), r * math.sin(e)

    def patch(a0, a1, e0, e1, slot, na=5, ne=4, r0=ROUND, r1=None):
        A, E = np.linspace(a0, a1, na + 1), np.linspace(e0, e1, ne + 1)
        r1 = r0 if r1 is None else r1
        k.grid([[at(a, e, r0) for a in A] for e in E], slot, uv=[[(a * ROUND * math.cos((e0 + e1) / 2), e * ROUND) for a in A] for e in E], shift=s)

    end = math.acos(EYE / ROUND)
    last = 0.0
    for lo, hi in RINGS:
        e0, e1 = math.radians(lo), math.radians(hi)
        patch(-half, half, last, e0, "GT_Plaster", 6, 2)
        last = e1
        rib = half * .17
        patch(-half, -half + rib, e0, e1, "GT_Plaster", 1), patch(half - rib, half, e0, e1, "GT_Plaster", 1)
        # Each step is set back more at the bottom than at the top, so that they read right from the floor.
        a0, a1, b0, b1, r = -half + rib, half - rib, e0, e1, ROUND
        deep = .34 * (hi - lo) / 11.0
        for step in range(4):
            da, du, dd = (a1 - a0) * .085, (b1 - b0) * .055, (b1 - b0) * .125
            R = r + deep
            q0 = [(a0, b0), (a1, b0), (a1, b1), (a0, b1)]
            for i in range(4):  # the riser
                (pa, pe), (qa, qe) = q0[i], q0[(i + 1) % 4]
                T = np.linspace(0, 1, 5)
                k.grid([[at(pa + (qa - pa) * t, pe + (qe - pe) * t, r) for t in T], [at(pa + (qa - pa) * t, pe + (qe - pe) * t, R) for t in T]], "GT_Plaster", shift=s)
            r = R
            if step == 3:
                patch(a0, a1, b0, b1, "GT_PlasterDark", 4, 4, r)
                break
            n0 = [(a0 + da, b0 + dd), (a1 - da, b0 + dd), (a1 - da, b1 - du), (a0 + da, b1 - du)]
            for i in range(4):  # the tread
                (pa, pe), (qa, qe), (ra, re), (sa, se) = q0[i], q0[(i + 1) % 4], n0[(i + 1) % 4], n0[i]
                T = np.linspace(0, 1, 5)
                k.grid([[at(pa + (qa - pa) * t, pe + (qe - pe) * t, r) for t in T], [at(sa + (ra - sa) * t, se + (re - se) * t, r) for t in T]], "GT_Plaster", shift=s)
            a0, a1, b0, b1 = a0 + da, a1 - da, b0 + dd, b1 - du
        c = (at(0, (b0 + b1) / 2, r - .02))
        rose = Kit("rose", lo)  # a gilt bronze flower; a few have dropped off
        size = .42 * (hi - lo) / 11.0
        rose.lathe([(.9 * size, 0), (size, .05), (.8 * size, .10), (.5 * size, .08), (.45 * size, .14), (.2 * size, .12), (.12 * size, .22), (.001, .24)], "GT_Gold", 48, wobble=lambda t, z, q: q * (1 + .14 * math.cos(8 * t)))
        z = -np.array(c) / np.linalg.norm(c)
        xx = np.array([1.0, 0, 0])
        yy = np.cross(z, xx)
        m = np.eye(4)
        m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = xx, yy, z, c
        k.join(rose, m)
    patch(-half, half, last, end, "GT_Plaster", 6, 8)
    return k


def eye_ring():
    """The bronze rim of the eye and the thickness of the dome above it. Same frame as the dome."""
    k = Kit("GT_EyeRing")
    z = ROUND * math.sin(math.acos(EYE / ROUND))
    n = 96
    prof = [(EYE + .30, z - .10), (EYE + .02, z - .14), (EYE - .10, z - .06), (EYE - .12, z + .10), (EYE - .04, z + .16), (EYE - .04, z + .42), (EYE - .12, z + .46), (EYE - .10, z + .60), (EYE + .05, z + .66)]
    a = np.linspace(0, 2 * math.pi, n, endpoint=False)
    k.grid([[(r * math.cos(t), r * math.sin(t), h) for t in a] for r, h in prof], "GT_Bronze", close_u=True, flip=True)
    k.grid([[(r * math.cos(t), r * math.sin(t), h) for t in a] for r, h in ((EYE + .05, z + .66), (EYE + .12, z + 1.8), (EYE + .5, z + 1.95), (EYE + 2.5, z + 1.6))], "GT_Rough", close_u=True, flip=True)
    return k


# ---- the long vaults ---------------------------------------------------------------------------------------------------------------------------------------
def coffered(k, half_w, r, y0, y1, n, cols=4, slot="GT_Plaster"):
    """Half a barrel, its axis along y, n coffers round and cols along, seen from below. Springs from z 0."""
    s = k.shift()

    def at(t, y, q):
        return -q * math.cos(t), y, q * math.sin(t)
    A, Y = np.linspace(0, math.pi, n + 1), np.linspace(y0, y1, cols + 1)
    for i in range(n):
        for j in range(cols):
            a0, a1, b0, b1, q = A[i], A[i + 1], Y[j], Y[j + 1], r
            steps = [(0, 0), (.14, .0), (0, .22), (.10, 0), (0, .16), (.08, 0), (0, .12)]
            for inset, deep in steps:
                w = (a1 - a0) * inset
                h = (b1 - b0) * inset
                o = [(a0, b0), (a1, b0), (a1, b1), (a0, b1)]
                m = [(a0 + w, b0 + h), (a1 - w, b0 + h), (a1 - w, b1 - h), (a0 + w, b1 - h)]
                if inset or deep:
                    for e in range(4):
                        p, pp, u, v = o[e], o[(e + 1) % 4], m[(e + 1) % 4], m[e]
                        T = (0, .5, 1)
                        k.grid([[at(p[0] + (pp[0] - p[0]) * t, p[1] + (pp[1] - p[1]) * t, q) for t in T], [at(v[0] + (u[0] - v[0]) * t, v[1] + (u[1] - v[1]) * t, q + deep) for t in T]], slot, flip=True, shift=s)
                q += deep
                a0, a1, b0, b1 = m[0][0], m[1][0], m[0][1], m[2][1]
            k.grid([[at(a, b0, q) for a in (a0, (a0 + a1) / 2, a1)], [at(a, b1, q) for a in (a0, (a0 + a1) / 2, a1)]], "GT_PlasterDark", flip=True, shift=s)


def vault():
    k = Kit("GT_Vault")
    coffered(k, 9, 9.0, -3, 3, 15, 3)
    return k


def nave_end():
    k = Kit("GT_NaveEnd")
    pts = [(-9 * math.cos(t), 9 * math.sin(t)) for t in np.linspace(0, math.pi, 49)]
    k.poly([(x, 0, z) for x, z in pts], "GT_Blocks", (0, -1, 0))
    k.grid([[(x * q, -o, z * q) for x, z in pts] for q, o in ((1, .3), (.94, .3), (.93, .22), (.90, .20), (.89, .04))], "GT_Pale", flip=True)
    d = Kit("disc")
    d.lathe([(2.6, 0), (2.6, .15), (2.45, .25), (2.2, .25), (2.1, .12), (2.0, .06)], "GT_Pale", 72)
    d.lathe([(2.0, .06), (1.2, .06), (1.15, .12), (1.0, .12), (.95, .05), (.001, .05)], "GT_Red", 72)
    k.join(d, np.array([[1, 0, 0, 0], [0, 0, -1, 0], [0, 1, 0, 4.2], [0, 0, 0, 1]], float))
    return k


def flat_ceiling(name, w, d, cells_x, cells_y, slot="GT_Plaster"):
    """Flat and coffered, seen from below; its face at z 0."""
    k = Kit(name)
    s = k.shift()
    X, Y = np.linspace(-w / 2, w / 2, cells_x + 1), np.linspace(-d / 2, d / 2, cells_y + 1)
    for i in range(cells_x):
        for j in range(cells_y):
            x0, x1, y0, y1, z = X[i], X[i + 1], Y[j], Y[j + 1], 0.0
            for inset, up in ((.11, 0), (0, .20), (.09, 0), (0, .15), (.07, 0), (0, .12)):
                a, b = (x1 - x0) * inset, (y1 - y0) * inset
                o = [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]
                m = [(x0 + a, y0 + b, z + up), (x1 - a, y0 + b, z + up), (x1 - a, y1 - b, z + up), (x0 + a, y1 - b, z + up)]
                for e in range(4):
                    k.grid([[o[e], o[(e + 1) % 4]], [m[e], m[(e + 1) % 4]]], slot, flip=True, shift=s)
                x0, x1, y0, y1, z = x0 + a, x1 - a, y0 + b, y1 - b, z + up
            k.poly([(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], "GT_PlasterDark", (0, 0, -1), s)
            fl = Kit("rose", i * 9 + j)
            q = min(x1 - x0, y1 - y0) * .3
            fl.lathe([(q, 0), (q * 1.1, .04), (q * .7, .09), (q * .5, .07), (q * .2, .15), (.001, .16)], "GT_Gold", 32, wobble=lambda t, zz, r: r * (1 + .13 * math.cos(8 * t)))
            k.join(fl, np.array([[1, 0, 0, (x0 + x1) / 2], [0, -1, 0, (y0 + y1) / 2], [0, 0, -1, z], [0, 0, 0, 1]], float))
    return k


# ---- floors ---------------------------------------------------------------------------------------------------------------------------------------------------
def slab(k, pts, slot, up=0.0, e=.008):
    """One laid stone: its edge taken off, hardly ever quite level."""
    p = np.array([(x, y) for x, y in pts], float)
    c = p.mean(0)
    tilt = [k.rng.uniform(-.0012, .0012) for _ in range(2)]
    n = len(p)
    ins = []
    for i in range(n):
        d1, d2 = p[i] - p[i - 1], p[(i + 1) % n] - p[i]
        d1, d2 = d1 / np.linalg.norm(d1), d2 / np.linalg.norm(d2)
        a, b = np.array([-d1[1], d1[0]]), np.array([-d2[1], d2[0]])
        v = (a + b) / max(.35, 1 + a.dot(b))
        ins.append(p[i] + v * .004), None
    ins = np.array(ins)
    def z(q, d):
        return up + d + tilt[0] * (q[0] - c[0]) + tilt[1] * (q[1] - c[1])
    top = []
    for i in range(n):
        v = ins[i] - p[i]
        top.append(ins[i] + v / np.linalg.norm(v) * e)
    s = k.shift()
    k.poly([(q[0], q[1], z(q, 0)) for q in top], slot, (0, 0, 1), s)
    k.grid([[(q[0], q[1], z(q, -e)) for q in ins], [(q[0], q[1], z(q, 0)) for q in top]], slot, close_u=True, shift=s)


def ring_pts(r, n=32, a0=0.0):
    return [(r * math.cos(a0 + 2 * math.pi * i / n), r * math.sin(a0 + 2 * math.pi * i / n)) for i in range(n)]


def floor6(letter, frame, field, heart, border):
    """Cut stone in the old way: big squares, every other one with a disc in it."""
    k = Kit("GT_Floor6_" + letter)
    k.poly([(-3, -3, -.02), (3, -3, -.02), (3, 3, -.02), (-3, 3, -.02)], "GT_Dirt", (0, 0, 1))
    w = .55
    for r in range(4):  # the border strips
        m = turn(90 * r)[:2, :2]
        for i in range(3):
            a, b = -3 + 5.45 * i / 3, -3 + 5.45 * (i + 1) / 3
            slab(k, [m @ q for q in np.array([(a, -3), (b, -3), (b, -3 + w), (a, -3 + w)])], border)
    q = 3 - w
    if letter in "ACE":
        for r in range(4):  # four corner stones round a disc
            m = turn(90 * r)[:2, :2]
            arc_ = [(2.12 * math.cos(t), 2.12 * math.sin(t)) for t in np.linspace(math.pi / 2, 0, 9)]
            slab(k, [m @ np.array(p) for p in [(0.0, q), *arc_, (q, 0.0), (q, q)][::-1]], field)
        for i in range(8):
            t0, t1 = 2 * math.pi * i / 8, 2 * math.pi * (i + 1) / 8
            o = [(2.12 * math.cos(t), 2.12 * math.sin(t)) for t in np.linspace(t0, t1, 7)]
            n = [(1.62 * math.cos(t), 1.62 * math.sin(t)) for t in np.linspace(t1, t0, 7)]
            slab(k, o + n, frame)
        for i in range(4):
            t0, t1 = math.pi / 2 * i + .4, math.pi / 2 * (i + 1) + .4
            slab(k, [(1.62 * math.cos(t), 1.62 * math.sin(t)) for t in np.linspace(t0, t1, 13)] + [(0, 0)], heart)
    else:
        for r in range(4):
            m = turn(90 * r)[:2, :2]
            for i in range(2):
                a, b = -q + (2 * q - .5) * i / 2, -q + (2 * q - .5) * (i + 1) / 2
                slab(k, [m @ p for p in np.array([(a, -q), (b, -q), (b, -q + .5), (a, -q + .5)])], frame)
        g = q - .5
        for i in range(2):
            for j in range(2):
                x, y = -g + g * i, -g + g * j
                if letter in "DF":
                    slab(k, [(x, y), (x + g, y), (x + g, y + g), (x, y + g)], heart if (i + j) % 2 else field)
                else:
                    c = (x + g / 2, y + g / 2)
                    P = [(x, y), (x + g, y), (x + g, y + g), (x, y + g)]
                    for e in range(4):
                        slab(k, [P[e], P[(e + 1) % 4], c], heart if e % 2 else field)
    return k


def eye_pool():
    """Under the eye: a shallow basin with drains, its rim worn round by four thousand years of rain."""
    k = Kit("GT_EyePool")
    k.lathe([(4.40, 0), (4.40, .10), (4.30, .14), (4.28, .34), *torus(4.26, .36, .50, 5), (4.0, .52), (3.92, .50), (3.86, .40), (3.84, -.02), (3.6, -.10), (2.6, -.14), (.3, -.18), (.001, -.18)], "GT_Pale", 128,
            wobble=lambda t, z, r: r + (.02 * math.sin(5 * t) + .014 * math.sin(13 * t + 1)) * (z > .3))
    k.lathe([(3.86, .24), (.001, .24)], "GT_Water", 96)
    k.poly([(-6, -6, -.02), (6, -6, -.02), (6, 6, -.02), (-6, 6, -.02)], "GT_Dirt", (0, 0, 1))

    def edge(t):  # where a ray from the middle leaves the square of twelve metres
        return 6 / max(abs(math.cos(t)), abs(math.sin(t)))
    for i in range(24):  # stones laid like the rays of the eye
        t0, t1 = 2 * math.pi * i / 24, 2 * math.pi * (i + 1) / 24
        T = np.linspace(t0, t1, 5)
        inner = [(4.36 * math.cos(t), 4.36 * math.sin(t)) for t in T]
        mid = [(5.15 * math.cos(t), 5.15 * math.sin(t)) for t in T]
        out = [(edge(t) * math.cos(t), edge(t) * math.sin(t)) for t in (t0, t1)]
        q = math.pi / 4 + math.pi / 2 * round(((t0 + t1) / 2 - math.pi / 4) / (math.pi / 2))
        if t0 + 1e-6 < q < t1 - 1e-6:
            out.insert(1, (edge(q) * math.cos(q), edge(q) * math.sin(q)))
        slab(k, inner[::-1] + mid[:1] + mid[1:], "GT_Pale" if i % 2 else "GT_Grey")
        slab(k, mid[::-1] + out, "GT_Yellow" if i % 2 else "GT_Purple")
    return k


PIECES = {
    "GT_Column_A": lambda: column("GT_Column_A", "GT_Yellow", 24), "GT_Column_B": lambda: column("GT_Column_B", "GT_Purple", 0),
    "GT_ColumnStump": stump, "GT_Drum": drum, "GT_Beam": beam,
    "GT_WallT_Plain": wall_plain, "GT_WallT_Niche": wall_niche, "GT_WallT_Door": wall_door, "GT_WallT_Gate": wall_gate,
    "GT_RoundPlain": lambda: round_bay("GT_RoundPlain", r_plain), "GT_RoundShrine": lambda: round_bay("GT_RoundShrine", r_shrine),
    "GT_RoundNiche": lambda: round_bay("GT_RoundNiche", r_niche), "GT_RoundDoor": lambda: round_bay("GT_RoundDoor", r_door),
    "GT_RoundOpen": lambda: round_bay("GT_RoundOpen", r_open), "GT_RoundUpper": lambda: round_bay("GT_RoundUpper", r_upper),
    "GT_Dome": dome, "GT_EyeRing": eye_ring, "GT_EyePool": eye_pool, "GT_Vault": vault, "GT_NaveEnd": nave_end,
    "GT_CeilAisle": lambda: flat_ceiling("GT_CeilAisle", 9, 6, 3, 2), "GT_CeilT": lambda: flat_ceiling("GT_CeilT", 6, 6, 2, 2),
    "GT_Floor6_A": lambda: floor6("A", "GT_Pale", "GT_Yellow", "GT_Red", "GT_Pale"), "GT_Floor6_B": lambda: floor6("B", "GT_Pale", "GT_Yellow", "GT_Grey", "GT_Pale"),
    "GT_Floor6_C": lambda: floor6("C", "GT_Yellow", "GT_Grey", "GT_Purple", "GT_Pale"), "GT_Floor6_D": lambda: floor6("D", "GT_Yellow", "GT_Red", "GT_Grey", "GT_Pale"),
    "GT_Floor6_E": lambda: floor6("E", "GT_Grey", "GT_Dark", "GT_Grey", "GT_Dark"), "GT_Floor6_F": lambda: floor6("F", "GT_Dark", "GT_Grey", "GT_Dark", "GT_Dark"),
}
