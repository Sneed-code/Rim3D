"""The Concord's arms as in sneed's pictures: IMP_PIECE=Carbine | Saber | SaberScabbard | RotaryCannon. x forward (muzzle, point), y left, z up; the trigger grip at the origin."""
import os
from relief import *
from legion import PAL as LPAL, fr, lens, lit, slab

PIECE = os.environ.get("IMP_PIECE", "Carbine")
PAL = dict(LPAL)
PAL.update({
    "gun": dict(scan="Metal012", tile=0.20, tint=(82, 82, 85), detail=1.0, rough=0.44, metal=1, bump=0.00006),
    "frame": dict(scan="PaintedMetal004", tile=0.22, tint=(58, 60, 64), detail=1.0, rough=0.50, rvar=0.8, paint=1, bump=0.00010),
    "steel": dict(scan="Metal012", tile=0.2, tint=(138, 136, 132), detail=1.0, rough=0.38, metal=1, bump=0.00005),
    "alloy": dict(scan="Metal012", tile=0.2, tint=(140, 138, 134), detail=1.0, rough=0.34, metal=1, bump=0.00003),
    "carbon": dict(scan="Rubber004", tile=0.12, tint=(58, 46, 38), detail=0.9, rough=0.62, bump=0.0002),
})
LEFT, RIGHT = (lambda x, y, z: T(x, y, z) @ Matrix(((-1, 0, 0, 0), (0, 0, 1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))), (lambda x, y, z: T(x, y, z) @ Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1))))
TOP = lambda x, y, z: T(x, y, z) @ Matrix(((0, 1, 0, 0), (-1, 0, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1)))


def both(p, y, pts, th, mat="frame", **k):
    """The same worn plate on both flanks; points in (x, z)."""
    rel(p, plane(RIGHT(0, -y, 0)), pts, th, mat, **k)
    k = dict(k)
    fl = lambda g: aff.scale(g if hasattr(g, "buffer") else Polygon(g), -1, 1, origin=(0, 0))
    if "fields" in k:
        k["fields"] = [(fl(q[0]),) + tuple(q[1:]) for q in k["fields"]]
    if "grooves" in k:
        k["grooves"] = [[(-a, b) for a, b in g] for g in k["grooves"]]
    if "holes" in k:
        k["holes"] = [fl(q) for q in k["holes"]]
    if isinstance(k.get("rivets"), list):
        k["rivets"] = [(-a, b) for a, b in k["rivets"]]
    rel(p, plane(LEFT(0, y, 0)), fl(pts), th, mat, **k)


def rail(p, x0, x1, z, w=.021, mat="gun"):
    p.box((x1 - x0, w * .7, .006), ((x0 + x1) / 2, 0, z + .003), mat, .001, 1)
    n = int((x1 - x0) / .0100)
    for i in range(n):
        p.add(loft([(-.0026, w * .5, 0, .0062, 5), (.0026, w * .5, 0, .0062, 5)], 12, 5, sub=1), T(x0 + (x1 - x0) * (i + .5) / n, 0, z + .005), mat)


def ring(p, x, r, w, mat="gun", at=(0, 0), n=32, ri=None):
    p.lathe([(ri or r * .8, 0), (r * .96, 0), (r, w * .15), (r, w * .85), (r * .96, w), (ri or r * .8, w)], (x, *at), "x", mat, n)


def coil(p, x0, x1, r, n, at=(0, 0), core="glow"):
    """Glowing turns between dark spacers, in a cage."""
    p.lathe([(r * .80, 0), (r * .80, x1 - x0)], (x0, *at), "x", "glass", 28)
    for i in range(n):
        x = x0 + (x1 - x0) * (i + .5) / n
        d = (x1 - x0) / n * .30
        p.lathe([(r * .78, -d), (r * .95, -d * .8), (r, 0), (r * .95, d * .8), (r * .78, d)], (x, *at), "x", core, 28)


def scope(p, x, z, L=.115, r=.0165):
    p.lathe([(0, 0), (r * .92, 0), (r * 1.02, .004), (r * 1.02, .022), (r * .80, .030), (r * .80, L * .60), (r * 1.10, L * .72), (r * 1.22, L * .78), (r * 1.22, L - .003), (r * 1.10, L), (r * 1.06, L - .010)], (x, 0, z), "x", "gun", 36)
    p.lathe([(r * 1.07, L - .010), (r * .6, L - .005), (0, L - .003)], (x, 0, z), "x", "glow", 28)
    p.add(box((.034, r * 1.9, r * 2.05), .004, 2), T(x + L * .40, 0, z), "gun")
    p.cyl(r * .52, .014, (x + L * .40, 0, z + r * 1.25), "z", "steel", .001, 20)
    p.cyl(r * .52, .014, (x + L * .40, -r * 1.25, z), "y", "steel", .001, 20)
    for dx in (.24, .56):
        p.box((.014, r * 1.5, r * 1.7), (x + L * dx, 0, z - r * 1.2), "gun", .002)
        for s in (-1, 1):
            p.cyl(.0036, .004, (x + L * dx, s * r * .78, z - r * 1.5), "y", "steel", .0006, 6)


def carbine():
    """The guard's carbine, after the picture: a wide hand guard with lit cells in it, a long rail, a round sight, a slotted brake, brown grips."""
    M = Model("Gun_ConcordCarbine")
    p = M.part("Body")
    Z = .080  # the bore
    # ---- lower receiver, magazine well, grip ----
    low = chamfer([(-.052, .030), (.040, .022), (.066, .006), (.160, .000), (.172, .020), (.172, .066), (-.062, .066)], .005)
    p.add(prism(low, .036, .004, 2), None, "gun")
    both(p, .0180, chamfer([(-.050, .032), (.040, .025), (.068, .009), (.156, .003), (.168, .021), (.168, .064), (-.058, .064)], .004), .0045, "gun", bv=.0018, back=.003, step=.008, rivets=[(-.038, .046), (.158, .056), (.052, .040)], rr=.0042, gw=.0022, gd=.002,
         grooves=[[(.062, .066), (.066, .036), (.074, .008)], [(-.058, .050), (.000, .044), (.062, .046)]], fields=[(rect(.086, .049, .150, .057), .0016, "steel", .001)])
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        m = F(.022, s_ * .0225, .050)  # the switch
        p.add(lathe([(.0095, -.002), (.0095, .003), (.0080, .0045), (0, .0045)], 24), m, "steel")
        p.add(box((.020, .0052, .0036), .0012, 1), m @ T(-.006, 0, .006) @ R("z", 14), "steel")
        p.add(cyl(.0052, .006, .001, 16), F(-.014, s_ * .0225, .052), "steel")
        insignia(p, plane(F(.116, s_ * .0225, .030)), 0, 0, .0135, 0, .0014, stand_in=orbit(.0135), step=.004)
    g = [(-.022, .032), (.028, .032), (.021, -.008), (.010, -.052), (.000, -.092), (-.046, -.082), (-.043, -.040), (-.034, .005)]
    p.add(prism(g, .032, .0085, 3), None, "carbon")
    for i in range(9):
        p.add(box((.030, .0336, .0026), .0008, 1), T(-.021 - .0024 * i, 0, -.008 - .0082 * i) @ R("y", 14), "rubber")
    p.tube([(.024, 0, .004), (.034, 0, -.022), (.062, 0, -.026), (.076, 0, -.008), (.078, 0, .010)], .0044, "gun", 10)
    p.add(taper([(.044, 0, .026), (.039, 0, .006), (.046, 0, -.012)], .0044, .0030, 8, .8), None, "steel")
    # ---- upper receiver ----
    up_ = chamfer([(-.060, .064), (.205, .064), (.205, .112), (.190, .124), (-.040, .124), (-.062, .106)], .005)
    p.add(prism(up_, .038, .005, 2), None, "gun")
    both(p, .0190, chamfer([(-.056, .068), (.200, .068), (.200, .108), (.186, .118), (-.040, .118), (-.057, .102)], .004), .0045, "gun", bv=.0020, back=.003, step=.008, rivets=[(-.044, .078), (.190, .078), (-.034, .108)], rr=.0040, gw=.0022, gd=.002,
         grooves=[[(.052, .068), (.052, .118)], [(-.012, .118), (.000, .094), (.052, .094)], [(.156, .068), (.164, .118)]], fields=[(chamfer([(.062, .078), (.148, .078), (.148, .110), (.062, .110)], .003), -.0055, "glass")])
    for s_ in (-1, 1):  # the bolt shows in the port
        p.cyl(.0120, .080, (.105, s_ * .0110, .094), "x", "steel", .002, 24)
        for i in range(4):
            p.cyl(.0126, .005, (.080 + .012 * i, s_ * .0110, .094), "x", "gun", .001, 24)
        p.box((.052, .010, .020), (.028, s_ * .024, .098), "gun", .003)
    p.cyl(.0088, .030, (-.028, -.027, .090), "y", "steel", .002, 20)
    # raised block and charging lugs on top of the back end
    slab(p, TOP(-.022, 0, .124), rect(-.017, -.030, .017, .030), .010, "gun", bv=.003, back=.004)
    for x in (-.040, -.022, -.004):
        p.box((.010, .040, .014), (x, 0, .137), "gun", .003)
    # ---- stock ----
    p.lathe([(.0190, 0), (.0215, .003), (.0215, .100), (.0190, .104)], (-.158, 0, .090), "x", "gun", 32)
    p.lathe([(.0230, 0), (.0270, .003), (.0270, .020), (.0230, .024)], (-.084, 0, .090), "x", "steel", 32)
    for i in range(4):
        ring(p, -.146 + .015 * i, .0234, .006, "gun", (0, .090), 28)
    st = chamfer([(-.312, .118), (-.150, .118), (-.136, .104), (-.136, .072), (-.168, .060), (-.232, -.022), (-.312, -.040)], .009)
    hole = chamfer([(-.284, .058), (-.196, .052), (-.244, -.004), (-.284, -.012)], .007)
    P_ = Polygon(st).difference(Polygon(hole))
    both(p, .0135, st, .0085, "carbon", bv=.0032, back=.0135, holes=[hole], rivets=[(-.152, .092), (-.296, .098), (-.294, -.022), (-.216, .012)], rr=.0048, gw=.0024, gd=.0022, grooves=[[(-.312, .084), (-.168, .084), (-.150, .096)]], wall="carbon")
    p.add(prism(chamfer([(-.300, .112), (-.142, .112), (-.142, .132), (-.160, .138), (-.292, .138)], .006), .044, .007, 3), None, "carbon")
    p.add(prism([(-.322, .134), (-.304, .134), (-.304, -.042), (-.322, -.046)], .046, .006, 2), None, "gun")
    p.add(prism([(-.336, .136), (-.320, .136), (-.320, -.050), (-.336, -.054)], .048, .007, 2), None, "rubber")
    # ---- magazine ----
    mg = [(.078, .012), (.160, .012), (.164, -.040), (.180, -.112), (.100, -.128), (.086, -.050)]
    p.add(prism(mg, .030, .0035, 2), None, "gun")
    both(p, .0148, chamfer([(.082, .008), (.156, .008), (.160, -.040), (.174, -.106), (.104, -.120), (.090, -.050)], .003), .0030, "gun", bv=.0012, back=.002, step=.008, fields=[([(.093 + .019 * i, -.006), (.103 + .019 * i, -.006), (.105 + .019 * i, -.045), (.119 + .019 * i, -.100 + .003 * i), (.109 + .019 * i, -.102 + .003 * i), (.095 + .019 * i, -.045)], -.0026, None) for i in range(3)])
    p.add(prism([(.096, -.118), (.182, -.100), (.187, -.114), (.099, -.134)], .038, .003, 2), None, "steel")
    # ---- hand guard ----
    x0, x1 = .200, .500
    for x in (x0, x1 - .018):
        p.add(loft([(x, .031, .016, .126, 6), (x + .018, .031, .016, .126, 6)], 32, 6, sub=1), None, "gun")
    p.add(box((x1 - x0, .040, .022), .003, 2), T((x0 + x1) / 2, 0, .115), "gun")
    p.add(box((x1 - x0, .036, .014), .003, 2), T((x0 + x1) / 2, 0, .044), "gun")
    p.lathe([(.0130, 0), (.0130, x1 - x0)], (x0, 0, Z), "x", "gun", 28)
    # cells: chrome ends, two lit tubes in a row
    for a, b in ((.262, .300), (.316, .354)):
        p.lathe([(.0205, 0), (.0225, .003), (.0225, b - a - .003), (.0205, b - a)], (a, 0, Z), "x", "glow", 32)
        for x in (a - .010, b - .001):
            p.lathe([(.016, 0), (.0250, .001), (.0265, .004), (.0265, .008), (.0250, .011), (.016, .012)], (x, 0, Z), "x", "steel", 32)
    for i in range(5):
        p.lathe([(.016, 0), (.0232, .001), (.0240, .003), (.0232, .005), (.016, .006)], (.216 + .0072 * i, 0, Z), "x", "alloy", 32)
    win = chamfer([(.238, .062), (.368, .062), (.380, .074), (.380, .100), (.226, .100), (.226, .074)], .004)
    sl = [chamfer([(.402 + .044 * i, .092), (.434 + .044 * i, .092), (.434 + .044 * i, .102), (.402 + .044 * i, .102)], .0045) for i in range(2)] + [chamfer([(.402 + .044 * i, .058), (.434 + .044 * i, .058), (.434 + .044 * i, .068), (.402 + .044 * i, .068)], .0045) for i in range(2)]
    both(p, .0275, chamfer([(x0 + .004, .046), (x1, .046), (x1, .108), (x1 - .014, .122), (x0 + .004, .122)], .005), .0050, "gun", bv=.0022, back=.007, step=.008, holes=[win] + sl, rivets=[(.212, .056), (.392, .080), (.488, .114), (.212, .112), (.488, .056)], rr=.0036, gw=.0022, gd=.002, grooves=[[(.390, .046), (.390, .122)]], wall="gun")
    # brown grips under it, cut with slanting slots
    gp = chamfer([(x0 + .008, .006), (x1 - .090, .010), (x1 - .070, .022), (x1 - .066, .046), (x0 + .008, .046)], .006)
    p.add(prism([(x0 + .006, .006), (x1 - .090, .010), (x1 - .066, .050), (x0 + .006, .050)], .046, .006, 2), None, "gun")
    both(p, .0235, gp, .0085, "carbon", bv=.0032, back=.005, rivets=[(.216, .038), (.424, .038)], rr=.0040, fields=[([(.232 + .022 * i, .014), (.241 + .022 * i, .014), (.249 + .022 * i, .037), (.240 + .022 * i, .037)], -.0060, "gun") for i in range(8)])
    # the block where the cables start, the slim lamp body they feed
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        slab(p, F(.186, s_ * .0275, .092), chamfer([(-.030, -.017), (.032, -.017), (.032, .012), (.022, .019), (-.030, .019)], .004), .011, "gun", bv=.0026, back=.006, fields=[(rect(-.022 + .0085 * i, -.010, -.017 + .0085 * i, .012), -.004, "glass", .0006) for i in range(5)])
        q = lambda pts: [(x, s_ * y, z) for x, y, z in pts]
        p.tube(q([(.216, .036, .086), (.240, .042, .072), (.272, .041, .058), (.310, .041, .060), (.350, .042, .052), (.388, .042, .050)]), .0036, "shell", 10)
        p.tube(q([(.216, .036, .080), (.236, .043, .060), (.270, .043, .052), (.306, .040, .048), (.346, .043, .058), (.388, .042, .046)]), .0036, "shell", 10)
        p.lathe([(0, 0), (.0070, 0), (.0085, .004), (.0085, .012), (.0125, .016), (.0125, .030), (.0110, .032), (.0110, .036), (.0140, .040), (.0140, .082), (.0120, .085), (.0120, .096), (.0135, .098), (.0135, .108), (.0100, .110), (.0090, .106)], (.386, s_ * .044, .048), "x", "gun", 32)
        p.lathe([(.0146, .044), (.0152, .046), (.0152, .050), (.0146, .052)], (.386, s_ * .044, .048), "x", "brass", 32)
        p.lathe([(0, .108), (.0088, .107)], (.386, s_ * .044, .048), "x", "glow", 24)
        for x in (.432, .456):
            p.box((.010, .018, .034), (x, s_ * .036, .052), "steel", .002)
    # ---- barrel, brake, the second tube, a red pointer ----
    p.lathe([(.0125, 0), (.0125, .110)], (x1 - .010, 0, Z), "x", "steel", 32)
    ring(p, x1, .0235, .024, "gun", (0, Z))
    p.lathe([(.0150, 0), (.0185, .002), (.0185, .022), (.0160, .026), (.0160, .032), (.0180, .034), (.0180, .042), (.0150, .044)], (x1 + .032, 0, Z), "x", "steel", 32)
    BR = Shell([(0, 0, 0, .0205, .0205, 2), (.110, 0, 0, .0205, .0205, 2)], np.array(T(x1 + .090, 0, Z) @ Matrix(((0, 0, 1, 0), (0, 1, 0, 0), (-1, 0, 0, 0), (0, 0, 0, 1)))), smooth=0)
    pr = math.pi * .0205
    slot = [LineString([(pr * (-.75 + .5 * i), -.024), (pr * (-.75 + .5 * i), .026)]).buffer(.0062, 6) for i in range(4)]
    rel(p, BR.map(180, .055), rect(-pr * .999, -.052, pr * .999, .052), .0035, "steel", bv=.0014, back=.004, two=True, holes=slot, step=.006, grit=.4)
    p.lathe([(.0128, -.004), (.0215, -.004), (.0245, .000), (.0245, .010), (.0210, .013)], (x1 + .090, 0, Z), "x", "steel", 36)
    p.lathe([(.0205, .100), (.0245, .103), (.0245, .114), (.0225, .118), (.0135, .116), (.0120, .080)], (x1 + .090, 0, Z), "x", "steel", 36)
    p.lathe([(.0130, 0), (.0130, .108)], (x1 + .088, 0, Z), "x", "glass", 24)
    p.cyl(.0085, .034, (x1 + .012, .0, .112), "x", "steel", .002, 24)
    p.add(prism(chamfer([(x1 - .070, .044), (x1 + .004, .044), (x1 + .004, .000), (x1 - .012, -.010), (x1 - .070, -.004)], .005), .044, .004, 2), None, "gun")
    both(p, .022, chamfer([(x1 - .064, .038), (x1 - .002, .038), (x1 - .002, .004), (x1 - .064, .002)], .004), .004, "gun", bv=.0016, back=.002, rivets=[(x1 - .050, .020), (x1 - .014, .012)], rr=.0042)
    p.lathe([(0, 0), (.0150, 0), (.0165, .003), (.0165, .030), (.0135, .034), (.0135, .046), (.0170, .049), (.0170, .062), (.0150, .065), (.0085, .063), (.0080, .040)], (x1, 0, .018), "x", "steel", 36)
    p.cyl(.0105, .062, (x1 - .030, 0, -.020), "x", "gun", .003, 28)
    p.lathe([(0, 0), (.0095, 0), (.0115, .003), (.0115, .018), (.0100, .021), (.0060, .020)], (x1 + .001, 0, -.020), "x", "steel", 28)
    lens(p, fr(x1 + .020, 0, -.020), .0052, "lamp", "steel", .003)
    # ---- rail and sights ----
    rail(p, .010, x1 - .004, .126, .028)
    p.box((.034, .026, .010), (x1 - .024, 0, .137), "gun", .002)
    p.add(prism(chamfer([(x1 - .040, .140), (x1 - .006, .140), (x1 - .012, .166), (x1 - .026, .166)], .002), .009, .0015, 1), None, "gun")
    for s_ in (-1, 1):
        p.add(prism(chamfer([(x1 - .040, .138), (x1 - .008, .138), (x1 - .014, .162), (x1 - .030, .158)], .002), .005, .001, 1), T(0, s_ * .0105, 0), "gun")
    x, z, L = .000, .176, .150
    p.lathe([(0, 0), (.0215, 0), (.0245, .003), (.0245, .016), (.0215, .020), (.0215, .058), (.0225, .060), (.0225, .092), (.0215, .094), (.0225, .104), (.0275, .110), (.0275, .142), (.0255, .146), (.0238, .134)], (x, 0, z), "x", "gun", 44)
    p.lathe([(.0240, .134), (.012, .139), (0, .141)], (x, 0, z), "x", "glow", 32)
    p.lathe([(0, -.001), (.0190, -.001)], (x, 0, z), "x", "glass", 32)
    for i in range(9):
        a = 2 * math.pi * i / 9
        p.cyl(.0022, .014, (x + .008, .0246 * math.cos(a), z + .0246 * math.sin(a)), "x", "steel", .0005, 6)
    p.add(box((.044, .046, .044), .005, 2), T(x + .076, 0, z), "gun")
    for m in (T(x + .076, 0, z + .022), T(x + .076, -.023, z) @ AX["-y"], T(x + .076, .023, z) @ AX["y"]):
        p.add(lathe([(.0135, -.002), (.0135, .009), (.0115, .012), (.0100, .012), (.0090, .010), (0, .010)], 28), m, "steel")
        p.add(box((.016, .0030, .0022), .0006, 1), m @ T(0, 0, .0104) @ R("z", 30), "gun")
    p.add(cyl(.009, .010, .0015, 20), T(x + .038, -.022, z - .002) @ AX["-y"], "steel")
    p.add(prism(chamfer([(x + .020, .130), (x + .128, .130), (x + .118, .160), (x + .030, .160)], .004), .034, .003, 2), None, "gun")
    for dx in (.036, .110):
        for s_ in (-1, 1):
            p.cyl(.0060, .006, (x + dx, s_ * .018, .142), "y", "steel", .0010, 6)
    M.grit = .8
    pal = dict(PAL)
    pal["steel"], pal["gun"] = dict(PAL["steel"], tint=(112, 109, 104)), dict(PAL["gun"], tint=(66, 66, 68))
    M.palette, M.info_mud, M.dirt, M.chips, M.lift = pal, 0, .60, .06, 0
    M.muzzles, M.fx, M.edge_reach = [("Body", (x1 + .205, 0, Z))], {}, .0024
    return M


def curve(x, L, sag):
    return sag * (x / L) ** 2


def saber():
    M = Model("MeleeWeapon_ConcordSaber")
    p = M.part("Body")
    L, sag = .58, .075
    B0 = .060
    # blade: a hollow-ground single edge with a lit seam along the back
    bm = bmesh.new()
    rows = []
    N = 46
    for i in range(N + 1):
        t = i / N
        x = B0 + L * t
        z = curve(L * t, L, sag)
        w = .050 * (1 - .10 * t) * (1 if t < .86 else max(.02, 1 - ((t - .86) / .14) ** 1.6))
        back = z + .5 * .050 * (1 - .10 * t)
        P = [(back, .0032), (back - w * .18, .0036), (back - w * .22, .0022), (back - w * .44, .0022), (back - w * .48, .0034), (back - w * .80, .0020), (back - w, .0002)]
        rows.append([bm.verts.new((x, y, zz)) for zz, y in P] + [bm.verts.new((x, -y, zz)) for zz, y in reversed(P)])
    for a, b_ in zip(rows, rows[1:]):
        n = len(a)
        for i in range(n):
            j = (i + 1) % n
            q = bm.faces.new((a[i], b_[i], b_[j], a[j]))
            q.material_index = MI["alloy" if i not in (2, 10) else "steel"] + 100
    bm.faces.new(rows[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    p.add(bm, None, "alloy")
    # hilt: bound grip, gold guard with a knuckle bow, pommel
    p.add(loft([(-.075, .0125, -.020, .014, 2.6), (-.030, .0140, -.017, .017, 2.6), (.035, .0125, -.016, .016, 2.6)], 24, 2.6, sub=5), None, "polymer")
    for i in range(13):
        x = -.070 + .0082 * i
        p.add(taper([(x + .003 * math.sin(a) , .0138 * math.cos(a), .0178 * math.sin(a) - .001) for a in np.linspace(0, 2 * math.pi, 17)], .0014, .0014, 5), None, "chrome")
    p.lathe([(0, -.030), (.014, -.028), (.019, -.018), (.0165, -.004), (.013, .002), (0, .002)], (-.075, 0, -.004), "x", "brass", 28)
    p.lathe([(.0165, 0), (.0185, .003), (.0185, .008), (.0165, .011)], (.036, 0, 0), "x", "brass", 28)
    G = chamfer([(-.024, -.044), (.024, -.044), (.019, .0), (.027, .056), (-.027, .056), (-.019, .0)], .007)
    slab(p, T(.0485, 0, 0) @ Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))), G, .008, "brass", bv=.002, trim=.003, triml=.0012, two=True, back=.004)
    p.add(taper([(.050, 0, -.030), (.040, 0, -.052), (.000, 0, -.064), (-.050, 0, -.056), (-.084, 0, -.028), (-.092, 0, -.010)], .0085, .0065, 12, .6), None, "brass")
    p.add(taper([(.050, 0, .040), (.052, 0, .058), (.062, 0, .070)], .0060, .0050, 10, .7), None, "brass")
    p.add(ball(.0085, 14), T(.063, 0, .073), "brass")
    for s in (-1, 1):
        insignia(p, plane((LEFT if s > 0 else RIGHT)(.0485, s * .016, .002)), 0, 0, .012, 0, .003, nr=.0085, stand_in=sun(.012), step=.004)
    p.box((.020, .013, .012), (.066, 0, .012), "gun", .002)
    p.box((.012, .0138, .005), (.068, 0, .013), "glow", .001)
    M.grit = .5
    M.palette, M.info_mud, M.dirt, M.chips, M.lift = PAL, 0, .35, .0, 0
    M.muzzles, M.fx, M.edge_reach = [], {}, .0016
    return M


def saberscabbard():
    M = Model("Scabbard_ConcordSaber")
    p = M.part("Body")
    L, sag, B0 = .58, .075, .060
    c = lambda x: curve(x - B0, L, sag)
    X = np.linspace(B0 + .004, B0 + L + .018, 15)
    p.add(loft([(x, .0140, c(x) - .031, c(x) + .030, 3.6) for x in X], 30, 3.6, sub=3), None, "polymer")
    for x0, x1, m in ((B0 + .002, B0 + .060, "gun"), (B0 + .200, B0 + .228, "polymer"), (B0 + .300, B0 + .322, "polymer")):
        xs = np.linspace(x0, x1, 4)
        p.add(loft([(x, .0170, c(x) - .035, c(x) + .034, 3.8) for x in xs], 26, 3.4, sub=2), None, m)
    xs = np.linspace(B0 + L - .085, B0 + L + .022, 6)
    p.add(loft([(x, .0168, c(x) - .035, c(x) + .034, 3.6) for x in xs], 26, 3.2, sub=3), None, "brass")
    for s, F in ((1, LEFT), (-1, RIGHT)):
        lit(p, F(B0 + .030, s * .0178, c(B0 + .03)), .026, .016, 3)
        for z in (-.007, .007):  # gold lines down the case
            pts = [(x, s * .0145, c(x) + z) for x in np.linspace(B0 + .085, B0 + .190, 6)]
            p.add(taper(pts, .0018, .0018, 6), None, "brass")
            pts = [(x, s * .0145, c(x) + z) for x in np.linspace(B0 + .240, B0 + .290, 6)]
            p.add(taper(pts, .0018, .0018, 6), None, "brass")
        p.cyl(.0060, .004, (B0 + L - .060, s * .0172, c(B0 + L - .06)), "y", "steel", .001, 14)
        p.cyl(.0045, .004, (B0 + .214, s * .0172, c(B0 + .214)), "y", "steel", .001, 14)
    for x in (B0 + .214, B0 + .311):
        p.tube([(x - .010, 0, c(x) + .032), (x - .008, 0, c(x) + .046), (x + .008, 0, c(x) + .046), (x + .010, 0, c(x) + .032)], .0026, "steel", 8)
    M.grit = .5
    M.palette, M.info_mud, M.dirt, M.chips, M.lift = PAL, 0, .6, .04, 0
    M.muzzles, M.fx, M.edge_reach = [], {}, .0020
    return M


def rotarycannon():
    """The elite's gun, after the picture. The right hand closes on an upright grip in an open frame at the back (the origin), the left on a bent bar on top
    (.465, .058, .205). Three barrels turn round a glowing coil on the x axis."""
    M = Model("Gun_ConcordRotaryCannon")
    p = M.part("Body")
    # ---- rear: the grip in its open frame ----
    p.add(loft([(-.072, .020, -.022, .022, 2.6), (-.050, .0205, -.024, .024, 2.6), (0, .0185, -.021, .023, 2.6), (.050, .0205, -.024, .024, 2.6), (.078, .022, -.025, .025, 2.6)], 24, 2.6, sub=4), R("y", -90), "rubber")
    top = chamfer([(-.060, .078), (-.075, .108), (-.055, .142), (.150, .142), (.170, .120), (.170, -.085), (.120, -.128), (.040, -.128), (-.010, -.098), (-.118, -.060), (-.142, -.028), (-.120, .000), (-.090, -.006), (.020, -.062), (.058, -.040), (.058, .062), (.040, .078)], .006)
    p.add(prism(top, .058, .004, 2), None, "gun")
    both(p, .029, top, .009, "gun", bv=.0030, back=.004, rivets=[(-.045, .122), (.020, .126), (.150, .128), (-.120, -.030), (-.070, -.050), (.150, -.070), (.110, -.112)], rr=.0062, gw=.0034, gd=.003,
         grooves=[[(.058, .030), (.100, .046), (.100, .142)], [(.058, -.020), (.170, -.044)], [(-.030, .078), (-.018, .142)]])
    for s_, F in ((1, LEFT), (-1, RIGHT)):  # the pivot bolt, the gold mark on a sunk plate
        m = F(.040, s_ * .038, -.090)
        hub(p, m, .042, .020, "steel", "gun")
        p.add(lathe([(.044, -.004), (.052, -.002), (.052, .008), (.044, .010)], 40), m, "gun")
        slab(p, F(.116, s_ * .038, .066), chamfer([(-.036, -.062), (.036, -.062), (.036, .052), (-.036, .060)], .006), .005, "gun", bv=.0018, back=.002, fields=[(chamfer([(-.029, -.054), (.029, -.054), (.029, .045), (-.029, .052)], .005), -.004, "gun")])
        insignia(p, plane(F(.116, s_ * .040, .062)), 0, 0, .034, 0, .0055, stand_in=orbit(.034), step=.005)
    # lids on top, stacked and stepped
    for x0, x1, z, h_, w_ in ((-.050, .135, .142, .014, .072), (-.020, .105, .155, .013, .056), (.030, .085, .167, .007, .036), (.175, .360, .118, .020, .110), (.200, .335, .137, .016, .088), (.215, .262, .152, .008, .060), (.275, .322, .152, .008, .060)):
        slab(p, TOP((x0 + x1) / 2, 0, z), chamfer([(-w_ / 2, -(x1 - x0) / 2), (w_ / 2, -(x1 - x0) / 2), (w_ / 2, (x1 - x0) / 2), (-w_ / 2, (x1 - x0) / 2)], .007), h_, "gun", bv=.0035, back=.012, rivets=[(a * (w_ / 2 - .010), b * ((x1 - x0) / 2 - .012)) for a in (-1, 1) for b in (-1, 1)] if h_ > .01 else 0, rr=.0036)
    # ---- the receiver ----
    p.add(loft([(.150, .066, -.095, .108, 8), (.160, .074, -.100, .116, 8), (.392, .074, -.100, .116, 8)], 40, 8, sub=2), None, "gun")
    flank = chamfer([(.152, -.030), (.180, -.092), (.372, -.092), (.386, -.060), (.386, .074), (.360, .106), (.186, .106), (.152, .078)], .008)
    pit = chamfer([(.186, -.016), (.318, -.016), (.318, .076), (.300, .090), (.204, .090), (.186, .074)], .008)
    both(p, .074, flank, .013, "steel", bv=.0045, back=.006, rivets=[(.168, .062), (.168, -.020), (.372, .062), (.372, -.050), (.196, -.078), (.350, -.078)], rr=.0060, gw=.0034, gd=.003, fields=[(pit, -.010, "gun", .003)],
         grooves=[[(.152, -.034), (.335, -.034), (.335, .106)], [(.262, -.034), (.262, -.092)]])
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        for z, w_ in ((.050, .108), (.010, .098)):  # two lit bars, each in its own heavy lip
            m = F(.252, s_ * .078, z)
            slab(p, m, chamfer([(-w_ / 2 - .010, -.018), (w_ / 2 + .010, -.018), (w_ / 2 + .010, .018), (-w_ / 2 - .010, .018)], .006), .012, "gun", bv=.0035, back=.004, fields=[(rect(-w_ / 2, -.0115, w_ / 2, .0115), -.006, "glass", .003)], grit=.4)
            for i in range(11):
                p.add(box((w_ / 11 * .62, .019, .004), .0012, 1), m @ T(w_ * ((i + .5) / 11 - .5), 0, .0075), "glow")
        m = F(.232, s_ * .086, -.062)  # cooling louvres
        slab(p, m, chamfer([(-.050, -.020), (.050, -.020), (.050, .020), (-.050, .020)], .005), .008, "gun", bv=.002, back=.003, fields=[(rect(-.041, -.0135 + .0100 * i, .041, -.0085 + .0100 * i), -.006, "glass", .001) for i in range(3)])
        slab(p, F(.334, s_ * .086, -.062), chamfer([(-.030, -.022), (.036, -.022), (.036, .022), (-.030, .022)], .006), .010, "gun", bv=.003, back=.003, rivets=[(-.020, 0), (.026, 0)], rr=.0045)
        slab(p, F(.356, s_ * .086, .040), chamfer([(-.014, -.040), (.014, -.040), (.014, .040), (-.014, .040)], .004), .010, "gun", bv=.003, back=.003, rivets=[(0, .028), (0, -.028)], rr=.004)
        for i in range(3):
            p.cyl(.0062, .010, (.300 + .016 * i, s_ * .088, .092), "y", "lamp" if i == 0 else "steel", .001, 14)
    # bulkhead: the heavy cross plate everything hangs from
    bulk = chamfer([(-.090, -.150), (-.062, -.222), (.062, -.222), (.090, -.150), (.096, .040), (.078, .128), (-.078, .128), (-.096, .040)], .010)
    rel(p, plane(fr(.432, 0, 0)), bulk, .012, "steel", bv=.0055, back=.058, two=True, rivets=[(a * x, y) for a in (-1, 1) for x, y in ((.076, -.150), (.050, -.205), (.082, .030), (.064, .110))], rr=.0062, wall="gun")
    for s_, F in ((1, LEFT), (-1, RIGHT)):
        slab(p, F(.412, s_ * .092, -.030), chamfer([(-.024, -.110), (.022, -.110), (.022, .100), (-.024, .070)], .006), .012, "gun", bv=.004, back=.010, rivets=[(0, -.092), (0, .066)], rr=.0055, grooves=[[(-.024, -.02), (.022, -.02)]])
    # ---- the drum: lying along the gun, cells showing through its open side ----
    dz, dy = -.196, -.030
    D = (.158, dy, dz)
    p.lathe([(0, 0), (.112, 0), (.122, .004), (.127, .010), (.127, .030), (.122, .034), (.100, .034), (.100, .150), (.122, .150), (.127, .154), (.127, .178), (.122, .186), (.104, .188), (.100, .192), (.094, .192), (.090, .188), (.040, .188), (.036, .196), (0, .196)], D, "x", "steel", 60)
    for i in range(22):
        a = math.radians(360 / 22 * i)
        c_ = (dy + .1105 * math.cos(a), dz + .1105 * math.sin(a))
        p.lathe([(0, .030), (.0125, .030), (.0135, .034), (.0135, .118), (.0110, .128), (.0110, .152), (0, .152)], (D[0], *c_), "x", "brass", 14)
    for x, n, r_ in ((.020, 14, .1275), (.166, 14, .1275)):
        for i in range(n):
            a = 2 * math.pi * i / n
            p.add(ball(.0050, 9, .6), T(D[0] + x, dy + r_ * math.cos(a), dz + r_ * math.sin(a)) @ R("x", math.degrees(a) - 90), "alloy")
    for i in range(10):
        a = 2 * math.pi * i / 10
        p.add(ball(.0048, 9, .6), T(D[0] + .189, dy + .070 * math.cos(a), dz + .070 * math.sin(a)) @ R("y", 90), "alloy")
    p.prism([(.130, -.095), (.392, -.095), (.392, -.150), (.340, -.120), (.150, -.120)], .060, None, "gun", .004)
    # ---- coil collar: lit turns behind a cage ----
    ax = T(.440, 0, 0) @ Matrix(((0, 0, 1, 0), (0, 1, 0, 0), (-1, 0, 0, 0), (0, 0, 0, 1)))
    CO = Shell([(0, 0, 0, .112, .112, 2), (.140, 0, 0, .112, .112, 2)], np.array(ax), smooth=0)
    fc = CO.map(180, .068)  # 180 is up
    per = math.pi * .112
    wins = [chamfer([(x - .055, -.042), (x + .055, -.042), (x + .055, .042), (x - .055, .042)], .012) for x in (-per * .75, -per * .25, per * .25, per * .75)]
    wins = [Polygon(q) for q in wins]
    rel(p, fc, [(-per * .998, -.066), (per * .998, -.066), (per * .998, .066), (-per * .998, .066)], .012, "steel", bv=.0035, back=.010, two=True, holes=wins, rivets=[(x + d, y) for x in (-per / 2, 0, per / 2) for d in (-.024, .024) for y in (-.046, .046)] , rr=.0050, wall="gun")
    coil(p, .455, .560, .108, 8)
    ring(p, .432, .131, .020, "gun", (0, 0), 56, .05)
    ring(p, .560, .131, .024, "steel", (0, 0), 56, .03)
    for a in (-90, 90, 180):  # clamps across the collar
        m = Matrix(on(CO.map(180 + a, .068), 0, 0, .012))
        p.add(box((.040, .124, .016), .004, 2), m, "gun")
        for y in (-.045, .045):
            p.add(cyl(.0095, .008, .0016, 6), m @ T(0, y, .010), "steel", smooth=False)
    # under-block with its spring, the gas pipe to a copper nozzle
    p.prism(chamfer([(.430, -.120), (.585, -.120), (.585, -.146), (.560, -.176), (.450, -.176), (.430, -.160)], .008), .070, None, "gun", .004)
    p.add(tube([(.455, -.040, -.150), (.545, -.040, -.150)], .013, 12, 6, ribs=.008), None, "steel")
    p.cyl(.017, .030, (.590, -.012, -.148), "x", "steel", .003, 24)
    p.tube([(.585, -.012, -.148), (.700, -.012, -.150), (.850, -.014, -.146)], .0105, "gun", 14)
    p.add(box((.050, .046, .044), .006, 2), T(.860, -.014, -.143), "gun")
    p.tube([(.860, -.014, -.146), (.900, -.020, -.158), (.945, -.034, -.176), (.985, -.050, -.166), (1.005, -.058, -.150)], .0100, "gun", 14, ribs=.007)
    d_ = Vector((.60, -.26, .55)).normalized().to_track_quat("Z", "Y").to_matrix().to_4x4()
    p.add(lathe([(.0095, -.006), (.0125, -.002), (.0125, .026), (.0100, .030), (.0100, .040), (.0118, .042), (.0118, .050), (.0060, .050), (.0060, .030)], 20), T(1.002, -.057, -.153) @ d_, "chrome")
    # ---- the bent bar on top for the left hand ----
    hy = .058
    p.prism(chamfer([(.330, .095), (.405, .095), (.405, .170), (.392, .232), (.356, .232), (.345, .170)], .010), .026, T(0, hy, 0), "gun", .004)
    for y in (hy + .014, hy - .014):
        p.add(cyl(.018, .008, .002, 28), T(.374, y, .205) @ AX["y"], "steel")
        p.add(cyl(.009, .013, .0016, 6), T(.374, y, .205) @ AX["y"], "gun", smooth=False)
    p.tube([(.372, hy, .205), (.410, hy, .205), (.520, hy, .205), (.560, hy, .200), (.592, hy + .004, .172), (.598, hy + .004, .100)], .0135, "steel", 18)
    p.tube([(.408, hy, .205), (.430, hy, .205), (.522, hy, .205)], .0185, "rubber", 18, ribs=.009)
    # ---- power hoses from the back ----
    p.add(lathe([(0, -.012), (.030, -.012), (.034, -.004), (.034, .022), (.030, .028), (.030, .046), (.036, .050), (.036, .066), (.024, .070), (0, .070)], 32), T(-.128, 0, -.040) @ R("y", 205), "steel")
    a_ = [(-.148, .014, -.086), (-.182, .016, -.160), (-.180, .020, -.250), (-.120, .040, -.318), (-.030, .085, -.320), (.040, .130, -.270)]
    p.tube(a_, .0205, "rubber", 16, ribs=.012)
    b_ = [(-.156, -.022, -.084), (-.205, -.026, -.165), (-.204, -.020, -.262), (-.136, .004, -.345), (-.034, .055, -.350), (.045, .110, -.300)]
    p.tube(b_, .0145, "shell", 14)
    p.tube([tuple(np.array(q) + (.004, -.026, .010)) for q in b_[:5]], .0095, "rubber", 12)
    for q0, q1 in ((1, 2), (3, 4)):
        c_ = (np.array(a_[q0]) + np.array(b_[q0])) / 2 + (0, -.004, 0)
        d_ = Vector(np.array(a_[q1]) - np.array(a_[q0]))
        p.add(box((.056, .086, .016), .010, 2), T(*c_) @ d_.to_track_quat("Z", "Y").to_matrix().to_4x4(), "brass")
    # ---- barrels ----
    X = .575
    b = M.part("Barrels", (X, 0, 0), "Body", spin=1)
    Rb, A3 = .074, (122, 238, 0)
    pos = [(Rb * math.cos(math.radians(a)), Rb * math.sin(math.radians(a))) for a in A3]
    def frame_(x, w_, grow, mat):  # a rounded three-lobed plate; hollow between the lobes so the coil shows
        g = unary_union([LineString([(0, 0), q]).buffer(.030) for q in pos] + [Point(q).buffer(.044 + grow, 16) for q in pos]).buffer(.030).buffer(-.030)
        rel(b, plane(fr(x, 0, 0)), g, .010, mat, bv=.0045, back=w_, two=True, grit=.8, rivets=[(q[0] * 1.42, q[1] * 1.42) for q in pos] + [(-q[0] * .62, -q[1] * .62) for q in pos], rr=.0055, wall="gun")
    frame_(X + .034, .024, .006, "steel")
    frame_(X + .268, .022, .000, "steel")
    b.lathe([(0, 0), (.019, 0), (.019, .240), (0, .240)], (X + .010, 0, 0), "x", "glass", 24)
    n = 15
    for i in range(n):
        x = X + .040 + .206 * (i + .5) / n
        b.lathe([(.0180, -.0052), (.0262, -.0046), (.0290, 0), (.0262, .0046), (.0180, .0052)], (x, 0, 0), "x", "glow", 26)
    for i, q in enumerate(pos):
        b.lathe([(.0310, .030), (.0310, .058), (.0290, .062), (.0290, .120), (.0305, .122), (.0305, .134), (.0290, .136), (.0290, .262)], (X, *q), "x", "steel", 32)
        b.lathe([(.0300, .264), (.0350, .268), (.0350, .284), (.0300, .288), (.0300, .304)], (X, *q), "x", "gun", 32)
        # the pierced heat shroud: slots in rows
        SH = Shell([(0, 0, 0, .0505, .0505, 2), (.170, 0, 0, .0505, .0505, 2)], np.array(T(X + .298, *q) @ Matrix(((0, 0, 1, 0), (0, 1, 0, 0), (-1, 0, 0, 0), (0, 0, 0, 1)))), smooth=0)
        pr = math.pi * .0505
        slots = [LineString([(pr * 2 * ((k + .5 * (r_ % 2) + .25) / 7 - .5), y - .0085), (pr * 2 * ((k + .5 * (r_ % 2) + .25) / 7 - .5), y + .0085)]).buffer(.0058, 6) for r_, y in enumerate((-.040, -.006, .028)) for k in range(7)]
        slots = [g for g in slots if abs(g.centroid.x) < pr - .008]
        rel(b, SH.map(180, .075), rect(-pr * .999, -.070, pr * .999, .070), .004, "chrome", bv=.0016, back=.004, two=True, holes=slots, step=.008, grit=.6)
        b.lathe([(.036, .300), (.0510, .300), (.0555, .305), (.0555, .314), (.0520, .317)], (X, *q), "x", "chrome", 36)
        b.lathe([(.0525, .436), (.0555, .439), (.0555, .458), (.0500, .468), (.0400, .470), (.0370, .474), (.0370, .506), (.0390, .509), (.0390, .524), (.0350, .529), (.0235, .527), (.0225, .440)], (X, *q), "x", "steel", 40)
        b.lathe([(.0330, .300), (.0330, .450)], (X, *q), "x", "glass", 28)
        b.lathe([(0, .455), (.024, .455)], (X, *q), "x", "glass", 24)
    M.grit = .8
    pal = dict(PAL)
    pal["chrome"] = dict(scan="Metal012", tile=0.16, tint=(124, 88, 68), detail=1.0, rough=0.40, metal=1, bump=0.00005)
    pal["brass"] = dict(PAL["brass"], tint=(126, 88, 54))
    M.palette, M.info_mud, M.dirt, M.chips, M.lift = pal, 0, .60, .06, 0
    M.muzzles, M.fx, M.edge_reach = [("Barrels", (X + .500, *q)) for q in pos], {}, .0028
    return M


def build():
    return globals()[PIECE.lower()]()
