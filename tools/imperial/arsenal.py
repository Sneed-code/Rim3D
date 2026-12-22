"""The Concord's arms as in sneed's pictures: IMP_PIECE=Carbine | Saber | SaberScabbard | RotaryCannon. x forward (muzzle, point), y left, z up; the trigger grip at the origin."""
import os
from relief import *
from legion import PAL as LPAL, fr, lens, lit, slab

PIECE = os.environ.get("IMP_PIECE", "Carbine")
PAL = dict(LPAL)
PAL.update({
    "gun": dict(scan="Metal012", tile=0.20, tint=(50, 50, 53), detail=1.0, rough=0.44, metal=1, bump=0.00006),
    "frame": dict(scan="PaintedMetal004", tile=0.22, tint=(58, 60, 64), detail=1.0, rough=0.50, rvar=0.8, paint=1, bump=0.00010),
    "steel": dict(scan="Metal012", tile=0.2, tint=(122, 120, 117), detail=1.0, rough=0.38, metal=1, bump=0.00005),
    "alloy": dict(scan="Metal012", tile=0.2, tint=(140, 138, 134), detail=1.0, rough=0.34, metal=1, bump=0.00003),
    "carbon": dict(scan="Rubber004", tile=0.12, tint=(58, 46, 38), detail=0.9, rough=0.62, bump=0.0002),
})
LEFT, RIGHT = (lambda x, y, z: T(x, y, z) @ Matrix(((-1, 0, 0, 0), (0, 0, 1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))), (lambda x, y, z: T(x, y, z) @ Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1))))
TOP = lambda x, y, z: T(x, y, z) @ Matrix(((0, 1, 0, 0), (-1, 0, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1)))


def both(p, y, pts, th, mat="frame", **k):
    """The same worn plate on both flanks; points in (x, z)."""
    rel(p, plane(RIGHT(0, -y, 0)), pts, th, mat, **k)
    k = dict(k)
    fl = lambda g: aff.scale(g if hasattr(g, "buffer") else Polygon(g), -1, 1, origin=(0, 0))
    if "fields" in k:
        k["fields"] = [(fl(q[0]),) + tuple(q[1:]) for q in k["fields"]]
    if "grooves" in k:
        k["grooves"] = [[(-a, b) for a, b in g] for g in k["grooves"]]
    if "holes" in k:
        k["holes"] = [fl(q) for q in k["holes"]]
    if isinstance(k.get("rivets"), list):
        k["rivets"] = [(-a, b) for a, b in k["rivets"]]
    rel(p, plane(LEFT(0, y, 0)), fl(pts), th, mat, **k)


def rail(p, x0, x1, z, w=.021, mat="gun"):
    p.box((x1 - x0, w * .7, .006), ((x0 + x1) / 2, 0, z + .003), mat, .001, 1)
    n = int((x1 - x0) / .0100)
    for i in range(n):
        p.add(loft([(-.0026, w * .5, 0, .0062, 5), (.0026, w * .5, 0, .0062, 5)], 12, 5, sub=1), T(x0 + (x1 - x0) * (i + .5) / n, 0, z + .005), mat)


def ring(p, x, r, w, mat="gun", at=(0, 0), n=32, ri=None):
    p.lathe([(ri or r * .8, 0), (r * .96, 0), (r, w * .15), (r, w * .85), (r * .96, w), (ri or r * .8, w)], (x, *at), "x", mat, n)


def coil(p, x0, x1, r, n, at=(0, 0), core="glow"):
    """Glowing turns between dark spacers, in a cage."""
    p.lathe([(r * .80, 0), (r * .80, x1 - x0)], (x0, *at), "x", "glass", 28)
    for i in range(n):
        x = x0 + (x1 - x0) * (i + .5) / n
        d = (x1 - x0) / n * .30
        p.lathe([(r * .78, -d), (r * .95, -d * .8), (r, 0), (r * .95, d * .8), (r * .78, d)], (x, *at), "x", core, 28)


def scope(p, x, z, L=.115, r=.0165):
    p.lathe([(0, 0), (r * .92, 0), (r * 1.02, .004), (r * 1.02, .022), (r * .80, .030), (r * .80, L * .60), (r * 1.10, L * .72), (r * 1.22, L * .78), (r * 1.22, L - .003), (r * 1.10, L), (r * 1.06, L - .010)], (x, 0, z), "x", "gun", 36)
    p.lathe([(r * 1.07, L - .010), (r * .6, L - .005), (0, L - .003)], (x, 0, z), "x", "glow", 28)
    p.add(box((.034, r * 1.9, r * 2.05), .004, 2), T(x + L * .40, 0, z), "gun")
    p.cyl(r * .52, .014, (x + L * .40, 0, z + r * 1.25), "z", "steel", .001, 20)
    p.cyl(r * .52, .014, (x + L * .40, -r * 1.25, z), "y", "steel", .001, 20)
    for dx in (.24, .56):
        p.box((.014, r * 1.5, r * 1.7), (x + L * dx, 0, z - r * 1.2), "gun", .002)
        for s in (-1, 1):
            p.cyl(.0036, .004, (x + L * dx, s * r * .78, z - r * 1.5), "y", "steel", .0006, 6)


def carbine():
    M = Model("Gun_ConcordCarbine")
    p = M.part("Body")
    # lower receiver, grip, guard
    p.add(prism([(-.030, .030), (.150, .030), (.150, .070), (-.045, .070)], .030, .003, 2), None, "gun")
    both(p, .0150, chamfer([(-.044, .032), (.020, .026), (.062, .020), (.146, .020), (.146, .066), (-.050, .066)], .004), .0035, "gun", bv=.0014, back=.002, step=.008, rivets=[(-.030, .050), (.132, .058), (.040, .036)], rr=.0032,
         grooves=[[(.052, .066), (.056, .040), (.062, .020)], [(-.05, .046), (.02, .040)]], fields=[(rect(.074, .048, .138, .052), .0008, "steel")])
    p.add(loft([(-.004, .0125, -.100, -.094, 3), (-.002, .0150, -.097, -.080, 3)], 16, 3), None, "carbon") if False else None
    g = [(-.018, .030), (.024, .030), (.018, -.010), (.006, -.055), (-.004, -.088), (-.042, -.080), (-.038, -.040), (-.030, .005)]
    p.add(prism(g, .026, .0065, 3), None, "carbon")
    for i in range(8):
        p.add(box((.026, .0275, .0024), .0008, 1), T(-.018 - .0022 * i, 0, -.010 - .0082 * i) @ R("y", 14), "rubber")
    p.tube([(.018, 0, .000), (.030, 0, -.020), (.056, 0, -.022), (.066, 0, .006), (.068, 0, .022)], .0032, "gun", 8)
    p.add(taper([(.038, 0, .024), (.034, 0, .008), (.040, 0, -.008)], .0034, .0024, 8, .7), None, "steel")
    # upper receiver, ejection port, forward assist
    p.add(prism([(-.050, .066), (.200, .066), (.200, .104), (.180, .112), (-.040, .112), (-.054, .098)], .030, .004, 2), None, "gun")
    both(p, .0150, chamfer([(-.046, .070), (.196, .070), (.196, .100), (.180, .106), (-.040, .106)], .004), .003, "gun", bv=.0014, back=.002, step=.008, rivets=[(-.034, .076), (.184, .078)], rr=.003, grooves=[[(.150, .070), (.156, .106)], [(-.012, .106), (-.004, .088), (.050, .088)]],
         fields=[(rect(.066, .078, .132, .098), -.002, "steel")])
    p.cyl(.0065, .020, (.020, -.020, .088), "y", "steel", .0015, 18)
    # stock: tube, skeleton butt with a pad
    p.lathe([(.0145, 0), (.0165, .002), (.0165, .110), (.0145, .112)], (-.160, 0, .080), "x", "gun", 28)
    for i in range(6):
        ring(p, -.150 + .015 * i, .0178, .005, "gun", (0, .080), 24)
    both(p, .0125, chamfer([(-.265, .108), (-.120, .102), (-.112, .064), (-.150, .058), (-.205, -.016), (-.265, -.028)], .008), .005, "carbon", bv=.002, back=.004, holes=[chamfer([(-.246, .058), (-.176, .052), (-.215, .006), (-.246, -.002)], .006)], rivets=[(-.135, .084), (-.252, .090), (-.250, -.016)], rr=.0036)
    p.add(prism([(-.265, .106), (-.125, .100), (-.116, .066), (-.160, .062), (-.262, .064)], .024, .003, 2), None, "gun")
    p.add(prism([(-.264, .110), (-.250, .110), (-.250, -.030), (-.264, -.032)], .032, .004, 2), None, "gun")
    p.add(prism([(-.276, .114), (-.263, .112), (-.263, -.034), (-.276, -.038)], .034, .005, 2), None, "rubber")
    # magazine
    mg = [(.066, .026), (.134, .026), (.150, -.092), (.086, -.104)]
    p.add(prism(mg, .024, .003, 2), None, "gun")
    both(p, .0118, chamfer([(.070, .022), (.130, .022), (.144, -.088), (.090, -.098)], .003), .0018, "gun", bv=.0008, back=.001, step=.01, fields=[([(.080 + .016 * i, .008), (.087 + .016 * i, .008), (.100 + .016 * i, -.080), (.093 + .016 * i, -.080)], -.0015, None) for i in range(3)])
    p.add(prism([(.083, -.098), (.153, -.086), (.156, -.096), (.085, -.110)], .029, .002, 2), None, "steel")
    # hand guard: a slotted cage with the lit coils inside
    x0, x1 = .200, .430
    p.add(loft([(x0, .0235, .040, .112, 4), (x0 + .016, .0235, .040, .112, 4)], 28, 4, sub=1), None, "gun")
    coil(p, .222, .312, .0175, 6, (0, .080))
    p.lathe([(.0115, 0), (.0115, .20)], (.215, 0, .080), "x", "steel", 24)
    win = chamfer([(.216, .068), (.318, .068), (.318, .092), (.216, .092)], .004)
    sl = [chamfer([(.334 + .030 * i, .070), (.354 + .030 * i, .070), (.354 + .030 * i, .082), (.334 + .030 * i, .082)], .002) for i in range(3)]
    both(p, .0205, chamfer([(x0 + .004, .046), (x1, .046), (x1, .100), (x1 - .010, .108), (x0 + .004, .108)], .004), .0035, "gun", bv=.0014, back=.003, step=.009, holes=[win] + sl, rivets=[(.206, .054), (.324, .054), (.420, .096)], rr=.0028)
    p.add(prism([(x0, .104), (x1, .104), (x1, .112), (x0, .112)], .040, .003, 2), None, "gun")
    # lower half: brown grips with cuts
    both(p, .0185, chamfer([(x0 + .006, .012), (x1 - .050, .020), (x1 - .036, .046), (x0 + .006, .046)], .005), .006, "carbon", bv=.002, back=.004, fields=[([(.222 + .021 * i, .022), (.231 + .021 * i, .022), (.236 + .021 * i, .040), (.227 + .021 * i, .040)], -.004, "gun") for i in range(7)])
    p.add(prism([(x0 + .004, .012), (x1 - .050, .018), (x1 - .036, .050), (x0 + .004, .050)], .036, .005, 2), None, "gun")
    # barrel, brake, sights, under-lamp
    p.lathe([(.0095, 0), (.0095, .082)], (x1 - .005, 0, .080), "x", "steel", 26)
    ring(p, x1, .0165, .018, "gun", (0, .080))
    ring(p, x1 + .022, .0135, .012, "gun", (0, .080))
    b = lathe([(.0066, .078), (.0066, .060), (.0066, 0), (.0135, 0), (.0150, .003), (.0150, .012), (.0128, .016), (.0128, .066), (.0150, .070), (.0150, .080), (.0090, .084), (.0066, .078)], 30)
    b = cut(b, [box((.05, .008, .038), .002, 1)]) if False else b
    p.add(b, T(x1 + .066, 0, .080) @ AX["x"], "gun")
    for i in range(3):
        for a in (0, 90, 180, 270):
            p.add(box((.011, .0056, .003), .0008, 1), T(x1 + .090 + .018 * i, 0, .080) @ R("x", a) @ T(0, 0, .0122), "glass")
    p.cyl(.0115, .080, (x1 - .010, 0, .036), "x", "gun", .002, 24)
    lens(p, fr(x1 + .032, 0, .036), .0075, "glow", "steel", .006)
    p.cyl(.0075, .060, (x1 - .020, -.022, .030), "x", "steel", .001, 20)
    p.box((.026, .012, .024), (x1 - .02, 0, .056), "gun", .003)
    rail(p, -.040, x1 - .004, .112)
    p.add(prism([(x1 - .030, .118), (x1 - .008, .118), (x1 - .012, .144), (x1 - .020, .144)], .012, .002, 2), None, "gun")
    p.box((.012, .022, .010), (x1 - .017, 0, .134), "gun", .002)
    scope(p, .012, .146, .125, .0175)
    # cables over the left side, gold star on the magazine well
    p.tube([(.180, .022, .062), (.205, .030, .058), (.240, .030, .052), (.270, .031, .062), (.330, .030, .052), (.375, .026, .046)], .0028, "shell", 8)
    p.tube([(.180, .022, .056), (.205, .031, .050), (.250, .031, .046), (.330, .030, .046), (.370, .026, .040)], .0028, "shell", 8)
    for s, F in ((1, LEFT), (-1, RIGHT)):
        emb(p, plane(F(.104, s * .0186, .034)), 0, 0, orbit(.0075, False), 0, .0012, step=.004)
    rel(p, plane(RIGHT(0, -.0186, 0)), chamfer([(.158, .076), (.190, .076), (.190, .092), (.158, .092)], .002), .002, "brass", bv=.0006, back=.001, grit=0)
    M.grit = .5
    M.palette, M.info_mud, M.dirt, M.chips, M.lift = PAL, 0, .55, .02, 0
    M.muzzles, M.fx, M.edge_reach = [("Body", (.578, 0, .080))], {}, .0024
    return M


def curve(x, L, sag):
    return sag * (x / L) ** 2


def saber():
    M = Model("MeleeWeapon_ConcordSaber")
    p = M.part("Body")
    L, sag = .74, .085
    B0 = .060
    # blade: a hollow-ground single edge with a lit seam along the back
    bm = bmesh.new()
    rows = []
    N = 46
    for i in range(N + 1):
        t = i / N
        x = B0 + L * t
        z = curve(L * t, L, sag)
        w = .036 * (1 - .10 * t) * (1 if t < .86 else max(.02, 1 - ((t - .86) / .14) ** 1.6))
        back = z + .5 * .036 * (1 - .10 * t)
        P = [(back, .0032), (back - w * .18, .0036), (back - w * .22, .0022), (back - w * .44, .0022), (back - w * .48, .0034), (back - w * .80, .0020), (back - w, .0002)]
        rows.append([bm.verts.new((x, y, zz)) for zz, y in P] + [bm.verts.new((x, -y, zz)) for zz, y in reversed(P)])
    for a, b_ in zip(rows, rows[1:]):
        n = len(a)
        for i in range(n):
            j = (i + 1) % n
            q = bm.faces.new((a[i], b_[i], b_[j], a[j]))
            q.material_index = MI["alloy" if i not in (2, 10) else "steel"] + 100
    bm.faces.new(rows[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    p.add(bm, None, "alloy")
    # hilt: bound grip, gold guard with a knuckle bow, pommel
    p.add(loft([(-.075, .0125, -.020, .014, 2.6), (-.030, .0140, -.017, .017, 2.6), (.035, .0125, -.016, .016, 2.6)], 24, 2.6, sub=5), None, "polymer")
    for i in range(13):
        x = -.070 + .0082 * i
        p.add(taper([(x + .003 * math.sin(a) , .0138 * math.cos(a), .0178 * math.sin(a) - .001) for a in np.linspace(0, 2 * math.pi, 17)], .0014, .0014, 5), None, "chrome")
    p.lathe([(0, -.030), (.014, -.028), (.019, -.018), (.0165, -.004), (.013, .002), (0, .002)], (-.075, 0, -.004), "x", "brass", 28)
    p.lathe([(.0165, 0), (.0185, .003), (.0185, .008), (.0165, .011)], (.036, 0, 0), "x", "brass", 28)
    G = chamfer([(-.020, -.034), (.020, -.034), (.015, .0), (.022, .046), (-.022, .046), (-.015, .0)], .006)
    slab(p, T(.0485, 0, 0) @ Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))), G, .008, "brass", bv=.002, trim=.003, triml=.0012, two=True, back=.004)
    p.add(taper([(.050, 0, -.030), (.040, 0, -.052), (.000, 0, -.064), (-.050, 0, -.056), (-.084, 0, -.028), (-.092, 0, -.010)], .0062, .0045, 10, .6), None, "brass")
    p.add(taper([(.050, 0, .040), (.052, 0, .058), (.062, 0, .070)], .0060, .0050, 10, .7), None, "brass")
    p.add(ball(.0085, 14), T(.063, 0, .073), "brass")
    for s in (-1, 1):
        emb(p, plane((LEFT if s > 0 else RIGHT)(.0485, s * .016, .002)), 0, 0, sun(.012), 0, .003, step=.004)
    p.box((.020, .013, .012), (.066, 0, .012), "gun", .002)
    p.box((.012, .0138, .005), (.068, 0, .013), "glow", .001)
    M.grit = .5
    M.palette, M.info_mud, M.dirt, M.chips, M.lift = PAL, 0, .35, .0, 0
    M.muzzles, M.fx, M.edge_reach = [], {}, .0016
    return M


def saberscabbard():
    M = Model("Scabbard_ConcordSaber")
    p = M.part("Body")
    L, sag, B0 = .74, .085, .060
    c = lambda x: curve(x - B0, L, sag)
    X = np.linspace(B0 + .004, B0 + L + .018, 15)
    p.add(loft([(x, .0115, c(x) - .025, c(x) + .024, 3.2) for x in X], 26, 3.2, sub=3), None, "frame")
    for x0, x1, m in ((B0 + .002, B0 + .060, "gun"), (B0 + .200, B0 + .228, "polymer"), (B0 + .330, B0 + .352, "polymer")):
        xs = np.linspace(x0, x1, 4)
        p.add(loft([(x, .0145, c(x) - .029, c(x) + .028, 3.4) for x in xs], 26, 3.4, sub=2), None, m)
    xs = np.linspace(B0 + L - .100, B0 + L + .022, 6)
    p.add(loft([(x, .0140, c(x) - .029, c(x) + .028, 3.2) for x in xs], 26, 3.2, sub=3), None, "brass")
    for s, F in ((1, LEFT), (-1, RIGHT)):
        lit(p, F(B0 + .030, s * .0150, c(B0 + .03)), .026, .016, 3)
        for z in (-.007, .007):  # gold lines down the case
            pts = [(x, s * .0120, c(x) + z) for x in np.linspace(B0 + .085, B0 + .190, 6)]
            p.add(taper(pts, .0018, .0018, 6), None, "brass")
            pts = [(x, s * .0120, c(x) + z) for x in np.linspace(B0 + .245, B0 + .320, 6)]
            p.add(taper(pts, .0018, .0018, 6), None, "brass")
        p.cyl(.0060, .004, (B0 + L - .060, s * .0145, c(B0 + L - .06)), "y", "steel", .001, 14)
        p.cyl(.0045, .004, (B0 + .214, s * .0148, c(B0 + .214)), "y", "steel", .001, 14)
    for x in (B0 + .214, B0 + .341):
        p.tube([(x - .010, 0, c(x) + .026), (x - .008, 0, c(x) + .040), (x + .008, 0, c(x) + .040), (x + .010, 0, c(x) + .026)], .0026, "steel", 8)
    M.grit = .5
    M.palette, M.info_mud, M.dirt, M.chips, M.lift = PAL, 0, .6, .04, 0
    M.muzzles, M.fx, M.edge_reach = [], {}, .0020
    return M


def rotarycannon():
    """Held low by a rear grip and a handle on top. The barrels turn about the x axis at z = -.105."""
    M = Model("Gun_ConcordRotaryCannon")
    p = M.part("Body")
    ax = (0, -.115)
    # handles above, gun hanging below
    p.add(prism([(-.050, .010), (-.030, .018), (.035, .018), (.050, .008), (.050, -.010), (.035, -.016), (-.030, -.016), (-.050, -.008)], .030, .008, 3), None, "rubber")
    for x in (-.062, .062):
        p.add(prism([(x - .013, .022), (x + .013, .022), (x + .018, -.050), (x - .018, -.050)], .034, .005, 2), None, "gun")
    X0, X1 = -.230, .215
    p.add(prism([(-.050, .010), (-.030, .018), (.035, .018), (.050, .008), (.050, -.010), (.035, -.016), (-.030, -.016), (-.050, -.008)], .030, .008, 3), T(-.185, 0, 0), "rubber")
    for x in (-.247, -.123):
        p.add(prism([(x - .013, .022), (x + .013, .022), (x + .018, -.070), (x - .018, -.070)], .034, .005, 2), None, "gun")
    p.add(loft([(X0, .050, -.185, -.062, 5), (X0 + .02, .062, -.198, -.050, 5), (.060, .066, -.208, -.042, 5), (X1 - .03, .066, -.208, -.042, 5), (X1, .060, -.200, -.050, 5)], 36, 5, sub=3), None, "gun")
    out = chamfer([(X0 + .010, -.180), (-.130, -.196), (.090, -.200), (.196, -.188), (.200, -.075), (.165, -.052), (-.190, -.056), (X0 + .010, -.085)], .012)
    both(p, .062, out, .006, "gun", bv=.0025, back=.012, rivets=.045, rr=.0040, grooves=[[(-.10, -.196), (-.085, -.130), (.060, -.130), (.075, -.056)], [(.112, -.19), (.112, -.056)]],
         fields=[(rect(.124 + .017 * i, -.165, .133 + .017 * i, -.090), -.005, "glass") for i in range(4)])
    for s, F in ((1, LEFT), (-1, RIGHT)):
        lit(p, F(-.010, s * .070, -.093), .100, .034, 7)
        slab(p, F(-.155, s * .068, -.112), chamfer([(-.036, -.030), (.036, -.030), (.036, .030), (-.036, .030)], .006), .006, "gun", bv=.002, rivets=.03, rin=.006, rr=.003, back=.003)
        emb(p, plane(F(-.155, s * .074, -.112)), 0, 0, orbit(.019), 0, .003, step=.005)
        for i in range(3):
            p.cyl(.0055, .008, (-.085 + .022 * i, s * .070, -.165), "y", "lamp" if i == 0 else "steel", .001, 14)
    both(p, .0620, chamfer([(.060, -.072), (.160, -.072), (.150, -.062), (.070, -.062)], .003), .009, "brass", bv=.0014, back=.004)
    rail(p, .095, .200, -.042, .030)
    # drum of cells under the right side
    p.lathe([(0, -.060), (.030, -.060), (.034, -.056), (.080, -.052), (.086, -.044), (.086, -.030), (.080, -.026), (.080, .030), (.086, .034), (.086, .046), (.080, .052), (.034, .056), (.030, .062), (0, .062)], (.045, 0, -.255), "y", "gun", 48)
    for i in range(18):
        a = math.radians(20 * i)
        p.add(cyl(.0095, .052, .002, 16), T(.045 + .079 * math.cos(a), .002, -.255 + .079 * math.sin(a)) @ AX["y"], "brass")
    for s in (-1, 1):
        for i in range(8):
            a = math.radians(45 * i)
            p.cyl(.0055, .006, (.045 + .062 * math.cos(a), s * .055, -.255 + .062 * math.sin(a)), "y", "steel", .001, 6)
        hub(p, T(.045, s * .052, -.255) @ AX["y" if s > 0 else "-y"], .036, .020, "steel", "gun")
    # rear: pistol grip block, power hoses to the pack
    p.add(loft([(-.275, .034, -.160, -.080, 4), (-.225, .046, -.176, -.066, 4)], 28, 4, sub=2), None, "steel")
    hose(p, [(-.262, -.020, -.150), (-.310, -.040, -.175), (-.330, -.085, -.230), (-.290, -.140, -.260), (-.230, -.175, -.230)], .0185, "rubber", .012)
    hose(p, [(-.262, .020, -.120), (-.320, .000, -.130), (-.355, -.060, -.180), (-.330, -.130, -.215), (-.270, -.180, -.195)], .0105, "cable", 0)
    # fixed front frame
    ring(p, X1 - .004, .094, .034, "gun", ax, 44, .030)
    ring(p, X1 + .012, .099, .012, "brass", ax, 44, .060)
    p.tube([(.215, .0, -.212), (.275, .0, -.236), (.520, .0, -.232), (.570, .010, -.216)], .0095, "steel", 12)
    p.tube([(.215, .024, -.208), (.275, .024, -.230), (.480, .024, -.226), (.535, .022, -.212)], .0060, "chrome", 10)
    # barrels
    b = M.part("Barrels", (X1, 0, ax[1]), "Body", spin=1)
    b.lathe([(0, 0), (.024, 0), (.024, .300), (0, .300)], (X1, *ax), "x", "gun", 24)
    for i in range(4):
        a = math.radians(90 * i + 45)
        q = (.055 * math.cos(a), ax[1] + .055 * math.sin(a))
        b.lathe([(.0270, 0), (.0270, .060), (.0210, .066), (.0210, .250)], (X1, *q), "x", "steel", 26)
        coil(b, X1 + .070, X1 + .200, .0300, 9, q)
        b.lathe([(.0270, 0), (.0325, .003), (.0340, .012), (.0340, .086), (.0305, .092), (.0305, .104), (.0340, .108), (.0340, .124), (.0290, .130), (.0175, .127), (.0175, .070)], (X1 + .215, *q), "x", "chrome", 28)
        for j in range(3):
            for k in range(6):
                t = math.radians(60 * k + 30 * (j % 2))
                b.add(cyl(.0060, .003, .0004, 8), T(X1 + .236 + .018 * j, q[0] + .0338 * math.cos(t), q[1] + .0338 * math.sin(t)) @ R("x", math.degrees(t) - 90), "glass")
    for x, r_, w_ in ((.205, .072, .018), (.045, .070, .020)):
        P = [Point(.055 * math.cos(math.radians(90 * i + 45)), .055 * math.sin(math.radians(90 * i + 45))).buffer(.041, 12) for i in range(4)]
        g = unary_union(P + [Point(0, 0).buffer(.045)]).buffer(.006).buffer(-.006)
        rel(b, plane(fr(X1 + x, 0, ax[1])), g, w_, "gun", bv=.003, back=0, two=True, grit=.6, rivets=[(.062 * math.cos(math.radians(90 * i)), .062 * math.sin(math.radians(90 * i))) for i in range(4)], rr=.004)
    M.grit = .5
    M.palette, M.info_mud, M.dirt, M.chips, M.lift = PAL, 0, .55, .03, 0
    M.muzzles, M.fx, M.edge_reach = [("Barrels", (X1 + .33, 0, ax[1]))], {}, .0028
    return M


def build():
    return globals()[PIECE.lower()]()
