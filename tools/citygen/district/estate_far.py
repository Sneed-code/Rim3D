"""The far city in the better districts: whole buildings wearing photographs of the estate pieces' own fronts (core_kit.py and its likes), as
far_kit.py does with the packed houses. One material, one instance a building.

CC_FarRow<bays>x<courses>: a row house, 6 m bays, 12 m deep, a covered walk below and courses of 12 m above.
CC_FarTower<n>, CC_FarRound<n>: a high-rise on its podium, square or round, with TALL[n] courses over 18 m.
The instance's `style` (0..7) picks the row of the picture: ROWS. Which building stands where: CityDistrictFar.cpp, which must name the same
sizes; which district wears which rows: "looks" in data/city/districts.json.

    python3 estate_far.py --walls walls2.json          what wall_sheet.py shall photograph:
    python3 -I wall_sheet.py --walls walls2.json --wide 96 --name EstateSheet --out DIR"""
import argparse
import json
import math
import random

import detail

WIDE, HIGH, BAY = 96.0, 12.0, 6.0
SLOT = "ESTATESHEET"
# One row of the picture: finish, the twelve bays of front, the covered walk under it. Two bays each of walk and of bare wall follow the front.
ROWS = [(8, ["CC_FaceFin0", "CC_FaceFin0", "CC_FaceFin2", "CC_FaceFin0", "CC_FaceFin1", "CC_FaceFin1"], ("CC_ArcadeLobby", "CC_ArcadeShop0")),
        (10, ["CC_FaceFin1", "CC_FaceFin0", "CC_FaceFin1", "CC_FaceFin2", "CC_FaceFin1", "CC_FaceFin0"], ("CC_ArcadeShop0", "CC_ArcadeShop1")),
        (9, ["CC_FaceGrid0", "CC_FaceGrid1", "CC_FaceGrid2", "CC_FaceGrid0", "CC_FaceGrid2", "CC_FaceGrid1"], ("CC_ArcadeCafe", "CC_ArcadeShop1")),
        (11, ["CC_FaceGrid2", "CC_FaceGrid0", "CC_FaceGrid1", "CC_FaceGrid1", "CC_FaceGrid0", "CC_FaceGrid2"], ("CC_ArcadeShop0", "CC_ArcadeCafe")),
        (8, ["CC_FaceTray0", "CC_FaceTray1", "CC_FaceTray2"], ("CC_ArcadeCafe", "CC_ArcadeLobby")),
        (11, ["CC_FaceTray2", "CC_FaceTray0", "CC_FaceTray1"], ("CC_ArcadeShop1", "CC_ArcadeCafe")),
        (9, ["CC_FaceFin0", "CC_FaceFin0", "CC_FaceGrid1", "CC_FaceFin0"], ("CC_ArcadeLobby", "CC_ArcadeLobby")),
        (12, ["CC_FaceTray1", "CC_FaceGrid1", "CC_FaceTray0", "CC_FaceGrid2"], ("CC_ArcadeCafe", "CC_ArcadeShop0"))]
FRONTS = range(0, 12)
WALK, BARE = (12, 13), (84.3, 6.3, 11.4, 5.4)  # bays of the walk (their lower half); x, z, width, height of bare wall over it
ROW_BAYS, ROW_COURSES = (2, 3, 4, 5), (1, 2, 3)
TALL = (2, 4, 7, 11, 16, 24)


def walls():
    pieces = {}
    put = lambda name, *at: pieces.setdefault(name, []).append([*at, .5, 0, .4])
    for k, (finish, fronts, walk) in enumerate(ROWS):
        y, fin = 60.0 * k, "@%d" % finish
        for b in FRONTS:
            put(fronts[b % len(fronts)] + fin, b * BAY + 3, y, 0, 0, 0, 0, 1, 1, 1)
        for b, name in zip(WALK, walk):
            put(name + fin, b * BAY + 3, y, 0, 0, 0, 0, 1, 1, 1)
            put("DX_Shell" + fin, b * BAY + 3, y + .5, 6, 0, 0, 0, 6, 1, 6)
        put("DX_Shell" + fin, 90, y + .5, 0, 0, 0, 0, 12, 1, 12)
        put("DX_Shell" + fin, 48, y + 7, 0, 0, 0, 0, 96, 1, 12)
    return {"pieces": pieces}


class Sheet:
    def __init__(self, m, seed):
        self.m, self.r = m, random.Random(seed)

    def quad(self, p, x, z, w, h, col=(1, 1, 1)):
        uv = [((x + a * w) / WIDE, 1 - (HIGH - z - b * h) / WIDE) for a, b in ((0, 0), (1, 0), (1, 1), (0, 1))]
        self.m.face(p, SLOT, col, uv)

    def bare(self, p, col=(1, 1, 1)):
        w, h = min(math.dist(p[0], p[1]), BARE[2]), min(math.dist(p[1], p[2]), BARE[3])
        self.quad(p, BARE[0] + self.r.random() * (BARE[2] - w), BARE[1] + self.r.random() * (BARE[3] - h), w, h, col)

    def side(self, a, b, z, courses, walk=False):
        """A side seen from outside with `a` at its left: courses of front, one picture a bay; or the covered walk."""
        n = max(1, round(math.dist(a, b) / BAY))
        at = lambda t: (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
        for i in range(n):
            p, q = at(i / n), at((i + 1) / n)
            if walk:
                self.quad([(*p, z), (*q, z), (*q, z + 6), (*p, z + 6)], self.r.choice(WALK) * BAY, 0, BAY, 6)
                continue
            own = self.r.choice(FRONTS)
            for c in range(courses):
                column = own if self.r.random() < .75 else self.r.choice(FRONTS)
                self.quad([(*p, z + 12 * c), (*q, z + 12 * c), (*q, z + 12 * c + 12), (*p, z + 12 * c + 12)], column * BAY, 0, BAY, 12)

    def flat(self, ring, z, col=(.7, .69, .66)):
        x, y = sum(p[0] for p in ring) / len(ring), sum(p[1] for p in ring) / len(ring)
        for a, b in zip(ring, ring[1:] + ring[:1]):
            u, v = BARE[0] + 1, BARE[1] + 1
            uv = [((u + q[0] % 1) / WIDE, 1 - (HIGH - v - q[1] % 1) / WIDE) for q in (a, b, (x, y))]
            self.m.face([(*a, z), (*b, z), (x, y, z)], SLOT, col, uv)

    def rim(self, ring, z, out=.25, high=1.0, low=.3, col=(1.05, 1.04, 1.0)):
        """Coping round a roof or terrace, a little proud of the wall."""
        x, y = sum(p[0] for p in ring) / len(ring), sum(p[1] for p in ring) / len(ring)
        far = lambda p, o: (p[0] + (p[0] - x) / math.hypot(p[0] - x, p[1] - y) * o, p[1] + (p[1] - y) / math.hypot(p[0] - x, p[1] - y) * o)
        for a, b in zip(ring, ring[1:] + ring[:1]):
            A, B, C, D = far(a, out), far(b, out), far(b, -.15), far(a, -.15)
            self.bare([(*A, z - low), (*B, z - low), (*B, z + high), (*A, z + high)], col)
            self.bare([(*A, z + high), (*B, z + high), (*C, z + high), (*D, z + high)], (1.12, 1.1, 1.05))
            if detail.LOD < 2:
                self.bare([(*C, z), (*D, z), (*D, z + high), (*C, z + high)], (.75, .74, .7))
                self.bare([(*B, z - low), (*A, z - low), (*a, z - low), (*b, z - low)], (.4, .39, .37))

    def block(self, x0, x1, y0, y1, z0, z1, col):
        c = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
        for a, b in zip(c, c[1:] + c[:1]):
            self.bare([(*a, z0), (*b, z0), (*b, z1), (*a, z1)], col)
        self.flat(c, z1, tuple(q * .85 for q in col))

    def green(self, ring, z, count, size=1.0):
        """Shrubs behind a coping: low lumps of dark leaves, their picture the bare wall dyed."""
        for _ in range((count, count // 2, 0, 0)[detail.LOD]):
            k = self.r.randrange(len(ring))
            a, b, t = ring[k], ring[(k + 1) % len(ring)], self.r.random()
            x, y = (a[0] + (b[0] - a[0]) * t) * .95, (a[1] + (b[1] - a[1]) * t) * .95
            wide, high = self.r.uniform(.7, 1.6) * size, self.r.uniform(.8, 2.0) * size
            hue = self.r.choice(((.16, .27, .09), (.12, .2, .08), (.22, .3, .1)))
            n = 5
            low = [(x + wide * math.cos(math.tau * i / n), y + wide * math.sin(math.tau * i / n), z + .3) for i in range(n)]
            mid = [(x + wide * .8 * math.cos(math.tau * (i + .5) / n), y + wide * .8 * math.sin(math.tau * (i + .5) / n), z + .3 + high * self.r.uniform(.5, .8)) for i in range(n)]
            for i in range(n):
                j = (i + 1) % n
                self.bare([low[i], low[j], mid[i], mid[i - 1]], tuple(q * .7 for q in hue))
                self.bare([mid[i - 1], mid[i], (x, y, z + .3 + high), (x, y, z + .3 + high)], hue)


def box_ring(w, d, cut=0.0):
    x, y = w / 2, d / 2
    if cut <= 0:
        return [(-x, -y), (x, -y), (x, y), (-x, y)]
    return [(-x + cut, -y), (x - cut, -y), (x, -y + cut), (x, y - cut), (x - cut, y), (-x + cut, y), (-x, y - cut), (-x, -y + cut)]


def around(s, ring, z, courses, walk=False):
    for a, b in zip(ring, ring[1:] + ring[:1]):
        s.side(a, b, z, courses, walk)


def machines(s, w, z, mast):
    for _ in range(3 if detail.LOD < 3 else 1):
        a, b, h = s.r.uniform(2.4, 5), s.r.uniform(2.4, 5), s.r.uniform(1.8, 3.6)
        x, y = s.r.uniform(-w / 2 + 3, w / 2 - 3), s.r.uniform(-w / 2 + 3, w / 2 - 3)
        s.block(x - a / 2, x + a / 2, y - b / 2, y + b / 2, z, z + h, s.r.choice(((.55, .55, .56), (.8, .78, .74), (.38, .3, .24))))
    if mast:
        s.block(-.35, .35, -.35, .35, z, z + 14, (.5, .5, .52))
        s.block(-.12, .12, -.12, .12, z + 14, z + 27, (.6, .5, .3))


def row(bays, courses, m):
    s = Sheet(m, bays * 10 + courses)
    ring = box_ring(6.0 * bays, 12.0)
    around(s, ring, 0, 1, True)
    around(s, ring, 6, courses)
    top = 6 + 12.0 * courses
    s.flat(ring, top)
    s.rim(ring, top)
    if detail.LOD < 3:
        for x in range(-bays, bays + 1, 2):  # the posts between the bays
            s.block(3.0 * x - .22, 3.0 * x + .22, -6.3, -5.9, 0, top + .9, (1.05, 1.03, 1.0))
    s.green(ring, top, 4 + 2 * bays)
    for _ in range(2):
        x, w = s.r.uniform(-3 * bays + 3, 3 * bays - 3), s.r.uniform(1.4, 2.4)
        s.block(x - w, x + w, -1.5, 2.5, top, top + s.r.uniform(1.6, 3.0), s.r.choice(((.8, .78, .74), (.5, .5, .52))))
    m.hulls = [[c for z in (0, top) for x, y in ring for c in (x, y, z)]]
    return m


def tower(n, m):
    s = Sheet(m, 100 + n)
    foot = box_ring(30, 30)
    around(s, foot, 0, 1, True)
    around(s, foot, 6, 1)
    s.flat(foot, 18)
    s.rim(foot, 18)
    s.green(foot, 18, 26, 1.3)
    z, w, left = 18.0, 24.0, TALL[n]
    while left:
        k = left if left < 8 else round(left * .7)
        ring = box_ring(w, w, 2.4 if n % 2 else 0)
        around(s, ring, z, k)
        if detail.LOD < 3:
            for x, y in ring:
                s.block(x - .35, x + .35, y - .35, y + .35, z, z + 12 * k + 1.2, (1.06, 1.05, 1.02))
        if detail.LOD < 2:
            for c in range(1, k):  # a belt at every third floor
                s.rim(ring, z + 12 * c, .16, .12, .3)
        z += 12 * k
        left -= k
        s.flat(ring, z)
        s.rim(ring, z)
        s.green(ring, z, 10)
        w -= 6
    machines(s, w + 6, z, n > 2)
    m.hulls = [[c for q in (0, h) for x, y in box_ring(v, v) for c in (x, y, q)] for v, h in ((30, 18), (24, z))]
    return m


def round_tower(n, m):
    s = Sheet(m, 200 + n)
    foot = box_ring(30, 30, 4.2)
    around(s, foot, 0, 1, True)
    around(s, foot, 6, 1)
    s.flat(foot, 18)
    s.rim(foot, 18)
    s.green(foot, 18, 30, 1.4)
    turn = lambda rad, k=16: [(rad * math.cos(math.tau * (i + .5) / k - math.pi / 2), rad * math.sin(math.tau * (i + .5) / k - math.pi / 2)) for i in range(k)]
    z, rad, left = 18.0, 13.2, TALL[n]
    while left:
        k = left if left < 6 else round(left * .75)
        ring = turn(rad)
        for c in range(k):
            col = [s.r.choice(FRONTS) for _ in range(4)]
            for i, (a, b) in enumerate(zip(ring, ring[1:] + ring[:1])):  # one bay of the picture goes over one and a bit of the sixteen sides
                s.quad([(*a, z + 12 * c), (*b, z + 12 * c), (*b, z + 12 * c + 12), (*a, z + 12 * c + 12)], col[i % 4] * BAY + .4, 0, 5.2, 12)
        if detail.LOD < 3:
            for c in range(3 * k):  # every floor's shell of earth stands out from the glass
                wide = 1.0 + .35 * math.sin(c * 1.7)
                q = z + 4 * c
                lip, low = turn(rad + wide), turn(rad + .2)
                for i in range(16):
                    j = (i + 1) % 16
                    s.bare([(*low[i], q - .3), (*low[j], q - .3), (*lip[j], q + .35), (*lip[i], q + .35)], (.5, .48, .45))
                    s.bare([(*lip[i], q + .35), (*lip[j], q + .35), (*lip[j], q + 1.05), (*lip[i], q + 1.05)], (1.05, 1.03, .98))
                    if detail.LOD < 2:
                        k2 = s.r.random()
                        s.bare([(*lip[i], q + 1.0), (*lip[j], q + 1.0), (*low[j], q + 1.2 + .7 * k2), (*low[i], q + 1.2 + .5 * k2)], (.14 + .06 * k2, .24 + .05 * k2, .09))
        z += 12 * k
        left -= k
        s.flat(ring, z)
        s.rim(ring, z, .9)
        s.green(ring, z, 14, 1.3)
        rad -= 3.4
    machines(s, 2 * rad, z, n > 2)
    m.hulls = [[c for q in (0, h) for x, y in p for c in (round(x, 2), round(y, 2), q)] for p, h in ((foot, 18), (turn(13.2, 8), z))]
    return m


def pieces(Mesh):
    out = {"CC_FarRow%dx%d" % (b, c): lambda b=b, c=c: row(b, c, Mesh()) for b in ROW_BAYS for c in ROW_COURSES}
    out.update({"CC_FarTower%d" % n: lambda n=n: tower(n, Mesh()) for n in range(len(TALL))})
    out.update({"CC_FarRound%d" % n: lambda n=n: round_tower(n, Mesh()) for n in range(len(TALL))})
    return out


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--walls", required=True)
    json.dump(walls(), open(ap.parse_args().walls, "w"))
