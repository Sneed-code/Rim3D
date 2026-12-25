"""Mech_Regent (RimWorld's apocriton): the mind that leads the others. Tall and gaunt under a robe of hanging plates, a crown of
listening rods behind a narrow mask, a toxic needle gun grown into the right arm. It wakes dead machines. 2.7 m tall."""
import math
from mathutils import Matrix, Vector
from kit import AX, MIRROR, R, T, box, cut, cyl, lathe, moved, prism, tube
from family import antenna, guts, hoses, joint, mirror, piston, super_surface, vent
from war import arm, armour, barrel, bird_leg, bird_pair, facet, fin, fins, machine, redeye, slab

TORSO = [(-.24, [(0, 2.12), (.09, 2.12), (.17, 2.04), (.11, 1.82), (.05, 1.66), (0, 1.65)]),
         (-.06, [(0, 2.20), (.14, 2.19), (.26, 2.09), (.16, 1.80), (.065, 1.55), (0, 1.54)]),
         (.12, [(0, 2.17), (.14, 2.16), (.24, 2.06), (.15, 1.80), (.060, 1.56), (0, 1.55)]),
         (.24, [(0, 2.05), (.05, 2.045), (.11, 1.99), (.08, 1.84), (.030, 1.70), (0, 1.69)])]


def build():
    M = machine("Mech_Regent", mud=.4, glow=dict(scan="Metal032", tile=1.0, tint=(96, 120, 34), detail=.1, rough=.12, rvar=.1, bump=0.0, emit=(58, 84, 10)))
    h = M.part("Hips", (0, 0, 1.40))
    h.add(prism([(-.11, 1.36), (-.07, 1.27), (.07, 1.27), (.12, 1.35), (.11, 1.45), (.05, 1.50), (-.06, 1.50), (-.11, 1.45)], .17, .008, 2), None, "frame")
    h.cyl(.060, .32, (0, 0, 1.40), "y", "gun", .005, 30)
    h.lathe([(0, -.05), (.085, -.05), (.10, -.035), (.10, -.005), (.082, .005), (.082, .02), (.095, .03), (.095, .05), (0, .06)], (0, 0, 1.52), "z", "steel", 36)
    # the robe: long plates hung from the belt on hinges, each its own spring
    robe = [("F", 0, .150, .17, .62), ("BL", 150, .150, .16, .70), ("BR", 210, .150, .16, .70), ("SL", 96, .205, .15, .54), ("SR", 264, .205, .15, .54)]
    for n, a, r, w, L in robe:
        m = T(0, 0, 1.47) @ R("z", a) @ T(r, 0, 0)
        p = M.part("Robe" + n, tuple(m @ Vector((0, 0, 0))), "Hips", spring=True, **({} if n == "F" else dict(shed=.6 if "B" in n else .35)))
        p.add(cyl(.014, w * 1.1, .002, 14), m @ AX["y"], "steel")
        z0 = 0
        for i, (k, ww) in enumerate(((.34, 1.0), (.33, .92), (.33, .80))):  # three overlapping leaves
            z1 = z0 - L * k
            o = .014 + .012 * (2 - i)
            tip = .5 if i == 2 else .92
            q = [(o, w * ww / 2, z0 - .012), (o, -w * ww / 2, z0 - .012), (o + .018, -w * ww * tip / 2, z1 - .02), (o + .018, w * ww * tip / 2, z1 - .02)]
            p.add(slab(q, .012, .003, .10, (1, 0, 0)), m, "armour" if i != 1 else "paint2")
            for s in (-1, 1):
                p.bolt(m @ T(o + .014, s * w * ww * .36, z0 - .04) @ AX["x"], .0065, .006)
            # on each leaf a stepped inner panel, slots, and a rib: the middle ones carry a louvre
            zz, ln = z0 - L * k * .52, L * k
            q = [(o + .020, w * ww * .27, zz + ln * .22), (o + .020, -w * ww * .27, zz + ln * .22), (o + .024, -w * ww * tip * .23, zz - ln * .24), (o + .024, w * ww * tip * .23, zz - ln * .24)]
            p.add(slab(q, .005, .0015, .14, (1, 0, 0)), m, ("armour", "gun", "armour")[i])
            for j in range(4 if i == 1 else 2):
                p.add(box((.006, w * ww * tip * .34, .0055), 0), m @ T(o + .027, 0, zz + ln * (.10 - .085 * j)) @ R("y", 25), "soot" if i != 1 else "steel")
            for s in (-1, 1):
                p.add(prism([(0, 0), (.010, -.006), (.010, -ln * .62), (0, -ln * .68)], .007, .0015, 1), m @ T(o + .012, s * w * ww * .40 * (1 if i < 2 else .8), z0 - ln * .20), "armour" if i != 1 else "paint2")
            z0 = z1
    # ---- torso ----
    t = M.part("Torso", (0, 0, 1.56), "Hips")
    facet(t, TORSO)
    armour(t, TORSO, [(0, 0), (0, 1), (0, 2), (0, 3), (1, 3), (2, 2), (2, 3), (1, 2)], .016, .007, bolt=.0065)
    f = super_surface([(-.22, .13, 1.70, 2.11), (-.06, .20, 1.60, 2.19), (.12, .19, 1.60, 2.16), (.23, .08, 1.74, 2.04)], 3.0)
    guts(t, f, -.05, .11, 25, 80, 6, 14, -.012, sym=True)
    for n, s in (("Shed_ChestL", 1), ("Shed_ChestR", -1)):
        p = M.part(n, (.18, s * .14, 2.05), "Torso", shed=.75 if s > 0 else .5)
        armour(p, TORSO, [(2, 0), (2, 1)], .020, .007, side=s, lift=.012)
        p = M.part(n.replace("Chest", "Side"), (0, s * .2, 2.0), "Torso", shed=.55 if s > 0 else .3)
        armour(p, TORSO, [(1, 0), (1, 1)], .018, .007, side=s, lift=.012)
    # the heart it wakes the dead with: a ringed lens in the breastbone, ribs of brass round it
    C = T(.245, 0, 1.90) @ R("y", 84)
    t.add(lathe([(0, -.02), (.070, -.02), (.080, -.008), (.080, .018), (.066, .026), (.058, .016), (0, .010)], 34), C, "gun")
    t.add(lathe([(0, .026), (.020, .024), (.044, .014), (.052, .006), (0, .004)], 30), C, "glass")
    t.add(lathe([(0, .030), (.012, .028), (.018, .022), (0, .018)], 20), C, "eye")
    t.add(lathe([(.030, .0235), (.036, .0205), (.036, .016), (.030, .018), (.030, .0235)], 30), C, "eye")
    for s in (-1, 1):
        for k in range(4):
            t.add(tube([(.245 - .012 * k, s * .062, 1.93 - .045 * k), (.235 - .015 * k, s * .11, 1.94 - .055 * k), (.15, s * (.168 - .018 * k), 1.93 - .07 * k)], .0085, 8, 4), None, "brass" if k % 2 else "steel")
    for k in range(5):
        t.lathe([(0, -.014), (.032, -.014), (.038, -.006), (.038, .006), (.032, .014), (0, .014)], (0, 0, 1.535 + .006 * k), "z", "gun", 18)
    hoses(t, [(.02, .055, 1.47), (.05, .075, 1.54), (.05, .075, 1.62), (.04, .085, 1.70)], .010, 3, sym=True)
    # high collar: four blades standing behind the head
    for s in (-1, 1):
        for k, (y, a, L) in enumerate(((.10, 10, .40), (.19, 26, .30))):
            m = T(-.13 + .03 * k, s * y, 2.12) @ R("x", -s * a) @ R("y", -14)
            fin(t, m, .125, L, .026, .20)
    for s in (-1, 1):
        fins(t, T(-.262, s * .055, 1.95) @ R("y", -98), .20, .075, 8, .035)
        hoses(t, [(-.18, s * .05, 2.10), (-.20, s * .055, 2.22), (-.13, s * .045, 2.30), (-.05, s * .030, 2.31)], .009, 2, ribs=.011)
    # ---- neck and head ----
    t.lathe([(0, 0), (.070, 0), (.078, .010), (.078, .030), (.052, .042), (0, .042)], (.05, 0, 2.17), "z", "gun", 30)
    for k in range(4):
        t.lathe([(0, 0), (.036, 0), (.041, .006), (.041, .016), (.036, .022), (0, .022)], (.055 + .008 * k, 0, 2.205 + .024 * k), "z", "steel" if k % 2 else "gun", 20)
    hd = M.part("Head", (.08, 0, 2.31), "Torso")
    H2 = [(-.10, [(0, 2.50), (.045, 2.495), (.080, 2.45), (.075, 2.38), (.035, 2.32), (0, 2.32)]), (.06, [(0, 2.54), (.055, 2.53), (.095, 2.46), (.080, 2.36), (.035, 2.29), (0, 2.29)]), (.19, [(0, 2.50), (.032, 2.495), (.062, 2.44), (.045, 2.33), (.018, 2.22), (0, 2.215)]), (.225, [(0, 2.46), (.014, 2.455), (.028, 2.42), (.020, 2.33), (.008, 2.24), (0, 2.235)])]
    facet(hd, H2, "gun")
    armour(hd, H2, [(0, 0), (1, 0), (0, 1), (1, 1), (1, 3), (2, 0)], .009, .005, bolt=.0035, clip=.06)
    armour(hd, H2, [(1, 2), (0, 2), (2, 2), (2, 3)], .007, .005, "paint2", bolt=0)
    for s in (-1, 1):  # six small eyes in two rising rows
        for k in range(3):
            redeye(hd, T(.208 - .036 * k, s * (.036 + .014 * k), 2.405 + .030 * k) @ R("z", s * (38 + 8 * k)) @ R("y", 86), .0115 - .0015 * k)
    # the crown: a half ring behind the head carrying rods of brass and black
    hd.add(tube([(-.09, .17 * math.cos(math.radians(a)), 2.44 + .17 * math.sin(math.radians(a))) for a in range(-25, 206, 15)], .013, 10, 3), None, "gun")
    hd.add(box((.05, .06, .10), .008, 2), T(-.09, 0, 2.60), "frame")
    for s in (-1, 1):
        hd.add(box((.03, .10, .03), .005, 1), T(-.085, s * .115, 2.42), "frame")
    for i, a in enumerate(range(-6, 187, 16)):
        L = (.15, .24, .19, .30, .22, .34, .38, .34, .22, .30, .19, .24, .15)[i]
        m = T(-.09, .17 * math.cos(math.radians(a)), 2.44 + .17 * math.sin(math.radians(a))) @ R("x", a - 90) @ R("y", -16)
        hd.add(lathe([(0, -.015), (.018, -.015), (.018, .02), (.012, .03), (.0075, .04), (.0045, L), (0, L)], 10), m, "brass" if i % 2 else "gun")
        hd.add(lathe([(.006, L * .5), (.011, L * .5 + .004), (.011, L * .5 + .018), (.006, L * .5 + .022)], 10), m, "steel")
        hd.add(lathe([(0, L - .006), (.0075, L), (.0075, L + .012), (0, L + .020)], 8), m, "steel" if i % 2 else "eye")
    # ---- arms ----
    sh, el, wr = (.0, .315, 2.07), (-.12, .40, 1.68), (.20, .36, 1.47)
    t.cyl(.042, .56, (0, 0, 2.07), "y", "gun", .004, 26)
    arm(M, sh, el, wr, .056, .011, pauldron=1.55)
    leg = bird_leg(M, (0, .165, 1.40), (.24, .185, 1.00), (-.21, .20, .56), (.02, .20, .115), .074, (.34, .19, .11, 3), .013, spur=.12)
    mirror(M, [n for n in M.parts if (n.endswith("L") or "L_" in n) and not n.startswith(("Shed_Chest", "Shed_Side", "Robe")) and n != "Foot_L"])
    M.part("Foot_R", (.05, -.20, 0), "FootR")
    bird_pair(M, leg)
    # left hand: four long fingers, open, the palm a small sun
    hn = M.part("HandL", wr, "ForearmL")
    hn.lathe([(0, 0), (.030, 0), (.036, .010), (.036, .036), (.046, .046), (.046, .070), (.034, .080), (0, .076)], (wr[0] + .015, wr[1], wr[2]), "x", "gun", 24)
    hn.add(lathe([(0, .014), (.012, .012), (.024, .004), (.026, 0), (0, 0)], 20), T(wr[0] + .094, wr[1], wr[2]) @ AX["x"], "eye")
    for k, a in enumerate((-50, 0, 50, 180)):
        m = T(wr[0] + .07, wr[1], wr[2]) @ R("x", a)
        pts = [(0, .040), (.07, .062), (.14, .056), (.20, .026)]
        for (x0, z0), (x1, z1), r in zip(pts, pts[1:], (.012, .010, .008)):
            from family import aim
            q, L = aim((x0, 0, z0), (x1, 0, z1))
            hn.add(lathe([(0, 0), (r, .002), (r * .85, L * .5), (r * .95, L - .002), (0, L)], 10), m @ q, "steel")
            hn.add(cyl(r * 1.25, r * 2.4, .001, 12), m @ T(x0, 0, z0) @ AX["y"], "gun")
            hn.add(slab([(x0 + .008, r, z0 + r), (x0 + .008, -r, z0 + r), (x1 - .006, -r * .8, z1 + r), (x1 - .006, r * .8, z1 + r)], .005, .001, .12, (0, 0, 1)), m, "armour")
        hn.add(lathe([(.0085, 0), (.005, .03), (0, .055)], 8), m @ T(.20, 0, .026) @ R("y", 124), "steel")
    # right hand: the needle gun, glass flasks along its back
    y = -wr[1]
    g = M.part("HandR", (wr[0], y, wr[2]), "ForearmR")
    x0 = wr[0]
    g.lathe([(0, 0), (.034, 0), (.040, .010), (.040, .040), (0, .045)], (x0 + .010, y, wr[2]), "x", "gun", 24)
    G = [(x0 + .04, [(0, 1.545), (.022, 1.543), (.042, 1.515), (.042, 1.435), (.022, 1.405), (0, 1.403)]), (x0 + .20, [(0, 1.555), (.026, 1.553), (.048, 1.520), (.046, 1.430), (.024, 1.395), (0, 1.393)]), (x0 + .44, [(0, 1.520), (.018, 1.518), (.032, 1.495), (.032, 1.445), (.018, 1.425), (0, 1.424)])]
    G2 = [(x, [(a, b) for a, b in o]) for x, o in G]
    tmp = type("P", (), {})()
    from war import In
    q = In(g, T(0, y, 0))
    facet(q, G2, "frame")
    armour(q, G2, [(0, 0), (1, 0), (0, 1), (1, 1), (0, 2), (1, 2), (0, 3), (1, 3)], .008, .005, bolt=.004)
    mz = barrel(q, (x0 + .43, 0, 1.470), .0135, .95, rings=6, brake=True)
    q.add(cyl(.008, .60, .001, 12), T(x0 + .72, 0, 1.440) @ AX["x"], "steel")
    for k in range(3):
        q.add(box((.022, .030, .060), .003, 1), T(x0 + .56 + .15 * k, 0, 1.452), "gun")
    for k in range(3):  # flasks of toxin
        m = T(x0 + .10 + .10 * k, 0, 1.565) @ R("y", -14)
        q.add(lathe([(0, 0), (.020, 0), (.022, .004), (.022, .012), (.017, .016), (0, .016)], 18), m, "brass")
        q.add(lathe([(0, .012), (.016, .014), (.017, .02), (.017, .070), (.012, .082), (0, .084)], 18), m, "glow")
        q.add(lathe([(0, .080), (.013, .080), (.015, .086), (.015, .098), (.008, .104), (0, .104)], 16), m, "steel")
    hoses(g, [(x0 + .30, y, 1.60), (x0 + .20, y + .06, 1.62), (x0 + .02, y + .05, 1.58), (x0 - .06, y + .03, 1.55)], .007, 1, ribs=.009)
    M.part("Muzzle", (mz[0], y, mz[2]), "HandR")
    M.muzzles = [("HandR", (mz[0] - .03, y, mz[2]))]
    M.arms = {s: ("UpperArm" + s, "Forearm" + s, "Hand" + s) for s in "LR"}
    M.spins = {}
    for n, at, p in (("Fx_Eye", (.23, 0, 2.42), "Head"), ("Fx_Core", (.27, 0, 1.90), "Torso"), ("Fx_Hand", (wr[0] + .16, wr[1], wr[2]), "HandL"), ("Fx_Spark_1", (.1, .2, 1.95), "Torso"), ("Fx_Spark_2", (0, -.2, 1.8), "Torso"), ("Fx_Smoke_1", (-.25, .06, 2.1), "Torso"), ("Fx_Smoke_2", (-.25, -.06, 2.0), "Torso"),
                     ("Fx_Fire_1", (-.2, 0, 1.95), "Torso"), ("Fx_Leak_1", (.1, .18, 1.1), "ThighL"), ("Fx_Leak_2", (-.1, -.18, .7), "ShinR")):
        M.part(n, at, p)
    M.seams, M.seam, M.rivets, M.under = [("Torso", 2, 1.90)], .0016, .028, ["Torso"]
    M.mass = 320
    M.solid = {"torso": ["Torso"], "head": ["Head"], "arm": ["UpperArmL"], "forearm": ["ForearmL"], "hand": ["HandL"], "gun": ["HandR"], "leg": ["ThighL"], "shin": ["ShinL", "MetaL"], "foot": ["FootL"], "hips": ["Hips", "RobeF", "RobeBL", "RobeBR", "RobeSL", "RobeSR"]}
    return M


def motion(K):
    import math
    import motion as m
    # it carries itself upright and still; the gun hangs low, the open hand leads
    calm = dict(aRp=26, aRz=-.10, aRx=-.10, aLp=8, aLz=-.05, aLx=-.06)
    alert = dict(hz=-.05, tp=3, np=-2, aRp=0, aRz=.10, aRx=.02, aRy=.10, aLx=.10, aLz=.06, aLy=-.14, aLp=-6, fLx=.07, fRx=-.09)
    S = dict(calm=calm, alert=alert, push=.8, legscale=1.5, death_drop=-1.02, death_roll=14, death_pitch=14, splay=dict(fLx=.24, fRx=-.24, fLy=.12, fRy=-.10, aLz=.25, aRz=.26, aLx=.10, aRp=-8),
             walk=dict(period=1.0, speed=1.6, duty=.60, lift=.15, drop=-.05, bob=.014, sway=.018, lean=2, roll=1.4, twist=4, arm=.03, narrow=.07, heel=28, strike=4, nod=.8),
             run=dict(period=.60, speed=3.2, duty=.38, lift=.24, drop=-.10, bob=.026, sway=.010, lean=9, roll=1.5, twist=5, arm=.05, narrow=.08, heel=32, strike=4, nod=1.2))
    C, al0, shot, gait = m.biped(S)
    C["Attack"] = shot([(.24, dict(tw=24, hw=6, aLx=-.10, aLz=.26, aLp=-50, tp=-4)), (.40, dict(tw=-24, hw=-6, hx=.09, hz=-.04, tp=10, aLx=.22, aLz=.02, aLp=10)), (.54, dict(tw=-28, hw=-6, hx=.09, hz=-.04, tp=11, aLx=.14, aLz=-.12, aLp=24)), (.86, dict(tw=-5, tp=2))], 1.15, strike=.40)
    aim_ = dict(hz=-.05, tw=-10, aRx=.06, aRz=.30, aRy=.05, aLx=.12, aLz=.18, aLy=-.18, nw=8)
    C["Aim"] = ((lambda t: m.add(al0, aim_, dict(aRz=.003 * m.wave(t, 2.0)))), 2.0, True, {})
    C["Shoot"] = shot([(.02, aim_), (.06, m.add(aim_, dict(aRx=-.10, aRp=-7, hx=-.03, tp=-4, tw=-4))), (.22, m.add(aim_, dict(aRx=-.03, aRp=-2, hx=-.01))), (.5, aim_)], .9)
    # waking the dead: the hand goes up open, the crown shivers, it holds; at four seconds it closes the fist and pulls
    lift = dict(aLx=.16, aLz=.62, aLy=.10, aLp=-70, tp=-7, np=-12, aRz=-.10, aRp=22, hz=.05)
    C["Raise"] = shot([(.7, m.scale(lift, .7)), (1.4, lift), (2.4, m.add(lift, dict(aLz=.03, np=-3))), (3.7, m.add(lift, dict(aLz=.05, hz=.02, np=-5))), (4.0, m.add(lift, dict(aLz=-.10, aLx=.06, aLp=30, tp=8, np=10, hz=-.09))), (4.5, m.scale(lift, .2))], 5.2, strike=4.0)
    # the long jump: crouch half a second, gone; it lands on bent legs
    tuck = dict(fLx=-.10, fRx=.06, fLz=.42, fRz=.36, fLp=30, fRp=24)
    C["Charge"] = shot([(.42, dict(hz=-.36, tp=14, np=-10, aLx=-.10, aRx=-.10)), (.52, dict(hz=.02, tp=6, fLp=26, fRp=26)), (.75, m.add(tuck, dict(hz=.10, tp=10))), (1.05, dict(hz=.02, fLx=.10, fRx=.05, tp=2)), (1.18, dict(hz=-.34, tp=16, np=-12)), (1.40, dict(hz=-.20, tp=8))], 1.8, strike=1.12)
    C["Dodge_Back"] = C["Charge"]
    C["Stomp_Downed"] = shot([(.32, dict(fRz=.42, fRx=.32, hx=-.02, hp=-5, tp=-3)), (.50, dict(fRz=.46, fRx=.36, hx=-.01, hp=-6, tp=-3)), (.62, dict(fRz=0, fRx=.40, hx=.11, hz=-.10, tp=10)), (.84, dict(fRx=.40, hx=.11, hz=-.10, tp=11)), (1.05, dict(fRz=.10, fRx=.18, hx=.03))], 1.35, strike=.62)
    return C
