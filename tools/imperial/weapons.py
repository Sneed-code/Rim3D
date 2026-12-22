"""The janissary's arms (docs/design/imperial.md): IMP_PIECE=LongRifle | Kilij | Scabbard. x forward (muzzle, point), y left, z up; the grip at the origin."""
import os
from fit import *

PIECE = os.environ.get("IMP_PIECE", "LongRifle")
PAL = {
    "armour": dict(scan="PaintedMetal004", tile=0.3, tint=(202, 197, 184), detail=0.7, rough=0.40, rvar=0.7, paint=1, bump=0.00008),
    "frame": dict(scan="PaintedMetal004", tile=0.25, tint=(56, 58, 62), detail=0.7, rough=0.45, rvar=0.7, paint=1, bump=0.00008),
    "brass": dict(scan="Metal048A", tile=0.18, tint=(178, 134, 62), detail=0.9, rough=0.28, rvar=0.8, metal=1, bump=0.00002),
    "steel": dict(scan="Metal032", tile=0.25, tint=(168, 168, 168), detail=0.8, rough=0.24, metal=1, bump=0.00002),
    "chrome": dict(scan="Metal049A", tile=0.25, tint=(52, 58, 74), detail=0.8, rough=0.30, metal=1, bump=0.00002),
    "gun": dict(scan="Metal012", tile=0.2, tint=(46, 47, 50), detail=0.7, rough=0.38, metal=1, bump=0.00003),
    "carbon": dict(scan="Wood067", tile=0.34, tint=(74, 42, 24), detail=1.2, rough=0.34, rvar=0.6, bump=0.00010),
    "polymer": dict(scan="Leather026", tile=0.14, tint=(24, 36, 78), detail=0.8, rough=0.5, bump=0.0003),
    "fabric": dict(scan="Fabric045", tile=0.10, tint=(24, 46, 104), detail=0.9, rough=0.88, bump=0.0003),
    "shell": dict(scan="Plastic013A", tile=0.2, tint=(214, 204, 178), detail=0.5, rough=0.30, bump=0.00002),
    "glass": dict(scan="Metal032", tile=1.0, tint=(12, 30, 96), detail=0.1, rough=0.10, rvar=0.05, bump=0.0),
    "glow": dict(scan="Metal032", tile=1.0, tint=(110, 170, 230), detail=0.1, rough=0.2, rvar=0.1, bump=0.0, emit=(70, 140, 235)),
    "soil": (70, 60, 50),
}


def side_vine(p, L, A, n, at, side, r, depth):
    """A vine on a flat flank: at = middle (x, z), side = +1 left, -1 right, depth = y of the flank."""
    s = Surf(lambda u, v: (at[0] + (u - .5) * L * -side, depth * side, at[1] + (v - .5) * A * 2.4))
    lay(p, s, rinceau(L * .96, A, n, r), s.flat(.5, .5), "brass", .0002, .8, 4)


def rifle():
    M = Model("Gun_ConcordLongRifle")
    b = M.part("Body")
    # stock: a slim wrist swelling to the old trumpet butt, five-sided, bone plate at the end
    sec = [(-.40, .034, -.150, .000), (-.33, .029, -.128, .004), (-.24, .0215, -.092, .012), (-.15, .0175, -.052, .020), (-.07, .0165, -.022, .030), (.00, .0170, -.006, .040), (.05, .0190, .000, .046)]
    b.add(loft([(x, w, lo, hi, 4.5) for x, w, lo, hi in sec], 20, 4.5, sub=4), None, "carbon")
    b.add(loft([(-.418, .031, -.150, -.004, 4), (-.412, .036, -.156, .003, 4), (-.402, .0365, -.156, .004, 4), (-.398, .0355, -.153, .003, 4)], 20, 4, sub=1), None, "shell")
    b.add(loft([(-.399, .0362, -.1545, .0035, 4), (-.392, .0362, -.1535, .0040, 4)], 20, 4, sub=1), None, "brass")
    b.add(loft([(-.372, .0345, -.1455, .0040, 4.5), (-.364, .0340, -.1430, .0045, 4.5)], 20, 4.5, sub=1), None, "brass")
    for s in (-1, 1):
        for x, zc, w, r_ in ((-.330, -.064, .0305, .024), (-.262, -.044, .0245, .015)):  # bone roundels set in gold
            b.lathe([(r_, -.003), (r_, .0012), (r_ * .88, .0018), (r_ * .84, .0008)], (x, w * s, zc), "y" if s > 0 else "-y", "brass", 32)
            b.lathe([(r_ * .85, .0008), (r_ * .4, .0016), (0, .0018)], (x, w * s, zc), "y" if s > 0 else "-y", "shell", 32)
        put(b, crown(.030, .002), T(-.330, .0315 * s, -.075) @ (R("z", 180) if s > 0 else Matrix()) @ R("x", 90))
        side_vine(b, .115, .010, 4, (-.165, -.020), s, .0011, .0200)
    # trigger and guard
    b.add(taper([(.020, 0, -.004), (.014, 0, -.018), (.018, 0, -.030)], .0032, .0022, 8), None, "brass")
    b.tube([(-.030, 0, -.010), (-.022, 0, -.034), (.010, 0, -.044), (.045, 0, -.038), (.058, 0, -.008)], .0032, "brass", 8)
    # receiver: white plates over a dark frame, a lit cell window, a lock plate with its vine
    b.add(prism([(-.045, .034), (.030, .002), (.300, .000), (.318, .012), (.318, .060), (.290, .072), (.020, .074), (-.030, .060)], .036, .004, 2), None, "frame")
    for s in (-1, 1):
        b.add(prism([(-.028, .036), (.034, .008), (.185, .006), (.200, .020), (.188, .052), (.020, .064), (-.018, .054)], .005, .0018, 2), T(0, .0195 * s, 0), "armour")
        b.add(taper([(x, .0222 * s, z_) for x, z_ in ((-.026, .037), (.034, .0095), (.184, .0075), (.1985, .020), (.187, .0505), (.021, .0625), (-.017, .053), (-.026, .037))], .0014, .0014, 5), None, "brass")
        side_vine(b, .130, .013, 4, (.090, .034), s, .0013, .0222)
        b.add(box((.080, .004, .024), .003, 2), T(.250, .0185 * s, .036), "gun")
        for i in range(6):
            b.add(box((.0070, .0045, .017), .0012, 1), T(.2205 + .0118 * i, .0195 * s, .036), "glow")
        for x, z_ in ((.208, .062), (.298, .060), (.300, .012)):
            b.add(cyl(.0035, .003, .0006, 6), T(x, .0185 * s, z_) @ AX["y"], "steel", smooth=False)
    # charging lever in the old lock's place
    b.add(taper([(.060, -.022, .060), (.052, -.034, .072), (.034, -.040, .082), (.024, -.040, .092)], .0055, .0035, 8, .8), None, "steel")
    b.add(ball(.0070, 14), T(.022, -.040, .096), "brass")
    b.cyl(.010, .008, (.060, -.024, .056), "y", "brass", .0015, 20)
    # magazine cell under the receiver
    b.add(prism([(.095, .004), (.165, .004), (.178, -.062), (.112, -.066)], .028, .005, 2), None, "frame")
    b.add(prism([(.109, -.060), (.181, -.056), (.183, -.066), (.111, -.071)], .032, .003, 2), None, "brass")
    b.box((.030, .0295, .005), (.143, 0, -.030), "glow", .001)
    # telescope: brass tube on two rings
    b.lathe([(.0, -.150), (.0125, -.150), (.0150, -.146), (.0150, -.120), (.0110, -.114), (.0110, .070), (.0150, .080), (.0170, .110), (.0170, .136), (.0150, .139), (.0140, .130), (0, .128)], (.120, 0, .108), "x", "gun", 28)
    for x, r_ in ((-.012, .0162), (.012, .0125), (.190, .0128), (.236, .0182), (.253, .0182)):
        b.lathe([(r_ - .004, -.003), (r_, -.0025), (r_, .0025), (r_ - .004, .003)], (x, 0, .108), "x", "brass", 28)
    b.lathe([(.0135, 0), (0, .0025)], (.249, 0, .108), "x", "glass", 24)
    for x in (.045, .165):
        b.add(prism([(-.010, .070), (.010, .070), (.007, .099), (-.007, .099)], .014, .002, 1), T(x, 0, 0), "steel")
        b.lathe([(.0112, -.007), (.0140, -.007), (.0140, .007), (.0112, .007)], (x, 0, .108), "x", "steel", 24)
    b.cyl(.0060, .020, (.105, 0, .124), "z", "brass", .001, 16)
    # fore-end of wood under a long eight-sided barrel, gold bands round both
    b.add(loft([(.300, .0190, .002, .050, 3.5), (.340, .0180, .006, .050, 3.2), (.560, .0155, .014, .049, 3.0), (.740, .0135, .019, .048, 2.8), (.765, .0110, .023, .047, 2.6)], 18, 3, sub=3), None, "carbon")
    b.add(moved(cyl(.0140, .620, .0015, 8, .0112), R("z", 22.5)), T(.620, 0, .052) @ AX["x"], "chrome", smooth=False)
    for x in (.365, .495, .625, .745):
        q = (x - .30) / .46
        w = lerp(.0205, .0152, q)
        lo, hi = lerp(.004, .0165, q), .0675 - .001 * q
        b.add(loft([(x - .009, w, lo, hi, 2.6), (x - .007, w + .0012, lo - .0012, hi + .0012, 2.6), (x + .007, w + .0012, lo - .0012, hi + .0012, 2.6), (x + .009, w, lo, hi, 2.6)], 24, 2.6, sub=1), None, "brass")
    # muzzle: lit coils behind a flared crown
    for i in range(5):
        x = .800 + .020 * i
        b.lathe([(.0118, 0), (.0172, .001), (.0180, .003), (.0180, .009), (.0172, .011), (.0118, .012)], (x, 0, .052), "x", "steel" if i % 2 else "brass", 28)
        b.lathe([(.0118, .0125), (.0140, .0130), (.0140, .0185), (.0118, .0190)], (x, 0, .052), "x", "glow", 24)
    b.lathe([(.0060, .040), (.0060, .062), (.0150, .066), (.0195, .062), (.0180, .054), (.0135, .040), (.0125, .014), (.0150, .006), (.0150, -.002), (.0110, -.004)], (.905, 0, .052), "x", "brass", 32)
    b.add(prism([(0, 0), (.022, 0), (.004, .013)], .003, .0008, 1), T(.930, 0, .066), "brass")
    # ramrod-shaped cooling rod under the barrel, sling loops
    b.cyl(.0040, .52, (.560, 0, .008), "x", "steel", .001, 12)
    b.lathe([(.0040, 0), (.0060, .004), (.0060, .014), (0, .017)], (.815, 0, .008), "x", "brass", 16)
    for x, z_ in ((.495, .002), (-.300, -.118)):
        b.tube([(x - .012, 0, z_), (x - .012, 0, z_ - .016), (x + .012, 0, z_ - .016), (x + .012, 0, z_)], .0022, "brass", 6)
    M.palette, M.info_mud, M.dirt, M.chips, M.lift = PAL, 0, .40, -.05, 0
    M.edge_reach = .0024
    M.muzzles, M.fx = [("Body", (.971, 0, .052))], {}
    return M


def curve(t, L=.80):
    """The sabre's line: nearly straight, then a deep curve; returns point (x, z) and direction."""
    f = lambda q: np.array([L * q - .055 * q ** 3, -.012 * math.sin(q * 3) + .155 * max(0, q - .18) ** 2.0])
    p = f(t)
    d = f(t + .01) - f(t - .01)
    return p, d / np.linalg.norm(d)


def section(t, grow=0.0):
    """Half widths of the blade there: towards the back, towards the edge, half thickness."""
    w = lerp(.0170, .0135, min(1, t / .62))
    y = max(0.0, min(1.0, (t - .64) / .05))
    y = y * y * (3 - 2 * y)
    back = w + .0055 * y  # the flared last third, sharp on both sides
    edge = w + .001 * y
    tip = max(0.0, (t - .80) / .20)
    back *= math.sqrt(max(0, 1 - tip ** 1.7)) if tip else 1
    edge *= math.sqrt(max(0, 1 - tip ** 3)) if tip else 1
    return back + grow, edge + grow, lerp(.0036, .0018, t) * (math.sqrt(max(.02, 1 - tip ** 3)) if tip else 1) + grow


def blade_mesh(part):
    bm = bmesh.new()
    rows = []
    N = 60
    for i in range(N + 1):
        t = i / N
        p, d = curve(min(t, .989) + max(0, t - .989) * .3)
        n_ = np.array([-d[1], d[0]])
        bk, ed, th = section(t)
        pts = [(-ed, 0), (-ed * .55, th * .75), (-.004, th), (.002, th * .52), (.0085 * bk / .017, th * .52), (.0105 * bk / .017, th), (bk, th * (.85 if t < .62 else .10))]
        ring = [(q, y) for q, y in pts] + [(q, -y) for q, y in pts[::-1][:-1]]
        rows.append([bm.verts.new((p[0] + n_[0] * q, y, p[1] + n_[1] * q)) for q, y in ring])
    for a, b in zip(rows, rows[1:]):
        for k in range(len(a)):
            bm.faces.new((a[k], a[(k + 1) % len(a)], b[(k + 1) % len(a)], b[k]))
    bm.faces.new(rows[0])
    bm.faces.new(rows[-1])
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=.00002)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    part.add(bm, T(.050, 0, 0), "steel")


def kilij():
    M = Model("MeleeWeapon_Kilij")
    b = M.part("Body")
    blade_mesh(b)
    for s in (-1, 1):  # gold worked into the strong of the blade
        def fn(u, v, s=s):
            t = lerp(.02, .30, u if s < 0 else 1 - u)
            p, d = curve(t)
            n_ = np.array([-d[1], d[0]])
            q = (v - .5) * .016 - .003
            return (.050 + p[0] + n_[0] * q, s * (section(t)[2] + .0001), p[1] + n_[1] * q)
        sf = Surf(fn)
        lay(b, sf, rinceau(.205, .0062, 9, .0007), sf.flat(.5, .5), "brass", .0, .5, 4)
    # cross guard with drooping arms and long tongues over the blade
    for s in (-1, 1):
        b.add(taper([(.046, 0, 0), (.047, 0, .030 * s), (.050, 0, .058 * s), (.058, 0, .076 * s)], .0066, .0042, 10, .8, [(0, 1, 0)] * 4), None, "brass")
        b.add(ball(.0080, 14), T(.060, 0, .080 * s), "brass")
        b.add(prism([(.040, -.012), (.052, -.010), (.092, 0), (.052, .010), (.040, .012), (.016, 0)], .0030, .0010, 2), T(0, .0062 * s, 0), "brass")
        b.add(ball(.0055, 12, .6), T(.050, .0078 * s, 0) @ AX["y" if s > 0 else "-y"], "glass")
    # grip: bone scales, pinned, bending forward into the pistol-shaped pommel
    sec = [((.040, 0), .0125, .0098), ((.010, .0005), .0135, .0110), ((-.030, .0), .0145, .0112), ((-.070, -.004), .0140, .0108), ((-.095, -.014), .0165, .0118), ((-.108, -.032), .0180, .0126), ((-.110, -.050), .0130, .0110), ((-.108, -.060), .0050, .0050)]
    bm = bmesh.new()
    P = np.array([q[0] for q in sec], float)
    rows = []
    for i, (p, w, th) in enumerate(sec):
        d = P[min(i + 1, len(P) - 1)] - P[max(0, i - 1)]
        d /= np.linalg.norm(d)
        n_ = np.array([-d[1], d[0]])
        rows.append([bm.verts.new((p[0] + n_[0] * w * math.cos(a), th * math.sin(a), p[1] + n_[1] * w * math.cos(a))) for a in np.linspace(0, 2 * math.pi, 21)[:-1]])
    for a, c in zip(rows, rows[1:]):
        for k in range(20):
            bm.faces.new((a[k], a[(k + 1) % 20], c[(k + 1) % 20], c[k]))
    bm.faces.new(rows[0])
    bm.faces.new(rows[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=1, use_grid_fill=True, smooth=.6)
    b.add(bm, None, "shell")
    for x in (.028, -.018, -.062):
        for s in (-1, 1):
            b.lathe([(.0036, -.002), (.0036, .001), (.002, .0022), (0, .0024)], (x, .0112 * s, 0 if x > -.05 else -.003), "y" if s > 0 else "-y", "brass", 14)
    b.lathe([(.0118, -.004), (.0150, -.003), (.0150, .003), (.0118, .004)], (.032, 0, 0), "x", "brass", 28)
    b.lathe([(.0040, -.014), (.0040, .014)], (-.106, 0, -.036), "y", "brass", 14)
    # sword knot
    b.tube([(-.106, .014, -.036), (-.112, .020, -.060), (-.104, .010, -.090), (-.108, 0, -.115)], .0022, "fabric", 6)
    b.add(ball(.0085, 12), T(-.108, 0, -.120), "brass")
    for i in range(14):
        a = 2 * math.pi * i / 14
        b.add(taper([(-.108 + .004 * math.cos(a), .004 * math.sin(a), -.124), (-.108 + .008 * math.cos(a), .008 * math.sin(a), -.150), (-.108 + .008 * math.cos(a), .008 * math.sin(a), -.170)], .0022, .0014, 5), None, "fabric")
    M.palette, M.info_mud, M.dirt, M.chips, M.lift = PAL, 0, .22, -.08, 0
    M.edge_reach = .0024
    M.muzzles, M.fx = [], {}
    return M


def scabbard():
    M = Model("Scabbard_Kilij")
    b = M.part("Body")
    def fn(t0, t1, grow):
        def f(u, v):
            t = lerp(t0, t1, v)
            q = min(t, .999)
            p, d = curve(q)
            n_ = np.array([-d[1], d[0]])
            bk, ed, th = section(min(t, .86))
            a = 2 * math.pi * u
            w = (bk + ed) / 2 + .0035 + grow
            if t > .93:
                w *= math.sqrt(max(0, 1 - ((t - .93) / .09) ** 2))
            m = (bk - ed) / 2
            ts = (th + .0058 + grow) * (1 if t < .93 else math.sqrt(max(0.02, 1 - ((t - .93) / .09) ** 2)))
            c, s = math.cos(a), math.sin(a)
            r_ = (abs(c) ** 2.6 + abs(s) ** 2.6) ** (-1 / 2.6)
            return (.050 + p[0] + n_[0] * (m + w * r_ * c), -ts * r_ * s, p[1] + n_[1] * (m + w * r_ * c))
        return f
    sheet(b, fn(.012, 1.018, 0), 24, 60, .002, "polymer", closed=True, edge=0, edgemat="polymer", bead=0, inside=False)
    for t0, t1 in ((.0, .13), (.26, .33), (.52, .59), (.84, 1.02)):
        s = sheet(b, fn(t0, t1, .0014), 24, max(6, int((t1 - t0) * 70)), .002, "brass", closed=True, edge=.003, lift=.0010, bead=.0016, sides=(0, 0, 1, t1 < 1))
        L = (t1 - t0) * .8
        for u0 in (.25, .75):
            lay(b, s, rinceau(L * .75, .0085, max(1, int(L / .03)), .0010), s.flat(u0, .48 if t1 < 1 else .40, 90), "brass", .0004, .9, 4)
        if t1 < .8:
            b.add(ball(.0065, 12, .7), s.frame(.75, .5, .001), "glass")
            b.add(ball(.0065, 12, .7), s.frame(.25, .5, .001), "glass")
    for t in (.295, .555):
        p, d = curve(t)
        q = section(t)[0] + .010
        n_ = np.array([-d[1], d[0]])
        c = np.array([.05 + p[0] + n_[0] * q, 0, p[1] + n_[1] * q])
        b.add(taper([c + np.array([.009 * math.cos(a), 0, .009 * math.sin(a)]) for a in np.linspace(0, 2 * math.pi, 15)], .0018, .0018, 6), None, "brass")
    M.palette, M.info_mud, M.dirt, M.chips, M.lift = PAL, 0, .4, -.06, 0
    M.edge_reach = .0024
    M.muzzles, M.fx = [], {}
    return M


def build():
    return {"LongRifle": rifle, "Kilij": kilij, "Scabbard": scabbard}[PIECE]()
