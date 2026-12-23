"""Houses and high-rises of the far city: real outlines (balconies that stand out, loggias that lie back, parapets, huts, tanks, shrubs)
wearing photographs of the district's own walls (wall_sheet.py). One material, one instance per building.

DX_House<bays>x<storeys>: a street house, 3 m bays, 12 m deep, middle of its plot at 0, front along -Y, true size.
DX_Slab<a>x<b>x<storeys>: a tenement slab, a and b bays wide and deep, with a lower part or a set-back top.
The finish is not in the mesh: the instance's `style` (0..7) moves the picture down one row, so every shape comes in all eight.
Which shape stands for which lot: CityDistrictFar.cpp, which must name the same sizes."""
import json
import math
import os
import random

import detail

WIDE, HIGH = 76.8, 9.6      # metres of the sheet's width, and of one finish's row (eight rows make it square)
GROUND, STOREY, DEEP = 3.6, 3.0, 12.0
BAYS = (2, 3, 4, 5, 6)
STOREYS = (2, 3, 4, 6, 8, 11, 15, 21, 29)
SLABS = ((7, 6), (8, 8))
SLAB_STOREYS = (8, 14, 21, 30, 42)
SLOT = "WALLSHEET"
FRONT, WALKUP, SIDE, BACK = range(0, 13), range(13, 17), 51.0, 63.0
PLAIN = (63.4, .15, 11.0, 2.9)       # x, z, width, height of bare wall on the sheet: a house's back at street level
IRON = (3.35, .4, 2.3, 2.2)          # a roller shutter: ribbed iron
LEAVES = (52.3, 4.3, 1.2, 1.6)       # a creeper on the free side


def cells():
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../data/city/wall_cells.json")
    return json.load(open(path))["cells"]


class Shape:
    def __init__(self, mesh, seed):
        self.m, self.r = mesh, random.Random(seed)

    def quad(self, at, along, up, sheet, col=(1, 1, 1)):
        """A flat piece from corner `at`, spanned by two vectors; sheet: x, z, width, height on the sheet in metres."""
        p = [tuple(at[i] + a * along[i] + b * up[i] for i in range(3)) for a, b in ((0, 0), (1, 0), (1, 1), (0, 1))]
        x, z, w, h = sheet
        uv = [((x + a * w) / WIDE, 1 - (HIGH - z - b * h) / WIDE) for a, b in ((0, 0), (1, 0), (1, 1), (0, 1))]
        self.m.face(p, SLOT, col, uv)

    def patch(self, at, along, up, of, col=(1, 1, 1)):
        """A plain piece at true scale from somewhere within a plain part of the sheet."""
        w, h = min(math.dist((0, 0, 0), along), of[2]), min(math.dist((0, 0, 0), up), of[3])
        self.quad(at, along, up, (of[0] + self.r.random() * (of[2] - w), of[1] + self.r.random() * (of[3] - h), w, h), col)

    def block(self, x0, x1, y0, y1, z0, z1, of, col=(1, 1, 1), top=None):
        w, d, h = x1 - x0, y1 - y0, z1 - z0
        for at, along in (((x0, y0, z0), (w, 0, 0)), ((x1, y0, z0), (0, d, 0)), ((x1, y1, z0), (-w, 0, 0)), ((x0, y1, z0), (0, -d, 0))):
            self.patch(at, along, (0, 0, h), of, col)
        self.patch((x0, y0, z1), (w, 0, 0), (0, d, 0), of, top or tuple(c * .8 for c in col))

    def bay(self, at, along, out, column, floor, z, kinds):
        """One 3 m bay of one storey. at: its lower corner on the wall; along, out: unit vectors."""
        kind, depth = kinds[floor - 1][column] if floor else ("flat", 0)
        h = STOREY if floor else GROUND
        low = 0 if floor == 0 else GROUND + STOREY * (floor - 1)
        X = column * 3.0
        P = lambda s, o, v: (at[0] + along[0] * s + out[0] * o, at[1] + along[1] * s + out[1] * o, z + v)
        V = lambda s: (along[0] * s, along[1] * s, 0)
        O = lambda s: (out[0] * s, out[1] * s, 0)
        if kind == "loggia" and detail.LOD == 0:
            a, b, c, d = .2, 2.8, .04, 2.72
            for s0, s1, z0, z1 in ((0, a, 0, h), (b, 3, 0, h), (a, b, d, h), (a, b, 0, c)):
                self.quad(P(s0, 0, z0), V(s1 - s0), (0, 0, z1 - z0), (X + s0, low + z0, s1 - s0, z1 - z0))
            deep, dark = 1.1, (.45, .43, .4)
            self.quad(P(a, -deep, c), V(b - a), (0, 0, d - c), (X + a, low + c, b - a, d - c))
            self.patch(P(a, 0, c), O(-deep), (0, 0, d - c), PLAIN, dark)
            self.patch(P(b, -deep, c), O(deep), (0, 0, d - c), PLAIN, dark)
            self.patch(P(a, -deep, d), V(b - a), O(deep), PLAIN, (.3, .29, .27))
            self.patch(P(a, 0, c), V(b - a), O(-deep), PLAIN, dark)
            self.quad(P(a, -.02, c), V(b - a), (0, 0, .98), (X + a, low + c, b - a, .98))
            return
        self.quad(P(0, 0, 0), V(3), (0, 0, h), (X, low, 3, h))
        if kind == "balcony" and detail.LOD < 2:
            self.quad(P(.03, depth, -.14), V(2.94), (0, 0, 1.2), (X + .03, low - .14, 2.94, 1.2))
            self.quad(P(.03, 0, -.14), O(depth), (0, 0, 1.2), (X + .1, low - .14, depth, 1.2), (.8, .8, .8))
            self.quad(P(2.97, depth, -.14), O(-depth), (0, 0, 1.2), (X + 1.6, low - .14, depth, 1.2), (.8, .8, .8))
            if detail.LOD == 0:
                self.patch(P(.03, 0, -.14), V(2.94), O(depth), PLAIN, (.35, .34, .32))
                self.patch(P(.03, depth, .02), V(2.94), O(-depth), PLAIN, (.6, .58, .55))

    def front(self, at, along, out, bays, z0, first, last, kinds, plan):
        """Storeys first..last-1 of a dressed front; plan: one column of the sheet per bay."""
        z = z0
        for s in range(first, last):
            for b in range(bays):
                column, floor = plan[b], 0 if s == 0 else 1 + self.r.randrange(2)
                if s and self.r.random() < .3:  # somebody closed theirs in, or hung out other things
                    column = self.r.choice([c for c in (WALKUP if column in WALKUP else FRONT)])
                self.bay((at[0] + along[0] * 3 * b, at[1] + along[1] * 3 * b), along, out, column, floor, z, kinds)
            z += STOREY if s else GROUND
        return z

    def plain(self, at, along, width, first, last, z0, start):
        """Storeys of a back or free side from the 12 m of it on the sheet."""
        z = z0
        for s in range(first, last):
            h = STOREY if s else GROUND
            low = 0 if s == 0 else GROUND + STOREY * self.r.randrange(2)
            done = 0.0
            while done < width - .01:
                w = min(width - done, 12.0)
                off = self.r.randrange(int((12.0 - w) / 3) + 1) * 3.0
                self.quad((at[0] + along[0] * done, at[1] + along[1] * done, z), (along[0] * w, along[1] * w, 0), (0, 0, h), (start + off, low, w, h))
                done += w
            z += h

    def crown(self, x0, x1, y0, y1, z, lush, busy):
        """Roof: deck, parapet, and what people put up there."""
        r, w, d = self.r, x1 - x0, y1 - y0
        n = max(1, round(d / 3))
        for i in range(n):
            for a, b in ((x0, min(x1, x0 + 11)), (x0 + 11, x1)) if w > 11.5 else ((x0, x1),):
                self.patch((a, y0 + d * i / n, z), (b - a, 0, 0), (0, d / n, 0), PLAIN, (.62, .6, .56))
        t, h = .2, .95
        for a, along, inward, l in (((x0, y0), (1, 0), (0, 1), w), ((x1, y0), (0, 1), (-1, 0), d), ((x1, y1), (-1, 0), (0, -1), w), ((x0, y1), (0, -1), (1, 0), d)):
            for s in [i * 10.0 for i in range(math.ceil(l / 10.0 - .01))]:
                q = min(10.0, l - s)
                p = (a[0] + along[0] * s, a[1] + along[1] * s)
                self.patch((*p, z), (along[0] * q, along[1] * q, 0), (0, 0, h), PLAIN)
                self.patch((*p, z + h), (along[0] * q, along[1] * q, 0), (inward[0] * t, inward[1] * t, 0), PLAIN, (1.15, 1.12, 1.05))
                if detail.LOD < 2:
                    self.patch((p[0] + along[0] * q + inward[0] * t, p[1] + along[1] * q + inward[1] * t, z), (-along[0] * q, -along[1] * q, 0), (0, 0, h), PLAIN, (.7, .68, .64))
        for _ in range(busy):
            hw, hd, hh = r.uniform(2.6, 4.4), r.uniform(2.4, 3.4), r.uniform(2.2, 3.0)
            x, y = r.uniform(x0 + .5, x1 - .5 - hw), r.uniform(y0 + 1.5, y1 - .5 - hd)
            of, col = r.choice(((PLAIN, (1, 1, 1)), (PLAIN, (.8, .85, .8)), (IRON, (1, 1, 1)), (IRON, (.9, .6, .45))))
            self.block(x, x + hw, y, y + hd, z, z + hh, of, col)
            self.quad((x + .3, y - .02, z), (2.4, 0, 0), (0, 0, min(2.6, hh - .1)), (BACK + 3 * r.randrange(4) + .3, GROUND + STOREY * r.randrange(2) + .2, 2.4, min(2.6, hh - .1)))
            if detail.LOD < 2:  # its tin roof, a little askew and too large
                e, lift = .35, r.uniform(.15, .5)
                self.patch((x - e, y - e, z + hh + lift), (hw + 2 * e, 0, 0), (0, hd + 2 * e, -lift + .06), IRON, r.choice(((1, 1, 1), (.9, .55, .4), (.6, .7, .7))))
                self.patch((x - e, y + hd + e, z + hh + .02), (hw + 2 * e, 0, 0), (0, -hd - 2 * e, lift - .06), IRON, (.3, .3, .3))
        if detail.LOD < 3:
            for _ in range(busy + r.randrange(2)):
                self.tank(r.uniform(x0 + 1.4, x1 - 1.4), r.uniform(y1 - 3.5, y1 - 1.2), z, r)
        if detail.LOD < 2:
            for _ in range(2 + busy):  # aerials
                x, y, a = r.uniform(x0 + .5, x1 - .5), r.uniform(y0 + .5, y1 - .5), r.uniform(2.2, 4.5)
                for along in ((.07, 0, 0), (0, .07, 0)):
                    self.patch((x, y, z), along, (0, 0, a), IRON, (.25, .2, .18))
                    self.patch((x + along[0], y + along[1], z), tuple(-c for c in along), (0, 0, a), IRON, (.25, .2, .18))
                self.block(x - .7, x + .7, y, y + .06, z + a - .3, z + a - .25, IRON, (.25, .2, .18))
        if detail.LOD < 3:
            for _ in range(lush):
                side = r.random()
                x, y = (r.uniform(x0 + .4, x1 - .4), y0 + .2) if side < .6 else (r.choice((x0 + .2, x1 - .2)), r.uniform(y0 + .5, y1 - .5))
                self.shrub(x, y, z + .95, r.uniform(.5, 1.1), r.uniform(.4, .8), r.uniform(.5, 2.4))

    def tank(self, x, y, z, r):
        rad, h, foot = r.uniform(.55, .9), r.uniform(1.1, 1.7), r.choice((.3, 1.2, 1.8))
        n = 8 if detail.LOD == 0 else 5
        col = r.choice(((.16, .16, .17), (.2, .27, .36), (.95, .95, .92), (.75, .5, .4)))
        ring = [(x + rad * math.cos(2 * math.pi * i / n), y + rad * math.sin(2 * math.pi * i / n)) for i in range(n + 1)]
        for a, b in zip(ring, ring[1:]):
            self.patch((*a, z + foot), (b[0] - a[0], b[1] - a[1], 0), (0, 0, h), PLAIN, col)
            uv = [((PLAIN[0] + q) / WIDE, 1 - (HIGH - 1) / WIDE) for q in (0, .5, .25)]
            self.m.face([(*a, z + foot + h), (*b, z + foot + h), (x, y, z + foot + h + .25)], SLOT, col, uv)
        if foot > .5:
            self.block(x - rad * .8, x + rad * .8, y - rad * .8, y + rad * .8, z, z + foot, IRON, (.35, .28, .24))

    def shrub(self, x, y, z, rx, up, down):
        """A bush behind the parapet and what of it hangs over the edge."""
        r = self.r
        n, rows = (6, (-1.0, -.45, .1, .6, 1.0)) if detail.LOD == 0 else (4, (-1.0, 0.0, 1.0))
        wide = [r.uniform(.75, 1.25) for _ in range(n)]
        green = r.choice(((.55, .95, .4), (.45, .75, .3), (.75, 1.0, .4), (.6, .8, .35)))

        def at(i, t):
            a = 2 * math.pi * i / n
            s = math.sqrt(max(0.0, 1 - t * t)) * wide[i % n] * (1 if t > 0 else .75) + .03
            return x + rx * s * math.cos(a), y + .6 * rx * s * math.sin(a), z + (up if t > 0 else down) * t
        for t0, t1 in zip(rows, rows[1:]):
            shade = .55 + .45 * (t1 + 1) / 2
            for i in range(n):
                a, b, c, d = at(i, t0), at(i + 1, t0), at(i + 1, t1), at(i, t1)
                u, v = LEAVES[0] + r.random() * .5, LEAVES[1] + r.random() * .9
                uv = [((u + p) / WIDE, 1 - (HIGH - v - q) / WIDE) for p, q in ((0, 0), (.6, 0), (.6, .6), (0, .6))]
                self.m.face([a, b, c, d], SLOT, tuple(g * shade for g in green), uv)

    def plan(self, bays, walkup=False):
        r, out = self.r, []
        for _ in range(bays):
            out.append(r.choice([c for c in (WALKUP if walkup else FRONT) if not out or c != out[-1]]))
        return out


def hull(boxes):
    return [[round(c, 2) for z in (b[4], b[5]) for x, y in ((b[0], b[2]), (b[1], b[2]), (b[1], b[3]), (b[0], b[3])) for c in (x, y, z)] for b in boxes]


def house(bays, storeys, mesh):
    seed = bays * 100 + storeys
    s, kinds = Shape(mesh, seed), cells()
    w, h = 3.0 * bays, GROUND + STOREY * (storeys - 1)
    x, y = w / 2, DEEP / 2
    s.front((-x, -y), (1, 0), (0, -1), bays, 0, 0, storeys, kinds, s.plan(bays, storeys <= 4 and s.r.random() < .4))
    s.plain((x, -y), (0, 1), DEEP, 0, storeys, 0, SIDE)
    s.plain((x, y), (-1, 0), w, 0, storeys, 0, BACK)
    s.plain((-x, y), (0, -1), DEEP, 0, storeys, 0, SIDE)
    s.crown(-x, x, -y, y, h, s.r.randrange(1, 4) + bays // 2, 1 + (bays > 3))
    mesh.hulls = hull([(-x, x, -y, y, 0, h)])
    return mesh


def slab(a, b, storeys, mesh):
    """All four sides are fronts: balconies to every street, as tenement slabs have them."""
    s, kinds = Shape(mesh, a * 1000 + storeys), cells()
    x, y = 1.5 * a, 1.5 * b
    step = {8: 8, 14: 10, 21: 15, 30: 26, 42: 33}[storeys]
    parts = [(-x, x, -y, y, 0, step)]
    if step < storeys:
        k = 3.0 * (1 + (storeys // 7) % 2)
        parts.append((-x + (k if a > 7 else 0), x - k, -y, y - k, step, storeys))
    top = lambda n: 0 if n == 0 else GROUND + STOREY * (n - 1)
    for i, (x0, x1, y0, y1, first, last) in enumerate(parts):
        nx, ny = round((x1 - x0) / 3), round((y1 - y0) / 3)
        for at, along, out, n in (((x0, y0), (1, 0), (0, -1), nx), ((x1, y0), (0, 1), (1, 0), ny), ((x1, y1), (-1, 0), (0, 1), nx), ((x0, y1), (0, -1), (-1, 0), ny)):
            s.front(at, along, out, n, top(first), first, last, kinds, s.plan(n))
        s.crown(x0, x1, y0, y1, top(last), 7 if i == 0 else 4, 3)
    mesh.hulls = hull([(p[0], p[1], p[2], p[3], top(p[4]), top(p[5])) for p in parts])
    return mesh


def pieces(Mesh):
    out = {"DX_House%dx%d" % (b, n): lambda b=b, n=n: house(b, n, Mesh()) for b in BAYS for n in STOREYS}
    out.update({"DX_Slab%dx%dx%d" % (a, b, n): lambda a=a, b=b, n=n: slab(a, b, n, Mesh()) for a, b in SLABS for n in SLAB_STOREYS})
    return out
