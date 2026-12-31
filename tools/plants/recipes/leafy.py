"""Big soft leaves, climbers on trunks, epiphytes, cane plants, shrubs."""
import math

import numpy as np

import kit
from kit import UP, polar, trunk_path, unit, v3
from recipes.common import GOLD, recipe, rosette

BANANA = [("pgend2", k) for k in (1, 2, 3, 4, 5)] + [("pgfhf2", k) for k in range(6)]


def banana_stem(b, r, x, y, h, age, leaves, L):
    lean = polar(r.uniform(0, 6.28), 0) * r.uniform(0.02, 0.14) * h
    path = [v3(x, y, -0.15) + lean * f * f + UP * h * f for f in np.linspace(0, 1, 9)]
    R = 0.06 + 0.036 * h
    stem = ("sdzxfgmh2", 9) if age != "dead" else ("sdvdbbuh2", 3)
    b.tube(path, np.linspace(R, R * 0.55, 9), "leaf:" + stem[0] + (":dead" if age == "dead" else ""), 12, piece=stem, bump=0.05, rnd=r)
    top, turn = path[-1], r.uniform(0, 6.28)
    for i in range(leaves):
        f = i / max(1, leaves - 1)  # 0 lowest and oldest, 1 the newest, still upright
        d = polar(turn + i * GOLD, 0.6 + 0.8 * f + r.uniform(-0.1, 0.1))
        dry = age == "dead" or (age == "dying" and f < 0.7) or (age == "old" and f < 0.2)
        if dry:
            d = polar(turn + i * GOLD, r.uniform(-0.6, 0.15))
        b.leaf(*r.choice(BANANA), top - UP * 0.06 * (1 - f) * h, d, L * r.uniform(0.8, 1.08) * (0.85 + 0.2 * math.sin(f * 3)),
               droop=1.5 if dry else r.uniform(0.9, 1.6), fold=1.1 if dry else 0.22, rows=11, petiole=0.16 * L, pet_r=0.018,
               tint="dead" if dry else "yellow" if age == "dying" else "", wave=0.05, roll=r.uniform(-0.25, 0.25), width=0.6 if dry else 1.0, always=True, sag=0.3)


@recipe("Banana", "young grown old dying dead", 2)
def banana(b, r, age):
    if age == "young":
        return banana_stem(b, r, 0, 0, 0.7, age, 6, 1.15)
    for i in range({"grown": 2, "old": 4}.get(age, 1)):
        a, d = r.uniform(0, 6.28), 0 if i == 0 else r.uniform(0.35, 0.8)
        big = 1 if i == 0 else r.uniform(0.35, 0.8)
        banana_stem(b, r, d * math.cos(a), d * math.sin(a), 2.5 * big, age if i == 0 else "grown", 9 if big > 0.6 else 6, 2.7 * (0.45 + 0.55 * big))


@recipe("TravellersPalm", "young grown old", 1)
def travellers(b, r, age):
    h, n, L = {"young": (0.0, 9, 1.4), "grown": (2.2, 17, 2.1), "old": (5.0, 21, 2.2)}[age]
    if h:
        b.tube(trunk_path(r, h, 0.01, 10), np.linspace(0.19, 0.16, 10), "bark:palm_bark", 14, bump=0.03, rnd=r)
    for i in range(n):  # a flat fan, like a peacock's tail
        a = (i / (n - 1) - 0.5) * 2.75
        d = unit(v3(math.sin(a), r.uniform(-0.05, 0.05), math.cos(a) + 0.12))
        b.leaf(*r.choice(BANANA), v3(math.sin(a) * 0.16, r.uniform(-0.03, 0.03), h - 0.1 + 0.25 * math.cos(a)), d, L * r.uniform(0.9, 1.1),
               droop=0.5, fold=0.25, rows=9, petiole=L * 0.85, pet_r=0.026, facing=v3(0, 1, 0.15), roll=r.uniform(-0.2, 0.2),
               tint="dying" if abs(a) > 1.2 and r.random() < 0.5 else "", wave=0.05, always=True, sag=0.1)


EAR = [("qfxjl2", 0), ("qfxkd2", 0), ("qgjjk2", 0), ("qfxkv2", 1), ("qfxjl2", 0)]
EAR_DEAD = [("qffkh2", k) for k in range(3)] + [("qgohr2", k) for k in range(3)]


@recipe("GiantElephantEar", "young grown old dying dead", 2)
def elephant_ear(b, r, age):
    n, L, p, h = {"young": (5, 0.45, 0.4, 0), "grown": (10, 1.15, 1.0, 0.25), "old": (13, 1.4, 1.3, 0.75), "dying": (7, 0.9, 0.8, 0.4), "dead": (6, 0.75, 0.55, 0.35)}[age]
    if h:
        b.tube(trunk_path(r, h, 0.02, 6, z0=-0.1), np.linspace(0.085, 0.06, 6), "bark:palm_bark", 10, bump=0.08, rnd=r)
    rosette(b, r, v3(0, 0, h), n, EAR, L, p, (0.75, 1.35), droop=0.9, fold=0.12, dry=EAR_DEAD if age == "dead" else [("qgkgb2", 0)],
            dry_share={"old": 0.25, "dying": 0.6, "dead": 1.1}.get(age, 0), pet_r=0.022, rows=7, tint="young" if age == "young" else "", wave=0.05, sag=0.35)


PHILO = [("qirh02", 0), ("qirhd2", 0), ("qirht2", 0), ("qirhx2", 0)]


@recipe("TreePhilodendron", "young grown old dying", 2)
def philodendron(b, r, age):
    n, L, p, h = {"young": (6, 0.35, 0.3, 0), "grown": (15, 0.75, 0.75, 0.3), "old": (20, 0.8, 0.85, 1.1), "dying": (9, 0.65, 0.55, 0.6)}[age]
    top = v3(0, 0, 0)
    if h:
        path = trunk_path(r, h, 0.05, 7, lean=0.25, z0=-0.1)
        b.tube(path, np.linspace(0.06, 0.055, 7), "bark:palm_tree_bark", 10, bump=0.1, rnd=r)
        for _ in range(int(5 * h) + 2):  # roots reaching down from the stem
            q, o = path[r.randrange(2, 7)], polar(r.uniform(0, 6.28), 0)
            b.tube([q, q + o * 0.12 - UP * 0.04, (q + o * 0.22) * v3(1, 1, 0.3), (q + o * 0.28) * v3(1, 1, 0) - UP * 0.05], 0.007, "bark:palm_tree_bark", 5)
        top = path[-1]
    rosette(b, r, top, n, PHILO, L, p, (0.05, 1.3), droop=0.9, dry=[("qgokg2", 0), ("qiblk2", 0)], dry_share={"old": 0.12, "dying": 0.6}.get(age, 0))


MONS = [("qfahg2", 0), ("qfahc2", 0), ("pf5gzrs2", 0), ("ojll32", 0), ("ojll32", 1), ("qfahg2", 0)]
MONS_DEAD = [("qijj72", 1), ("qijj72", 2), ("qijkn2", 0)]


@recipe("Monstera", "young grown old dying", 2)
def monstera(b, r, age):
    n, L, p, k = {"young": (6, 0.24, 0.25, 1), "grown": (13, 0.5, 0.55, 2), "old": (22, 0.62, 0.75, 3), "dying": (9, 0.45, 0.4, 1)}[age]
    for i in range(k):
        a, d = r.uniform(0, 6.28), 0 if i == 0 else r.uniform(0.25, 0.55)
        rosette(b, r, v3(d * math.cos(a), d * math.sin(a), 0), max(4, n // k), MONS, L, p, (0.25, 1.25), droop=0.9, dry=MONS_DEAD,
                dry_share={"old": 0.1, "dying": 0.6}.get(age, 0), rows=7, pet_r=0.01)


def climber(b, r, height, pieces, L, stem_r, spread, pet, dry, dry_share, hug=0.32):
    """A vine up a trunk: the host's round wall touches the origin and curves away behind it (radius hug); leaves face +Y."""
    x, z, step, path = 0.0, -0.05, L * 0.42, []
    while z < height:
        x += r.uniform(-1, 1) * spread * 0.18 - x * 0.1
        path.append(v3(x, -hug + math.sqrt(hug * hug - min(x * x, hug * hug * 0.9)) + stem_r, z))
        z += step
    b.tube(path, np.linspace(stem_r, stem_r * 0.5, len(path)), "bark:bark_brown_02", 6, bump=0.08, rnd=r)
    for i, q in enumerate(path[1:]):
        f = i / len(path)
        for s in (-1, 1, -1, 1, 0):
            if r.random() > 0.8:
                continue
            out = unit(v3(s * r.uniform(0.3, 1.5) + q[0] * 2, r.uniform(0.4, 1.1), r.uniform(-0.3, 1.0)))
            b.leaf(*r.choice(dry if r.random() < dry_share else pieces), q, out, L * r.uniform(0.7, 1.15) * (1 - 0.45 * f), droop=r.uniform(0.7, 1.4), fold=0.15,
                   petiole=pet * r.uniform(0.5, 1.5), pet_r=0.006, facing=v3(0, 1, 0.7), rows=6, wave=0.03, always=b.lod.n < 2, roll=r.uniform(-0.3, 0.3))


@recipe("ClimbingMonstera", "young grown old", 2, "TrunkSide")
def climb_monstera(b, r, age):
    h, L = {"young": (1.4, 0.24), "grown": (3.4, 0.46), "old": (6.5, 0.58)}[age]
    climber(b, r, h, MONS, L, 0.018, 0.3, L * 0.7, MONS_DEAD, 0.05)


@recipe("ClimbingPothos", "young grown old", 2, "TrunkSide")
def climb_pothos(b, r, age):
    h, L = {"young": (1.2, 0.13), "grown": (3.0, 0.24), "old": (6.0, 0.36)}[age]
    climber(b, r, h, [("pcobfcih2", k) for k in (0, 7, 10, 19)], L, 0.012, 0.4, L * 0.45, [("pcobfcih2", 4), ("pcobfcih2", 9)], 0.05)


@recipe("ClimbingArum", "grown old", 2, "TrunkSide")
def climb_arum(b, r, age):
    h, L = {"grown": (2.6, 0.30), "old": (5.0, 0.42)}[age]
    climber(b, r, h, [("qfxkv2", 1), ("qfxjl2", 0), ("qirhd2", 0)], L, 0.014, 0.3, L * 0.6, [("qgkgb2", 0)], 0.07)


# ---------------------------------------------------------------- epiphytes

@recipe("BirdsNestFern", "young grown old dying", 2, "TrunkSide")
def nest_fern(b, r, age):
    n, L = {"young": (10, 0.3), "grown": (24, 0.8), "old": (34, 1.15), "dying": (20, 0.8)}[age]
    if age != "young":
        for i in range(9):  # the brown nest under it
            b.leaf("sdigdazh2", r.choice((2, 4)), v3(0, 0, 0.02), polar(i * GOLD, r.uniform(-0.9, 0.0)), L * 0.5, droop=0.8, fold=0.4, rows=4, tint="dead")
    rosette(b, r, v3(0, 0, 0), n, [("sdiffiih2", k) for k in (0, 1, 4, 5, 1, 4)], L, 0, (0.35, 1.35), droop=0.9, fold=0.35, size_new=0.5, wave=0.10, rows=9,
            dry=[("sdigdazh2", k) for k in (1, 2, 3)] + [("sdiffiih2", 3)], dry_share={"old": 0.15, "dying": 0.6}.get(age, 0), always=b.lod.n < 2)


@recipe("Bromeliad", "young grown old dying", 3, "TrunkSide")
def bromeliad(b, r, age):
    n, L = {"young": (12, 0.18), "grown": (24, 0.42), "old": (32, 0.52), "dying": (22, 0.42)}[age]
    straps = r.choice([[("sfkfacah2", k) for k in (0, 6, 7, 8, 14, 16, 17, 18)], [("sdiffiih2", 1), ("sdiffiih2", 4)], [("selns", k) for k in (16, 17, 18, 19, 21, 24)]])
    turn = r.uniform(0, 6.28)
    rosette(b, r, v3(0, 0, 0), n, straps, L, 0, (0.15, 1.2), droop=1.5, fold=0.55, size_new=0.55, width=0.62, turn=turn, rows=7, always=b.lod.n < 2,
            dry=straps, dry_share=0.6 if age == "dying" else 0.0, dry_tint="dead", tint="young" if age == "young" else "", wave=0)
    if age in ("grown", "old"):  # the flower spike's bright bracts
        col = r.choice(("red", "orange", "red", "pink"))
        for i in range(9):
            b.leaf(*r.choice(straps), v3(0, 0, L * (0.08 + 0.035 * i)), polar(turn + i * GOLD, 0.6 + 0.08 * i), L * (0.42 - 0.02 * i), droop=0.6, fold=0.5,
                   width=0.7, rows=4, tint=col, always=b.lod.n < 3)


PETALS = [("ojqwebph2", k) for k in (0, 2, 4, 6, 8, 12, 13, 16)]


@recipe("OrchidClump", "young grown old", 3, "TrunkSide")
def orchid(b, r, age):
    n, L, sprays = {"young": (6, 0.14, 0), "grown": (12, 0.24, 2), "old": (20, 0.28, 4)}[age]
    rosette(b, r, v3(0, 0, 0), n, [("selns", k) for k in (17, 18, 20, 21, 24)], L, 0, (0.1, 1.2), droop=0.8, fold=0.4, rows=5, wave=0)
    for _ in range(7):  # roots that grip the bark
        a = r.uniform(0, 6.28)
        b.tube([v3(0, 0, 0.01), polar(a, -0.2) * 0.1, polar(a + 0.4, -0.5) * 0.2, polar(a + 0.5, -0.9) * r.uniform(0.25, 0.45)], (0.005, 0.005, 0.004, 0.002), "bark:fever_tree_bark", 5)
    col = r.choice(("", "", "orange", "pink"))
    for _ in range(sprays):  # an arching spray of flowers
        d, p, path = polar(r.uniform(0, 6.28), 1.1), v3(0, 0, 0.02), []
        for _ in range(9):
            path.append(p.copy())
            p = p + d * 0.06
            d = unit(d - UP * 0.17 + d * v3(0.1, 0.1, 0))
        b.tube(path, np.linspace(0.004, 0.0015, 9), "leaf:sdzxfgmh2", 5, piece=("sdzxfgmh2", 9))
        for i in range(3, 9):
            f = unit(polar(r.uniform(0, 6.28), 0.1) + v3(0, 0, -0.3))
            u = unit(np.cross(f, UP))
            w = np.cross(u, f)
            for k in range(5):
                a = k * 2 * math.pi / 5 + 0.3
                b.leaf(*r.choice(PETALS), path[i] + f * 0.012, u * math.cos(a) + w * math.sin(a) + f * 0.25, 0.034, droop=0.2, fold=0.1, rows=2, facing=f, tint=col)


# ---------------------------------------------------------------- canes, bamboo, reeds, shrubs

@recipe("Pandanus", "young grown old dead", 2)
def pandanus(b, r, age):
    """Screw pine: prop roots, forked trunk, whorls of long sword leaves."""
    heads, h = {"young": (1, 0.4), "grown": (4, 3.0), "old": (8, 4.8), "dead": (4, 3.0)}[age]
    straps = [("sdzxfgmh2", k) for k in (11, 12, 13, 3, 4)] + [("sdjcqfh2", 14)]
    tips = [v3(0, 0, 0.1)]
    if h > 1:
        fork, tips = h * 0.45, []
        tr = trunk_path(r, fork, 0.03, 7)
        b.tube(tr, np.linspace(0.10, 0.085, 7), "bark:palm_bark", 11, bump=0.04, rnd=r)
        for i in range(14 if age == "old" else 9):
            a, z = i * GOLD, r.uniform(0.25, 0.75) * fork
            o = r.uniform(0.35, 0.8) * z + 0.12
            b.tube([v3(0, 0, z) + polar(a, 0) * 0.05, v3(0, 0, z * 0.85) + polar(a, 0) * o * 0.5, v3(0, 0, z * 0.45) + polar(a, 0) * o * 0.85, polar(a, 0) * o - UP * 0.15],
                   (0.03, 0.028, 0.026, 0.024), "bark:palm_bark", 7)
        for i in range(heads):
            p, d, pts = tr[-1].copy(), polar(i * 2 * math.pi / heads + r.uniform(-0.3, 0.3), r.uniform(0.35, 0.8)), []
            L = (h - fork) * r.uniform(0.75, 1.1)
            for _ in range(7):
                pts.append(p.copy())
                p = p + d * L / 5
                d = unit(d + UP * 0.22)
            b.tube(pts, np.linspace(0.07, 0.05, 7), "bark:palm_bark", 9, bump=0.04, rnd=r)
            tips.append(pts[-1])
    gone = age == "dead"
    for t in tips:
        rosette(b, r, t, 26, straps, 1.25 if h > 1 else 0.9, 0, (-1.3, 0.1) if gone else (-0.4, 1.4), droop=1.3, fold=0.6, rows=7, wave=0, size_new=0.6, width=0.9,
                tint="dead" if gone else "", dry=straps, dry_share=0.2 if age == "old" else 0, dry_tint="dead", always=b.lod.n < 1)


@recipe("DragonLily", "young grown old", 2)
def cordyline(b, r, age):
    """Cane stems with tufts of broad leaves, green or wine red."""
    n, h = {"young": (1, 0.4), "grown": (4, 1.6), "old": (7, 2.9)}[age]
    red = r.random() < 0.4
    for i in range(n):
        a, d = r.uniform(0, 6.28), 0.0 if i == 0 else r.uniform(0.05, 0.25)
        hh = h * r.uniform(0.5, 1.0)
        path = trunk_path(r, hh, 0.02, 7, lean=0.2) + polar(a, 0) * d
        b.tube(path, 0.018 + 0.004 * hh, "bark:fever_tree_bark", 8, bump=0.05, rnd=r)
        rosette(b, r, path[-1], 32, [("selns", k) for k in (16, 17, 18, 19, 20, 21, 24)], 0.6, 0, (-0.3, 1.4), droop=1.1, fold=0.35, rows=6,
                dry=[("selns", k) for k in (2, 3, 5)], dry_share=0.12, tint="red" if red else "", wave=0, always=b.lod.n < 1)


def culm(b, r, foot, h, R, lean_a, arch, state, twig, leafy=1.0):
    seg = 0.34 if h > 6 else 0.22
    n = int(h / seg)
    d, p, pts, rad = polar(lean_a, 1.45), np.asarray(foot, float), [], []
    for i in range(n + 1):
        f = i / n
        pts.append(p.copy())
        rad.append(R * (1 - 0.8 * f ** 1.4))
        p = p + d * seg
        d = unit(d + (polar(lean_a, 0) - UP * 0.55) * arch * f * f * 3 / n)
    path, rr = pts, rad
    if b.lod.n == 0:  # joints: a raised and pinched ring at every knot, close up only
        path, rr = [], []
        for i in range(n):
            t = unit(pts[i + 1] - pts[i])
            path += [pts[i], pts[i] + t * 0.012, pts[i] + t * 0.03]
            rr += [rad[i] * 1.13, rad[i] * 0.93, rad[i]]
        path.append(pts[-1])
        rr.append(rad[-1])
    b.tube(path, rr, "leaf:sdzxfgmh2" + (":" + state if state else ""), 9, piece=("sdzxfgmh2", 9))
    for i in range(int(n * 0.28), n + 1):
        f = i / n
        for k in range(1 if f < 0.5 else 2):
            if r.random() > leafy:
                continue
            a = i * 2.6 + k * 3.1 + r.uniform(-0.4, 0.4)
            b.leaf("s_bamboo", r.randrange(6), pts[i], polar(a, r.uniform(0.0, 0.8)), twig * r.uniform(0.7, 1.2) * (1.15 - 0.35 * f), droop=r.uniform(0.8, 1.6),
                   fold=0.15, rows=4, tint=state, roll=r.uniform(-0.5, 0.5))


def bamboo(b, r, age, h, R, n, spread, base_tint, arch):
    if age == "young":
        h, n = h * 0.4, max(3, n // 3)
    if age == "old":
        n = int(n * 1.5)
    for i in range(n):
        a = i * GOLD
        d = spread * math.sqrt((i + 0.3) / n) * r.uniform(0.8, 1.2)
        dry = age == "dead" or (age == "old" and r.random() < 0.2) or (age == "dying" and r.random() < 0.6)
        culm(b, r, polar(a, 0) * d - UP * 0.1, h * r.uniform(0.65, 1.05), R * r.uniform(0.75, 1.1), a + r.uniform(-0.5, 0.5), arch * r.uniform(0.5, 1.5),
             "dead" if dry else base_tint, h * 0.08 + 0.45, 0.25 if dry else 1.0)


@recipe("GiantBamboo", "young grown old dying dead", 2)
def giant_bamboo(b, r, age):
    bamboo(b, r, age, 11.5, 0.042, 28, 1.1, "", 0.75)


@recipe("GoldenBamboo", "young grown old", 1)
def golden_bamboo(b, r, age):
    bamboo(b, r, age, 7.5, 0.026, 28, 0.8, "yellow", 0.7)


@recipe("ThicketBamboo", "young grown old dead", 2)
def thicket(b, r, age):
    bamboo(b, r, age, 3.2, 0.012, 26, 0.7, "", 0.9)


@recipe("TallReed", "young grown old dying dead", 2)
def reed(b, r, age):
    n, h = {"young": (9, 1.2), "grown": (18, 2.8), "old": (26, 3.6), "dying": (20, 2.9), "dead": (16, 2.4)}[age]
    good, dry = [("sdzxfgmh2", k) for k in (0, 1, 3, 4, 11, 12, 13)], [("sd0bdifh2", k) for k in range(5)] + [("sd0bddrh2", k) for k in range(3)]
    for i in range(n):
        a = i * GOLD
        foot = polar(a, 0) * 0.55 * math.sqrt((i + 0.5) / n) - UP * 0.05
        gone = age == "dead" or (age == "dying" and r.random() < 0.6) or (age == "old" and r.random() < 0.2)
        d, hh = unit(polar(a, 1.4) + v3(r.uniform(-1, 1), r.uniform(-1, 1), 0) * 0.08), h * r.uniform(0.6, 1.05)
        path = [foot + d * hh * f + polar(a, 0) * 0.10 * hh * f * f for f in np.linspace(0, 1, 7)]
        b.tube(path, np.linspace(0.011, 0.004, 7), "leaf:sdzxfgmh2" + (":dead" if gone else ""), 5, piece=("sdzxfgmh2", 9))
        m = 5 if gone else 9
        for j in range(m):
            f = 0.15 + 0.85 * j / (m - 1)
            b.leaf(*r.choice(dry if gone else good), path[int(f * 6)], polar(a + (j % 2) * math.pi + r.uniform(-0.6, 0.6), 0.95 + 0.3 * f), hh * 0.24 * r.uniform(0.8, 1.2),
                   droop=2.0 if gone else 1.4, fold=0.4, rows=5, width=1.2)


def twiggy(b, r, atlas, n, h, stem, arch, size, tint, droop, low=2, near=2):
    """Many stems from one foot, clothed in scanned sprays inside and real twigs of single leaves outside. low: the first joint in leaf."""
    from recipes.trees import REAL, proto_twigs, real_twig
    protos = proto_twigs(b, atlas, r, tint, droop, 2 if atlas not in REAL else 1)
    real = [real_twig(b, atlas, r, tint) for _ in range(5)] if atlas in REAL and b.lod.n == 0 else []
    copies, close = [[] for _ in protos], [[] for _ in real]
    for i in range(n):
        a = i * GOLD
        d, p, pts = polar(a, r.uniform(0.7, 1.35) if not arch else 1.2), v3(0, 0, -0.05), []
        reach = h * r.uniform(0.85, 1.15) * (1.25 if arch else 1)
        for j in range(9):
            pts.append(p.copy())
            p = p + d * reach / 8
            d = unit(d + polar(a, 0) * 0.13 - UP * 0.024 * j) if arch else unit(d + v3(r.uniform(-1, 1), r.uniform(-1, 1), 0.4) * 0.16)
        b.tube(pts, np.linspace(stem, 0.004, 9), "bark:bark_willow", 6)
        for j in range(low, 9):
            for _ in range(2):
                to, turn, s, k = unit(polar(r.uniform(0, 6.28), 0.4) + d * 0.7), r.uniform(0, 6.28), size * r.uniform(0.7, 1.2), r.randrange(len(protos))
                if b.kept():
                    copies[k].append(kit.matrix(pts[j], to, turn, s * b.lod.grow))
            for _ in range(near):
                to, turn, s, k = unit(polar(r.uniform(0, 6.28), r.uniform(-0.1, 0.7)) + d * 0.35), r.uniform(0, 6.28), min(1.0, 0.45 + 0.3 * h) * r.uniform(0.75, 1.2), r.randrange(5)
                if real:
                    close[k].append(kit.matrix(pts[j], to, turn, s))
    for p, m in [*zip(protos, copies), *zip(real, close)]:
        b.stamp(p, m, (v3(0, 0, h * 0.2), 0.3))


@recipe("ShrubRoundleaf", "young grown old dying", 2)
def shrub(b, r, age):
    n, h = {"young": (3, 0.5), "grown": (8, 1.5), "old": (12, 2.4), "dying": (7, 1.4)}[age]
    twiggy(b, r, r.choice(("s_laurel", "s_hibiscus")), n, h, 0.007 + 0.006 * h, False, 0.4 + 0.2 * h, "dying" if age == "dying" else "", 0.5, low=1)


@recipe("Bougainvillea", "young grown old", 2)
def bougainvillea(b, r, age):
    n, h = {"young": (4, 0.7), "grown": (10, 2.0), "old": (16, 3.0)}[age]
    twiggy(b, r, "s_blossom", n, h, 0.02, True, 0.3 + 0.1 * h, "", 0.9)


@recipe("AngelBegonia", "young grown old dying", 2)
def begonia(b, r, age):
    """Bamboo-like canes with spotted wing leaves held out on both sides."""
    n, h = {"young": (3, 0.3), "grown": (6, 0.75), "old": (9, 1.15), "dying": (5, 0.7)}[age]
    wings = [("ubxlafeja", k) for k in (34, 39, 37, 40, 33, 39)]
    for i in range(n):
        a = i * GOLD
        d, hh, c = polar(a, r.uniform(1.15, 1.45)), h * r.uniform(0.65, 1.05), r.choice((30, 31))
        path = [polar(a, 0) * 0.05 + d * hh * f + polar(a, 0) * 0.18 * hh * f * f - UP * 0.03 for f in np.linspace(0, 1, 8)]
        b.tube(path, np.linspace(0.008, 0.004, 8), "leaf:ubxlafeja", 6, piece=("ubxlafeja", c))
        for j in range(2, 8):
            for s in (-1, 1):
                if r.random() < 0.8:
                    b.leaf(*r.choice(wings), path[j], polar(a + s * r.uniform(0.6, 1.6), 0.3), 0.19 * r.uniform(0.75, 1.15), droop=0.7, fold=0.12, rows=5, petiole=0.05, pet_r=0.003,
                           tint="dying" if age == "dying" and r.random() < 0.6 else "", always=b.lod.n < 1, sag=0.6)
