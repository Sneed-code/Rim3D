"""Mech_Matriarch (RimWorld's war queen): a six-legged brood machine. The swollen, plated belly is a gestator: ribs of armour over a
warm, wet glow, and a hatch at the end that lets out small fighting machines. 2.9 m tall, 5.6 m long."""
import math
from mathutils import Vector
from kit import AX, MIRROR, R, T, box, cut, cyl, lathe, loft, moved, prism, tube
from family import guts, hoses, joint, on_shell, piston, shell_bolts, shell_plate, super_surface, vent
from war import armour, around, barrel, endcap, facet, fin, lid, machine, redeye, same_leg, slab, walking_leg

BELLY = [(-3.25, .10, 1.62, 1.84), (-3.05, .42, 1.30, 2.12), (-2.60, .78, 1.02, 2.50), (-2.00, .98, .84, 2.74), (-1.40, .96, .82, 2.70), (-.90, .70, 1.00, 2.42), (-.60, .42, 1.22, 2.10)]
THORAX = [(-.62, [(0, 2.16), (.22, 2.14), (.44, 1.96), (.42, 1.62), (.22, 1.34), (0, 1.32)]),
          (.00, [(0, 2.44), (.34, 2.40), (.72, 2.08), (.66, 1.60), (.32, 1.22), (0, 1.20)]),
          (.62, [(0, 2.34), (.32, 2.30), (.66, 2.02), (.60, 1.60), (.30, 1.24), (0, 1.22)]),
          (1.05, [(0, 2.02), (.20, 2.00), (.38, 1.86), (.36, 1.62), (.18, 1.42), (0, 1.40)])]


def build():
    M = machine("Mech_Matriarch", mud=.7,
                glow=dict(scan="Leaking005", tile=.6, tint=(120, 52, 16), detail=.9, rough=.22, rvar=.4, bump=.0003, emit=(120, 40, 8), veins=.09))
    M.legs = {}
    h = M.part("Hips", (0, 0, 1.75))
    facet(h, THORAX)
    armour(h, THORAX, [(0, 0), (0, 2), (0, 3), (1, 2), (1, 3), (2, 2), (2, 3)], .036, .014, bolt=.013, lift=.008)
    armour(h, THORAX, [(0, 4), (1, 4), (2, 4)], .026, .014, "paint2", bolt=.010)
    f0 = super_surface([(-.6, .42, 1.34, 2.14), (0, .68, 1.24, 2.40), (.62, .62, 1.26, 2.30), (1.04, .36, 1.42, 2.00)], 3.0)
    guts(h, f0, -.5, .9, 25, 85, 4, 26, -.045, sym=True, wires=7)
    for i, below in ((1, .8), (2, .55), (0, .35)):
        for s in (1, -1):
            p = M.part(f"Shed_Thorax{i}{'L' if s > 0 else 'R'}", (THORAX[i][0] + .3, s * .6, 2.2), "Hips", shed=round(below - (0 if s > 0 else .1), 2))
            armour(p, THORAX, [(i, 1)] + ([(i, 0)] if i else []), .046, .016, side=s, lift=.025, bolt=.014, clip=.10)
    # ---- the belly ----
    b = M.part("Belly", (-.62, 0, 1.68), "Hips")
    f = super_surface(BELLY, 2.3)
    b.add(loft([(x, w - .07, lo + .07, hi - .07) for x, w, lo, hi in BELLY], n=48, power=2.3, sub=3), None, "glow")
    ribs = [-2.92, -2.52, -2.08, -1.64, -1.20, -.82]
    for i, x in enumerate(ribs):  # black hoops with the light between them
        b.add(shell_plate(f, x - .035, x + .035, -180, 180, .0, .085, .010, 2, 56), None, "frame")
        b.add(shell_plate(f, x - .014, x + .014, -180, 180, .016, .03, .004, 1, 56), None, "steel")
        shell_bolts(b, f, [(x + s * .025, a) for s in (-1, 1) for a in range(-170, 180, 24)], .002, .010, .008)
    for a in (-160, -128, -90, -52, -20):  # keel pipes under it
        b.add(tube([tuple(f(x, a)[0] + f(x, a)[1] * .015) for x in (-3.0, -2.6, -2.1, -1.6, -1.1, -.72)], .024 if a != -90 else .045, 9, 4, .03), None, "cable")
    # overlapping back plates, each lifting at its rear edge, the way a grub's do
    spans = [(-3.10, -2.50), (-2.62, -2.05), (-2.18, -1.58), (-1.74, -1.14), (-1.30, -.76)]
    for i, (x0, x1) in enumerate(spans):
        # a surface that flares outward toward the back edge of the plate
        g = (lambda x, a, x0=x0, x1=x1: ((lambda q, n, u: (q + n * (.05 + .10 * max(0, 1 - u) ** 1.6), n))(*f(x, a), (x - x0) / (x1 - x0))))
        p = M.part(f"Shed_Back{i + 1}", tuple(f((x0 + x1) / 2, 90)[0]), "Belly", shed=(.3, .7, .5, .85, .6)[i])
        p.add(shell_plate(g, x0, x1, 40, 140, 0, .040, .010, 8, 26, .05), None, "armour")
        shell_bolts(p, g, [(x1 - .07, a) for a in (50, 70, 90, 110, 130)], .0, .015, .012)
        p.add(shell_plate(g, x0 + .10, x1 - .16, 82, 98, .022, .03, .006, 5, 4, .12), None, "paint2")
        p.add(shell_plate(g, x0 + .15, x1 - .21, 86, 94, .034, .03, .005, 4, 3, .16), None, "gun")
        for a in (56, 72, 108, 124):  # pressed ribs that run down the back, and a lid that sits elsewhere on every plate
            p.add(shell_plate(g, x0 + .08, x1 - .12, a - .9, a + .9, .012, .02, .004, 6, 1), None, "armour")
        a = (60, 112, 58, 116, 62)[i]
        p.add(shell_plate(g, x0 + .16, x0 + .36, a, a + 8, .016, .03, .005, 3, 4, .16), None, "paint2" if i % 2 else "armour")
        for a in (48, 132):  # screws along the seam to the next plate
            shell_bolts(p, g, [(x0 + (x1 - x0) * (k + .5) / 7, a) for k in range(7)], .0, .008, .007)
        for s in (0, 1):
            n = M.part(f"Shed_Rib{i + 1}{'LR'[s]}", tuple(f((x0 + x1) / 2, 10 if not s else 170)[0]), "Belly", shed=(.25, .65, .45, .8, .55)[i] - .05 * s)
            a0, a1 = (6, 36) if not s else (144, 174)
            n.add(shell_plate(g, x0 + .03, x1 - .03, a0, a1, 0, .034, .009, 8, 10, .10), None, "armour")
            a0, a1 = (-28, 1) if not s else (179, 208)
            n.add(shell_plate(g, x0 + .10, x1 - .06, a0, a1, -.012, .028, .008, 8, 8, .14), None, "paint2")
            # the dark plate: a raised lid with a louvre and a row of screws; the white one: a rib and a small lid
            d = 1 if not s else -1
            c = (lambda a: a if not s else 180 - a)
            q = sorted((c(-23), c(-6)))
            n.add(shell_plate(g, x0 + .17, x1 - .13, q[0], q[1], .004, .03, .006, 4, 5, .16), None, "gun")
            for k in range(4):
                u = sorted((c(-20 + 3.4 * k), c(-18.6 + 3.4 * k)))
                n.add(shell_plate(g, x0 + .20, x1 - .16, u[0], u[1], .013, .02, .002, 2, 1), None, "paint2")
            q = sorted((c(13), c(20)))
            n.add(shell_plate(g, x0 + .12, x0 + .30, q[0], q[1], .012, .03, .005, 3, 4, .16), None, "armour" if i % 2 else "paint2")
            for a in (26, 31):
                q = sorted((c(a - 1), c(a + 1)))
                n.add(shell_plate(g, x0 + .10, x1 - .14, q[0], q[1], .010, .02, .004, 4, 1), None, "armour")
            shell_bolts(n, g, [(x, c(a)) for x in (x0 + .13, x1 - .09) for a in (-25, -3)], -.008, .010, .008)
            shell_bolts(n, g, [(x, a) for x in (x0 + .12, x1 - .10) for a in ((11, 31) if not s else (149, 169))], 0, .013, .010)
    # the hatch: four petals round a dark throat at the very end
    P = T(-3.16, 0, 1.72) @ AX["-x"]
    b.add(lathe([(.18, -.06), (.36, -.04), (.40, .0), (.40, .06), (.34, .10), (.27, .10), (.25, .04), (.10, -.10), (0, -.10)], 44), P, "gun")
    M.spins = {}
    for k in range(4):
        a = 90 * k + 45
        ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a))
        at = (-3.24, .30 * sa, 1.72 + .30 * ca)
        p = M.part(f"Petal{k + 1}", at, "Belly")
        m = T(-3.24, 0, 1.72) @ R("x", -a)
        p.add(slab([(0, .24, .28), (0, -.24, .28), (-.16, -.13, .10), (-.23, 0, .015), (-.16, .13, .10)], .034, .008, .06, (-1, 0, .7)), m, "armour")
        p.add(slab([(-.03, .11, .27), (-.03, -.11, .27), (-.15, -.05, .12), (-.15, .05, .12)], .055, .008, .12, (-1, 0, .7)), m, "paint2")
        p.add(prism([(0, .24), (0, .20), (-.20, .035), (-.225, .05)], .030, .004, 1), m @ T(-.045, 0, .01), "steel")
        for y, z in ((.17, .245), (-.17, .245), (.07, .10), (-.07, .10)):
            p.bolt(m @ T(-.045 - (.28 - z) * .62, y, z) @ R("y", -55), .011, .009)
        p.add(cyl(.026, .40, .004, 14), m @ T(0, 0, .30) @ AX["y"], "steel")
        M.spins[f"Petal{k + 1}"] = (0, ca, -sa)
    M.part("Fx_Birth", (-3.6, 0, 1.4), "Belly")
    # waist: hoses as thick as a leg from thorax to belly
    for s in (-1, 1):
        for y, z in ((.30, 2.05), (.40, 1.78), (.30, 1.46)):
            hoses(h, [(-.45, s * y, z), (-.62, s * (y + .08), z + .03), (-.80, s * (y + .16), z), (-1.0, s * (y + .20), z - .02)], .040, 2, ribs=.028, side=(0, .3, 1))
    # ---- head: small, low, jaws ----
    h.lathe([(0, 0), (.24, 0), (.26, .03), (.26, .10), (.20, .16), (.18, .28), (0, .28)], (1.0, 0, 1.70), "x", "gun", 36)
    hd = M.part("Head", (1.26, 0, 1.70), "Hips")
    H2 = [(1.26, [(0, 1.96), (.16, 1.94), (.27, 1.82), (.25, 1.64), (.13, 1.50), (0, 1.49)]), (1.52, [(0, 2.00), (.18, 1.97), (.31, 1.82), (.28, 1.62), (.14, 1.47), (0, 1.46)]), (1.94, [(0, 1.76), (.08, 1.755), (.16, 1.70), (.15, 1.60), (.07, 1.52), (0, 1.515)])]
    facet(hd, H2)
    armour(hd, H2, [(0, 0), (1, 0), (0, 1), (1, 1), (0, 2), (0, 3), (1, 3)], .026, .010, bolt=.009, lift=.006)
    endcap(hd, H2[-1], 1, plates=False, r=.085)
    for s in (-1, 1):
        for k, (x, z, r) in enumerate(((1.80, 1.655, .042), (1.68, 1.70, .034), (1.70, 1.60, .026), (1.57, 1.68, .024))):
            y = .205 if x > 1.75 else .245 if x > 1.6 else .285
            redeye(hd, T(x, s * y, z) @ R("z", s * 62) @ R("y", 90), r)
        fin(hd, T(1.46, s * .16, 1.985) @ R("x", -s * 22) @ R("y", -38), .20, .42, .050, .34)
    for n, s in (("JawL", 1), ("JawR", -1)):
        p = M.part(n, (1.78, s * .13, 1.53), "Head")
        joint(p, (1.78, s * .13, 1.53), .060, .10, ax="z", bolts=5)
        p.add(prism([(0, -.05), (.18, -.10), (.42, -.06), (.60, .10), (.62, .14), (.40, .035), (.18, .02), (0, .05)], .066, .010, 2), T(1.78, s * .13, 1.53) @ R("x", 90 if s < 0 else -90), "gun")
        J = T(1.78, s * .13, 1.53) @ R("x", 90 if s < 0 else -90)
        for (x0, z0), (x1, z1) in (((.03, -.058), (.17, -.097)), ((.20, -.097), (.40, -.064)), ((.44, -.043), (.58, .082))):  # armour along the outer edge, in three lengths
            L, a = math.hypot(x1 - x0, z1 - z0), math.degrees(math.atan2(z1 - z0, x1 - x0))
            e = J @ T((x0 + x1) / 2, 0, (z0 + z1) / 2) @ R("y", -a)
            p.add(box((L, .050, .018), .005, 2), e @ T(0, 0, -.006), "armour")
            p.add(box((L * .62, .016, .010), .003, 1), e @ T(0, 0, -.016), "soot")
            for x in (-.40, .40):
                p.bolt(e @ T(x * L, 0, -.015) @ AX["-z"], .007, .006, washer=False)
        for k in range(9):  # teeth of steel along the biting edge
            t = k / 8
            x = .20 + .38 * t
            z = .022 + .016 * min(1, (x - .18) / .22) + .10 * max(0, (x - .40) / .22)
            w = .020 - .004 * t
            p.add(prism([(-w, -.012), (w, -.012), (w * .9, .012), (w * .35, .034), (-w * .5, .014)], .030, .003, 1), J @ T(x, 0, z) @ R("y", -8 - 18 * t), "steel")
        for f in (-1, 1):  # two lapped plates over each cheek of the jaw, a rib and pins
            q = T(1.78, s * .13, 1.53) @ R("x", 90 if s < 0 else -90) @ T(0, f * .033, 0)
            p.add(slab([(.03, 0, -.045), (.18, 0, -.088), (.27, 0, -.075), (.27, 0, .010), (.17, 0, .008), (.03, 0, .036)], .012, .003, .06, (0, f, 0)), q, "armour")
            p.add(slab([(.285, 0, -.070), (.42, 0, -.046), (.54, 0, .052), (.50, 0, .072), (.40, 0, .020), (.285, 0, .012)], .010, .003, .06, (0, f, 0)), q, "armour")
            p.add(slab([(.08, 0, -.045), (.19, 0, -.066), (.24, 0, -.055), (.22, 0, -.020), (.09, 0, -.010)], .020, .003, .10, (0, f, 0)), q, "paint2")
            for x, z in ((.06, .008), (.25, -.045), (.32, -.028), (.46, .022)):
                p.bolt(q @ T(x, f * .013, z) @ AX["y" if f > 0 else "-y"], .008, .007)
        p.add(prism([(.30, .015), (.42, .055), (.62, .145), (.56, .09), (.42, .03)], .030, .003, 1), T(1.78, s * .13, 1.53) @ R("x", 90 if s < 0 else -90), "steel")
        for k in range(3):
            p.add(lathe([(.020, 0), (.012, .04), (0, .07)], 8), T(1.78 + .16 + .10 * k, s * (.13 - .02 + .015 * k), 1.53) @ AX["-y" if s > 0 else "y"], "steel")
        M.spins[n] = "z"
    # ---- the charge blaster on the thorax ----
    tb = (.28, 0, 2.40)
    h.lathe([(0, 0), (.24, 0), (.26, .025), (.26, .08), (.21, .11), (0, .11)], tb, "z", "gun", 40)
    t = M.part("TurretYaw", (.28, 0, 2.51), "Hips")
    t.lathe([(0, 0), (.20, 0), (.215, .018), (.215, .06), (.17, .08), (0, .08)], (.28, 0, 2.51), "z", "steel", 36)
    for s in (-1, 1):
        t.add(prism([(-.20, 2.56), (.20, 2.56), (.15, 2.74), (.06, 2.85), (-.06, 2.85), (-.16, 2.76)], .046, .010, 2), T(.28, s * .18, 0), "armour")
        lid(t, T(.28, s * .204, 2.615) @ AX["y" if s > 0 else "-y"], .17, .075, .009, "paint2")
        joint(t, (.29, s * .18, 2.75), .062, .08, bolts=6)
    t.add(box((.28, .34, .07), .012, 2), T(.27, 0, 2.60), "frame")
    g = M.part("Gun", (.29, 0, 2.75), "TurretYaw")
    G = [(-.10, [(0, 2.86), (.06, 2.855), (.11, 2.81), (.11, 2.70), (.06, 2.66), (0, 2.66)]), (.32, [(0, 2.89), (.08, 2.88), (.13, 2.83), (.13, 2.68), (.07, 2.63), (0, 2.63)]), (.62, [(0, 2.84), (.06, 2.835), (.10, 2.80), (.10, 2.71), (.06, 2.67), (0, 2.67)])]
    facet(g, G)
    armour(g, G, [(0, 0), (1, 0), (0, 1), (1, 1), (0, 2), (1, 2), (0, 3), (1, 3)], .014, .006, bolt=.0065)
    barrel(g, (.58, 0, 2.755), .040, .80, rings=5, shroud=.018)
    M.part("Muzzle", (1.40, 0, 2.755), "Gun")
    M.muzzles = [("Gun", (1.37, 0, 2.755))]
    M.spins.update({"Gun": "y", "TurretYaw": "z", "Belly": "y"})
    # ---- six legs ----
    walking_leg(M, "1L", (.62, .60, 1.70), 52, (.86, 2.32), (1.52, .23), .19, (.56, .38, .20, 3), shed=.7, thick=.028, spike=.24)
    same_leg(M, "1L", "2L", around((.62, .60), 52, (.06, .68), 92))
    same_leg(M, "1L", "3L", around((.62, .60), 52, (-.44, .46), 128))
    for k in "123":
        same_leg(M, k + "L", k + "R", MIRROR)
    M.arms = {}
    for n, at, p in (("Fx_Eye", (1.8, 0, 1.7), "Head"), ("Fx_Core", (-1.9, 0, 1.7), "Belly"), ("Fx_Spark_1", (.2, .65, 2.0), "Hips"), ("Fx_Spark_2", (-.3, -.6, 1.8), "Hips"), ("Fx_Spark_3", (-1.8, .9, 1.9), "Belly"), ("Fx_Smoke_1", (-2.0, .3, 2.75), "Belly"), ("Fx_Smoke_2", (.0, -.3, 2.4), "Hips"),
                     ("Fx_Fire_1", (-1.7, 0, 2.7), "Belly"), ("Fx_Fire_2", (.3, .4, 2.3), "Hips"), ("Fx_Leak_1", (-1.9, .2, .85), "Belly"), ("Fx_Leak_2", (.2, -.3, 1.2), "Hips")):
        M.part(n, at, p)
    M.seams, M.under = [], ["Hips"]
    M.mass = 4600
    M.footprint = ("Hips", "Thigh1L", "Thigh1R", "Thigh3L", "Thigh3R", "Belly")
    M.solid = {"torso": ["Hips"], "belly": ["Belly"], "head": ["Head"], "gun": ["TurretYaw", "Gun"], "leg": ["Thigh1L"], "shin": ["Shin1L"], "foot": ["Foot1L"]}
    return M


def motion(K):
    import math
    import moves as q
    S = dict(k=1.6, heavy=.7, alert=dict(hz=-.06, hp=0), belly=-.62, head=26, kick=.3, walk=(1.40, .95, .62, .24), run=(1.0, 1.6, .56, .30), lean=1)
    C, al0, shot = q.walker(S, q.HEX, q.TRIPOD)
    for n in ("Idle", "Idle_Alert", "Walk", "Run", "Stunned"):  # the belly breathes and trails behind, the jaws work
        fn, T, loop, info = C[n]
        w = 1 if n in ("Walk", "Run") else 2
        jaw = 9 if n == "Idle_Alert" else 4
        C[n] = ((lambda t, fn=fn, T=T, w=w, jaw=jaw: q.add(fn(t), {"s:Belly": 1.3 * q.wave(t, T, w, .35), "s:JawL": jaw * q.wave(t, T, 2), "s:JawR": -jaw * q.wave(t, T, 2)})), T, loop, info)
    snap = {"s:JawL": 24, "s:JawR": -24}
    C["Attack"] = shot([(.35, q.add(snap, dict(hx=-.22, hz=-.08, np=-8, hp=-3))), (.55, q.add(snap, dict(hx=-.10, np=-10))), (.68, {"hx": .34, "hz": -.12, "hp": 5, "np": 6, "s:JawL": -14, "s:JawR": 14}), (.95, {"hx": .30, "hz": -.12, "hp": 4, "np": 0, "nw": 10, "s:JawL": -12, "s:JawR": 12}), (1.35, dict(hx=.05))], 1.8, strike=.68)
    # giving birth: it squats, the belly dips and pumps, the hatch opens, something small drops out
    pet = lambda a: {f"s:Petal{i + 1}": a for i in range(4)}
    C["Birth"] = shot([(.8, dict(hz=-.26, hp=-5)), (1.3, q.add(pet(-62), {"hz": -.30, "hp": -6, "s:Belly": -3})), (1.7, q.add(pet(-80), {"hz": -.30, "hp": -6, "s:Belly": 2})), (2.0, q.add(pet(-80), {"hz": -.26, "hp": -5, "s:Belly": -3})), (2.5, q.add(pet(-66), {"hz": -.24, "hp": -4})), (3.1, q.add(pet(0), dict(hz=-.08, hp=-1)))], 3.6, strike=1.9)
    return C
