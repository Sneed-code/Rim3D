"""Machine_Sweeper: a knee-high vacuum on six short legs: a low armoured shell, two spinning brushes and a roller at a wide mouth,
and a dust drum on its back fed by a fat ribbed hose. 0.45 m tall, 45 kg."""
import math
import random
import bmesh
from kit import AX, R, T, box, cut, cyl, lathe, loft, moved, prism, tube
from family import (aim, antenna, chassis, eye, guts, hoses, joint, lens, limb, mirror, on_shell, piston, plate_on, shell_bolts, shell_plate,
                    super_surface, vent)

HULL = [(-.235, .105, .125, .225), (-.19, .150, .105, .265), (-.04, .185, .095, .300), (.10, .180, .100, .290), (.18, .150, .115, .245), (.215, .110, .130, .215)]


def bristles(seed, rows):
    """Tufts of flat bristles: rows of (root, tip, width direction); each tuft a few bent blades."""
    g = random.Random(seed)
    bm = bmesh.new()
    for a, b, w in rows:
        for k in range(4):
            o = w * (.010 * (k - 1.5) / 1.5)
            e = b + o * 1.9 + (b - a).cross(w) * g.uniform(-.12, .12) / max(w.length, 1e-6)
            r = w * .0019
            mid = (a + o).lerp(e, .55) + (b - a).cross(w).normalized() * g.uniform(-.002, .002)
            v = [bm.verts.new(q) for q in (a + o - r, a + o + r, mid + r * .9, mid - r * .9, e + r * .4, e - r * .4)]
            bm.faces.new((v[0], v[1], v[2], v[3]))
            bm.faces.new((v[3], v[2], v[4], v[5]))
            v = [bm.verts.new(q.co) for q in v]  # the other side
            bm.faces.new((v[3], v[2], v[1], v[0]))
            bm.faces.new((v[5], v[4], v[2], v[3]))
    return bm


def build():
    from mathutils import Vector as V
    M = chassis("Machine_Sweeper", {"paint2": dict(scan="PaintedMetal004", tile=0.4, tint=(62, 78, 80), detail=0.8, rough=0.50, rvar=0.7, paint=1, bump=0.00012)}, mud=0.10, chips=0.03, dirt=1.1)
    f = super_surface(HULL, 2.7)
    t = M.part("Hips", (0, 0, .19))
    t.add(loft([(x, w - .016, lo + .012, hi - .016) for x, w, lo, hi in HULL], n=30, power=2.7, sub=2), None, "frame")
    for i, (x0, x1, a0, a1) in enumerate(((-.02, .14, 48, 132), (-.16, .12, 4, 42), (-.16, .12, 138, 176))):
        guts(t, f, x0, x1, a0, a1, 71 + i, 13, -.014, wires=4)
    for x in (-.172, -.020, .148):
        t.add(shell_plate(f, x - .006, x + .006, -178, 178, -.004, .012, .002, 1, 32), None, "gun")
    # skirt: a steel belt with the leg sockets, and a rubber bumper round it
    t.add(shell_plate(f, -.205, .190, -26, 0, .006, .010, .003, 10, 3), None, "paint2", sym=True)
    ring = [(x, s * (w + .012), .172) for s, xs in ((1, 1), (-1, -1)) for x, w in [(h[0], h[1]) for h in HULL][::xs]]
    t.add(tube(ring + [ring[0]], .0095, 8, 4), None, "rubber")
    # shell plates
    hd_ = M.part("Shed_Hood", (.06, 0, .30), "Hips", shed=.62)
    hd_.add(shell_plate(f, -.010, .142, 44, 136, .008, .012, .004, 7, 16, .12), None, "armour")
    shell_bolts(hd_, f, [(x, a) for x in (.008, .124) for a in (56, 124)], .008, .005)
    for n, s in (("Shed_SideL", 1), ("Shed_SideR", -1)):
        a = lambda d: 90 - s * (90 - d)
        p = M.part(n, (0, s * .17, .22), "Hips", shed=.75 if s > 0 else .4)
        p.add(shell_plate(f, -.166, -.024, a(3), a(41), .008, .012, .004, 6, 8, .10), None, "armour")
        p.add(shell_plate(f, -.010, .142, a(3), a(41), .008, .012, .004, 6, 8, .10), None, "armour")
        shell_bolts(p, f, [(x, a(d)) for x in (-.152, -.038, .004, .128) for d in (9, 35)], .008, .0045)
        for k in range(5):
            p.add(shell_plate(f, -.122 + k * .011, -.116 + k * .011, a(12), a(31), .010, .006, .001, 1, 4), None, "gun")
    t.add(shell_plate(f, .155, .208, 16, 164, .006, .012, .004, 3, 18, .06), None, "armour")
    shell_bolts(t, f, [(.182, a) for a in (28, 70, 110, 152)], .006, .0045)

    tl = M.part("Shed_Tail", (-.20, 0, .20), "Hips", shed=.5)
    tl.add(shell_plate(f, -.226, -.180, 22, 158, .007, .012, .004, 4, 18, .10), None, "armour")
    shell_bolts(tl, f, [(-.202, a) for a in (32, 66, 114, 148)], .007, .0045)
    for s in (-1, 1):
        t.add(box((.008, .030, .012), .002, 1), T(-.243, s * .062, .178), "gun")
        t.add(box((.004, .024, .007), .001, 1), T(-.247, s * .062, .178), "rubber")
    vent(t, T(-.236, 0, .160) @ R("y", -90), .040, .070)

    # ---- dust drum across the back, its clamps, cap and window, the hose round to the mouth ----
    dx, dz = -.120, .315
    d = M.part("Drum", (dx, 0, dz), "Hips")
    prof = [(0, -.128), (.050, -.128), (.066, -.122), (.074, -.110)]
    for k in range(9):
        y = -.100 + k * .0225
        prof += [(.074, y), (.080, y + .004), (.080, y + .012), (.074, y + .016)]
    prof += [(.074, .110), (.066, .122), (.050, .128), (0, .128)]
    d.lathe(prof, (dx, 0, dz), "y", "paint2", 36)
    for y in (-.062, .062):
        t.add(cut(box((.17, .020, .085), .005, 2), [moved(cyl(.081, .1, 0, 32), T(0, 0, .042) @ AX["y"])]), T(dx, y, dz - .042), "gun")
        t.lathe([(.0815, -.010), (.0850, -.009), (.0850, .009), (.0815, .010), (.0815, -.010)], (dx, y, dz), "y", "steel", 36)
        t.add(box((.018, .024, .030), .003, 2), T(dx - .088, y, dz + .004), "steel")
        t.add(tube([(dx - .098, y - .008, dz - .012), (dx - .104, y - .008, dz + .022), (dx - .104, y + .008, dz + .022), (dx - .098, y + .008, dz - .012)], .0025, 6, 3), None, "steel")
    d.lathe([(0, .126), (.044, .126), (.048, .130), (.048, .140), (.042, .144), (0, .144)], (dx, 0, dz), "y", "gun", 28)
    for k in range(3):
        d.add(box((.080, .008, .010), .002, 1), T(dx, .147, dz) @ R("y", 60 * k), "gun")
    m = T(dx, 0, dz) @ R("y", 38)
    d.add(cut(box((.036, .070, .014), .004, 2), [box((.020, .052, .05), .004, 2)]), m @ T(0, 0, .080), "gun")
    d.add(box((.022, .054, .006), .001, 1), m @ T(0, 0, .0815), "glass")
    d.lathe([(.024, -.150), (.030, -.150), (.030, -.120), (.024, -.120)], (dx, 0, dz), "y", "steel", 24)
    ho = [(dx, -.140, dz), (dx + .010, -.185, dz + .004), (dx + .065, -.212, dz - .020), (.045, -.216, .255), (.140, -.200, .190), (.195, -.165, .130), (.215, -.120, .100)]
    t.add(tube(ho, .022, 12, 5, .010), None, "rubber")
    for a, b in ((ho[0], ho[1]), (ho[-1], ho[-2])):
        t.add(lathe([(.0225, -.004), (.027, -.004), (.027, .018), (.0225, .020)], 22), aim(a, b)[0], "steel")
    t.add(lathe([(.0235, -.005), (.027, -.004), (.027, .004), (.0235, .005), (.0235, -.005)], 20), aim(ho[3], ho[4])[0], "steel")
    t.add(prism([(.03, .235), (.06, .235), (.055, .275), (.035, .275)], .05, .003), T(0, -.190, 0), "gun")

    # ---- mouth: a steel hood over the roller, rubber lips, guide wheels. It rides on the floor on two hinged arms ----
    mo = M.part("Mouth", (.170, 0, .120), "Hips", ride=[(x, y * s, 0) for s in (-1, 1) for x, y in ((.30, .15), (.18, .15), (.335, .245), (.17, .25), (.25, .31))])
    for s in (-1, 1):
        t.add(prism([(.120, .128), (.120, .152), (.178, .134), (.186, .120), (.176, .108)], .016, .003, 2), T(0, s * .118, 0), "steel")
        mo.lathe([(0, -.016), (.013, -.016), (.016, -.012), (.016, .012), (.013, .016), (0, .016)], (.176, s * .118, .121), "y", "gun", 18)
    mo.add(prism([(.165, .055), (.175, .125), (.215, .150), (.268, .140), (.300, .095), (.306, .050), (.296, .046), (.286, .090), (.258, .128), (.215, .138), (.186, .118), (.177, .055)], .300, .003, 2), None, "armour")
    for s in (-1, 1):
        mo.add(prism([(.165, .038), (.175, .125), (.215, .152), (.268, .142), (.302, .095), (.308, .046), (.285, .034)], .010, .003, 2), T(0, s * .155, 0), "paint2")
        mo.lathe([(0, -.006), (.020, -.006), (.020, .004), (.014, .008), (0, .008)], (.235, s * .162, .066), "y" if s > 0 else "-y", "steel", 20)
        for k in range(4):
            a = math.tau * k / 4 + .4
            mo.bolt(T(.235 + .028 * math.cos(a), s * .161, .066 + .028 * math.sin(a)) @ AX["y" if s > 0 else "-y"], .0035, .004)
    mo.add(box((.005, .296, .034), .001, 1), T(.303, 0, .034) @ R("y", -8), "rubber")
    for k in range(17):
        mo.add(box((.007, .0015, .026), 0), T(.3045, -.136 + k * .017, .030) @ R("y", -8), "rubber")
    mo.add(box((.006, .290, .038), .001, 1), T(.170, 0, .034) @ R("y", 12), "rubber")
    for y in (-.11, -.04, .04, .11):
        mo.bolt(T(.284, y, .122) @ R("y", 52), .0045, .004)
    mo.cyl(.006, .30, (.300, 0, .108), "y", "steel", .001, 12)
    ro = M.part("Roller", (.235, 0, .066), "Mouth")
    ro.lathe([(0, -.146), (.026, -.146), (.026, .146), (0, .146)], (.235, 0, .066), "y", "gun", 20)
    rows = []
    c = V((.235, 0, .066))
    for h in range(6):
        for j in range(22):
            y = -.138 + j * .0131
            a = math.tau * h / 6 + 2.0 * abs(y) / .138
            o = V((math.cos(a), 0, math.sin(a)))
            rows.append((c + V((0, y, 0)) + o * .024, c + V((0, y, 0)) + o * .061, V((0, 1, 0)) * .8))
    ro.add(bristles(5, rows), None, "bristle")

    # ---- side brushes on sprung arms ----
    bx, by = .245, .222
    a = M.part("BrushArmL", (.150, .150, .115), "Mouth")
    limb(a, (.150, .150, .112), (bx - .012, by - .008, .098), .030, .024, .024, .020, "paint2", b_=.003)
    a.lathe([(0, .060), (.024, .060), (.030, .066), (.030, .100), (.024, .108), (.018, .112), (.018, .122), (0, .122)], (bx, by, 0), "z", "gun", 24)
    a.lathe([(0, .121), (.010, .121), (.010, .126), (0, .127)], (bx, by, 0), "z", "steel", 14)
    hoses(a, [(.13, .155, .150), (.17, .185, .150), (.215, .205, .135), (.238, .215, .118)], .0045, 1)
    b = M.part("BrushL", (bx, by, .05), "BrushArmL")
    b.lathe([(0, .038), (.030, .038), (.040, .044), (.040, .052), (.030, .060), (0, .060)], (bx, by, 0), "z", "castiron", 26)
    b.bolt(T(bx, by, .038) @ R("x", 180), .008, .006)
    rows = []
    c = V((bx, by, .046))
    for j in range(30):
        a_ = math.tau * j / 30
        o = V((math.cos(a_), math.sin(a_), 0))
        s_ = V((-o.y, o.x, 0))
        rows.append((c + o * .034, c + o * (.098 if j % 2 else .088) + V((0, 0, -.0435)) + s_ * .018, s_ * .8))
    b.add(bristles(9, rows), None, "bristle")

    # ---- sensor head ----
    hh = M.part("Head", (.085, 0, .295), "Hips")
    hh.lathe([(0, .285), (.050, .285), (.054, .292), (.054, .300), (.046, .304), (.046, .318), (0, .318)], (.085, 0, 0), "z", "gun", 30)
    hh.add(prism([(.035, .312), (.125, .310), (.140, .325), (.136, .350), (.110, .364), (.050, .360), (.030, .340)], .078, .006, 3), None, "frame")
    hh.add(prism([(.028, .344), (.050, .366), (.112, .371), (.150, .352), (.146, .345), (.110, .360), (.052, .356), (.034, .338)], .094, .004, 2), None, "armour")
    for s in (-1, 1):
        hh.add(prism([(.040, .316), (.122, .314), (.132, .326), (.130, .346), (.108, .357), (.050, .353), (.038, .340)], .008, .003, 1), T(0, s * .042, 0), "armour")
        hh.bolt(T(.085, s * .047, .335) @ AX["y" if s > 0 else "-y"], .005, .004)
    eye(hh, T(.138, .010, .334) @ R("y", 90), .0185)
    lens(hh, T(.138, -.029, .333) @ R("y", 90), .007, "lamp")
    antenna(M, "Antenna", (-.030, .100, .272), "Hips", .20, .003)
    M.seams += [("Shed_Hood", 1, 0), ("Drum", 1, 0)]
    M.seam, M.rivets, M.under = .0010, 0, ["Hips"]
    M.decals += [("S-02", "Shed_SideL", (.066, .168, .225), "y", .022)]

    # ---- six short legs, one design ----
    M.legs, M.leg_at = {}, {}
    for i, (hx, sw) in enumerate(((.075, .050), (-.030, .0), (-.135, -.060)), 1):
        hp, kn, an = (hx, .168, .165), (hx + sw * .55, .262, .232), (hx + sw, .300, .030)
        if i == 1:
            u = M.part("Thigh1L", hp, "Hips")
            u.lathe([(0, -.03), (.024, -.03), (.028, -.024), (.028, .024), (.024, .03), (0, .03)], hp, "x", "gun", 22)
            limb(u, (hp[0], hp[1] + .014, hp[2] + .010), (kn[0], kn[1] - .010, kn[2] - .008), .034, .028, .040, .032, "frame", b_=.004)
            u.lathe([(0, -.022), (.017, -.022), (.021, -.017), (.021, .017), (.017, .022), (0, .022)], kn, "x", "gun", 20)
            for s in (-1, 1):
                u.bolt(T(kn[0] + s * .023, kn[1], kn[2]) @ AX["x" if s > 0 else "-x"], .006, .005)
            u.add(prism([(-.020, .012), (.020, .012), (.017, .092), (-.017, .092)], .008, .003, 2), aim(hp, kn)[0] @ T(0, 0, 0) @ R("z", 0) @ T(-.026, 0, 0) @ R("z", 90), "armour")
            s_ = M.part("Shin1L", kn, "Thigh1L")
            limb(s_, (kn[0], kn[1] + .004, kn[2] - .012), an, .028, .018, .034, .020, "frame", b_=.003)
            plate_on(s_, kn, an, .036, (0, 1, .15), .017, .006, .10, .72, .006, "armour", wrap=.005)
            piston(M, "Pist_Knee1L_1", "Thigh1L", (hp[0] + sw * .15, .184, .146), "Shin1L", (kn[0] + sw * .12, .272, .205), .006)
            ft = M.part("Foot1L", an, "Shin1L")
            ft.lathe([(0, .034), (.011, .034), (.014, .028), (.014, .018), (.020, .012), (.022, .004), (.018, 0), (0, 0)], (an[0], an[1], 0), "z", "rubber", 18)
        else:
            # the same leg further back, turned about its hip so the six splay like an insect's
            leg_copy(M, i, "L", T(hx, .168, 0) @ R("z", (0, 0, 14, 30)[i]) @ T(-.075, -.168, 0))
    M.like("BrushArmR", "BrushArmL", MIR(), (.150, -.150, .115), "Mouth")
    M.like("BrushR", "BrushL", MIR(), (bx, -by, .05), "BrushArmR")
    for i in (1, 2, 3):
        leg_copy(M, i, "R", MIR() @ M.leg_at.get(i, T(0, 0, 0)))
        for s in "LR":
            p = M.parts[f"Foot{i}{s}"].pivot
            M.legs[f"{i}{s}"] = dict(bones=(f"Thigh{i}{s}", f"Shin{i}{s}", f"Foot{i}{s}"), toe=(p.x, p.y, 0), heel=(p.x, p.y, 0))
            M.part(f"Foot_{i}{s}", (p.x, p.y, 0), f"Foot{i}{s}")
    M.arms = {}
    M.spins = {"Roller": "y", "BrushL": "z", "BrushR": "z"}
    for n, at, p in (("Fx_Eye", (.16, .01, .333), "Head"), ("Fx_Core", (0, 0, .2), "Hips"), ("Fx_Dust_L", (bx, by, .02), "Mouth"), ("Fx_Dust_R", (bx, -by, .02), "Mouth"), ("Fx_Spark_1", (.07, .15, .24), "Hips"), ("Fx_Spark_2", (-.09, -.16, .22), "Hips"),
                     ("Fx_Spark_3", (.06, 0, .30), "Hips"), ("Fx_Smoke_1", (-.02, 0, .30), "Hips"), ("Fx_Smoke_2", (-.12, .1, .38), "Drum"), ("Fx_Fire_1", (-.12, 0, .38), "Drum"), ("Fx_Leak_1", (.1, -.2, .2), "Hips")):
        M.part(n, at, p)
    M.mass = 45
    M.footprint = ("Hips", "Mouth", "Thigh1L", "Thigh2L", "Thigh3L", "Thigh1R", "Thigh2R", "Thigh3R", "BrushArmL", "BrushArmR", "Shed_SideL", "Shed_SideR")
    M.solid = {"torso": ["Hips", "Shed_SideL", "Shed_SideR"], "back": ["Drum"], "head": ["Head"], "leg": ["Thigh2L", "Shin2L"], "foot": ["Foot2L"], "mouth": ["Mouth"], "brush": ["BrushL"]}
    return M


def MIR():
    from kit import MIRROR
    return MIRROR.copy()


def leg_copy(M, i, side, m):
    """Leg i on a side: the first left leg moved by m."""
    from mathutils import Vector
    if side == "L":
        M.leg_at[i] = m
    at = lambda v: tuple(m @ Vector(v))
    for n, up in (("Thigh", "Hips"), ("Shin", f"Thigh{i}{side}"), ("Foot", f"Shin{i}{side}")):
        M.like(f"{n}{i}{side}", n + "1L", m, at(M.parts[n + "1L"].pivot), up)
    for q, up in (("Cyl", "Thigh"), ("Rod", "Shin")):
        o = M.parts[f"Pist_Knee1L_1_{q}"]
        M.like(f"Pist_Knee{i}{side}_1_{q}", f"Pist_Knee1L_1_{q}", m, at(o.pivot), f"{up}{i}{side}", ram=tuple(at(v) for v in o.info["ram"]))


def motion(K):
    """Its clips. Sweeping: the brushes and roller turn and it swings its nose from side to side over the dirt."""
    import motion as m
    S = dict(alert=dict(hz=-.012, hp=-3), spin={"Roller": 960, "BrushL": -600, "BrushR": 600}, belly=-.062)
    C, al0, shot = m.crawler(S)
    return C
