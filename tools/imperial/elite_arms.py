"""The cataphracts' arms from sneed's fourth picture: IMP_PIECE=CoilRifle | PlasmaGun | PowerSword | TowerShield | Hammer | Pistol.
x forward (muzzle, point, the shield's face), y left, z up; the trigger hand's grip at the origin. Sizes fit a cataphract's 1.2 times larger glove."""
import os
from arsenal import *

PIECE = os.environ.get("IMP_PIECE", "CoilRifle")


def finish(M, muzzles=(), dirt=.5, reach=.0024, chips=.02):
    M.grit = .5
    M.palette, M.info_mud, M.dirt, M.chips, M.lift = PAL, 0, dirt, chips, 0
    M.muzzles, M.fx, M.edge_reach = list(muzzles), {}, reach
    return M


def pistolgrip(p, k=1.0, x=0.0):
    g = [(x + a * k, b * k) for a, b in ((-.020, .036), (.028, .036), (.020, -.012), (.008, -.062), (-.004, -.104), (-.050, -.094), (-.044, -.046), (-.034, .006))]
    p.add(prism(g, .032 * k, .008, 3), None, "carbon")
    for i in range(9):
        p.add(box((.032 * k, .0338 * k, .0026), .0008, 1), T(x + (-.020 - .0024 * i) * k, 0, (-.012 - .0088 * i) * k) @ R("y", 14), "rubber")
    p.tube([(x + .020 * k, 0, 0), (x + .036 * k, 0, -.026 * k), (x + .070 * k, 0, -.028 * k), (x + .080 * k, 0, .010 * k), (x + .082 * k, 0, .030 * k)], .0040, "gun", 8)
    p.add(taper([(x + .046 * k, 0, .030 * k), (x + .040 * k, 0, .010 * k), (x + .048 * k, 0, -.010 * k)], .0042, .0028, 8, .7), None, "steel")


def bands(p, x0, x1, n, r, at, mat="gun"):
    for i in range(n):
        ring(p, x0 + (x1 - x0) * i / max(1, n - 1), r, .010, mat, at, 28)


ALONG = lambda x, y, z: T(x, y, z) @ Matrix(((0, 0, 1, 0), (0, 1, 0, 0), (-1, 0, 0, 0), (0, 0, 0, 1)))  # a Shell lying along x: angle 180 is up, 90 is left


def coilrifle():
    """The long rifle after the picture: a deep receiver, four lit cells in heavy clamps between two open rails, a fat scope, a slotted brake; 1.6 m."""
    M = Model("Gun_ConcordCoilRifle")
    p = M.part("Body")
    pistolgrip(p, 1.12)
    z = .092
    # ---- receiver: stepped, wide, a deep magazine well ----
    body = chamfer([(-.110, .040), (-.050, .030), (.070, .026), (.084, .000), (.196, -.010), (.212, .020), (.300, .024), (.300, .130), (.270, .150), (-.080, .150), (-.112, .126)], .007)
    p.add(prism(body, .058, .006, 2), None, "gun")
    both(p, .0290, body, .0060, "gun", bv=.0028, back=.005, step=.010, rr=.0056, rivets=[(-.092, .060), (.284, .040), (.284, .118), (.098, .016), (.186, .008)], gw=.003, gd=.0026,
         grooves=[[(.072, .026), (.082, .070), (.212, .070), (.222, .020)], [(-.110, .086), (.020, .078), (.082, .070)], [(.222, .070), (.238, .150)]],
         fields=[(chamfer([(.050, .096), (.190, .096), (.190, .130), (.050, .130)], .010), -.0085, "glass", .002)])
    for s, F in ((1, LEFT), (-1, RIGHT)):
        p.cyl(.0145, .128, (.120, s * .0215, .113), "x", "steel", .003, 28)
        for i in range(3):
            p.cyl(.0152, .006, (.080 + .034 * i, s * .0215, .113), "x", "gun", .001, 28)
        m = F(-.068, s * .0350, .112)  # the big selector, its two studs
        p.add(lathe([(.024, -.004), (.024, .004), (.021, .007), (.019, .007), (.017, .004), (.013, .004), (.011, .009), (0, .009)], 36), m, "steel")
        p.add(box((.026, .005, .004), .001, 1), m @ T(0, 0, .009) @ R("z", 30), "gun")
        for x, zz in ((-.050, .066), (-.026, .062)):
            p.add(lathe([(.0085, -.002), (.0085, .005), (.0065, .007), (0, .007)], 22), F(x, s * .0350, zz), "steel")
        slab(p, F(.255, s * .0350, .086), chamfer([(-.044, -.036), (.036, -.036), (.036, .034), (-.030, .046), (-.044, .046)], .006), .006, "gun", bv=.0024, back=.003)
        insignia(p, plane(F(.252, s * .0410, .088)), 0, 0, .027, 0, .0036, stand_in=orbit(.027), step=.004)
        slab(p, F(.120, s * .0350, .040), chamfer([(-.016, -.013), (.016, -.013), (.016, .013), (-.016, .013)], .003), .004, "steel", bv=.0014, back=.002, fields=[(rect(-.011 + .006 * i, -.008, -.008 + .006 * i, .008), -.003, "glass", .0005) for i in range(4)])
        slab(p, F(.172, s * .0350, .034), chamfer([(-.011, -.011), (.011, -.011), (.011, .011), (-.011, .011)], .003), .005, "steel", bv=.0014, back=.002, fields=[(rect(-.005, -.005, .005, .005), -.002, "gun", .0005)])
    # ---- stock on a square bar ----
    p.box((.150, .034, .040), (-.170, 0, .108), "gun", .004, 2)
    for i in range(3):
        p.box((.012, .040, .046), (-.200 + .030 * i, 0, .108), "steel", .003)
    st = chamfer([(-.400, .150), (-.225, .146), (-.205, .120), (-.215, .070), (-.262, .052), (-.336, -.030), (-.400, -.046)], .010)
    hl = chamfer([(-.372, .066), (-.288, .054), (-.340, .000), (-.372, -.008)], .008)
    both(p, .0190, st, .0085, "carbon", bv=.0034, back=.019, holes=[hl], rivets=[(-.232, .126), (-.384, .126), (-.382, -.028), (-.240, .078)], rr=.0056, wall="carbon", grooves=[[(-.400, .100), (-.262, .098), (-.240, .110)]])
    p.add(prism(chamfer([(-.386, .146), (-.232, .146), (-.236, .168), (-.256, .178), (-.374, .178)], .006), .056, .010, 3), None, "carbon")
    p.add(prism(chamfer([(-.420, .168), (-.396, .168), (-.396, -.056), (-.420, -.062)], .006), .062, .008, 3), None, "gun")
    p.add(prism(chamfer([(-.440, .170), (-.418, .170), (-.418, -.066), (-.440, -.074)], .006), .064, .009, 3), None, "rubber")
    # ---- magazine ----
    p.add(prism([(.096, .010), (.200, .002), (.214, -.112), (.112, -.124)], .044, .004, 2), None, "gun")
    both(p, .0218, chamfer([(.102, .004), (.194, -.002), (.206, -.106), (.118, -.116)], .005), .0042, "gun", bv=.0018, back=.003, step=.009, fields=[([(.114 + .022 * i, -.016), (.125 + .022 * i, -.016), (.137 + .022 * i, -.098), (.126 + .022 * i, -.098)], -.0036, None) for i in range(4)], rivets=[(.112, -.010), (.190, -.014)], rr=.003)
    p.add(prism(chamfer([(.100, -.116), (.222, -.104), (.226, -.126), (.102, -.140)], .003), .056, .004, 2), None, "steel")
    # ---- the open cage ----
    x0, x1 = .300, .800
    both(p, .0300, chamfer([(x0 - .050, .018), (x0 + .170, .020), (x0 + .196, .040), (x0 + .196, .066), (x0 - .050, .062)], .007), .011, "gun", bv=.0034, back=.006, step=.009, fields=[(LineString([(x0 - .030 + .027 * i, .034), (x0 - .026 + .027 * i, .050)]).buffer(.0052), -.009, "glass", .001) for i in range(8)], rivets=[(x0 + .182, .052)], rr=.005)
    p.add(prism([(x0 - .050, .018), (x0 + .170, .020), (x0 + .194, .042), (x0 + .194, .064), (x0 - .050, .064)], .060, .006, 2), None, "gun")
    p.lathe([(.0190, 0), (.0190, x1 - x0 + .04)], (x0 - .02, 0, z), "x", "gun", 32)
    p.lathe([(.040, 0), (.046, .003), (.046, .022), (.040, .028), (.034, .030)], (x0 - .004, 0, z), "x", "steel", 40)
    for i in range(4):
        a = x0 + .030 + .118 * i
        p.lathe([(.024, 0), (.0275, .002), (.0275, .078), (.024, .080)], (a + .010, 0, z), "x", "gun", 36)
        for k in range(5):  # bars of light sunk in the dark sleeve
            t = 72 * k + 18
            p.add(box((.064, .0125, .0070), .0025, 2), T(a + .050, 0, z) @ R("x", t) @ T(0, 0, .0270), "glow")
        p.lathe([(.026, 0), (.0390, .002), (.0415, .005), (.0415, .024), (.0390, .027), (.026, .029)], (a + .090, 0, z), "x", "steel", 40)
        for s in (-1, 1):
            p.box((.022, .010, .034), (a + .1045, s * .0405, z), "gun", .003)
            p.cyl(.0060, .006, (a + .1045, s * .0465, z), "y", "steel", .001, 6)
        p.box((.022, .024, .030), (a + .1045, 0, z + .048), "gun", .003)
        p.box((.022, .024, .026), (a + .1045, 0, z - .046), "gun", .003)
    p.box((x1 - x0 + .30, .034, .014), ((x0 + x1) / 2 - .14, 0, z + .066), "gun", .003, 2)
    p.box((x1 - x0 - .10, .026, .016), ((x0 + x1) / 2 + .05, 0, z - .062), "gun", .003, 2)
    for s in (-1, 1):
        p.box((x1 - x0 - .16, .004, .006), ((x0 + x1) / 2 + .05, s * .0140, z - .062), "steel", .001, 1)
    p.box((.034, .052, .150), (x1 - .008, 0, z + .002), "gun", .006, 2)
    for s in (-1, 1):
        for dz in (-.056, .058):
            p.cyl(.0062, .006, (x1 - .008, s * .028, z + dz), "y", "steel", .001, 6)
    p.lathe([(.008, 0), (.0145, .002), (.0145, .030), (.0170, .032), (.0170, .046), (.0120, .048)], (x1 + .004, 0, z - .062), "x", "steel", 28)
    ring(p, x1 - .050, .010, .010, "steel", (0, z - .078), 20, .006)
    rail(p, -.060, x1 - .012, z + .073, .034)
    p.add(prism(chamfer([(x1 - .058, z + .078), (x1 - .004, z + .078), (x1 - .010, z + .114), (x1 - .030, z + .114)], .003), .030, .003, 2), None, "gun")
    # ---- barrel and the big brake ----
    p.lathe([(.0245, 0), (.0265, .003), (.0265, .030), (.0205, .036), (.0205, .105), (.0225, .108), (.0225, .118), (.0205, .120)], (x1 + .008, 0, z), "x", "steel", 36)
    X = x1 + .120
    p.lathe([(.020, 0), (.0330, .002), (.0350, .006), (.0350, .034), (.0325, .038), (.0325, .046), (.0350, .050), (.0350, .062), (.0320, .064)], (X, 0, z), "x", "gun", 44)
    ring(p, X + .0385, .0334, .006, "glow", (0, z), 40, .028)
    BR = Shell([(0, 0, 0, .0345, .0345, 2), (.170, 0, 0, .0345, .0345, 2)], np.array(ALONG(X + .064, 0, z)), smooth=0)
    pr = math.pi * .0345
    wins = [chamfer([(pr * a - w_, y0), (pr * a + w_, y0), (pr * a + w_, y1), (pr * a - w_, y1)], .003) for a in (-.5, .5) for w_, y0, y1 in ((.0145, -.010, .020), (.0145, .030, .060))] + [chamfer([(-.010, -.006), (.010, -.006), (.010, .056), (-.010, .056)], .003)]
    rel(p, BR.map(180, .085), rect(-pr * .999, -.082, pr * .999, .080), .0050, "steel", bv=.0022, back=.006, two=True, holes=wins, step=.008, grit=.6, wall="gun")
    p.lathe([(.0225, .0), (.0225, .168)], (X + .060, 0, z), "x", "glass", 32)
    p.lathe([(.0345, .155), (.0400, .158), (.0400, .172), (.0370, .177), (.0225, .175), (.0195, .100)], (X + .064, 0, z), "x", "steel", 44)
    # ---- the scope ----
    sx, sz = -.045, .232
    p.lathe([(0, .002), (.0250, .002), (.0285, 0), (.0305, .004), (.0305, .030), (.0270, .034), (.0270, .042), (.0300, .046), (.0300, .060), (.0220, .070), (.0205, .100), (.0205, .182), (.0230, .190), (.0340, .214), (.0365, .218), (.0365, .286), (.0345, .290), (.0325, .276)], (sx, 0, sz), "x", "gun", 48)
    p.lathe([(.0330, .270), (.018, .279), (0, .282)], (sx, 0, sz), "x", "glow", 36)
    p.lathe([(.0305, .0), (.0345, .002), (.0345, .010), (.0305, .012)], (sx + .012, 0, sz), "x", "steel", 40)
    p.box((.052, .050, .050), (sx + .140, 0, sz), "gun", .008, 3)
    for m in (T(sx + .140, 0, sz + .024), T(sx + .140, -.024, sz) @ AX["-y"], T(sx + .140, .024, sz) @ AX["y"]):
        p.add(lathe([(.0165, -.002), (.0165, .006), (.0205, .008), (.0205, .022), (.0185, .025), (.0140, .025), (.0125, .021), (0, .021)], 32), m, "steel")
        for k in range(12):
            p.add(box((.0026, .0030, .012), .0006, 1), m @ R("z", 30 * k) @ T(.0208, 0, .015), "gun")
    for dx in (.088, .190):
        p.add(prism(chamfer([(sx + dx - .013, z + .070), (sx + dx + .013, z + .070), (sx + dx + .013, sz + .004), (sx + dx - .013, sz + .004)], .003), .040, .004, 2), None, "gun")
        ring(p, sx + dx - .011, .0268, .022, "gun", (0, sz), 36, .018)
        for s in (-1, 1):
            p.cyl(.0056, .006, (sx + dx, s * .021, sz - .030), "y", "steel", .001, 6)
    for i in range(2):
        p.tube([(.262, .042, .060 - .010 * i), (.320, .050, .050 - .010 * i), (.400, .052, .040 - .008 * i), (.480, .046, .050 - .010 * i), (.520, .030, .040)], .0046, "cable" if i else "shell", 10)
    M = finish(M, [("Body", (X + .24, 0, z))], .6, .0026, .06)
    M.grit = .8
    return M


def plasmagun():
    """The heavy plasma gun after the picture: a rounded shroud with a white-hot coil in a long window, a turning breech, two canted flasks, a railed handle."""
    M = Model("Gun_ConcordPlasmaGun")
    p = M.part("Body")
    pistolgrip(p, 1.15)
    z = .100
    # ---- rear housing ----
    rear = chamfer([(-.150, .046), (-.060, .032), (.092, .032), (.092, .160), (-.120, .160), (-.150, .130)], .010)
    p.add(prism(rear, .084, .010, 3), None, "gun")
    both(p, .0415, rear, .0075, "gun", bv=.0036, back=.006, rivets=[(-.134, .064), (-.112, .146), (.078, .146), (.078, .046)], rr=.0062, gw=.003, gd=.0026, grooves=[[(-.150, .098), (-.060, .098), (-.044, .112), (.092, .112)]])
    for s, F in ((1, LEFT), (-1, RIGHT)):
        slab(p, F(-.106, s * .0490, .090), chamfer([(-.024, -.026), (.024, -.026), (.024, .026), (-.024, .026)], .004), .007, "steel", bv=.0022, back=.003, fields=[(rect(-.017, -.0185 + .0088 * i, .017, -.0140 + .0088 * i), -.005, "glass", .0008) for i in range(5)])
        for x in (-.054, -.018):
            p.add(lathe([(.0150, -.002), (.0150, .006), (.0125, .009), (.0105, .009), (.0090, .006), (0, .006)], 30), F(x, s * .0490, .062), "steel")
        slab(p, F(.026, s * .0490, .134), chamfer([(-.052, -.018), (.052, -.018), (.052, .018), (-.052, .018)], .005), .006, "steel", bv=.002, back=.003, rivets=[(-.040, 0), (.040, 0)], rr=.004)
        slab(p, F(.036, s * .0490, .076), chamfer([(-.018, -.020), (.018, -.020), (.018, .024), (-.018, .024)], .004), .008, "gun", bv=.0022, back=.003, fields=[(rect(-.010, .002, .010, .016), -.004, "lamp", .001), (rect(-.010, -.013, .010, -.004), -.004, "glass", .001)])
    # butt: a thick pad on a short ram
    p.lathe([(.020, 0), (.020, .110)], (-.250, 0, .112), "x", "steel", 32)
    for x in (-.222, -.186):
        p.lathe([(.020, 0), (.0275, .002), (.0275, .016), (.020, .018)], (x, 0, .112), "x", "gun", 32)
    p.lathe([(.0125, 0), (.0125, .110)], (-.250, 0, .062), "x", "steel", 24)
    p.add(prism(chamfer([(-.300, .172), (-.244, .164), (-.236, .036), (-.262, -.010), (-.300, -.018)], .012), .074, .014, 3), None, "gun")
    both(p, .0365, chamfer([(-.290, .154), (-.252, .148), (-.246, .044), (-.266, .008), (-.290, .002)], .008), .005, "carbon", bv=.002, back=.004, rivets=.05, rr=.0045)
    p.add(prism(chamfer([(-.330, .180), (-.298, .180), (-.298, -.028), (-.330, -.036)], .008), .080, .012, 3), None, "rubber")
    # ---- the breech: a drum with raised lozenges ----
    p.lathe([(.040, 0), (.062, .003), (.068, .010), (.068, .018), (.062, .024), (.062, .086), (.068, .092), (.068, .102), (.060, .108), (.050, .110)], (.088, 0, z), "x", "steel", 48)
    for k in range(9):
        p.add(box((.050, .024, .014), .006, 3), T(.143, 0, z) @ R("x", 40 * k + 20) @ T(0, 0, .0630), "gun")
    # ---- the shroud ----
    SX = ALONG(.196, 0, z - .010)
    B_ = Shell([(0, 0, 0, .088, .064, 3.4), (.040, 0, 0, .094, .068, 3.4), (.300, 0, 0, .092, .068, 3.4), (.390, .004, 0, .084, .064, 3.2), (.440, .010, 0, .068, .056, 2.8)], np.array(SX), smooth=.5)
    kk = B_.map(180, .2).k
    H_ = math.pi * kk
    f = B_.map(180, .200)
    a0, a1 = .012, .066  # the window: over the shoulder of the shroud on both flanks, the spine between
    win = [chamfer([(s * a0, -.140), (s * a1, -.140), (s * a1, .080), (s * (a1 - .014), .096), (s * a0, .096)], .008) for s in (-1, 1)]
    slots = [LineString([(s * .150, -.150 + .034 * i), (s * .176, -.150 + .034 * i)]).buffer(.0075, 6) for s in (-1, 1) for i in range(6)]
    nose = [LineString([(s * x, y - .012), (s * x, y + .012)]).buffer(.0052, 5) for s in (-1, 1) for x in (.052, .072, .092, .112) for y in (.172,)]
    side = [LineString([(s * .118, .076 + .016 * i), (s * .140, .076 + .016 * i)]).buffer(.0050, 5) for s in (-1, 1) for i in range(5)]
    rel(p, f, rect(-H_ * .998, -.196, H_ * .998, .222), .009, "gun", bv=.0040, back=.012, two=True, holes=[Polygon(q) for q in win], step=.010, wall="gun", gw=.0036, gd=.0034, grit=1,
        fields=[(q, -.0075, "glass", .001) for q in slots] + [(q.buffer(.004), .002, "chrome", .001) for q in nose + side] + [(q, -.004, "lamp", .001) for q in nose + side] + [(chamfer([(s * .076, -.132), (s * .094, -.132), (s * .094, -.050), (s * .076, -.050)], .006), .004, "steel", .002) for s in (-1, 1)] + [(chamfer([(s * .080, -.124), (s * .090, -.124), (s * .090, -.058), (s * .080, -.058)], .003), -.003, "gun", .001) for s in (-1, 1)],
        grooves=[[(s * .104, -.196), (s * .104, .050), (s * .092, .066), (s * .092, .130), (s * .010, .130)] for s in (-1, 1)] + [[(s * .190, -.196), (s * .190, .058), (s * .104, .058)] for s in (-1, 1)] + [[(-H_, .130), (-.092, .130)], [(.092, .130), (H_, .130)]],
        rivets=[(s * x, y) for s in (-1, 1) for x, y in ((.086, .100), (.114, -.176), (.180, .040), (.120, .036), (.084, -.176))], rr=.0062)
    p.lathe([(0, 0), (.040, 0), (.040, .310), (0, .310)], (.206, 0, z), "x", "glass", 32)
    n = 13
    for i in range(n):  # the turns, their sides orange with heat
        x = .226 + .232 * (i + .5) / n
        E_ = Shell([(-.0062, 0, 0, .0765, .0530, 3.0), (0, 0, 0, .0815, .0575, 3.0), (.0062, 0, 0, .0765, .0530, 3.0)], np.array(ALONG(x, 0, z - .010)), smooth=0)
        sheet(p, lambda u, v: E_.at(360 * u, -.0062 + .0124 * v), 44, 4, .002, "glow", closed=True, edge=0, bead=0, edgemat="glow")
        if i < n - 1:
            p.lathe([(.046, -.003), (.0500, 0), (.046, .003)], (x + .0089, 0, z), "x", "lamp", 36)
    # ---- muzzle: a steel mouth, a small one under it ----
    p.add(loft([(.622, .054, z - .076, z + .056, 3), (.640, .053, z - .074, z + .054, 3), (.650, .046, z - .066, z + .046, 3)], 40, 3, sub=2), None, "gun")
    p.lathe([(.0440, -.012), (.0440, .004), (.0475, .008), (.0475, .022), (.0440, .028), (.0400, .030), (.0385, .036), (.0340, .038), (.0290, .036), (.0275, -.060), (0, -.060)], (.642, 0, z + .008), "x", "steel", 48)
    p.lathe([(0, -.028), (.026, -.028)], (.640, 0, z + .008), "x", "lamp", 32)
    p.lathe([(.0170, -.006), (.0190, .004), (.0190, .014), (.0160, .018), (.0110, .017), (.0100, -.02), (0, -.02)], (.646, 0, z - .056), "x", "steel", 32)
    for s, F in ((1, LEFT), (-1, RIGHT)):
        p.add(lathe([(.0200, -.004), (.0200, .005), (.0170, .008), (0, .008)], 32), F(.596, s * .0660, z - .046), "steel")
    p.add(prism(chamfer([(.498, z + .080), (.540, z + .078), (.536, z + .102), (.508, z + .104)], .004), .030, .004, 2), None, "gun")
    # under-lamp in a clamp
    p.lathe([(0, 0), (.0130, 0), (.0145, .003), (.0145, .062), (.0165, .064), (.0165, .076), (.0110, .078), (.0100, .066)], (.520, 0, z - .136), "x", "gun", 28)
    p.box((.030, .034, .040), (.544, 0, z - .116), "gun", .005)
    # ---- the railed carry handle ----
    p.add(prism(chamfer([(-.040, .154), (-.020, .154), (.010, .206), (.232, .206), (.262, .176), (.300, .176), (.262, .240), (.236, .246), (-.010, .246), (-.034, .222)], .006), .036, .006, 2), None, "gun")
    rail(p, .000, .236, .246, .034)
    for s in (-1, 1):
        for x, zz in ((-.018, .224), (.254, .220)):
            p.cyl(.0090, .006, (x, s * .0190, zz), "y", "steel", .001, 6)
    # ---- the flask block, two ribbed flasks splayed out ----
    p.add(prism(chamfer([(.086, .040), (.200, .040), (.200, -.020), (.176, -.046), (.110, -.046), (.086, -.020)], .008), .104, .010, 2), None, "steel")
    both(p, .0520, chamfer([(.098, .030), (.188, .030), (.188, -.014), (.170, -.034), (.116, -.034), (.098, -.014)], .008), .006, "gun", bv=.0028, back=.004, rivets=[(.112, .018), (.174, .018)], rr=.005)
    for s, F in ((1, LEFT), (-1, RIGHT)):
        hub(p, F(.143, s * .056, -.004), .017, .012, "steel", "gun")
        m = T(.143, s * .044, -.024) @ R("x", 180 - s * 38)
        p.add(lathe([(0, 0), (.030, 0), (.034, .004), (.034, .018), (.040, .022), (.044, .028), (.044, .078), (.040, .084), (.040, .090), (.043, .092), (.043, .102), (.038, .108), (0, .108)], 40), m, "steel")
        p.add(lathe([(.0425, .0855), (.0432, .0875), (.0425, .0895)], 40), m, "lamp")
        for k in range(9):
            p.add(box((.013, .010, .038), .004, 2), m @ R("z", 40 * k) @ T(0, .0440, .053), "gun")
        hose(p, [(.100, s * .054, .010), (.070, s * .064, .020), (.076, s * .062, .066), (.110, s * .066, .090)], .0085, "rubber", .007)
    M = finish(M, [("Body", (.68, 0, z + .008))], .6, .0026, .06)
    M.grit = .8
    pal = dict(PAL)
    pal["chrome"] = dict(scan="Metal012", tile=0.16, tint=(110, 84, 70), detail=1.0, rough=0.42, metal=1, bump=0.00005)
    pal["glow"] = dict(PAL["glow"], tint=(255, 236, 214), emit=(255, 226, 196))
    pal["lamp"] = dict(PAL["lamp"], tint=(240, 110, 30), emit=(255, 104, 16))
    M.palette = pal
    return M


def pistol():
    """The squad leader's sidearm after the picture: a square machine pistol, lit cell in the nose, ribbed fore-end, clip before the grip."""
    M = Model("Gun_ConcordPistol")
    p = M.part("Body")
    pistolgrip(p, 1.05)
    body = chamfer([(-.090, .046), (-.050, .034), (.150, .030), (.160, .016), (.262, .016), (.262, .108), (.236, .124), (-.070, .124), (-.092, .104)], .007)
    p.add(prism(body, .046, .006, 2), None, "gun")
    both(p, .0230, body, .0065, "gun", bv=.0030, back=.005, step=.008, rivets=[(-.070, .058), (-.066, .108), (.052, .046), (.138, .046), (.250, .030)], rr=.0050, gw=.0028, gd=.0024,
         grooves=[[(-.090, .078), (.020, .078), (.034, .062), (.150, .062)], [(.150, .030), (.150, .124)]], fields=[(chamfer([(.052, .074), (.132, .074), (.132, .104), (.052, .104)], .006), -.007, "glass", .002), (chamfer([(.166, .044), (.246, .044), (.246, .104), (.166, .104)], .006), -.008, "glass", .002)] + [(rect(-.060 + .010 * i, .086, -.055 + .010 * i, .112), -.004, "glass", .0008) for i in range(5)])
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        for i in range(6):  # the lit cell
            p.add(box((.0080, .050, .008), .0028, 2), F(.176 + .0125 * i, s_ * .0235, .074), "glow")
        p.cyl(.0100, .070, (.092, s_ * .0180, .089), "x", "steel", .002, 24)
        slab(p, F(.000, s_ * .0295, .056), chamfer([(-.022, -.012), (.022, -.012), (.022, .012), (-.022, .012)], .003), .005, "steel", bv=.0018, back=.002, rivets=[(-.014, 0), (.014, 0)], rr=.0032)
        insignia(p, plane(F(.108, s_ * .0298, .046)), 0, 0, .011, 0, .0018, stand_in=orbit(.011, False), step=.004)
    # top: a stepped rib, the rail, sights
    slab(p, TOP(.080, 0, .122), rect(-.017, -.150, .017, .160), .010, "gun", bv=.003, back=.004)
    rail(p, -.050, .130, .131, .026)
    slab(p, TOP(.196, 0, .131), rect(-.015, -.046, .015, .046), .008, "steel", bv=.0026, back=.003, rivets=[(0, -.034), (0, .034)], rr=.0036)
    p.add(prism(chamfer([(.236, .130), (.262, .130), (.258, .152), (.246, .152)], .002), .010, .0015, 1), None, "gun")
    p.box((.020, .034, .016), (-.074, 0, .134), "gun", .003)
    # clip and ribbed fore-end
    p.add(prism(chamfer([(.086, .032), (.142, .032), (.170, -.070), (.108, -.084)], .004), .034, .004, 2), None, "gun")
    both(p, .0168, chamfer([(.092, .026), (.136, .026), (.160, -.064), (.112, -.074)], .004), .0036, "gun", bv=.0014, back=.002, step=.008, fields=[([(.103 + .014 * i, .010), (.109 + .014 * i, .010), (.128 + .013 * i, -.054), (.122 + .013 * i, -.054)], -.003, None) for i in range(3)])
    p.add(prism(chamfer([(.102, -.068), (.176, -.052), (.180, -.072), (.104, -.090)], .003), .042, .003, 2), None, "steel")
    for i in range(6):
        p.add(prism(chamfer([(.170 + .015 * i, .018), (.1795 + .015 * i, .018), (.1795 + .015 * i, -.010), (.170 + .015 * i, -.010)], .002), .036, .003, 2), None, "gun")
    p.box((.092, .028, .014), (.212, 0, .008), "gun", .002)
    # muzzle: a big mouth, a small one below
    p.lathe([(.0270, 0), (.0290, .003), (.0290, .012), (.0245, .016), (.0245, .044), (.0270, .047), (.0270, .062), (.0245, .066), (.0155, .064), (.0140, .010)], (.258, 0, .076), "x", "steel", 40)
    for i in range(4):
        p.add(box((.018, .0075, .004), .001, 1), T(.288, 0, .076) @ R("x", 45 + 90 * i) @ T(0, 0, .0240), "glass")
    p.lathe([(0, 0), (.0135, 0), (.0150, .003), (.0150, .034), (.0120, .037), (.0080, .036), (.0070, .01)], (.258, 0, .034), "x", "gun", 28)
    M = finish(M, [("Body", (.325, 0, .076))], .55, .0024, .06)
    M.grit = .8
    return M


def powersword():
    """The great power sword after the picture: a hand-and-a-half grip with a ring pommel, a gold cross guard running far up a hand-wide blade, edges alight."""
    M = Model("MeleeWeapon_ConcordPowerSword")
    p = M.part("Body")
    B0, L, W = .110, 1.02, .072
    def half(t):  # half width along the blade
        return W * (1 - .10 * t) if t < .80 else W * .92 * max(.004, 1 - ((t - .80) / .20)) ** .92
    # the blade: a hollowed steel body between two burning edges
    for mat, k0, k1, y0, y1 in (("steel", 0, .70, .0085, .0068), ("glow", .70, 1.0, .0052, .0003)):
        for sg in ((1, -1) if k0 else (1,)):
            bm = bmesh.new()
            rows = []
            for i in range(61):
                t = i / 60
                h = half(t)
                x = B0 + L * t
                if k0:
                    ring_ = [(sg * h * k0, y0), (sg * h * k1, y1), (sg * h * k1, -y1), (sg * h * k0, -y0)]
                else:
                    ful = .0030 if .04 < t < .74 else .0
                    q = [(h * k1, y1), (h * .26, y0), (h * .16, y0 - ful), (-h * .16, y0 - ful), (-h * .26, y0), (-h * k1, y1)]
                    ring_ = q + [(a, -b) for a, b in q[::-1]]
                rows.append([bm.verts.new((x, y, zz)) for zz, y in ring_])
            for a, b in zip(rows, rows[1:]):
                n = len(a)
                for i in range(n):
                    bm.faces.new((a[i], b[i], b[(i + 1) % n], a[(i + 1) % n]))
            bm.faces.new(rows[0])
            bm.faces.new(rows[-1])
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
            p.add(bm, None, mat)
    for sg in (-1, 1):  # a thread of light where edge and body meet
        p.add(taper([(B0 + L * t, 0, sg * half(t) * .70) for t in np.linspace(.12, .985, 24)], .0082, .0045, 8, 1), None, "gun")
    # toothed steel shoulders at its foot
    for sg in (-1, 1):
        P = [(B0 - .02, sg * .030), (B0 + .215, sg * .030), (B0 + .215, sg * .074)]
        for i in range(7):
            x = B0 + .200 - .027 * i
            P += [(x, sg * .092), (x - .013, sg * .092), (x - .016, sg * .078), (x - .024, sg * .078)]
        P += [(B0 - .02, sg * .078)]
        p.add(prism(P if sg < 0 else P[::-1], .026, .0025, 1), None, "gun")
    # the gold: a cross with flared arms, a rib in three steps up the blade
    G = chamfer([(-.024, -.050), (-.034, -.120), (-.070, -.168), (-.046, -.186), (.000, -.146), (.020, -.084), (.060, -.052), (.060, .052), (.020, .084), (.000, .146), (-.046, .186), (-.070, .168), (-.034, .120), (-.024, .050)], .006)
    both(p, .0140, [(x + B0 - .010, y) for x, y in G], .012, "brass", bv=.0045, back=.016, trim=.006, triml=.003, rivets=[(B0 - .040, .150), (B0 - .040, -.150)], rr=.005)
    p.add(prism([(x + B0 - .010, y) for x, y in G], .026, .003, 1), None, "brass")
    rib = [(.040, -.040), (.150, -.036), (.165, -.028), (.290, -.026), (.305, -.018), (.420, -.017), (.440, -.026), (.462, -.010), (.462, .010), (.440, .026), (.420, .017), (.305, .018), (.290, .026), (.165, .028), (.150, .036), (.040, .040)]
    rib = [(x + B0, y) for x, y in rib]
    both(p, .0080, chamfer(rib, .003), .011, "brass", bv=.0032, back=.006, fields=[([(B0 + .070, -.018), (B0 + .270, -.012), (B0 + .270, .012), (B0 + .070, .018)], -.005, "gun", .002), ([(B0 + .300, -.006), (B0 + .420, -.005), (B0 + .420, .005), (B0 + .300, .006)], -.004, "gun", .0015)], rivets=[(B0 + .056, .026), (B0 + .056, -.026), (B0 + .285, .0), (B0 + .438, 0)], rr=.0045)
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        m = F(B0 + .004, s_ * .0265, 0)
        slab(p, m, chamfer([(-.036, 0), (0, -.044), (.036, 0), (0, .044)], .005), .007, "brass", bv=.003, back=.004, trim=.005, triml=.0025, fields=[([(-.021, 0), (0, -.026), (.021, 0), (0, .026)], -.003, "shell", .002)])
        insignia(p, plane(m), 0, 0, .013, .004, .003, stand_in=orbit(.013, False), step=.004)
        for i in range(4):
            p.add(box((.018, .010, .004), .002, 1), F(B0 + .098 + .044 * i, s_ * .0145, 0), "glow")
    # grip bound in red leather, a ring for a pommel
    p.add(loft([(-.170, .0170, -.0200, .0200, 2.4), (-.060, .0205, -.0235, .0235, 2.4), (.070, .0185, -.0215, .0215, 2.4)], 28, 2.4, sub=6), None, "carbon")
    for i in range(13):
        x = -.160 + .0185 * i
        p.add(taper([(x + .012 * a / 6.283, .0218 * math.cos(a), .0250 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 21)], .0036, .0036, 6, .7), None, "shell")
    p.lathe([(.022, 0), (.0290, .003), (.0290, .012), (.022, .016)], (.066, 0, 0), "x", "brass", 32)
    p.lathe([(.018, 0), (.0260, .003), (.0260, .018), (.020, .026)], (-.196, 0, 0), "x", "brass", 32)
    ringp = Point(-.232, 0).buffer(.044, 16).difference(Point(-.234, 0).buffer(.021, 12))
    both(p, .0070, ringp, .006, "brass", bv=.0035, back=.007, holes=[Point(-.234, 0).buffer(.021, 12)], step=.008, wall="brass")
    M = finish(M, (), .40, .0022, .03)
    M.grit = .7
    pal = dict(PAL)
    pal["shell"] = dict(PAL["polymer"], tint=(74, 24, 24))
    M.palette = pal
    return M


def towershield():
    """A tall cut-corner shield: ivory plate, gold rim, a lit boss with the orbit star. The grip bar at the origin, the plate in front of it."""
    M = Model("Shield_ConcordTower")
    p = M.part("Body")
    H, W = .62, .33
    m = fr(.085, 0, 0)  # x right, y up, z out
    f = bow(plane(m), lambda x, y: -.75 * x ** 2 - .10 * y ** 2)
    out = [(-W * .62, H), (W * .62, H), (W, H - .13), (W * .94, .16), (W, -.12), (W * .70, -H + .10), (W * .22, -H), (-W * .22, -H), (-W * .70, -H + .10), (-W, -.12), (-W * .94, .16), (-W, H - .13)]
    rel(p, f, chamfer(out, .010), .020, "armour", bv=.005, trim=.032, triml=.010, back=.020, two=True, rivets=.085, rin=.016, rr=.0062, rmat="brass", step=.018, grooves=[[(-W, .20), (-.13, .16), (-.13, -.16), (-W * .9, -.24)], [(W, .20), (.13, .16), (.13, -.16), (W * .9, -.24)], [(-.13, .16), (-.09, .34), (-.09, H)], [(.13, .16), (.09, .34), (.09, H)], [(-.13, -.16), (-.08, -.34), (-.05, -H)], [(.13, -.16), (.08, -.34), (.05, -H)]])
    # second plates, a gold spine up and down
    for s in (-1, 1):
        rel(p, f, chamfer([(s * a, c) for a, c in ((.150, .230), (.268, .262), (.268, .440), (.205, .520), (.125, .500), (.118, .345))], .010), .029, "armour", bv=.004, back=.012, rivets=.09, rr=.005, step=.016, fields=[(rect(s * .20 - .034, .385 + .024 * i, s * .20 + .034, .397 + .024 * i), -.006, "gun") for i in range(3)])
        rel(p, f, chamfer([(s * a, c) for a, c in ((.150, -.225), (.262, -.262), (.180, -.470), (.100, -.480), (.105, -.330))], .010), .029, "shell", bv=.004, back=.012, rivets=.09, rr=.005, step=.016)
        rel(p, f, chamfer([(s * a, c) for a, c in ((.158, .130), (.262, .150), (.262, -.130), (.158, -.130))], .010), .028, "armour", bv=.004, back=.012, rivets=[(s * .176, .110), (s * .176, -.110), (s * .246, .125), (s * .246, -.112)], rr=.005, step=.016)
        lf = lambda y, h: f(np.array(s * .212), np.array(y))
        c = f(np.array(s * .212), np.array(0.0))
        lit(p, T(*(tuple(c))) @ (m.to_3x3().to_4x4()) @ R("y", s * 18) @ T(0, 0, .032), .052, .160, 1)
    for y0, y1, w0, w1 in ((.190, H - .045, .040, .020), (-.190, -H + .050, .036, .014)):
        rel(p, f, chamfer([(-w0, y0), (w0, y0), (w1, y1), (-w1, y1)], .006), .036, "brass", bv=.005, back=.020, rivets=[(0, y0 + (y1 - y0) * t) for t in (.15, .5, .85)], rr=.006, step=.014)
    # boss
    for r_, h_, mt in ((.150, .040, "brass"), (.128, .050, "gun")):
        rel(p, f, Polygon(star(r_, r_ * .80, 8, 90, None)), h_, mt, bv=.005, back=.024, rivets=[(r_ * .86 * math.cos(math.radians(45 * i)), r_ * .86 * math.sin(math.radians(45 * i))) for i in range(8)] if mt == "gun" else 0, rr=.005, step=.012)
    rel(p, f, Point(0, 0).buffer(.092, 12), .052, "glow", bv=.002, back=.006, grit=0, step=.014)
    insignia(p, f, 0, .008, .070, .050, .012, nr=.055, on_map=lambda x, y: f(x, y) + normal(f, x, y) * .0045, stand_in=orbit(.070), step=.008)
    ring_ = Point(0, 0).buffer(.100, 14).difference(Point(0, 0).buffer(.088, 14))
    rel(p, f, ring_, .062, "brass", bv=.003, back=.012, grit=0, step=.010)
    # behind: ribs, grip bar, forearm pad and strap
    for y in (-.30, 0, .30):
        p.box((.022, .46 if y else .50, .040), (.040, 0, y), "gun", .005)
    for y in (-.12, .12):
        p.box((.026, .034, 1.02), (.036, y, -.01), "gun", .006)
    p.lathe([(.017, -.075), (.019, -.070), (.019, .070), (.017, .075)], (0, 0, 0), "z", "carbon", 28)
    for z in (-.082, .082):
        p.box((.070, .036, .020), (.018, 0, z), "steel", .004)
    p.add(loft([(-.13, .050, -.030, .030, 4), (.13, .055, -.034, .034, 4)], 28, 4, sub=2), T(.018, .135, 0) @ R("z", 90), "rubber")
    return finish(M, dirt=.9, reach=.0035)


def hammer():
    """The breaching hammer after the picture: a long haft bound in red leather, a geared neck with two hoses, a gold-badged hub, two great square heads."""
    M = Model("MeleeWeapon_ConcordHammer")
    p = M.part("Body")
    # haft
    p.lathe([(.0235, 0), (.0235, .900)], (-.560, 0, 0), "x", "carbon", 32)
    for i in range(24):
        x = -.545 + .0365 * i
        p.add(taper([(x + .034 * a / 6.283, .0245 * math.cos(a), .0245 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 23)], .0062, .0062, 6, .55), None, "shell")
    p.lathe([(0, -.062), (.030, -.060), (.036, -.052), (.036, -.020), (.032, -.014), (.032, -.004), (.038, 0), (.038, .022), (.030, .028), (.024, .030)], (-.560, 0, 0), "x", "steel", 40)
    for i in range(6):
        a = math.radians(60 * i)
        p.add(cyl(.0062, .010, .0012, 12), T(-.596, .036 * math.cos(a), .036 * math.sin(a)) @ R("x", 60 * i - 90), "gun")
    # neck: collars, a slotted sleeve, a gold ring
    p.lathe([(.024, 0), (.034, .003), (.036, .010), (.036, .030), (.032, .036), (.032, .060), (.037, .064), (.037, .082), (.032, .088)], (.335, 0, 0), "x", "steel", 44)
    p.lathe([(.0365, .012), (.0395, .015), (.0395, .026), (.0365, .029)], (.335, 0, 0), "x", "brass", 44)
    p.lathe([(.036, 0), (.044, .004), (.044, .150), (.050, .156), (.050, .180), (.040, .186)], (.420, 0, 0), "x", "gun", 44)
    for i in range(4):
        for j in range(4):
            p.add(box((.007, .036, .006), .002, 1), T(.462 + .017 * j, 0, 0) @ R("x", 90 * i + 45) @ T(0, 0, .0428), "glass")
        slab(p, T(.540, 0, 0) @ R("x", 90 * i) @ T(0, 0, .042), chamfer([(-.030, -.020), (.030, -.020), (.030, .020), (-.030, .020)], .004), .007, "steel", bv=.0024, back=.004, rivets=[(-.020, 0), (.020, 0)], rr=.0042)
    p.lathe([(.046, 0), (.056, .003), (.056, .013), (.046, .016)], (.602, 0, 0), "x", "brass", 44)
    for s_ in (-1, 1):
        hose(p, [(.400, s_ * .020, s_ * .036), (.420, s_ * .028, s_ * .090), (.500, s_ * .034, s_ * .128), (.590, s_ * .030, s_ * .122), (.640, s_ * .024, s_ * .092)], .0155, "rubber", .010)
    # hub with the badge, a capped axle end
    p.box((.170, .150, .150), (.705, 0, 0), "gun", .014, 3)
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        m = F(.705, s_ * .075, 0)
        slab(p, m, chamfer([(-.080, -.070), (.080, -.070), (.080, .070), (-.080, .070)], .014), .009, "steel", bv=.0045, back=.006, rivets=[(a * .064, b * .054) for a in (-1, 1) for b in (-1, 1)], rr=.0065)
        slab(p, m @ T(0, 0, .009), chamfer([(-.046, -.028), (0, -.054), (.046, -.028), (.046, .028), (0, .054), (-.046, .028)], .006), .007, "brass", bv=.003, trim=.006, triml=.003, back=.004)
        insignia(p, plane(m), 0, 0, .030, .016, .0045, stand_in=orbit(.030))
    p.lathe([(.056, 0), (.056, .020), (.062, .024), (.062, .042), (.054, .050), (.048, .050), (.044, .044), (.026, .044), (.022, .056), (0, .056)], (.785, 0, 0), "x", "steel", 44)
    # heads
    HZ, hx, hy, hz = .232, .118, .118, .100
    for s_ in (-1, 1):
        c_ = T(.705, 0, s_ * HZ)
        for dx in (-.046, .046):
            for dy in (-.036, .036):
                p.cyl(.0190, .070, (.705 + dx, dy, s_ * .100), "z", "steel", .003, 26)
        for yy in (-1, 1):  # clasp from hub to head
            p.box((.060, .024, .090), (.705, yy * .078, s_ * .112), "gun", .008, 2)
            for k in range(3):
                p.box((.066, .028, .010), (.705, yy * .078, s_ * (.090 + .022 * k)), "steel", .003, 1)
        p.add(box((2 * hx, 2 * hy, 2 * hz), .030, 1), c_, "gun")
        def face(m, w_, h_, lit_=True):
            pl = chamfer([(-w_, -h_), (w_, -h_), (w_, h_), (-w_, h_)], .022)
            slab(p, m, pl, .008, "steel", bv=.0050, back=.012, two=True, rivets=[(a * (w_ - .017), b * (h_ - .017)) for a in (-1, 1) for b in (-1, 1)], rr=.0072,
                 fields=[(chamfer([(-w_ * .60, -h_ * .52), (w_ * .60, -h_ * .52), (w_ * .60, h_ * .52), (-w_ * .60, h_ * .52)], .014).copy() if False else chamfer([(-w_ * .60, -h_ * .52), (w_ * .60, -h_ * .52), (w_ * .60, h_ * .52), (-w_ * .60, h_ * .52)], .014), -.010, "glass", .004)] if lit_ else ())
            if lit_:
                for q in range(4):
                    p.add(box((w_ * 1.02, h_ * .17, .008), .004, 2), m @ T(0, h_ * (-.375 + .25 * q), .002), "glow")
        face(RIGHT(.705, -hy, s_ * HZ), hx - .012, hz - .010)
        face(LEFT(.705, hy, s_ * HZ), hx - .012, hz - .010)
        face(T(.705, 0, s_ * (HZ + hz)) @ (Matrix() if s_ > 0 else R("x", 180)), hx - .012, hy - .012)
        face(T(.705 + hx, 0, s_ * HZ) @ AX["x"], hz - .012 if False else hy - .014, hz - .012, False)
        face(T(.705 - hx, 0, s_ * HZ) @ AX["-x"], hy - .014, hz - .012, False)
        ring_z = s_ * (HZ + hz - .012)
        p.box((2 * hx + .003, 2 * hy + .003, .007), (.705, 0, ring_z - s_ * .012), "shell", .002, 1)
    M = finish(M, (), .60, .0030, .08)
    M.grit = .9
    pal = dict(PAL)
    pal["shell"] = dict(PAL["polymer"], tint=(84, 32, 30))
    M.palette = pal
    return M


def build():
    return globals()[PIECE.lower()]()
