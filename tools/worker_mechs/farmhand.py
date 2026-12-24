"""Machine_Farmhand: the reaper of crops. A light wading-bird machine that steps over the rows on long legs: a slim body, a seed
hopper on its back feeding a dibber under its chest, a canvas crop sack behind, and two sickle blades for hands. 1.45 m."""
import math
import random
import bmesh
from mathutils import Vector as V
from kit import AX, R, T, box, cut, cyl, lathe, loft, moved, prism, tube  # noqa: F401
from family import (aim, antenna, chassis, eye, guts, hoses, joint, lens, limb, mirror, on_shell, piston, plate_on, shell_bolts, shell_plate,
                    super_surface, vent)

HULL = [(-.245, .070, .93, 1.05), (-.20, .115, .895, 1.085), (-.08, .145, .865, 1.105), (.08, .140, .870, 1.105), (.19, .105, .905, 1.085), (.235, .065, .945, 1.055)]


def sickle(r=.34, th0=-6, th1=84, w=.062, t=.0065, n=26):
    """A forged sickle in the x/y plane, growing from the origin along +x and curling to -y: spine outside, ground edge inside,
    a raised fuller, teeth filed into the first half of the edge."""
    bm = bmesh.new()
    rings = []
    for i in range(n + 1):
        u = i / n
        th = math.radians(th0 + (th1 - th0) * u)
        ww = w * (1.0 - .15 * u) * min(1, (1 - u) * 3.2) ** .7 + .0015
        c = (r * math.sin(th), -r * (1 - math.cos(th)))
        out = (math.sin(th), math.cos(th))  # away from the arc's centre
        tooth = (.004 if (i % 2) else 0) if .10 < u < .55 else 0
        prof = ((0, .5), (.10, .5), (.34, .42), (.40, .30), (.62, .30), (.68, .36), (.86, .16), (1 - tooth / ww, .02))
        ring = []
        for s in (1, -1):
            for a, b in (prof if s > 0 else prof[::-1]):
                ring.append(bm.verts.new((c[0] - out[0] * a * ww, c[1] - out[1] * a * ww, s * b * t)))
        rings.append(ring)
    for a, b in zip(rings, rings[1:]):
        m = len(a)
        for j in range(m):
            bm.faces.new((a[j], a[(j + 1) % m], b[(j + 1) % m], b[j]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def sack():
    """A canvas crop sack hung open from its hoop: it bags out low down, with hanging folds and a gathered foot."""
    bm = bmesh.new()
    n, rows = 40, []
    prof = [(0, 1.0, 1.0), (-.018, 1.03, 1.02), (-.05, 1.06, 1.03), (-.10, 1.22, 1.08), (-.155, 1.42, 1.15), (-.205, 1.45, 1.14), (-.240, 1.25, .98), (-.258, .82, .66), (-.262, .3, .25)]
    for inner in (0, 1):
        for z, kx, ky in (prof if not inner else prof[:5][::-1]):
            r = []
            for i in range(n):
                a = math.tau * i / n
                d = min(1, -z / .05)
                fold = 1 + d * (.045 * math.sin(7 * a + z * 9) + .028 * math.sin(11 * a - z * 22 + 1) + .02 * math.sin(3 * a + z * 30)) - .05 * inner
                r.append(bm.verts.new((.052 * kx * fold * math.cos(a) - .010 * d, .098 * ky * fold * math.sin(a), z + .004 * d * math.sin(5 * a + 1))))
            rows.append((inner, r))
    out = [r for k, r in rows if not k]
    inn = [r for k, r in rows if k]
    for a, b in list(zip(out, out[1:])) + list(zip(inn, inn[1:])) + [(inn[-1], out[0])]:
        for i in range(n):
            bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    bm.faces.new(out[-1])
    bm.faces.new(inn[0])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def seeds(seed, count, radius):
    """A heap of seed: small eight-sided grains lying every way on a slight mound."""
    g = random.Random(seed)
    bm = bmesh.new()
    for _ in range(count):
        a, r = g.uniform(0, math.tau), radius * math.sqrt(g.random())
        m = T(r * math.cos(a), r * math.sin(a), .010 * (1 - (r / radius) ** 2) + g.uniform(-.001, .003)) @ R("z", g.uniform(0, 360)) @ R("y", g.uniform(-25, 25))
        k = g.uniform(.8, 1.2)
        p = [bm.verts.new(m @ V(v)) for v in ((.0085 * k, 0, 0), (0, .0042 * k, 0), (-.0085 * k, 0, 0), (0, -.0042 * k, 0), (0, 0, .0035 * k))]
        for i in range(4):
            bm.faces.new((p[i], p[(i + 1) % 4], p[4]))
    return bm


def build():
    M = chassis("Machine_Farmhand", {"fabric": dict(scan="hessian_230", tile=0.10, tint=(118, 100, 70), detail=1.0, rough=0.95, bump=0.0006), "bristle": dict(scan="Ground054", tile=0.05, tint=(150, 112, 58), detail=1.0, rough=0.7, bump=0.0),
                                    "paint2": dict(scan="PaintedMetal002", tile=0.5, tint=(74, 80, 54), detail=0.7, rough=0.55, rvar=0.7, paint=1, bump=0.00014)}, mud=0.45, chips=0.03, dirt=1.05)
    f = super_surface(HULL, 2.8)
    # ---- hips: a slim cross yoke under the body ----
    h = M.part("Hips", (0, 0, .85))
    h.add(prism([(-.08, .80), (-.05, .775), (.05, .775), (.08, .80), (.08, .845), (.05, .865), (-.05, .865), (-.08, .845)], .13, .007, 3), None, "frame")
    h.cyl(.040, .20, (0, 0, .82), "y", "gun", .004, 28)
    h.lathe([(0, -.02), (.070, -.02), (.080, -.012), (.080, .004), (.070, .010), (.070, .03), (0, .03)], (0, 0, .865), "z", "steel", 34)
    hoses(h, [(-.07, .035, .80), (-.12, .04, .83), (-.13, .045, .88), (-.10, .05, .93)], .006, 2, sym=True)

    # ---- body ----
    t = M.part("Torso", (0, 0, .89), "Hips")
    t.add(loft([(x, w - .020, lo + .018, hi - .020) for x, w, lo, hi in HULL], n=28, power=2.8, sub=2), None, "frame")
    for i, (x0, x1, a0, a1) in enumerate(((-.15, .0, -38, 44), (-.15, .0, 136, 218), (.02, .15, -38, 44), (.02, .15, 136, 218))):
        guts(t, f, x0, x1, a0, a1, 51 + i, 9, -.018, wires=4)
    for x in (-.175, .008, .165):
        t.add(shell_plate(f, x - .007, x + .007, -178, 178, -.006, .014, .003, 1, 34), None, "gun")
    t.add(shell_plate(f, .015, .155, 52, 128, .008, .014, .004, 6, 10, .10), None, "armour")
    shell_bolts(t, f, [(x, a) for x in (.030, .140) for a in (62, 118)], .008, .0055)
    vent(t, on_shell(f, .085, 90, .010) @ R("z", 90), .070, .060, 6, .012)
    t.add(shell_plate(f, -.16, .15, -126, -54, .003, .011, .004, 6, 8, .1), None, "paint2")
    for n, s in (("Shed_SideL", 1), ("Shed_SideR", -1)):
        a = lambda d: 90 - s * (90 - d)
        p = M.part(n, (0, s * .145, .98), "Torso", shed=.62 if s > 0 else .4)
        p.add(shell_plate(f, -.163, -.002, a(-42), a(48), .008, .013, .004, 6, 12, .10), None, "armour")
        p.add(shell_plate(f, .018, .154, a(-42), a(44), .008, .013, .004, 5, 12, .10), None, "paint2")
        p.add(shell_plate(f, -.02, .034, a(-14), a(14), .010, .005, .0015, 2, 4), None, "steel")
        shell_bolts(p, f, [(x, a(d)) for x in (-.150, -.016, .032, .142) for d in (-34, 36)], .008, .005)
    # prow under the neck
    t.add(prism([(.175, .925), (.225, .925), (.262, .955), (.262, 1.01), (.225, 1.045), (.175, 1.05)], .13, .007, 3), None, "armour")
    t.bolts([(.263, s * .045, z) for s in (-1, 1) for z in (.965, 1.0)], .005, .004, "x")
    # tail block the sack hangs from
    t.add(prism([(-.225, .935), (-.27, .95), (-.285, .99), (-.27, 1.035), (-.225, 1.045)], .17, .006, 2), None, "frame")
    t.cyl(.010, .25, (-.285, 0, 1.030), "y", "steel", .002, 14)

    # ---- hopper: a riveted seed drum on a cone, its lid, a sight glass, two feed pipes round to the dibber ----
    hp0 = (-.075, 0)
    t.lathe([(.050, 1.075), (.095, 1.080), (.100, 1.090), (.060, 1.100), (.052, 1.098), (.050, 1.075)], (*hp0, 0), "z", "gun", 32)
    k = M.part("Hopper", (*hp0, 1.10), "Torso")
    k.lathe([(0, 1.095), (.050, 1.095), (.054, 1.110), (.132, 1.185), (.138, 1.192), (.138, 1.200), (.134, 1.204), (.134, 1.320), (.139, 1.323), (.139, 1.334), (.128, 1.336), (.122, 1.330), (.122, 1.215), (0, 1.20)], (*hp0, 0), "z", "armour", 40)
    for z in (1.232, 1.290):
        k.lathe([(.1345, z - .009), (.1385, z - .008), (.1385, z + .008), (.1345, z + .009)], (*hp0, 0), "z", "steel", 40)
    for j in range(24):
        a = math.tau * j / 24
        k.add(lathe([(.0032, -.001), (.0032, .001), (0, .0026)], 6), T(hp0[0] + .1385 * math.cos(a), .1385 * math.sin(a), 1.196) @ R("z", math.degrees(a)) @ R("y", 90), "steel")
    for s in (-1, 1):  # sight glass: seed behind a slot
        m = T(*hp0, 1.262) @ R("z", 62 * s) @ T(.134, 0, 0)
        k.add(cut(box((.012, .036, .088), .004, 2), [box((.05, .018, .066), .004, 2)]), m, "gun")
        k.add(box((.005, .020, .068), 0), m, "brass")
        k.add(prism([(-.02, -.09), (.0, -.09), (.012, -.02), (.012, .11), (0, .11), (0, -.01)], .012, .002, 1), T(*hp0, 1.20) @ R("z", 118 * s) @ T(.128, 0, 0), "gun")  # legs of the cradle
    ld = M.part("Shed_Lid", (hp0[0], 0, 1.335), "Hopper", shed=.75)
    ld.lathe([(.141, 1.326), (.146, 1.330), (.146, 1.342), (.132, 1.350), (.050, 1.366), (.046, 1.372), (0, 1.374)], (*hp0, 0), "z", "paint2", 40)
    ld.lathe([(0, 1.334), (.13, 1.334), (.141, 1.326)], (*hp0, 0), "z", "gun", 40)
    for j in range(8):
        ld.add(box((.075, .007, .005), .0015, 1), T(*hp0, 1.3595) @ R("z", 45 * j) @ T(.088, 0, 0) @ R("y", 11), "paint2")
    ld.tube([(hp0[0], -.030, 1.370), (hp0[0], -.028, 1.392), (hp0[0], .028, 1.392), (hp0[0], .030, 1.370)], .006, "steel")
    for a in (35, 155, 275):
        m = T(*hp0, 1.332) @ R("z", a) @ T(.146, 0, 0)
        k.add(box((.012, .020, .030), .003, 1), m @ T(0, 0, -.018), "steel")
        ld.add(box((.010, .014, .018), .003, 1), m @ T(.003, 0, .004), "steel")
    k.cyl(.1215, .006, (*hp0, 1.306), "z", "bristle", 0, 28)
    k.add(seeds(3, 620, .118), T(*hp0, 1.309), "bristle")
    hoses(t, [(-.03, .055, 1.105), (.03, .150, 1.10), (.060, .172, 1.01), (.075, .145, .90), (.085, .055, .842)], .011, 1, sym=True, ribs=.010, mat="rubber")
    # dibber
    t.lathe([(0, .90), (.034, .90), (.034, .845), (.026, .835), (.026, .74), (.030, .735), (.030, .715), (.017, .712), (0, .712)], (.085, 0, 0), "z", "gun", 24)
    d = M.part("Dibber", (.085, 0, .74), "Torso")
    d.lathe([(0, .80), (.0145, .80), (.0145, .62), (.019, .616), (.019, .600), (.014, .595), (.012, .56), (.003, .505), (0, .503)], (.085, 0, 0), "z", "steel", 18)
    d.add(cut(box((.006, .044, .040), .0015, 1), [box((.02, .012, .10), 0)]), T(.085, 0, .578), "steel")
    # crop sack
    sk = M.part("Sack", (-.285, 0, 1.03), "Torso", spring=False)
    sk.add(sack(), T(-.352, 0, 1.030), "fabric")
    for j in range(22):  # the cord that laces it to its hoop
        a = math.tau * (j + .5) / 22
        r = V((.054 * math.cos(a), .100 * math.sin(a), 0))
        u = V((math.cos(a), math.sin(a), 0))
        s_ = V((-u.y, u.x, 0)) * .006
        o = V((-.352, 0, 1.030)) + r
        sk.add(tube([tuple(o + q) for q in (u * .006 + V((0, 0, -.022)), u * .009 + V((0, 0, .002)) + s_, V((0, 0, .012)) + s_, -u * .009 + V((0, 0, .002)) + s_ * 2, -u * .005 + V((0, 0, -.020)) + s_ * 2)], .0022, 5, 3), None, "cable")
    sk.add(tube([(-.352 + .052 * math.cos(a), .098 * math.sin(a), 1.030) for a in [math.tau * k / 16 for k in range(17)]], .006, 6, 2), None, "steel")
    for s in (-1, 1):
        sk.tube([(-.285, s * .085, 1.036), (-.300, s * .090, 1.052), (-.330, s * .092, 1.035), (-.345, s * .094, 1.0)], .007, "fabric")
        sk.lathe([(.007, -.006), (.012, -.006), (.012, .006), (.007, .006), (.007, -.006)], (-.285, s * .085, 1.030), "y", "brass", 14)
    antenna(M, "Antenna", (-.215, .055, 1.075), "Torso", .34)

    # ---- neck and head: long, low, a bird looking for grubs ----
    n0, n1 = (.205, 0, 1.03), (.300, 0, 1.205)
    nk = M.part("Neck", n0, "Torso")
    joint(nk, n0, .036, .070, bolts=5)
    limb(nk, (.212, 0, 1.045), (.292, 0, 1.188), .040, .032, .050, .038, "frame")
    hoses(nk, [(.17, .030, 1.03), (.175, .034, 1.11), (.235, .030, 1.19), (.275, .024, 1.222)], .005, 2, sym=True)
    joint(nk, n1, .027, .056, bolts=4)
    hd = M.part("Head", n1, "Neck")
    hd.add(prism([(.265, 1.195), (.330, 1.172), (.405, 1.170), (.425, 1.188), (.418, 1.232), (.35, 1.262), (.275, 1.255), (.255, 1.225)], .085, .008, 3), None, "frame")
    hd.add(prism([(.235, 1.238), (.262, 1.268), (.355, 1.284), (.420, 1.262), (.452, 1.238), (.446, 1.229), (.414, 1.247), (.352, 1.262), (.270, 1.252)], .125, .006, 3), None, "armour")  # long brow
    for s in (-1, 1):
        hd.add(prism([(.285, 1.180), (.385, 1.165), (.440, 1.196), (.425, 1.226), (.35, 1.258), (.280, 1.248)], .012, .004, 2), T(0, s * .052, 0), "paint2")
        hd.bolts([(.31, s * .059, 1.225), (.395, s * .059, 1.200)], .005, .004, "y" if s > 0 else "-y")
        lens(hd, T(.350, s * .058, 1.215) @ AX["y" if s > 0 else "-y"], .013)
    eye(hd, T(.425, 0, 1.204) @ R("y", 88), .0265)
    hd.add(prism([(.300, 1.172), (.400, 1.166), (.412, 1.150), (.395, 1.138), (.315, 1.150)], .055, .004, 2), None, "gun")  # jaw: soil probe
    for y in (-.014, .014):
        hd.add(lathe([(0, 0), (.004, 0), (.004, .035), (.001, .060), (0, .060)], 10), T(.395, y, 1.150) @ R("y", 118), "steel")

    # ---- arms: slim, a sickle each ----
    sh, el, wr = (.090, .185, 1.030), (-.010, .245, .840), (.170, .235, .730)
    t.cyl(.030, .33, (.090, 0, 1.030), "y", "gun", .003, 24)
    u = M.part("UpperArmL", sh, "Torso")
    joint(u, sh, .048, .070)
    limb(u, (.080, .197, .995), (el[0] + .008, el[1] - .004, el[2] + .022), .040, .034, .056, .044)
    joint(u, el, .033, .066, bolts=5)
    ps = M.part("Shed_PauldronL", (.09, .21, 1.06), "UpperArmL", shed=.5)
    g = super_surface([(-.072, .034, 1.0, 1.075), (-.056, .048, .985, 1.092), (0, .056, .972, 1.102), (.056, .048, .985, 1.092), (.072, .034, 1.0, 1.075)], 2.8)
    ps.add(moved(shell_plate(g, -.066, .066, -14, 116, .008, .010, .0035, 8, 12, .12), T(.09, .195, 0)), None, "armour")
    a = M.part("ForearmL", el, "UpperArmL")
    limb(a, (el[0] + .013, el[1], el[2] - .007), (wr[0] - .010, wr[1], wr[2] + .006), .042, .036, .050, .042)
    plate_on(a, el, wr, .062, (.45, .10, 1), .027, .009, .16, .86, .008, "armour", wrap=.010)
    plate_on(a, el, wr, .042, (0, 1, 0), .026, .007, .22, .80, .005, "paint2")
    joint(a, wr, .027, .062, bolts=5)
    hoses(a, [(-.035, .222, .895), (-.060, .226, .835), (-.020, .222, .780), (.06, .216, .735), (.125, .214, .722)], .0045, 2)
    piston(M, "Pist_ElbowL_1", "UpperArmL", (.118, .205, .985), "ForearmL", (.018, .222, .858), .010)
    b = M.part("BladeL", wr, "ForearmL")
    x, y, z = wr
    b.add(prism([(-.016, -.024), (.030, -.024), (.050, -.014), (.050, .014), (.030, .024), (-.016, .024)], .034, .004, 2), T(x + .008, y, z), "gun")
    b.add(box((.085, .058, .010), .003, 2), T(x + .075, y - .012, z + .009), "steel")
    b.add(box((.085, .058, .010), .003, 2), T(x + .075, y - .012, z - .009), "steel")
    for dx, dy in ((.050, -.030), (.050, .006), (.100, -.030), (.100, .006)):
        b.bolt(T(x + dx, y + dy, z + .014), .006, .006)
        b.bolt(T(x + dx, y + dy, z - .014) @ R("x", 180), .006, .006)
    b.add(sickle(), T(x + .060, y + .018, z), "alloy")
    # two small gathering fingers below the blade's heel
    for k_, dy in enumerate((-.020, .012)):
        b.add(tube([(x + .030, y + dy, z - .020), (x + .060, y + dy, z - .055), (x + .100, y + dy - .006, z - .068), (x + .135, y + dy - .012, z - .050)], .0065, 8, 4), None, "gun")
        b.add(lathe([(0, 0), (.008, 0), (.008, .016), (.004, .024), (0, .024)], 10), aim((x + .128, y + dy - .011, z - .054), (x + .15, y + dy - .014, z - .040))[0], "rubber")

    # ---- legs: a wader's, four long bones ----
    hp, kn, hk, an = (0, .125, .82), (.115, .140, .590), (-.090, .145, .335), (.015, .145, .065)
    th = M.part("ThighL", hp, "Hips")
    joint(th, (hp[0], .130, hp[2]), .052, .070)
    limb(th, (hp[0] + .010, .136, hp[2] - .018), (kn[0] - .010, kn[1], kn[2] + .018), .052, .042, .080, .054)
    joint(th, kn, .036, .076, bolts=5)
    plate_on(th, hp, kn, .078, (.85, .1, .45), .042, .010, .12, .86, .011, "armour", wrap=.012)
    plate_on(th, hp, kn, .056, (0, 1, 0), .032, .007, .24, .82, .006, "paint2")
    sn = M.part("ShinL", kn, "ThighL")
    limb(sn, (kn[0] - .012, kn[1], kn[2] - .015), (hk[0] + .012, hk[1], hk[2] + .015), .044, .034, .058, .040)
    joint(sn, hk, .030, .070, bolts=5)
    sp = M.part("Shed_ShinL", (.03, .145, .46), "ShinL", shed=.3)
    plate_on(sp, kn, hk, .064, (.75, 0, -.65), .032, .009, .12, .84, .010, "armour", wrap=.010)
    piston(M, "Pist_KneeL_1", "ThighL", (-.040, .138, .775), "ShinL", (.050, .143, .580), .011)
    me = M.part("MetaL", hk, "ShinL")
    limb(me, (hk[0] + .006, hk[1], hk[2] - .016), (an[0] - .006, an[1], an[2] + .016), .036, .028, .044, .032)
    joint(me, an, .024, .062, bolts=4)
    plate_on(me, hk, an, .050, (-.9, 0, -.35), .026, .008, .14, .82, .008, "paint2", wrap=.007)
    hoses(me, [(-.055, .120, .40), (-.115, .120, .355), (-.105, .122, .27), (-.05, .124, .17), (-.005, .126, .095)], .0045, 2)
    piston(M, "Pist_HockL_1", "ShinL", (.055, .145, .455), "MetaL", (-.060, .145, .326), .009)
    ft = M.part("FootL", an, "MetaL")
    fx, fy = .015, .145
    ft.add(prism([(-.030, .028), (.034, .028), (.030, .060), (.012, .086), (-.012, .086), (-.028, .062)], .052, .005, 2), T(fx, fy, 0), "frame")
    for ang, ln in ((0, .185), (32, .160), (-32, .160), (180, .105)):
        m = T(fx, fy, 0) @ R("z", ang)
        ft.add(prism([(.012, .010), (ln * .6, .008), (ln, .003), (ln + .012, .006), (ln * .85, .022), (ln * .5, .036), (.012, .056)], .030, .004, 1), m, "frame")
        ft.add(prism([(ln * .34, .045), (ln * .56, .037), (ln * .86, .0245), (ln * .82, .031), (ln * .52, .046), (ln * .34, .054)], .021, .002, 1), m, "armour")
        ft.add(box((ln * .80, .034, .009), .002, 1), m @ T(ln * .52, 0, .0045), "rubber")
        for g_ in range(3):
            ft.add(box((.007, .037, .006), 0), m @ T(ln * (.32 + .24 * g_), 0, .003), "rubber")
    M.part("Foot_L", (.05, .145, 0), "FootL")
    mirror(M, [n for n in M.parts if ((n.endswith("L") and n not in ("Shed_SideL", "Foot_L")) or "L_" in n)])
    M.part("Foot_R", (.05, -.145, 0), "FootR")

    M.seams += [("Torso", 2, .985), ("Shed_SideL", 2, 1.0), ("Shed_SideR", 2, 1.0), ("Head", 1, 0)]
    M.seam, M.rivets, M.under = .0012, .022, ["Torso"]
    M.decals += [("F-07", "Shed_SideL", (-.08, .152, .985), "y", .032)]
    M.spins = {"Neck": "y"}
    for n, at, p in (("Fx_Eye", (.45, 0, 1.204), "Head"), ("Fx_Core", (0, 0, .98), "Torso"), ("Fx_Seed", (.085, 0, .50), "Dibber"), ("Fx_BladeL", (x + .31, y - .10, z), "BladeL"), ("Fx_BladeR", (x + .31, -y + .10, z), "BladeR"),
                     ("Fx_Spark_1", (-.07, .14, .98), "Torso"), ("Fx_Spark_2", (.08, -.14, .95), "Torso"), ("Fx_Spark_3", (-.01, .25, .84), "UpperArmL"), ("Fx_Spark_4", (.115, -.15, .59), "ThighR"),
                     ("Fx_Smoke_1", (.085, 0, 1.12), "Torso"), ("Fx_Smoke_2", (-.075, 0, 1.36), "Hopper"), ("Fx_Fire_1", (-.075, 0, 1.33), "Hopper"), ("Fx_Leak_1", (.07, .21, .92), "UpperArmL"), ("Fx_Leak_2", (.0, -.14, .68), "ThighR")):
        M.part(n, at, p)
    M.mass = 85
    M.legs = {s: dict(bones=("Thigh" + s, "Shin" + s, "Meta" + s, "Foot" + s), toe=(.200, 0, 0), heel=(-.092, 0, 0)) for s in "LR"}
    M.arms = {s: ("UpperArm" + s, "Forearm" + s, "Blade" + s) for s in "LR"}
    M.footprint = ("Torso", "Hips", "FootL", "FootR", "ThighL", "ThighR", "ShinL", "ShinR", "Hopper")
    M.solid = {"torso": ["Torso", "Shed_SideL", "Shed_SideR"], "back": ["Hopper", "Sack"], "head": ["Head"], "neck": ["Neck"], "arm": ["UpperArmL"], "forearm": ["ForearmL"], "hand": ["BladeL"], "leg": ["ThighL"], "shin": ["ShinL", "MetaL"], "foot": ["FootL"], "hips": ["Hips"]}
    return M


def motion(K):
    """Its clips. It reaps with crossing strokes of both sickles, gathers, and steps on; sowing, the dibber stabs and seeds."""
    import motion as m
    calm = {"aLx": .02, "aRx": .02, "aLz": .05, "aRz": .05, "aLp": 58, "aRp": 58, "aLw": 6, "aRw": -6}
    alert = m.add(calm, {"hz": -.05, "tp": 6, "np": -4, "s:Neck": 8, "aLp": -46, "aRp": -46, "aLw": 26, "aRw": -26, "aLz": .06, "aRz": .06, "aLy": .03, "aRy": -.03, "fLx": .04, "fRx": -.05})
    S = dict(calm=calm, alert=alert, push=1.1, legscale=1.2, death_drop=-.66, death_roll=16, death_pitch=8, splay=dict(fLx=.20, fRx=-.20, fLy=.10, fRy=-.08, aLz=.12, aRz=.14, aLp=-30, aRp=-34),
             walk=dict(period=.80, speed=1.80, duty=.58, lift=.145, drop=-.055, bob=.016, sway=.020, lean=4, roll=2, twist=4, arm=.03, narrow=.05, heel=30, strike=4, nod=2.5),
             run=dict(period=.5667, speed=3.4, duty=.34, lift=.21, drop=-.085, bob=.028, sway=.010, lean=11, roll=2, twist=6, arm=.05, narrow=.06, heel=34, strike=4, nod=2.5))
    C, al0, shot, gait = m.biped(S)
    st = {"hz": -.27, "hx": -.05, "tp": 30, "np": 4, "s:Neck": 6, "fLx": .10, "fRx": -.12, "fLy": .02}
    # Reaping: out wide, a level cross stroke with the left, the right follows through the other way, both gather and draw back
    op = {"aLy": .14, "aRy": -.14, "aLw": 62, "aRw": -62, "aLp": -26, "aRp": -26, "aLx": .02, "aRx": .02, "aLz": -.06, "aRz": -.06}
    cl_l = {"aLy": -.12, "aLw": -34, "aLp": -24, "aLx": .14, "aLz": -.04}
    cl_r = {"aRy": .12, "aRw": 34, "aRp": -24, "aRx": .14, "aRz": -.02}
    pick = lambda d, s: {k: v for k, v in d.items() if k[1] == s}
    P = lambda l, r, **b: m.add(st, l, r, b)
    C["Work"] = (m.track([(0, P(pick(op, "L"), pick(op, "R"), tw=6)), (.32, P(pick(op, "L"), pick(op, "R"), tw=16, hr=1, nw=-8)), (.52, P(cl_l, pick(op, "R"), tw=-12, hz=-.015, nw=6)), (.70, P(cl_l, pick(op, "R"), tw=-20, nw=10)),
                          (.95, P(pick(op, "L"), pick(op, "R"), tw=-20, nw=10)), (1.15, P(pick(op, "L"), cl_r, tw=12, hz=-.015, nw=-6)), (1.33, P(pick(op, "L"), cl_r, tw=18, nw=-10)),
                          (1.75, P(cl_l, cl_r, hz=-.03, tp=6, np=6)), (2.05, P(m.add(cl_l, dict(aLx=-.13, aLz=.10, aLp=18)), m.add(cl_r, dict(aRx=-.13, aRz=.10, aRp=18)), hz=.03, tp=-6)), (2.35, P(m.add(cl_l, dict(aLx=-.13, aLz=.12, aLp=22)), m.add(cl_r, dict(aRx=-.13, aRz=.12, aRp=22)), hz=.03, tp=-6))], loop=2.8), 2.8, True, dict(cuts=[.45, 1.08]))
    # Sowing: stands over the row, the dibber stabs three holes, dropping seed in each, blades held clear
    hold = m.add({"hz": -.30, "tp": 2, "np": 26, "s:Neck": 22, "aLx": .02, "aRx": .02, "aLz": .10, "aRz": .10, "aLp": -20, "aRp": -20, "aLw": 40, "aRw": -40, "fLx": .10, "fRx": -.10, "fLy": .05, "fRy": -.05})
    dz = -(.503 - .30) + .012
    keys = []
    for i in range(3):
        t0, w = i * 1.0, dict(hx=.05 * (i - 1), nw=0)
        keys += [(t0 + .0, m.add(hold, w)), (t0 + .22, m.add(hold, w, {"z:Dibber": .015, "hz": .008})), (t0 + .38, m.add(hold, w, {"z:Dibber": dz, "hz": -.010})), (t0 + .58, m.add(hold, w, {"z:Dibber": dz, "hz": -.010})), (t0 + .78, m.add(hold, w, {"z:Dibber": 0}))]
    C["Work_Sow"] = (m.track(keys, loop=3.0), 3.0, True, dict(cuts=[.38, 1.38, 2.38]))
    C["Attack"] = shot([(.20, {"hx": -.03, "tw": -20, "aRy": -.12, "aRw": -40, "aRz": .10, "aRx": -.02, "tp": -2}), (.32, {"hx": .10, "tw": 20, "tp": 12, "hz": -.03, "aRy": .14, "aRw": 62, "aRx": .20, "aRz": .0}), (.42, {"hx": .10, "tw": 26, "tp": 13, "hz": -.03, "aRy": .18, "aRw": 74, "aRx": .16}), (.72, {"hx": .02, "tw": 5, "tp": 3})], .98, strike=.32)
    return C
