"""Mech_Spiker (RimWorld's war urchin): the matriarch's brood. A knee-high iron burr on four quick legs, one stub gun for a mouth;
it lives six hours. 0.62 m tall."""
import math
from mathutils import Vector
from kit import AX, MIRROR, R, T, box, cut, cyl, lathe, moved, prism, tube
from family import guts, hoses, joint, super_surface, vent
from war import armour, around, barrel, facet, fins, lid, machine, redeye, same_leg, slab, walking_leg

HULL = [(-.21, [(0, .42), (.05, .415), (.10, .37), (.09, .30), (.04, .26), (0, .26)]),
        (-.07, [(0, .51), (.09, .50), (.18, .41), (.16, .29), (.07, .22), (0, .22)]),
        (.09, [(0, .50), (.09, .49), (.17, .40), (.15, .28), (.07, .22), (0, .22)]),
        (.21, [(0, .41), (.05, .405), (.10, .36), (.09, .29), (.04, .25), (0, .25)])]


def build():
    M = machine("Mech_Spiker", mud=.22)
    M.legs = {}
    h = M.part("Hips", (0, 0, .35))
    facet(h, HULL)
    armour(h, HULL, [(0, 0), (0, 1), (0, 2), (0, 3), (1, 3), (2, 3), (2, 2), (1, 2)], .010, .006, bolt=.0045)
    f = super_surface([(-.20, .10, .27, .41), (-.07, .17, .23, .50), (.09, .16, .23, .49), (.20, .10, .26, .40)], 3.0)
    guts(h, f, -.07, .09, 25, 85, 5, 8, -.010, sym=True)
    for n, s in (("Shed_TopL", 1), ("Shed_TopR", -1)):
        p = M.part(n, (0, s * .1, .47), "Hips", shed=.7 if s > 0 else .4)
        armour(p, HULL, [(1, 0), (2, 0), (1, 1), (2, 1)], .012, .006, side=s, lift=.008, bolt=.005)
    # the burr: iron quills in rows, raked back
    for i, x in enumerate((-.17, -.09, -.01, .07)):
        for k in range(5):
            a = 22 + 34 * k + (17 if i % 2 else 0)
            if a > 165:
                continue
            q, n = f(x, a)
            L = .11 + .05 * ((i * 3 + k * 5) % 4) / 3 + (.05 if 50 < a < 130 else 0)
            d = (n + Vector((-.65, 0, .05))).normalized()
            m = T(*(q + n * .012)) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4()
            # a bolted socket, a ribbed dark shank, then a ground five-sided point with a waist and three small barbs
            h.add(lathe([(0, -.02), (.017, -.02), (.017, .006), (.013, .011), (.0105, .011), (.0105, .020), (0, .020)], 10), m, "gun")
            h.add(lathe([(.0168, -.006), (.0205, -.004), (.0205, .004), (.0168, .006)], 6), m, "steel", smooth=False)
            ribs = [(0, .012)] + [(r_, .020 + L * .30 * (j + e) / 5) for j in range(5) for r_, e in ((.0088, .05), (.0088, .60), (.0070, .68), (.0070, .97))] + [(0, .022 + L * .30)]
            h.add(lathe(ribs, 10), m, "frame")
            z0 = .018 + L * .30
            h.add(lathe([(0, z0 - .004), (.0100, z0 - .002), (.0108, z0 + .006), (.0066, z0 + .016), (.0076, z0 + L * .20), (.0036, L * .84), (0, L)], 5), m, "steel", smooth=False)
            for j in range(3):
                b = m @ T(0, 0, z0 + L * (.14 + .11 * j)) @ R("z", 120 * j + 40 * i)
                h.add(prism([(.004, .010), (.0145 - .002 * j, -.004), (.0125 - .002 * j, -.007), (.004, -.002)], .003, .0006, 1), b, "steel")
    fins(h, T(-.225, 0, .335) @ R("y", -90), .08, .10, 5, .025)
    # ---- the gun on its ball, eyes either side ----
    h.lathe([(0, 0), (.070, 0), (.078, .008), (.078, .024), (.064, .032), (0, .032)], (.205, 0, .335), "x", "gun", 30)
    g = M.part("Head", (.225, 0, .335), "Hips")
    g.add(lathe([(0, -.045), (.03, -.040), (.050, -.018), (.054, 0), (.050, .018), (.032, .038), (0, .04)], 28), T(.232, 0, .335) @ AX["x"], "steel")
    g.add(prism([(-.01, -.045), (.10, -.040), (.13, -.012), (.12, .035), (.06, .055), (-.01, .050)], .072, .007, 2), T(.245, 0, .335), "armour")
    g.add(prism([(.01, -.052), (.09, -.046), (.09, .045), (.02, .058)], .050, .005, 1), T(.245, 0, .335), "gun")
    for e in (-1, 1):  # a hatch and a rail on each cheek
        lid(g, T(.285, e * .0365, .335) @ AX["y" if e > 0 else "-y"], .058, .046, .005, "paint2", 3)
        for x, z in ((.250, .308), (.250, .366), (.335, .322)):
            g.bolt(T(x, e * .036, z) @ AX["y" if e > 0 else "-y"], .0038, .003)
        g.add(tube([(.250, e * .038, .378), (.262, e * .046, .381), (.318, e * .046, .379), (.330, e * .038, .372)], .0032, 6, 3), None, "gun")
    lid(g, T(.292, 0, .3865) @ R("y", 6), .050, .040, .005, "armour", 2)
    g.add(box((.012, .050, .008), .002, 1), T(.350, 0, .392), "gun")
    barrel(g, (.355, 0, .330), .017, .15, rings=2, n=18)
    for s in (-1, 1):
        redeye(g, T(.352, s * .026, .372) @ R("z", s * 14) @ R("y", 84), .0125)
        hoses(g, [(.255, s * .040, .310), (.225, s * .078, .300), (.180, s * .095, .300)], .005, 1)
    M.part("Muzzle", (.51, 0, .330), "Head")
    M.muzzles = [("Head", (.50, 0, .330))]
    walking_leg(M, "1L", (.10, .135, .32), 42, (.17, .42), (.27, .045), .036, (.10, .066, .036, 2), shed=.5, thick=.006, spike=.07)
    same_leg(M, "1L", "2L", around((.10, .135), 42, (-.10, .13), 136))
    for k in "12":
        same_leg(M, k + "L", k + "R", MIRROR)
    M.arms, M.spins = {}, {}
    for n, at, p in (("Fx_Eye", (.36, 0, .37), "Head"), ("Fx_Core", (0, 0, .36), "Hips"), ("Fx_Spark_1", (.05, .14, .4), "Hips"), ("Fx_Spark_2", (-.1, -.12, .4), "Hips"), ("Fx_Smoke_1", (-.2, 0, .42), "Hips"), ("Fx_Fire_1", (-.05, 0, .5), "Hips"), ("Fx_Leak_1", (0, .05, .22), "Hips")):
        M.part(n, at, p)
    M.seams, M.under = [], ["Hips"]
    M.mass = 60
    M.footprint = ("Hips", "Thigh1L", "Thigh1R", "Thigh2L", "Thigh2R")
    M.solid = {"torso": ["Hips"], "head": ["Head"], "leg": ["Thigh1L"], "shin": ["Shin1L"], "foot": ["Foot1L"]}
    return M


def motion(K):
    import moves as q
    S = dict(k=.30, heavy=0, alert=dict(hz=-.03, hp=-2), belly=-.155, head=46, kick=1.4, walk=(.40, 1.3, .52, .05), run=(.2333, 4.2, .34, .07), lean=5)
    C, al0, shot = q.walker(S, q.QUAD, q.TROT)
    # born: it drops from the hatch folded up, unfolds and shakes itself
    f = {f"f{n}{a}": v * (1 if n[1] == "L" or a != "y" else -1) for n in q.QUAD for a, v in (("y", -.10), ("z", .05))}
    fold = q.add(al0, f, dict(hz=-.10, hp=10))
    k = q.track([(0, fold), (.35, q.add(al0, f, dict(hz=-.13, hp=2, nw=-10))), (.75, q.add(al0, dict(hz=.02, hp=-6))), (.95, q.add(al0, dict(hz=-.01, hr=7))), (1.05, q.add(al0, dict(hr=-7))), (1.15, q.add(al0, dict(hr=5))), (1.25, q.add(al0, dict(hr=-3))), (1.5, al0)])
    C["Emerge"] = (k, 1.5, False, {})
    return C
