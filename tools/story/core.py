"""The core of the Long Mercy (docs/design/persona.md, sneed 2026-12-24): where the ship's persona lived. A records cabinet, in
front of it a round well with two shutters, in the well the core itself, the size of a loaf, and beside it an old jointed arm
with the persona's eye. housing() is what stays behind, parts() what the scene moves (data/defs/Scenes/ShipCore.json repeats
the pivots). Frame: x forward, y left, z up, metres; 0 is the floor under the middle of its 2 m place."""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ordo import AX, NEW, PULLS, R, T, Vector, bmesh, box, carcass, cull, cyl, drawer, frame, greasy, kit, label, lathe, np, prism, top_works, tube  # noqa: E402,F401

WELL = (.25, 0)
LID = .235
ARM = ((-.22, .42, 1.50), (.05, .42, 1.93), (.42, .42, 1.66))
CORE = (.25, 0, .90)
COLOURS = dict(NEW)
# Sprayed enamel over flat sheet, and sand-cast iron: scans with an even, fine grain. A scan of chipped paint (PaintedMetal004) has
# craters in its heights, which read as plaster from two metres. Tiles are what they are on parts(); housing() is painted 3 times as big.
COLOURS["cream"] = dict(NEW["cream"], scan="Plastic013A", tile=.16, tint=(134, 131, 114), detail=.9, rough=.50, rvar=.9, bump=.00004)
COLOURS["green"] = dict(NEW["green"], scan="Plastic013A", tile=.16, detail=.9, rough=.50, rvar=.9, bump=.00004)
COLOURS["paint2"] = dict(kit.PALETTE["paint2"], scan="Plastic013A", tile=.16, detail=.9, bump=.00004)
COLOURS["handled"] = dict(NEW["handled"], scan="Metal012", tile=.20, detail=.9, bump=.00004)
COLOURS["frame"] = dict(kit.PALETTE["frame"], scan="Rubber004", tile=.10, tint=(60, 60, 58), detail=.45, rough=.55, rvar=.6, bump=.00010)
COLOURS["wool"] = dict(NEW["wool"], tint=(120, 122, 120))  # the grey cable's braid
FLAT = R("x", -90)  # a prism's outline laid down: x, y


def bent(r0, r1, a0, a1, z0, z1, b=.003, n=None):
    """A plate bent round the well's axis: from radius r0 to r1, angle a0 to a1 (degrees), z0 to z1, every edge chamfered."""
    n = n or max(2, int((a1 - a0) / 6))
    prof = [(r0, z0), (r1 - b, z0), (r1, z0 + b), (r1, z1 - b), (r1 - b, z1), (r0, z1)]
    bm = bmesh.new()
    rings = []
    e = math.degrees(b / r1)
    for i, a in enumerate([a0] + list(np.linspace(a0 + e, a1 - e, n)) + [a1]):
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        end = i in (0, n + 1)
        rings.append([bm.verts.new(((min(r, r1 - b) if end else r) * c, (min(r, r1 - b) if end else r) * s, z)) for r, z in prof])
    for p, q in zip(rings, rings[1:]):
        for k in range(len(prof)):
            j = (k + 1) % len(prof)
            bm.faces.new((p[k], p[j], q[j], q[k]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def at_angle(a, r, z):
    """On the drum: x points out."""
    return T(WELL[0], WELL[1], 0) @ R("z", a) @ T(r, 0, z)


def middle_bay(p, g):
    """Behind the well: the blades its logs were on, a third of them pulled, and what it speaks through."""
    x = -.335
    p.add(box((.020, .70, 2.02), .003, 2), T(x - .10, 0, 1.12), "frame")
    for s in (-1, 1):
        p.add(box((.11, .012, 2.0), .002, 2), T(x - .045, s * .340, 1.12), "frame")
    # low: a kick plate with louvres
    p.add(box((.012, .66, .74), .004, 2), T(x - .004, 0, .52), "green")
    for k in range(9):
        p.add(box((.012, .50, .010), .003, 2), T(x + .006, 0, .30 + k * .042) @ R("y", 30), "green")
        p.add(box((.003, .50, .012), .001, 1), T(x + .003, 0, .280 + k * .042), "gun")
    for a in (-1, 1):
        for k in range(5):
            p.bolt(T(x + .003, a * .315, .20 + k * .16) @ AX["x"], .0045, .0035, "steel")
    # the blades: two rows of sixteen in steel guides
    for row, z in enumerate((1.075, 1.335)):
        h, w = .225, .0385
        for s in (-1, 1):
            p.add(box((.060, .640, .014), .003, 2), T(x - .012, 0, z + s * (h / 2 + .010)), "steel")
            for k in range(9):
                p.bolt(T(x + .019, -.30 + k * .075, z + s * (h / 2 + .010)) @ AX["x"], .0030, .0024, "gun", washer=False)
        for k in range(16):
            y = -.30 + k * .040
            p.add(box((.060, .0022, h), .0006, 1), T(x - .018, y - .020, z), "steel")
            what = g.random()
            if what < .34:  # pulled: runners, a dark hole, sometimes the contacts still bright
                for s in (-1, 1):
                    p.add(box((.055, .006, .004), .001, 1), T(x - .020, y, z + s * (h / 2 - .004)), "steel")
                p.add(box((.004, .030, h * .8), .001, 1), T(x - .085, y, z), "polymer")
                for q in range(6):
                    p.add(box((.003, .020, .004), .0006, 1), T(x - .082, y, z - .07 + q * .028), "brass")
                if g.random() < .4:  # torn out: a ribbon hangs from the hole
                    p.add(tube([(x - .06, y, z - .05), (x + .012, y + .004, z - .07), (x + .022, y + g.uniform(-.02, .02), z - .13), (x + .020, y + g.uniform(-.03, .03), z - .20)], .0036, 6, 5), None, "cable")
                continue
            out = 0 if what < .86 else g.uniform(.010, .045)
            m = T(x + out, y, z) @ R("z", g.uniform(-5, 5) if out else 0)
            p.add(box((.050, .0330, h - .006), .0030, 2), m @ T(-.012, 0, 0), "cream" if g.random() < .8 else "paint2")
            p.add(box((.0024, .0240, h * .34), .0008, 1), m @ T(.0140, 0, -h * .24), "gun")
            for q in range(7):
                p.add(box((.0024, .0230, .0026), .0008, 1), m @ T(.0156, 0, -h * .24 + (q - 3) * .010), "steel")
            p.add(tube([m @ Vector(v) for v in ((.013, 0, .092), (.030, 0, .088), (.032, 0, .062), (.030, 0, .036), (.013, 0, .032))], .0032, 8, 4), None, "steel")
            p.add(box((.0014, .022, .012), .0003, 1), m @ T(.0137, 0, .012), "paper")
            p.add(box((.0004, .014, .0014), 0, 1), m @ T(.0146, 0, .013), "gun")
            p.add(lathe([(.0036, 0), (.0040, .0015), (.0030, .0036), (0, .0042)], 12), m @ T(.013, 0, .103) @ AX["x"], "glass" if g.random() < .7 else "glow")
    # what it speaks through: a turned ring, cloth behind a wire guard
    c = T(x + .002, 0, 1.690) @ AX["x"]
    p.add(box((.012, .66, .40), .004, 2), T(x - .006, 0, 1.690), "cream")
    p.add(lathe([(.118, -.002), (.134, .000), (.138, .008), (.130, .018), (.116, .020), (.110, .012), (.108, -.002)], 56), c, "frame")
    p.add(lathe([(.110, .004), (.070, -.012), (.030, -.030), (0, -.030)], 40), c, "wool")
    p.add(lathe([(.030, -.028), (.026, -.010), (.012, -.002), (0, 0)], 28), c, "lining")
    for k in range(8):
        p.bolt(c @ R("z", 45 * k + 22) @ T(.125, 0, .019), .0052, .0045, "steel")
    for r in (.022, .044, .066, .088):
        p.add(tube([c @ Vector((r * math.cos(a), r * math.sin(a), .017)) for a in np.linspace(0, 2 * math.pi, 25)], .0015, 6, 2), None, "steel")
    for k in range(6):
        p.add(tube([c @ R("z", 60 * k) @ Vector((.010, 0, .017)), c @ R("z", 60 * k) @ Vector((.114, 0, .017))], .0017, 6, 1), None, "steel")
    for a in (-1, 1):
        for b in (-1, 1):
            p.bolt(T(x + .001, a * .310, 1.690 + b * .180) @ AX["x"], .0048, .0038, "steel")
        # either side of it: toggles with cards, most of them down
        for k in range(4):
            y, z = a * .225, 1.585 + k * .070
            p.add(lathe([(.011, -.001), (.0115, .003), (.007, .005), (.006, .009), (0, .009)], 16), T(x, y - .024, z) @ AX["x"], "steel")
            p.add(tube([(x + .006, y - .024, z), (x + .024, y - .024, z + (.012 if g.random() < .3 else -.012))], .0028, 8, 1), None, "steel")
            label(p, (x + .001, y + .022, z), .044, .016, g)
    # over it: a stopped clock between two rows of slots
    p.add(box((.012, .66, .150), .004, 2), T(x - .006, 0, 1.985), "green")
    m = T(x, 0, 1.985) @ AX["x"]
    p.add(lathe([(.056, -.002), (.062, .002), (.061, .012), (.053, .016), (.050, .008), (.050, .001)], 44), m, "brass")
    p.add(cyl(.0505, .001, 0, 40), m @ T(0, 0, .0015), "paper")
    for k in range(24):
        p.add(box((.0070 if k % 6 == 0 else .0040, .0012, .0005), 0, 1), m @ T(0, 0, .0023) @ R("z", 15 * k) @ T(.044, 0, 0), "gun")
    for a, l, w in ((200, .026, .0030), (318, .038, .0019)):
        p.add(box((l, w, .0008), 0, 1), m @ T(0, 0, .0045) @ R("z", a) @ T(l * .42, 0, 0), "gun")
    p.add(cyl(.0034, .004, .001, 14), m @ T(0, 0, .0045), "brass")
    for s in (-1, 1):
        for k in range(6):
            p.add(box((.003, .190, .0075), .001, 1), T(x + .0005, s * .185, 1.940 + k * .018), "gun")
            p.add(box((.010, .194, .0050), .0015, 2), T(x + .003, s * .185, 1.947 + k * .018) @ R("y", 34), "green")
        for b in (-1, 1):
            p.bolt(T(x + .001, s * .312, 1.985 + b * .058) @ AX["x"], .0045, .0035, "steel")
    for s in (-1, 1):  # conduits, up both sides and down into the floor behind the well
        for q in range(3):
            y = s * (.292 + q * .019)
            if s > 0 and q == 2:
                continue
            p.add(tube([(x + .040, y - s * .03, .02), (x + .020, y, .16), (x + .016, y, .6), (x + .014, y, .92)], .0072 - q * .0010, 9, 5, .010 if q == 1 else 0), None, ("cable", "rubber", "steel")[q])
        for z in (.30, .60, .88):
            p.add(box((.018, .070, .013), .003, 2), T(x + .014, s * .310, z), "steel")


def well(p, g):
    """The round well in front, plated like a boiler, with a grey cable made fast round it."""
    C = T(*WELL, 0)
    # foot, drum, belts, collar
    p.add(lathe([(.20, .0), (.405, .0), (.412, .006), (.408, .022), (.372, .034), (.352, .060), (.338, .075), (.336, .110), (.30, .110)], 72), C, "frame")
    for k in range(12):
        p.bolt(at_angle(30 * k + 15, .386, .0290) @ R("y", 14), .0100, .010, "steel")
    p.add(lathe([(.318, .10), (.318, .90)], 64), C, "gun")
    n = 8
    for k in range(n):
        a0, a1 = 360 / n * k + 1.2, 360 / n * (k + 1) - 1.2
        mat = "green" if k % 4 else "cream"
        if k in (0, n - 1):  # facing the visitor: one with a window of little lamps, one with a plate
            mat = "cream"
        p.add(bent(.316, .334, a0, a1, .118, .470, .004), C, mat)
        p.add(bent(.330, .3385, a0 + 5, a1 - 5, .160, .428, .003), C, mat)
        p.add(bent(.316, .334, a0, a1, .500, .860, .004), C, mat)
        if k != 0:
            p.add(bent(.330, .3385, a0 + 5, a1 - 5, .660, .822, .003), C, mat)
        for a in (a0 + 2.6, a1 - 2.6):
            for z in (.138, .294, .450, .520, .680, .840):
                p.bolt(at_angle(a, .3350, z) @ AX["x"], .0046, .004, "steel")
        p.add(bent(.332, .3420, a0 + 11, a1 - 11, .470 + .018, .500 - .018 + .020, .002), C, "steel")
    for z in (.485, .882):
        p.add(lathe([(.322, z - .013), (.341, z - .012), (.345, z - .006), (.345, z + .006), (.341, z + .012), (.322, z + .013)], 72), C, "frame")
        for k in range(24):
            p.bolt(at_angle(15 * k + 7.5, .3455, z) @ AX["x"], .0040, .003, "steel", washer=False)
    # collar: worn steel, a rubber lip, bolts all round, marks a hand's breadth apart
    p.add(lathe([(.330, .894), (.356, .898), (.362, .906), (.362, .950), (.354, .964), (.300, .974), (.262, .974), (.256, .968), (.256, .930)], 84), C, "steel")
    p.add(lathe([(.256, .962), (.254, .974), (.247, .980), (.241, .975), (.240, .930)], 72), C, "rubber")
    for k in range(20):
        a = 18 * k + 9
        if min(abs(a - 90), abs(a - 270)) > 16:
            p.bolt(at_angle(a, .318, .9715), .0070, .007, "steel")
    for k in range(60):
        p.add(box((.012 if k % 5 else .022, .0012, .0008), 0, 1), at_angle(6 * k, .346, .9665) @ R("y", 12), "gun")
    # the well: ribbed wall, a floor with the socket, two jaws that held the core
    p.add(lathe([(.240, .960), (.236, .940), (.232, .760), (.222, .748), (0, .748), (0, .738), (.244, .738), (.246, .960), (.240, .960)], 60), C, "frame")  # closed, or its faces turn away from the eye
    for k in range(18):
        if k % 9:
            p.add(box((.006, .012, .170), .002, 2), at_angle(20 * k, .2300, .850), "steel")
    p.add(box((.150, .150, .016), .004, 2), C @ T(0, 0, .757), "polymer")
    for i in range(6):
        for j in range(4):
            p.add(lathe([(.0046, 0), (.0046, .012), (.0030, .015), (0, .015)], 10), C @ T((i - 2.5) * .020, (j - 1.5) * .026, .764), "brass")
    for s in (-1, 1):
        for x in (-.075, .075):
            p.add(tube([C @ Vector((x, s * .185, .750)), C @ Vector((x, s * .180, .80)), C @ Vector((x, s * .150, .835))], .0110, 10, 4), None, "steel")
            p.add(box((.034, .020, .058), .004, 2), C @ T(x, s * .134, .842) @ R("x", s * -12), "rubber")
            p.add(cyl(.013, .050, .002, 18), C @ T(x, s * .176, .803) @ AX["x"], "frame")
        p.add(tube([C @ Vector((-.12, s * .20, .752)), C @ Vector((-.05, s * .214, .79)), C @ Vector((.06, s * .212, .775)), C @ Vector((.13, s * .18, .752))], .0070, 8, 5), None, "cable")
    # hinges of the two shutters
    for s in (-1, 1):
        for x in (-.085, .085):
            p.add(box((.050, .040, .020), .004, 2), C @ T(x, s * (LID + .034), .976), "frame")
            p.add(cyl(.0085, .058, .002, 18), C @ T(x, s * LID, .985) @ AX["x"], "steel")
            p.bolt(C @ T(x - .012, s * (LID + .042), .987), .0042, .004, "steel")
            p.bolt(C @ T(x + .012, s * (LID + .042), .987), .0042, .004, "steel")
    # front: a nameplate, a hand's place worn bright, a row of lamps, a crank for when the power is out
    p.add(bent(.334, .3420, 5, 40, .690, .800, .002), C, "brass")
    for z in (.772, .752, .732, .712):
        w = g.uniform(9, 13)
        p.add(bent(.340, .3426, 22 - w, 22 + w, z - .0035, z + .0035, .0006), C, "gun")
    for a in (7, 38):
        for z in (.700, .790):
            p.bolt(at_angle(a, .3425, z) @ AX["x"], .0034, .003, "steel", washer=False)
    for k in range(5):
        m = at_angle(-37 + k * 7.4, .3385, .840) @ AX["x"]
        p.add(lathe([(.0125, 0), (.0135, .004), (.0110, .009), (.0095, .006), (.0095, .002)], 22), m, "brass")
        p.add(lathe([(.0095, .003), (.0080, .0075), (0, .0095)], 18), m, "glass" if k != 1 else "glow")
    k = at_angle(-22, .3385, .330) @ AX["x"]
    p.add(lathe([(.044, -.002), (.046, .005), (.040, .010), (.022, .011), (.020, .022), (.0, .022)], 36), k, "frame")
    p.add(box((.018, .120, .010), .003, 2), k @ T(0, -.044, .026), "steel")
    p.add(lathe([(.0, 0), (.011, .001), (.0125, .010), (.0125, .046), (.010, .054), (0, .056)], 22), k @ T(0, -.094, .030), "leather")
    for q in range(6):
        p.bolt(k @ R("z", 60 * q) @ T(.034, 0, .0095), .0034, .003, "steel", washer=False)
    # the grey cable: twice round the drum, up to the cabinet's upright and round that, its end on the deck. It isn't live.
    r = .3385 + .0125
    pts = [(WELL[0] + r * math.cos(a), r * math.sin(a), .555 + .034 * (a - 2.2) / (2 * math.pi) + .006 * math.sin(3 * a)) for a in np.linspace(2.2, 2.2 + 4 * math.pi - .5, 46)]
    p.add(tube(pts, .0125, 12, 2), None, "wool")
    a = pts[0]
    p.add(tube([a, (a[0] - .09, a[1] + .02, .64), (-.12, .375, .86), (-.235, .395, 1.03), (-.272, .384, 1.075), (-.262, .350, 1.09), (-.288, .334, 1.075), (-.300, .340, 1.05)], .0125, 12, 6), None, "wool")
    for q in range(3):
        p.add(lathe([(.017 * math.cos(b) + .040, .013 * math.sin(b)) for b in np.linspace(0, 2 * math.pi, 13)][:-1] + [(.057, 0)], 20), T(-.276, .360, 1.048 - q * .027) @ R("x", g.uniform(-14, 14)), "wool")
    b = pts[-1]
    p.add(tube([b, (b[0] + .06, b[1] + .10, .50), (b[0] + .10, b[1] + .16, .28), (.66, .34, .055), (.74, .16, .016), (.90, .05, .0135), (.93, -.16, .0135), (.76, -.30, .0135), (.70, -.46, .0135), (.86, -.60, .0135)], .0125, 12, 8), None, "wool")
    p.add(cyl(.0145, .040, .002, 16), T(.872, -.614, .0145) @ R("z", -40) @ AX["x"], "steel")
    for q in range(7):
        d = R("z", -40) @ Vector((.045, 0, 0))
        e = Vector((.872, -.614, .0145)) + d * .4
        p.add(tube([e, e + d * .5 + Vector((0, 0, .002)), e + d + Vector((g.uniform(-.008, .008), g.uniform(-.012, .012), g.uniform(-.011, .006)))], .0016, 5, 3), None, "brass")
    # looms from the well's back into the cabinet
    for s, r0, mat in ((-1, .020, "rubber"), (0, .026, "cable"), (1, .020, "rubber")):
        p.add(tube([(-.03, s * .09, .28 + .05 * abs(s)), (-.12, s * .11, .25), (-.21, s * .13, .20), (-.34, s * .15, .23)], r0, 14, 6, .014), None, mat)
        p.add(cyl(r0 * 1.5, .020, .003, 22), T(-.322, s * .150, .225) @ AX["x"], "steel")


def housing(scale=3):
    M = kit.Model("ShipCoreHousing")
    M.palette = {k: dict(v, tile=v["tile"] * scale) if k in ("cream", "green", "paint2", "handled", "frame") else v for k, v in COLOURS.items()}
    M.info_mud, M.lift = 0.02, 0.0
    M.muzzles, M.fx, M.hits, M.layered, M.wear = [], {}, 0, True, 0
    PULLS.clear()
    p = M.part("Body")
    g = random.Random(47)
    carcass(p, g)
    middle_bay(p, g)
    top_works(p, g)
    well(p, g)
    # what the arm stands on, screwed to the cabinet's upright
    x, y, z = ARM[0]
    p.add(box((.016, .110, .200), .004, 2), T(-.276, y - .015, z), "frame")
    for a in (-1, 1):
        for b in (-1, 1):
            p.bolt(T(-.2675, y - .015 + a * .042, z + b * .085) @ AX["x"], .0055, .005, "steel")
    for s in (-1, 1):
        p.add(prism([(-.272, z - .060), (-.272, z + .060), (x + .012, z + .026), (x + .026, z), (x + .012, z - .026)], .010, .002, 2), T(0, y + s * .030, 0), "frame")
        p.add(lathe([(.014, 0), (.016, .003), (.012, .009), (0, .010)], 20), T(x, y + s * .035, z) @ AX["y" if s > 0 else "-y"], "steel")
    p.add(tube([(-.262, y + .010, z - .09), (-.235, y + .012, z - .13), (-.262, y + .012, z - .22), (-.292, y + .012, z - .24)], .0060, 8, 5), None, "cable")
    cull(M, ("Body",), .60)
    # a hand has lain on the collar's front for years
    handled = greasy(scale)
    M.soft = [("cream", "handled", handled), ("green", "handled", handled)]
    M.relief = .20
    M.cap = 190000
    return M


def shutter(p, s):
    """Half of the lid: a shallow steel dish with ribs and a finger hole, hinged at y = s * LID."""
    C = T(*WELL, 0)
    n = 22
    R0 = .2335
    rim = [(R0 * math.cos(a), s * R0 * math.sin(a)) for a in np.linspace(.0085, math.pi - .0085, n)]
    p.add(prism(rim, .014, .003, 2), C @ T(0, 0, .990) @ FLAT, "cream")
    for r, h, mat in ((.205, .008, "cream"), (.160, .008, "green")):
        pts = [(r * math.cos(a), s * (r * math.sin(a))) for a in np.linspace(.10, math.pi - .10, n)]
        p.add(prism(pts, h, .003, 2), C @ T(0, 0, (.999 if r > .2 else 1.005)) @ FLAT, mat)
    for a in np.linspace(14, 166, 7):
        p.bolt(C @ R("z", s * a) @ T(.219, 0, .9985), .0046, .004, "steel")
    p.add(box((.440, .010, .020), .003, 2), C @ T(0, s * .0085, .993), "steel")  # the edge where the halves meet
    for x in (-.085, .085):  # hinge straps
        p.add(box((.032, .130, .006), .002, 2), C @ T(x, s * .172, 1.0045), "steel")
        p.add(cyl(.0120, .030, .002, 18), C @ T(x, s * LID, .985) @ AX["x"], "steel")
        p.add(box((.030, .016, .018), .003, 2), C @ T(x, s * (LID - .012), .994), "steel")
        for q in (.125, .165, .205):
            p.bolt(C @ T(x, s * q, 1.0082), .0042, .0035, "gun")
    m = C @ T(0, s * .070, 1.0095)
    p.add(lathe([(.030, 0), (.032, .003), (.027, .005), (.023, .001), (.022, -.004), (0, -.004)], 32), m, "steel")
    p.add(tube([m @ Vector((-.022, 0, 0)), m @ Vector((-.010, 0, .009)), m @ Vector((.010, 0, .009)), m @ Vector((.022, 0, 0))], .0035, 8, 4), None, "steel")
    # underneath: ribs and a pad that kept the core still
    for x in (-.12, 0, .12):
        p.add(box((.010, .150, .010), .002, 2), C @ T(x, s * .100, .980), "steel")
    p.add(box((.18, .070, .010), .003, 2), C @ T(0, s * .080, .977), "rubber")


def loaf(p, g):
    """The core: four kilos, a magnesium casting with a lens at one end, a handle, and the marks of somebody who tried to open it."""
    x, y, z = CORE
    C = T(x, y, z - .018)
    L, W, H = .150, .086, .072
    p.add(kit.loft([(-L, W * .86, -H * .84, H * .84, 5), (-L + .012, W, -H, H, 5), (L - .018, W, -H, H, 5), (L - .006, W * .94, -H * .92, H * .92, 5)], 44, 5, .6, 3), C, "frame")
    # the fins of its sides, cast with it
    for s in (-1, 1):
        for k in range(8):
            q = -.046 + k * .0130
            p.add(box((.210, .010, .0052), .0018, 2), C @ T(-.012, s * (W + .002), q), "frame")
        p.add(box((.018, .013, .116), .003, 2), C @ T(-.124, s * (W + .002), 0), "frame")
        p.add(box((.018, .013, .116), .003, 2), C @ T(.100, s * (W + .002), 0), "frame")
        for a in (-.124, .100):
            for b in (-1, 1):
                p.bolt(C @ T(a, s * (W + .0090), b * .046) @ AX["y" if s > 0 else "-y"], .0040, .0035, "steel")
        # sockets the clamps gripped
        for a in (-.075, .075):
            p.add(box((.040, .006, .020), .002, 2), C @ T(a, s * (W + .004), -.060), "steel")
    # front: enamelled cap, brass ring, the lens it sees with when it is carried
    p.add(prism([(-W * .90, -H * .80), (-W * .80, -H * .90), (W * .80, -H * .90), (W * .90, -H * .80), (W * .90, H * .80), (W * .80, H * .90), (-W * .80, H * .90), (-W * .90, H * .80)], .012, .003, 3), C @ T(L - .001, 0, 0) @ R("z", 90), "cream")
    m = C @ T(L + .005, .018, .004) @ AX["x"]
    p.add(lathe([(.041, -.001), (.043, .004), (.040, .010), (.034, .013), (.031, .009), (.030, .002)], 48), m, "brass")
    p.add(lathe([(.030, .002), (.026, .0010), (.018, -.002), (.011, -.004)], 40), m, "gun")
    p.add(lathe([(.030, .0045), (.022, .0085), (.012, .0100), (0, .0105)], 40), m, "glass")
    p.add(lathe([(.0072, .0098), (.0060, .0112), (0, .0116)], 24), m, "glow")
    for k in range(6):
        p.bolt(m @ R("z", 60 * k) @ T(.0375, 0, .0115), .0024, .002, "steel", washer=False)
    for k in range(5):  # slots it speaks through
        p.add(box((.0030, .0028, .044), .0010, 1), C @ T(L + .0055, -.036 - k * .0068, .004), "gun")
    for a in (-1, 1):
        for b in (-1, 1):
            p.bolt(C @ T(L + .0055, a * W * .80, b * H * .76) @ AX["x"], .0034, .003, "steel")
    label(p, (x + L + .0052, -.050, z - .018 + .044), .040, .012, g)
    # top: a raised lid with sixteen screws, three of them gone, and scratches where a bar slipped
    p.add(box((.200, .118, .007), .0025, 2), C @ T(-.020, 0, H + .001), "cream")
    p.add(box((.150, .070, .003), .0012, 2), C @ T(-.020, 0, H + .0050), "green")
    spots = [(i * .046 - .112, s * .0515) for i in range(5) for s in (-1, 1)] + [(s * .092 - .020, q * .022) for s in (-1, 1) for q in (-1, 0, 1)]
    for i, (a, b) in enumerate(spots):
        if i in (3, 4, 12):
            p.add(cyl(.0032, .0010, 0, 12), C @ T(a, b, H + .0044), "gun")
        else:
            p.bolt(C @ T(a, b, H + .0058), .0036, .003, "steel", washer=False)
    for i in range(7):
        p.add(box((g.uniform(.018, .046), .0011, .0007), 0, 1), C @ T(.040 + g.uniform(-.02, .02), .030 + i * .0042, H + .0073) @ R("z", g.uniform(8, 24)), "steel")
    # the handle, folded over to one side, leather round the grip
    p.add(tube([C @ Vector(v) for v in ((-.098, -.030, H + .006), (-.100, -.038, H + .022), (-.082, -.043, H + .031), (.042, -.043, H + .031), (.060, -.038, H + .022), (.058, -.030, H + .006))], .0048, 10, 5), None, "steel")
    p.add(tube([C @ Vector((-.070 + k * .0148, -.043, H + .0312)) for k in range(8)], .0088, 14, 3, .0074), None, "leather")
    for a in (-.098, .058):
        p.add(box((.020, .022, .012), .003, 2), C @ T(a, -.026, H + .007), "frame")
        p.add(cyl(.0042, .026, .001, 12), C @ T(a, -.029, H + .010) @ AX["x"], "steel")
    # back: the plug it lived on, two broken seals
    p.add(box((.010, .120, .086), .003, 2), C @ T(-L - .002, 0, -.004), "polymer")
    for i in range(8):
        for j in range(4):
            p.add(lathe([(.0036, 0), (.0040, .003), (.0024, .0032), (.0020, .001), (0, .001)], 10), C @ T(-L - .0068, (i - 3.5) * .0132, (j - 1.5) * .0165 - .004) @ AX["-x"], "brass")
    for s in (-1, 1):
        p.add(tube([C @ Vector((-L - .004, s * .066, .030)), C @ Vector((-L - .013, s * .071, .020)), C @ Vector((-L - .010, s * .074, .002))], .0011, 5, 4), None, "brass")
        p.add(cyl(.0062, .0034, .0008, 14), C @ T(-L - .010, s * .074, -.002) @ AX["x"], "alloy")
    p.add(box((.080, .0016, .034), .0004, 1), C @ T(-.020, W * .985 + .0082, .026), "brass")  # its plate, across the fins


def arm_low(p):
    a, b = Vector(ARM[0]), Vector(ARM[1])
    d = (b - a).normalized()
    up = Vector((-d.z, 0, d.x))
    for s in (-1, 1):
        o = Vector((0, s * .016, 0))
        p.add(tube([a + o, b + o], .0075, 12, 1), None, "steel")
    p.add(cyl(.020, .052, .003, 26), T(*a) @ AX["y"], "frame")
    p.add(cyl(.018, .054, .003, 26), T(*b) @ AX["y"], "frame")
    for q in (.12, .5, .86):
        c = a.lerp(b, q)
        p.add(box((.022, .054, .022), .003, 2), frame(c, d, Vector((0, 1, 0))) @ T(0, 0, 0), "frame")
    # the spring that carries it, on two pins, and the cable along its back
    s0, s1 = a + d * .070 + up * .030, a + d * .300 + up * .030
    for e in (s0, s1):
        p.add(cyl(.0050, .048, .001, 14), T(*e) @ AX["y"], "steel")
        p.add(box((.012, .010, .036), .002, 2), frame(e - up * .015, up, Vector((0, 1, 0))), "frame")
    turns = 22
    coil = []
    for i in range(turns * 9 + 1):
        t = i / (turns * 9)
        q = 2 * math.pi * turns * t
        coil.append(s0.lerp(s1, .08 + .84 * t) + up * (.0098 * math.cos(q)) + Vector((0, .0098 * math.sin(q), 0)))
    p.add(tube([s0] + coil + [s1], .0017, 5, 1), None, "alloy")
    p.add(tube([a - up * .012, a + d * .10 - up * .024, a + d * .24 - up * .021, a + d * .40 - up * .026, b - up * .014], .0052, 8, 6), None, "cable")
    for q in (.22, .58):
        p.add(tube([a.lerp(b, q) + up * (.026 * math.cos(w) - .010) + Vector((0, .024 * math.sin(w), 0)) for w in np.linspace(0, 2 * math.pi, 13)], .0018, 5, 1), None, "polymer")


def arm_high(p):
    a, b = Vector(ARM[1]), Vector(ARM[2])
    d = (b - a).normalized()
    up = Vector((-d.z, 0, d.x))
    c = a.lerp(b, .5)
    p.add(tube([a, b - d * .012], .0100, 16, 1), None, "cream")
    for q in (.10, .9):
        p.add(lathe([(.0100, -.012), (.0135, -.010), (.0135, .010), (.0100, .012)], 22), frame(a.lerp(b, q), d, Vector((0, 1, 0))), "brass")
    for s in (-1, 1):
        p.add(prism([(-.020, -.012), (.050, -.010), (.058, 0), (.050, .010), (-.020, .012)], .005, .0015, 2), T(*a) @ T(0, s * .032, 0) @ R("y", math.degrees(math.atan2(-d.z, d.x))), "frame")
        p.add(lathe([(.017, 0), (.019, .003), (.015, .008), (.005, .009), (0, .009)], 22), T(*a) @ T(0, s * .034, 0) @ AX["y" if s > 0 else "-y"], "steel")
    # a wing screw that nobody has tightened
    m = T(*a) @ T(0, .044, 0) @ AX["y"]
    for s in (-1, 1):
        p.add(box((.018, .005, .012), .002, 2), m @ T(s * .012, 0, .008) @ R("y", s * -20), "brass")
    p.add(tube([a - up * .014, a + d * .07 - up * .034, c - up * .030, b - d * .06 - up * .024, b - up * .004], .0050, 8, 6), None, "cable")
    p.add(tube([a.lerp(b, .55) + up * (.022 * math.cos(w) - .012) + Vector((0, .016 * math.sin(w), 0)) for w in np.linspace(0, 2 * math.pi, 13)], .0018, 5, 1), None, "polymer")
    p.add(cyl(.013, .030, .002, 20), T(*b) @ AX["y"], "frame")
    # tape round a crack
    p.add(lathe([(.0102, -.020), (.0118, -.018), (.0122, -.004), (.0116, .002), (.0121, .012), (.0104, .019)], 18), frame(a.lerp(b, .34), d, Vector((0, 1, 0))), "wool")


def eye(p):
    """What it looks at you with: a survey lens in a dented hood, four little lamps round it and one small light far inside."""
    m = T(*ARM[2]) @ AX["x"]
    for s in (-1, 1):  # yoke
        p.add(prism([(-.016, -.014), (.030, -.012), (.036, 0), (.030, .012), (-.016, .014)], .005, .0015, 2), T(*ARM[2]) @ T(0, s * .0185, 0), "steel")
    p.add(lathe([(.030, .012), (.046, .016), (.052, .026), (.052, .078), (.055, .082), (.055, .094), (.050, .098)], 48), m, "cream")
    p.add(lathe([(0, .010), (.030, .012)], 48), m, "frame")
    for k in range(10):  # cooling ribs of the barrel
        p.add(box((.0050, .004, .040), .0012, 2), m @ R("z", 36 * k + 18) @ T(.0530, 0, .052), "cream")
    p.add(lathe([(.050, .098), (.053, .102), (.052, .116), (.047, .118), (.044, .108), (.043, .096)], 48), m, "brass")
    p.add(lathe([(.043, .096), (.036, .092), (.028, .080), (.020, .074)], 40), m, "gun")
    p.add(lathe([(.034, .0935), (.026, .0990), (.014, .1020), (0, .1030)], 40), m, "glass")
    p.add(lathe([(.0082, .1020), (.0066, .1040), (0, .1046)], 24), m, "glow")  # taken off again for the housing left behind (core_export.py)
    for k in range(4):
        q = m @ R("z", 45 + 90 * k) @ T(.0395, 0, .097)
        p.add(lathe([(.0040, -.002), (.0042, .002), (.0026, .0042), (0, .0048)], 12), q, "lamp")
    for k in range(8):
        p.bolt(m @ R("z", 45 * k) @ T(.0500, 0, .1172), .0022, .002, "steel", washer=False)
    # hood: a bent half tube, one corner dented in
    bm = bmesh.new()
    rows = []
    for u in np.linspace(0, 1, 8):
        rows.append([])
        for a in np.linspace(-68, 68, 21):
            r = .0585 + .004 * u - (.007 * math.exp(-(((a - 46) / 16) ** 2 + ((u - 1) / .35) ** 2)))
            z = .066 + .092 * u - .020 * u * (abs(a) / 68) ** 2
            rows[-1].append(bm.verts.new((-r * math.cos(math.radians(a)), r * math.sin(math.radians(a)), z)))
    faces = [bm.faces.new((rows[i][j], rows[i][j + 1], rows[i + 1][j + 1], rows[i + 1][j])) for i in range(7) for j in range(20)]
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.solidify(bm, geom=faces, thickness=.0016)
    p.add(bm, m, "green")
    for a in (-50, 0, 50):
        p.bolt(m @ R("z", 180 + a) @ T(.0592, 0, .076) @ AX["x"], .0030, .0025, "steel")
    # a dial ring nobody turns any more, and the cable into its back
    for k in range(36):
        p.add(box((.0010, .0010, .0060 if k % 3 else .0095), 0, 1), m @ R("z", 10 * k) @ T(.0553, 0, .088), "gun")
    p.add(cyl(.0100, .022, .002, 16), m @ T(.020, 0, .004), "rubber")
    p.add(tube([m @ Vector((.020, 0, -.004)), m @ Vector((.030, .004, -.024)), m @ Vector((.018, .010, -.034)), m @ Vector((.002, .006, -.016))], .0045, 8, 5), None, "cable")


def parts():
    M = kit.Model("ShipCoreParts")
    M.palette = dict(COLOURS, frame=dict(COLOURS["frame"], tint=(88, 88, 84)))  # the loaf is bare casting, lighter than the deck's iron
    M.info_mud, M.lift = 0.02, 0.0
    M.muzzles, M.fx, M.hits, M.layered, M.wear = [], {}, 0, True, 0  # thin plates count as all edge: any wear eats them
    M.focus = {"Core": 1.5, "Eye": 1.8}
    g = random.Random(9)
    for name, s in (("LidL", 1), ("LidR", -1)):
        shutter(M.part(name, (WELL[0], s * LID, .985)), s)
    loaf(M.part("Core", CORE), g)
    arm_low(M.part("ArmLow", ARM[0]))
    arm_high(M.part("ArmHigh", ARM[1], "ArmLow"))
    eye(M.part("Eye", ARM[2], "ArmHigh"))
    M.relief = .20
    M.cap = 130000
    return M
