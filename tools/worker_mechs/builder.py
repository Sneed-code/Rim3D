"""Machine_Builder: the welder. A narrow upright worker with a welder's mask for a face, gas bottles and a cable reel on its back,
a three-fingered clamp for a left hand, a revolving tool head for a right, and a lamp boom bent over its shoulder. 1.4 m."""
import math
from kit import AX, R, T, box, cut, cyl, lathe, loft, moved, prism, tube
from family import (aim, chassis, eye, guts, hoses, joint, lens, limb, mirror, on_shell, pad_foot, piston, plate_on, shell_bolts, shell_plate,
                    super_surface, vent)

HULL = [(-.165, .11, .82, 1.10), (-.12, .165, .775, 1.155), (0, .195, .75, 1.185), (.10, .180, .765, 1.170), (.155, .145, .80, 1.12), (.185, .10, .84, 1.06)]


def build():
    M = chassis("Machine_Builder", {"paint2": dict(scan="PaintedMetal006", tile=0.5, tint=(84, 58, 45), detail=0.7, rough=0.55, rvar=0.7, paint=1, bump=0.00014)}, mud=0.36, chips=0.03)
    f = super_surface(HULL, 3.0)
    # ---- hips with a tool belt ----
    h = M.part("Hips", (0, 0, .66))
    h.add(prism([(-.085, .61), (-.06, .575), (.06, .575), (.095, .61), (.095, .68), (.06, .715), (-.06, .715), (-.085, .68)], .16, .008, 3), None, "frame")
    h.cyl(.050, .225, (0, 0, .66), "y", "gun", .004, 32)
    h.lathe([(0, -.03), (.085, -.03), (.098, -.02), (.098, 0), (.088, .004), (.088, .014), (.096, .018), (.096, .034), (.08, .04), (0, .04)], (0, 0, .735), "z", "steel", 40)
    h.add(prism([(.092, .600), (.116, .612), (.116, .690), (.092, .700)], .13, .004), None, "armour")
    h.bolts([(.117, s * .045, z) for s in (-1, 1) for z in (.625, .675)], .005, .004, "x")
    h.lathe([(.128, -.018), (.134, -.016), (.134, .016), (.128, .018), (.128, -.018)], (0, 0, .712), "z", "fabric", 36)
    for a, w, d, hh in ((205, .075, .035, .085), (155, .060, .032, .10), (180, .055, .030, .07), (128, .040, .028, .075)):
        m = T(0, 0, .675) @ R("z", a) @ T(.140, 0, 0)
        h.add(box((d, w, hh), .009, 3, (1.12, 1.06)), m, "fabric")
        h.add(box((d * 1.12, w * 1.06, hh * .36), .006, 2), m @ T(.002, 0, hh * .36), "fabric")
        h.bolt(m @ T(d * .58, 0, hh * .24) @ R("y", 90), .006, .004, "brass")
    m = T(0, 0, .64) @ R("z", 232) @ T(.140, 0, 0)  # a hammer in its loop
    h.add(cyl(.010, .15, .002, 12), m @ T(0, 0, -.02), "polymer")
    h.add(prism([(-.038, .045), (.030, .045), (.038, .055), (.038, .070), (.030, .078), (-.020, .076), (-.050, .058)], .024, .004), m @ R("z", 90), "steel")
    m = T(0, 0, .65) @ R("z", 105) @ T(.142, 0, 0)  # and a spanner
    h.add(cut(prism([(-.008, -.09), (.008, -.09), (.009, .04), (.022, .058), (.022, .085), (-.022, .085), (-.022, .058), (-.009, .04)], .008, .002, 1), [moved(box((.018, .03, .034), 0), T(0, 0, .086))]), m @ R("z", 90), "alloy")

    # ---- torso ----
    t = M.part("Torso", (0, 0, .76), "Hips")
    t.add(loft([(x, w - .022, lo + .020, hi - .022) for x, w, lo, hi in HULL], n=30, power=3.0, sub=2), None, "frame")
    for i, (x0, x1, a0, a1) in enumerate(((-.10, .09, 46, 134), (-.10, .08, -40, 40), (-.10, .08, 140, 220))):
        guts(t, f, x0, x1, a0, a1, 31 + i, 15, -.020, wires=5)
    for x in (-.115, .098):
        t.add(shell_plate(f, x - .008, x + .008, -178, 178, -.008, .016, .003, 1, 36), None, "gun")
    t.add(shell_plate(f, -.10, .08, -128, -52, .003, .012, .004, 6, 8, .1), None, "paint2")
    b = M.part("Shed_Back", (-.02, 0, 1.17), "Torso", shed=.75)
    b.add(shell_plate(f, -.108, .090, 42, 138, .009, .016, .005, 8, 16, .10), None, "armour")
    shell_bolts(b, f, [(x, a) for x in (-.09, .072) for a in (54, 126)], .009, .0065)
    for n, s in (("Shed_SideL", 1), ("Shed_SideR", -1)):
        p = M.part(n, (0, s * .195, .96), "Torso", shed=.5 if s > 0 else .3)
        a = lambda d: 90 - s * (90 - d)
        p.add(shell_plate(f, -.108, .090, a(-44), a(-2), .009, .014, .004, 6, 8, .10), None, "paint2")
        p.add(shell_plate(f, -.108, .090, a(2), a(38), .009, .014, .004, 6, 8, .10), None, "armour")
        shell_bolts(p, f, [(x, a(d)) for x in (-.092, .074) for d in (-37, -9, 9, 31)], .009, .005)
    # chest: a thick plate with a louvre and gauges
    t.add(prism([(.150, .83), (.196, .845), (.216, .90), (.214, 1.02), (.186, 1.085), (.150, 1.09)], .235, .008, 3), None, "armour")
    t.add(prism([(.205, .885), (.222, .905), (.220, .955), (.208, .960)], .15, .003), None, "paint2")
    vent(t, T(.2235, 0, .925) @ R("y", 90) @ R("z", 90), .105, .030, 4, .010)
    for y in (-.055, -.005):
        lens(t, T(.212, y, .998) @ R("y", 88), .016, "lamp" if y < -.02 else "glass")
        t.add(box((.002, .016, .003), 0), T(.219, y, 1.000) @ R("x", 40), "steel")
    for k in range(4):
        t.lathe([(0, 0), (.0065, 0), (.0065, .008), (.005, .010), (0, .010)], (.213, .050 + (k % 2) * .024, .985 + (k // 2) * .024), "x", "brass" if k == 1 else "gun", 12)
    t.bolts([(.214, s * .102, z) for s in (-1, 1) for z in (.905, 1.015)], .006, .005, "x")
    for s in (-1, 1):  # corner plates between the chest and the sides
        a = lambda d: 90 - s * (90 - d)
        t.add(shell_plate(f, .108, .158, a(-30), a(30), .005, .013, .004, 3, 8, .16), None, "armour")
        shell_bolts(t, f, [(.133, a(d)) for d in (-22, 22)], .005, .0045)
        t.tube([(.17, s * .088, .845), (.155, s * .115, .825), (.115, s * .15, .795), (.04, s * .16, .770)], .006, "steel")
    # neck
    t.cyl(.036, .07, (.045, 0, 1.19), "z", "gun", .003, 24)
    hoses(t, [(.0, .06, 1.165), (.005, .062, 1.215), (.035, .045, 1.24)], .006, 2, sym=True)

    # ---- head: a welder's mask on its hinge ----
    hd = M.part("Head", (.045, 0, 1.225), "Torso")
    hd.add(prism([(-.035, 1.215), (.075, 1.205), (.095, 1.24), (.090, 1.345), (.04, 1.375), (-.03, 1.36), (-.05, 1.30)], .13, .010, 3), None, "frame")
    for s in (-1, 1):
        joint(hd, (.028, s * .075, 1.300), .030, .034, bolts=5)
        guts_pts = [(-.045, s * .035, 1.33), (-.075, s * .040, 1.28), (-.05, s * .045, 1.21), (-.03, s * .05, 1.17)]
        hoses(hd, guts_pts, .0055, 1)
    mk = M.part("Mask", (.028, 0, 1.300), "Head")
    face = [(.088, 1.185), (.128, 1.180), (.150, 1.235), (.158, 1.300), (.148, 1.360), (.112, 1.405), (.060, 1.418), (.055, 1.405), (.100, 1.390), (.130, 1.350), (.138, 1.300), (.130, 1.240), (.108, 1.195)]
    shell = prism(face, .150, .005, 2)
    shell = cut(shell, [moved(box((.12, .104, .052), .006, 2), T(.15, 0, 1.305))])
    mk.add(shell, None, "armour")
    for s in (-1, 1):  # cheeks sweeping back to the hinges
        mk.add(prism([(.095, 1.185), (.135, 1.200), (.158, 1.300), (.150, 1.355), (.112, 1.405), (.062, 1.416), (.020, 1.335), (.012, 1.300), (.022, 1.262), (.075, 1.235)], .010, .004, 2), T(0, s * .082, 0) @ R("z", s * 3), "armour")
        mk.bolt(T(.120, s * .090, 1.225) @ AX["y" if s > 0 else "-y"], .006, .004)
        mk.bolt(T(.115, s * .090, 1.375) @ AX["y" if s > 0 else "-y"], .006, .004)
        mk.lathe([(0, -.004), (.026, -.004), (.026, .006), (.020, .009), (.008, .009), (0, .006)], (.028, s * .096, 1.300), "y" if s > 0 else "-y", "steel", 22)
    fr = cut(box((.016, .124, .070), .004, 2), [box((.05, .098, .044), .004, 2)])
    mk.add(fr, T(.158, 0, 1.305), "gun")
    mk.box((.006, .102, .048), (.1395, 0, 1.305), "glass", .001)
    eye(mk, T(.1535, .020, 1.305) @ R("y", 90), .0170)
    lens(mk, T(.1525, -.026, 1.305) @ R("y", 90), .009, "lamp")
    for k in range(5):
        mk.box((.012, .050 - k * .004, .004), (.152 - k * .0055, 0, 1.262 - k * .012), "gun", .001)

    # ---- back: two gas bottles in a rack, a cable reel ----
    rk = M.part("Rack", (-.19, 0, .95), "Torso")
    t.box((.05, .20, .16), (-.168, 0, .97), "frame", .006)
    for z in (.875, 1.075):
        rk.add(cut(box((.105, .285, .022), .006, 2), [moved(cyl(.0505, .1, 0, 24), T(-.018, s * .083, 0)) for s in (-1, 1)]), T(-.225, 0, z), "gun")
        for s in (-1, 1):
            rk.lathe([(.0505, -.013), (.0545, -.012), (.0545, .012), (.0505, .013)], (-.243, s * .083, z), "z", "steel", 26)
            rk.bolt(T(-.300, s * .083, z) @ AX["-x"], .006, .008)
    for s in (-1, 1):
        rk.lathe([(0, -.17), (.040, -.17), (.049, -.158), (.049, .125), (.044, .150), (.028, .168), (.018, .174), (.018, .186), (0, .186)], (-.243, s * .083, .965), "z", "armour" if s > 0 else "paint2", 28)
        rk.lathe([(0, 0), (.012, 0), (.012, .012), (.018, .014), (.018, .030), (.010, .034), (.010, .046), (0, .046)], (-.243, s * .083, 1.150), "z", "brass", 16)
        rk.add(lathe([(.006, -.002), (.022, -.004), (.024, 0), (.022, .004), (.006, .002)], 14), T(-.243, s * .083, 1.198), "gun")
        hoses(rk, [(-.226, s * .083, 1.172), (-.200, s * .10, 1.205), (-.14, s * .125, 1.185), (-.095, s * .135, 1.13)], .0055, 1)
        rk.lathe([(0, 0), (.016, 0), (.017, .010), (0, .011)], (-.262, s * .083, 1.170), "-x", "steel", 18)
    rl = M.part("Reel", (-.255, 0, .765), "Torso")
    for s in (-1, 1):
        t.add(prism([(-.13, .80), (-.17, .85), (-.275, .785), (-.275, .745), (-.235, .745)], .012, .003), T(0, s * .088, 0), "gun")
        rl.add(cut(cyl(.078, .007, .002, 32), [moved(cyl(.013, .05, 0, 12), T(.046 * math.cos(k * math.tau / 5), .046 * math.sin(k * math.tau / 5), 0)) for k in range(5)]), T(-.255, s * .072, .765) @ AX["y"], "steel")
        rl.cyl(.016, .030, (-.255, s * .086, .765), "y", "steel", .003, 14)
    prof = [(0, -.066)]
    for k in range(12):
        y = -.066 + .011 * k
        prof += [(.056, y + .0005), (.0605, y + .003), (.0605, y + .008), (.056, y + .0105)]
    rl.lathe(prof + [(0, .066)], (-.255, 0, .765), "y", "cable", 26)
    M.decals += [("B-11", "Shed_SideL", (-.01, .198, 1.02), "y", .040)]
    M.seams += [("Torso", 2, .97), ("Shed_Back", 1, 0), ("Mask", 1, 0), ("Hips", 1, 0)]
    M.seam, M.rivets, M.under = .0013, .024, ["Torso"]

    # ---- lamp boom over the right shoulder ----
    b0, b1, b2 = (-.10, -.10, 1.165), (-.13, -.125, 1.44), (.115, -.150, 1.475)
    t.lathe([(0, 0), (.036, 0), (.036, .012), (.028, .018), (.028, .030), (0, .030)], (b0[0], b0[1], 1.145), "z", "gun", 24)
    bo = M.part("Boom", b0, "Torso")
    joint(bo, b0, .022, .040, bolts=5)
    limb(bo, b0, b1, .024, .020, .034, .026, "paint2", b_=.004)
    joint(bo, b1, .017, .036, bolts=4)
    bf = M.part("BoomFore", b1, "Boom")
    limb(bf, b1, b2, .020, .016, .028, .022, "paint2", b_=.004)
    hoses(bf, [(-.11, -.125, 1.425), (-.03, -.133, 1.475), (.05, -.142, 1.495), (.105, -.150, 1.495)], .004, 1)
    hoses(bo, [(-.125, -.09, 1.175), (-.155, -.10, 1.26), (-.160, -.115, 1.37), (-.142, -.123, 1.435)], .004, 1)
    la = M.part("Lamp", b2, "BoomFore")
    joint(la, b2, .014, .034, bolts=4)
    m = T(b2[0] + .018, b2[1], b2[2] - .022) @ R("y", 142)
    la.add(lathe([(0, -.030), (.018, -.030), (.022, -.020), (.022, -.005), (.036, .012), (.044, .034), (.046, .036), (.042, .036), (.034, .014), (0, .012)], 28), m, "gun")
    for k in range(6):
        la.add(box((.002, .012, .020), 0), m @ R("z", 60 * k) @ T(.025, 0, -.014), "gun")
    la.add(lathe([(0, .026), (.022, .025), (.036, .022), (.036, .018), (0, .018)], 24), m, "lamp")

    # ---- arms ----
    sh, el, wr = (0, .262, 1.06), (-.055, .295, .845), (.150, .255, .775)
    t.cyl(.040, .46, (0, 0, 1.06), "y", "gun", .004, 28)
    u = M.part("UpperArmL", sh, "Torso")
    joint(u, sh, .062, .090)
    limb(u, (-.008, .272, 1.02), (el[0] + .008, el[1], el[2] + .022), .054, .046, .072, .056)
    joint(u, el, .041, .082, bolts=5)
    plate_on(u, sh, el, .064, (-.4, .9, 0), .038, .008, .34, .84, .008, "paint2", wrap=.008)
    ps = M.part("Shed_PauldronL", (0, .29, 1.10), "UpperArmL", shed=.62)
    g = super_surface([(-.085, .050, 1.03, 1.11), (-.068, .066, 1.008, 1.132), (0, .076, .992, 1.144), (.068, .066, 1.008, 1.132), (.085, .050, 1.03, 1.11)], 3.0)
    ps.add(moved(shell_plate(g, -.078, .078, -10, 118, .008, .012, .004, 8, 12, .10), T(0, .268, 0)), None, "armour")
    a = M.part("ForearmL", el, "UpperArmL")
    limb(a, (el[0] + .014, el[1] - .004, el[2] - .006), (wr[0] - .012, wr[1] + .004, wr[2] + .006), .058, .050, .068, .056)
    plate_on(a, el, wr, .080, (.35, .10, 1), .036, .010, .16, .86, .008, "armour", wrap=.012)
    plate_on(a, el, wr, .056, (0, 1, 0), .034, .008, .22, .80, .006, "paint2")
    joint(a, wr, .034, .080, bolts=5)
    hoses(a, [(-.080, .272, .905), (-.108, .275, .845), (-.07, .268, .785), (.03, .250, .775), (.10, .240, .768)], .0055, 2)
    piston(M, "Pist_ElbowL_1", "UpperArmL", (.046, .270, 1.010), "ForearmL", (-.030, .268, .862), .012)
    # ---- legs, knees to the front ----
    hp, kn, an = (0, .135, .66), (.070, .155, .385), (-.015, .155, .100)
    th = M.part("ThighL", hp, "Hips")
    joint(th, (hp[0], .143, hp[2]), .060, .080)
    limb(th, (hp[0] + .008, .148, hp[2] - .02), (kn[0] - .008, kn[1], kn[2] + .02), .064, .052, .092, .070)
    joint(th, kn, .045, .096, bolts=5)
    plate_on(th, hp, kn, .098, (.9, 0, .3), .050, .011, .14, .80, .012, "armour", wrap=.016)
    plate_on(th, hp, kn, .070, (0, 1, 0), .037, .008, .24, .80, .006, "paint2")
    sn = M.part("ShinL", kn, "ThighL")
    limb(sn, (kn[0] - .006, kn[1], kn[2] - .018), (an[0] + .006, an[1], an[2] + .018), .060, .050, .076, .060)
    joint(sn, an, .036, .090, bolts=5)
    # a kneeling worker's knee pad, rubber on steel
    sn.add(prism([(.098, .345), (.128, .355), (.138, .395), (.122, .435), (.096, .440)], .100, .008, 2), T(0, .155, 0), "armour")
    sn.add(box((.014, .078, .062), .005, 2), T(.137, .155, .393) @ R("y", 4), "rubber")
    for z in (-.02, 0, .02):
        sn.add(box((.005, .078, .006), 0), T(.1455, .155, .393 + z), "rubber")
    sp = M.part("Shed_ShinL", (.03, .155, .26), "ShinL", shed=.4)
    plate_on(sp, kn, an, .100, (.96, 0, -.3), .042, .011, .24, .90, .013, "armour", wrap=.020)
    plate_on(sn, kn, an, .070, (-.96, 0, .3), .038, .008, .16, .76, .008, "paint2", wrap=.010)
    hoses(sn, [(.02, .125, .43), (-.02, .125, .38), (-.03, .125, .28), (-.045, .130, .17), (-.03, .130, .115)], .0055, 2)
    piston(M, "Pist_KneeL_1", "ThighL", (-.048, .155, .585), "ShinL", (.018, .155, .392), .013)
    ft = M.part("FootL", an, "ShinL")
    pad_foot(ft, (-.015, .155, 0), .225, .150, .098, 2, .60)
    M.part("Foot_L", (.02, .155, 0), "FootL")
    piston(M, "Pist_AnkleL_1", "ShinL", (-.052, .155, .225), "FootL", (-.070, .155, .055), .009)
    mirror(M, [n for n in M.parts if ((n.endswith("L") and n not in ("Shed_SideL", "Foot_L")) or "L_" in n) and n != "Shed_SideL"])
    M.part("Foot_R", (.02, -.155, 0), "FootR")

    # ---- left hand: a three-fingered clamp ----
    x, y, z = wr
    c = M.part("HandL", wr, "ForearmL")
    c.add(lathe([(0, -.01), (.026, -.01), (.032, 0), (.032, .030), (.040, .036), (.040, .062), (.030, .070), (0, .070)], 26), T(*wr) @ R("y", 90) @ T(0, 0, .008), "gun")
    c.add(lathe([(.0405, .040), (.044, .042), (.044, .056), (.0405, .058)], 26), T(*wr) @ R("y", 90) @ T(0, 0, .008), "steel")
    M.spins = {}
    for n, dys, sgn in (("ClawTop", (-.024, .024), 1), ("ClawLow", (0,), -1)):
        pv = (x + .066, y, z + sgn * .030)
        cl = M.part(n, pv, "HandL")
        M.spins[n] = "y"
        for dy in dys:
            o = [(0, -.010), (.020, .010), (.062, .012), (.108, -.016), (.112, -.026), (.104, -.028), (.066, -.006), (.030, -.010), (.008, -.018)]
            cl.add(prism([(pv[0] + a_, pv[2] + sgn * b_) for a_, b_ in o], .020 if sgn > 0 else .026, .003, 2), T(0, y + dy, 0), "steel")
            cl.add(prism([(pv[0] + a_, pv[2] + sgn * b_) for a_, b_ in ((.014, .010), (.060, .0125), (.098, -.007), (.094, -.001), (.058, .020), (.018, .018))], .015, .002, 1), T(0, y + dy, 0), "paint2")
            for k in range(3):
                cl.add(box((.010, .022, .004), 0), T(pv[0] + .078 + .012 * k, y + dy, pv[2] + sgn * (-.012 - .0065 * k)) @ R("y", sgn * 32), "rubber")
        cl.cyl(.009, .070, pv, "y", "steel", .002, 14)

    # ---- right hand: a revolving head of three tools ----
    y = -y
    c = M.part("HandR", (x, y, z), "ForearmR")
    c.add(lathe([(0, -.01), (.026, -.01), (.032, 0), (.032, .028), (0, .028)], 26), T(x, y, z) @ R("y", 90) @ T(0, 0, .008), "gun")
    c.add(box((.036, .030, .040), .005, 2), T(x + .030, y, z + .042), "paint2")
    c.add(lathe([(0, -.03), (.011, -.03), (.011, .026), (0, .026)], 14), T(x + .032, y, z + .070) @ R("y", 90), "gun")
    d = M.part("ToolHead", (x + .062, y, z), "HandR")
    M.spins["ToolHead"] = "x"
    d.add(lathe([(0, -.024), (.050, -.024), (.056, -.018), (.056, -.004), (.052, 0), (.056, .004), (.056, .020), (.048, .028), (0, .028)], 30), T(x + .062, y, z) @ R("y", 90), "castiron")
    for k in range(9):
        aa = math.tau * k / 9
        d.add(box((.030, .006, .006), .001, 1), T(x + .062, y + .056 * math.cos(aa), z + .056 * math.sin(aa)) @ R("x", math.degrees(aa)), "steel")
    pos = [(y + .032 * math.cos(q), z + .032 * math.sin(q)) for q in (math.radians(v) for v in (-90, 30, 150))]
    # the torch, bent, with a ceramic cup and wire
    q = pos[0]
    d.add(tube([(x + .085, q[0], q[1]), (x + .135, q[0], q[1]), (x + .165, q[0], q[1] - .008), (x + .185, q[0], q[1] - .026)], .0085, 12, 4), None, "brass")
    d.add(lathe([(.007, -.012), (.0125, -.010), (.0135, .004), (.0135, .020), (.0100, .032), (.0085, .032), (.0085, 0), (0, 0)], 16), T(x + .187, q[0], q[1] - .029) @ R("y", 138), "soot")
    d.add(cyl(.0014, .030, 0, 6), T(x + .187, q[0], q[1] - .029) @ R("y", 138) @ T(0, 0, .030), "brass")
    tip = (x + .216, q[0], q[1] - .061)
    # a driver bit in a chuck, and a stub chisel
    q = pos[1]
    d.add(lathe([(0, 0), (.017, 0), (.017, .020), (.013, .034), (.009, .038), (.0055, .038), (.0055, .070), (.0075, .073), (.0075, .086), (0, .086)], 14), T(x + .088, *q) @ R("y", 90), "steel")
    q = pos[2]
    d.add(lathe([(0, 0), (.015, 0), (.015, .026), (.010, .030), (0, .030)], 14), T(x + .088, *q) @ R("y", 90), "gun")
    d.add(prism([(0, -.008), (.050, -.008), (.066, -.001), (.066, .001), (.050, .008), (0, .008)], .017, .0015, 1), T(x + .112, *q), "steel")

    for n, at, p in (("Fx_Eye", (.175, .02, 1.305), "Mask"), ("Fx_Core", (0, 0, .97), "Torso"), ("Fx_Weld", tip, "ToolHead"), ("Fx_Lamp", (b2[0] + .04, b2[1], b2[2] - .05), "Lamp"), ("Fx_Spark_1", (.03, .19, 1.0), "Torso"),
                     ("Fx_Spark_2", (.02, -.19, .88), "Torso"), ("Fx_Spark_3", (-.055, .30, .845), "UpperArmL"), ("Fx_Spark_4", (.07, -.17, .385), "ThighR"), ("Fx_Smoke_1", (-.02, 0, 1.19), "Torso"), ("Fx_Smoke_2", (-.24, .083, 1.2), "Rack"),
                     ("Fx_Fire_1", (-.24, -.083, 1.19), "Rack"), ("Fx_Leak_1", (.04, .27, .93), "UpperArmL"), ("Fx_Leak_2", (-.02, -.155, .48), "ThighR")):
        M.part(n, at, p)
    M.spins.update({"Reel": "y", "Boom": "y", "BoomFore": "y", "Lamp": "y", "Mask": "y"})
    M.mass = 110
    M.legs = {s: dict(bones=("Thigh" + s, "Shin" + s, "Foot" + s), toe=(.175, 0, 0), heel=(-.112, 0, 0)) for s in "LR"}
    M.arms = {s: ("UpperArm" + s, "Forearm" + s, "Hand" + s) for s in "LR"}
    M.solid = {"torso": ["Torso", "Shed_SideL", "Shed_SideR"], "back": ["Rack", "Reel"], "head": ["Head", "Mask"], "arm": ["UpperArmL"], "forearm": ["ForearmL"], "hand": ["HandL"], "leg": ["ThighL", "ShinL"], "foot": ["FootL"], "hips": ["Hips"]}
    return M


def motion(K):
    """Its clips. It works crouched over a seam or reaching up at a wall: the clamp holds, the torch strokes, the lamp leans in."""
    import math
    import motion as m
    calm = {"aLp": 12, "aRp": 14, "aLz": -.02, "aRz": -.02, "s:Mask": -26, "s:ClawTop": -8, "s:ClawLow": 8}
    alert = m.add(calm, {"hz": -.035, "hx": -.01, "tp": 7, "np": -4, "s:Mask": 24, "aLx": .05, "aRx": .06, "aLz": .06, "aRz": .06, "aLp": -14, "aRp": -14, "s:ClawTop": -14, "s:ClawLow": 14, "fLx": .03, "fRx": -.04})
    S = dict(calm=calm, alert=alert, push=.9, death_drop=-.46, death_roll=15, death_pitch=16, splay=dict(fLx=.10, fRx=-.16, fLy=.07, fRy=-.05, fRp=30, aLz=.24, aRz=.20, aLx=.10, aRx=.08),
             walk=dict(period=.70, speed=1.55, duty=.56, lift=.075, drop=-.050, bob=.013, sway=.024, lean=5, roll=2.5, twist=6, arm=.055, narrow=.04, heel=26),
             run=dict(period=.4667, speed=3.4, duty=.34, lift=.13, drop=-.055, bob=.022, sway=.012, lean=13, roll=2, twist=8, arm=.09, narrow=.05, heel=30))
    C, al0, shot, gait = m.biped(S)

    def work(base, lean, up):
        T = 4.0
        def fn(t):
            # two weld runs, then the tool head turns and it drives a fixing home, then back to the torch
            weld = 1 if (.25 < t < 1.15 or 1.35 < t < 2.25) else 0
            u = ((t - .25) / .9 if t < 1.25 else (t - 1.35) / .9)
            run = m.track([(0, dict(aRy=.050)), (.25, dict(aRy=.055, aRx=.02)), (1.15, dict(aRy=-.035, aRx=.02)), (1.35, dict(aRy=.045, aRx=.02, aRz=-.02)), (2.25, dict(aRy=-.040, aRx=.02, aRz=-.02)),
                           (2.45, {"aRx": -.045, "s:ToolHead": 0}), (2.72, {"aRx": -.045, "s:ToolHead": -240}), (2.88, {"aRx": .035, "s:ToolHead": -240, "aRz": .02}), (3.45, {"aRx": .045, "s:ToolHead": -240, "aRz": .02, "hx": .012}),
                           (3.62, {"aRx": -.045, "s:ToolHead": -240}), (3.88, {"aRx": -.02, "s:ToolHead": -360, "aRy": .03}), (4.0, {"aRy": .050, "s:ToolHead": -360})])(t)
            tiny = dict(aRz=.0035 * math.sin(t * 2 * math.pi * 6) * weld, aRx=.002 * math.sin(t * 2 * math.pi * 11) * weld)
            drive = 1 if 2.9 < t < 3.4 else 0
            shake = dict(aRr=1.5 * math.sin(t * 2 * math.pi * 10) * drive, aLz=.002 * math.sin(t * 2 * math.pi * 10) * drive)
            slow = dict(hz=.005 * m.wave(t, T, 2), nw=-run.get("aRy", 0) * 160 - 3, np=2 * m.wave(t, T, 1, .2), tw=-2 + run.get("aRy", 0) * 40)
            lamp = {"s:Boom": 5 + 1.5 * m.wave(t, T), "s:BoomFore": 10, "s:Lamp": 12 + up * -30, "s:Reel": 9 * m.wave(t, T, 1)}
            return m.add(base, run, tiny, shake, slow, lamp)
        return fn, T, True, dict(weld=[[.25, 1.15], [1.35, 2.25]], drive=[[2.9, 3.4]])
    low = {"hz": -.190, "hx": -.055, "hp": 6, "tp": 19, "np": 8, "s:Mask": 26, "aLx": .13, "aRx": .10, "aLz": -.03, "aRz": .0, "aLy": -.10, "aRy": .085, "aLp": 8, "aRp": 6, "aLw": -14, "aRw": 10, "s:ClawTop": 14, "s:ClawLow": -14, "fLx": .07, "fRx": -.10, "fRp": 16}
    high = {"hz": -.020, "tp": -4, "np": -16, "s:Mask": 26, "aLx": .13, "aRx": .13, "aLz": .30, "aRz": .30, "aLy": -.08, "aRy": .06, "aLp": -34, "aRp": -26, "aLw": -8, "aRw": 8, "s:ClawTop": 14, "s:ClawLow": -14, "fLx": .05, "fRx": -.06}
    C["Work"] = work(low, 0, 0)
    C["Work_High"] = work(high, 0, 1)
    C["Attack"] = shot([(.22, {"hx": -.03, "tw": -24, "hw": -6, "tp": 2, "aRx": -.12, "aRz": .10, "aRp": -20, "aLx": .04, "aLz": .05}), (.36, {"hx": .07, "tw": 24, "hw": 6, "tp": 12, "hz": -.03, "aRx": .10, "aRz": .02, "aRp": 6, "aRy": .05, "aLx": -.05}),
                        (.48, {"hx": .06, "tw": 27, "hw": 6, "tp": 13, "hz": -.035, "aRx": .08, "aRz": -.02, "aRp": 12, "aRy": .06}), (.78, {"hx": .015, "tw": 6, "tp": 3, "hz": -.01})], 1.05, strike=.36)
    return C
