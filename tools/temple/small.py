"""The great temple's passages, fire bowls, candles and what grows under the eye."""
import math

import numpy as np

from order import base, cornice, cyma, niche_hole, sweep, torus
from shapes import Kit, turn


def way(name, w, h, stone="GT_Blocks", seg=20):
    """One metre of a vaulted passage, walked along y."""
    k = Kit(name)
    r = w / 2
    hole = [(-r, 0), (-r, .5), (-r, (h - r) * .5)] + [(-r * math.cos(a), h - r + r * math.sin(a)) for a in np.linspace(0, math.pi, seg + 1)] + [(r, (h - r) * .5), (r, .5), (r, 0)]
    for y0, y1, e in ((-.5, -.13, 0), (.13, .5, 0)):  # stones each side of a rib
        k.grid([[(x * (1 - e), y, z) for x, z in hole] for y in (y0, y1)], stone, flip=True)
    rib = [(-.13, 0), (-.12, .05), (-.07, .06), (-.05, .09), (.05, .09), (.07, .06), (.12, .05), (.13, 0)]
    k.grid([[(x * (1 - d / r), y, (h - r) + (z - h + r) * (1 - d / r) if z > h - r else z) for x, z in hole] for y, d in rib], "GT_Pale", flip=True)
    for s in (-1, 1):  # a foot moulding each side
        f = Kit("foot", s)
        f.run([(.12, 0), (.12, .42), *cyma(.11, .44, .02, .60), (0, .62)], -.5, .5, "GT_Dark", 1, False)
        k.join(f, turn(-90 * s, s * r, 0, 0))
    n = max(1, round(w / 1.5))
    for i in range(n):
        x0, x1 = -r + w * i / n, -r + w * (i + 1) / n
        k.box(x0 + .003, -.497, -.2, x1 - .003, .497, k.rng.uniform(-.004, .004), "GT_Pale" if (i + n) % 2 else "GT_Grey", .008, "b")
    return k


def brazier():
    """A bronze bowl on three lion legs, a stone foot under it. The fire itself is the game's own."""
    k = Kit("GT_Brazier")
    k.lathe([(.62, 0), (.62, .10), *torus(.58, .10, .18, 4), (.55, .20), (.50, .22), (.001, .22)], "GT_Dark", 48)
    for i in range(3):
        leg = Kit("leg", i)
        pts, rad = [], []
        for t in np.linspace(0, 1, 44):  # out of the paw, in at the shin, out over a thick thigh and against the bowl under its rim
            pts.append((0, -(.42 - .15 * math.sin(t * math.pi) ** 1.3 + .055 * t ** 2 + .045 * math.sin(2 * math.pi * t)), .24 + .86 * t))
            rad.append(.030 + .022 * (1 - t) ** 4 + .030 * math.exp(-((t - .70) / .17) ** 2) - .012 * max(0, t - .9) * 10)
        leg.tube(pts, rad, "GT_Bronze", 16)
        leg.lathe([(.001, 0), (.05, .004), (.055, .016), (.036, .03), (.030, .045), (.001, .05)], "GT_Gold", 16, at=(0, -.468, 1.045))
        leg.box(-.065, -.52, .22, .065, -.33, .29, "GT_Bronze", .025, "b")
        for j in (-1, 0, 1):
            leg.box(j * .042 - .016, -.555, .22, j * .042 + .016, -.50, .262, "GT_Bronze", .012, "b")
        k.join(leg, turn(120 * i))
    k.lathe([(.05, .52), (.06, .55), (.05, .60), (.03, .62)], "GT_Bronze", 20)
    for i in range(3):
        bar = Kit("bar", i)
        bar.tube([(0, 0, .57), (0, -.28, .57)], .012, "GT_Bronze", 8)
        k.join(bar, turn(120 * i))
    k.lathe([(.001, .84), (.12, .85), (.26, .90), (.40, .99), (.49, 1.10), (.53, 1.20), *torus(.535, 1.20, 1.25, 5), (.55, 1.27), (.60, 1.29), (.61, 1.31), (.59, 1.325), (.53, 1.32), (.50, 1.24), (.44, 1.16), (.001, 1.13)], "GT_Bronze", 72,
            wobble=lambda t, z, r: r * (1 + .012 * math.cos(36 * t) * (.9 < z < 1.19)))
    for i in range(12):  # studs under the rim
        a = 2 * math.pi * i / 12
        s = Kit("stud", i)
        s.lathe([(.022, 0), (.02, .012), (.001, .018)], "GT_Gold", 10)
        k.join(s, turn(math.degrees(a) + 90) @ np.array([[1, 0, 0, 0], [0, 0, -1, -.535], [0, 1, 0, 1.165], [0, 0, 0, 1]], float))
    for i in range(46):  # half burnt logs and coal
        a, r = k.rng.uniform(0, 6.28), .33 * math.sqrt(k.rng.random())
        q, z = k.rng.uniform(.03, .075), 1.17 + .11 * (1 - r / .33) + k.rng.uniform(-.02, .03)
        c = Kit("coal", i)
        c.box(-q, -q * .8, -q * .7, q * k.rng.uniform(1, 2.6), q * .8, q * .7, "GT_Coal", q * .3)
        k.join(c, turn(k.rng.uniform(0, 360), r * math.cos(a), r * math.sin(a), z))
    return k


def candles():
    k = Kit("GT_Candles")
    for i in range(15):
        a, r = i * 2.4, .05 + .085 * math.sqrt(i)
        x, y, h, w = r * math.cos(a), r * math.sin(a) * .7, k.rng.uniform(.06, .34), k.rng.uniform(.022, .042)
        k.lathe([(w * 2.1, 0), (w * 1.9, .008), (w * 1.15, .02), (w, .05), (w * .98, h * .7), (w * 1.05, h - .01), (w * .9, h), (w * .4, h - .012), (.001, h - .014)], "GT_Wax", 14, (x, y, 0), wobble=lambda t, z, q, i=i: q * (1 + .10 * math.sin(3 * t + i) + .05 * math.sin(7 * t)))
        k.tube([(x, y, h - .015), (x + .002, y, h + .012)], .002, "GT_Coal", 5)
        k.tube([(x, y, h + .006), (x, y, h + .018), (x + .001, y, h + .036), (x, y, h + .058)], [.003, .0075, .006, .0005], "GT_Flame", 8)
    return k


def roots():
    """What grows in from outside, round the rim of the eye, and hangs into the light. Its frame: as the dome's."""
    k = Kit("GT_EyeRoots")
    rng = k.rng
    top = 23.0 * math.sin(math.acos(4.5 / 23.0))
    for i in range(64):
        a = rng.gauss(0.4, .7) if i % 3 else rng.uniform(0, 6.28)
        L = rng.uniform(1.0, 3.5) * (2.2 if rng.random() < .16 else 1)
        r, pts, rad, sway = 4.42, [], [], rng.uniform(-.3, .3)
        n = 20
        for j in range(n + 1):
            t = j / n
            if t < .25:
                q = t / .25
                rr, z = 5.6 - (5.6 - 4.33) * q, top + .75 + .25 * math.sin(q * 3.0) * (1 - q) - .06 * q
            else:
                q = (t - .25) / .75
                rr, z = 4.33 - .10 * math.sin(q * 5 + i), top + .69 - L * q ** 1.15
            aa = a + sway * t * .12 + .012 * math.sin(9 * t + i)
            pts.append((rr * math.cos(aa), rr * math.sin(aa), z)), rad.append((.012 + .02 * (i % 5 == 0)) * (1 - .75 * t) + .002)
        k.tube(pts, rad, "GT_Root", 6)
        for j in range(6, n, 1):  # leaves in pairs along it
            if rng.random() < .75:
                p = np.array(pts[j])
                for s in (-1, 1):
                    q, y = rng.uniform(.05, .10), rng.uniform(0, 6.28)
                    d = np.array([math.cos(y), math.sin(y), -.5])
                    w = np.array([-math.sin(y), math.cos(y), 0]) * q * .5
                    k.grid([[p, p + d * q * .02], [p + d * q * .5 - w, p + d * q * .5 + w], [p + d * q * 1.1, p + d * q * 1.12]], "GT_Leaf")
    return k


def garden():
    """Earth and moss washed together in the basin's lee; ferns are set on it from the scanned ones."""
    k = Kit("GT_EyeGarden")
    n, m = 40, 14
    rows = []
    for j in range(m + 1):
        q = j / m
        row = []
        for i in range(n + 1):
            a = -1.15 + 2.3 * i / n
            r = 4.35 + q * (2.7 + .5 * math.sin(3 * a + 1) + .3 * math.sin(7 * a))
            edge = math.sin(math.pi * min(1, max(0, (i / n) * 1.0))) ** .6
            h = .46 * edge * (1 - q) ** 1.1 * (1 + .25 * math.sin(5 * a + 3 * q)) + .03 * math.sin(11 * a + 9 * q) * edge * (1 - q)
            row.append((r * math.cos(a), r * math.sin(a), h - .012 * (j == m or i in (0, n))))
        rows.append(row)
    k.grid(rows, "GT_Moss", flip=True)
    return k


PIECES = {"GT_Way6": lambda: way("GT_Way6", 6, 11, seg=28), "GT_Way2": lambda: way("GT_Way2", 2, 4), "GT_Brazier": brazier, "GT_Candles": candles, "GT_EyeRoots": roots, "GT_EyeGarden": garden}
