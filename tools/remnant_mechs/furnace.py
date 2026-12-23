"""Mech_Furnace (RimWorld's diabolus): a siege beast on four legs built round a sun in a bottle. The great bore in its chest throws a
ball of light that leaves nothing; a charge blaster rides on its back between razor fins. 3.7 m tall."""
import math
from mathutils import Vector
from kit import AX, MIRROR, R, T, box, cut, cyl, lathe, moved, prism, tube
from family import guts, hoses, joint, piston, super_surface, vent
from war import armour, around, barrel, endcap, facet, fins, machine, redeye, same_leg, slab, walking_leg

HULL = [(-1.55, [(0, 2.10), (.22, 2.08), (.42, 1.92), (.38, 1.70), (.18, 1.52), (0, 1.50)]),
        (-.95, [(0, 2.62), (.36, 2.56), (.78, 2.20), (.72, 1.72), (.34, 1.34), (0, 1.32)]),
        (-.20, [(0, 2.92), (.48, 2.84), (1.02, 2.38), (.94, 1.74), (.44, 1.24), (0, 1.22)]),
        (.55, [(0, 2.80), (.50, 2.72), (1.00, 2.30), (.92, 1.68), (.46, 1.22), (0, 1.20)]),
        (1.05, [(0, 2.48), (.40, 2.44), (.78, 2.16), (.74, 1.66), (.40, 1.34), (0, 1.32)])]


def build():
    M = machine("Mech_Furnace", chips=.07, mud=.8, dirt=.95)
    M.legs = {}
    h = M.part("Hips", (0, 0, 1.9))
    facet(h, HULL)
    armour(h, HULL, [(0, 0), (0, 1), (0, 2), (0, 3), (1, 3), (2, 3), (3, 3)], .045, .016, bolt=.016, lift=.01)
    armour(h, HULL, [(0, 4), (1, 4), (2, 4), (3, 4)], .030, .016, "paint2", bolt=.012)
    endcap(h, HULL[0], -1)
    f = super_surface([(-1.5, .40, 1.55, 2.05), (-.95, .74, 1.36, 2.58), (-.2, .98, 1.26, 2.88), (.55, .96, 1.24, 2.76), (1.05, .76, 1.34, 2.46)], 3.0)
    guts(h, f, -.9, 1.0, 20, 80, 8, 34, -.05, sym=True, wires=8)
    guts(h, f, -.9, .5, -25, 15, 9, 26, -.05, sym=True, wires=5)
    for i, below in ((1, .85), (2, .65), (3, .4)):  # shoulder and flank plates that go one after the other
        for s in (1, -1):
            p = M.part(f"Shed_Flank{i}{'L' if s > 0 else 'R'}", (HULL[i][0] + .3, s * .9, 2.4), "Hips", shed=round(below - (0 if s > 0 else .1), 2))
            armour(p, HULL, [(i, 0), (i, 1)], .060, .018, side=s, lift=.03, bolt=.018, clip=.10)
            armour(p, HULL, [(i, 2)], .045, .018, side=s, lift=.025, bolt=.016, clip=.10, split=2)
    # razor fins: a spine of blades down the back, and a pair off each shoulder
    for k, (x, z, b) in enumerate(((-1.15, 2.42, .52), (-.80, 2.68, .74), (-.42, 2.86, .92))):
        for s in (-1, 1):
            m = T(x, s * (.17 + .05 * k), z) @ R("x", -s * (12 + 5 * k)) @ R("y", -26)
            h.add(prism([(-.20, -.10), (.20, -.10), (.13, b * .5), (-.14, b), (-.20, b * .98), (-.13, b * .45)], .034, .006, 2), m, "armour")
            h.add(prism([(-.215, 0), (-.135, b * .45), (-.205, b * .98), (-.150, b), (-.09, b * .45), (-.165, 0)], .016, .002, 1), m, "steel")
            h.add(box((.44, .10, .10), .012, 2), m @ T(0, 0, -.05), "gun")
    # exhausts: four pipes, burnt, raked back
    for s in (-1, 1):
        for k in (0, 1):
            m = T(-1.10 - .24 * k, s * (.50 - .08 * k), 2.28 - .20 * k) @ R("x", -s * 26) @ R("y", -38)
            h.add(lathe([(0, 0), (.105, 0), (.115, .02), (.115, .10), (.090, .13), (.090, .52), (.105, .54), (.105, .60), (.094, .62), (.072, .62), (.072, .30), (0, .30)], 26), m, "castiron")
            for j in range(4):
                h.add(lathe([(.088, 0), (.108, .006), (.108, .024), (.088, .030)], 26), m @ T(0, 0, .18 + .08 * j), "steel")
            h.add(lathe([(.070, .612), (.0725, .44), (.0725, .31), (0, .31)], 20), m, "soot")
    M.fx["exhaust"] = [(-1.45, s * .68, 2.75) for s in (-1, 1)]
    # ---- the bore ----
    C = (1.02, 0, 1.86)
    X = T(*C) @ AX["x"]
    c = M.part("Bore", (.95, 0, 1.86), "Hips")
    c.add(lathe([(0, -.10), (.58, -.10), (.60, -.06), (.60, .10), (.55, .14), (.55, .20), (.585, .22), (.585, .30), (.52, .36), (.50, .52), (.53, .54), (.53, .64), (.50, .67), (.42, .67), (.395, .62), (.37, .40), (.33, .16), (0, .14)], 64), X, "castiron")
    for z, r in ((.17, .575), (.44, .535)):  # coils
        for k in range(5):
            c.add(lathe([(r - .03, -.012), (r + .012, -.010), (r + .012, .010), (r - .03, .012)], 56), X @ T(0, 0, z + (k - 2) * .028), "brass" if k % 2 else "gun")
    for k in range(6):  # six jaws round the mouth
        m = T(*C) @ R("x", 60 * k + 30)
        c.add(prism([(.02, .56), (.34, .60), (.66, .55), (.90, .43), (.92, .39), (.66, .43), (.34, .48), (.02, .48)], .24, .016, 2), m, "armour")
        c.add(prism([(.10, .605), (.36, .635), (.62, .59), (.62, .565), (.36, .60), (.10, .58)], .13, .008, 2), m, "paint2")
        for x in (.14, .30, .52):
            for y in (-.09, .09):
                c.bolt(m @ T(x, y, .60 if x < .5 else .585), .015, .012)
        c.add(prism([(.62, .43), (.905, .388), (.90, .378), (.62, .41)], .15, .004, 1), m, "steel")
    # the sun inside, behind a cage of eight bars
    from kit import lathe as la
    c.add(la([(0, .52), (.10, .50), (.19, .44), (.245, .35), (.26, .26), (.245, .18), (0, .15)], 40), X, "eye")
    for k in range(8):
        c.add(tube([(1.18 + .02, .34 * math.sin(k * math.pi / 4), 1.86 + .34 * math.cos(k * math.pi / 4)), (1.44, .32 * math.sin(k * math.pi / 4), 1.86 + .32 * math.cos(k * math.pi / 4)), (1.60, .17 * math.sin(k * math.pi / 4), 1.86 + .17 * math.cos(k * math.pi / 4)), (1.64, .05 * math.sin(k * math.pi / 4), 1.86 + .05 * math.cos(k * math.pi / 4))], .016, 8, 4), None, "gun")
    c.add(la([(0, 0), (.075, 0), (.085, .015), (.085, .05), (.05, .075), (0, .08)], 24), T(1.60, 0, 1.86) @ AX["x"], "gun")
    for s in (-1, 1):  # feed pipes as thick as an arm
        hoses(h, [(.55, s * .60, 1.40), (.85, s * .82, 1.36), (1.12, s * .78, 1.50), (1.16, s * .60, 1.66)], .040, 2, ribs=.03)
        hoses(h, [(.60, s * .42, 2.66), (.92, s * .62, 2.62), (1.14, s * .62, 2.40), (1.16, s * .50, 2.22)], .034, 2, ribs=.03)
    M.part("Fx_Cannon", (1.95, 0, 1.86), "Bore")
    # ---- head: a low horned visor over the bore ----
    hd = M.part("Head", (.86, 0, 2.62), "Hips")
    hd.lathe([(0, 0), (.20, 0), (.22, .02), (.22, .07), (.17, .10), (0, .10)], (.86, 0, 2.52), "z", "gun", 36)
    H2 = [(.52, [(0, 2.90), (.16, 2.89), (.27, 2.80), (.25, 2.70), (.14, 2.62), (0, 2.62)]), (.90, [(0, 2.96), (.20, 2.94), (.36, 2.82), (.33, 2.68), (.18, 2.58), (0, 2.58)]), (1.34, [(0, 2.74), (.12, 2.735), (.25, 2.69), (.24, 2.62), (.12, 2.56), (0, 2.56)])]
    facet(hd, H2)
    armour(hd, H2, [(0, 0), (1, 0), (0, 1), (1, 1), (0, 2)], .030, .010, bolt=.010, lift=.006)
    for s in (-1, 1):
        hd.add(prism([(-.14, -.05), (.16, -.06), (.10, .08), (-.16, .30), (-.52, .52), (-.76, .56), (-.50, .40), (-.24, .16)], .075, .012, 2), T(.88, s * .33, 2.82) @ R("x", -s * 24), "armour")
        hd.add(prism([(-.30, .325), (-.52, .455), (-.76, .56), (-.52, .49), (-.28, .37)], .082, .003, 1), T(.88, s * .33, 2.82) @ R("x", -s * 24), "steel")
        for k in range(3):
            redeye(hd, T(1.20 - .13 * k, s * (.275 + .040 * k), 2.665) @ R("z", s * 38) @ R("y", 88), .030 - .004 * k)
    vent(hd, T(1.352, 0, 2.63) @ R("y", 90) @ R("z", 90), .20, .09, 4, .02)
    # ---- the charge blaster on its back ----
    tb = (.10, 0, 2.92)
    h.lathe([(0, 0), (.30, 0), (.33, .03), (.33, .10), (.27, .13), (0, .13)], tb, "z", "gun", 44)
    t = M.part("TurretYaw", (.10, 0, 3.05), "Hips")
    t.lathe([(0, 0), (.25, 0), (.27, .02), (.27, .07), (.22, .10), (0, .10)], (.10, 0, 3.05), "z", "steel", 40)
    for s in (-1, 1):
        t.add(prism([(-.24, 3.12), (.26, 3.12), (.20, 3.34), (.08, 3.48), (-.08, 3.48), (-.20, 3.36)], .060, .012, 2), T(.10, s * .225, 0), "armour")
        joint(t, (.12, s * .225, 3.36), .080, .10, bolts=7)
    t.add(box((.34, .42, .09), .015, 2), T(.08, 0, 3.17), "frame")
    g = M.part("Gun", (.12, 0, 3.36), "TurretYaw")
    G = [(-.36, [(0, 3.50), (.08, 3.49), (.14, 3.44), (.14, 3.30), (.08, 3.25), (0, 3.25)]), (.14, [(0, 3.54), (.10, 3.53), (.17, 3.46), (.17, 3.28), (.09, 3.21), (0, 3.21)]), (.50, [(0, 3.48), (.08, 3.47), (.13, 3.42), (.13, 3.31), (.08, 3.26), (0, 3.26)])]
    facet(g, G)
    armour(g, G, [(0, 0), (1, 0), (0, 1), (1, 1), (0, 2), (1, 2), (0, 3), (1, 3)], .018, .008, bolt=.008)
    fins(g, T(-.375, 0, 3.375) @ R("y", -90), .20, .22, 9, .06)
    for s in (-1, 1):
        barrel(g, (.46, s * .070, 3.37), .036, .88, rings=5)
    g.add(box((.10, .24, .11), .012, 2), T(.86, 0, 3.37), "armour")
    M.part("Muzzle", (1.36, 0, 3.37), "Gun")
    M.muzzles = [("Gun", (1.32, s * .07, 3.37)) for s in (-1, 1)] + [("Bore", (1.92, 0, 1.86))]
    # ---- legs like bridge piers ----
    walking_leg(M, "1L", (.55, .86, 1.92), 40, (.62, 2.34), (.98, .36), .32, (.86, .72, .34, 3), shed=.7, thick=.05, spike=.26, pins=(.02, .13))
    same_leg(M, "1L", "2L", around((.55, .86), 40, (-.72, .76), 138))
    for k in "12":
        same_leg(M, k + "L", k + "R", MIRROR)
    M.arms = {}
    M.spins = {"Bore": "x", "Gun": "y", "TurretYaw": "z"}
    for n, at, p in (("Fx_Eye", (1.2, 0, 2.7), "Head"), ("Fx_Core", (1.3, 0, 1.86), "Bore"), ("Fx_Spark_1", (.2, .95, 2.2), "Hips"), ("Fx_Spark_2", (-.5, -.9, 2.1), "Hips"), ("Fx_Spark_3", (.9, .6, 1.5), "Hips"), ("Fx_Smoke_1", (-1.5, .68, 2.80), "Hips"), ("Fx_Smoke_2", (-1.5, -.68, 2.80), "Hips"),
                     ("Fx_Fire_1", (-1.0, 0, 2.6), "Hips"), ("Fx_Fire_2", (.3, .5, 2.7), "Hips"), ("Fx_Leak_1", (.3, .5, 1.3), "Hips"), ("Fx_Leak_2", (-.6, -.5, 1.3), "Hips")):
        M.part(n, at, p)
    M.seams, M.under = [], ["Hips"]
    M.mass = 5200
    M.footprint = ("Hips", "Thigh1L", "Thigh1R", "Thigh2L", "Thigh2R")
    M.solid = {"torso": ["Hips"], "head": ["Head"], "bore": ["Bore"], "gun": ["TurretYaw", "Gun"], "leg": ["Thigh1L"], "shin": ["Shin1L"], "foot": ["Foot1L"]}
    return M


def motion(K):
    import math
    import moves as q
    S = dict(k=1.9, heavy=.8, alert=dict(hz=-.08, hp=1.5), belly=-1.10, head=16, kick=.35, walk=(1.60, 1.2, .72, .30), run=(1.0, 2.4, .62, .42), lean=2)
    C, al0, shot = q.walker(S, q.QUAD, q.AMBLE)
    # the great shot: it digs in, the bore winds up and shakes, seven and a half seconds; then the whole beast is thrown back
    dig = {"f1Lx": .10, "f1Rx": .10, "f2Lx": -.16, "f2Rx": -.16}

    def charge(t):
        u = min(t / 7.5, 1.0)
        s = u ** 2
        sh = s * .012 * math.sin(t * math.tau * 9)
        return q.add(al0, q.scale(dig, q.ease(t / 1.0)), {"hz": -.22 * q.ease(t / 1.2) + sh, "hy": sh * .7, "hp": 2.0 * q.ease(t / 1.2), "s:Bore": -540 * u ** 3, "np": -6 * u})
    C["Cannon_Charge"] = (charge, 7.5, False, {})
    end = charge(7.5)
    f = q.track([(0, end), (.08, q.add(end, dict(hx=-.42, hp=-8, hz=.10, np=10))), (.35, q.add(end, dict(hx=-.50, hp=-4, hz=-.06, np=4))), (.9, q.add(end, dict(hx=-.30, hz=-.04))), (1.8, q.add(al0, {"s:Bore": -540}))])
    C["Cannon_Fire"] = (f, 1.8, False, {})
    # the skirt of fire: it crouches, then stands tall as the vents blow
    C["Fire_Burst"] = shot([(1.6, dict(hz=-.45, hp=2, np=8)), (2.9, dict(hz=-.50, hp=2, np=10)), (3.05, dict(hz=.16, hp=-3, np=-8)), (3.4, dict(hz=.10, hp=-2)), (3.9, dict(hz=-.03))], 4.4, strike=3.0)
    return C
