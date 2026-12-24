"""Small things of the lab: three combat serums, brood ichor, three subcores, the binder link and the resonant seed. Real sizes
(a serum is 13 cm long). Clear parts go in M.clear: {part name: "glass" | "fluid"}, see finish.py."""
import math
import random

from lab import AX, Matrix, R, T, Vector, arc_plate, box, curve, cyl, frame, kit, lathe, model, strand, tube

USED = {"carapace": dict(kit.PALETTE["carapace"], paint=1, tint=(140, 131, 113), rough=.40)}  # a shell that has been carried about


def clear(M, name, what):
    M.clear = getattr(M, "clear", {})
    M.clear[name] = what
    return M.part(name)


def ampoule(M, r, z0, z1, fill, wall=.0016, neck=.55, n=36):
    """A glass barrel from z0 to z1 with its liquid up to `fill` of it."""
    g, f = clear(M, "Glass", "glass"), clear(M, "Fluid", "fluid")
    h = z1 - z0
    g.add(lathe([(0, z0), (r * .8, z0), (r, z0 + r * .2), (r, z1 - r * .5), (r * (neck + .15), z1 - r * .08), (r * neck, z1)], n), None, "glass")
    ri, t = r - wall, z0 + wall + (h - wall) * fill
    f.add(lathe([(0, z0 + wall), (ri * .8, z0 + wall), (ri, z0 + wall + r * .2), (ri, t - .0006), (ri - .0007, t), (ri * .5, t - .0004), (0, t - .0005)], n), None, "glass")


def collar(p, r, z, h, mat="steel", grip=0, n=40):
    p.add(lathe([(r * .55, z), (r - .0008, z), (r, z + .0008), (r, z + h - .0008), (r - .0008, z + h), (r * .55, z + h), (r * .55, z)], n), None, mat)
    for k in range(grip):
        a = 2 * math.pi * k / grip
        p.add(box((.0012, r * 2 * math.pi / grip * .5, h * .74), .0003, 1), T((r + .0002) * math.cos(a), (r + .0002) * math.sin(a), z + h / 2) @ R("z", math.degrees(a)), mat)


def serum(kind):
    """One injector family, three outlines the eye can tell apart: juggernaut a fat ribbed barrel with a plunger handle,
    metalblood a slim one in a cage of steel bars, mind-numb a twin of small ampoules under a soft mouthpiece."""
    tints = {"Juggernaut": (84, 40, 34), "Metalblood": (92, 92, 90), "MindNumb": (64, 74, 78)}
    M = model(kind + "Serum", dirt=.95, chips=.10, palette={"soil": (44, 38, 32), "paint2": dict(scan="PaintedMetal004", tile=.12, tint=tints[kind], detail=.8, rough=.46, paint=1, bump=.00006),
                                                            "steel": dict(scan="Metal032", tile=.08, tint=(132, 128, 120), detail=.9, rough=.34, metal=1, bump=.00002),
                                                            "gun": dict(scan="Metal012", tile=.08, tint=(66, 64, 62), detail=.9, rough=.42, metal=1, bump=.00002),
                                                            "rubber": dict(scan="Rubber004", tile=.07, tint=(40, 38, 36), detail=.8, rough=.8, bump=.00005)})
    p = M.part("Body")
    if kind == "Juggernaut":
        r = .0165
        ampoule(M, r - .001, .030, .092, .86)
        for z in (.022, .088):
            collar(p, r + .0028, z, .011, "paint2", 0)
            for a in range(8):
                p.bolt(T(0, 0, z + .0055) @ R("z", 45 * a) @ T(r + .0028, 0, 0) @ AX["x"], .0013, .0012, washer=False)
        for a in range(4):  # bars with a heavy section
            p.add(box((.0045, .0065, .058), .0012, 2), R("z", 90 * a + 45) @ T(r + .0022, 0, .060), "gun")
            p.add(box((.0012, .0030, .040), .0004, 1), R("z", 90 * a + 45) @ T(r + .0048, 0, .060), "steel")
        p.add(lathe([(0, .008), (.007, .008), (.0085, .010), (.013, .017), (.0165, .022), (.0165, .024), (0, .024)], 32), None, "steel")
        p.add(lathe([(.0042, -.004), (.0052, -.003), (.0052, .009), (0, .009), (0, -.004), (.0042, -.004)], 20), None, "gun")
        p.add(lathe([(0, -.0005), (.0006, -.0005), (.0006, -.012), (.0001, -.016), (0, -.016)], 8), None, "chrome")
        for k in range(5):
            p.add(lathe([(.0052, .001 * k * 1.6), (.0062, .001 * k * 1.6 + .0004), (.0052, .001 * k * 1.6 + .0008)], 20), None, "gun")
        p.add(cyl(.0055, .028, .0006, 20), T(0, 0, .112), "chrome")
        p.add(lathe([(0, .099), (.0115, .099), (.0120, .1005), (.0085, .106), (0, .106)], 28), None, "steel")
        for y in (-1, 1):
            p.add(tube([(0, 0, .127), (0, y * .012, .1275), (0, y * .021, .1245), (0, y * .023, .121)], .0033, 12, 5), None, "rubber")
            p.add(lathe([(0, -.0008), (.0044, -.0008), (.0044, .002), (0, .003)], 14), T(0, y * .023, .121) @ R("x", 180), "steel")
        p.add(lathe([(0, .1225), (.0068, .1225), (.0074, .124), (.0074, .131), (.0055, .1325), (0, .1325)], 24), None, "gun")
    elif kind == "Metalblood":
        r = .0115
        ampoule(M, r, .026, .108, .92)
        collar(p, r + .003, .018, .010, "steel", 18)
        collar(p, r + .003, .104, .012, "steel", 18)
        for a in range(6):  # a cage of turned bars, like a drill's
            m = R("z", 60 * a)
            p.add(lathe([(0, .027), (.0014, .027), (.0014, .045), (.0021, .047), (.0021, .053), (.0014, .055), (.0014, .080), (.0021, .082), (.0021, .088), (.0014, .090), (.0014, .105), (0, .105)], 10), m @ T(r + .0022, 0, 0), "alloy")
        for z in (.050, .085):
            p.add(lathe([(r + .0005, z - .0022), (r + .0036, z - .0018), (r + .0036, z + .0018), (r + .0005, z + .0022), (r + .0005, z - .0022)], 40), None, "paint2")
        p.add(lathe([(0, .002), (.004, .002), (.005, .004), (.0052, .010), (.010, .016), (.0135, .018), (0, .018)], 30), None, "gun")
        for k in range(3):  # three short needles
            m = R("z", 120 * k) @ T(.0024, 0, 0)
            p.add(lathe([(0, .003), (.0005, .003), (.0005, -.009), (.0001, -.013), (0, -.013)], 7), m, "chrome")
        p.add(lathe([(0, .116), (.0125, .116), (.0135, .118), (.0125, .126), (.0085, .131), (0, .131)], 30), None, "paint2")
        p.add(box((.006, .021, .005), .0014, 2), T(0, 0, .1325), "steel")
        p.add(lathe([(.0030, -.0012), (.0044, -.0006), (.0044, .0006), (.0030, .0012), (.0030, -.0012)], 18), T(0, 0, .1385) @ AX["x"], "steel")
        p.add(box((.0008, .011, .017), .0002, 1), T(r + .0043, 0, .067), "brass")
    else:
        g, f = clear(M, "Glass", "glass"), clear(M, "Fluid", "fluid")
        for y in (-1, 1):
            m = T(0, y * .0098, 0)
            r = .0078
            g.add(lathe([(0, .030), (r * .7, .030), (r, .033), (r, .078), (r * .72, .083), (r * .5, .084)], 28), m, "glass")
            t = .076 if y > 0 else .070
            f.add(lathe([(0, .0312), (r * .6, .0312), (r - .0011, .034), (r - .0011, t), (r * .5, t - .0004), (0, t - .0005)], 28), m, "glass")
            p.add(lathe([(0, .082), (.0058, .082), (.0066, .084), (.0066, .093), (.0050, .096), (0, .096)], 20), m, "wax")
            p.add(lathe([(.0066, .0855), (.0072, .0862), (.0066, .0869)], 20), m, "steel")
        p.add(box((.021, .042, .012), .004, 3), T(0, 0, .025), "polymer")
        p.add(box((.0216, .034, .0030), .0009, 2), T(0, 0, .0285), "paint2")
        for x in (-1, 1):
            p.add(box((.0022, .013, .054), .0008, 2), T(x * .0098, 0, .056), "paint2")
            p.add(box((.0012, .0060, .034), .0004, 1), T(x * .0112, 0, .056), "polymer")
            for z in (.034, .078):
                p.bolt(T(x * .0110, 0, z) @ AX["x" if x > 0 else "-x"], .0014, .0010, washer=False)
        p.add(box((.019, .040, .0050), .0016, 2), T(0, 0, .0815), "paint2")
        p.add(strand([(0, 0, .021, .0095), (0, 0, .016, .0088), (.001, 0, .009, .0068), (.003, 0, .003, .0066), (.0045, 0, -.001, .0075)], 24, 5), None, "rubber")  # the mouthpiece
        for k in range(3):
            p.add(lathe([(.0090, .0205 - .0024 * k), (.0100, .0199 - .0024 * k), (.0090, .0193 - .0024 * k)], 24), None, "rubber")
        p.add(lathe([(0, 0), (.0042, 0), (.0042, .0026), (.0034, .0032), (0, .0032)], 20), T(0, 0, .0875), "steel")
        p.add(tube([(0, .010, .0945), (0, .007, .101), (0, 0, .1035), (0, -.007, .101), (0, -.010, .0945)], .0011, 8, 5), None, "steel")
    M.lift = {"Juggernaut": .0165, "Metalblood": .0135, "MindNumb": .0015}[kind]
    M.fluid = {"Juggernaut": ((104, 14, 10), .10), "Metalblood": ((108, 112, 118), .0), "MindNumb": ((70, 92, 98), .05)}[kind]
    M.metal_fluid = kind == "Metalblood"
    return M


def ichor():
    """Brood ichor: dark blood in a squat field jar, sealed with the brood's own resin, a drip of it down the side."""
    M = model("BroodIchor", dirt=.75, chips=.05, palette={"soil": (30, 22, 16), "steel": dict(scan="Metal032", tile=.10, tint=(118, 112, 102), detail=.9, rough=.42, metal=1, bump=.00002)})
    p = M.part("Body")
    g, f = clear(M, "Glass", "glass"), clear(M, "Fluid", "fluid")
    r = .042
    prof = [(0, .012), (r * .86, .012), (r * .97, .016), (r, .024), (r, .078), (r * .95, .088), (r * .74, .098), (r * .68, .101), (r * .68, .108)]
    g.add(lathe(prof, 48), None, "glass")
    for z in (.034, .070):  # moulded rings
        g.add(lathe([(r, z - .0025), (r + .0016, z), (r, z + .0025)], 48), None, "glass")
    ri = r - .0032
    f.add(lathe([(0, .0152), (ri * .86, .0152), (ri * .98, .020), (ri, .026), (ri, .0745), (ri - .001, .0755), (0, .0748)], 44), None, "glass")
    p.add(lathe([(0, 0), (r * .95, 0), (r + .003, .003), (r + .003, .014), (r + .001, .017), (r * .9, .0135), (0, .0118)], 44), None, "rubber")
    for k in range(16):
        p.add(box((.0024, .008, .009), .0006, 1), R("z", 22.5 * k) @ T(r + .0034, 0, .008), "rubber")
    # a wire bail over a steel lid, and resin run over it all
    p.add(lathe([(0, .108), (r * .78, .108), (r * .82, .110), (r * .82, .117), (r * .76, .120), (r * .5, .1215), (0, .1215)], 44), None, "steel")
    for y in (-1, 1):
        p.add(tube([(0, y * r * .74, .1035), (.003, y * r * .92, .108), (.004, y * r * .90, .118), (.002, y * r * .5, .1265), (0, 0, .1285)], .0014, 8, 6), None, "steel")
        p.add(cyl(.0034, .004, .0006, 14), T(0, y * r * .76, .1035) @ AX["y"], "steel")
    p.add(lathe([(r * .70, .100), (r * .75, .1012), (r * .75, .1042), (r * .70, .1055)], 40), None, "steel")
    p.add(tube([(.010, -r * .78, .104), (.014, -r * 1.04, .108), (.013, -r * 1.06, .117), (.009, -r * .7, .1235)], .0024, 8, 5), None, "steel")
    q = random.Random(4)
    seal = []
    for k in range(40):
        a = 2 * math.pi * k / 40
        seal.append((r * .80 * math.cos(a), r * .80 * math.sin(a), .1135 + .0012 * math.sin(3 * a), .0046 + .0011 * math.sin(5 * a + 1)))
    p.add(strand(seal + [seal[0]], 9, 1), None, "wax")
    for k in range(9):
        a = 2 * math.pi * (k + q.uniform(-.3, .3)) / 9
        L = q.uniform(.006, .034)
        u = Vector((math.cos(a), math.sin(a), 0))
        rr = lambda z: r * .83 if z > .104 else r * .74 if z > .099 else r * .97 if z > .088 else r + .0005
        z0 = .112
        p.add(strand([(*(u * rr(z0) + Vector((0, 0, z0))), .0036), (*(u * rr(z0 - L * .5) + Vector((0, 0, z0 - L * .5))), .0024), (*(u * rr(z0 - L * .9) + Vector((0, 0, z0 - L * .9))), .0025), (*(u * rr(z0 - L) + Vector((0, 0, z0 - L))), .0010)], 8, 4), None, "wax")
    p.add(arc_plate(r + .0022, r + .0022, .030, -34, 34, .0008, 0, 1, 1, 14, 4), T(0, 0, .052) @ R("z", -8), "linen")  # a strip of tape for a label
    M.fluid = ((30, 8, 12), 0.0)
    return M


def subcore(level):
    """A machine's mind: basic a fist of scavenged boards in a welded cage, standard a turned casing with fins, high a dark
    faceted shell standing open round a lit kernel."""
    M = model("Subcore" + ("Basic", "Standard", "High")[level], dirt=(.95, .9, .7)[level], chips=(.08, .06, .0)[level], palette=dict(USED))
    p, g = M.part("Body"), random.Random(level + 2)
    if level == 0:
        r, c = .062, Vector((0, 0, .074))
        for k in range(6):
            p.add(tube([c + Matrix.Rotation(math.radians(60 * k), 3, "Z") @ Vector((r * math.sin(a), 0, r * math.cos(a))) for a in (.25, .8, 1.35, 1.8, 2.35, 2.9)], .0036, 8, 5), None, "steel")
        for z, k in ((.0, 1.0), (.034, .82), (-.034, .82)):
            p.add(lathe([(r * k - .0024, z - .004), (r * k + .0030, z - .004), (r * k + .0030, z + .004), (r * k - .0024, z + .004), (r * k - .0024, z - .004)], 36), T(*c), "frame")
        for s in (-1, 1):
            p.add(lathe([(0, 0), (r * .42, 0), (r * .42, .005), (r * .3, .010), (0, .010)], 28), T(c.x, c.y, c.z + s * r * .96) @ (Matrix() if s > 0 else R("x", 180)), "gun")
        for k in range(7):  # boards at all angles, with parts on them
            m = T(*c) @ R("z", 52 * k) @ R("y", g.uniform(-25, 25)) @ T(g.uniform(-.014, .014), 0, (k - 3) * .0125)
            w = .072 * math.sqrt(max(.2, 1 - ((k - 3) / 4.2) ** 2))
            p.add(box((w, w * .8, .0018), .0004, 1), m, "polymer")
            for _ in range(9):
                q = Vector((g.uniform(-.4, .4) * w, g.uniform(-.32, .32) * w, 0))
                if g.random() < .6:
                    p.add(box((g.uniform(.005, .012), g.uniform(.004, .009), .004), .0005, 1), m @ T(q.x, q.y, .0026), g.choice(("gun", "polymer", "brass")))
                else:
                    p.add(cyl(.0028, .008, .0004, 10), m @ T(q.x, q.y, .005), g.choice(("alloy", "brass")))
        p.add(lathe([(0, -.012), (.010, -.010), (.013, 0), (.010, .010), (0, .012)], 20), T(*c), "core")
        for k in range(16):
            a = [c + Vector([g.uniform(-.7, .7) * r * .8 for _ in range(3)]) for _ in range(4)]
            p.add(tube(a, g.choice((.0009, .0013, .0018)), 6, 5), None, g.choice(("cable", "cable", "brass", "sinew")))
        for k in range(3):
            p.add(strand([(*(R("z", 120 * k) @ Vector((r * .5, 0, .020))), .0052), (*(R("z", 120 * k) @ Vector((r * .85, 0, .012))), .0048), (*(R("z", 120 * k) @ Vector((r * .95, 0, .003))), .0062)], 10, 4), None, "rubber")
    elif level == 1:
        p.add(lathe([(0, 0), (.046, 0), (.050, .003), (.050, .016), (.044, .021), (.044, .028), (.055, .034), (.058, .040), (.058, .048), (.052, .052), (.052, .088), (.058, .092), (.058, .100), (.055, .106), (.044, .112), (.044, .119), (.036, .126), (0, .126)], 56), None, "carapace")
        for k in range(9):
            z = .0545 + .0040 * k
            p.add(lathe([(.050, z - .0010), (.0585, z - .0007), (.0585, z + .0007), (.050, z + .0010), (.050, z - .0010)], 48), None, "alloy")
        for k in range(4):
            m = R("z", 90 * k + 45)
            p.add(box((.012, .017, .062), .003, 2), m @ T(.058, 0, .070), "gun")
            p.add(box((.003, .008, .034), .001, 1), m @ T(.0645, 0, .070), "core")
            for z in (.045, .095):
                p.bolt(m @ T(.0642, 0, z) @ AX["x"], .0030, .0026, washer=False)
        for k in range(12):
            p.bolt(R("z", 30 * k) @ T(.0505, 0, .0355) @ R("y", 30), .0021, .003, washer=False)
        p.add(lathe([(0, .126), (.021, .126), (.024, .128), (.024, .134), (.019, .137), (.014, .134), (0, .134)], 32), None, "gun")
        for k in range(7):
            a = 2 * math.pi * k / 6
            q = (.0082 * math.cos(a), .0082 * math.sin(a)) if k < 6 else (0, 0)
            p.add(cyl(.0014, .008, .0003, 8), T(*q, .137), "brass")
        for y in (-1, 1):
            p.add(tube([(0, y * .046, .112), (0, y * .055, .122), (0, y * .046, .139), (0, y * .020, .149), (0, 0, .151)], .0042, 12, 6), None, "steel")
        p.add(tube([(0, -.017, .1500), (0, .017, .1500)], .0068, 14, 4), None, "rubber")
    else:
        c = Vector((0, 0, .098))
        p.add(lathe([(0, -.033), (.012, -.026), (.021, -.010), (.021, .010), (.012, .026), (0, .033)], 6), T(*c), "core", smooth=False)
        for k in range(3):
            p.add(lathe([(.027, -.0016), (.0305, -.0013), (.0305, .0013), (.027, .0016), (.027, -.0016)], 48), T(*c) @ R("z", 60 * k) @ R("x", 38 + 30 * k), "brass")
        for j, (el, n) in enumerate(((50, 5), (4, 7), (-42, 6))):  # shards of shell, held apart by nothing you can see
            for k in range(n):
                m = T(*c) @ R("z", 360 / n * k + 19 * j) @ R("y", -el)
                o = .046 + g.uniform(0, .006)
                w = .92 * 2 * math.pi * .05 * math.cos(math.radians(el)) / n
                p.add(box((.0085, w, .036), .0032, 2, (1, .72)), m @ T(o, 0, 0) @ R("x", g.uniform(-7, 7)), "carapace" if (k + j) % 3 else "gun")
                p.add(box((.0014, w * .45, .0022), .0004, 1), m @ T(o + .0044, 0, .004), "core")
                p.add(tube([m @ Vector((o - .004, 0, 0)), m @ Vector((.036, 0, .004)), m @ Vector((.029, 0, 0))], .0013, 6, 4), None, "brass")
        p.add(lathe([(0, 0), (.040, 0), (.044, .003), (.044, .010), (.030, .017), (.018, .020), (.014, .030), (.014, .046), (0, .046)], 40), None, "gun")
        p.add(lathe([(.044, .004), (.0462, .005), (.0462, .008), (.044, .009)], 40), None, "brass")
        for k in range(3):
            p.add(tube([R("z", 120 * k) @ Vector(v) for v in ((.026, 0, .016), (.036, 0, .036), (.028, 0, .052), (.024, 0, .066))], .0030, 8, 5), None, "steel")
    return M


def binder_link():
    """What makes a person a binder: a spine of small ceramic segments with hooked legs and a comb of hair-fine needles, resting
    on its opened carrier."""
    M = model("BinderLink", dirt=.8, chips=.04, palette=dict(USED))
    p, g = M.part("Body"), random.Random(6)
    pts = [(-.105, 0, .040), (-.07, 0, .053), (-.02, 0, .060), (.03, 0, .057), (.075, 0, .047), (.108, 0, .040)]
    line = curve(pts, 3)
    n = len(line)
    for i, c in enumerate(line):
        d = Vector(line[min(i + 1, n - 1)]) - Vector(line[max(i - 1, 0)])
        m = frame(c, d, (0, 0, 1))
        w = .55 + .45 * math.sin(math.pi * (i + 1.5) / (n + 2))
        p.add(arc_plate(.0125 * w, .0185 * w, .0135, -100, 100, .0022, .10, 1, i, 16, 6, crest=.0028), m, "carapace")
        p.add(lathe([(0, -.0055), (.0095 * w, -.0055), (.0105 * w, 0), (.0095 * w, .0055), (0, .0055)], 16), m, "gun")
        if 0 < i < n - 1:
            for y in (-1, 1):
                a = Vector(c)
                k = [a + Vector((0, y * .013 * w, -.002)), a + Vector((.003, y * .031 * w, .006)), a + Vector((.004, y * .043 * w, -.006)), a + Vector((.001, y * .036 * w, -.024))]
                p.add(strand([(*k[0], .0024), (*k[1], .0021), (*k[2], .0016), (*k[3], .0003)], 8, 4), None, "steel")
            for u in range(3):
                q = Vector(c) + Vector((g.uniform(-.004, .004), g.uniform(-.006, .006), -.008))
                p.add(strand([(*q, .0006), (*(q + Vector((0, 0, -.007))), .0004), (*(q + Vector((.001, 0, -.013))), .0001)], 5, 2), None, "chrome")
    for i in (4, 7, 10):
        m = frame(line[i], Vector(line[i + 1]) - Vector(line[i - 1]), (0, 0, 1))
        p.add(lathe([(0, 0), (.0046, 0), (.0046, .0012), (.0034, .0018), (0, .0022)], 18), m @ T(.0148, 0, 0) @ AX["x"], "core")
    p.add(tube([line[0][:3], (-.122, .004, .036), (-.134, .016, .028), (-.128, .032, .024)], .0032, 9, 6, .004), None, "cable")
    p.add(lathe([(0, 0), (.0048, 0), (.0048, .010), (.0036, .012), (0, .012)], 14), T(-.128, .032, .024) @ R("x", -80), "steel")
    # its carrier: a shallow tray lined with rubber
    p.add(box((.285, .125, .016), .005, 3), T(0, 0, .008), "gun")
    p.add(box((.262, .102, .006), .003, 2), T(0, 0, .0165), "rubber")
    for x in (-.085, 0, .085):
        for y in (-1, 1):
            p.add(box((.012, .010, .020), .003, 2, (.7, .7)), T(x, y * .030, .026), "rubber")
    for x in (-1, 1):
        for y in (-1, 1):
            p.bolt(T(x * .134, y * .054, .016), .0036, .003)
            p.add(box((.030, .022, .019), .004, 2), T(x * .130, y * .052, .0095), "paint2")
            p.bolt(T(x * .134, y * .054, .0195), .0036, .003)
        p.add(box((.010, .050, .010), .003, 2), T(x * .147, 0, .010), "steel")
    return M


def resonant_seed():
    """The resonant seed: a husk of dark, almost woody petals opened round a clear kernel with a light deep in it, its roots
    gripping a cradle of brass. Grown or made, nobody can tell."""
    M = model("ResonantSeed", dirt=.3, chips=-.2, palette={"wax": dict(scan="Bark014", tile=.11, tint=(70, 54, 46), detail=1.2, rough=.46, bump=.0012)})
    p, g = M.part("Body"), random.Random(12)
    c = Vector((0, 0, .120))
    for j, (n, tilt, L, w) in enumerate(((5, 20, .118, .038), (6, 40, .100, .036), (7, 68, .076, .032))):
        for k in range(n):
            a = 360 / n * k + 23 * j + g.uniform(-5, 5)
            m = T(c.x, c.y, c.z - .050) @ R("z", a) @ R("y", tilt + g.uniform(-4, 4))
            L1 = L * g.uniform(.92, 1.08)
            m2 = m @ T(.020, 0, L1 * .5)
            p.add(arc_plate(.020, w, L1, -62, 62, .0032, .32, 1, k + 10 * j, 12, 12, crest=.0030, taper=-.75), m2, "wax")
            p.add(strand([(*(m @ Vector((.022, 0, .006))), .0020), (*(m @ Vector((.0415, 0, L1 * .5))), .0017), (*(m @ Vector((.034, 0, L1 * .96))), .0006)], 7, 5), None, "sinew")
    gl, f = clear(M, "Glass", "glass"), clear(M, "Fluid", "fluid")
    gl.add(lathe([(0, -.040), (.014, -.036), (.027, -.016), (.029, .006), (.021, .032), (.009, .049), (0, .054)], 9), T(*c), "glass", smooth=False)
    f.add(lathe([(0, -.026), (.010, -.020), (.0165, 0), (.010, .022), (0, .034)], 20), T(*c), "glass")
    for k in range(9):
        a = 40 * k
        q = [R("z", a) @ Vector(v) for v in ((.012, 0, .070), (.030, .004, .052), (.040 + g.uniform(0, .008), .010, .030), (.036, .018, .010), (.052 + g.uniform(0, .012), .022, .0035))]
        p.add(strand([(*v, r) for v, r in zip(q, (.0052, .0044, .0034, .0026, .0008))], 8, 5), None, "wax")
    p.add(lathe([(.040, 0), (.056, 0), (.060, .003), (.060, .010), (.054, .014), (.044, .012), (.040, .006), (.040, 0)], 48), None, "brass")
    for k in range(6):
        p.add(tube([R("z", 60 * k + 10) @ Vector(v) for v in ((.055, 0, .010), (.060, 0, .032), (.047, 0, .054), (.030, 0, .066))], .0026, 9, 6), None, "brass")
        p.bolt(R("z", 60 * k + 40) @ T(.056, 0, .0125), .0030, .003, "brass")
    M.fluid = ((120, 96, 190), 1.0)
    return M
