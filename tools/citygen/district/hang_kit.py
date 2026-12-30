"""Floors, walls and what hangs on them in the homes, villas, offices and workshops one can go into (docs/design/city-rooms.md): boards, parquet and
concrete under foot; washed plaster, cloth between pilasters, painted block; paintings, a dresser rail, tools on their board. Same measures as
room_kit.py: 3 m squares; what hangs has the wall at y = 0. The paintings are cells of one sheet (art_sheet.py).
"""
import math
import random

import detail
import art_sheet
from core_kit import TAU, run
from kit import Mesh
from room_kit import CARD, DYE, fine, jar, painted, shut

GILT = "RAILBRASS"
ART = {name: (k % 4, k // 4, aspect) for k, (name, _, aspect) in enumerate(art_sheet.SOURCES)}


def canvas(m, name, x0, z0, x1, z1, y):
    """A painting over the oblong, cut to its shape rather than pulled."""
    i, j, aspect = ART[name]
    want = (x1 - x0) / (z1 - z0)
    cu, cv = min(1, want / aspect), min(1, aspect / want)
    pad = .004
    u = lambda t: (i + pad + (1 - 2 * pad) * (.5 + (t - .5) * cu)) / 4
    v = lambda t: 1 - (j + pad + (1 - 2 * pad) * (.5 + (.5 - t) * cv)) / 2
    m.face([(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)], "RM_ART", uv=[(u(0), v(0)), (u(1), v(0)), (u(1), v(1)), (u(0), v(1))])


def art(m, name, x, z, w, y=0.0, frame="gilt", light=False, h=None):
    """A painting w wide round (x, z), in a carved gilt frame, a dark one with a mount, or a thin one."""
    h = h or w / ART[name][2]
    x0, x1, z0, z1 = x - w / 2, x + w / 2, z - h / 2, z + h / 2
    loop = [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]
    f = min(.11, .05 + .05 * w)
    if frame == "gilt":
        detail.sweep(m, [(x0 - f, z0 - f), (x1 + f, z0 - f), (x1 + f, z1 + f), (x0 - f, z1 + f)], [(0, 0), (.004, .035), (f * .2, .052), (f * .4, .04), (f * .55, .03), (f * .75, .036), (f * .9, .02), (f + .004, .014)], y, GILT, (.8, .72, .6))
        if detail.LOD < 2:  # leaves in the corners
            for cx in (x0 - f * .5, x1 + f * .5):
                for cz in (z0 - f * .5, z1 + f * .5):
                    m.ball(cx, y - .042, cz, f * .5, .016, f * .5, GILT, 10, 6)
    elif frame == "mount":
        f = .07
        detail.sweep(m, [(x0 - f, z0 - f), (x1 + f, z0 - f), (x1 + f, z1 + f), (x0 - f, z1 + f)], [(0, 0), (.003, .024), (.018, .024), (.022, .014)], y, "RM_WOOD", (.3, .24, .2))
        painted(m, (.88, .86, .8), lambda: detail.sweep(m, [(x0 - f + .02, z0 - f + .02), (x1 + f - .02, z0 - f + .02), (x1 + f - .02, z1 + f - .02), (x0 - f + .02, z1 + f - .02)], [(0, .013), (f - .024, .013), (f - .019, .0095)], y, "VN_PAPER"))
    else:
        f = .02
        detail.sweep(m, [(x0 - f, z0 - f), (x1 + f, z0 - f), (x1 + f, z1 + f), (x0 - f, z1 + f)], [(0, 0), (.003, .022), (.016, .022), (.022, .008)], y, "RM_WOOD", (.75, .6, .48))
    canvas(m, name, x0, z0, x1, z1, y - .009)
    if light and detail.LOD < 3:  # a brass lamp over it
        t = z1 + f + .02
        m.tube([(x, y, t), (x, y - .1, t + .07), (x, y - .2, t + .06)], .007, "RAILBRASS", 6)
        m.tube([(x - w * .22, y - .2, t + .055), (x + w * .22, y - .2, t + .055)], .02, "RAILBRASS", 10)
        m.box(x - w * .21, x + w * .21, y - .207, y - .18, t + .031, t + .037, "LAMPGLASS")
    return loop


# ---- floors --------------------------------------------------------------------------------------------------------------------------

def boards():
    r = random.Random(2000)
    m = Mesh()
    m.box(-1.5, 1.5, -1.5, 1.5, -.02, .004, "VN_DARKM", skip="-z")
    n = 20 if detail.LOD < 2 else 5
    for i in range(n):
        a, b = -1.5 + 3 * i / n, -1.5 + 3 * (i + 1) / n
        cut = -1.5 + 3 * ((i * 7 % n) / n * .8 + .1)
        for c, d in ((-1.5, cut), (cut, 1.5)):
            s = r.uniform(.78, 1.06)
            painted(m, (.74 * s, .66 * s, .6 * s), lambda: detail.bevel_box(m, a + .0015, b - .0015, c + .001, d - .001, .0, .02, "RM_WOOD", .003))
            if detail.LOD == 0:
                for y in (c + .05, d - .05):
                    for x in (a + .035, b - .035):
                        detail.turned(m, x, y, .02, [(.004, 0), (.003, .001), (0, .001)], "IRON", 5)
    m.hulls = []
    return m


def parquet():
    r = random.Random(2001)
    m = Mesh()
    m.box(-1.5, 1.5, -1.5, 1.5, -.02, .006, "VN_DARKM", skip="-z")
    n, k = (6, 5) if detail.LOD < 2 else (3, 1)
    w = 3 / n
    for i in range(n):
        for j in range(n):
            a, c = -1.5 + w * i, -1.5 + w * j
            for q in range(k):
                s = r.uniform(.72, 1.05)
                p0, p1 = w * q / k + .001, w * (q + 1) / k - .001
                x0, x1, y0, y1 = (a + p0, a + p1, c + .001, c + w - .001) if (i + j) % 2 else (a + .001, a + w - .001, c + p0, c + p1)
                painted(m, (.62 * s, .45 * s, .34 * s), lambda: detail.bevel_box(m, x0, x1, y0, y1, .0, .02, "RM_PARQUET", .0015))
    m.hulls = []
    return m


def slab_floor():
    r = random.Random(2002)
    m = Mesh()
    m.box(-1.5, 1.5, -1.5, 1.5, -.02, .008, "VN_DARKM", skip="-z")
    for i in range(2):
        for j in range(2):
            a, c, s = -1.5 + 1.5 * i, -1.5 + 1.5 * j, r.uniform(.86, 1.04)
            painted(m, (s, s, s * .98), lambda: detail.bevel_box(m, a + .004, a + 1.496, c + .004, c + 1.496, .0, .02, "RM_CONC", .004))
    if detail.LOD < 2:  # oil that was wiped up, not quite; a floor drain
        for k in range(4):
            x, y, s = r.uniform(-1.1, 1.1), r.uniform(-1.1, 1.1), r.uniform(.12, .32)
            p, q = r.uniform(0, 6), r.uniform(.5, 1)
            blot = lambda t, z: m.face([(x + t * math.cos(TAU * i / 26) * (1 + .22 * math.sin(3 * TAU * i / 26 + p) + .1 * math.sin(7 * TAU * i / 26)), y + t * q * math.sin(TAU * i / 26) * (1 + .2 * math.sin(2 * TAU * i / 26 + p)), z) for i in range(26)], "RM_CONC")
            for n in range(5):  # darker by steps: no edge to it
                shade = .95 - .05 * n
                painted(m, (shade, shade * .985, shade * .96), lambda: blot(s * (1.25 - .19 * n), .0203 + .0002 * (n + 5 * k)))
        m.box(-.16, .16, -.16, .16, .0195, .0225, "VN_STEEL", skip="-z")
        for k in range(6):
            m.box(-.13, .13, -.125 + .045 * k, -.105 + .045 * k, .0225, .0235, "DARK", skip="-z")
    m.hulls = []
    return m


# ---- walls ---------------------------------------------------------------------------------------------------------------------------

WASH = ((.62, .78, .74), (.95, .76, .5), (.92, .72, .64))
CLOTH = ((.1, .26, .27), (.42, .2, .12), (.26, .3, .22))


def wall_home(k):
    """Plaster washed in a colour, boards to the hip, a rail for plates high up."""
    m = Mesh()
    m.box(-1.5, 1.5, 0, .1, 0, 3.2, "RM_PLASTER", WASH[k])
    n = 20 if detail.LOD == 0 else 10 if detail.LOD == 1 else 1
    for i in range(n):
        s = .84 + .05 * (i * 5 % 4)
        painted(m, (.95 * s, .93 * s, .86 * s), lambda: m.box(-1.5 + 3 * i / n + .004, -1.5 + 3 * (i + 1) / n - .004, -.018, 0, .13, .98, "PAINTWOOD", skip="+y"))
    painted(m, (.5, .4, .33), lambda: detail.bevel_box(m, -1.5, 1.5, -.03, 0, 0, .14, "RM_WOOD", .006))
    run(m, -1.5, 1.5, [(0, 1.04), (-.04, 1.04), (-.05, 1.025), (-.04, 1.0), (-.022, .97), (0, .97)], "RM_WOOD", False, (.75, .6, .48))
    run(m, -1.5, 1.5, [(0, 2.5), (-.07, 2.5), (-.075, 2.485), (-.07, 2.475), (-.02, 2.465), (0, 2.43)], "RM_WOOD", False, (.75, .6, .48))
    m.box(-1.5, 1.5, -.03, 0, 3.06, 3.2, "RM_WOOD", (.75, .6, .48), skip="+y")
    if detail.LOD < 2:
        m.tube([(1.2, -.016, 3.06), (1.2, -.016, 1.46)], .008, "VN_STEEL", 6)
        detail.bevel_box(m, 1.155, 1.245, -.04, 0, 1.34, 1.47, "VN_ENAMEL", .008)
        m.box(1.188, 1.212, -.052, -.04, 1.39, 1.43, "VN_DARKM")
    return shut(m, (-1.5, 1.5, -.03, .1, 3.2))


def wall_villa(k):
    """Cloth between half pilasters over a panelled dado; two lamps with glass shades; a deep cornice."""
    m = Mesh()
    wood = (.44, .35, .3)
    m.box(-1.5, 1.5, 0, .1, 0, 3.2, "RM_PAINT")
    m.box(-1.24, 1.24, -.008, 0, 1.14, 2.84, "RM_CLOTH", CLOTH[k], skip="+y")
    if detail.LOD < 2:  # the pattern of the cloth, a paler thread
        paler = tuple(min(1, q * 1.7 + .03) for q in CLOTH[k])
        for i in range(8):
            for j in range(6):
                x, z = -1.24 + 2.48 * (i + .5) / 8, 1.14 + 1.7 * (j + .5) / 6
                if (i + j) % 2:
                    continue
                petal = lambda a, l, w: m.face([(x, -.0086, z), (x + l * .55 * math.cos(a) + w * math.sin(a), -.0086, z + l * .55 * math.sin(a) - w * math.cos(a)), (x + l * math.cos(a), -.0086, z + l * math.sin(a)), (x + l * .55 * math.cos(a) - w * math.sin(a), -.0086, z + l * .55 * math.sin(a) + w * math.cos(a))], "RM_CLOTH")
                painted(m, paler, lambda: [petal(TAU * q / 6 + .52, .11 if q % 3 else .15, .024) for q in range(6)])
    detail.sweep(m, [(-1.27, 1.11), (1.27, 1.11), (1.27, 2.87), (-1.27, 2.87)], [(0, 0), (.004, .018), (.02, .026), (.036, .01)], 0, "VN_GOLD")
    m.box(-1.5, 1.5, -.014, 0, .16, 1.0, "RM_WOOD", wood, skip="+y")
    for a, b in ((-1.24, -.43), (-.4, .4), (.43, 1.24)):
        detail.sweep(m, [(a + .03, .24), (b - .03, .24), (b - .03, .93), (a + .03, .93)], [(0, 0), (.012, .022), (.035, .022), (.05, .002)], -.014, "RM_WOOD", (.54, .42, .35))
    detail.bevel_box(m, -1.5, 1.5, -.045, 0, 0, .17, "VN_BONE", .01)
    run(m, -1.5, 1.5, [(0, 1.07), (-.045, 1.07), (-.055, 1.05), (-.04, 1.02), (-.018, .99), (0, .99)], "RM_WOOD", False, wood)
    for s in (-1, 1):  # half a pilaster on each side: with the next bay a whole one
        a, b = sorted((s * 1.5, s * 1.33))
        m.box(a, b, -.05, 0, 0, 2.92, "RM_PAINT", (.97, .95, .9), skip="+y")
        c, d = sorted((s * 1.5, s * 1.375))
        m.box(c, d, -.056, -.05, .32, 2.68, "RM_PAINT", (.84, .82, .77), skip="+y")
        m.box(a, b, -.075, 0, 0, .24, "VN_BONE", skip="+y")
        for z, t, o in ((2.72, .03, .062), (2.82, .1, .085)):
            c, d = sorted((s * 1.5, s * (1.33 - (o - .05))))
            m.box(c, d, -o, 0, z, z + t, "VN_GOLD" if t < .05 else "RM_PAINT", skip="+y")
        if detail.LOD < 3:  # a lamp on a bronze arm
            x = s * 1.13
            detail.turned(m, x, 0, 2.2, [(.05, 0), (.05, .012), (.02, .024), (0, .024)], "BRONZE", 14, "y")
            m.tube([(x, -.02, 2.2), (x, -.08, 2.17), (x, -.11, 2.2), (x, -.11, 2.25)], .009, "BRONZE", 8)
            detail.turned(m, x, -.11, 2.25, [(.02, 0), (.045, .015), (.05, .02), (0, .02)], "BRONZE", 14)
            detail.turned(m, x, -.11, 2.27, [(.035, 0), (.055, .05), (.06, .11), (.05, .17), (.046, .17), (.052, .11), (.03, .01), (0, .01)], "LAMPGLASS", 18)
    run(m, -1.5, 1.5, [(0, 3.2), (-.16, 3.2), (-.16, 3.15), (-.12, 3.12), (-.07, 3.04), (-.045, 2.96), (-.045, 2.92), (0, 2.92)], "RM_PAINT")
    m.box(-1.5, 1.5, -.052, -.045, 2.935, 2.955, "VN_GOLD", skip="+y")
    return shut(m, (-1.5, 1.5, -.05, .1, 3.2))


def part_villa():
    """The wall between two rooms of a villa: cloth over the panelling on both faces."""
    from home_kit import part
    m = part("fine", False)
    for s in (-1, 1):
        x0, x1 = (-1.4, 1.4) if s < 0 else (1.4, -1.4)
        m.face([(x0, s * .064, 1.2), (x1, s * .064, 1.2), (x1, s * .064, 2.95), (x0, s * .064, 2.95)], "RM_CLOTH", (.42, .4, .3))
        for a, b, c, d in ((-1.42, 1.42, 1.17, 1.21), (-1.42, 1.42, 2.94, 2.98), (-1.42, -1.38, 1.21, 2.94), (1.38, 1.42, 1.21, 2.94)):
            detail.bevel_box(m, a, b, *sorted((s * .058, s * .08)), c, d, "VN_GOLD", .006)
    return m


def wall_shed(door=False):
    """Whitewashed block with a painted foot, a steel post at each end, a pipe and wires in a tray; door: a steel leaf in it."""
    m = Mesh()
    r = random.Random(2010)
    m.box(-1.5, 1.5, .012, .1, 0, 3.2, "RM_CONC", (.6, .6, .58))
    rows, n = (16, 7) if detail.LOD < 2 else (4, 2)
    for j in range(rows):
        z0, z1 = 3.2 * j / rows, 3.2 * (j + 1) / rows
        for i in range(n + 1):
            a = max(-1.5, -1.5 + 3 * (i - (.5 if j % 2 else 0)) / n)
            b = min(1.5, -1.5 + 3 * (i + 1 - (.5 if j % 2 else 0)) / n)
            if b - a < .02:
                continue
            s = r.uniform(.93, 1.05)
            low = z1 <= 1.41
            if door and z0 < 2.15 and b > -.6 and a < .6:
                if a > -.6 and b < .6:
                    continue
                a, b = (a, -.6) if a < -.6 else (.6, b)
                if b - a < .02:
                    continue
            painted(m, (.42 * s, .55 * s, .52 * s) if low else (1.02 * s, 1.0 * s, .95 * s), lambda: detail.bevel_box(m, a + .004, b - .004, 0, .02, z0 + .004, z1 - .004, "RM_CONC", .004) if detail.LOD < 1 else m.box(a + .004, b - .004, 0, .02, z0 + .004, z1 - .004, "RM_CONC", skip="+y"))
    for s in (-1, 1):
        a, b = sorted((s * 1.5, s * 1.42))
        m.box(a, b, -.1, -.088, 0, 3.2, "RM_COATGREY")
        m.box(*sorted((s * 1.5, s * 1.492)), -.09, 0, 0, 3.2, "RM_COATGREY", skip="+y")
        if detail.LOD < 2:
            m.box(a, b, -.125, 0, 0, .02, "RM_COATGREY")
            for z in (.4, 1.5, 2.6):
                detail.turned(m, s * 1.455, -.1, z, [(.014, 0), (.014, .008), (0, .01)], "VN_STEEL", 6, "y")
    if detail.LOD < 3:
        m.tube([(-1.5, -.06, 2.62), (1.5, -.06, 2.62)], .03, "RM_COATNAVY", 12)
        m.box(-1.5, 1.5, -.12, -.01, 2.8, 2.806, "VN_STEEL")
        m.box(-1.5, 1.5, -.12, -.114, 2.8, 2.86, "VN_STEEL")
        for k in range(4):
            m.tube([(-1.5, -.1 + .024 * k, 2.82), (0, -.098 + .02 * k, 2.822), (1.5, -.1 + .024 * k, 2.82)], .009, "CABLE", 5)
        for x in (-.75, .75):
            m.bar((x, 0, 2.7), (x, -.12, 2.8), .012, "VN_STEEL")
            detail.ring(m, x, -.06, 2.62, .036, .006, "VN_STEEL", 12, 5, "x") if False else m.box(x - .012, x + .012, -.096, 0, 2.583, 2.657, "VN_STEEL")
        detail.bevel_box(m, .72, 1.0, -.12, 0, 1.45, 1.85, "RM_COATGREY", .01)  # a fuse box
        m.box(.75, .97, -.126, -.12, 1.49, 1.81, "RM_COAT")
        m.tube([(.86, -.05, 1.85), (.86, -.05, 2.8)], .014, "VN_STEEL", 8)
    if door:
        detail.sweep(m, [(-.6, 0), (.6, 0), (.6, 2.2), (-.6, 2.2)], [(0, -.012), (0, .05), (.07, .05), (.08, .03), (.08, -.012)], 0, "RM_COATGREY")
        m.box(-.52, .52, .0, .012, .01, 2.12, "RM_COATNAVY", skip="+y")
        for z0, z1 in ((.3, .95), (1.15, 1.95)):
            detail.sweep(m, [(-.42, z0), (.42, z0), (.42, z1), (-.42, z1)], [(0, 0), (.008, .012), (.02, .012), (.03, 0)], 0, "RM_COATNAVY")
        m.box(-.5, .5, -.006, .0, .02, .24, "RM_STEEL")
        m.box(.36, .44, -.008, .0, .98, 1.12, "RM_STEEL")
        m.tube([(.4, -.006, 1.06), (.4, -.055, 1.06), (.27, -.06, 1.06)], .012, "RM_STEEL", 8)
        for z in (.35, 1.1, 1.85):
            m.tube([(-.515, -.014, z), (-.515, -.014, z + .12)], .012, "RM_STEEL", 8)
    return shut(m, (-1.5, 1.5, -.03, .1, 3.2))


# ---- what hangs ----------------------------------------------------------------------------------------------------------------------

def hang_art(k):
    m = Mesh()
    if k == 0:
        art(m, "church", 0, 1.8, 1.6, light=True)
    elif k == 1:
        art(m, "bierstadt", 0, 1.8, 1.45, light=True)
    elif k == 2:
        art(m, "monet", -.5, 1.8, .8)
        art(m, "hokusai", .56, 1.8, .74, frame="mount")
    elif k == 3:
        art(m, "ruysch", 0, 1.86, .66, light=True)
        art(m, "vermeer", -.74, 1.72, .38)
        art(m, "rembrandt", .74, 1.72, .38)
    else:
        art(m, "bruegel", 0, 1.8, 1.3)
    m.hulls = []
    return m


def hang_high(k):
    """The second row, over what stands at the wall: only where the room is tall."""
    m = Mesh()
    for name, x, w in ((("bierstadt", -.6, .9), ("monet", .56, .74)), (("bruegel", -.52, .84), ("church", .58, .96)), (("rembrandt", -.9, .42), ("hokusai", 0, .78), ("vermeer", .88, .46)))[k]:
        art(m, name, x, 2.78, w, y=-.01)
    m.hulls = []
    return m


def hang_rail():
    """A home's bare wall: a shelf of plates, pans on hooks, two prints."""
    r = random.Random(2030)
    m = Mesh()
    col = (.75, .6, .48)
    detail.bevel_box(m, -1.2, .1, -.17, 0, 1.72, 1.75, "RM_WOOD", .006, col)
    for x in (-1.05, -.05):
        m.bar((x, -.015, 1.55), (x, -.14, 1.72), .01, "IRON")
    m.tube([(-1.15, -.06, 1.62), (.05, -.06, 1.62)], .008, "RAILBRASS", 8)
    for i in range(fine(5)):  # plates on their edge
        painted(m, [q * .7 + .25 for q in DYE[(i * 3 + 1) % len(DYE)]], lambda: detail.turned(m, -1.03 + .2 * i, -.05 - .012, 1.75 + .1, [(.0, .012), (.055, .012), (.095, .022), (.1, .02), (.06, .0), (.0, .0)], "VN_ENAMEL", 20, "y"))
    for k in range(3):
        jar(m, r, -.07 - .0 * k + .0, -.1, 1.75, .045, .13) if k == 0 else None
    for i in range(fine(4)):
        x, s = -.98 + .26 * i, (.1, .085, .07, .055)[i % 4]
        m.tube([(x, -.06, 1.62), (x, -.06, 1.36 + s)], .007, "IRON", 5)
        detail.turned(m, x, -.03, 1.34, [(0, .0), (s * .9, .0), (s, .04), (s * .96, .04), (s * .86, .008), (0, .008)], "RM_COPPER", 20, "y")
    art(m, "hokusai", .72, 1.76, .5, frame="mount")
    art(m, "monet", .72, 1.28, .34, frame="thin")
    m.hulls = []
    return m


def hang_office():
    """A clock, a calendar with days struck out, papers on a cork board, a picture somebody brought from home."""
    r = random.Random(2031)
    m = Mesh()
    detail.turned(m, -.95, 0, 2.05, [(0, .03), (.15, .03), (.152, .045), (.17, .045), (.175, .0)], "RM_COAT", 28, "y")
    for h in range(12 if detail.LOD < 2 else 0):
        a = TAU * h / 12
        m.box(-.95 + .125 * math.sin(a) - .005, -.95 + .125 * math.sin(a) + .005, -.033, -.031, 2.05 + .125 * math.cos(a) - .012, 2.05 + .125 * math.cos(a) + .012, "VN_DARKM")
    m.bar((-.95, -.034, 2.05), (-.9, -.034, 2.11), .006, "VN_DARKM")
    m.bar((-.95, -.036, 2.05), (-.99, -.036, 1.94), .004, "VN_DARKM")
    painted(m, (.93, .91, .85), lambda: m.box(-1.13, -.77, -.006, 0, 1.25, 1.75, "VN_PAPER", skip="+y"))
    m.box(-1.13, -.77, -.012, 0, 1.73, 1.76, "VN_STEEL")
    painted(m, (.55, .14, .1), lambda: m.box(-1.1, -.8, -.0065, -.006, 1.62, 1.7, "VN_PAPER", skip="+y"))
    for i in range(7 if detail.LOD < 2 else 0):
        for j in range(5):
            x, z = -1.09 + .042 * i, 1.55 - .055 * j
            m.box(x, x + .03, -.0066, -.006, z, z + .003, "VN_DARKM", skip="+y")
            if j * 7 + i < 23:
                painted(m, (.6, .12, .1), lambda: m.bar((x + .004, -.007, z + .006), (x + .026, -.007, z + .036), .003, "VN_PAPER"))
    art(m, "bierstadt", .1, 1.8, 1.1, frame="mount")
    detail.bevel_box(m, .85, 1.35, -.02, 0, 1.35, 2.05, "RM_WOOD", .006, (.75, .6, .48))
    painted(m, (.72, .5, .3), lambda: m.box(.875, 1.325, -.024, -.02, 1.375, 2.025, "RM_CLOTH", skip="+y"))
    for i in range(fine(9)):
        x, z = .89 + .14 * (i % 3) + r.uniform(0, .02), 1.4 + .2 * (i // 3) + r.uniform(0, .02)
        w, h = r.uniform(.08, .12), r.uniform(.1, .16)
        painted(m, r.choice(((.92, .9, .82), (.88, .84, .7), (.7, .8, .78), (.9, .7, .45))), lambda: m.box(x, x + w, -.0265, -.0245, z, z + h, "VN_PAPER", skip="+y"))
        if detail.LOD == 0:
            for q in range(4):
                m.box(x + .012, x + w * r.uniform(.6, .9), -.0272, -.0265, z + h * (.2 + .17 * q), z + h * (.2 + .17 * q) + .004, "VN_DARKM", skip="+y")
            m.ball(x + w / 2, -.03, z + h - .012, .006, .005, .006, "VN_REDPAINT", 7, 5)
    m.hulls = []
    return m


def hang_tools():
    """Tools on a board with their outlines, a shelf of tins, a coil of cable."""
    r = random.Random(2032)
    m = Mesh()
    detail.bevel_box(m, -1.2, .75, -.03, 0, 1.2, 2.2, "RM_COATGREY", .008)
    for i in range(20 if detail.LOD == 0 else 0):
        for j in range(10):
            m.box(-1.15 + .098 * i, -1.142 + .098 * i, -.0306, -.03, 1.25 + .1 * j, 1.258 + .1 * j, "DARK", skip="+y")
    for i in range(fine(7)):  # spanners by size
        x, l = -1.1 + .09 * i, .34 - .032 * i
        m.box(x - .011, x + .011, -.045, -.036, 2.08 - l, 2.08, "RM_STEEL")
        for z in (2.08 - l, 2.08):
            detail.ring(m, x, -.041, z, .02, .007, "RM_STEEL", 12, 5) if False else detail.turned(m, x, -.034, z, [(.024, 0), (.024, .012), (.012, .012), (.012, .0)], "RM_STEEL", 12, "y")
    for i in range(fine(5)):  # hammers, saws
        x = -.38 + .13 * i
        painted(m, (.9, .7, .5), lambda: m.tube([(x, -.055, 1.72), (x, -.055, 2.02)], .013, "RM_WOOD", 8))
        detail.bevel_box(m, x - .055, x + .05, -.075, -.035, 2.0, 2.04 + .008 * (i % 3), "RM_STEEL", .006)
    for i in range(2):
        z = 1.33 + .16 * i
        m.face([(-1.12, -.036, z), (-.55, -.036, z + .02), (-.55, -.036, z + .1), (-1.12, -.036, z + .06)], "RM_STEEL")
        painted(m, (.62, .3, .16), lambda: detail.bevel_box(m, -.57, -.42, -.05, -.03, z, z + .12, "RM_WOOD", .01))
    for i in range(fine(6)):  # screwdrivers
        x = -.28 + .06 * i
        painted(m, DYE[i % 4], lambda: m.tube([(x, -.05, 1.5), (x, -.05, 1.6)], .013, "VN_ENAMEL", 8))
        m.tube([(x, -.05, 1.5), (x, -.05, 1.36)], .004, "RM_STEEL", 5)
    for k in range(fine(6)):
        detail.ring(m, .42, -.06 - .012 * (k % 3), 1.62, .19 - .012 * (k % 2), .009, "CABLE", 26, 6, "y") if False else m.tube([(.42 + (.17 + .01 * (k % 2)) * math.cos(TAU * q / 20), -.045 - .014 * (k % 3), 1.62 + (.19 + .008 * (k % 3)) * math.sin(TAU * q / 20)) for q in range(21)], .008, "CABLE", 5)
    detail.bevel_box(m, .82, 1.4, -.2, 0, 1.6, 1.63, "RM_STEEL", .004)
    for i in range(3):
        painted(m, r.choice(DYE), lambda: detail.turned(m, .92 + .18 * i, -.1, 1.63, [(.07, 0), (.07, .16), (.074, .165), (.06, .17), (0, .165)], "VN_ENAMEL", 18))
    m.hulls = []
    return m


# ---- more that stands in a villa -----------------------------------------------------------------------------------------------------

def console():
    """A side table with a stone top under a round mirror, a lamp at each end, a bowl of fruit, flowers."""
    from home_kit import drawers, lamp
    r = random.Random(2040)
    m = Mesh()
    wood = (.44, .35, .3)
    for x in (-1.05, 1.0):
        for y in (-.4, -.08):
            detail.turned(m, x + .02, y, 0, [(.018, 0), (.03, .05), (.02, .1), (.03, .6), (.04, .72)], "RM_WOOD", 12)
    detail.bevel_box(m, -1.08, 1.08, -.43, -.04, .66, .82, "RM_WOOD", .01, wood)
    drawers(m, -1.0, 1.0, -.43, .68, .8, 1, "RM_WOOD", (.54, .42, .35), across=3)
    detail.bevel_box(m, -1.05, 1.05, -.38, -.08, .16, .19, "RM_WOOD", .006, wood)
    run(m, -1.14, 1.14, [(0, .855), (-.46, .855), (-.475, .845), (-.475, .83), (-.46, .82), (0, .82)], "VN_BONE", True)
    for s in (-1, 1):
        lamp(m, s * .92, -.24, .855, .56, (.85, .78, .62))
    z = 1.62
    detail.turned(m, 0, 0, z, [(0, .02), (.4, .02), (.405, .035), (.43, .05), (.46, .045), (.475, .0)], "RAILBRASS", 48, "y")
    detail.turned(m, 0, 0, z, [(0, .0225), (.398, .0225)], "VN_MIRROR", 48, "y")
    for k in range(fine(36)):
        a = TAU * k / 36
        l = .6 if k % 2 else .68
        m.bar((.47 * math.cos(a), -.018, z + .47 * math.sin(a)), (l * math.cos(a), -.018, z + l * math.sin(a)), .009, "RAILBRASS")
    painted(m, (.16, .3, .36), lambda: detail.turned(m, -.3, -.24, .855, [(.05, 0), (.06, .02), (.03, .05), (.16, .09), (.2, .13), (.19, .13), (.1, .1), (0, .09)], "VN_ENAMEL", 28))
    for k, (x, y, c) in enumerate(((-.36, -.24, (.7, .16, .06)), (-.25, -.28, (.8, .45, .08)), (-.28, -.18, (.5, .55, .12)), (-.31, -.24, (.75, .3, .08)))):
        painted(m, c, lambda: m.ball(x, y, 1.0 + .05 * (k == 3), .048, .048, .045, "GOODS", 14, 9))
    detail.turned(m, .34, -.24, .855, [(.06, 0), (.075, .02), (.05, .06), (.1, .2), (.08, .3), (.045, .36), (.06, .4), (.05, .4), (.035, .36)], "VN_COPPER" if False else "BRONZE", 26)
    for k in range(fine(12)):
        a, l = 2.4 * k, .5 + .03 * (k % 5)
        q = (.34 + .2 * math.cos(a) * (.5 + .5 * (k % 3) / 2), -.24 + .13 * math.sin(a), 1.05 + l * .8)
        m.tube([(.34, -.24, 1.2), (.34 + .06 * math.cos(a), -.24 + .05 * math.sin(a), 1.36), q], .003, "LEAF", 4)
        painted(m, ((.85, .8, .7), (.75, .3, .22), (.8, .55, .3))[k % 3], lambda: [m.ball(q[0] + .02 * math.cos(p * 1.26), q[1] + .02 * math.sin(p * 1.26), q[2], .02, .02, .014, "RM_CLOTH", 7, 5) for p in range(5)])
    for x in (-.7, .45):  # baskets below
        painted(m, (.9, .75, .5), lambda: detail.turned(m, x, -.23, .19, [(.13, 0), (.17, .12), (.165, .26), (.15, .26), (.15, .1), (0, .02)], "WICKER", 22))
    return shut(m, (-1.12, 1.12, -.46, 0, .86))


def lounge():
    """A carpet, a low table of stone and brass, two deep chairs, a stack of books, a tray with glasses."""
    from home_kit import cushion
    r = random.Random(2041)
    m = Mesh()
    n = (20, 10, 4, 1)[detail.LOD]
    flat = lambda a, b, c, d, z, col, k: painted(m, col, lambda: m.grid(lambda u, v: (a + (b - a) * u, c + (d - c) * v, z + .003 * math.sin(4 * (a + (b - a) * u)) * math.sin(5 * (c + (d - c) * v))), max(1, n // k), max(1, n // k), "RM_CLOTH"))
    flat(-1.45, 1.45, -1.0, 1.0, .031, (.1, .17, .26), 1)
    for q, col in ((.07, (.75, .62, .42)), (.1, (.42, .1, .08)), (.24, (.75, .62, .42)), (.26, (.12, .2, .28))):
        flat(-1.45 + q, 1.45 - q, -1.0 + q, 1.0 - q, .033 + q * .01, col, 1)
    if detail.LOD < 2:  # the carpet's figures
        for i in range(9):
            for j in range(5):
                x, y = -1.05 + 2.1 * i / 8, -.62 + 1.24 * j / 4
                s = .1 if (i + j) % 2 == 0 else .055
                c = ((.6, .2, .12), (.72, .6, .42), (.2, .34, .36))[(i * 2 + j) % 3]
                for k, t in ((1, s), (2, s * .55)):
                    painted(m, c if k == 1 else (.8, .72, .55), lambda: m.face([(x + t * math.cos(TAU * p / 8) * (1 if p % 2 else .6), y + t * math.sin(TAU * p / 8) * (1 if p % 2 else .6), .0408 + .0012 * k) for p in range(8)], "RM_CLOTH"))
        for i in range(48 if detail.LOD == 0 else 0):  # fringe
            for s in (-1, 1):
                y = -.98 + 1.96 * i / 47
                painted(m, (.8, .74, .6), lambda: m.box(*sorted((s * 1.45, s * 1.5)), y - .005, y + .005, .026, .032, "RM_CLOTH"))
    detail.turned(m, 0, 0, .39, [(0, 0), (.4, 0), (.42, .01), (.42, .03), (.41, .04), (0, .04)], "VN_BONE", 40)
    for k in range(3):
        a = TAU * k / 3 + .4
        m.tube([(.32 * math.cos(a), .32 * math.sin(a), .39), (.12 * math.cos(a), .12 * math.sin(a), .2), (.34 * math.cos(a), .34 * math.sin(a), .02)], .012, "RAILBRASS", 8)
    detail.ring(m, 0, 0, .2, .13, .009, "RAILBRASS", 26, 6)
    for k, (w, c) in enumerate(((.24, (.36, .12, .09)), (.21, (.14, .24, .26)), (.18, (.6, .5, .32)))):
        painted(m, c, lambda: detail.bevel_box(m, -.3, -.3 + w, -.12 - .01 * k, .04, .43 + .032 * k, .46 + .032 * k, "RM_CLOTH", .004))
    detail.turned(m, .15, .08, .43, [(.15, 0), (.16, .012), (.155, .012), (.145, .004), (0, .004)], "RAILBRASS", 26)
    detail.turned(m, .1, .1, .436, [(.045, 0), (.05, .02), (.05, .12), (.018, .16), (.016, .2), (.022, .2), (0, .2)], "VN_ROOFGLASS", 16)
    for y in (.02, .14):
        detail.turned(m, .22, y, .436, [(.026, 0), (.03, .07), (.028, .07), (.024, .008), (0, .008)], "VN_ROOFGLASS", 14)
    dye = (.62, .36, .15)
    for s in (-1, 1):  # the chairs look at the table
        cx = s * 1.0
        X = lambda t: cx + s * t
        span = lambda a, b: sorted((X(a), X(b)))
        for a in (-.3, .3):
            for y in (-.3, .3):
                detail.turned(m, X(a), y, .012, [(.014, 0), (.024, .14)], "RM_WOOD", 9)
        detail.bevel_box(m, *span(-.34, .34), -.36, .36, .15, .3, "RM_CLOTH", .03, dye)
        cushion(m, *span(-.36, .22), -.24, .24, .3, .15, "RM_CLOTH", dye, 14)
        detail.bevel_box(m, *span(.2, .38), -.34, .34, .28, .92, "RM_CLOTH", .06, dye)
        for t in (-1, 1):
            detail.bevel_box(m, *span(-.34, .3), *sorted((t * .25, t * .38)), .28, .58, "RM_CLOTH", .05, dye)
        nn = max(2, 12 >> detail.LOD)
        painted(m, ((.2, .32, .34) if s > 0 else (.75, .66, .48)), lambda: [m.grid(lambda u, v: (X(.2 - f * .055 * min(1, 6 * min(u, 1 - u)) ** .5 * min(1, 6 * min(v, 1 - v)) ** .5 + .05 * v), -.18 + .36 * (u if f * s > 0 else 1 - u), .46 + .34 * v), nn, nn, "RM_CLOTH") for f in (1, -1)])
    return shut(m, (-1.38, -.66, -.38, .38, .6), (.66, 1.38, -.38, .38, .6), (-.42, .42, -.42, .42, .44))


def lamp_hung():
    """A tin shade on a chain: the lamp of a barn or a hut; hangs from z = 0."""
    m = Mesh()
    m.hulls = []
    for k in range(fine(9)):
        a = .006
        m.tube([(-a, 0, -.03 * k), (a, 0, -.03 * k - .015), (-a, 0, -.03 * k - .03)], .003, "IRON", 4)
    detail.turned(m, 0, 0, -.52, [(.23, 0), (.235, .006), (.2, .06), (.07, .17), (.05, .2), (.045, .26), (0, .262)], "VN_ENAMEL", 28)
    detail.turned(m, 0, 0, -.518, [(.228, 0), (.19, .055), (.06, .16), (0, .16)], "RM_COAT", 28)
    detail.turned(m, 0, 0, -.53, [(0, 0), (.035, .01), (.05, .05), (.035, .1), (.02, .13), (0, .13)], "LAMPGLASS", 16)
    return m


PIECES = {"RM_Part_villa": part_villa, "RM_Floor_boards": boards, "RM_Floor_parquet": parquet, "RM_Floor_shed": slab_floor, "RM_Wall_shed": wall_shed, "RM_WallDoor_shed": lambda: wall_shed(True), "RM_HangRail": hang_rail, "RM_HangOffice": hang_office, "RM_HangTools": hang_tools,
          "RM_HomeConsole": console, "RM_TableLounge": lounge, "RM_LampHung": lamp_hung}
PIECES.update({"RM_Wall_home%d" % k: (lambda k=k: wall_home(k)) for k in range(3)})
PIECES.update({"RM_Wall_villa%d" % k: (lambda k=k: wall_villa(k)) for k in range(3)})
PIECES.update({"RM_HangArt%d" % k: (lambda k=k: hang_art(k)) for k in range(5)})
PIECES.update({"RM_HangHigh%d" % k: (lambda k=k: hang_high(k)) for k in range(3)})
