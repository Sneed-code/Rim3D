"""Broadleaf trees: trunk, buttresses, branches grown toward the light, crowns of scanned sprays."""
import math
import random

import numpy as np

import kit
from kit import UP, Builder, colonise, crown_points, limbs, polar, trunk_path, twigs, unit, v3
from recipes.common import GOLD, recipe, rosette


def proto_twigs(b, atlas, r, tint="", droop=0.4, n=2):
    """Little boughs made of scanned sprays, to be copied over a crown."""
    out = []
    for _ in range(4):
        p = Builder(b.lod.n)
        for j in range(n):
            a = r.uniform(0, 6.28)
            p.leaf(atlas, r.randrange(6), v3(0, 0, 0), unit(polar(a, 0.0) * (0.25 + 0.5 * j) + UP), r.uniform(0.85, 1.1), droop=droop, fold=0.18, rows=3, cols=3, tint=tint,
                   always=True, facing=polar(a + 1.6, 0.5))
        out.append(p)
    return out


# A real leaf's length and how a twig carries it: sheet: (leaf m, twig m, leaves, stalk share, slack). Measured species of each kind.
REAL = {"s_broad": (0.17, 0.62, 13, 0.12, 0.7), "s_broaddead": (0.15, 0.5, 6, 0.12, 1.2), "s_narrow": (0.15, 0.58, 15, 0.08, 0.8), "s_laurel": (0.11, 0.46, 15, 0.1, 0.5),
        "s_mangrove": (0.12, 0.42, 13, 0.12, 0.4), "s_hibiscus": (0.14, 0.52, 11, 0.45, 1.0), "s_kapok": (0.24, 0.62, 10, 0.5, 0.7), "s_feather": (0.30, 0.62, 9, 0.05, 0.8)}


def real_twig(b, sheet, r, tint="", n=None, length=None, stem="bark_willow"):
    """A twig one can put one's nose to: a bent stem with single scanned leaves all round it, 8 triangles each."""
    leaf, L, count, stalk, slack = REAL[sheet]
    L, count = length or L, n or count
    p, d, q, pts = Builder(b.lod.n), unit(v3(r.uniform(-0.3, 0.3), r.uniform(-0.3, 0.3), 1)), v3(0, 0, 0), []
    for _ in range(7):
        pts.append(q.copy())
        q = q + d * L / 6
        d = unit(d + v3(r.uniform(-1, 1), r.uniform(-1, 1), 0) * 0.16)
    p.tube(pts, np.linspace(0.0055, 0.0016, 7), "bark:" + stem, 4)
    whorl = sheet == "s_mangrove"
    turn = r.uniform(0, 6.28)
    for i in range(count):
        f = 0.55 + 0.45 * (i // 4) / max(1, (count - 1) // 4) if whorl else 0.12 + 0.88 * i / (count - 1)
        at = kit.resample(np.array(pts), [f * pts[-1][2]])[0]
        a = turn + i * GOLD
        out = polar(a, 0.15 + 0.9 * f ** 3 + r.uniform(-0.25, 0.25))
        s = leaf * r.uniform(0.7, 1.12) * (1 - 0.35 * f ** 4)
        p.leaf(sheet, 6 + r.randrange(8), at + out * stalk * s * 0.4, out, s, droop=slack * r.uniform(0.5, 1.5), fold=r.uniform(0.1, 0.4), rows=2, cols=3, tint=tint,
               always=True, roll=r.uniform(-0.45, 0.45))
    return p


def buttresses(r, n, reach, height, width=0.11):
    t = r.uniform(0, 6.28)
    return [(t + i * 2 * math.pi / n + r.uniform(-0.25, 0.25), reach * r.uniform(0.65, 1.15), height * r.uniform(0.7, 1.15), width) for i in range(n)]


GROWN = {}  # skeletons, so the four detail levels don't each grow the same tree again


def tree(b, r, h, R, clear, rx, rz, atlas, spray, bark, pads=26, points=1100, per_tip=2, lobes=None, step=None, wobble=0.12, lean=0.02, tint="", flat=0.35, leafy=1.0,
         droop=0.4, up=0.45, r_tip=0.014, limb_bark=None, tropism=0.05, shell=0.5, spread=0.5, extra=None, thick_top=0.5, near=2.0, cards=1.6):
    """
    h total height, R trunk radius above the flare, clear height of the first branches, rx/rz crown radius and half-depth, spray
    twig length, extra (atlas, share, tint) a second kind of twig. near: real twigs of single leaves per branch tip, hung round the
    outside at the nearest detail level; cards: how many flat sprays fill the inside. Returns trunk path, nodes, node radii.
    """
    # A full crown: the numbers in the recipes set its shape, these its density.
    points, pads, per_tip = int(points * 1.6), int(pads * 1.35), int(round((per_tip + 1) * cards * (1.4 if near and atlas in REAL and b.lod.n else 1)))  # flat sprays stand in for the real twigs further off
    step = step or max(0.35, rx * 0.07)
    seed = r.random()
    rt, rc, rl, rf = (random.Random(seed + k) for k in range(4))
    th = max(h - rz * 1.15, clear * 1.12)
    rings = max(10, int(th / 0.9))
    path = trunk_path(rt, th, wobble * min(1, th / rings / 0.6), rings, lean)
    centre = path[-1] * v3(1, 1, 0) + UP * (h - rz)
    key = (seed, h, rx)
    if key not in GROWN:
        pts = crown_points(rc, centre, rx, rz, points, pads, flat, shell)
        s0 = max(0, next(i for i, p in enumerate(path) if p[2] >= clear) - 1)
        GROWN.clear()
        GROWN[key] = (*colonise(rc, list(path[s0:]), pts[pts[:, 2] > clear], step, rx * 3, step * 1.7, tropism=tropism), len(path) - s0)
    nodes, parent, tn = GROWN[key]
    z = np.clip(path[:, 2], 0, 99)
    rad = R * (1 - (1 - thick_top) * (z / th) ** 1.3) * (1 + 0.55 * np.exp(-z / (R * 1.6)))
    full, frad = path, rad
    if lobes:  # more rings where the buttresses are
        zmax = min(max(l[2] for l in lobes) * 1.5, th * 0.9)
        zs = np.concatenate([[path[0, 2]], np.linspace(0, zmax, (14, 8, 5, 3)[b.lod.n]), path[path[:, 2] > zmax + 0.1][:, 2]])
        full, frad = kit.resample(path, zs), np.interp(zs, path[:, 2], rad)
    b.tube(full, frad, "bark:" + bark, 40 if lobes else 18, uv_m=1.6, lobes=lobes, bump=0.045, rnd=rt)
    tips, nr, _ = limbs(b, nodes, parent, r_tip, R * thick_top * 0.92, tn, "bark:" + (limb_bark or bark), rl, segs=11, uv_m=1.4)
    if atlas and leafy > 0:
        use = [t for t in tips if rf.random() < leafy]
        c = centre - UP * rz * 0.7
        twigs(b, rf, nodes, parent, use, c, proto_twigs(b, atlas, rf, tint, droop), spray, per_tip, spread * spray, up=up, puff=0.5, back=6)
        if near and atlas in REAL and b.lod.n == 0:
            real = [real_twig(b, atlas, rf, tint) for _ in range(5)]
            some = [t for t in use for _ in range(int(near) + (rf.random() < near % 1))]
            twigs(b, rf, nodes, parent, some, centre - UP * rz * 0.25, real, 1.0, 1, spread * spray * 1.15, up=0.05, puff=0.3, back=6, wild=1.9)
        if extra:
            twigs(b, rf, nodes, parent, [t for t in use if rf.random() < extra[1]], c, proto_twigs(b, extra[0], rf, extra[2], droop, 1), spray, 3, spread * spray, up=up + 0.2, puff=0.6)
    return path, nodes, nr


def riders(b, r, nodes, nr, count, size):
    """Ferns and rosettes growing on the big limbs of old trees."""
    big = [i for i in range(len(nodes)) if nr[i] > 0.07]
    kinds = [([("sdiffiih2", 1), ("sdiffiih2", 4)], 1.0, 11, 1.0), ([("sfkfacah2", 7), ("sfkfacah2", 8)], 0.7, 12, 0.8), ([("olzl62", 0), ("olzl62", 1)], 0.8, 9, 1.0)]
    for _ in range(count if big else 0):
        straps, s, n, w = r.choice(kinds)
        rosette(b, r, nodes[r.choice(big)] + UP * 0.06, n, straps, size * s, 0, (0.0, 1.3), droop=1.1, fold=0.3, rows=5, width=w, always=False)


def hangers(b, r, nodes, count, length):
    """Lianas that hang from the crown."""
    low = sorted(range(len(nodes)), key=lambda i: nodes[i][2])[: max(3, len(nodes) // 3)]
    for _ in range(count):
        q, a = nodes[r.choice(low)], r.uniform(0, 6.28)
        L = min(q[2] * 0.85, length * r.uniform(0.4, 1.2))
        b.tube([q - UP * L * f + polar(a, 0) * 0.5 * math.sin(f * math.pi) + polar(a + 1.6, 0) * 0.12 * math.sin(f * 11) for f in np.linspace(0, 1, 12)],
               r.uniform(0.012, 0.035), "bark:palm_tree_bark", 6, bump=0.15, rnd=r)


@recipe("Kapok", "young grown old dying dead", 2)
def kapok(b, r, age):
    """The giant over the canopy: pale trunk, plank buttresses, flat wide crown high up."""
    if age == "young":
        tree(b, r, 13, 0.16, 7, 3.4, 2.2, "s_kapok", 1.3, "thzleddu", pads=12, points=420, step=0.45, lobes=buttresses(r, 4, 0.25, 0.8))
        return
    h, R, clear, rx, rz, reach, fin = {"grown": (42, 0.66, 25, 14, 6.4, 3.4, 5.5), "old": (50, 0.75, 27, 18, 7.4, 4.4, 7.5), "dying": (44, 0.7, 25, 13, 5.5, 2.4, 4.2),
                                       "dead": (38, 0.68, 22, 10, 5.5, 2.4, 4.0)}[age]
    alive = age in ("grown", "old")
    out = tree(b, r, h, R, clear, rx, rz, "s_kapok", 1.8, "thzleddu", pads=34, points=1700 if alive else 700, lobes=buttresses(r, 6, reach, fin, 0.075), flat=0.75, step=0.95, wobble=0.10,
               tint="dying" if age == "dying" else "", leafy={"dying": 0.35, "dead": 0}.get(age, 1), per_tip=4, r_tip=0.03, spread=0.7, droop=0.6)
    if alive:
        riders(b, r, out[1], out[2], 26, 0.9)
        hangers(b, r, out[1], 7, 18)


@recipe("CanopyHardwood", "young grown old dying dead", 3)
def hardwood(b, r, age):
    if age == "young":
        tree(b, r, 6.5, 0.055, 2.4, 1.6, 1.9, "s_broad", 0.95, "japanese_camphor_bark", pads=9, points=260, step=0.3)
        return
    h, R, clear, rx, rz = {"grown": (22, 0.32, 8.5, 5.6, 6.0), "old": (28, 0.48, 11, 7.8, 7.4), "dying": (22, 0.36, 10, 5.2, 4.8), "dead": (19, 0.34, 9, 4.6, 5.0)}[age]
    k = r.randrange(3)
    bark = ("japanese_camphor_bark", "bark_brown_02", "bark_platanus")[k]
    out = tree(b, r, h * r.uniform(0.9, 1.05), R, clear, rx * r.uniform(0.9, 1.1), rz, "s_broaddead" if age == "dying" else ("s_broad", "s_narrow", "s_broad")[k], 1.3, bark + "m", pads=24,
               points=1100 if age in ("grown", "old") else 520, lobes=buttresses(r, 5, 0.9, 2.0) if k != 1 else None, leafy={"dying": 0.5, "dead": 0}.get(age, 1), limb_bark=bark, flat=-0.2)
    if age == "old":
        riders(b, r, out[1], out[2], 16, 0.7)
        hangers(b, r, out[1], 5, 9)


@recipe("NarrowIronwood", "young grown old dead", 2)
def ironwood(b, r, age):
    h, R, clear, rx, rz = {"young": (5, 0.04, 1.8, 1.1, 1.7), "grown": (19, 0.22, 8, 3.6, 5.6), "old": (26, 0.34, 11, 4.8, 7.4), "dead": (17, 0.22, 7, 3.0, 5.0)}[age]
    big = h > 9
    tree(b, r, h, R, clear, rx, rz, "s_narrow" if age != "dead" else None, 1.2 if big else 0.75, "bark_brown_02", pads=22 if big else 8, points=900 if big else 220, step=0.32 if big else 0.25, flat=0.0, up=0.7)


@recipe("StranglerFig", "young grown old", 2)
def strangler(b, r, age):
    """Its roots came down round another tree and fused into a cage."""
    h, R, clear, rx, rz, ropes = {"young": (9, 0.12, 4.5, 3.0, 2.4, 6), "grown": (20, 0.42, 8, 7.5, 5.0, 17), "old": (27, 0.62, 10, 11, 6.2, 26)}[age]
    big = h > 10
    path, nodes, nr = tree(b, r, h, R * 0.62, clear, rx, rz, "s_laurel", 1.05 if big else 0.8, "tfhjaeju", pads=30 if big else 10, points=1500 if big else 300, flat=0.5, thick_top=0.9, step=0.5)
    for i in range(ropes):
        a, tw, top = i * GOLD, r.uniform(-0.9, 0.9), clear * r.uniform(0.75, 1.1)
        pts, rad = [], []
        for j in range(14):
            f = j / 13
            z = top * (1 - f) - 0.15 * f
            c = np.array([np.interp(z, path[:, 2], path[:, k]) for k in (0, 1)])
            out = R * (0.66 + 0.45 * f ** 3 + 0.10 * math.sin(j * 1.7 + i) + max(0.0, f - 0.8) * 4.5)
            aa = a + tw * f + 0.16 * math.sin(j * 1.1 + i * 2)
            pts.append(v3(c[0] + math.cos(aa) * out, c[1] + math.sin(aa) * out, z))
            rad.append(R * r.uniform(0.17, 0.21) * (0.7 + 0.6 * f))
        b.tube(pts, rad, "bark:tfhjaeju", 8, uv_m=1.2, bump=0.08, rnd=r)
    if big:  # free-hanging roots, some already pillars
        for i in range(12 if age == "grown" else 26):
            q, down, part = nodes[r.randrange(len(nodes) // 6, len(nodes) // 2)], r.random() < 0.45, r.uniform(0.2, 0.6)
            if np.linalg.norm(q[:2]) < R * 2.5:
                continue
            L = q[2] + 0.2 if down else q[2] * part
            b.tube([q - UP * L * f + v3(math.sin(f * 9 + i), math.cos(f * 7 + i), 0) * 0.07 for f in np.linspace(0, 1, 9)], np.linspace(0.05, 0.075, 9) if down else np.linspace(0.02, 0.006, 9),
                   "bark:tfhjaeju", 7, bump=0.1, rnd=r)
        riders(b, r, nodes, nr, 14, 0.7)


@recipe("RainTree", "young grown old dead", 2)
def rain_tree(b, r, age):
    """Umbrella crown wider than the tree is tall, feathery leaves."""
    h, R, clear, rx, rz = {"young": (5, 0.06, 1.8, 2.0, 1.2), "grown": (15, 0.42, 4.0, 10, 3.6), "old": (19, 0.65, 4.5, 14, 4.4), "dead": (13, 0.42, 4, 8, 3.6)}[age]
    big = h > 9
    out = tree(b, r, h, R, clear, rx, rz, "s_feather" if age != "dead" else None, 1.5 if big else 0.9, "bark_brown_02", pads=36 if big else 10, points=1500 if big else 260, flat=0.9, wobble=0.18, per_tip=3,
               step=0.6 if big else 0.3, shell=0.65, droop=0.6, limb_bark="bark_brown_02m" if big else None)
    if age == "old":
        riders(b, r, out[1], out[2], 40, 0.6)


@recipe("FlameTree", "young grown old", 2)
def flame_tree(b, r, age):
    h, R, clear, rx, rz = {"young": (4, 0.05, 1.4, 1.7, 1.0), "grown": (10, 0.24, 3.0, 6.0, 2.6), "old": (12.5, 0.34, 3.4, 7.8, 3.0)}[age]
    big = h > 6
    tree(b, r, h, R, clear, rx, rz, "s_feather", 1.2 if big else 0.8, "bark_platanus", pads=26 if big else 9, points=900 if big else 220, flat=0.85, wobble=0.2, step=0.45 if big else 0.28,
         extra=("s_blossom", 0.8, "orange") if big else None)


@recipe("Breadfruit", "young grown old", 2)
def breadfruit(b, r, age):
    h, R, clear, rx, rz = {"young": (3.5, 0.04, 1.2, 1.1, 1.0), "grown": (12, 0.24, 4, 4.3, 3.6), "old": (16, 0.34, 5.5, 5.8, 4.4)}[age]
    big = h > 6
    tree(b, r, h, R, clear, rx, rz, "s_fig", 1.05 if big else 0.75, "bark_platanus", pads=28 if big else 9, points=1100 if big else 230, step=0.45 if big else 0.3)


@recipe("SeaHibiscus", "young grown old dying", 2)
def sea_hibiscus(b, r, age):
    """Leans and sprawls along beaches and creeks."""
    h, R, clear, rx, rz = {"young": (2.2, 0.03, 0.6, 1.0, 0.8), "grown": (6.5, 0.14, 1.2, 4.2, 3.0), "old": (8.5, 0.22, 1.4, 6.0, 3.8), "dying": (6, 0.15, 1.5, 3.8, 2.4)}[age]
    big, sick = h > 3, age == "dying"
    tree(b, r, h, R, clear, rx, rz, "s_hibiscus", 0.95 if big else 0.6, "bark_willow", pads=18 if big else 7, points=650 if big else 150, wobble=0.3, lean=0.35, step=0.35 if big else 0.2,
         tint="dying" if sick else "", leafy=0.6 if sick else 1)


@recipe("Cecropia", "young grown old dead", 2)
def cecropia(b, r, age):
    """First tree into every gap: ringed pale poles, candelabra arms, huge hands of leaves at the ends only."""
    h, R, arms = {"young": (3.0, 0.035, 0), "grown": (12, 0.13, 7), "old": (17, 0.18, 12), "dead": (11, 0.12, 6)}[age]
    path = trunk_path(r, h * (0.8 if arms else 1), 0.05, 14, lean=0.03)
    b.tube(path, np.linspace(R, R * 0.5, 14), "bark:fever_tree_bark", 14, bump=0.02, rnd=r)
    ends = [(path[-1], UP)]
    for i in range(8 if arms else 0):  # small stilt roots
        a = i * GOLD
        b.tube([v3(0, 0, 0.75) + polar(a, 0) * R * 0.7, polar(a, 0) * 0.35 + UP * 0.45, polar(a, 0) * 0.55 - UP * 0.1], (0.035, 0.03, 0.028), "bark:fever_tree_bark", 6)
    for i in range(arms):
        a = i * GOLD
        d, p, pts, L = polar(a, 0.25), path[min(13, 7 + i // 2 if arms > 7 else 8 + i)].copy(), [], h * 0.24 * r.uniform(0.7, 1.1)
        for _ in range(8):
            pts.append(p.copy())
            p = p + d * L / 7
            d = unit(d + UP * 0.16)
        b.tube(pts, np.linspace(R * 0.42, R * 0.24, 8), "bark:fever_tree_bark", 9)
        ends.append((pts[-1], d))
        if arms > 7:
            e = unit(d + polar(a + 1.5, 0) * 0.9)
            side = [pts[4] + e * L * 0.5 * f + UP * 0.25 * L * f * f for f in np.linspace(0, 1, 6)]
            b.tube(side, np.linspace(R * 0.28, R * 0.18, 6), "bark:fever_tree_bark", 7)
            ends.append((side[-1], UP))
    for q, d in ends if age != "dead" else []:
        for i in range(11):
            f = i / 10
            b.leaf("s_cecropia", r.randrange(6), q, unit(polar(i * GOLD, -0.1 + 1.25 * f) + d * 0.3), 1.0 * (1 - 0.35 * f) * (0.85 if age == "young" else 1), droop=0.9, fold=0.1, rows=6,
                   roll=r.uniform(-0.3, 0.3), tint="dying" if f < 0.12 else "", always=b.lod.n < 2)


@recipe("Mangrove", "young grown old dying dead", 3)
def mangrove(b, r, age):
    h, R, rx, rz, roots = {"young": (1.6, 0.025, 0.6, 0.5, 4), "grown": (7, 0.11, 2.9, 3.0, 15), "old": (10.5, 0.17, 4.4, 4.4, 26), "dying": (7, 0.12, 2.5, 2.0, 15), "dead": (6, 0.11, 2.2, 1.9, 14)}[age]
    big, lift, sub = h > 3, h * 0.17, Builder(b.lod.n)
    trunk = tree(sub, r, h - lift, R, (h - lift) * 0.3, rx, rz, "s_mangrove" if age != "dead" else None, 0.85 if big else 0.5, "bark_willow", pads=16 if big else 5, points=560 if big else 90, wobble=0.16,
                 step=0.28 if big else 0.16, tint="dying" if age == "dying" else "", leafy=0.5 if age == "dying" else 1)[0]
    b.stamp(sub, [kit.matrix(v3(0, 0, lift), UP, 0, 1.0)])
    foot = trunk[0] + UP * lift  # the trunk hangs on its stilts and ends in a point among them
    b.tube([foot + UP * 0.02, foot - UP * lift * 0.06, foot - UP * lift * 0.12], (R * 1.5, R * 1.0, R * 0.15), "bark:bark_willow", 14)
    for i in range(roots):  # stilts spring from the trunk, arch over and down into the mud, some forking
        a, z = i * GOLD + r.uniform(-0.2, 0.2), lift + r.uniform(-0.05, 0.28) * h * 0.6
        low = i < roots // 2  # half of them start right at the trunk's foot, thick, so it melts into its stilts
        if low:
            z = lift - 0.3 * min(1, lift) * r.uniform(0.2, 1.0)
        reach = r.uniform(0.5, 1.25) * z * 0.95 + 0.1
        c = v3(*(np.interp(max(0, z - lift), trunk[:, 2], trunk[:, k]) for k in (0, 1)), 0)
        pts = [c * (1 - t) + polar(a, 0) * reach * t ** 0.75 + UP * (z * (1 - t ** 2.1) + 0.12 * z * math.sin(math.pi * t) - 0.18 * t ** 6) for t in np.linspace(0, 1, 11)]
        rr = max(0.008, R * (r.uniform(0.42, 0.62) if low else r.uniform(0.22, 0.38)))
        b.tube(pts, np.linspace(rr * 1.15, rr * 0.85, 11), "bark:bark_willowm" if i % 3 else "bark:bark_willow", 8, bump=0.06, rnd=r)
        if big and r.random() < 0.5:
            q, e = pts[5], polar(a + r.choice((-0.8, 0.8)), 0)
            b.tube([q * v3(1, 1, 1 - t ** 2) + e * reach * 0.45 * t - UP * 0.15 * t for t in np.linspace(0, 1, 7)], rr * 0.7, "bark:bark_willow", 6)
    for _ in range(60 if age == "old" else 0):  # breathing pegs in the mud round it
        q = polar(r.uniform(0, 6.28), 0) * r.uniform(0.4, 2.6)
        b.tube([q - UP * 0.05, q + UP * r.uniform(0.08, 0.22)], (0.009, 0.004), "bark:bark_willow", 4)


@recipe("CloudLaurel", "young grown old dying dead", 3)
def cloud_laurel(b, r, age):
    """Mossy and wind-bent, for the cloud forest and the tree line."""
    h, R, clear, rx, rz = {"young": (2.2, 0.035, 0.7, 0.8, 0.7), "grown": (7.5, 0.17, 1.6, 3.2, 3.0), "old": (9.5, 0.28, 1.8, 4.6, 3.8), "dying": (7, 0.18, 2, 3, 2.0), "dead": (6, 0.17, 1.8, 2.6, 1.9)}[age]
    big, sick = h > 3, age == "dying"
    _, nodes, nr = tree(b, r, h, R, clear, rx, rz, "s_laurel" if age != "dead" else None, 0.85 if big else 0.5, "bark_willowm", pads=18 if big else 6, points=620 if big else 120, wobble=0.42, lean=0.25,
                        step=0.3 if big else 0.17, flat=0.6, tint="dying" if sick else "", leafy=0.5 if sick else 1, tropism=-0.02)
    if big:
        for _ in range(90 if age == "dead" else 60):  # beards of lichen under the branches
            b.leaf("shkckqo", r.choice((15, 22, 30, 35, 43)), nodes[r.randrange(len(nodes))], polar(r.uniform(0, 6.28), -1.2), r.uniform(0.3, 0.7), droop=0.2, rows=3, tint="lichen",
                   facing=polar(r.uniform(0, 6.28), 0))
        riders(b, r, nodes, nr, 18, 0.35)


def leaf_whips(b, r, path, first, every, sheet, tint, size=1.0, up=0.25, protos=None):
    """Real twigs all the way up a thin stem, longest in the middle."""
    protos = protos or [real_twig(b, sheet, r, tint) for _ in range(4)]
    top, z, i, ms = path[-1][2], first, r.randrange(9), [[] for _ in protos]
    while z < top:
        f = (z - first) / max(top - first, 0.01)
        at, a = kit.resample(np.asarray(path), [z])[0], i * GOLD + r.uniform(-0.4, 0.4)
        s = size * (0.65 + 0.55 * math.sin(math.pi * min(1, 0.2 + 0.8 * f))) * r.uniform(0.75, 1.2)
        ms[i % len(protos)].append(kit.matrix(at, polar(a, up + 0.7 * f + r.uniform(-0.25, 0.25)), r.uniform(0, 6.28), s * b.lod.grow))
        z += every * r.uniform(0.6, 1.4)
        i += 1
    for p, m in zip(protos, ms):
        b.stamp(p, [x for x in m if b.kept()])


@recipe("UnderstoreySapling", "young grown old dying", 3)
def sapling(b, r, age):
    """Young trees waiting for a gap: a whippy stem in leaf from knee height up, never a bare pole."""
    h, R = {"young": (1.1, 0.008), "grown": (3.2, 0.018), "old": (5.0, 0.03), "dying": (3.0, 0.018)}[age]
    sheet, tint = ("s_broaddead", "") if age == "dying" else (r.choice(("s_broad", "s_narrow", "s_laurel", "s_broad")), "")
    path = trunk_path(r, h, 0.035 + 0.02 * h, 12, lean=0.12, z0=-0.1)
    b.tube(path, np.linspace(R, 0.004, 12), "bark:japanese_camphor_bark", 9, bump=0.05, rnd=r)
    protos = [real_twig(b, sheet, r, tint) for _ in range(4)]
    leaf_whips(b, r, path, h * 0.16 if h < 2 else 0.5, 0.055 + 0.012 * h, sheet, tint, 0.55 + 0.08 * h, protos=protos)
    for i in range({"young": 0, "grown": 5, "old": 10}.get(age, 3)):  # side branches, each a small whip of its own
        z = h * r.uniform(0.3, 0.85)
        at, d, L = kit.resample(path, [z])[0], polar(i * GOLD + r.uniform(-0.4, 0.4), r.uniform(0.35, 0.75)), h * r.uniform(0.16, 0.30) * (1.25 - z / h)
        arm = np.array([at + d * L * f + UP * 0.18 * L * f * f for f in np.linspace(0, 1, 7)])
        b.tube(arm, np.linspace(R * 0.4, 0.0025, 7), "bark:japanese_camphor_bark", 6)
        leaf_whips(b, r, arm, arm[0][2] + 0.25 * (arm[-1][2] - arm[0][2]), (arm[-1][2] - arm[0][2]) / (5 + 5 * L), sheet, tint, 0.62, up=0.35, protos=protos)
