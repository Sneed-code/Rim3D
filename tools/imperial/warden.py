"""Robot_Warden: the Concord's city guard robot in the look of its soldiers (sneed's pictures, 2026-12-22). x forward, y left, z up, metres, on the ground.

An elite's trunk in worn ivory plate, turning at the waist of a low wheeled hull: four wheel-legs, a coil gun for each arm, a brush crest like the city
guard's over a cluster of lenses. Part names, pivots and muzzles are the ones URobotSubsystem already moves (docs/design/robots.md).
"""
import os
os.environ["IMP_SUIT"] = "Cataphract"
from relief import *
import legion
from legion import PAL as LPAL, fr, hose, lens, lit, slab
from arsenal import LEFT, RIGHT, TOP, coil, ring

LX, LY, HZ = .32, .25, .52          # leg hip
WX, WY, WR = .60, .47, .185         # wheel middle, its radius
WAIST, SHO, NECK = .70, 1.40, 1.60  # turning ring, gun shafts, neck
GY = .430                           # gun middle, out from the centre


class Into:
    """Lets the suit's own makers draw into the robot: their part names and bones become ours."""

    def __init__(self, M, names):
        self.M, self.names = M, names

    def part(self, name, *a, **k):
        return self.names[name]()


def hull(M):
    b = M.part("Body")
    H = Shell([(.36, 0, 0, .400, .205, 3.6), (.43, 0, 0, .465, .240, 3.6), (.52, 0, 0, .490, .258, 3.6), (.60, 0, 0, .470, .250, 3.6), (.66, 0, 0, .395, .215, 3.2)], smooth=.5)
    H.tube(b, .36, .66, "frame", -.012, 72)
    b.add(loft([(-.40, .19, .345, .40, 4), (.40, .19, .345, .40, 4)], 24, 4, sub=2), None, "gun")
    # nose: a wedge plate with a crimson field, the star, two lamps in heavy rings
    f = H.map(0, .52)
    nose = [(0, -.110), (.110, -.110), (.185, -.070), (.215, .020), (.180, .098), (.060, .110), (0, .102)]
    rel(b, bow(f, lambda x, y: .020 * np.exp(-(x / .06) ** 2)), chamfer(mirror(nose), .010), .016, "armour", bv=.006, back=.022, two=True, gw=.0034, gd=.003,
        fields=[(mirror([(0, -.086), (.052, -.078), (.070, .020), (.052, .082), (0, .076)]), .0012, "shell")], rivets=[(s * x, y) for s in (-1, 1) for x, y in ((.095, -.092), (.165, -.058), (.192, .016), (.160, .080), (.090, .092))], rr=.0055,
        grooves=[[(s * .080, .108), (s * .098, .010), (s * .074, -.108)] for s in (-1, 1)])
    insignia(b, bow(f, lambda x, y: .020 * np.exp(-(x / .06) ** 2)), 0, .004, .044, .017, .006, stand_in=orbit(.044))
    for s in (-1, 1):
        q = Side(b, s)
        m = on(f, .135, -.022, .010)
        lens(q, m, .026, "lamp", "steel", .020)
        for x, y in ((-.026, .026), (.026, .026)):
            q.add(cyl(.0055, .010, .001, 6), m @ T(x, y + .006, .006), "steel", smooth=False)
        # flank between the legs: plate, louvres, pipe
        fk = H.map(90, .53)
        rel(q, fk, chamfer([(-.150, -.092), (.150, -.092), (.172, -.020), (.150, .090), (-.150, .090), (-.172, -.020)], .012), .012, "armour", bv=.005, back=.018, two=True, rivets=.095, rin=.014, rr=.005, grooves=[[(-.165, .035), (.165, .035)]],
            fields=[(aff.rotate(rect(-.090 + .030 * i, -.066, -.078 + .030 * i, .010), -14), -.009, "gun", .002) for i in range(7)])
        hose(q, [(.17, .245, .430), (.10, .285, .395), (-.10, .285, .395), (-.17, .245, .430)], .014, "rubber", .011)
        hose(q, [(.20, .22, .41), (.10, .262, .365), (-.10, .262, .365), (-.20, .22, .41)], .009, "cable", 0, "chrome")
        for sx in (-1, 1):  # hip housings
            m = T(LX * sx, .205, HZ) @ AX["y"]
            q.add(lathe([(.100, -.05), (.104, .020), (.098, .034), (.080, .040), (.080, .062), (.074, .068), (0, .068)], 44), m, "gun")
            for i in range(8):
                a = math.radians(45 * i + 22)
                q.add(cyl(.0075, .008, .0012, 6), m @ T(.090 * math.cos(a), .090 * math.sin(a), .036), "steel", smooth=False)
    # tail: a plate of cooling slots, two exhausts, a tow eye
    fb = H.map(180, .52)
    rel(b, fb, chamfer(mirror([(0, -.100), (.150, -.100), (.200, -.030), (.170, .092), (0, .100)]), .012), .012, "armour", bv=.005, back=.016, rivets=.10, rin=.014, rr=.005, fields=[(rect(-.095, -.050 + .024 * i, .095, -.037 + .024 * i), -.009, "gun", .002) for i in range(6)])
    for s in (-1, 1):
        b.add(lathe([(.020, -.02), (.027, -.016), (.027, .050), (.023, .054), (.022, .010)], 28), on(fb, s * .150, -.060, .008), "chrome")
    # deck: overlapping plates round the turning ring
    D = lambda x, y: np.stack(np.broadcast_arrays(y, -x, .672 - .10 * np.clip(np.hypot(np.asarray(y) / 1.7, x) - .16, 0, 1) ** 1.2), -1)
    D.k = 1
    deck = Polygon([(.205 * math.cos(t) * (abs(math.cos(t)) + 1e-9) ** -.35, .385 * math.sin(t) * (abs(math.sin(t)) + 1e-9) ** -.35) for t in np.linspace(0, 2 * math.pi, 73)[:-1]])
    rel(b, D, deck, .010, "armour", bv=.0045, back=.030, two=True, holes=[Point(0, 0).buffer(.192, 24)], rivets=.085, rin=.014, rr=.005, gw=.0032, gd=.0028, wall="gun",
        grooves=[[(-.22, y), (.22, y)] for y in (-.235, .235)] + [[(s * .19, 0), (s * .23, 0)] for s in (-1, 1)], fields=[(rect(-.060, sg * .300 - .016 + .0, .060, sg * .300 + .016), .0008, "shell") for sg in (-1, 1)])
    b.lathe([(.214, 0), (.214, .020), (.206, .028), (.190, .028), (.186, .018), (.150, .018), (.150, 0)], (0, 0, .668), "z", "steel", 64)
    for i in range(18):
        a = math.radians(20 * i)
        b.add(cyl(.0072, .008, .0012, 6), T(.200 * math.cos(a), .200 * math.sin(a), .698), "gun", smooth=False)


def leg(M):
    l = M.part("LegFL", (LX, LY, HZ), leg=1, shed=0.0)
    hip, axle = np.array((LX, .325, HZ)), np.array((WX, .365, WR))
    d = axle - hip
    L = float(np.linalg.norm(d))
    d /= L
    m = frame3(hip, d, (.75, 0, .66))
    # the arm: a boxed steel girder, a ram on top, plates over it
    A = Shell([(-.03, 0, 0, .066, .042, 4.5), (.06, 0, 0, .070, .046, 4.5), (.20, 0, 0, .058, .042, 4.5), (L - .02, 0, 0, .044, .040, 4.5), (L + .03, 0, 0, .040, .040, 3)], m, smooth=.5)
    A.tube(l, -.03, L + .03, "gun", 0, 40)
    K = Shell([(-.05, .020, 0, .072, .078, 2.6), (.08, .034, 0, .080, .084, 2.6), (.20, .030, 0, .074, .078, 2.6), (.33, .018, 0, .058, .066, 2.6)], m, smooth=.6)
    f = K.map(0, .125)
    h = math.pi / 2 * f.k
    P = [(-h * 1.02, .070), (-h * .80, .138), (0, .152), (h * .80, .138), (h * 1.02, .070), (h * 1.00, -.140), (h * .55, -.172), (0, -.160), (-h * .55, -.172), (-h * 1.00, -.140)]  # y runs down the leg
    P = [(-x, y) for x, y in P]
    rel(l, f, chamfer(P, .010), .012, "armour", bv=.0048, back=.014, two=True, rivets=[(s * h * x, y) for s in (-1, 1) for x, y in ((.85, .055), (.92, -.05), (.80, -.130), (.62, .118))], rr=.005, gw=.0032, gd=.0028,
        grooves=[[(s * h * .60, .15), (s * h * .52, .0), (s * h * .60, -.17)] for s in (-1, 1)])
    # gold over the hip end, a crimson band
    P = [(-h * 1.04, -.100), (-h * .5, -.128), (0, -.092), (h * .5, -.128), (h * 1.04, -.100), (h * 1.02, -.146), (h * .55, -.178), (0, -.166), (-h * .55, -.178), (-h * 1.02, -.146)]
    rel(l, bow(f, lambda x, y: .010), chamfer(P, .006), .008, "brass", bv=.003, back=.010, two=True, rivets=[(s * h * x, -.135) for s in (-1, 1) for x in (.25, .85)], rr=.0045, rmat="brass")
    rel(l, bow(f, lambda x, y: .006), [(-h * .46, .060), (h * .46, .060), (h * .46, .092), (-h * .46, .092)], .0075, "shell", bv=.002, back=.004)
    for s in (-1, 1):  # rams beside the girder
        a, b = np.array((0, s * .058, .05)), np.array((0, s * .054, L - .02))
        pt = lambda q: tuple((m @ q.reshape(3, 1) + 0)[:3, 0]) if False else tuple((m @ np.append(q + (-.052, 0, 0), 1))[:3])
        l.add(taper([pt(a), pt(a + (b - a) * .55)], .014, .014, 18), None, "steel")
        l.add(taper([pt(a + (b - a) * .55), pt(b)], .0085, .0085, 14), None, "alloy")
        l.add(taper([pt(a + (b - a) * .53), pt(a + (b - a) * .58)], .0170, .0170, 18), None, "gun")
    hose(l, [tuple((m @ np.array((x, .066, z, 1)))[:3]) for x, z in ((.02, .00), (-.045, .10), (-.040, .24), (-.005, .33))], .0085, "cable", 0, "chrome")
    hub(l, T(LX, .372, HZ) @ AX["y"], .062, .024)
    l.add(cyl(.070, .070, .006, 40), T(LX, .336, HZ) @ AX["y"], "gun")
    l.add(cyl(.052, .10, .006, 40), T(WX, .392, WR) @ AX["y"], "gun")
    # mudguard: one bent plate on two stays, its rim turned in gold
    q0 = WR + .030
    def g(x, y):
        x, y = np.broadcast_arrays(np.asarray(x, float), np.asarray(y, float))
        t = math.radians(82) + y / q0
        q = q0 + .010 * (np.abs(y) / .19) ** 4 - .012 * (np.abs(x) / .085) ** 4
        return np.stack([WX + q * np.cos(t), WY + x, WR + q * np.sin(t)], -1)
    g.k = 1
    P = mirror([(0, -.225), (.060, -.215), (.086, -.180), (.088, .140), (.066, .200), (0, .205)])
    rel(l, g, chamfer(P, .010), .009, "armour", bv=.004, back=.010, two=True, trim=.016, triml=.003, trimclip=unary_union([rect(-.1, -.24, .1, -.186), rect(-.1, .172, .1, .24)]), rivets=[(s * .066, y) for s in (-1, 1) for y in (-.150, -.05, .05, .130)] + [(0, -.206), (0, .188)], rr=.0045, gw=.003, gd=.0026,
        grooves=[[(-.088, -.02), (.088, -.02)]], fields=[(rect(-.030, .030, .030, .120), .0008, "shell")])
    insignia(l, g, 0, .075, .022, .0098, .0035, stand_in=orbit(.022))
    for x, z in ((WX - .075, WR + .185), (WX + .07, WR + .190)):
        l.add(taper([(WX, .398, WR + .03), (x, .400, z)], .011, .009, 12), None, "steel")
        l.add(taper([(x, .396, z), (x, .440, z + .012)], .009, .009, 12), None, "steel")
    w = M.part("WheelFL", (WX, WY, WR), "LegFL", wheel=1)
    w.lathe([(WR - .008, -.064), (WR, -.050), (WR, .050), (WR - .008, .064), (WR - .034, .068), (WR - .040, .062), (WR - .040, -.062), (WR - .034, -.068), (WR - .008, -.064)], (WX, WY, WR), "y", "rubber", 72)
    for i in range(26):  # deep blocks, two rows and shoulders
        for s in (-1, 1):
            w.add(box((.018, .050, .032), .003, 2), T(WX, WY + .030 * s, WR) @ R("y", i * 360 / 26 + (6.9 if s > 0 else 0)) @ T(WR - .004, 0, 0) @ R("x", 20 * s), "rubber")
            w.add(box((.026, .012, .020), .003, 1), T(WX, WY + .063 * s, WR) @ R("y", i * 360 / 26 + (6.9 if s > 0 else 0)) @ T(WR - .020, 0, 0), "rubber")
    w.lathe([(WR - .040, -.054), (WR - .040, .050), (WR - .050, .056), (WR - .058, .044), (WR - .062, .010), (.060, .002), (.056, .030), (0, .034)], (WX, WY, WR), "y", "steel", 60)
    w.lathe([(WR - .040, -.054), (WR - .060, -.050), (WR - .062, -.010), (0, -.010)], (WX, WY, WR), "y", "gun", 60)
    fw = plane(LEFT(WX, WY + .004, WR))
    for i in range(6):
        P = aff.rotate(Polygon(chamfer([(-.020, .058), (.020, .058), (.034, WR - .066), (-.034, WR - .066)], .006)), 60 * i, origin=(0, 0))
        r_ = lambda x, y, a=math.radians(60 * i): (x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a))
        rel(w, fw, P, .016, "armour", bv=.004, back=.010, rivets=[r_(0, .072), r_(0, WR - .080)], rr=.0045)
    hub(w, T(WX, WY + .030, WR) @ AX["y"], .054, .026, "steel")
    for i in range(6):
        a = math.radians(60 * i + 30)
        w.add(cyl(.0085, .012, .0016, 6), T(WX + .072 * math.cos(a), WY + .010, WR + .072 * math.sin(a)) @ AX["y"], "steel", smooth=False)
    for nm, q, sx, sy in (("FR", MIRROR, 1, -1), ("BL", S(-1, 1, 1), -1, 1), ("BR", S(-1, -1, 1), -1, -1)):
        M.like("Leg" + nm, "LegFL", q, (LX * sx, LY * sy, HZ), leg=1)
        M.like("Wheel" + nm, "WheelFL", q, (WX * sx, WY * sy, WR), "Leg" + nm, wheel=1)


def trunk(M):
    t = M.part("Turret", (0, 0, WAIST))
    t.lathe([(0, 0), (.178, 0), (.182, .010), (.176, .026), (.120, .036), (.104, .070), (.104, .24), (.130, .28), (0, .28)], (0, 0, .694), "z", "gun", 56)
    Shell([(.75, 0, 0, .108, .118, 2.1), (.86, 0, 0, .118, .130, 2.2), (.98, .005, 0, .150, .180, 2.4)]).tube(t, .755, .98, "rubber", 0, 48, ribs=7, amp=.010)
    for s in (-1, 1):  # waist rams
        for x in (-.100, .110):
            t.add(taper([(x * 1.15, .120 * s, .716), (x * 1.12, .150 * s, .84)], .016, .016, 18), None, "steel")
            t.add(taper([(x * 1.12, .150 * s, .83), (x * 1.12, .152 * s, .85)], .0195, .0195, 18), None, "gun")
            t.add(taper([(x * 1.12, .150 * s, .84), (x, .178 * s, .97)], .0095, .0095, 14), None, "alloy")
    C = Shell([(.93, .010, 0, .150, .185, 2.5), (1.02, .030, 0, .165, .205, 2.5), (1.12, .036, 0, .188, .228, 2.6), (1.24, .038, 0, .222, .256, 2.7), (1.35, .028, 0, .222, .258, 2.7), (1.43, .012, 0, .185, .234, 2.6), (1.50, .006, 0, .146, .183, 2.4)])
    C.tube(t, .93, 1.49, "gun", -.014, 60)
    f = C.map(0, 1.28)
    # under plate with its arch, breastplate standing proud of it
    arch = [(.085 * math.sin(math.radians(a)) * 2.0, -.150 + .150 * math.cos(math.radians(a))) for a in np.linspace(0, 82, 10)]
    und = [(0, 0)] + arch[1:] + [(.200, -.150), (.262, -.105), (.300, -.030), (.270, .050), (0, .060)]
    slit = [aff.translate(aff.rotate(rect(-.0068, -.030, .0068, .030), -32), s * (.205 + i * .024), -.062) for s in (-1, 1) for i in range(3)]
    rel(t, C.map(0, 1.28, .006), chamfer(mirror(und), .010), .018, "armour", bv=.0065, fields=[(v, -.009, "gun", .002) for v in slit], back=.022, rivets=[(s * x, y) for s in (-1, 1) for x, y in ((.268, -.085), (.190, -.136))], rr=.005)
    half = [(0, .012), (.044, .012), (.070, -.006), (.170, -.022), (.236, .030), (.250, .085), (.214, .150), (.130, .192), (0, .186)]
    rel(t, C.map(0, 1.28, .020), chamfer(mirror(half), .011), .024, "armour", bv=.0085, back=.034, two=True, gw=.0032, gd=.0028, grooves=[[(s * .250, .070), (s * .200, .060), (s * .166, -.020)] for s in (-1, 1)],
        rivets=[(s * x, y) for s in (-1, 1) for x, y in ((.030, .176), (.078, .177), (.122, .176), (.224, .040), (.180, -.006))] + [(0, .176)], rr=.0055, fields=[(rect(-.300, .040, -.098, .078), .0008, "shell")])
    insignia(t, f, 0, .108, .050, .044, .007, stand_in=orbit(.050))
    emb(t, f, 0, .106, [Polygon([(0, .015), (.009, 0), (0, -.015), (-.009, 0)])], .050, .004, "shell")
    MARKS[-1]["old"] = (MARKS[-1]["old"][0], len(t.bm.verts))  # the red stone belongs to the stand-in
    for i in range(5):  # belly lames
        z1 = 1.268 - .060 * i
        hw = .190 - .008 * i
        rel(t, C.map(0, z1 - .026, -.006 - .003 * i), chamfer([(-hw, -.020), (-hw * .55, -.031), (hw * .55, -.031), (hw, -.020), (hw * .96, .036), (-hw * .96, .036)], .007), .009, "armour" if i % 2 == 0 else "frame", bv=.0035, back=.014, rivets=[(-hw * .88, .002), (hw * .88, .002)], rr=.0045,
            grooves=[[(s * hw * .5, -.03), (s * hw * .42, .036)] for s in (-1, 1)])
    for s in (-1, 1):
        q = Side(t, s)
        for j, a in enumerate((62, 74, 86, 98)):
            hose(q, [tuple(C.at(a + 4 * k_, z_, .012)) for k_, z_ in ((0, .965), (.8, 1.03), (.6, 1.11), (0, 1.185))], .011 if j != 1 else .015, "rubber" if j != 1 else "chrome", .009)
        rel(q, C.map(98, 1.225), chamfer([(-.070, -.055), (.070, -.045), (.075, .060), (-.065, .050)], .010), .010, "frame", back=.014, rivets=.06, rin=.011)
        # collar hoses into the chest
        hose(q, [(.075, .135, 1.520), (.150, .165, 1.545), (.215, .160, 1.500), (.250, .145, 1.440)], .021, "rubber", .013)
        # shoulder shafts
        q.add(lathe([(.088, -.06), (.092, .030), (.084, .040), (.066, .040), (.066, .150), (0, .150)], 44), T(0, .270, SHO) @ AX["y"], "gun")
    G = Shell([(1.42, .010, 0, .185, .215, 2.2), (1.50, .008, 0, .172, .180, 2.1), (1.60, .000, 0, .168, .168, 2.05)], smooth=.6)
    kc = G.map(0, 1.51).k
    top = lambda x: .042 - .020 * math.exp(-(x / .034) ** 4) + .050 * min(1, abs(x) / .45) ** 1.5
    xs = np.linspace(-math.pi * kc * .985, math.pi * kc * .985, 61)
    rel(t, G.map(0, 1.51), [(x, -.055 + .012 * math.cos(x / kc)) for x in xs] + [(x, top(x)) for x in xs[::-1]], .013, "armour", bv=.0045, back=.007, two=True, step=.014, rivets=[(x, -.038) for x in np.linspace(-.24, .24, 9)], rr=.0048,
        fields=[(LineString([(x, top(x) - .010) for x in xs]).buffer(.010), .002, "brass")] + [(rect(-.005 + x, -.024, .005 + x, .018), -.008, "gun", .001) for x in (-.110, -.090, .090, .110)], grooves=[[(s * .145, -.05), (s * .135, .06)] for s in (-1, 1)])
    t.add(lathe([(.060, 0), (.120, .004), (.172, .012), (.172, -.01), (.060, -.01)], 48), T(0, 0, 1.488), "rubber")
    t.add(lathe([(.074, 0), (.080, .02), (.074, .04), (.080, .06), (.074, .08), (.080, .10), (.070, .12), (0, .12)], 40), T(0, 0, 1.488), "gun")
    legion.pack(Into(M, {"Pack": lambda: t}), C, True)
    # belt of pouches and a gold plate where the cloth hangs
    B = Shell([(.90, .008, 0, .165, .200, 2.5), (.99, .012, 0, .178, .212, 2.5)])
    kb = B.map(0, .945).k
    rel(t, B.map(0, .945), rect(-math.pi * kb * .99, -.022, math.pi * kb * .99, .022), .008, "polymer", bv=.002, back=.006, two=True, grit=.4, rivets=[(x, 0) for x in np.linspace(-.5, .5, 13) if abs(x) > .09], rr=.004)
    rel(t, B.map(0, .945, .007), chamfer([(-.055, -.040), (.055, -.040), (.055, .040), (-.055, .040)], .012), .010, "brass", bv=.0035, back=.006, rivets=[(a * .042, b * .027) for a in (-1, 1) for b in (-1, 1)], rr=.004, rmat="brass")
    insignia(t, B.map(0, .945, .007), 0, 0, .030, .010, .004, nr=.022, stand_in=sun(.030))
    for a, w_ in ((52, .075), (90, .085), (-52, .075), (-90, .085), (128, .08), (-128, .08)):
        pouch(t, on(B.map(a, .930), 0, 0, .006), w_, .085, .040)


def pauldrons(M):
    made = {}
    def side(nm, s, shed):
        def go():
            if nm not in made:
                made[nm] = M.part(nm, (0, .40 * s, SHO + .05), "Turret", shed=shed)
            return made[nm]
        return go
    legion.shoulders(Into(M, {"PauldronL": side("PlateL", 1, .7), "PauldronR": side("PlateR", -1, .45)}), None, np.array((0.0, .20, 1.40)), True)


def head(M):
    h = M.part("Head", (0, 0, 1.62), "Turret", scan=1)
    cz = 1.745
    h.add(lathe([(.082, 0), (.088, .006), (.088, .024), (.076, .030), (0, .030)], 44), T(0, 0, 1.606), "steel")
    J = Shell([(1.625, .010, 0, .108, .092, 2.8), (1.68, .018, 0, .142, .112, 3.0), (1.75, .014, 0, .150, .118, 3.0), (1.82, .000, 0, .138, .112, 2.8), (1.875, -.012, 0, .104, .088, 2.5), (1.900, -.016, 0, .060, .052, 2.2)], smooth=.7)
    J.tube(h, 1.628, 1.896, "gun", -.010, 60)
    h.add(ball(1, 24), T(-.014, 0, 1.850) @ S(.088, .078, .050), "gun")
    # skull plates left and right of the crest, joined behind
    for s in (-1, 1):
        q = Side(h, s)
        rel(q, J.map(78, 1.800), chamfer([(-.142, -.030), (.115, -.030), (.120, .060), (.060, .098), (-.060, .098), (-.128, .050)], .012), .011, "armour", bv=.0048, back=.014, two=True, rivets=[(-.120, .000), (.0, -.016), (.098, .0)], rr=.0045, grooves=[[(-.03, -.03), (-.02, .098)]])
        hub(q, T(.020, .122, 1.735) @ AX["y"], .040, .020, "steel")
        hose(q, [(.030, .128, 1.700), (.060, .132, 1.660), (.100, .100, 1.640), (.120, .070, 1.650)], .0135, "rubber", .010)
    # the visor: a deep dark band, a big eye and two small ones, a slit window beside them
    v = J.map(0, 1.752)
    rel(h, v, chamfer([(-.150, -.030), (.150, -.030), (.156, .030), (-.156, .030)], .008), .004, "gun", bv=.002, back=.006, two=True, grit=.4)
    m = on(v, -.052, .000, .004)
    slab(h, m, chamfer([(-.052, -.031), (.034, -.031), (.042, -.010), (.042, .024), (-.044, .034), (-.056, .018)], .006), .020, "gun", bv=.004, back=.014, rivets=[(-.044, .024), (.028, -.022), (-.044, -.022)])
    lens(h, m @ T(.008, .000, .020), .0225, "lamp", "steel", .024)
    lens(h, m @ T(-.033, .016, .018), .0095, "lamp", "steel", .013)
    lens(h, m @ T(-.033, -.013, .018), .0095, "lamp", "steel", .013)
    m = on(v, .062, .000, .004)
    slab(h, m, chamfer([(-.046, -.022), (.046, -.022), (.052, .018), (-.046, .022)], .006), .012, "steel", bv=.003, back=.008, fields=[(chamfer([(-.036, -.013), (.037, -.013), (.041, .010), (-.036, .013)], .004), -.007, "glass", .002)])
    for i in range(3):
        h.add(box((.058, .0042, .003), .0008, 1), m @ T(0, -.007 + .007 * i, .008), "lamp")
    # brow in gold with the plaque, as the city guard has it
    rel(h, J.map(0, 1.800, .002), chamfer(mirror([(0, -.022), (.050, -.014), (.110, -.022), (.175, -.022), (.180, .012), (.060, .026), (.030, .040), (0, .040)]), .005), .013, "brass", bv=.0042, back=.014, rivets=[(s * x, .002) for s in (-1, 1) for x in (.070, .110, .150)], rr=.0042, rmat="brass", trim=.006, triml=.002)
    insignia(h, J.map(0, 1.800, .002), 0, .010, .017, .013, .004, stand_in=orbit(.017), step=.004)
    # jaw: a wedge with a grille
    jf = bow(J.map(0, 1.672), lambda x, y: .034 * np.exp(-(np.asarray(x) / .050) ** 2))
    rel(h, jf, chamfer(mirror([(0, -.050), (.060, -.044), (.128, -.018), (.146, .040), (.060, .046), (0, .036)]), .006), .012, "armour", bv=.0045, back=.018, two=True, fields=[(rect(-.026, -.034 + .0135 * i, .026, -.026 + .0135 * i), -.009, "gun", .0016) for i in range(5)],
        rivets=[(s * x, y) for s in (-1, 1) for x, y in ((.060, .030), (.120, .026), (.075, -.028))], rr=.0042, grooves=[[(s * .040, -.046), (s * .046, .040)] for s in (-1, 1)])
    # a lamp and an aerial at the temples
    m = fr(.080, .118, 1.812)
    h.add(cyl(.024, .060, .003, 32), m @ T(0, 0, -.028), "gun")
    lens(h, m @ T(0, 0, .002), .0175, "lamp", "steel", .010)
    h.add(taper([(.010, .128, 1.810), (-.004, .134, 2.03)], .0032, .0018, 8), None, "gun")
    h.add(ball(.005, 8), T(-.004, .134, 2.032), "steel")
    m = fr(.080, -.118, 1.806)
    h.add(box((.040, .032, .060), .005, 2), m @ T(0, 0, -.024), "gun")
    lens(h, m @ T(-.007, 0, .004), .0085, "glow", "steel", .007)
    lens(h, m @ T(.011, 0, .004), .0060, "glow", "steel", .006)
    # crest: a riveted arch, a brush of stiff bristles in bands
    aq = lambda t, r: (-.012 + r * 1.12 * math.cos(t), 1.790 + r * math.sin(t))
    ts = [math.radians(a) for a in np.linspace(38, 178, 29)]
    pl = [aq(t, .118) for t in ts] + [aq(t, .146) for t in ts[::-1]]
    h.add(prism(pl, .034, .004, 2), None, "gun")
    for s, F in ((1, LEFT), (-1, RIGHT)):
        P = [(-x if s > 0 else x, z) for x, z in pl]
        rv = [aq(math.radians(a), .133) for a in range(46, 175, 16)]
        rel(h, plane(F(0, s * .017, 0)), P, .006, "brass", bv=.0024, back=.003, rivets=[(-x if s > 0 else x, z) for x, z in rv], rr=.0045, rmat="steel")
    rg = np.random.default_rng(5)
    for i in range(2600):
        u = rg.random()
        a = math.radians(lerp(40, 176, u))
        y = rg.uniform(-.013, .013)
        x0, z0 = aq(a, .140)
        L = (.100 + .012 * math.sin(3.1 * u)) * rg.uniform(.88, 1.06)
        t = a + rg.normal(0, .05) + .10
        p = [(x0, y, z0), (x0 + L * .5 * math.cos(t), y * 1.35, z0 + L * .5 * math.sin(t)), (x0 + L * math.cos(t + .10), y * 2.0 + rg.normal(0, .003), z0 + L * math.sin(t + .10))]
        h.add(taper(p, .0021, .0010, 3), None, "soot" if int(u * 7) % 2 else "fabric")


def guns(M):
    u = M.part("Gun", (0, 0, SHO), "Turret")
    zz = SHO - .110
    for s in (-1, 1):
        y = GY * s
        u.add(cyl(.074, .100, .006, 44), T(0, .400 * s, SHO) @ AX["y"], "gun")
        u.add(loft([(-.075, .050, SHO - .150, SHO + .040, 4), (.02, .056, SHO - .195, SHO + .055, 4), (.14, .054, SHO - .200, SHO + .010, 4), (.20, .050, SHO - .195, SHO - .030, 4)], 28, 4, sub=3), T(0, y, 0), "gun")
        u.add(loft([(.12, .050, zz - .078, zz + .070, 7), (.13, .056, zz - .084, zz + .076, 7), (.47, .056, zz - .084, zz + .076, 7), (.48, .050, zz - .078, zz + .070, 7)], 36, 7, sub=2), T(0, y, 0), "gun")
        for q, F in ((1, LEFT), (-1, RIGHT)):
            fx = (lambda g: aff.scale(g if hasattr(g, "buffer") else Polygon(g), -1, 1, origin=(0, 0))) if q > 0 else (lambda g: Polygon(g) if not hasattr(g, "buffer") else g)
            pf = plane(F(0, y + q * .056, 0))
            g_ = lambda pts: [(-a, b) for a, b in pts] if q > 0 else list(pts)
            P = chamfer([(-.060, SHO - .130), (.030, SHO - .178), (.330, SHO - .178), (.350, SHO - .150), (.350, SHO - .070), (.310, SHO - .046), (.140, SHO - .046), (.090, SHO + .012), (-.050, SHO + .012)], .010)
            win = rect(.165, zz - .030, .305, zz + .026)
            rel(u, pf, fx(P), .013, "armour", bv=.0048, back=.010, fields=[(fx(win), -.009, "gun", .003)], rivets=g_([(-.040, SHO - .012), (-.040, SHO - .118), (.110, SHO - .160), (.330, SHO - .160), (.325, SHO - .066), (.075, SHO - .010)]), rr=.005, gw=.0032, gd=.0028, grooves=[g_([(.100, SHO - .178), (.130, SHO - .100), (.090, SHO + .012)])])
            m = F(.235, y + q * .060, zz - .002)
            for i in range(9):
                u.add(box((.0095, .044, .005), .0014, 1), m @ T(-.056 + .014 * i, 0, .002), "glow")
            slab(u, F(.408, y + q * .056, zz - .004), chamfer([(-.050, -.066), (.050, -.066), (.050, .060), (-.050, .060)], .008), .014, "steel", bv=.0045, back=.008, rivets=[(a * .038, b * .050) for a in (-1, 1) for b in (-1, 1)], rr=.005, fields=[(rect(-.030, -.034 + .022 * i, .030, -.024 + .022 * i), -.009, "gun", .002) for i in range(4)])
            hub(u, F(0, y + q * .072, SHO - .040), .046, .016, "steel")
        rel(u, plane(TOP(.300, y, zz + .076)), chamfer([(-.046, -.150), (.046, -.150), (.046, .150), (-.046, .150)], .010), .014, "gun", bv=.004, back=.010, rivets=.07, rin=.010, grooves=[[(-.046, 0), (.046, 0)]])
        u.lathe([(0, 0), (.017, 0), (.019, .006), (.019, .070), (.026, .086), (.026, .118), (.022, .122), (.021, .112)], (.235, y, zz + .118), "x", "gun", 32)  # sight
        u.lathe([(.021, .112), (.012, .118), (0, .119)], (.235, y, zz + .118), "x", "lamp", 28)
        for x in (.265, .310):
            u.box((.016, .024, .030), (x, y, zz + .100), "steel", .003)
        # drum of cells under it
        u.lathe([(0, 0), (.066, 0), (.074, .006), (.074, .024), (.062, .028), (.062, .086), (.074, .090), (.074, .108), (.066, .114), (0, .114)], (.130, y, zz - .135), "x", "steel", 48)
        for i in range(14):
            a = 2 * math.pi * i / 14
            u.lathe([(0, .026), (.0098, .026), (.0098, .088), (0, .088)], (.130, y + .0640 * math.cos(a), zz - .135 + .0640 * math.sin(a)), "x", "brass", 14)
        hose(u, [(.00, y - .02 * s, SHO - .190), (.02, y - .03 * s, SHO - .275), (.08, y - .02 * s, SHO - .295), (.130, y, SHO - .262)], .019, "rubber", .012)
        u.tube([(-.07, y - .03 * s, SHO - .08), (-.11, y - .05 * s, SHO - .16), (-.07, y - .05 * s, SHO - .25), (.0, y - .04 * s, SHO - .26)], .010, "shell", 12)
    c = M.part("BarrelL", (.46, GY, zz), "Gun", recoil=.035)
    at = (GY, zz)
    ring(c, .475, .062, .030, "steel", at, 44, .03)
    coil(c, .505, .640, .044, 9, at)
    for a in range(0, 360, 60):  # cage over the coil
        t = math.radians(a + 30)
        c.add(taper([(.490, GY + .053 * math.cos(t), zz + .053 * math.sin(t)), (.655, GY + .053 * math.cos(t), zz + .053 * math.sin(t))], .0075, .0075, 10), None, "gun")
    ring(c, .640, .062, .026, "steel", at, 44, .02)
    c.lathe([(.030, 0), (.030, .090), (.034, .094), (.034, .110), (.030, .114), (.030, .130)], (.664, *at), "x", "steel", 36)
    SH = Shell([(0, 0, 0, .046, .046, 2), (.150, 0, 0, .046, .046, 2)], np.array(T(.785, *at) @ Matrix(((0, 0, 1, 0), (0, 1, 0, 0), (-1, 0, 0, 0), (0, 0, 0, 1)))), smooth=0)
    pr = math.pi * .046
    slots = [LineString([(pr * 2 * ((k + .5 * (r_ % 2) + .25) / 7 - .5), y - .0080), (pr * 2 * ((k + .5 * (r_ % 2) + .25) / 7 - .5), y + .0080)]).buffer(.0054, 6) for r_, y in enumerate((-.040, -.006, .028)) for k in range(7)]
    rel(c, SH.map(180, .070), rect(-pr * .999, -.066, pr * .999, .066), .004, "chrome", bv=.0016, back=.004, two=True, holes=[g for g in slots if abs(g.centroid.x) < pr - .008], step=.008, grit=.6)
    c.lathe([(.027, 0), (.027, .160)], (.780, *at), "x", "glass", 28)
    c.lathe([(.047, 0), (.051, .003), (.051, .018), (.046, .026), (.036, .028), (.034, .032), (.034, .056), (.036, .059), (.036, .070), (.032, .076), (.022, .074), (.021, 0)], (.930, *at), "x", "steel", 40)
    c.lathe([(0, .020), (.022, .020)], (.930, *at), "x", "glass", 24)
    M.like("BarrelR", "BarrelL", MIRROR, (.46, -GY, zz), "Gun", recoil=.035)
    return zz


def cloths(M):
    """Heavy crimson cloth, gold borders, torn hems: one down the back, one before the waist."""
    line = lambda pts, w_=.0026: LineString(pts).buffer(w_, cap_style=2, join_style=2)
    for nm, x0, face, z0, L, w_, seed in (("BannerBack", -.200, 180, .955, .30, .30, 3), ("BannerFront", .196, 0, .915, .235, .175, 7)):
        p = M.part(nm, (x0, 0, z0), "Turret", sway=1)
        rg = np.random.default_rng(seed)
        m = np.array(fr(x0, 0, z0, face))
        def f(x, y, m=m, seed=seed, L=L):
            x, y = np.broadcast_arrays(np.asarray(x, float), np.asarray(y, float))
            q = np.clip(-y / L, 0, 1)
            z = .010 * q ** .7 * (np.sin(x * 46 + seed + np.sin(y * 7)) + .4 * np.sin(x * 101 + y * 6)) + .075 * q ** 1.4
            return (np.stack([x, y, z, np.ones_like(x)], -1) @ m.T)[..., :3]
        f.k = 1
        h0, h1 = w_ / 2, w_ / 2 * 1.12
        hem = [(lerp(-h1, h1, t), -L - .5 * (.010 * math.sin(t * 15 + seed) + rg.uniform(-.012, .010))) for t in np.linspace(0, 1, 22)]
        side = unary_union([LineString([(s * h0, .02), (s * h1, -L - .08)]).buffer(.013) for s in (-1, 1)] + [LineString([(-h1, -L), (h1, -L)]).buffer(.012)])
        rel(p, f, [(-h0, 0)] + hem + [(h0, 0)], .0024, "fabric", bv=.0008, trim=.4, trimclip=side, trimmat="mesh", triml=.0008, back=.0016, two=True, grit=0, step=.011, wall="fabric", holes=[Point(rg.uniform(-h0 * .6, h0 * .6), rg.uniform(-L * .9, -L * .5)).buffer(.005, 3) for _ in range(2)])
        c = w_ * .20
        emb(p, f, 0, 0, [line([(-c + .28 * c * i, -L + .062 - .008 * i), (0, -L + .062 + (c - .28 * c * i) * .9 - .008 * i), (c - .28 * c * i, -L + .062 - .008 * i), (0, -L + .062 - (c - .28 * c * i) * .9 - .008 * i), (-c + .28 * c * i, -L + .062 - .008 * i)]) for i in range(2)], .0024, .0014, "mesh", 0, .010)
        insignia(p, f, 0, -.095, .036 if face else .028, .0024, .0016, kind="cloth", mat="mesh", stand_in=orbit(.036 if face else .028), step=.008)


def build():
    M = Model("Robot_Warden")
    hull(M)
    leg(M)
    trunk(M)
    pauldrons(M)
    head(M)
    zz = guns(M)
    cloths(M)
    M.palette = dict(LPAL, chrome=dict(LPAL["chrome"], tint=(118, 84, 64)))
    M.flake, M.grit = .40, 1.0
    M.info_mud, M.dirt, M.chips, M.edge_reach = .24, .60, -.02, .0024
    M.lift = .003
    M.muzzles = [("BarrelL", (1.006, GY, zz)), ("BarrelR", (1.006, -GY, zz))]
    M.fx = {"smoke": [(-.25, .08, 1.62)], "spark": [(LX, .3, HZ), (-LX, -.3, HZ), (0, .1, 1.3)], "fire": [(-.25, 0, 1.4)]}
    return M
