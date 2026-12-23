"""The janissaries' arms from sneed's second picture: IMP_PIECE=MachineGun | Shotgun | Cleaver. x forward, y left, z up; the trigger hand's grip at the origin."""
import os
from elite_arms import *

PIECE = os.environ.get("IMP_PIECE", "MachineGun")


def machinegun():
    """A belt-fed light machine gun: brown butt, a square receiver with an open feed, a green box with the belt climbing out of it, a pierced barrel jacket; 1.15 m."""
    M = Model("Gun_ConcordMachineGun")
    p = M.part("Body")
    pistolgrip(p, 1.05)
    z = .092
    # receiver and its hinged top cover
    rec = chamfer([(-.100, .036), (.060, .030), (.255, .030), (.255, .104), (-.100, .104)], .006)
    p.add(prism(rec, .056, .004, 2), None, "gun")
    both(p, .0280, rec, .0055, "gun", bv=.0024, back=.004, step=.009, rivets=[(-.084, .050), (-.084, .092), (.024, .046), (.090, .044), (.240, .044), (.240, .092)], rr=.0050, gw=.0026, gd=.0022,
         grooves=[[(-.100, .070), (.070, .070), (.084, .058), (.255, .058)], [(-.060, .070), (-.060, .104)]], fields=[(rect(-.044, .078, .056, .086), -.003, "glass", .001)])
    cov = chamfer([(-.104, .104), (.262, .104), (.262, .124), (.235, .140), (-.080, .140), (-.104, .126)], .006)
    p.add(prism(cov, .050, .005, 2), None, "gun")
    both(p, .0250, cov, .0045, "gun", bv=.0024, back=.004, step=.009, rivets=[(-.084, .118), (.060, .126), (.244, .114)], rr=.0044, grooves=[[(.074, .104), (.074, .140)], [(.182, .104), (.182, .140)]])
    slab(p, RIGHT(.128, -.0285, .098), chamfer([(-.046, -.020), (.046, -.020), (.046, .024), (-.046, .024)], .004), .007, "gun", bv=.0022, back=.003, fields=[(rect(-.040, -.014, .040, .018), -.010, "glass", .002)])
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        m = F(-.028, s_ * .0335, .052)
        p.add(lathe([(.0125, -.002), (.0125, .005), (.0100, .007), (.0070, .007), (.0055, .004), (0, .004)], 28), m, "steel")
        insignia(p, plane(F(.200, s_ * .0335, .080)), 0, 0, .014, 0, .0018, stand_in=orbit(.014), step=.004)
        p.box((.090, .010, .010), (-.030, s_ * .0320, .096), "steel", .002)
    # rear sight drum on ears
    for s_ in (-1, 1):
        p.add(prism(chamfer([(-.046, .138), (.022, .138), (.008, .176), (-.026, .176)], .005), .007, .0015, 1), T(0, s_ * .017, 0), "gun")
        p.add(lathe([(.0120, -.002), (.0120, .007), (.0095, .010), (0, .010)], 26), (LEFT if s_ > 0 else RIGHT)(-.010, s_ * .0205, .162), "steel")
    p.cyl(.0090, .032, (-.010, 0, .162), "y", "gun", .001, 24)
    # butt
    bt = chamfer([(-.380, .118), (-.150, .112), (-.100, .100), (-.100, .044), (-.150, .040), (-.240, .010), (-.370, -.050), (-.392, -.046)], .010)
    p.add(prism(bt, .044, .012, 3), None, "carbon")
    both(p, .0200, chamfer([(-.366, .100), (-.160, .096), (-.120, .086), (-.120, .056), (-.160, .052), (-.246, .022), (-.360, -.028)], .010), .0045, "carbon", bv=.0024, back=.004, rivets=[(-.140, .072), (-.340, .084), (-.344, -.004)], rr=.0050)
    p.add(prism(chamfer([(-.412, .124), (-.378, .122), (-.366, -.050), (-.400, -.056)], .006), .050, .009, 3), None, "rubber")
    p.add(prism(chamfer([(-.150, .118), (-.094, .118), (-.094, .032), (-.150, .034)], .004), .054, .004, 2), None, "gun")
    # the box on the right, the belt out of it into the feed
    bx = chamfer([(.052, .012), (.190, .012), (.204, -.030), (.190, -.118), (.080, -.128), (.050, -.090)], .010)
    p.add(prism(bx, .104, .008, 2), T(0, -.012, 0), "frame")
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        g = lambda pts: [(x * (1 if s_ < 0 else -1), y) for x, y in pts]
        rel(p, plane(F(0, -.012 + s_ * .052, 0)), g(chamfer([(.062, .002), (.184, .002), (.194, -.032), (.182, -.108), (.084, -.117), (.060, -.086)], .008)), .006, "frame", bv=.0028, back=.004, step=.009, rivets=[(x * (1 if s_ < 0 else -1), y) for x, y in ((.074, -.008), (.176, -.008), (.172, -.098), (.090, -.104))], rr=.0042,
            fields=[(LineString(g(q)).buffer(.0048), .0022, None, .002) for q in ([(.084, -.022), (.168, -.092)], [(.168, -.022), (.084, -.092)])])
    p.box((.150, .112, .012), (.122, -.012, .016), "frame", .004)
    n = 8
    for i in range(n):  # rounds lie across the gun, points to the front
        t = i / (n - 1)
        a = np.array((.076, -.050 - .016 * math.sin(math.pi * t), .022 + .074 * t))
        p.lathe([(0, 0), (.0056, 0), (.0062, .002), (.0056, .004), (.0062, .006), (.0062, .040), (.0040, .047), (.0040, .053)], tuple(a), "x", "brass", 16)
        p.lathe([(.0039, .052), (.0034, .062), (.0016, .072), (0, .074)], tuple(a), "x", "chrome", 14)
        for x in (.012, .030):
            p.box((.006, .0145, .0130), (a[0] + x, a[1], a[2]), "gun", .002, 1)
    # barrel jacket: an eight-sided tube with two rows of long holes, brown grip under
    x0, x1 = .255, .560
    J_ = Shell([(0, 0, 0, .034, .030, 3.2), (x1 - x0, 0, 0, .034, .030, 3.2)], np.array(ALONG(x0, 0, z + .006)), smooth=0)
    pr = J_.map(180, .1).k * math.pi
    ho = [LineString([(pr * a, -.122 + .052 * i + .012), (pr * a, -.122 + .052 * i + .036)]).buffer(.0060, 6) for a in (-.60, -.38, .38, .60) for i in range(5)]
    rel(p, J_.map(180, (x1 - x0) / 2), rect(-pr * .999, -(x1 - x0) / 2, pr * .999, (x1 - x0) / 2), .0055, "gun", bv=.0024, back=.006, two=True, holes=ho, step=.009, wall="gun", rivets=[(pr * a, y) for a in (-.49, .49) for y in (-.142, .142)], rr=.004)
    p.lathe([(.0145, 0), (.0145, .30)], (x0, 0, z + .006), "x", "glass", 28)
    p.lathe([(.024, 0), (.034, .003), (.036, .010), (.036, .022), (.030, .026)], (x1 - .006, 0, z + .006), "x", "gun", 40)
    gp = chamfer([(.236, .010), (.448, .018), (.474, .040), (.474, .070), (.236, .070)], .007)
    p.add(prism(gp, .056, .006, 2), None, "gun")
    both(p, .0280, gp, .0090, "carbon", bv=.0034, back=.006, step=.009, fields=[(LineString([(.262 + .024 * i, .026), (.266 + .024 * i, .046)]).buffer(.0048), -.007, "glass", .001) for i in range(7)], rivets=[(.250, .058), (.460, .058)], rr=.0044)
    p.add(prism(chamfer([(.472, .034), (.590, .040), (.590, .068), (.472, .068)], .005), .046, .004, 2), None, "gun")
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        lit(p, F(.528, s_ * .0235, .054), .078, .018, 7)
    rail(p, .262, x1 - .010, z + .040, .030)
    rail(p, .078, .240, .140, .028)
    # barrel, gas tube, tall front sight, brake
    p.lathe([(.0120, 0), (.0120, .200)], (x1 - .02, 0, z + .006), "x", "steel", 32)
    p.lathe([(.017, 0), (.021, .003), (.021, .026), (.017, .030), (.017, .040), (.019, .042), (.019, .052), (.012, .054)], (x1 + .036, 0, z + .006), "x", "gun", 36)
    p.lathe([(0, 0), (.0125, 0), (.0145, .003), (.0145, .040), (.0120, .043), (.0120, .052), (.0160, .055), (.0160, .080), (.0130, .084), (.0070, .083), (.0065, .06)], (x1 + .020, 0, z - .030), "x", "steel", 32)
    p.add(prism(chamfer([(x1 + .042, z - .040), (x1 + .064, z - .040), (x1 + .064, z + .030), (x1 + .042, z + .030)], .003), .024, .003, 2), None, "gun")
    for s_ in (-1, 1):
        p.add(taper([(x1 + .042, s_ * .010, z + .024), (x1 + .056, s_ * .012, z + .062), (x1 + .056, s_ * .010, z + .086)], .0052, .0042, 8), None, "gun")
    p.cyl(.0024, .040, (x1 + .056, 0, z + .062), "z", "steel", .0004, 10)
    p.lathe([(.0110, 0), (.0150, .002), (.0150, .010)], (x1 + .049, 0, z + .082), "x", "steel", 24)
    BR = Shell([(0, 0, 0, .0185, .0185, 2), (.080, 0, 0, .0185, .0185, 2)], np.array(ALONG(x1 + .172, 0, z + .006)), smooth=0)
    pb = math.pi * .0185
    rel(p, BR.map(180, .040), rect(-pb * .999, -.036, pb * .999, .036), .0032, "steel", bv=.0012, back=.004, two=True, holes=[LineString([(pb * (-.75 + .5 * i), -.016), (pb * (-.75 + .5 * i), .018)]).buffer(.0048, 6) for i in range(4)], step=.006, grit=.4)
    p.lathe([(.0115, -.004), (.0215, -.004), (.0230, .000), (.0230, .008), (.0190, .011)], (x1 + .170, 0, z + .006), "x", "steel", 32)
    p.lathe([(.0190, .070), (.0222, .073), (.0222, .082), (.0200, .086), (.0110, .084), (.0100, .05)], (x1 + .170, 0, z + .006), "x", "steel", 32)
    # sling: hangs in a long bow under the gun, on its right
    pts = [(.560, -.030, .030), (.545, -.060, -.060), (.470, -.095, -.190), (.330, -.120, -.290), (.150, -.125, -.290), (.000, -.110, -.190), (-.080, -.070, -.050), (-.130, -.030, .040)]
    strap(p, pts, (0, -1, .0), .034, .0045, "polymer")
    p.tube([(.552, -.024, .046), (.556, -.040, .036), (.566, -.034, .022), (.572, -.020, .034)], .0040, "steel", 10)
    M = finish(M, [("Body", (x1 + .26, 0, z + .006))], .65, .0024, .06)
    M.grit = .8
    pal = dict(PAL)
    pal["frame"] = dict(PAL["frame"], tint=(62, 70, 48))
    pal["carbon"] = dict(PAL["carbon"], tint=(84, 62, 46))
    pal["chrome"] = dict(scan="Metal012", tile=0.16, tint=(150, 96, 64), detail=1.0, rough=0.36, metal=1, bump=0.00004)
    M.palette = pal
    return M


def shotgun():
    """The assault janissary's drum shotgun, held in one hand: square body, fat drum, ribbed fore-end, a mouth like a pipe; 0.62 m."""
    M = Model("Gun_ConcordShotgun")
    p = M.part("Body")
    pistolgrip(p, 1.10)
    body = chamfer([(-.110, .052), (-.060, .036), (.160, .034), (.300, .034), (.300, .118), (.270, .134), (-.080, .134), (-.112, .108)], .008)
    p.add(prism(body, .060, .007, 2), None, "gun")
    both(p, .0300, body, .0070, "gun", bv=.0034, back=.005, step=.009, rivets=[(-.090, .066), (-.084, .116), (.020, .052), (.150, .050), (.284, .050), (.284, .104)], rr=.0056, gw=.003, gd=.0026,
         grooves=[[(-.110, .084), (.010, .084), (.026, .070), (.300, .070)], [(.176, .034), (.176, .134)]], fields=[(chamfer([(.040, .084), (.140, .084), (.140, .116), (.040, .116)], .008), -.007, "glass", .002)])
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        p.cyl(.0140, .096, (.090, s_ * .0230, .100), "x", "steel", .002, 28)
        slab(p, F(.232, s_ * .0370, .092), chamfer([(-.042, -.014), (.042, -.014), (.042, .014), (-.042, .014)], .005), .008, "steel", bv=.0026, back=.003, rivets=[(-.030, 0), (.030, 0)], rr=.0040)
        p.add(lathe([(.0170, -.003), (.0170, .006), (.0140, .009), (.0100, .009), (.0080, .005), (0, .005)], 32), F(-.060, s_ * .0370, .104), "steel")
        slab(p, F(-.010, s_ * .0370, .060), chamfer([(-.026, -.012), (.026, -.012), (.026, .012), (-.026, .012)], .004), .006, "gun", bv=.002, back=.003, fields=[(rect(-.016 + .010 * i, -.006, -.011 + .010 * i, .006), -.004, "glass", .0006) for i in range(4)])
        insignia(p, plane(F(.120, s_ * .0370, .054)), 0, 0, .013, 0, .0020, stand_in=orbit(.013, False), step=.004)
    slab(p, TOP(.080, 0, .132), rect(-.021, -.170, .021, .190), .012, "gun", bv=.0036, back=.005, rivets=[(0, y) for y in (-.15, -.02, .17)], rr=.0040)
    rail(p, -.040, .160, .143, .030)
    p.add(prism(chamfer([(.300, .140), (.350, .140), (.344, .166), (.318, .166)], .004), .016, .003, 2), None, "gun")
    # the drum, across the gun
    D = (.112, 0, -.036)
    p.lathe([(0, -.050), (.022, -.050), (.026, -.044), (.064, -.044), (.072, -.036), (.072, -.020), (.066, -.014), (.066, .014), (.072, .020), (.072, .036), (.064, .044), (.026, .044), (.022, .050), (0, .050)], D, "y", "gun", 52)
    for i in range(12):
        p.add(box((.018, .034, .010), .003, 2), T(*D) @ R("y", 30 * i) @ T(0, 0, .0665), "steel")
    for s_ in (-1, 1):
        hub(p, T(D[0], s_ * .046, D[2]) @ AX["y" if s_ > 0 else "-y"], .026, .014, "steel", "gun")
        for i in range(8):
            a = math.radians(45 * i + 22)
            p.cyl(.0044, .005, (D[0] + .052 * math.cos(a), s_ * .0460, D[2] + .052 * math.sin(a)), "y", "steel", .001, 6)
    p.add(prism(chamfer([(.062, .038), (.166, .038), (.158, .012), (.070, .012)], .004), .066, .005, 2), None, "gun")
    # fore-end, barrel, magazine tube
    p.add(loft([(.296, .034, .046, .130, 6), (.310, .037, .042, .134, 6), (.420, .037, .042, .134, 6), (.440, .033, .048, .128, 6)], 36, 6, sub=2), None, "gun")
    both(p, .0370, chamfer([(.312, .050), (.424, .050), (.424, .124), (.312, .124)], .008), .006, "steel", bv=.003, back=.004, rivets=[(.322, .060), (.414, .060), (.322, .114), (.414, .114)], rr=.0044, fields=[(rect(.336, .078 + .0 * 1, .400, .096), -.004, "gun", .0015)])
    for i in range(7):
        p.add(prism(chamfer([(.208 + .028 * i, .036), (.226 + .028 * i, .036), (.226 + .028 * i, .006), (.208 + .028 * i, .006)], .003), .050, .005, 2), None, "carbon")
    p.box((.205, .040, .020), (.302, 0, .024), "gun", .003)
    p.lathe([(.0270, 0), (.0270, .040), (.0320, .043), (.0320, .074), (.0290, .079), (.0195, .077), (.0180, .0)], (.432, 0, .102), "x", "steel", 44)
    for i in range(6):
        p.add(box((.020, .0085, .005), .0014, 1), T(.488, 0, .102) @ R("x", 60 * i) @ T(0, 0, .0310), "glass")
    p.lathe([(0, 0), (.0160, 0), (.0180, .003), (.0180, .034), (.0150, .038), (0, .038)], (.432, 0, .058), "x", "gun", 32)
    M = finish(M, [("Body", (.510, 0, .102))], .6, .0026, .08)
    M.grit = .9
    return M


def cleaver():
    """A chopper of a sword: one edge, a clipped point, a lit seam by the hilt, toothed steel back, a gold cross guard."""
    M = Model("MeleeWeapon_ConcordCleaver")
    p = M.part("Body")
    B0, L = .085, .78
    bm = bmesh.new()
    rows = []
    N = 56
    for i in range(N + 1):
        t = i / N
        edge_ = -.046 - .016 * math.sin(math.pi * min(1, t * .9)) + (.0 if t < .80 else .118 * ((t - .80) / .20) ** 1.8)
        back = .036 - .004 * t - (0 if t < .70 else .0 * t)
        back = min(back, .036 - .004 * t)
        edge_ = min(edge_, back - .0015)
        h = back - edge_
        P = [(back, .0050), (back - h * .16, .0062), (back - h * .60, .0052), (edge_ + h * .02, .0004)]
        rows.append([bm.verts.new((B0 + L * t, y, zz)) for zz, y in P] + [bm.verts.new((B0 + L * t, -y, zz)) for zz, y in reversed(P)])
    for a, b in zip(rows, rows[1:]):
        for i in range(8):
            q = bm.faces.new((a[i], b[i], b[(i + 1) % 8], a[(i + 1) % 8]))
            q.material_index = MI["alloy" if i in (2, 3, 4) else "steel"] + 100
    bm.faces.new(rows[0])
    bm.faces.new(rows[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    p.add(bm, None, "steel")
    # the machined back piece with teeth, the light under it
    tb = [(B0 - .01, .014), (B0 + .290, .018), (B0 + .310, .030), (B0 + .300, .046)] + [q for i in range(8) for q in ((B0 + .270 - .030 * i, .046), (B0 + .268 - .030 * i, .060), (B0 + .252 - .030 * i, .060), (B0 + .250 - .030 * i, .046))] + [(B0 - .01, .046)]
    both(p, .0062, tb, .0085, "gun", bv=.0024, back=.008, step=.008, rivets=[(B0 + .290, .034), (B0 + .030, .030), (B0 + .160, .032)], rr=.0040)
    p.add(prism(tb, .012, .001, 1), None, "gun")
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        m = F(B0 + .180, s_ * .0066, -.004)
        slab(p, m, chamfer([(-.150, -.011), (.150, -.011), (.150, .011), (-.150, .011)], .004), .0045, "gun", bv=.0018, back=.003, step=.008, grit=.3)
        p.add(box((.280, .0100, .006), .0028, 2), m @ T(0, 0, .0035), "glow")
    G = chamfer([(-.018, -.040), (-.034, -.092), (-.012, -.112), (.016, -.060), (.062, -.044), (.062, .036), (.016, .052), (-.012, .108), (-.034, .090), (-.018, .034)], .006)
    G = [(x + B0 - .012, y) for x, y in G]
    p.add(prism(G, .024, .003, 1), None, "brass")
    both(p, .0120, G, .010, "brass", bv=.0038, back=.012, trim=.005, triml=.0025, rivets=[(B0 - .026, .084), (B0 - .026, -.088), (B0 + .038, .026), (B0 + .038, -.032)], rr=.0042)
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        m = F(B0 + .004, s_ * .0225, -.003)
        p.add(lathe([(.020, -.002), (.0205, .004), (.017, .008), (.0145, .008), (.0135, .005)], 32), m, "brass")
        p.add(ball(.0140, 18, .45), m @ T(0, 0, .004), "glow")
    p.add(loft([(-.110, .0155, -.0190, .0190, 2.4), (-.020, .0185, -.0220, .0220, 2.4), (.062, .0165, -.0195, .0195, 2.4)], 28, 2.4, sub=6), None, "carbon")
    for i in range(9):
        x = -.102 + .0185 * i
        p.add(taper([(x + .012 * a / 6.283, .0198 * math.cos(a), .0232 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 21)], .0036, .0036, 6, .7), None, "shell")
    p.lathe([(0, -.044), (.020, -.042), (.027, -.034), (.027, -.012), (.021, -.004), (.018, .004)], (-.110, 0, 0), "x", "brass", 36)
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        p.add(lathe([(.010, -.004), (.010, .003), (.007, .005), (0, .005)], 22), F(-.133, s_ * .0262, 0), "steel")
    M = finish(M, (), .45, .0022, .05)
    M.grit = .8
    pal = dict(PAL)
    pal["shell"] = dict(PAL["polymer"], tint=(74, 24, 24))
    M.palette = pal
    return M


def build():
    return globals()[PIECE.lower()]()
