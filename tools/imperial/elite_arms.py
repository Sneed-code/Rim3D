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


def coilrifle():
    """The long rifle: a coil barrel in an open cage, a big scope, a skeleton stock; 1.55 m."""
    M = Model("Gun_ConcordCoilRifle")
    p = M.part("Body")
    pistolgrip(p, 1.12)
    z = .092
    p.add(prism([(-.075, .034), (.230, .034), (.230, .128), (.205, .140), (-.060, .140), (-.082, .118)], .044, .005, 2), None, "gun")
    both(p, .0215, chamfer([(-.074, .038), (.040, .034), (.225, .034), (.225, .122), (.205, .132), (-.060, .132), (-.076, .114)], .006), .005, "gun", bv=.002, back=.004, step=.010, rr=.0040, rivets=[(-.060, .052), (-.056, .118), (.212, .050), (.196, .118), (.070, .046)],
         grooves=[[(.060, .034), (.066, .080), (.205, .080)], [(-.076, .086), (.010, .078), (.066, .080)]], fields=[(rect(.092, .092, .178, .116), -.003, "steel"), (rect(-.050, .060, .020, .066), -.0025, "glass")])
    for s, F in ((1, LEFT), (-1, RIGHT)):
        emb(p, plane(F(.140, s * .0268, .057)), 0, 0, orbit(.013, False), 0, .0020, step=.004)
        for i in range(3):
            p.cyl(.0042, .004, (-.030 + .014 * i, s * .0268, .098), "y", "lamp" if i == 0 else "steel", .0008, 12)
    # stock
    p.lathe([(.020, 0), (.023, .003), (.023, .150), (.020, .153)], (-.228, 0, z), "x", "gun", 30)
    bands(p, -.215, -.110, 6, .0252, (0, z))
    both(p, .0165, chamfer([(-.400, .132), (-.190, .124), (-.176, .070), (-.235, .058), (-.320, -.040), (-.400, -.056)], .010), .007, "carbon", bv=.0026, back=.006, holes=[chamfer([(-.374, .062), (-.270, .050), (-.330, -.014), (-.374, -.026)], .008)], rivets=[(-.205, .098), (-.385, .110), (-.380, -.038)], rr=.0046)
    p.add(prism([(-.400, .132), (-.195, .122), (-.182, .076), (-.250, .066), (-.396, .074)], .032, .004, 2), None, "gun")
    p.add(prism([(-.398, .142), (-.380, .142), (-.380, -.060), (-.398, -.064)], .044, .005, 2), None, "gun")
    p.add(prism([(-.414, .146), (-.397, .144), (-.397, -.064), (-.414, -.070)], .046, .006, 2), None, "rubber")
    p.add(prism([(-.360, .132), (-.225, .130), (-.232, .160), (-.352, .162)], .034, .010, 3), None, "carbon")
    # magazine
    p.add(prism([(.096, .034), (.192, .034), (.206, -.098), (.118, -.112)], .034, .004, 2), None, "gun")
    both(p, .0168, chamfer([(.102, .028), (.186, .028), (.199, -.092), (.124, -.104)], .004), .0026, "gun", bv=.001, back=.002, step=.010, fields=[([(.114 + .021 * i, .012), (.124 + .021 * i, .012), (.140 + .021 * i, -.084), (.130 + .021 * i, -.084)], -.002, None) for i in range(3)])
    p.add(prism([(.112, -.106), (.210, -.092), (.214, -.106), (.115, -.122)], .040, .003, 2), None, "steel")
    # the cage: four long rails round the coil barrel, frames between
    x0, x1 = .230, .770
    p.add(loft([(x0 - .010, .032, .036, .140, 4), (x0 + .040, .032, .040, .138, 4)], 32, 4, sub=1), None, "gun")
    p.lathe([(.0150, 0), (.0150, x1 - x0)], (x0, 0, z), "x", "steel", 28)
    for i in range(5):
        a = x0 + .055 + .100 * i
        coil(p, a, a + .072, .0255, 5, (0, z))
        p.add(loft([(a + .076, .034, z - .040, z + .040, 5), (a + .096, .034, z - .040, z + .040, 5)], 32, 5, sub=1), None, "gun")
        for s in (-1, 1):
            p.cyl(.0046, .004, (a + .086, s * .0345, z), "y", "steel", .001, 6)
    for s in (-1, 1):
        for dz in (-.030, .030):
            p.box((x1 - x0 - .03, .009, .014), ((x0 + x1) / 2 + .015, s * .029, z + dz), "gun", .0025, 2)
    both(p, .0300, chamfer([(x0 + .010, .014), (.560, .026), (.585, .058), (x0 + .010, .058)], .006), .007, "gun", bv=.0025, back=.012, fields=[([(.262 + .030 * i, .026), (.274 + .030 * i, .026), (.281 + .030 * i, .050), (.269 + .030 * i, .050)], -.004, "glass") for i in range(9)], rivets=[(.250, .050), (.560, .050)], rr=.0036)
    p.add(prism([(x0, .016), (.556, .026), (.580, .060), (x0, .060)], .052, .007, 2), None, "carbon")
    p.add(prism([(x0, .126), (x1, .126), (x1, .138), (x0, .138)], .046, .003, 2), None, "gun")
    rail(p, -.050, x1 - .01, .138, .026)
    # bare barrel and a boxed brake
    p.lathe([(.0215, 0), (.0235, .004), (.0235, .050), (.0165, .060), (.0165, .245), (.0165, .250)], (x1, 0, z), "x", "gun", 32)
    bands(p, x1 + .075, x1 + .150, 4, .0195, (0, z), "steel")
    ring(p, x1 + .160, .0205, .010, "glow", (0, z), 28)
    p.add(cut(loft([(0, .024, -.026, .026, 5), (.118, .024, -.026, .026, 5)], 32, 5, sub=2), [cyl(.0098, .30, .0004, 24)] + [box((.020, .09, .020), .003, 1)] * 0) if False else loft([(0, .024, -.026, .026, 5), (.012, .027, -.029, .029, 5), (.118, .027, -.029, .029, 5), (.128, .023, -.025, .025, 5)], 32, 5, sub=2), T(x1 + .232, 0, z), "gun")
    for i in range(3):
        for s in (-1, 1):
            p.add(box((.018, .004, .030), .002, 2), T(x1 + .262 + .030 * i, s * .0262, z), "glass")
        p.add(box((.018, .028, .003), .001, 1), T(x1 + .262 + .030 * i, 0, z + .0285), "glass")
    p.lathe([(.0098, -.05), (.0098, 0), (.0150, .002), (.0165, -.002)], (x1 + .361, 0, z), "x", "steel", 28)
    # sights, scope, sling eye, cables
    p.add(prism([(x1 - .050, .146), (x1 - .016, .146), (x1 - .022, .186), (x1 - .036, .186)], .014, .002, 2), None, "gun")
    scope(p, .000, .188, .230, .0265)
    for i in range(2):
        q = [(.200, .034, .062 - .008 * i), (.250, .044, .056 - .008 * i), (.360, .042, .048 - .008 * i), (.480, .042, .052 - .008 * i), (.560, .036, .064 - .008 * i)]
        p.tube(q, .0042, "cable" if i else "shell", 8)
    return finish(M, [("Body", (x1 + .37, 0, z))])


def plasmagun():
    """The heavy plasma gun: a fat shrouded barrel with a white-hot coil window, a carry handle, a pump and two flasks."""
    M = Model("Gun_ConcordPlasmaGun")
    p = M.part("Body")
    pistolgrip(p, 1.15)
    z = .100
    p.add(loft([(-.190, .040, .030, .150, 5), (-.170, .048, .022, .160, 5), (.120, .050, .020, .164, 5), (.200, .056, .024, .172, 5)], 36, 5, sub=3), None, "gun")
    both(p, .0480, chamfer([(-.176, .034), (.150, .030), (.186, .050), (.186, .140), (.140, .158), (-.150, .158), (-.176, .130)], .010), .006, "gun", bv=.0026, back=.010, rivets=.050, rr=.0042, grooves=[[(-.060, .030), (-.050, .090), (.080, .090), (.090, .158)]],
         fields=[(rect(-.150, .060 + .016 * i, -.085, .068 + .016 * i), -.004, "glass") for i in range(4)] + [(rect(.010, .052, .070, .072), -.003, "steel")])
    for s, F in ((1, LEFT), (-1, RIGHT)):
        lit(p, F(.040, s * .0555, .122), .070, .020, 5)
        for i in range(3):
            p.cyl(.0060, .006, (.108 + .020 * i, s * .055, .062), "y", "lamp" if i == 0 else "steel", .001, 14)
        emb(p, plane(F(-.030, s * .0545, .058)), 0, 0, orbit(.014, False), 0, .0022, step=.004)
    # butt
    p.add(prism([(-.300, .150), (-.180, .150), (-.180, .036), (-.230, .030), (-.300, -.010)], .046, .008, 3), None, "gun")
    both(p, .0225, chamfer([(-.292, .140), (-.196, .140), (-.196, .044), (-.236, .040), (-.292, .006)], .008), .005, "carbon", bv=.002, back=.004, rivets=.045, rr=.004)
    p.add(prism([(-.322, .156), (-.299, .154), (-.299, -.016), (-.322, -.024)], .056, .007, 3), None, "rubber")
    # carry handle
    p.tube([(-.090, 0, .158), (-.080, 0, .196), (-.040, 0, .214), (.080, 0, .214), (.120, 0, .196), (.132, 0, .160)], .0125, "gun", 16)
    p.add(loft([(-.040, .017, .198, .232, 3), (.085, .017, .198, .232, 3)], 24, 3, sub=2), None, "rubber")
    # barrel shroud: sunk window with the coil, vents, a stepped muzzle
    x0, x1 = .200, .560
    L = [(.056, 0), (.070, .010), (.072, .024), (.072, .040), (.060, .046), (.060, .050)]
    p.lathe(L, (x0, 0, z), "x", "gun", 48)
    ring(p, x0 + .018, .0740, .008, "brass", (0, z), 48, .066)
    coil(p, x0 + .050, x0 + .200, .056, 8, (0, z), "glow")
    for a in (90, 162, 234, 306, 18):  # the window's bars
        t = math.radians(a)
        p.box((.160, .016, .010), (x0 + .125, .060 * math.cos(t), z + .060 * math.sin(t)), "gun", .003) if a in (90,) else p.add(box((.160, .012, .016), .003, 2), T(x0 + .125, .060 * math.cos(t), z + .060 * math.sin(t)) @ R("x", a), "gun")
    p.lathe([(.060, 0), (.072, .004), (.074, .012), (.074, .030), (.070, .036), (.070, .130), (.074, .136), (.074, .160), (.066, .170), (.040, .172), (.034, .168), (.034, .080), (0, .080)], (x0 + .200, 0, z), "x", "gun", 48)
    ring(p, x0 + .212, .0765, .007, "chrome", (0, z), 48, .068)
    for i in range(10):
        t = math.radians(36 * i + 18)
        p.add(box((.070, .012, .008), .003, 2), T(x0 + .283, .0690 * math.cos(t), z + .0690 * math.sin(t)) @ R("x", 36 * i + 18 - 90), "glow" if i in (2, 3, 7, 8) else "glass")
    p.lathe([(.0345, 0), (.0345, .010), (.026, .014), (0, .014)], (x0 + .290, 0, z), "x", "glow", 32)
    for i in range(8):
        t = math.radians(45 * i)
        p.cyl(.0046, .005, (x0 + .371, .054 * math.cos(t), z + .054 * math.sin(t)), "x", "steel", .001, 6)
    # under the barrel: grip and the flasks
    p.add(loft([(.250, .034, -.012, .040, 4), (.262, .040, -.022, .044, 4), (.400, .038, -.018, .044, 4), (.412, .032, -.008, .040, 4)], 32, 4, sub=2), None, "carbon")
    for i in range(6):
        p.add(loft([(-.004, .0425, -.0245, .040, 4), (.004, .0425, -.0245, .040, 4)], 28, 4, sub=1), T(.276 + .023 * i, 0, 0), "rubber")
    for s in (-1, 1):
        p.lathe([(0, 0), (.020, 0), (.026, .006), (.028, .014), (.028, .066), (.022, .074), (.022, .088), (0, .088)], (.120, s * .030, -.082), "z", "steel", 32)
        p.lathe([(.0285, 0), (.0305, .002), (.0305, .010), (.0285, .012)], (.120, s * .030, -.040), "z", "brass", 32)
        hose(p, [(.120, s * .030, .002), (.140, s * .046, .016), (.190, s * .062, .030), (.240, s * .060, .058)], .0085, "rubber", .007)
    p.add(prism([(.084, .024), (.160, .024), (.150, -.012), (.094, -.012)], .090, .005, 2), None, "gun")
    rail(p, .130, .196, .166, .030)
    return finish(M, [("Body", (x1 + .02, 0, z))])


def pistol():
    """The coil pistol: a square slide with a lit cell under the muzzle."""
    M = Model("Gun_ConcordPistol")
    p = M.part("Body")
    pistolgrip(p, 1.05)
    p.add(prism([(-.050, .034), (.250, .034), (.250, .098), (.232, .108), (-.040, .108), (-.056, .090)], .040, .004, 2), None, "gun")
    both(p, .0195, chamfer([(-.048, .040), (.244, .040), (.244, .094), (.230, .102), (-.040, .102), (-.052, .086)], .005), .004, "gun", bv=.0018, back=.003, step=.009, rivets=[(-.030, .054), (.226, .054), (.070, .054)], rr=.0036, grooves=[[(.090, .040), (.096, .102)], [(-.05, .068), (.092, .068)]],
         fields=[([(-.036 + .010 * i, .074), (-.031 + .010 * i, .074), (-.027 + .010 * i, .096), (-.032 + .010 * i, .096)], -.0022, None) for i in range(6)] + [(rect(.040, .076, .084, .094), -.0025, "steel")])
    for s, F in ((1, LEFT), (-1, RIGHT)):
        lit(p, F(.165, s * .0245, .078), .100, .026, 7)
        emb(p, plane(F(.010, s * .0238, .054)), 0, 0, orbit(.0085, False), 0, .0014, step=.004)
    p.add(prism([(.090, .036), (.240, .036), (.232, -.006), (.110, -.012)], .032, .005, 2), None, "gun")
    both(p, .0155, chamfer([(.100, .030), (.232, .030), (.226, .000), (.116, -.006)], .004), .003, "gun", bv=.0012, back=.002, fields=[(rect(.124 + .024 * i, .004, .138 + .024 * i, .024), -.002, "glass") for i in range(4)])
    p.lathe([(.014, 0), (.018, .003), (.018, .040), (.021, .044), (.021, .072), (.017, .076), (.0085, .074), (.0085, .040)], (.246, 0, .074), "x", "gun", 32)
    ring(p, .272, .0192, .006, "glow", (0, .074), 28)
    p.cyl(.0085, .030, (.248, 0, .044), "x", "steel", .001, 20)
    rail(p, -.034, .236, .108, .022)
    p.add(prism([(-.030, -.100), (.018, -.112), (.014, -.126), (-.054, -.112)], .038, .004, 2), None, "steel")
    return finish(M, [("Body", (.322, 0, .074))])


def powersword():
    """A broad straight sword: a dark spine with lit coils at the root, glowing edges, a gold guard."""
    M = Model("MeleeWeapon_ConcordPowerSword")
    p = M.part("Body")
    # grip and pommel
    p.add(loft([(-.110, .0135, -.0165, .0165, 2.4), (-.060, .0155, -.0195, .0195, 2.4), (.000, .0145, -.0180, .0180, 2.4), (.075, .0160, -.0195, .0195, 2.4)], 24, 2.4, sub=3), None, "carbon")
    for i in range(16):
        x = -.104 + .0115 * i
        p.add(taper([(x + .004 * math.sin(a), .0158 * math.cos(a), .0195 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 17)], .0024, .0024, 5), None, "shell")
    p.lathe([(0, -.044), (.012, -.042), (.022, -.032), (.025, -.018), (.020, -.004), (.017, .004)], (-.112, 0, 0), "x", "brass", 32)
    for s, F in ((1, LEFT), (-1, RIGHT)):
        lens(p, T(-.130, s * .021, 0) @ AX["y" if s > 0 else "-y"], .0075, "glow", "brass", .006)
    # guard: swept arms, a boxed heart
    arm = [(.072, .026), (.090, .060), (.076, .118), (.092, .136), (.116, .124), (.124, .078), (.150, .046), (.200, .036), (.200, -.036), (.150, -.046), (.124, -.078), (.116, -.124), (.092, -.136), (.076, -.118), (.090, -.060), (.072, -.026)]
    p.add(prism(arm, .030, .005, 2), None, "brass")
    both(p, .0150, chamfer(arm, .004), .005, "brass", bv=.0022, back=.003, step=.008, grooves=[[(.100, .118), (.104, .060), (.120, .030), (.190, .022)], [(.100, -.118), (.104, -.060), (.120, -.030), (.190, -.022)]], rivets=[(.096, .124), (.096, -.124), (.180, .026), (.180, -.026)], rr=.0036)
    for s, F in ((1, LEFT), (-1, RIGHT)):
        emb(p, plane(F(.120, s * .0200, 0)), 0, 0, orbit(.017), 0, .004, "steel", 90 * s, .004)
    # blade
    L0, L1 = .170, 1.120
    hw = lambda x: .050 + .006 * math.sin((x - L0) * 3.0)
    def sect(x, w, t):
        return [(x, 0, w), (x, t * .55, w * .72), (x, t, w * .42), (x, t * .80, w * .30), (x, t * .80, -w * .30), (x, t, -w * .42), (x, t * .55, -w * .72), (x, 0, -w), (x, -t * .55, -w * .72), (x, -t, -w * .42), (x, -t * .80, -w * .30), (x, -t * .80, w * .30), (x, -t, w * .42), (x, -t * .55, w * .72)]
    xs = [L0 + (L1 - .13 - L0) * i / 16 for i in range(17)]
    rows = [sect(x, hw(x), .0085 - .0025 * (x - L0)) for x in xs] + [sect(L1 - .06, hw(L1 - .13) * .56, .0045), sect(L1 - .001, .002, .0008)]
    b = bmesh.new()
    V = [[b.verts.new(q) for q in r] for r in rows]
    n = len(rows[0])
    for i in range(len(V) - 1):
        for j in range(n):
            b.faces.new((V[i][j], V[i][(j + 1) % n], V[i + 1][(j + 1) % n], V[i + 1][j]))
    b.faces.new(V[0]); b.faces.new(V[-1][::-1])
    bmesh.ops.recalc_face_normals(b, faces=b.faces)
    p.add(b, None, "alloy")
    # the lit edges: a thin bright line along each side, meeting at the point
    for s in (-1, 1):
        P = [(x, 0, s * (hw(x) + .0005)) for x in xs] + [(L1 - .06, 0, s * hw(L1 - .13) * .565), (L1 + .003, 0, s * .001)]
        p.add(taper(P, .0034, .0026, 6), None, "glow")
    # the spine housing over the root of the blade
    for s, F in ((1, LEFT), (-1, RIGHT)):
        sp = [(.190, .034), (.360, .026), (.470, .020), (.540, .009), (.540, -.009), (.470, -.020), (.360, -.026), (.190, -.034)]
        fl = [(-a, c) for a, c in sp] if s > 0 else sp
        rel(p, plane(F(0, s * .0075, 0)), chamfer(fl, .004), .008, "gun", bv=.0024, back=.004, step=.008, trim=.0035, triml=.0016, rivets=.05, rr=.0030)
        for i in range(3):
            lit(p, F(.240 + .080 * i, s * .0165, 0), .058 - .008 * i, .022 - .003 * i, 5)
        fu = [(.560, .0040), (.960, .0024), (.980, 0), (.960, -.0024), (.560, -.0040)]
        rel(p, plane(F(0, s * .0052, 0)), [(-a, c) for a, c in fu] if s > 0 else fu, .0014, "glow", bv=.0004, back=.002, grit=0, step=.02)
    return finish(M, dirt=.30, reach=.0016, chips=0)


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
    for q in orbit(.070):
        emb(p, f, 0, .008, [q], .050, .012, "brass", 0, .008)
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
    """The two-headed power hammer: 1.45 m of haft, a caged head with lit blocks. The leading hand at the origin, the head at +x."""
    M = Model("MeleeWeapon_ConcordHammer")
    p = M.part("Body")
    p.lathe([(.0165, 0), (.0165, .98)], (-.42, 0, 0), "x", "steel", 28)
    p.lathe([(.0205, 0), (.0210, .004), (.0210, .60), (.0205, .604)], (-.36, 0, 0), "x", "carbon", 28)
    for i in range(34):  # wrapped leather
        x = -.350 + .0172 * i
        p.add(taper([(x + .012 * a / 6.283, .0212 * math.cos(a), .0212 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 15)], .0036, .0036, 5, .6), None, "shell")
    p.lathe([(0, 0), (.020, .003), (.029, .014), (.031, .030), (.027, .050), (.022, .058), (.022, .072)], (-.478, 0, 0), "x", "steel", 32)
    for x in (-.40, .252):
        ring(p, x, .0275, .022, "brass", n=32, ri=.018)
    # neck: a caged cable run
    p.lathe([(.024, 0), (.029, .004), (.029, .170), (.034, .178), (.034, .200)], (.285, 0, 0), "x", "gun", 32)
    bands(p, .305, .430, 5, .0335, (0, 0), "steel")
    for s in (-1, 1):
        hose(p, [(.300, s * .028, .010), (.330, s * .060, .020), (.420, s * .072, .026), (.480, s * .064, .040), (.520, s * .040, .050)], .0100, "rubber", .008)
        p.tube([(.310, s * .020, -.026), (.350, s * .040, -.046), (.440, s * .050, -.050), (.510, s * .036, -.050)], .0052, "cable", 8)
    # heart of the head
    X = .565
    p.add(loft([(-.095, .050, -.056, .056, 5), (-.080, .062, -.070, .070, 5), (.080, .062, -.070, .070, 5), (.095, .050, -.056, .056, 5)], 36, 5, sub=2), T(X, 0, 0), "gun")
    for s, F in ((1, LEFT), (-1, RIGHT)):
        rel(p, plane(F(X, s * .062, 0)), chamfer([(-.056, -.044), (.056, -.044), (.056, .044), (-.056, .044)], .016), .012, "brass", bv=.004, back=.006, rivets=[(a, b) for a in (-.044, .044) for b in (-.030, .030)], rr=.0045)
        for q in orbit(.026):
            emb(p, plane(F(X, s * .062, .004)), 0, 0, [q], .012, .006, "steel", 90 * s, .005)
    p.lathe([(0, .030), (.024, .028), (.034, .016), (.036, 0), (.036, -.01)], (X + .092, 0, 0), "x", "steel", 32)
    # two striking blocks up and down
    for s in (-1, 1):
        b = lambda x, y, z: T(X, 0, s * z) @ T(x, y, 0)
        p.add(cyl(.046, .050, .004, 36), T(X, 0, s * .086), "steel")
        p.add(cyl(.054, .014, .003, 36), T(X, 0, s * .092), "brass")
        z0, z1 = .108, .262
        p.add(prism([(-.082, z0 + .010), (-.070, z0), (.070, z0), (.082, z0 + .010), (.082, z1 - .010), (.072, z1), (-.072, z1), (-.082, z1 - .010)], .150, .010, 3), T(X, 0, 0) @ (R("y", 180) if s < 0 else Matrix()), "steel")
        for sy, F in ((1, LEFT), (-1, RIGHT)):
            rel(p, plane(F(X, sy * .0745, s * .185)), chamfer([(-.072, -.066), (.072, -.066), (.072, .066), (-.072, .066)], .014), .007, "gun", bv=.003, back=.004, rivets=[(a, c) for a in (-.060, .060) for c in (-.054, .054)], rr=.0050)
            lit(p, F(X, sy * .0835, s * .185), .092, .074, 4)
        for sx in (-1, 1):
            q = fr(X + sx * .082, 0, s * .185, 0 if sx > 0 else 180)
            rel(p, plane(q), chamfer([(-.064, -.066), (.064, -.066), (.064, .066), (-.064, .066)], .014), .006, "gun", bv=.003, back=.004, rivets=[(a, c) for a in (-.052, .052) for c in (-.054, .054)], rr=.0050)
            lit(p, q @ T(0, 0, .008), .080, .074, 4)
        # the face: a scarred slab
        rel(p, plane(T(X, 0, s * z1) @ (Matrix() if s > 0 else R("x", 180))), chamfer([(-.066, -.060), (.066, -.060), (.066, .060), (-.066, .060)], .012), .016, "steel", bv=.005, back=.006, step=.010, nick=2.0, grooves=[[(-.066, -.02), (.066, -.02)], [(-.066, .02), (.066, .02)]], gw=.004, gd=.003)
    return finish(M, dirt=.6, reach=.0032, chips=.03)


def build():
    return globals()[PIECE.lower()]()
