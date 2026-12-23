"""Mech_Gazer (RimWorld's cyclops): one enormous eye carried on four thin legs. It stares a target down for four seconds behind
closing shutters, then burns it with an unbroken stutter of beams. 1.55 m tall."""
import math
from kit import AX, R, T, box, cut, cyl, lathe, moved, prism, tube
from family import guts, hoses, joint, lens, piston, super_surface, vent
from war import armour, around, endcap, facet, fins, lid, machine, redeye, same_leg, slab, walking_leg
from kit import MIRROR

HULL = [(-.42, [(0, .98), (.09, .97), (.17, .91), (.16, .87), (.07, .79), (0, .78)]),
        (-.20, [(0, 1.08), (.13, 1.07), (.28, .95), (.26, .89), (.10, .72), (0, .71)]),
        (.08, [(0, 1.05), (.14, 1.04), (.27, .92), (.25, .86), (.10, .69), (0, .68)]),
        (.36, [(0, .90), (.05, .895), (.10, .86), (.09, .83), (.04, .78), (0, .775)])]


def build():
    M = machine("Mech_Gazer", wear=.2, mud=.25, glow=dict(scan="Metal046B", tile=.2, tint=(40, 22, 16), detail=.9, rough=.3, rvar=.5, bump=.0001, emit=(20, 4, 2)))
    M.legs = {}
    h = M.part("Hips", (0, 0, .85))
    facet(h, HULL)
    endcap(h, HULL[-1], 1, plates=False, r=.042)
    endcap(h, HULL[0], -1, plates=False, r=.062)
    armour(h, HULL, [(0, 0), (0, 1), (0, 2), (0, 3), (1, 3), (2, 2), (2, 3), (2, 1)], .016, .007, bolt=.006)
    armour(h, HULL, [(1, 4), (2, 4), (0, 4)], .010, .007, "paint2", bolt=0)
    f = super_surface([(-.40, .15, .80, .97), (-.22, .22, .70, 1.07), (.06, .23, .68, 1.04), (.23, .16, .73, .95)], 3.0)
    guts(h, f, -.20, .05, 25, 80, 5, 12, -.012, sym=True)
    for n, s in (("Shed_SideL", 1), ("Shed_SideR", -1)):
        p = M.part(n, (-.08, s * .2, .98), "Hips", shed=.75 if s > 0 else .5)
        armour(p, HULL, [(1, 0), (1, 1), (1, 2)], .018, .007, side=s, lift=.012)
    # tail: the power pack, finned, two exhausts
    h.add(prism([(-.60, .84), (-.42, .80), (-.40, .97), (-.50, 1.02), (-.60, .98)], .20, .010, 2), None, "frame")
    fins(h, T(-.51, 0, 1.00) @ R("y", -14), .15, .18, 9, .045)
    for s in (-1, 1):
        h.add(slab([(-.60, s * .105, .85), (-.43, s * .115, .82), (-.42, s * .115, .95), (-.58, s * .105, .97)], .012, .004, .14, (0, s, 0)), None, "armour")
        h.add(lathe([(0, 0), (.026, 0), (.030, .01), (.030, .05), (.024, .055), (.022, .10), (.018, .10), (.018, .04), (0, .04)], 18), T(-.60, s * .055, .90) @ AX["-x"] @ R("y", 12), "soot")
    # neck post
    h.lathe([(0, 0), (.095, 0), (.105, .012), (.105, .04), (.088, .05), (.080, .085), (.066, .09), (.066, .13), (0, .13)], (.05, 0, 1.03), "z", "gun", 36)
    hd = M.part("Head", (.05, 0, 1.13), "Hips")
    hd.lathe([(0, 0), (.080, 0), (.086, .010), (.086, .030), (.070, .040), (0, .040)], (.05, 0, 1.135), "z", "steel", 30)
    hd.add(prism([(-.12, 1.16), (.10, 1.15), (.14, 1.18), (.06, 1.22), (-.10, 1.22)], .30, .010, 2), None, "frame")
    for s in (-1, 1):  # the fork
        hd.add(prism([(-.12, 1.15), (.10, 1.15), (.10, 1.28), (.07, 1.40), (-.03, 1.40), (-.10, 1.28)], .032, .007, 2), T(-.02, s * .385, 0), "armour")
        hd.add(box((.16, .26, .05), .008, 2), T(-.02, s * .265, 1.185), "frame")
        lid(hd, T(-.03, s * .402, 1.225) @ AX["y" if s > 0 else "-y"], .11, .075, .007, "paint2", 2)
        joint(hd, (.0, s * .385, 1.33), .050, .075, bolts=7)
        hoses(hd, [(-.08, s * .20, 1.20), (-.20, s * .24, 1.22), (-.24, s * .20, 1.32), (-.20, s * .12, 1.36)], .011, 2, ribs=.012)
    # ---- the eye: a stepped drum, a lens as wide as a man's chest, eight shutters ----
    e = M.part("Eye", (0, 0, 1.33), "Head")
    C = T(0, 0, 1.33) @ AX["x"]
    e.add(lathe([(0, -.27), (.10, -.27), (.12, -.25), (.12, -.20), (.20, -.17), (.22, -.14), (.22, -.10), (.30, -.05), (.325, -.02), (.325, .04), (.335, .05), (.335, .13), (.320, .145), (.300, .145), (.288, .13), (.275, .07), (0, .05)], 56), C, "frame")
    for k in range(8):  # armour over the back of the drum
        a = 45 * k
        m = T(0, 0, 1.33) @ R("x", a)
        q = [(-.10, y, z) for y, z in ((.085, .232), (-.085, .232))] + [(.030, y, z) for y, z in ((-.128, .338), (.128, .338))]
        e.add(slab(q, .016, .005, .10, (-.6, 0, 1)), m, "armour" if k % 2 else "paint2")
        e.add(slab([(.045, .12, .333), (.045, -.12, .333), (.128, -.12, .333), (.128, .12, .333)], .014, .004, .16, (0, 0, 1)), m, "armour")
        for y in (-.095, .095):
            e.bolt(m @ T(.086, y, .349), .006, .005)
    e.add(lathe([(.278, .05), (.262, .075), (.262, .10), (.245, .105), (.240, .07), (.240, .05)], 56), C, "steel")
    e.add(lathe([(0, .120), (.06, .117), (.12, .106), (.18, .086), (.225, .062), (.238, .05), (0, .045)], 56), C, "glass")
    # in the glass: an iris of lapped blades round a hot core, and a ring of short glowing marks between milled ribs
    for k in range(12):
        e.add(slab([(.050, -.012, .1235), (.050, .014, .1235), (.112, .040, .1125), (.118, -.010, .1115)], .003, .0008, 0, (0, 0, 1)), C @ R("z", 30 * k) @ R("x", 5), "gun")
    e.add(lathe([(.046, .1215), (.050, .1265), (.056, .1255), (.056, .118), (.046, .118), (.046, .1215)], 40), C, "steel")
    e.add(lathe([(0, .133), (.018, .131), (.034, .126), (.046, .119), (.046, .105), (0, .105)], 32), C, "glow")
    for k in range(24):
        m = C @ R("z", 15 * k)
        e.add(box((.005, .026, .005), .001, 1), m @ T(.1585, 0, .0985) @ R("y", 20), "eye" if k % 6 else "steel")
        e.add(box((.052, .004, .006), .001, 1), m @ R("z", 7.5) @ T(.158, 0, .0985) @ R("y", 20), "gun")
    e.add(lathe([(.126, .1105), (.130, .1125), (.135, .1105), (.135, .102), (.126, .102), (.126, .1105)], 56), C, "steel")
    e.add(lathe([(.184, .0905), (.188, .0915), (.194, .0880), (.194, .080), (.184, .080), (.184, .0905)], 56), C, "steel")
    M.heat = [("glow", (.128, 0, 1.33), .050)]
    for k in range(16):  # small lenses round the rim
        m = C @ R("z", 22.5 * k + 11.25) @ T(.306, 0, .142)
        e.add(lathe([(0, .012), (.008, .010), (.014, .003), (.016, 0), (.020, 0), (.020, -.01), (0, -.01)], 14), m, "glass" if k % 4 else "eye")
    for k in range(8):  # eyelids on their hinges round the rim, open like petals
        a = math.radians(45 * k + 22.5)
        ry, rz = math.sin(a), math.cos(a)
        at = (.150, .315 * ry, 1.33 + .315 * rz)
        p = M.part(f"Lid{k + 1}", at, "Eye")
        m = T(*at) @ R("x", -(45 * k + 22.5))
        p.add(slab([(0, .100, .0), (0, -.100, .0), (.16, -.066, .070), (.36, -.006, .075), (.36, .006, .075), (.16, .066, .070)], .014, .004, 0, (-.4, 0, 1)), m, "armour")
        p.add(slab([(.02, .050, .012), (.02, -.050, .012), (.15, -.030, .070), (.15, .030, .070)], .022, .004, .12, (-.4, 0, 1)), m, "paint2" if k % 2 else "armour")
        p.add(prism([(.02, -.012), (.30, .052), (.30, .060), (.02, .010)], .012, .002, 1), m, "steel")
        for s in (-1, 1):  # a rib along each edge, a slot and pins
            p.add(slab([(.03, s * .088, .014), (.03, s * .074, .014), (.17, s * .046, .082), (.17, s * .058, .080)], .010, .002, 0, (-.4, 0, 1)), m, "armour")
            p.bolt(m @ T(.012, s * .070, .022) @ R("y", -24), .0062, .005)
            p.bolt(m @ T(.19, s * .032, .088) @ R("y", -8), .0045, .004)
        p.add(box((.06, .010, .006), .001, 1), m @ T(.085, 0, .066) @ R("y", -24), "soot")
        p.add(slab([(.20, -.022, .084), (.20, .022, .084), (.32, .006, .088), (.32, -.006, .088)], .007, .002, .05, (-.1, 0, 1)), m, "gun")
        p.add(cyl(.011, .20, .002, 12), m @ AX["y"], "steel")
    # sensors on top, and the drum's cooling loop
    e.add(box((.14, .16, .055), .010, 2), T(-.03, 0, 1.70), "frame")
    e.add(slab([(-.09, .075, 1.728), (-.09, -.075, 1.728), (.04, -.055, 1.728), (.04, .055, 1.728)], .012, .004, .15, (0, 0, 1)), None, "armour")
    for y in (-.045, .045):
        redeye(e, T(.040, y, 1.700) @ R("y", 90), .019)
    e.add(tube([(-.20, .10, 1.42), (-.26, .16, 1.38), (-.27, .16, 1.26), (-.20, .10, 1.22)], .012, 10, 5, .012), None, "cable", sym=True)
    M.part("Muzzle", (.17, 0, 1.33), "Eye")
    M.muzzles = []
    # ---- legs ----
    walking_leg(M, "1L", (.13, .19, .84), 38, (.34, 1.06), (.60, .10), .072, (.24, .15, .085, 3), shed=.55, thick=.012, spike=.10)
    same_leg(M, "1L", "2L", around((.13, .19), 38, (-.25, .18), 140))
    for k in "12":
        same_leg(M, k + "L", k + "R", MIRROR)
    M.arms = {}
    M.spins = {"Eye": "y", **{f"Lid{k + 1}": (0, math.cos(math.radians(45 * k + 22.5)), -math.sin(math.radians(45 * k + 22.5))) for k in range(8)}}
    for n, at, p in (("Fx_Eye", (.14, 0, 1.33), "Eye"), ("Fx_Core", (-.1, 0, .9), "Hips"), ("Fx_Spark_1", (0, .22, .95), "Hips"), ("Fx_Spark_2", (-.2, -.2, .9), "Hips"), ("Fx_Smoke_1", (-.62, .05, .93), "Hips"), ("Fx_Smoke_2", (-.5, 0, 1.05), "Hips"),
                     ("Fx_Fire_1", (-.5, 0, 1.0), "Hips"), ("Fx_Leak_1", (.1, .15, .72), "Hips"), ("Fx_Leak_2", (-.2, -.15, .72), "Hips")):
        M.part(n, at, p)
    M.seams, M.under = [], ["Hips"]
    M.mass = 190
    M.footprint = ("Hips", "Eye", "Thigh1L", "Thigh1R", "Thigh2L", "Thigh2R")
    M.solid = {"torso": ["Hips"], "head": ["Eye"], "neck": ["Head"], "leg": ["Thigh1L"], "shin": ["Shin1L"], "foot": ["Foot1L"]}
    return M


def motion(K):
    import math
    import moves as q
    lids = lambda a: {f"s:Lid{i + 1}": a for i in range(8)}
    S = dict(k=.75, heavy=.1, alert=q.add(dict(hz=-.05, hp=1), lids(10)), belly=-.52, head=34, kick=.25, walk=(.70, 1.6, .56, .13), run=(.40, 4.5, .34, .20), lean=5)
    C, al0, shot = q.walker(S, q.QUAD, q.TROT)
    base = C["Idle"][0]

    def idle(t):  # it blinks, half and full
        b = sum(a * math.exp(-((t - c) / .07) ** 2) for a, c in ((26, 1.1), (30, 3.0), (16, 3.25), (28, 4.9)))
        return q.add(base(t), lids(b))
    C["Idle"] = (idle, 6.0, True, {})
    # four seconds of staring while the lids close to a hole; then the stutter of the beam (looped by the game), then it opens
    C["Aim"] = ((lambda t: q.add(al0, lids(18 + 6 * math.sin(t * math.tau * 1.0)), dict(hz=-.05, nw=1.2 * math.sin(t * math.tau / 2)))), 2.0, True, {})
    C["Shoot"] = shot([(.03, q.add(lids(24), dict(hx=-.010, hz=-.05, hp=-.8))), (.10, q.add(lids(18), dict(hz=-.05))), (.2, dict(hz=-.02))], .3333)
    C["Shoot_Loop"] = ((lambda t: q.add(al0, lids(20 + 5 * math.sin(t * math.tau * 6)), dict(hz=-.05, hx=-.006 + .006 * math.sin(t * math.tau * 6), hp=.5 * math.sin(t * math.tau * 6)))), 1.0, True, {})
    return C
