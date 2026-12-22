"""Machine_Hauler: the lifter. A squat, thick-legged fork-lift on two legs: a curved bone hood low between big shoulder drums,
two arms ending in steel forks, and a stack of cast-iron counterweights on its back. 1.35 m tall, 110 kg."""
import math
from kit import MIRROR, R, T, box, cut, cyl, lathe, loft, moved, prism, tube
from family import (aim, antenna, chassis, eye, guts, hoses, joint, lens, limb, mirror, on_shell, pad_foot, piston, plate_on, rivets_line,
                    shell_bolts, shell_plate, super_surface, vent)

HULL = [(-.27, .16, .76, 1.06), (-.19, .235, .70, 1.15), (0, .270, .68, 1.20), (.13, .255, .70, 1.18), (.21, .22, .74, 1.12), (.26, .17, .80, 1.02)]


def build():
    M = chassis("Machine_Hauler", {"paint2": dict(scan="PaintedMetal004", tile=0.5, tint=(66, 74, 80), detail=0.8, rough=0.50, rvar=0.7, paint=1, bump=0.00014)}, mud=0.42, chips=0.05)
    f = super_surface(HULL, 3.0)

    # ---- hips: a cast cross-tube with the hip bearings, the slew ring the torso sits on, the underside pump ----
    h = M.part("Hips", (0, 0, .60))
    h.add(prism([(-.13, .55), (-.10, .50), (.08, .50), (.13, .55), (.13, .62), (.09, .66), (-.10, .66), (-.13, .62)], .20, .010, 3), None, "frame")
    h.cyl(.060, .27, (.03, 0, .60), "y", "gun", .004, 36)
    h.lathe([(0, -.03), (.115, -.03), (.13, -.02), (.13, 0), (.118, .004), (.118, .014), (.128, .018), (.128, .034), (.11, .04), (0, .04)], (0, 0, .67), "z", "steel", 48)
    for k in range(16):
        a = math.tau * k / 16
        h.bolts([(.122 * math.cos(a), .122 * math.sin(a), .710)], .005, .004)
    h.cyl(.045, .15, (-.05, 0, .47), "y", "castiron", .006, 28)
    h.cyl(.020, .20, (-.05, 0, .47), "y", "steel", .003, 18)
    h.box((.10, .05, .05), (.04, 0, .475), "gun", .008, 3)
    h.add(prism([(.125, .53), (.150, .54), (.150, .63), (.125, .645)], .17, .004), None, "armour")
    h.bolts([(.151, s * .06, z) for s in (-1, 1) for z in (.555, .615)], .005, .004, "x")
    hoses(h, [(-.10, .05, .49), (-.17, .06, .55), (-.17, .07, .66), (-.13, .08, .74)], .008, 2, sym=True)

    # ---- torso: the frame under the plates, then each plate its own piece with a real gap round it ----
    t = M.part("Torso", (0, 0, .70), "Hips")
    t.add(loft([(x, w - .026, lo + .022, hi - .026) for x, w, lo, hi in HULL], n=30, power=3.0, sub=2), None, "frame")
    for x in (-.155, -.005, .118):  # ribs showing in the gaps
        t.add(shell_plate(f, x - .010, x + .010, -178, 178, -.010, .018, .003, 1, 40), None, "gun")
    for s in (-1, 1):  # what is under the side plates: a radiator core, a pump block, looms
        t.add(shell_plate(f, -.13, -.03, 90 - s * 90 - 22, 90 - s * 90 + 22, -.012, .014, .002, 3, 6), None, "soot")
        for k in range(9):
            t.add(shell_plate(f, -.128 + k * .0112, -.1225 + k * .0112, 90 - s * 90 - 21, 90 - s * 90 + 21, -.006, .012, .001, 1, 6), None, "alloy")
        t.box((.07, .03, .10), (.055, s * .240, .92), "castiron", .006)
        t.cyl(.018, .05, (.055, s * .243, .99), "z", "steel", .003, 16)
    hoses(t, [(-.02, .236, .80), (.03, .250, .84), (.10, .238, .86), (.13, .225, .95)], .007, 3, side=(0, 0, 1), sym=True)
    for i, (x0, x1, a0, a1) in enumerate(((.012, .115, 46, 134), (-.148, -.012, 46, 72), (-.148, -.012, 108, 134), (.008, .112, -42, 38), (.008, .112, 142, 222), (-.15, -.035, -44, -24), (-.15, -.035, 24, 38), (-.15, -.035, 204, 224), (-.15, -.035, 142, 156))):
        guts(t, f, x0, x1, a0, a1, 11 + i, 16 if i in (0, 3, 4) else 6, wires=4 if i in (0, 3, 4) else 2)
    M.under = ["Torso"]
    # cheeks between the face and the side plates, and a louvred quarter panel either side of the weights
    for s in (-1, 1):
        a = lambda d: 90 - s * (90 - d)
        t.add(shell_plate(f, .134, .206, a(-34), a(30), .004, .014, .004, 4, 10, .16), None, "paint2")
        shell_bolts(t, f, [(x, a(d)) for x in (.146, .194) for d in (-26, 22)], .004, .0045)
        for k in range(6):
            t.add(shell_plate(f, -.236 + k * .0115, -.2285 + k * .0115, a(-30), a(4), -.004, .010, .001, 1, 6), None, "gun")
        t.add(shell_plate(f, -.250, -.243, a(-34), a(8), .003, .020, .002, 1, 7), None, "steel")
    # belly pan
    t.add(shell_plate(f, -.17, .10, -128, -52, .004, .014, .004, 8, 10, .1), None, "paint2")
    shell_bolts(t, f, [(x, a) for x in (-.15, .08) for a in (-120, -90, -60)], .004)
    # the rear hood stays on; front hood and side plates tear off
    t.add(shell_plate(f, -.255, -.166, 14, 166, .008, .016, .004, 6, 26, .06), None, "armour")
    shell_bolts(t, f, [(-.178, a) for a in (22, 50, 78, 102, 130, 158)], .008)
    rf = M.part("Shed_Hood", (.05, 0, 1.18), "Torso", shed=.5)
    hood = shell_plate(f, .004, .188, 44, 136, .010, .018, .005, 8, 18, .10)
    rf.add(cut(hood, [moved(box((.09, .012, .08), .003), T(.10, y, 1.18)) for y in (-.036, 0, .036)]), None, "armour")
    shell_bolts(rf, f, [(x, a) for x in (.022, .170) for a in (56, 124)], .010, .007)
    for s in (-1, 1):  # grab rails
        rf.tube([(.04, s * .085, 1.196), (.045, s * .085, 1.225), (.09, s * .085, 1.226), (.135, s * .085, 1.214), (.14, s * .085, 1.186)], .007, "steel", 10)
    rb = M.part("Shed_Roof", (-.08, 0, 1.18), "Torso", shed=.75)
    roof = shell_plate(f, -.156, -.004, 44, 136, .010, .018, .005, 6, 18, .06)
    rb.add(roof, None, "armour")
    vent(rb, on_shell(f, -.08, 90, .016) @ R("z", 90), .16, .085, 7, .016)
    shell_bolts(rb, f, [(x, a) for x in (-.142, -.018) for a in (52, 128)], .010, .007)
    t.box((.12, .20, .03), (-.08, 0, 1.150), "castiron", .006)  # under the roof vent: the fan
    t.cyl(.055, .02, (-.08, 0, 1.168), "z", "gun", .002, 32)
    for k in range(7):
        t.add(box((.044, .014, .002), .0005), T(-.08, 0, 1.180) @ R("z", 360 / 7 * k) @ T(.030, 0, 0) @ R("x", 28), "steel")
    for n, s in (("Shed_SideL", 1), ("Shed_SideR", -1)):
        p = M.part(n, (0, s * .27, .94), "Torso", shed=.62 if s > 0 else .3)
        a0, a1 = (-46, 40) if s > 0 else (140, 226)
        for x0, x1, mt in ((-.156, -.020, "armour"), (-.012, .118, "armour")):
            p.add(shell_plate(f, x0, x1, a0, a1, .010, .016, .004, 5, 14, .09), None, mt)
        p.add(shell_plate(f, -.030, -.002, 90 - s * 90 - 30, 90 - s * 90 + 30, .012, .006, .002, 2, 8), None, "steel")
        shell_bolts(p, f, [(x, 90 - s * (90 - a)) for x in (-.142, -.034, .002, .104) for a in (-38, 32)], .010)

    # ---- face: a thick bib, the sensor bar set in it ----
    t.add(prism([(.205, .78), (.262, .80), (.292, .86), (.292, .925), (.236, .93), (.205, .92)], .36, .008, 3), None, "armour")
    t.add(prism([(.262, .812), (.270, .808), (.300, .868), (.300, .90), (.293, .90)], .26, .003), None, "paint2")
    t.bolts([(.295, s * .155, .885) for s in (-1, 1)], .007, .006, "x")
    vent(t, T(.288, 0, .838) @ R("z", 90) @ R("x", 90) @ R("x", -25), .17, .030, 4, .012)
    hd = M.part("Head", (.17, 0, 1.00), "Torso")
    hd.add(prism([(.13, .945), (.27, .940), (.315, .962), (.322, 1.03), (.290, 1.075), (.17, 1.085), (.13, 1.06)], .29, .010, 3), None, "frame")
    hd.add(prism([(.205, 1.060), (.292, 1.052), (.350, 1.020), (.358, 1.030), (.300, 1.092), (.205, 1.104)], .335, .006, 3), None, "armour")  # brow
    for s in (-1, 1):
        hd.add(prism([(.17, .950), (.285, .945), (.330, .965), (.334, 1.028), (.29, 1.058), (.17, 1.066)], .016, .005, 2), T(0, s * .156, 0), "armour")
        hd.bolts([(.20, s * .166, 1.00), (.29, s * .166, 1.00)], .007, .005, "y" if s > 0 else "-y")
    eye(hd, T(.330, .060, .998) @ R("y", 90), .036)
    lens(hd, T(.328, -.035, 1.010) @ R("y", 90), .017, "lamp")
    lens(hd, T(.328, -.082, 1.010) @ R("y", 90), .017, "lamp")
    for k in range(3):
        lens(hd, T(.324, -.030 - .028 * k, .968) @ R("y", 90), .007, "glass")
    antenna(M, "Antenna", (-.135, -.115, 1.155), "Torso", .30)

    # ---- back: counterweights on two through-bolts, the exhaust stacks ----
    bk = M.part("Weights", (-.30, 0, .86), "Torso")
    t.box((.05, .30, .30), (-.262, 0, .88), "frame", .008)
    for k, (w, hh) in enumerate(((.40, .36), (.42, .38), (.38, .33))):
        x = -.312 - k * .052
        sl = prism([(-hh / 2 + .05, -w / 2), (hh / 2 - .05, -w / 2), (hh / 2, -w / 2 + .05), (hh / 2, w / 2 - .05), (hh / 2 - .05, w / 2), (-hh / 2 + .05, w / 2), (-hh / 2, w / 2 - .05), (-hh / 2, -w / 2 + .05)], .044, .007, 3)
        m = T(x, 0, .865) @ R("z", 90) @ R("x", 0) @ R("y", 90)
        sl = moved(sl, m)
        sl = cut(sl, [moved(box((.10, .11, .030), .008, 3), T(x, 0, .865 + hh / 2 - .012))])
        bk.add(sl, None, "castiron")
    for y in (-.12, .12):
        for z in (.77, .96):
            bk.cyl(.013, .20, (-.37, y, z), "x", "steel", .002, 16)
            bk.add(cyl(.021, .016, .002, 6), T(-.452, y, z) @ R("y", 90), "steel", smooth=False)
            bk.cyl(.027, .004, (-.441, y, z), "x", "steel", .001, 20)
    bk.tube([(-.41, -.05, 1.02), (-.42, -.05, 1.075), (-.42, .05, 1.075), (-.41, .05, 1.02)], .009, "steel", 12)
    M.decals += [("H-04", "Weights", (-.438, 0, .865), "-x", .060)]
    for s in (-1, 1):
        t.tube([(-.20, s * .16, 1.05), (-.255, s * .185, 1.09), (-.270, s * .19, 1.18), (-.275, s * .19, 1.27)], .020, "gun", 18)
        t.lathe([(.0215, -.05), (.027, -.045), (.027, .04), (.0215, .045)], (-.274, s * .19, 1.225), "z", "steel", 24)
        t.lathe([(.022, 0), (.024, .004), (.024, .034), (.018, .034), (.018, 0)], (-.275, s * .19, 1.250), "z", "soot", 22)
        M.fx.setdefault("exhaust", []).append((-.275, s * .19, 1.285))

    # ---- arm (left; the right one mirrors it) ----
    sh, el, wr = (0, .335, 1.02), (-.08, .375, .73), (.20, .285, .60)
    t.cyl(.055, .60, (0, 0, 1.02), "y", "gun", .004, 32)
    u = M.part("UpperArmL", sh, "Torso", limb="arm")
    joint(u, sh, .088, .115)
    limb(u, (-.012, .345, .97), (el[0] + .010, el[1], el[2] + .03), .075, .062, .10, .078)
    joint(u, el, .056, .104, bolts=5)
    ps = M.part("Shed_PauldronL", (0, .36, 1.08), "UpperArmL", shed=.75)
    g = super_surface([(-.125, .070, .985, 1.115), (-.10, .095, .950, 1.140), (0, .108, .930, 1.155), (.10, .095, .950, 1.140), (.125, .070, .985, 1.115)], 3.2)
    ps.add(moved(shell_plate(g, -.115, .115, -14, 128, .010, .014, .004, 8, 14, .10), T(0, .338, 0)), None, "armour")
    for x in (-.08, .08):
        for a in (6, 70, 112):
            q, n = g(x, a)
            ps.bolt(T(0, .338, 0) @ T(*(q + n * .011)) @ n.to_track_quat("Z", "Y").to_matrix().to_4x4(), .0065, .007)
    plate_on(u, sh, el, .085, (-.6, .8, 0), .052, .010, .32, .80, .010, "paint2", wrap=.012)
    a = M.part("ForearmL", el, "UpperArmL", limb="arm")
    limb(a, (el[0] + .02, el[1] - .008, el[2] - .010), (wr[0] - .02, wr[1] + .006, wr[2] + .010), .080, .070, .095, .080)
    plate_on(a, el, wr, .115, (.35, .10, 1), .050, .012, .16, .86, .010, "armour", wrap=.018)
    plate_on(a, el, wr, .080, (0, 1, 0), .047, .009, .2, .8, .008, "paint2")
    joint(a, wr, .048, .11, bolts=5)
    hoses(a, [(-.115, .345, .80), (-.150, .350, .73), (-.10, .345, .645), (.03, .312, .615), (.12, .285, .60)], .0075, 2, side=(0, 1, 0))
    piston(M, "Pist_ElbowL_1", "UpperArmL", (.066, .345, .955), "ForearmL", (-.044, .337, .748), .016)
    # fork: carriage plate, two forged tines with a heel radius, clamp jaw cylinder
    k = M.part("ForkL", wr, "ForearmL", limb="arm")
    x0, y0 = wr[0] + .052, wr[1] - .045
    k.add(box((.05, .085, .085), .010, 3), T(wr[0] + .020, wr[1], wr[2]), "gun")
    k.add(cut(box((.026, .215, .24), .007, 3), [box((.08, .07, .10), .012, 3)]), T(x0 + .010, y0, wr[2] + .012), "castiron")
    for zz in (-.085, .110):
        k.box((.036, .235, .026), (x0 + .022, y0, wr[2] + zz), "steel", .005)
    for dy in (-.070, .070):
        z0 = wr[2] - .118
        prof = [(0, .235), (.020, .235), (.022, .035), (.036, .024), (.20, .020), (.40, .008), (.415, .003), (.40, 0), (.030, -.001), (.008, .006), (0, .022)]
        k.add(prism([(x0 + .040 + q, z0 + z) for q, z in prof], .046, .003, 2), T(0, y0 + dy, 0), "steel")
        for zz in (-.060, .110):
            k.add(prism([(x0 + .018, wr[2] + zz), (x0 + .050, wr[2] + zz), (x0 + .050, wr[2] + zz + .030), (x0 + .018, wr[2] + zz + .030)], .060, .004), T(0, y0 + dy, 0), "gun")
            k.bolts([(x0 + .052, y0 + dy + e, wr[2] + zz + .015) for e in (-.020, .020)], .0045, .004, "x")
        k.box((.10, .034, .004), (x0 + .14, y0 + dy, z0 + .0245), "rubber", .001)
    k.add(lathe([(0, -.07), (.015, -.07), (.015, .06), (.010, .062), (.010, .085), (0, .085)], 16), T(x0 - .010, y0 + .005, wr[2] + .095) @ R("x", 90), "gun")
    M.part("Fx_Hold", (x0 + .20, 0, wr[2] - .09), "Torso")

    # ---- leg (left) ----
    hp, kn, an = (.03, .175, .60), (-.135, .195, .375), (.02, .195, .115)
    th = M.part("ThighL", hp, "Hips", limb="leg")
    joint(th, (hp[0], .185, hp[2]), .078, .10)
    limb(th, (hp[0] - .015, .19, hp[2] - .02), (kn[0] + .015, kn[1], kn[2] + .02), .085, .070, .125, .095)
    joint(th, kn, .060, .125, bolts=5)
    plate_on(th, hp, kn, .125, (.75, .15, .62), .066, .012, .10, .88, .014, "armour", wrap=.020)
    plate_on(th, hp, kn, .10, (0, 1, 0), .050, .010, .28, .80, .008, "paint2")
    sn = M.part("ShinL", kn, "ThighL", limb="leg")
    limb(sn, (kn[0] + .012, kn[1], kn[2] - .022), (an[0] - .012, an[1], an[2] + .022), .078, .066, .100, .080)
    joint(sn, an, .046, .115, bolts=5)
    sp = M.part("Shed_ShinL", (-.07, .195, .26), "ShinL", shed=.5)
    plate_on(sp, kn, an, .130, (.86, 0, .5), .052, .012, .08, .84, .016, "armour", wrap=.026)
    plate_on(sn, kn, an, .085, (-.86, 0, -.5), .050, .010, .16, .80, .010, "paint2", wrap=.012)
    hoses(sn, [(-.165, .165, .44), (-.205, .165, .375), (-.165, .160, .30), (-.075, .160, .20), (-.02, .165, .14)], .007, 2, side=(0, 1, 0))
    piston(M, "Pist_KneeL_1", "ThighL", (.068, .195, .515), "ShinL", (-.062, .195, .352), .015)
    ft = M.part("FootL", an, "ShinL", limb="leg")
    pad_foot(ft, (.02, .195, 0), .27, .19, .115, 3, .56)
    M.part("Foot_L", (.05, .195, 0), "FootL")
    piston(M, "Pist_AnkleL_1", "ShinL", (-.090, .195, .235), "FootL", (-.052, .195, .062), .011)

    left = [n for n in M.parts if (n.endswith("L") and n != "Shed_SideL") or "L_" in n or n == "Foot_L"]
    left = [n for n in left if n != "Foot_L"]
    mirror(M, left)
    M.part("Foot_R", (.05, -.195, 0), "FootR")
    M.seams += [("Torso", 0, .165), ("Torso", 2, .945), ("Torso", 2, .765), ("Shed_SideL", 2, .985), ("Shed_SideR", 2, .985), ("Shed_Roof", 1, 0), ("Hips", 1, 0), ("Head", 1, .012)]
    M.seam, M.rivets = .0014, .026
    # ---- effect sockets ----
    for n, at, p in (("Fx_Eye", (.36, .06, .998), "Head"), ("Fx_Core", (0, 0, .94), "Torso"), ("Fx_Spark_1", (.055, .27, .93), "Torso"), ("Fx_Spark_2", (.02, -.26, .82), "Torso"),
                     ("Fx_Spark_3", (-.08, .40, .73), "UpperArmL"), ("Fx_Spark_4", (-.135, -.21, .375), "ThighR"), ("Fx_Smoke_1", (-.275, .19, 1.29), "Torso"), ("Fx_Smoke_2", (-.08, 0, 1.20), "Torso"),
                     ("Fx_Fire_1", (-.10, 0, 1.12), "Torso"), ("Fx_Leak_1", (.06, .335, .80), "UpperArmL"), ("Fx_Leak_2", (.03, -.195, .35), "ThighR")):
        M.part(n, at, p)
    M.decals += [("LIFT 400 KG", "Shed_SideL", (-.085, .277, .90), "y", .020)]
    M.mass = 110
    M.legs = {s: dict(bones=("Thigh" + s, "Shin" + s, "Foot" + s), toe=(.226, 0, 0), heel=(-.094, 0, 0)) for s in "LR"}
    M.arms = {s: ("UpperArm" + s, "Forearm" + s, "Fork" + s) for s in "LR"}
    M.solid = {"torso": ["Torso", "Shed_SideL", "Shed_SideR"], "back": ["Weights"], "head": ["Head"], "arm": ["UpperArmL", "ForearmL"], "fork": ["ForkL"], "leg": ["ThighL", "ShinL"], "foot": ["FootL"], "hips": ["Hips"]}
    return M


def motion(K):
    """Its clips. Idle it carries the forks folded up out of the way; loaded, level in front; lifting, down to the ground."""
    import motion as m
    fold = dict(aLx=-.045, aRx=-.045, aLz=.10, aRz=.10, aLp=-72, aRp=-72)
    level = dict(aLx=.015, aRx=.015, aLz=.10, aRz=.10, aLp=-5, aRp=-5, tp=-3)
    S = dict(calm=fold, alert=m.add(fold, dict(hz=-.03, tp=4, np=-3, aLp=22, aRp=22, aLx=.05, aRx=.05, fLx=.02, fRx=-.03)), carry=level, push=.8, death_drop=-.40, death_roll=11, death_pitch=7, splay=dict(fLx=.13, fRx=-.14, fLy=.09, fRy=-.05, fRp=20),
             walk=dict(period=.72, speed=1.45, duty=.56, lift=.085, drop=-.030, bob=.014, sway=.032, lean=5, roll=3.0, twist=5, arm=.02),
             run=dict(period=.50, speed=2.9, duty=.38, lift=.12, drop=-.040, bob=.022, sway=.016, lean=12, roll=2.5, twist=7, arm=.035))
    C, al0, shot, gait = m.biped(S)
    low = dict(hz=-.175, hx=-.05, tp=20, hp=4, np=-14, aLx=.10, aRx=.10, aLz=-.085, aRz=-.085, aLp=-22, aRp=-22)
    # Lift: bends at the knee, forks flat to the ground, slides them under, takes the weight, straightens into the carry
    C["Lift"] = (m.track([(0, fold), (.30, m.add(low, dict(aLx=-.08, aRx=-.08, hz=.06, aLz=.05, aRz=.05))), (.55, low), (.72, m.add(low, dict(aLx=.06, aRx=.06, hx=.03))), (.88, m.add(low, dict(aLx=.06, aRx=.06, hx=.02, hz=-.012, aLz=.01, aRz=.01, aLp=-3, aRp=-3))),
                          (1.30, m.add(level, dict(hz=.004, tp=-5))), (1.42, m.add(level, dict(hz=-.024, tp=-1))), (1.6, m.add(level, dict(hz=-.014, tp=-2)))]), 1.6, False, {})
    down = C["Lift"][0]
    C["Lower"] = ((lambda t: down(1.6 - t / 1.4 * 1.6)), 1.4, False, {})
    # Work: stacking and squaring up a load in the store: down, slide, up, nudge it home, back
    C["Work"] = (m.track([(0, m.add(level, dict(aLz=-.02, aRz=-.02))), (.6, m.add(low, dict(hz=.05, aLx=-.03, aRx=-.03))), (.95, m.add(low, dict(hz=.02, aLx=.05, aRx=.05))), (1.5, m.add(level, dict(aLz=.10, aRz=.10, tp=-3, np=4))),
                          (1.95, m.add(level, dict(aLz=.10, aRz=.09, hx=.05, aLx=.05, aRx=.03, tw=6, tp=4))), (2.2, m.add(level, dict(aLz=.08, aRz=.08, hx=.06, aLx=.06, aRx=.07, tw=-6, tp=5))), (2.6, m.add(level, dict(aLz=.05, aRz=.05, hx=-.01)))], loop=3.0), 3.0, True, {})
    # Attack: both forks driven up from below
    C["Attack"] = shot([(.24, dict(hx=-.05, hz=-.06, tp=12, hp=4, aLx=-.02, aRx=-.02, aLz=-.10, aRz=-.10, aLp=38, aRp=38)), (.36, dict(hx=.09, hz=-.01, tp=-2, aLx=.14, aRx=.14, aLz=.02, aRz=.02, aLp=46, aRp=46)),
                        (.46, dict(hx=.10, hz=.015, tp=-12, aLx=.12, aRx=.12, aLz=.13, aRz=.13, aLp=18, aRp=18)), (.75, dict(hx=.03, hz=-.02, tp=-3, aLx=.03, aRx=.03, aLz=.04, aRz=.04))], 1.05, strike=.38)
    return C
