"""Robot_Warden: the Concord's city guard robot (docs/design/imperial.md). x forward, y left, z up, metres, on the ground.

A janissary cast in machine form: four wheel-legs under a low hull, an armoured trunk that turns at the waist, a fluted dome for a head with one
lit eye slit, a coil gun for each arm. Part names and jobs are the ones URobotSubsystem already moves (docs/design/robots.md).
"""
from fit import *
from janissary import PAL as JPAL, disc, rope, ellipse, boss

LX, LY, HZ = .32, .25, .52          # leg hip
WX, WY, WR = .60, .47, .185         # wheel middle, its radius
WAIST, SHO, NECK = .70, 1.40, 1.60  # turning ring, gun shafts, neck


class Prof:
    """A body of ellipses: rows of (height, middle x, half depth, half width, corner power)."""

    def __init__(self, rows):
        self.r = np.array(rows, float)

    def at(self, a, h, off=0.0):
        r = self.r
        cx, rx, ry, p = (float(np.interp(h, r[:, 0], r[:, i])) for i in (1, 2, 3, 4))
        t = math.radians(a)
        q = ellipse(t, rx + off, ry + off, p)
        return np.array([cx + q * math.cos(t), q * math.sin(t), h])


def smooth_rows(rows, n=24):
    r = np.array(rows, float)
    h = np.linspace(r[0, 0], r[-1, 0], n)
    q = np.stack([np.interp(h, r[:, 0], r[:, i]) for i in range(1, 5)], 1)
    q = nd.gaussian_filter1d(q, 1.3, axis=0, mode="nearest")
    return [(a, *b) for a, b in zip(h, q)]


def build():
    M = Model("Robot_Warden")
    b = M.part("Body")
    # ---- hull: a low dark tub with white plates standing off it, gold on every edge ----
    b.add(loft([(-.44, .13, .42, .60, 4), (-.34, .20, .38, .64, 4), (0, .235, .36, .66, 4), (.34, .20, .38, .64, 4), (.44, .13, .42, .60, 4)], 36, 4, sub=3), None, "frame")
    H = Prof(smooth_rows([(.40, 0, .43, .235, 2.8), (.50, 0, .475, .262, 2.8), (.60, 0, .455, .250, 2.8), (.66, 0, .39, .215, 2.8)]))
    nose = patch(b, H, -47, 47, .415, lambda u: .640 + .012 * math.sin(math.pi * u), lambda a, h, u, v: .004 + .018 * math.exp(-(a / 13) ** 2), 26, 10, .006, edge=.010, lift=.0016, bead=.0036)
    put(b, crown(.105, .006), nose.frame(.5, .30, .001))
    for sg in (-1, 1):
        lay(b, nose, rinceau(.150, .030, 2, .0030), nose.flat(.5 + sg * .29, .52))
    tail = patch(b, H, 133, 227, .415, .640, .006, 20, 8, .006, edge=.010, lift=.0016, bead=.0036)
    for i in range(7):
        b.add(box((.22, .010, .010), .003, 2), tail.frame(.5, .20 + .10 * i, .004) @ R("x", 28), "frame")
    for sg in (-1, 1):  # flank plates between the legs, with a grille and a scroll
        fk = patch(b, H, 90 * sg - 24, 90 * sg + 24, .430, .640, .008, 16, 8, .006, edge=.010, lift=.0016, bead=.0036)
        lay(b, fk, rinceau(.24, .030, 4, .0030), fk.flat(.5, .74))
        for i in range(9):
            b.add(box((.010, .075, .010), .003, 2), fk.frame(.14 + .09 * i, .34, .003) @ R("y", 25), "frame")
    deck = sheet(b, lambda u, v: H.at(360 * u, .655 + .012 * v, -.012 - .150 * v), 64, 6, .004, "armour", closed=True, edge=.008, lift=.0014, bead=.003)
    for i in range(24):
        b.add(ball(.0045, 8, .6), deck.frame(i / 24, .5, .0004), "brass")
    b.lathe([(.215, 0), (.215, .018), (.200, .028), (.150, .030), (.150, 0)], (0, 0, .665), "z", "steel", 56)
    b.lathe([(.2155, .006), (.2195, .008), (.2195, .014), (.2155, .016)], (0, 0, .665), "z", "brass", 56)
    for s in (-1, 1):
        for sx in (-1, 1):
            b.add(cyl(.078, .11, .010, 40), T(LX * sx, .235 * s, HZ) @ AX["y"], "frame")
            b.add(lathe([(.078, -.02), (.086, -.012), (.086, .030), (.078, .038), (.078, -.02)], 40), T(LX * sx, .235 * s, HZ) @ AX["y" if s > 0 else "-y"], "brass")
        b.tube([(.16, .22 * s, .42), (.20, .27 * s, .40), (.26, .29 * s, .43), (.30, .28 * s, .47)], .011, "cable", 10, ribs=.010)
        b.tube([(-.16, .22 * s, .42), (-.20, .27 * s, .40), (-.26, .29 * s, .43), (-.30, .28 * s, .47)], .011, "cable", 10, ribs=.010)
        # lamps low on the nose
        m = T(.462, .085 * s, .455) @ R("z", 12 * s)
        b.add(lathe([(.024, -.02), (.026, .004), (.022, .010), (.020, .003), (0, .002)], 28), m @ AX["x"], "brass")
        b.add(lathe([(.020, .002), (.012, .007), (0, .009)], 28), m @ AX["x"], "lamp")
    # ---- legs ----
    l = M.part("LegFL", (LX, LY, HZ), leg=1, shed=0.0)
    hip, axle = Vector((LX, .325, HZ)), Vector((WX, .365, WR))
    d = axle - hip
    L = math.hypot(d.x, d.z)
    m = T(*hip) @ R("y", math.degrees(math.atan2(-d.z, d.x)))
    l.add(cyl(.066, .085, .008, 40), T(LX, .320, HZ) @ AX["y"], "frame")
    put(l, boss(.040, .016), T(LX, .372, HZ) @ AX["y"])
    put(l, rope(.0385, .0024, 30), T(LX, .380, HZ) @ AX["y"])
    l.add(cut(prism([(-.02, -.055), (.13, -.050), (L - .05, -.034), (L + .03, -.028), (L + .04, 0), (L + .03, .028), (L - .05, .036), (.16, .056), (-.02, .058), (-.06, 0)], .048, .008, 3),
              [prism([(.10, -.024), (L - .11, -.016), (L - .11, .018), (.10, .028)], .2, .010, 2)]), m @ T(0, .010, 0), "frame")
    # greave over the leg: a curved plate with a keel, scrollwork on it, a round knee boss
    def greave(u, v):
        a = math.radians(lerp(-88, 88, u))
        x = lerp(-.035, L - .085, v)
        q = .062 + .016 * math.sin(math.pi * v) + .008 * math.exp(-((u - .5) / .07) ** 2)
        return tuple(m @ Vector((x, .010 + q * .92 * math.sin(a), .010 + q * math.cos(a))))
    gs = sheet(l, lambda u, v: greave(1 - u, v), 22, 14, .004, edge=.008, lift=.0014, bead=.0032)
    lay(l, gs, rinceau(L * .62, .030, 3, .0028), gs.flat(.30, .5, 90))
    lay(l, gs, rinceau(L * .62, .030, 3, .0028), gs.flat(.70, .5, 90))
    l.add(cyl(.013, L * .5, .003, 20), m @ T(L * .36, .010, .002) @ AX["x"], "steel")
    l.add(cyl(.008, L * .45, .001, 16), m @ T(L * .66, .010, .001) @ AX["x"], "chrome")
    l.add(cyl(.050, .10, .008, 36), T(WX, .400, WR) @ AX["y"], "frame")
    def guard(u, v):  # mudguard, turned out at its ends like a boot's toe
        t = math.radians(lerp(20, 138, u))
        q = WR + .034 + .012 * (abs(2 * u - 1) ** 4)
        return (WX + q * math.cos(t), WY + lerp(-.080, .080, v), WR + (q + .010 * (1 - (2 * v - 1) ** 2)) * math.sin(t))
    gd = sheet(l, lambda u, v: guard(1 - u, v), 24, 6, .004, back="frame", edge=.007, lift=.0014, bead=.0030)
    lay(l, gd, rinceau(.34, .034, 4, .0028), gd.flat(.5, .5))
    l.add(prism([(0, .045), (.028, .045), (0, WR + .036), (-.045, WR + .032)], .014, .004, 2), T(WX - .02, .398, WR), "frame")
    w = M.part("WheelFL", (WX, WY, WR), "LegFL", wheel=1)
    w.lathe([(WR - .006, -.060), (WR, -.050), (WR, .050), (WR - .006, .060), (WR - .020, .060), (WR - .020, -.060), (WR - .006, -.060)], (WX, WY, WR), "y", "rubber", 64)
    for i in range(32):
        for s in (-1, 1):
            w.add(box((.011, .052, .024), .002, 1), T(WX, WY + .027 * s, WR) @ R("y", i * 11.25 + (5.6 if s > 0 else 0)) @ T(WR - .0015, 0, 0) @ R("x", 24 * s), "rubber")
    w.lathe([(WR - .020, -.052), (WR - .020, .052), (WR - .034, .056), (WR - .040, .044), (WR - .040, -.044), (WR - .034, -.056), (WR - .020, -.052)], (WX, WY, WR), "y", "steel", 56)
    for i in range(8):  # sun-ray spokes
        w.add(prism([(.030, -.011), (WR - .038, -.017), (WR - .038, .017), (.030, .011)], .030, .004, 2), T(WX, WY + .012, WR) @ R("y", 45 * i), "armour" if i % 2 else "frame")
        w.add(taper([(.040, .029, 0), (WR - .046, .029, 0)], .0040, .0016, 6), T(WX, WY, WR) @ R("y", 45 * i), "brass")
    w.lathe([(WR - .042, .030), (WR - .030, .040), (WR - .034, .046), (WR - .046, .036)], (WX, WY, WR), "y", "brass", 56)
    put(w, boss(.040, .024), T(WX, WY + .028, WR) @ AX["y"])
    for nm, q, sx, sy in (("FR", MIRROR, 1, -1), ("BL", S(-1, 1, 1), -1, 1), ("BR", S(-1, -1, 1), -1, -1)):
        M.like("Leg" + nm, "LegFL", q, (LX * sx, LY * sy, HZ), leg=1)
        M.like("Wheel" + nm, "WheelFL", q, (WX * sx, WY * sy, WR), "Leg" + nm, wheel=1)
    # ---- trunk ----
    t = M.part("Turret", (0, 0, WAIST))
    t.lathe([(0, 0), (.165, 0), (.168, .014), (.150, .030), (.105, .040), (.092, .075), (.092, .20), (.110, .24), (0, .24)], (0, 0, .695), "z", "frame", 48)
    for i in range(6):
        t.lathe([(.094, 0), (.108, .006), (.108, .012), (.094, .018)], (0, 0, .772 + .021 * i), "z", "rubber", 44)
    for s in (-1, 1):  # waist rams
        for x in (-.075, .085):
            t.add(taper([(x * 1.25, .118 * s, .725), (x * 1.15, .135 * s, .84)], .014, .014, 14), None, "steel")
            t.add(taper([(x * 1.15, .135 * s, .84), (x, .150 * s, .955)], .008, .008, 12), None, "chrome")
    C = Prof(smooth_rows([(.88, .000, .135, .165, 2.3), (.98, .005, .160, .200, 2.4), (1.12, .012, .192, .245, 2.5), (1.28, .015, .205, .275, 2.6), (1.40, .010, .195, .280, 2.6), (1.50, .000, .160, .235, 2.4), (1.57, -.005, .110, .130, 2.1)], 30))
    sheet(t, lambda u, v: C.at(360 * u, lerp(.90, 1.565, v), -.016), 64, 24, .004, "frame", closed=True, edge=0, bead=0)
    for i in range(4):  # lames of the belly
        z1 = 1.075 - .046 * i
        s = patch(t, C, -100, 100, z1 - .060, z1, lambda a, h, u, v, i=i: .004 + .0015 * i + .009 * (1 - v), 28, 4, .004, "frame" if i % 2 else "armour", edge=.006, lift=.0011, bead=.0028, sides=(1, 1, 1, 0))
        for j in range(11):
            t.add(ball(.0040, 8, .6), s.frame(.05 + .9 * j / 10, .5, .0004), "brass")
    keel = lambda a, q=18: math.exp(-(a / q) ** 2)
    front = patch(t, C, lambda v: -lerp(72, 60, v ** 2), lambda v: lerp(72, 60, v ** 2), lambda u: 1.055 + .055 * abs(2 * u - 1) ** 1.7, lambda u: 1.480 + .0 * u,
                  lambda a, h, u, v: .014 + .026 * keel(a, 24) * (1 - .6 * v), 36, 20, .006, edge=.013, lift=.0018, bead=.0044)
    dm = front.frame(.5, .60, 0)
    nn = (Vector(dm.to_3x3() @ Vector((0, 0, 1))) + Vector((1.2, 0, 0))).normalized()
    dm = T(*(dm.translation + Vector((.006, 0, 0)))) @ Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))) @ R("x", -math.degrees(math.asin(nn.z)))
    put(t, [(bm, S(1.0, 1.0, 1.0) @ q, mt) for bm, q, mt in disc(.118)], dm)
    lay(t, front, rinceau(.30, .026, 5, .0030), front.flat(.5, .13))
    for sg in (-1, 1):
        fl = front.flat(.5 + sg * .30, .86)
        lay(t, front, flourish(.105, .0032), lambda x, y, fl=fl, sg=sg: fl(-sg * x + sg * .055, -y))
        q = sheet(t, (lambda u, v, sg=sg: front.at(.5 + sg * lerp(.30, .45, u if sg > 0 else 1 - u), lerp(.24, .60, v), .004)), 8, 6, .004, "frame", edge=.005, edgemat="frame", lift=.0008, bead=0)
        for i in range(5):
            t.add(box((.062, .010, .007), .0022, 2), q.frame(.5, .16 + .17 * i, .002) @ R("x", 24), "armour")
    for i in range(25):
        u = .03 + .94 * i / 24
        t.add(ball(.0034, 8, .6), front.frame(u, .035, .0016), "steel")
    for sg in (-1, 1):  # ribs down the flanks, under the arms
        for i in range(7):
            q = [C.at(sg * a, 1.085 + .034 * i, -.008) for a in np.linspace(76, 108, 7)]
            t.add(taper([tuple(k) for k in q], .0095, .0095, 8), None, "brass" if i in (0, 6) else "steel")
    back = patch(t, C, 112, 248, 1.06, 1.48, .012, 28, 14, .006, edge=.012, lift=.0018, bead=.0042)
    # reactor on the back: ribs, two gold flues, a lit seam
    pm = back.frame(.5, .46, .0)
    t.add(box((.25, .27, .10), .022, 3), pm @ T(0, 0, .035), "frame")
    for i in range(9):
        t.add(box((.20, .010, .030), .003, 1), pm @ T(0, -.105 + .026 * i, .085), "steel")
    t.add(box((.012, .215, .012), .003, 2), pm @ T(.110, 0, .083), "glow")
    t.add(box((.012, .215, .012), .003, 2), pm @ T(-.110, 0, .083), "glow")
    for s in (-1, 1):
        t.lathe([(.024, 0), (.026, .01), (.026, .20), (.031, .206), (.031, .220), (.026, .226), (.026, .250), (.021, .250), (.021, .18), (0, .18)], (-.250, .080 * s, 1.38), "z", "brass", 28)
    # gorget and shoulder yokes
    G = Prof([(1.44, -.002, .185, .245, 2.2), (1.52, -.004, .135, .165, 2.1), (1.60, -.006, .098, .104, 2.0)])
    g = sheet(t, lambda u, v: G.at(360 * u, lerp(1.455, 1.59, v ** 1.2), .012), 60, 10, .005, closed=True, edge=.012, lift=.0018, bead=.0040)
    lay(t, g, rinceau(.38, .022, 7, .0026), lambda x, y: ((x / .95) % 1.0, .48 + y / .15))
    t.lathe([(.086, 0), (.086, .05), (0, .05)], (-.006, 0, 1.575), "z", "rubber", 36)
    for s in (-1, 1):
        t.add(cyl(.082, .11, .010, 40), T(.0, .300 * s, SHO) @ AX["y"], "frame")
        t.add(lathe([(.082, 0), (.092, .006), (.092, .022), (.082, .028)], 40), T(0, .325 * s, SHO) @ AX["y" if s > 0 else "-y"], "brass")
    # pauldrons stand on the trunk, over the arms
    for s in (-1, 1):
        k0 = M.part("PlateL" if s > 0 else "PlateR", (0, .40 * s, SHO + .05), "Turret", shed=.7 if s > 0 else .45) if s > 0 else None
        if not k0:
            continue
        def dome(u, v):
            a = math.radians(lerp(-112, 112, u))
            h = lerp(-.085, .085, v)
            tt = min(1, (h + .105) / .16)
            q = .060 + .128 * math.sin(math.pi / 2 * tt) ** .75
            return (q * 1.02 * math.sin(a), .345 + h * 1.15 + .012 * math.cos(a) * 0, SHO + .012 + q * math.cos(a) * 1.0)
        f0 = Surf(dome)
        ok = f0.n(.5, .5)[2] > 0
        pd_ = sheet(k0, dome if ok else (lambda u, v: dome(1 - u, v)), 34, 16, .005, back="frame", edge=.012, lift=.0018, bead=.0044)
        put(k0, [(lathe([(.044, -.004), (.044, .004), (.040, .008), (.036, .004), (0, .009)], 40), Matrix(), "brass")] + rope(.042, .0026, 36), pd_.frame(.5, .62, .003))
        put(k0, crown(.046, .004), pd_.frame(.5, .62, .010) @ R("z", 0) @ T(0, -.013, 0))
        for sg in (-1, 1):
            lay(k0, pd_, rinceau(.150, .036, 3, .0032), pd_.flat(.5 + sg * .24, .56))
        for i in range(2):
            def lame(u, v, i=i):
                a = math.radians(lerp(-104 + 6 * i, 104 - 6 * i, u))
                h = .062 + .046 * i + .066 * v
                q = .186 - .010 * i + .006 * v
                return (q * 1.02 * math.sin(a), .345 + h * 1.15, SHO + .012 + q * math.cos(a))
            s_ = sheet(k0, lame if ok else (lambda u, v, l_=lame: l_(1 - u, v)), 28, 5, .004, "frame" if i == 0 else "armour", back="frame", edge=.007, lift=.0012, bead=.0034, sides=(1, 1, 0, 1))
            for j in range(9):
                k0.add(ball(.0040, 8, .6), s_.frame(.08 + .84 * j / 8, .55, .0004), "brass")
        k0.add(cyl(.020, .10, .003, 20), T(0, .355, SHO + .13), "steel")
    M.like("PlateR", "PlateL", MIRROR, (0, -.40, SHO + .05), "Turret", shed=.45)
    # ---- head: the janissary's dome with a dark face and one lit slit ----
    h = M.part("Head", (0, 0, 1.62), "Turret", scan=1)
    RX, RY = .150, .128
    base, tip = 1.755, 1.985
    def dome2(u, v):
        a = 2 * math.pi * u
        tt = v * .972
        q = ellipse(a, RX, RY, 2.15) * ((1 - tt ** 2.1) ** .72 * (1 + .035 * math.sin(math.pi * min(1, tt * 1.6))) * (1 - .10 * tt))
        fl = abs(math.sin(a * 9)) ** .7
        q *= 1 - .055 * (1 - fl) * math.sin(math.pi * min(1, max(0, (tt - .10) / .85))) ** .6
        return (q * math.cos(a), q * math.sin(a), base + (tip - base) * tt ** .92)
    sheet(h, dome2, 126, 20, .004, closed=True, edge=0, bead=0)
    bd = sheet(h, lambda u, v: (lambda a: (ellipse(a, RX + .006, RY + .006, 2.15) * math.cos(a), ellipse(a, RX + .006, RY + .006, 2.15) * math.sin(a), base - .008 + .042 * v))(2 * math.pi * u), 96, 4, .004, "frame", closed=True, edge=.006, lift=.0015, bead=.0030)
    lay(h, bd, rinceau(.80, .0110, 28, .0017), lambda x, y: ((x / .885) % 1.0, .5 + y / .042))
    h.add(lathe([(.022, -.012), (.025, -.004), (.018, .006), (.010, .014), (.014, .024), (.016, .030), (.012, .037), (.006, .045), (.0045, .066), (.0066, .071), (.0040, .079), (.001, .105), (0, .106)], 28), T(0, 0, tip - .010), "brass")
    fm = bd.frame(0.0, .5, .003)
    pts = [(-.038, -.020), (.038, -.020), (.043, .005), (.028, .038), (.012, .054), (0, .072), (-.012, .054), (-.028, .038), (-.043, .005)]
    h.add(moved(prism(pts, .005, .0015, 2), R("x", -90)), fm @ T(0, .002, .003) @ R("x", -7), "brass")
    put(h, crown(.058, .005), fm @ T(0, -.010, .007) @ R("x", -7))
    def peak(u, v):
        a = math.radians(lerp(-62, 62, u))
        q = ellipse(a, RX + .004, RY + .004, 2.15) + (.052 * math.cos(a * 1.3) ** .8 + .006) * v
        return (q * math.cos(a), q * math.sin(a), base + .004 - .022 * v ** 1.3)
    sheet(h, lambda u, v: peak(1 - u, v), 24, 6, .004, back="frame", edge=.007, lift=.0012, bead=.0034, sides=(1, 1, 0, 1))
    F = Prof(smooth_rows([(1.610, .020, .085, .080, 2.4), (1.66, .012, .122, .104, 2.5), (1.72, .004, .138, .116, 2.5), (1.77, 0, .140, .118, 2.4)]))
    sheet(h, lambda u, v: F.at(360 * u, lerp(1.612, 1.762, v), -.010), 48, 10, .004, "rubber", closed=True, edge=0, bead=0)
    mask = patch(h, F, -58, 58, lambda u: 1.618 + .020 * abs(2 * u - 1) ** 2, 1.700, lambda a, hh, u, v: .002 + .022 * math.exp(-(a / 20) ** 2) * (1 - .3 * v), 22, 8, .004, edge=.007, lift=.0012, bead=.0030)
    for i in range(5):
        for sg in (-1, 1):
            h.add(box((.0052, .030, .006), .0016, 1), mask.frame(.5 + sg * (.05 + .055 * i), .42, .001), "frame")
    sheet(h, lambda u, v: F.at(lerp(-54, 54, u), lerp(1.704, 1.742, v), -.002), 20, 3, .003, "glass", edge=0, bead=0)
    sheet(h, lambda u, v: F.at(lerp(-34, 34, u), lerp(1.7175, 1.7285, v), .0016), 20, 2, .002, "glow", edge=0, edgemat="glow", bead=0)
    for i in range(4):
        def ng(u, v, i=i):
            a = lerp(66 + 2 * i, 294 - 2 * i, u)
            q = ellipse(math.radians(a), RX + .002, RY + .002, 2.15) + .004 + .0035 * i + .006 * (1 - v)
            return (q * math.cos(math.radians(a)), q * math.sin(math.radians(a)), base + .006 - .036 * i - .046 * (1 - v))
        s_ = sheet(h, ng, 34, 4, .004, "armour" if i % 2 == 0 else "frame", back="frame", edge=.005, lift=.0011, bead=.0028, sides=(1, 1, 1, 0))
        for j in range(11):
            h.add(ball(.0032, 7, .6), s_.frame(.04 + .92 * j / 10, .55, .0004), "brass")
    for s in (-1, 1):
        put(h, boss(.026, .014) + rope(.0250, .0020, 26), T(.045, .131 * s, 1.700) @ AX["y" if s > 0 else "-y"] @ R("y", 0))
    # ---- arms: coil guns on a shaft through the shoulders ----
    u_ = M.part("Gun", (0, 0, SHO), "Turret")
    for s in (-1, 1):
        y = .415 * s
        u_.add(cyl(.060, .10, .008, 36), T(0, .385 * s, SHO) @ AX["y"], "frame")
        u_.add(loft([(-.02, .040, SHO - .055, SHO + .045, 4), (.06, .042, SHO - .115, SHO + .015, 4), (.14, .045, SHO - .150, SHO - .035, 4), (.20, .045, SHO - .160, SHO - .050, 4)], 20, 4, sub=3), T(0, y, 0), "frame")
        u_.add(prism([(.10, SHO - .175), (.46, SHO - .165), (.49, SHO - .150), (.49, SHO - .070), (.45, SHO - .048), (.16, SHO - .040), (.09, SHO - .075)], .076, .010, 3), T(0, y, 0), "frame")
        for q in (-1, 1):
            pl = [(.135, SHO - .160), (.400, SHO - .152), (.425, SHO - .135), (.405, SHO - .075), (.180, SHO - .062), (.125, SHO - .095)]
            u_.add(prism(pl, .007, .002, 2), T(0, y + .0405 * q, 0), "armour")
            u_.add(taper([(x, y + .0445 * q, z_) for x, z_ in pl + pl[:2]], .0022, .0022, 5), None, "brass")
            sf = Surf(lambda a_, v, q=q: (.275 + (a_ - .5) * .24 * -q, y + .0442 * q, SHO - .110 + (v - .5) * .07))
            lay(u_, sf, rinceau(.225, .024, 4, .0023), sf.flat(.5, .5), "brass", .0002, .8, 4)
        for i in range(6):
            u_.add(box((.011, .085, .020), .002, 1), T(.440 + 0 * i, y, SHO - .150 + .015 * i) @ S(1, 1, .4), "glow")
        # an upper guard rail like the rifle's telescope mount
        u_.lathe([(0, -.10), (.014, -.10), (.017, -.09), (.017, -.06), (.012, -.05), (.012, .06), (.019, .08), (.019, .11), (0, .105)], (.30, y, SHO - .005), "x", "gun", 24)
        u_.lathe([(.0165, .106), (.010, .110), (0, .111)], (.30, y, SHO - .005), "x", "glass", 24)
        for x in (.25, .35):
            u_.box((.018, .018, .040), (x, y, SHO - .032), "brass", .003)
        u_.tube([(.10, y - .045 * s, SHO - .14), (.06, y - .07 * s, SHO - .20), (.0, y - .10 * s, SHO - .19), (-.05, y - .11 * s, SHO - .10)], .012, "cable", 10, ribs=.011)
    c = M.part("BarrelL", (.46, .415, SHO - .110), "Gun", recoil=.035)
    zz = SHO - .110
    c.add(moved(cyl(.0215, .46, .002, 8, .0175), R("z", 22.5)), T(.700, .415, zz) @ AX["x"], "chrome", smooth=False)
    c.lathe([(.0215, 0), (.034, .003), (.034, .040), (.0215, .046)], (.475, .415, zz), "x", "brass", 32)
    for x in (.60, .72):
        c.lathe([(.020, 0), (.0275, .002), (.0275, .016), (.020, .018)], (x, .415, zz), "x", "brass", 28)
    for i in range(5):
        x = .800 + .024 * i
        c.lathe([(.018, 0), (.0275, .001), (.029, .004), (.029, .011), (.0275, .014), (.018, .015)], (x, .415, zz), "x", "steel" if i % 2 else "brass", 30)
        c.lathe([(.018, .0152), (.0225, .016), (.0225, .0230), (.018, .024)], (x, .415, zz), "x", "glow", 26)
    c.lathe([(.0095, .045), (.0095, .078), (.023, .084), (.030, .078), (.0275, .066), (.021, .046), (.0195, .018), (.024, .008), (.024, -.002), (.018, -.004)], (.922, .415, zz), "x", "brass", 34)
    M.like("BarrelR", "BarrelL", MIRROR, (.46, -.415, SHO - .110), "Gun", recoil=.035)
    # ---- a blue banner down the back, and one before the waist ----
    for nm, x0, a0, z0, L_, wd, lean in (("BannerBack", -.300, 180, 1.155, .53, .30, -.17), ("BannerFront", .182, 0, .985, .34, .17, .16)):
        f = M.part(nm, (x0, 0, z0), "Turret", sway=1)
        sg = 1 if a0 == 0 else -1
        def ban(u, v):
            y = (u - .5) * wd * (1 + .12 * (1 - v)) * sg
            q = 1 - v
            pt = .055 * (1 - abs(2 * u - 1)) * q
            return (x0 + lean * q + .010 * math.sin(u * 14 + q * 3) * q * sg, y, z0 - L_ * q - pt)
        s_ = sheet(f, ban, 18, 24, .004, "fabric", back="fabric", edge=.024, edgemat="shell", lift=.0008, bead=.0028, beadmat="shell")
        put(f, crown(wd * .50, .005), s_.frame(.5, .42 if sg < 0 else .36, .002))
        lay(f, s_, rinceau(L_ * .40, .036, 3, .0034), s_.flat(.5, .78, 90), "brass", .0012, .5, 4)
        f.cyl(.0085, wd * 1.12, (x0, 0, z0 + .004), "y", "brass", .002, 16)
        for q in (-1, 1):
            f.add(ball(.014, 12), T(x0, wd * .58 * q, z0 + .004), "brass")
    M.palette = dict(JPAL, armour=dict(JPAL["armour"], tile=.62), frame=dict(JPAL["frame"], tint=(78, 80, 84)), glow=dict(JPAL["glow"], tint=(120, 180, 235)))
    M.info_mud, M.dirt, M.chips, M.edge_reach = .24, .55, -.05, .0024
    M.lift = .003
    M.muzzles = [("BarrelL", (1.006, .415, zz)), ("BarrelR", (1.006, -.415, zz))]
    M.fx = {"smoke": [(-.25, .08, 1.62)], "spark": [(LX, .3, HZ), (-LX, -.3, HZ), (0, .1, 1.3)], "fire": [(-.25, 0, 1.4)]}
    return M
