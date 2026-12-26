"""Pieces of the slave market (docs/design/slave-market.md): the gate, the holding cells, the stage with its glass roof,
the price board, the clerk's booth and a bench. Placed by the rules in CityDistrictSlaveMarket.cpp; the houses round the
yard are the city's own pieces. Metres, Z up, fronts look along -Y."""
import math
import random

import detail
from commons_kit import bevel_box
from kit import Mesh, sheet
from landmarks import arch_wall, band

TAU = 2 * math.pi


def bolts(m, pts, r=.016, axis="y", mat="IRON"):
    for x, y, z in pts:
        m.ball(x, y, z, r, r * .7 if axis == "y" else r, r if axis == "y" else r * .7, mat, 6, 4)


def rust_bars(m, x0, x1, y, z0, z1, step=.14, r=.013, mat="IRON"):
    """Upright round bars through three flat rails, riveted where they cross."""
    n = max(2, round((x1 - x0) / step))
    for i in range(n + 1):
        x = x0 + (x1 - x0) * i / n
        m.tube([(x, y, z0), (x, y, z1)], r, mat, 7)
    for z in (z0 + .1, z0 + (z1 - z0) * .48, z1 - .12):
        bevel_box(m, x0 - .02, x1 + .02, y - .024, y + .024, z - .028, z + .028, mat, .006)
        if detail.LOD == 0:
            bolts(m, [(x0 + (x1 - x0) * i / n, y - .026, z) for i in range(n + 1)], .012)


def holding_cell():
    """3.2 m wide, 3.6 m high, 4.6 m deep: a concrete bay with a barred front, its gate slid open, a sleeping shelf, a
    basin, a drain and one caged lamp. The number over the gate is raised steel."""
    m = Mesh()
    X, H, D = 1.6, 3.6, 4.6
    for s in (-1, 1):  # party walls: half of each belongs to the next cell
        bevel_box(m, s * X - .1, s * X + .1, 0, D, 0, H - .32, "CONCFINE", .015)
        bevel_box(m, s * X - .14, s * X + .14, -.1, .24, 0, H - .32, "CONCDARK", .025)
        bevel_box(m, s * X - .17, s * X + .17, -.13, .27, 0, .34, "CONCDARK", .03)
        for z in (.5, 2.6):
            bevel_box(m, s * X - .145, s * X + .145, -.115, .0, z, z + .07, "IRON", .006)
    m.box(-X, X, D - .02, D, 0, H, "INTERIOR")
    m.box(-X, X, D - .05, D - .02, 0, 1.15, "TILEFLOOR")
    m.box(-X, X, 0, D, H - .32, H - .24, "CONC")  # ceiling
    m.box(-X, X, -.12, .22, H - .34, H, "CONCDARK")  # lintel
    bevel_box(m, -X, X, -.15, .02, H - .4, H - .31, "IRON", .012)
    m.box(-X + .1, X - .1, .02, D, -.02, .015, "YARD")
    # Bars left, the gate slid open in front of them, its rail and rollers above, a guide in the floor.
    rust_bars(m, -1.42, .02, .06, .03, H - .42)
    bevel_box(m, .02, .08, .02, .1, .0, H - .4, "IRON", .008)
    bevel_box(m, 1.38, 1.44, .02, .1, .0, H - .4, "IRON", .008)
    gate = Mesh()
    g0, g1 = -1.36, .1
    for x in (g0, g1):
        bevel_box(gate, x - .03, x + .03, -.075, -.03, .08, 2.52, "FRAME", .008)
    for z in (.08, 1.12, 2.46):
        bevel_box(gate, g0, g1, -.075, -.03, z, z + .06, "FRAME", .008)
    for i in range(9):
        x = g0 + (g1 - g0) * (i + 1) / 10
        gate.tube([(x, -.052, .1), (x, -.052, 2.5)], .011, "IRON", 7)
    bevel_box(gate, g1 - .22, g1 + .02, -.1, -.02, 1.0, 1.3, "STEEL", .012)  # lock box with a lever
    gate.tube([(g1 - .1, -.1, 1.15), (g1 - .1, -.15, 1.15), (g1 - .2, -.16, 1.12)], .011, "IRON", 7)
    m.add(gate)
    bevel_box(m, -1.46, 1.46, -.1, -.02, 2.58, 2.66, "IRON", .01)
    for x in (g0 + .15, g1 - .15):
        m.tube([(x, -.13, 2.68), (x, -.03, 2.68)], .05, "STEEL", 14)
        bevel_box(m, x - .022, x + .022, -.125, -.1, 2.5, 2.7, "IRON", .004)
    rust_bars(m, .12, 1.36, .06, 2.7, H - .42, .155)  # over the opening
    # Inside: a shelf on brackets with a folded blanket, basin with a tap, a pipe, a drain, scratched tallies left to the scan.
    bevel_box(m, -X + .1, -X + .85, 1.5, 3.6, .42, .48, "PLANKS", .01)
    for y in (1.7, 2.55, 3.4):
        m.tube([(-X + .1, y, .16), (-X + .75, y, .41)], .016, "IRON", 6)
    for k in range(3):
        bevel_box(m, -X + .2, -X + .72, 1.6, 2.05, .48 + .035 * k, .513 + .035 * k, "BLANKET", .012)
    detail.turned(m, .9, D - .28, .62, [(.05, 0), (.13, .03), (.2, .1), (.22, .17), (.2, .175), (.17, .1), (.02, .05)], "STEEL", 18)
    m.tube([(.9, D - .05, .95), (.9, D - .2, .97), (.9, D - .25, .91)], .013, "RAILBRASS", 8)
    m.tube([(.9, D - .1, .6), (.9, D - .1, 0)], .025, "PIPE", 8)
    for z in (2.75, 2.86):
        m.tube([(-X + .1, D - .12, z), (X - .1, D - .12, z)], .024, "PIPE", 8)
    # Lamp inside, bulkhead lamp over the gate.
    m.tube([(0, 2.1, H - .32), (0, 2.1, 2.98)], .012, "IRON", 6)
    detail.shade(m, 0, 2.1, 2.84, .2, .15)
    detail.bulb(m, 0, 2.1, 2.88, .04, .11)
    part = Mesh()
    detail.turned(part, 0, -.12, 0, [(.0, .0), (.07, .012), (.105, .05), (.115, .09)][::-1], "IRON", 16, axis="y")
    detail.turned(part, 0, -.2, 0, [(.0, 0), (.05, .01), (.08, .035), (.088, .075)], "LAMPGLASS", 16, axis="y")
    m.add(part, lambda x, y, z: (x + .74, y - .03, z + H - .17))
    return m


def cell_number(n):
    """Steel plate with a raised number, for over a cell's bars."""
    m = Mesh()
    bevel_box(m, -.27, .27, -.03, 0, -.15, .15, "SIGNFRAME", .01)
    detail.sweep(m, detail.outline(-.25, .25, -.13, .13, .03), [(0, 0), (0, .008), (.012, .008), (.018, 0)], -.03, "BRONZE")
    detail.lettering(m, "%02d" % n, 0, -.034, 0, .24, .014, "BRONZE", .002)
    if detail.LOD == 0:
        bolts(m, [(sx * .22, -.034, sz * .1) for sx in (-1, 1) for sz in (-1, 1)], .01)
    return m


def gate():
    """The way in: 8 m wide, 5 m deep, 10.4 m high. A round arch front and back, a vault between, a ribbed steel hood with
    lamps over the name, an attic with three lit windows, and the two leaves of a riveted gate folded back inside."""
    m = Mesh()
    W, D, H, half, spring = 4.0, 5.0, 9.6, 2.7, 2.7
    steps = ((.0, .14, .1), (.14, .3, .16), (.3, .38, .1))
    arch_wall(m, -W, W, 0, 6.3, 0, half, spring, 0, .7, "HALL", "HALLTRIM", 28, steps)
    back = Mesh()
    arch_wall(back, -W, W, 0, 6.3, 0, half, spring, 0, .7, "HALL", "HALLTRIM", 28, steps)
    m.add(back, lambda x, y, z: (-x, D - y, z))
    for s in (-1, 1):  # sides of the passage and a stone skirting
        m.box(*sorted((s * half, s * W)), .7, D - .7, 0, 6.3, "HALL", skip="+z-z-y+y")
        bevel_box(m, *sorted((s * (half - .06), s * half)), .7, D - .7, 0, .55, "HALLTRIM", .02)
        for y0 in (-.12, D - .7):
            for x0, x1 in ((half + .42, W),):
                a, b = sorted((s * x0, s * x1))
                bevel_box(m, a, b, y0, y0 + .82, 0, .9, "HALLTRIM", .04)
                bevel_box(m, a, b, y0 + .04, y0 + .78, .9, 1.02, "HALLTRIM", .03)
    n = 20  # vault with two ribs
    for i in range(n):
        g = [math.pi * k / n for k in (i, i + 1)]
        p = [(-half * math.cos(a), spring + half * math.sin(a)) for a in g]
        q = [(-(half - .16) * math.cos(a), spring + (half - .16) * math.sin(a)) for a in g]
        m.face([(p[0][0], .7, p[0][1]), (p[1][0], .7, p[1][1]), (p[1][0], D - .7, p[1][1]), (p[0][0], D - .7, p[0][1])], "HALL", smooth=True)
        for y in (1.7, 3.1):
            m.face([(q[0][0], y, q[0][1]), (q[1][0], y, q[1][1]), (q[1][0], y + .24, q[1][1]), (q[0][0], y + .24, q[0][1])], "HALLTRIM", smooth=True)
            for yy, w in ((y, 1), (y + .24, -1)):
                f = [(p[0][0], yy, p[0][1]), (p[1][0], yy, p[1][1]), (q[1][0], yy, q[1][1]), (q[0][0], yy, q[0][1])]
                m.face(f if w < 0 else f[::-1], "HALLTRIM")
    # Attic: name board, lit windows, cornice, parapet.
    m.box(-W, W, .12, D - .12, 6.3, H, "HALL", skip="-z")
    prof = [(0, .0), (.1, .03), (.16, .08), (.22, .1), (.3, .2), (.36, .22), (.42, .0)]
    for z in (6.2, H - .15):
        for i, ((h0, o0), (h1, o1)) in enumerate(zip(prof, prof[1:])):
            for y, w in ((.12, -1), (D - .12, 1)):
                f = [(-W, y + w * o0, z + h0), (W, y + w * o0, z + h0), (W, y + w * o1, z + h1), (-W, y + w * o1, z + h1)]
                m.face(f if w < 0 else f[::-1], "HALLTRIM")
    m.box(-W, W, 0, D, H + .27, H + .42, "HALLTRIM")
    for s, y in ((-1, 0), (1, 0), (-1, D), (1, D)):
        bevel_box(m, *sorted((s * (W - .5), s * W)), *sorted((y, y + (.5 if y == 0 else -.5))), H + .4, H + 1.0, "HALLTRIM", .04)
    for y in (.06, D - .16):
        m.tube([(-W + .5, y + .05, H + .86), (W - .5, y + .05, H + .86)], .028, "IRON", 8)
        for i in range(12):
            x = -W + .5 + (2 * W - 1) * i / 11
            m.tube([(x, y + .05, H + .42), (x, y + .05, H + .86)], .014, "IRON", 6)
    for turn in (0, 1):
        part = Mesh()
        for cx in (-2.5, 0, 2.5):
            part.box(cx - .62, cx + .62, -.03, .4, 8.05, 9.12, "DARK", skip="-y")
            detail.window(part, cx - .6, cx + .6, 8.05, 9.1, .02, 3, 0, .06)
            detail.architrave(part, cx - .62, cx + .62, 8.03, 9.12, -.0, "HALLTRIM", .12, 0, .06)
            detail.sill(part, cx - .75, cx + .75, 8.03, .0, .14, "HALLTRIM")
        # Name board: dark plate in a bronze frame, letters standing off it, five swan-neck lamps over it.
        bevel_box(part, -3.1, 3.1, -.2, .0, 6.78, 7.72, "CONCDARK", .03)
        detail.sweep(part, detail.outline(-3.06, 3.06, 6.82, 7.68, .06), [(0, 0), (0, .03), (.03, .045), (.06, .03), (.075, 0)], -.2, "BRONZE")
        detail.lettering(part, "SLAVE MARKET", 0, -.25, 7.25, .66, .06, "HALLGOLD", .008)
        for k in range(12):
            part.bar((-2.7 + 5.4 * k / 11, -.2, 7.25), (-2.7 + 5.4 * k / 11, -.24, 7.25), .008, "IRON")
        for x in (-2.4, -1.2, 0, 1.2, 2.4):
            part.tube([(x, 0, 7.8), (x, -.35, 7.98), (x, -.62, 7.95), (x, -.7, 7.86)], .016, "IRON", 7)
            detail.shade(part, x, -.7, 7.72, .13, .13)
            detail.bulb(part, x, -.7, 7.76, .035, .09, 12)
        # The Concord licenses the trade, so its mark is on the gate: a stone aedicule over the roof edge for the great medal, and
        # crimson cloth stretched between two rails either side of the arch. The emblems themselves are pieces of their own (IS_*).
        bevel_box(part, -1.32, 1.32, -.06, .36, H + .3, H + .62, "HALLTRIM", .04)
        disc = [(1.14 * math.cos(math.pi * k / 24), 1.14 * math.sin(math.pi * k / 24)) for k in range(25)]
        low = [(1.14, H + .62), *[(x, H + 1.72 + z) for x, z in disc], (-1.14, H + .62)]
        part.face([(x, .02, z) for x, z in low[::-1]], "HALL")
        for (ax, az), (bx, bz) in zip(low, low[1:]):
            part.face([(ax, .02, az), (bx, .02, bz), (bx, .36, bz), (ax, .36, az)][::-1], "HALLTRIM")
        rim = [(x * 1.0, H + 1.72 + z) for x, z in disc]
        part.tube([(1.14, .0, H + .62)] + [(x, .0, z) for x, z in rim] + [(-1.14, .0, H + .62)], .075, "HALLTRIM", 8)
        for s in (-1, 1):
            c = s * 3.55
            part.face([(c - .36, -.16, 1.75), (c + .36, -.16, 1.75), (c + .36, -.16, 4.25), (c - .36, -.16, 4.25)], "BANNER")
            for o in (-.3, .3):
                part.face([(c + o - .012, -.163, 1.75), (c + o + .012, -.163, 1.75), (c + o + .012, -.163, 4.25), (c + o - .012, -.163, 4.25)], "HALLGOLD")
            for z in (1.72, 4.28):
                part.tube([(c - .42, -.17, z), (c + .42, -.17, z)], .028, "HALLGOLD", 10)
                for e in (-.42, .42):
                    part.ball(c + e, -.17, z, .042, .042, .042, "HALLGOLD", 12, 8)
                    part.tube([(c + e * .85, -.17, z), (c + e * .85, .02, z)], .014, "IRON", 6)
        for s in (-1, 1):  # big ship's lamps either side of the arch
            part.tube([(s * 3.45, 0, 4.7), (s * 3.45, -.3, 4.78), (s * 3.45, -.36, 4.7)], .024, "IRON", 8)
        m.add(part, (lambda x, y, z: (x, y + .1, z)) if turn == 0 else (lambda x, y, z: (-x, D - .1 - y, z)))
    # Gate leaves folded back against the passage walls: plate below, bars above, straps and rivets.
    for s in (-1, 1):
        leaf = Mesh()
        for x0, x1, z0, z1 in ((0, .09, 0, 3.0), (2.21, 2.3, 0, 3.0), (0, 2.3, 0, .12), (0, 2.3, 1.4, 1.52), (0, 2.3, 2.9, 3.02)):
            bevel_box(leaf, x0, x1, -.05, .05, z0 + .04, z1 + .04, "FRAME", .012)
        leaf.box(.09, 2.21, -.015, .015, .16, 1.44, "SIGNFRAME")
        for i in range(13):
            x = .2 + 1.9 * i / 12
            leaf.tube([(x, 0, 1.55), (x, 0, 2.95)], .014, "IRON", 7)
        leaf.tube([(.12, -.03, .2), (2.18, -.03, 1.4)], .022, "FRAME", 6)
        if detail.LOD == 0:
            bolts(leaf, [(.05, -.055, .2 + .2 * k) for k in range(14)] + [(2.25, -.055, .2 + .2 * k) for k in range(14)], .015)
        m.add(leaf, lambda x, y, z, s=s: (s * (half - .16) + (y if s > 0 else -y), 1.2 + x, z))
    # A chain of three lanterns down the vault.
    for y in (1.2, 2.5, 3.8):
        m.tube([(0, y, spring + half), (0, y, 4.75)], .01, "IRON", 5)
        detail.turned(m, 0, y, 4.72, [(.16, 0), (.17, .02), (.1, .07), (.03, .1)], "IRON", 18)
        detail.turned(m, 0, y, 4.34, [(0, 0), (.08, .01), (.12, .06), (.13, .16), (.125, .26), (.11, .38)], "LAMPGLASS", 18)
        for k in range(6):
            a = TAU * k / 6
            c, sn = math.cos(a), math.sin(a)
            m.tube([(.15 * c, y + .15 * sn, 4.72), (.155 * c, y + .155 * sn, 4.45), (.05 * c, y + .05 * sn, 4.31)], .006, "IRON", 5)
    # What one bumps into: the two sides with the folded leaves. Measuring would close the arch.
    m.hulls = [[c for x in sorted((s * (half - .24), s * W)) for y in (-.15, D + .15) for z in (0, 6.3) for c in (round(x, 2), y, z)] for s in (-1, 1)]
    return m


def stage():
    """Sale platform: 13 m by 3.6 m, 0.9 m high. Board-marked concrete, a steel edge with a strip of small lamps under it,
    a worn deck, steps with rails at both ends, a desk with a microphone, and a low rail at the back."""
    r = random.Random(4)
    m = Mesh()
    X, D, H = 6.5, 3.6, .9
    bevel_box(m, -X, X, 0, D, 0, H - .09, "CONCFINE", .03)
    for i in range(9):  # sunk panels between ribs along the front
        x0 = -X + .12 + i * (2 * X - .24) / 9
        w = (2 * X - .24) / 9
        bevel_box(m, x0 - .05, x0 + .07, -.07, .02, 0, H - .1, "CONCDARK", .02)
        m.box(x0 + .16, x0 + w - .16, -.012, .01, .16, .62, "SIGNFRAME")
        detail.sweep(m, detail.outline(x0 + .14, x0 + w - .14, .14, .64, .03), [(0, 0), (0, .02), (.02, .026), (.04, 0)], -.01, "CONCDARK")
    bevel_box(m, X - .19, X - .07, -.07, .02, 0, H - .1, "CONCDARK", .02)
    bevel_box(m, -X - .04, X + .04, -.1, .06, H - .1, H + .012, "STEEL", .012)
    m.tube([(-X + .1, -.075, H - .13), (X - .1, -.075, H - .13)], .012, "TUBEGLASS", 6)
    n = 62
    for i in range(n):  # deck boards, each with its own shade and height
        x0 = -X + 2 * X * i / n
        k = r.uniform(.72, 1.1)
        dz = r.uniform(-.004, .004)
        m.box(x0 + .004, x0 + 2 * X / n - .004, .06, D - .02, H - .09, H + dz, "WOOD", (k, k, k), skip="-z")
    for s in (-1, 1):  # steps
        for i in range(4):
            a, b = sorted((s * (X + .3 * i), s * (X + .3 * (i + 1))))
            bevel_box(m, a, b, .5, 2.4, 0, H - .18 * (i + 1), "CONCFINE", .015)
            c = s * (X + .3 * (i + 1))
            bevel_box(m, *sorted((c, c - s * .05)), .5, 2.4, H - .18 * (i + 1) - .03, H - .18 * (i + 1) + .006, "IRON", .004)
        for y in (.5, 2.4):
            top = [(s * (X - .1), y, H + .95), (s * (X + 1.15), y, .18 + .95)]
            m.tube(top, .026, "RAILBRASS", 10)
            for x, z0 in ((X - .1, H), (X + .6, H - .5), (X + 1.15, .1)):
                zt = H + .95 - (x - X + .1) / 1.25 * (H - .18)
                m.tube([(s * x, y, z0), (s * x, y, zt)], .02, "IRON", 8)
    m.tube([(-X + .2, D - .1, H + 1.0), (X - .2, D - .1, H + 1.0)], .026, "RAILBRASS", 10)
    m.tube([(-X + .2, D - .1, H + .5), (X - .2, D - .1, H + .5)], .016, "IRON", 8)
    for i in range(9):
        x = -X + .2 + (2 * X - .4) * i / 8
        m.tube([(x, D - .1, H), (x, D - .1, H + 1.0)], .02, "IRON", 8)
        bevel_box(m, x - .06, x + .06, D - .16, D - .04, H, H + .015, "IRON", .004)
    # The caller's desk: a tapering body with panels, a sloped top with a lamp, a microphone on a neck.
    for z0, z1, w, d in ((0, .08, .42, .3), (.08, .98, .36, .24), (.98, 1.03, .42, .3)):
        bevel_box(m, 3.9 - w, 3.9 + w, .55 - d, .55 + d, H + z0, H + z1, "DARKWOOD" if z0 != .08 else "PLANKS", .015)
    detail.sweep(m, detail.outline(3.62, 4.18, H + .18, H + .9, .03), [(0, 0), (0, .016), (.02, .02), (.04, 0)], .31, "BRONZE")
    m.face([(3.5, .27, H + 1.05), (4.3, .27, H + 1.05), (4.3, .85, H + 1.18), (3.5, .85, H + 1.18)], "DARKWOOD")
    m.box(3.5, 4.3, .84, .86, H + 1.03, H + 1.18, "DARKWOOD")
    m.tube([(3.72, .75, H + 1.15), (3.72, .7, H + 1.4), (3.76, .58, H + 1.5)], .008, "IRON", 6)
    m.ball(3.77, .55, H + 1.51, .022, .035, .022, "IRON", 10, 7)
    m.tube([(4.15, .8, H + 1.16), (4.15, .78, H + 1.42), (4.1, .6, H + 1.45)], .009, "RAILBRASS", 6)
    detail.shade(m, 4.1, .58, H + 1.38, .075, .07, "BRONZE", 14)
    detail.bulb(m, 4.1, .58, H + 1.4, .022, .055, 10)
    return m


def canopy():
    """Glass roof over the stage: 14 m by 5 m on four lattice posts, 4.7 m to 5.6 m up, tie rods, a gutter, eight lamps."""
    r = random.Random(6)
    m = Mesh()
    X, D, Z0, Z1 = 7.0, 5.0, 4.7, 5.7
    for x in (-X + .4, X - .4):
        for y in (.4, D - .5):
            top = Z0 + (Z1 - Z0) * (y / D)
            for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                m.tube([(x + .11 * sx, y + .11 * sy, .3), (x + .09 * sx, y + .09 * sy, top)], .018, "FRAME", 6)
            k = 13
            for i in range(k):
                z, w = .4 + (top - .5) * i / k, .4 + (top - .5) * (i + 1) / k
                s = 1 if i % 2 else -1
                m.bar((x - .1 * s, y - .11, z), (x + .1 * s, y - .11, w), .008, "FRAME")
                m.bar((x - .1 * s, y + .11, z), (x + .1 * s, y + .11, w), .008, "FRAME")
                m.bar((x - .11, y - .1 * s, z), (x - .11, y + .1 * s, w), .008, "FRAME")
                m.bar((x + .11, y - .1 * s, z), (x + .11, y + .1 * s, w), .008, "FRAME")
            bevel_box(m, x - .24, x + .24, y - .24, y + .24, 0, .3, "CONCFINE", .03)
            bevel_box(m, x - .17, x + .17, y - .17, y + .17, .3, .325, "IRON", .006)
            bolts(m, [(x + .13 * a, y + .13 * b, .34) for a in (-1, 1) for b in (-1, 1)], .016, "z")
            for s in (-1, 1):
                m.tube([(x, y, top - .9), (x + s * .35, y, top - .35), (x + s * .85, y, top - .02)], .022, "FRAME", 6)
    lift = lambda y: Z0 + (Z1 - Z0) * y / D
    for y in (0, D * .5, D):  # long beams with a web of rods
        z = lift(y)
        bevel_box(m, -X, X, y - .05, y + .05, z - .08, z, "FRAME", .008)
        m.tube([(-X, y, z - .34), (X, y, z - .34)], .018, "FRAME", 6)
        for i in range(28):
            x = -X + 2 * X * i / 28
            m.bar((x, y, z - (.08 if i % 2 else .34)), (x + 2 * X / 28, y, z - (.34 if i % 2 else .08)), .009, "FRAME")
    n = 16
    for i in range(n + 1):
        x = -X + 2 * X * i / n
        m.face([(x - .03, 0, lift(0) + .02), (x + .03, 0, lift(0) + .02), (x + .03, D, lift(D) + .02), (x - .03, D, lift(D) + .02)], "FRAME")
        for s in (-1, 1):
            f = [(x + .03 * s, 0, lift(0) - .05), (x + .03 * s, D, lift(D) - .05), (x + .03 * s, D, lift(D) + .02), (x + .03 * s, 0, lift(0) + .02)]
            m.face(f if s > 0 else f[::-1], "FRAME")
        m.face([(x + .03, 0, lift(0) - .05), (x - .03, 0, lift(0) - .05), (x - .03, D, lift(D) - .05), (x + .03, D, lift(D) - .05)], "FRAME")
    for i in range(n):
        for j in range(3):
            x0, x1 = -X + 2 * X * i / n + .03, -X + 2 * X * (i + 1) / n - .03
            y0, y1 = D * j / 3, D * (j + 1) / 3 + .06
            if r.random() < .06:  # a pane long since replaced by tin
                m.face([(x0, y0, lift(y0) + .02), (x1, y0, lift(y0) + .02), (x1, y1, lift(y1) + .02), (x0, y1, lift(y1) + .02)], "SHEET")
                m.face([(x0, y1, lift(y1) + .015), (x1, y1, lift(y1) + .015), (x1, y0, lift(y0) + .015), (x0, y0, lift(y0) + .015)], "SHEET")
            else:
                m.face([(x0, y0, lift(y0) + .01), (x1, y0, lift(y0) + .01), (x1, y1, lift(y1) + .025), (x0, y1, lift(y1) + .025)], "NOISEGLASS")
    g = [(-.06, -.02), (-.16, -.03), (-.18, .05), (-.17, .05), (-.15, -.01), (-.06, 0)]
    for (y0, z0), (y1, z1) in zip(g, g[1:]):
        m.face([(-X - .1, y0, Z0 + z0), (X + .1, y0, Z0 + z0), (X + .1, y1, Z0 + z1), (-X - .1, y1, Z0 + z1)], "RUST")
    for s in (-1, 1):
        m.tube([(s * (X - .1), -.1, Z0 - .05), (s * (X - .1), .1, Z0 - .5), (s * (X - .4), .28, Z0 - .9), (s * (X - .4), .22, .4)], .035, "PIPE", 9)
    for i in range(8):
        x = -X + 2 * X * (i + .5) / 8
        for y, drop in ((1.1, .5),):
            z = lift(y) - .08 - drop
            m.tube([(x, y, lift(y) - .06), (x, y, z + .18)], .01, "IRON", 6)
            detail.shade(m, x, y, z, .24, .19)
            detail.bulb(m, x, y, z + .06, .05, .13)
    return m


LOTS = (("01", "F 27", "MEDIC 11", "2840"), ("02", "M 34", "BUILDER 9", "2115"), ("03", "M 41", "MINER 12", "1960"), ("04", "F 30", "COOK 8", "1780"),
        ("05", "M 22", "HAULER 4", "1290"), ("06", "F 45", "GROWER 13", "2430"), ("07", "M 38", "SMITH 10", "2275"))


def price_board():
    """6.4 m by 2.9 m board over the stage: a steel case with a hood, rows of small dark flaps, amber figures on them."""
    m = Mesh()
    X, H = 3.2, 2.9
    bevel_box(m, -X, X, -.28, 0, 0, H, "SIGNFRAME", .04)
    detail.sweep(m, detail.outline(-X + .06, X - .06, .06, H - .06, .06), [(0, 0), (0, .05), (.04, .07), (.1, .05), (.12, -.0)], -.28, "BRONZE")
    bevel_box(m, -X - .08, X + .08, -.52, 0, H, H + .07, "IRON", .015)
    cols = ((-2.98, -2.42, 3), (-2.3, -1.1, 5), (-.95, 1.4, 10), (1.6, 2.98, 6))
    head = ("LOT", "", "SKILL", "SILVER")
    rows = 8
    rh = (H - .36) / rows
    for j in range(rows):
        z1 = H - .18 - rh * j
        z0 = z1 - rh + .035
        for (x0, x1, n), text in zip(cols, head if j == 0 else LOTS[j - 1]):
            w = (x1 - x0) / n
            if j:
                for i in range(n):  # split flaps: two halves with a dark slit and a hinge
                    a, b = x0 + i * w + .006, x0 + (i + 1) * w - .006
                    zm = (z0 + z1) / 2
                    m.box(a, b, -.305, -.28, z0, zm - .003, "CONCDARK", skip="+y")
                    m.box(a, b, -.309, -.28, zm + .003, z1, "CONCDARK", skip="+y")
                    if detail.LOD == 0:
                        m.box(a - .004, a + .008, -.313, -.3, zm - .02, zm + .02, "IRON", skip="+y")
            for i, ch in enumerate(text if j else ""):
                if ch != " " and i < n and detail.LOD < 2:
                    detail.lettering(m, ch, x0 + (i + .5) * w, -.3125, (z0 + z1) / 2, rh * .74, 0, "BOARDTEXT")
            if not j and text:
                detail.lettering(m, text, (x0 + x1) / 2, -.285, (z0 + z1) / 2, rh * .6, .004, "HALLTRIM")
    for x in (-2.4, -.8, .8, 2.4):
        m.tube([(x, -.5, H + .03), (x, -.62, H + .02), (x, -.66, H - .06)], .012, "IRON", 6)
        detail.shade(m, x, -.66, H - .16, .09, .09, "IRON", 14)
        detail.bulb(m, x, -.66, H - .13, .026, .065, 10)
    for x in (-X + .4, X - .4):  # brackets to the wall behind and conduits
        m.tube([(x, 0, H * .85), (x, .3, H * .95)], .03, "IRON", 7)
        m.tube([(x, 0, H * .2), (x, .3, H * .1)], .03, "IRON", 7)
    m.tube([(X - .3, .02, 0), (X - .3, .06, -.5), (X - .32, .2, -.9)], .022, "PIPE", 7)
    return m


def booth():
    """Clerk's booth, 2.6 m by 2.0 m: planked base, a glazed front with a pay slot and a brass counter, a tin roof."""
    m = Mesh()
    X, D = 1.3, 2.0
    bevel_box(m, -X - .06, X + .06, -.06, D + .06, 0, .12, "CONCFINE", .02)
    for x0, x1, y0, y1 in ((-X, X, 0, .08), (-X, -X + .08, .08, D), (X - .08, X, .08, D), (-X, X, D - .08, D)):
        m.box(x0, x1, y0, y1, .12, 1.05 if y0 == 0 else 2.5, "PAINTWOOD" if y0 == 0 else "PLANKS")
    for i in range(3):
        a = -X + .12 + i * .82
        detail.sweep(m, detail.outline(a, a + .72, .24, .94, .03), [(0, 0), (0, .02), (.03, .028), (.06, .005), (.08, 0)], 0, "PAINTWOOD")
    bevel_box(m, -X - .1, X + .1, -.26, .2, 1.05, 1.1, "RAILBRASS", .012)
    for x in (-1.0, 0, 1.0):
        m.tube([(x, -.02, .8), (x, -.2, 1.04)], .016, "IRON", 6)
    for a, b in ((-X, -X + .1), (-.05, .05), (X - .1, X)):
        bevel_box(m, a, b, -.0, .09, 1.1, 2.5, "PAINTWOOD", .01)
    for a, b in ((-X + .1, -.05), (.05, X - .1)):
        detail.sweep(m, detail.outline(a, b, 1.32, 2.42, .05, .1), [(0, 0), (0, .02), (.02, .026), (.045, .0)], .03, "FRAME")
        m.face([(a, .05, 1.3), (b, .05, 1.3), (b, .05, 2.44), (a, .05, 2.44)], "NOISEGLASS")
        rust_bars(m, a + .06, b - .06, .0, 1.34, 2.4, .16, .008, "RAILBRASS")
    m.box(-X + .08, X - .08, .08, D - .08, 2.44, 2.5, "PAINTWOOD")
    m.box(-X + .08, X - .08, D - .5, D - .1, .12, 1.9, "DARKWOOD")  # shelves of files
    r = random.Random(3)
    x = -X + .12
    while x < X - .2:
        w = r.uniform(.04, .09)
        for z in (.98, 1.42):
            k = r.choice([(.35, .12, .06), (.1, .2, .2), (.4, .32, .18), (.15, .13, .1)])
            m.box(x, x + w - .008, D - .56, D - .5, z, z + r.uniform(.25, .36), "GOODS", k)
        x += w
    roof = Mesh()  # an upright sheet tipped over into a slope, with a fascia and gutter
    sheet(roof, -X - .3, X + .3, 0, D + .75, 0, "SHEET", .09, .02)
    m.add(roof, lambda x, y, z: (x, -.45 + z, 2.92 - .13 * z - y))
    m.add(roof, lambda x, y, z: (-x, -.45 + z, 2.905 - .13 * z - y))
    for y, z in ((-.4, 2.84), (D + .2, 2.5)):
        bevel_box(m, -X - .28, X + .28, y - .03, y + .03, z - .04, z + .04, "FRAME", .008)
    for x in (-X + .05, X - .05):
        m.tube([(x, .04, 2.5), (x, -.4, 2.8)], .022, "FRAME", 6)
        m.box(x - .05, x + .05, 0, D, 2.5, 2.52, "FRAME")
        m.face([(x, 0, 2.5), (x, D, 2.5), (x, D, 2.56), (x, 0, 2.83)], "PLANKS")
        m.face([(x, 0, 2.83), (x, D, 2.56), (x, D, 2.5), (x, 0, 2.5)], "PLANKS")
    m.tube([(-.6, .8, 2.44), (-.6, .8, 2.2)], .008, "IRON", 5)
    detail.shade(m, -.6, .8, 2.08, .17, .13)
    detail.bulb(m, -.6, .8, 2.12, .035, .095)
    bevel_box(m, -.75, .75, -.12, -.05, 2.56, 2.84, "SIGNFRAME", .012)
    detail.lettering(m, "CLERK", 0, -.13, 2.7, .2, .02, "HALLGOLD", .003)
    return m


def bench():
    """3 m bench: cast iron ends with scrolled arms, five worn slats, no two alike."""
    r = random.Random(9)
    m = Mesh()
    for x in (-1.35, 0, 1.35):
        m.tube([(x, -.24, 0), (x, -.21, .22), (x, -.22, .42)], .022, "IRON", 8)
        m.tube([(x, .2, 0), (x, .16, .22), (x, .19, .43), (x, .27, .86)], .022, "IRON", 8)
        m.tube([(x, -.24, .42), (x, .19, .4)], .02, "IRON", 8)
        m.tube([(x, -.2, .2), (x, 0, .27), (x, .16, .2)], .012, "IRON", 6)
        if x:
            m.tube([(x, -.22, .42), (x, -.27, .55), (x, -.24, .64), (x, -.16, .655), (x, .22, .66)], .018, "IRON", 8)
            m.tube([(x + .0, -.24 + .05 * math.cos(a / 3), .59 + .05 * math.sin(a / 3)) for a in range(16)], .009, "IRON", 6)
        for y in (-.24, .2):
            bevel_box(m, x - .06, x + .06, y - .05, y + .05, 0, .014, "IRON", .004)
    for y, z, tilt in ((-.2, .44, 0), (-.08, .435, 0), (.04, .43, 0), (.215, .58, 1), (.25, .76, 1)):
        k = r.uniform(.75, 1.1)
        dz = r.uniform(-.004, .004)
        if tilt:
            bevel_box(m, -1.5, 1.5, y - .045, y - .015, z - .055, z + .055, "WOOD", .008)
        else:
            bevel_box(m, -1.5, 1.5, y - .052, y + .052, z + dz, z + dz + .032, "WOOD", .008)
        bolts(m, [(x, y - (.047 if tilt else 0), z if tilt else z + dz + .033) for x in (-1.35, 0, 1.35)], .01, "y" if tilt else "z")
    return m


PIECES = {
    "DX_MarketGate": gate, "DX_HoldingCell": holding_cell, "DX_SaleStage": stage, "DX_SaleCanopy": canopy, "DX_PriceBoard": price_board,
    "DX_ClerkBooth": booth, "DX_MarketBench": bench, **{"DX_CellNumber%d" % n: (lambda n=n: cell_number(n + 1)) for n in range(10)},
}
