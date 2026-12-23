"""Mech_Searer (RimWorld's tesseron): a lean two-legged machine whose head is the weapon, a cage inside a cage round a burning
crystal that draws a cutting beam across a line of people. 2.1 m tall."""
import math
from mathutils import Vector
from kit import AX, R, T, box, cut, cyl, lathe, moved, prism, tube
from family import eye, guts, hoses, joint, mirror, piston, super_surface, vent
from war import arm, armour, barrel, bird_leg, bird_pair, facet, fins, machine, lid, redeye, slab

TORSO = [(-.22, [(0, 1.66), (.09, 1.66), (.17, 1.60), (.13, 1.45), (.06, 1.34), (0, 1.33)]),
         (-.08, [(0, 1.73), (.15, 1.72), (.25, 1.62), (.17, 1.42), (.075, 1.25), (0, 1.24)]),
         (.12, [(0, 1.70), (.15, 1.69), (.24, 1.60), (.16, 1.42), (.070, 1.28), (0, 1.27)]),
         (.34, [(0, 1.57), (.045, 1.565), (.085, 1.53), (.060, 1.47), (.030, 1.42), (0, 1.41)])]


def cage(p, c, h, t, mat, taper=.72, long=1.25):
    """An open box frame about c, narrowing to the front: twelve square bars, corner knuckles."""
    from mathutils import Vector
    V = lambda x, y, z: Vector(c) + Vector((x * h * long, y * h * (taper if x > 0 else 1), z * h * (taper if x > 0 else 1)))
    from family import aim
    for a in range(3):
        for s in (-1, 1):
            for u in (-1, 1):
                v0, v1 = [s, u], [s, u]
                v0.insert(a, -1), v1.insert(a, 1)
                m, L = aim(V(*v0), V(*v1))
                p.add(box((t, t, L), t * .16, 2), m @ T(0, 0, L / 2), mat)
                for w in (0, 90) if t > .02 else ():  # a groove milled in each side, sleeves and a pin
                    p.add(box((t * 1.03, t * .30, L * .50), t * .04, 1), m @ T(0, 0, L / 2) @ R("z", w), "soot")
                for w in (.20, .80):
                    p.add(box((t * 1.24, t * 1.24, L * .05), t * .1, 1), m @ T(0, 0, L * w), "paint2" if t > .02 else "gun")
    for x in (-1, 1):
        for y in (-1, 1):
            for z in (-1, 1):
                p.add(box((t * 1.6,) * 3, t * .3, 2), T(*V(x, y, z)), "gun")
                for ax, k in (("x", x), ("y", y), ("z", z)):
                    p.bolt(T(*V(x, y, z)) @ AX[ax if k > 0 else "-" + ax] @ T(0, 0, t * .82), t * .34, t * .2)


HEADMOVE = T(.08, 0, -.01)


def build():
    M = machine("Mech_Searer", mud=.35)
    h = M.part("Hips", (0, 0, 1.04))
    h.add(prism([(-.12, 1.00), (-.08, .92), (.08, .90), (.14, .98), (.13, 1.08), (.06, 1.13), (-.07, 1.13), (-.13, 1.08)], .17, .008, 2), None, "frame")
    h.cyl(.062, .30, (0, 0, 1.03), "y", "gun", .005, 30)
    h.lathe([(0, -.05), (.075, -.05), (.085, -.035), (.085, -.01), (.070, 0), (.070, .02), (.085, .03), (.085, .05), (0, .06)], (0, 0, 1.15), "z", "steel", 34)
    h.add(slab([(.150, .085, 1.08), (.150, -.085, 1.08), (.165, -.055, .90), (.165, .055, .90)], .016, .005, .15, (1, 0, 0)), None, "armour")
    h.add(slab([(-.140, .075, 1.09), (-.140, -.075, 1.09), (-.130, -.045, .90), (-.130, .045, .90)], .014, .005, .15, (-1, 0, 0)), None, "armour")
    for s in (-1, 1):
        h.add(slab([(-.09, s * .100, 1.10), (.10, s * .100, 1.10), (.07, s * .092, .96), (-.06, s * .092, .96)], .010, .003, .15, (0, s, 0)), None, "paint2")
        lid(h, T(.01, s * .108, 1.045) @ AX["y" if s > 0 else "-y"], .080, .070, .006, "gun")
    lid(h, T(.176, 0, 1.005) @ R("y", 84.5) @ R("z", 90), .072, .100, .007, "paint2")
    lid(h, T(-.150, 0, 1.010) @ R("y", -93) @ R("z", 90), .070, .090, .006, "gun")
    t = M.part("Torso", (0, 0, 1.17), "Hips")
    facet(t, TORSO)
    armour(t, TORSO, [(0, 0), (0, 1), (0, 2), (0, 3), (1, 3), (2, 2), (2, 3)], .016, .007, bolt=.0065)
    armour(t, TORSO, [(1, 4), (2, 4)], .012, .007, "paint2", bolt=0)
    f = super_surface([(-.21, .13, 1.36, 1.65), (-.08, .20, 1.27, 1.72), (.12, .19, 1.30, 1.69), (.33, .07, 1.42, 1.56)], 3.0)
    guts(t, f, -.09, .09, 25, 80, 3, 12, -.012, sym=True)
    for n, s in (("Shed_ChestL", 1), ("Shed_ChestR", -1)):
        p = M.part(n, (.18, s * .14, 1.58), "Torso", shed=.75 if s > 0 else .5)
        armour(p, TORSO, [(2, 0), (2, 1)], .020, .007, side=s, lift=.012)
        p = M.part(n.replace("Chest", "Side"), (0, s * .2, 1.5), "Torso", shed=.55 if s > 0 else .35)
        armour(p, TORSO, [(1, 0), (1, 1), (1, 2)], .018, .007, side=s, lift=.012)
    # a bare spine and two rams between chest and hips
    for k in range(4):
        t.lathe([(0, -.014), (.034, -.014), (.040, -.006), (.040, .006), (.034, .014), (0, .014)], (.0, 0, 1.165 + .026 * k), "z", "steel" if k % 2 else "gun", 20)
    hoses(t, [(.02, .055, 1.12), (.05, .075, 1.19), (.05, .085, 1.27), (.04, .10, 1.33)], .010, 3, sym=True)
    vent(t, T(.20, .125, 1.40) @ R("z", 32) @ R("y", 104) @ R("z", 90), .07, .05, 4, .012)
    vent(t, T(.20, -.125, 1.40) @ R("z", -32) @ R("y", 104) @ R("z", 90), .07, .05, 4, .012)
    # heat: two capacitor stacks behind the shoulders, hoses up into the head
    for s in (-1, 1):
        t.add(lathe([(0, 0), (.040, 0), (.046, .01), (.046, .05), (.038, .06), (.038, .08), (.046, .09), (.046, .14), (.038, .15), (.038, .17), (.044, .18), (.044, .23), (.030, .25), (0, .25)], 24), T(-.20, s * .115, 1.50) @ R("y", -24), "castiron")
        t.add(lathe([(.030, .24), (.034, .24), (.034, .30), (.026, .31), (.022, .30), (.022, .25), (0, .25)], 18), T(-.20, s * .115, 1.50) @ R("y", -24), "soot")
        fins(t, T(-.262, s * .055, 1.46) @ R("y", -90), .16, .075, 7, .040)
        hoses(t, [(-.12, s * .07, 1.68), (-.15, s * .09, 1.78), (-.09, s * .075, 1.86), (-.03, s * .045, 1.88)], .010, 2, ribs=.012)
    t.lathe([(0, 0), (.085, 0), (.095, .012), (.095, .035), (.080, .045), (.070, .075), (.060, .080), (.060, .12), (0, .12)], (.09, 0, 1.66), "z", "gun", 34)

    # ---- the head: a yoke that turns, a cage in a cage that nods ----
    hd = M.part("Head", (.01, 0, 1.78), "Torso")
    hd.lathe([(0, 0), (.068, 0), (.074, .010), (.074, .035), (.060, .045), (0, .045)], (.01, 0, 1.775), "z", "steel", 30)
    hd.add(prism([(-.10, 1.80), (.10, 1.80), (.13, 1.83), (.08, 1.86), (-.08, 1.86), (-.13, 1.84)], .22, .008, 2), None, "frame")
    for s in (-1, 1):
        hd.add(prism([(-.07, 1.80), (.08, 1.80), (.075, 1.93), (.045, 1.99), (-.035, 1.99), (-.065, 1.92)], .030, .006, 2), T(0, s * .235, 0), "armour")
        hd.add(prism([(-.06, 1.80), (.07, 1.80), (.07, 1.86), (-.06, 1.86)], .14, .005, 1), T(0, s * .165, 0), "frame")
        lid(hd, T(.003, s * .251, 1.855) @ AX["y" if s > 0 else "-y"], .085, .070, .006, "paint2", 2)
        joint(hd, (.005, s * .235, 1.95), .046, .062, bolts=6)
    em = M.part("Emitter", (.005, 0, 1.95), "Head")
    c = (.05, 0, 1.95)
    cage(em, c, .165, .026, "armour", .66, 1.35)
    cage(em, (.07, 0, 1.95), .088, .014, "steel", .62, 1.45)
    for a in (45, 135, 225, 315):  # struts from the inner cage to the outer
        em.add(box((.012, .012, .13), .002, 1), T(-.10, 0, 1.95) @ R("x", a) @ T(0, 0, .165), "gun")
        em.add(box((.010, .010, .09), .002, 1), T(.20, 0, 1.95) @ R("x", a) @ T(0, 0, .112), "gun")
    em.add(prism([(-.06, -.05), (.05, -.05), (.06, 0), (.05, .05), (-.06, .05)], .10, .006, 2), T(-.16, 0, 1.95), "frame")
    em.lathe([(0, 0), (.055, 0), (.062, .01), (.062, .035), (.040, .05), (.032, .075), (0, .075)], (-.12, 0, 1.95), "x", "gun", 24)
    # the crystal: a long eight-sided bar, white hot in the middle
    em.add(lathe([(0, 0), (.026, .035), (.034, .10), (.030, .20), (.012, .27), (0, .285)], 8), T(-.055, 0, 1.95) @ AX["x"], "eye", smooth=False)
    for x, r in ((-.02, .052), (.07, .050), (.15, .044)):
        em.add(lathe([(r, -.007), (r * 1.22, -.007), (r * 1.22, .007), (r, .007), (r, -.007)], 28), T(x, 0, 1.95) @ AX["x"], "brass")
    # four blades that throw the beam
    for a in (0, 90, 180, 270):
        # each a black carrier with two lapped plates, a cooling pipe, pins and a steel lip
        B = T(.02, 0, 1.95) @ R("x", a + 45)
        em.add(prism([(-.13, .200), (.10, .195), (.40, .082), (.465, .050), (.455, .045), (.30, .080), (.06, .155), (-.13, .175)], .020, .003, 2), B, "gun")
        em.add(prism([(-.14, .214), (.05, .211), (.09, .196), (.09, .182), (-.14, .196)], .038, .004, 2), B, "armour")
        em.add(prism([(.10, .204), (.27, .143), (.29, .118), (.10, .182)], .032, .004, 2), B, "armour")
        em.add(prism([(.29, .130), (.42, .078), (.43, .064), (.30, .108)], .026, .003, 2), B, "paint2")
        em.add(tube([(-.10, .016, .170), (.06, .016, .150), (.20, .015, .108), (.31, .012, .074)], .0045, 7, 4), B, "steel")
        for x, z in ((-.10, .190), (.05, .182), (.14, .172), (.25, .134)):
            em.add(cyl(.0055, .044, .001, 8), B @ T(x, 0, z) @ AX["y"], "steel")
        em.add(prism([(.26, .108), (.45, .053), (.448, .045), (.26, .094)], .012, .001, 1), B, "steel")
    em.lathe([(.034, 0), (.050, 0), (.056, .012), (.056, .04), (.046, .055), (.034, .055), (.034, 0)], (.30, 0, 1.95), "x", "soot", 26)
    for s in (-1, 1):
        redeye(em, T(-.02, s * .135, 2.135) @ R("y", 70), .020)
    M.part("Muzzle", (.50, 0, 1.95), "Emitter")
    M.muzzles = [("Muzzle", (.46, 0, 1.95))]
    for q in ("Head", "Emitter", "Muzzle"):  # carried low and forward, like a hunting bird's
        moved(M.parts[q].bm, HEADMOVE)
        M.parts[q].pivot = HEADMOVE @ M.parts[q].pivot
    M.muzzles = [("Muzzle", tuple(HEADMOVE @ Vector((.46, 0, 1.95))))]

    # ---- arms: thin, folded, ending in three hooks ----
    sh, el, wr = (.0, .315, 1.60), (-.13, .39, 1.27), (.19, .34, 1.10)
    t.cyl(.045, .56, (0, 0, 1.60), "y", "gun", .004, 26)
    arm(M, sh, el, wr, .060, .012, pauldron=1.35)
    hn = M.part("HandL", wr, "ForearmL")
    hn.lathe([(0, 0), (.030, 0), (.036, .010), (.036, .040), (.028, .052), (0, .052)], (wr[0] + .015, wr[1], wr[2]), "x", "gun", 22)
    for a in (0, 125, 235):
        hn.add(prism([(0, .014), (.06, .052), (.15, .060), (.27, .004), (.275, -.006), (.15, .030), (.06, .022), (0, -.010)], .020, .003, 2), T(wr[0] + .05, wr[1], wr[2]) @ R("x", a), "steel")
        hn.add(cyl(.009, .026, .001, 10), T(wr[0] + .05, wr[1], wr[2]) @ R("x", a) @ T(.05, 0, .028) @ AX["y"], "gun")
    leg = bird_leg(M, (0, .165, 1.03), (.24, .200, .76), (-.20, .215, .44), (.03, .215, .105), .078, (.33, .19, .11, 2), .014, spur=.13)
    mirror(M, [n for n in M.parts if (n.endswith("L") or "L_" in n) and not n.startswith("Shed_Chest") and not n.startswith("Shed_Side") and n != "Foot_L"])
    M.part("Foot_R", (.06, -.215, 0), "FootR")
    bird_pair(M, leg)
    M.arms = {s: ("UpperArm" + s, "Forearm" + s, "Hand" + s) for s in "LR"}
    M.spins = {"Emitter": "y"}
    for n, at, p in (("Fx_Eye", (.18, 0, 2.11), "Emitter"), ("Fx_Core", (.16, 0, 1.94), "Emitter"), ("Fx_Spark_1", (.1, .2, 1.45), "Torso"), ("Fx_Spark_2", (0, -.2, 1.5), "Torso"), ("Fx_Smoke_1", (-.27, .115, 1.78), "Torso"), ("Fx_Smoke_2", (-.27, -.115, 1.78), "Torso"),
                     ("Fx_Fire_1", (-.2, 0, 1.55), "Torso"), ("Fx_Leak_1", (.1, .18, .8), "ThighL"), ("Fx_Leak_2", (-.1, -.18, .5), "ShinR")):
        M.part(n, at, p)
    M.seams, M.seam, M.rivets, M.under = [("Torso", 2, 1.44)], .0016, .028, ["Torso"]
    M.mass = 210
    M.solid = {"torso": ["Torso"], "head": ["Emitter"], "neck": ["Head"], "arm": ["UpperArmL"], "forearm": ["ForearmL"], "hand": ["HandL"], "leg": ["ThighL"], "shin": ["ShinL", "MetaL"], "foot": ["FootL"], "hips": ["Hips"]}
    return M


def motion(K):
    import math
    import motion as m
    calm = dict(aLx=-.03, aRx=-.03, aLz=.02, aRz=.02, aLp=18, aRp=18)
    alert = m.add(calm, dict(hz=-.075, hx=-.02, tp=9, np=-7, aLx=.05, aRx=.05, aLy=.04, aRy=-.04, aLz=.08, aRz=.08, aLp=-24, aRp=-24, fLx=.05, fRx=-.06))
    S = dict(calm=calm, alert=alert, push=1.1, legscale=1.3, death_drop=-.72, death_roll=15, death_pitch=12, splay=dict(fLx=.18, fRx=-.20, fLy=.10, fRy=-.08, aLz=.24, aRz=.20, aLx=.10, aRx=.08),
             walk=dict(period=.80, speed=1.7, duty=.58, lift=.14, drop=-.06, bob=.016, sway=.022, lean=5, roll=2, twist=5, arm=.05, narrow=.05, heel=28, strike=4),
             run=dict(period=.4667, speed=4.7, duty=.30, lift=.24, drop=-.10, bob=.034, sway=.010, lean=16, roll=2, twist=7, arm=.10, narrow=.06, heel=34, strike=4))
    C, al0, shot, gait = m.biped(S)
    C["Attack"] = shot([(.24, dict(tw=-30, hw=-8, tp=0, aRx=-.14, aRz=.22, aRp=-40, aLx=.05)), (.38, dict(tw=26, hw=8, tp=14, hx=.10, hz=-.05, aRx=.20, aRz=-.02, aRy=.10, aRp=20, aLx=-.08)), (.50, dict(tw=32, hw=8, tp=14, hx=.10, hz=-.05, aRx=.14, aRz=-.10, aRy=.16, aRp=34)), (.80, dict(tw=6, tp=3, hx=.02))], 1.05, strike=.38)
    C["AttackL"] = shot([(.24, dict(tw=30, hw=8, tp=0, aLx=-.14, aLz=.22, aLp=-40, aRx=.05)), (.38, dict(tw=-26, hw=-8, tp=14, hx=.10, hz=-.05, aLx=.20, aLz=-.02, aLy=-.10, aLp=20, aRx=-.08)), (.50, dict(tw=-32, hw=-8, tp=14, hx=.10, hz=-.05, aLx=.14, aLz=-.10, aLy=-.16, aLp=34)), (.80, dict(tw=-6, tp=3, hx=.02))], 1.05, strike=.38)
    # the beam: braces on bent legs, arms back like a runner's, and carries the cut across from one side to the other
    brace = dict(hz=-.08, hx=-.03, tp=5, aLx=-.16, aRx=-.16, aLz=.02, aRz=.02, fLx=.06, fRx=-.08)
    C["Aim"] = ((lambda t: m.add(al0, brace, dict(hz=.004 * m.wave(t, 2.0, 2)))), 2.0, True, {})
    C["Shoot"] = shot([(.06, m.add(brace, dict(nw=-9, hx=-.02))), (.75, m.add(brace, dict(nw=9, hx=-.03, tw=3))), (.95, m.scale(brace, .6))], 1.3)
    C["Stomp_Downed"] = shot([(.32, dict(fRz=.34, fRx=.30, hx=-.02, hp=-6, tp=-4, aLz=.08)), (.48, dict(fRz=.38, fRx=.34, hx=-.01, hp=-7, tp=-4, aLz=.08)), (.60, dict(fRz=0, fRx=.36, hx=.10, hz=-.08, tp=12)), (.80, dict(fRx=.36, hx=.10, hz=-.09, tp=13)), (1.0, dict(fRz=.10, fRx=.16, hx=.03))], 1.3, strike=.60)
    return C
