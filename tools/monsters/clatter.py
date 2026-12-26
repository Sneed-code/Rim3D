"""The Clatter (docs/design/monsters.md "Three that aren't flesh"): a table service that was dropped once too often and mended once too
often. No bigger than a dog, all broken plates, cups and jars held together by gold mends. By rules.

  python3 tools/monsters/clatter.py <out.npz>"""
import math
import sys

import numpy as np
from shapely.geometry import Point, Polygon

import pieces as K
from pieces import TAU, V, bend, bone, cord, plate, pot, splinter, turned_piece, unit

R = np.random.default_rng(7)
BLUE, GREEN, CREAM, BROWN = 0.0, 1.0, 2.0, 3.0            # whose cupboard a piece came from (look: china)

# ---- the skeleton first: everything else is put on it ----
HIP, MID, SHO, NECK, SKULL, NOSE = V((0, 0.27, 0.375)), V((0, 0.06, 0.40)), V((0, -0.15, 0.405)), V((0, -0.295, 0.455)), V((0, -0.375, 0.500)), V((0, -0.585, 0.455))
bone("Body", "", MID, V((0, -0.02, 0.40)), 0.062, 0.062)
bone("Chest", "Body", V((0, -0.02, 0.40)), SHO + (0, -0.09, 0.02), 0.095, 0.10)
bone("Hips", "Body", V((0, 0.12, 0.395)), HIP + (0, 0.06, 0), 0.07, 0.085)
bone("Neck1", "Chest", SHO + (0, -0.09, 0.02), (NECK + SKULL) / 2, 0.055, 0.045)
bone("Head", "Neck1", (NECK + SKULL) / 2, NOSE, 0.055, 0.030)
bone("Jaw", "Head", SKULL + (0, 0.010, -0.030), NOSE + (0, 0.010, -0.030), 0.030, 0.018)


def shell(a, b, prof, round_=None, up=(0, 0, 1)):
    """A pot lying from a to b: prof (share, radius), as `pot` wants it."""
    a, b = V(a, float), V(b, float)
    T = K.turn_to(b - a, up)
    s = V([p[0] for p in prof]), V([p[1] for p in prof])
    from scipy.interpolate import PchipInterpolator
    f = PchipInterpolator(*s)

    def spot(u, g):
        r = f(u)
        wx, wy = (1.0, 1.0) if round_ is None else round_
        return a + (b - a) * np.asarray(u)[:, None] + T[:, 0] * (r * np.cos(g) * wx)[:, None] + T[:, 1] * (r * np.sin(g) * wy)[:, None]
    return spot


# ---- the chest: a big jar on its side, mended, two pieces never found ----
pot(shell((0, 0.015, 0.385), (0, -0.265, 0.415), [(0, 0.060), (0.18, 0.098), (0.45, 0.118), (0.75, 0.100), (0.92, 0.066), (1, 0.058)], (0.92, 1.05)), 0.34, 19, "Chest", R, BLUE, gone=(4, 11), wide=0.66)
# its neck ring, and the dark inside: a smaller jar of brown ware, so one never looks through it
pot(shell((0, 0.005, 0.385), (0, -0.23, 0.41), [(0, 0.03), (0.3, 0.076), (0.6, 0.080), (1, 0.03)]), 0.26, 7, "Chest", R, BROWN, gold=False, wide=0.45)
# ---- the waist: three cups, one in the other, so it can bend ----
for i, (y, r, b) in enumerate(((0.150, 0.066, "Hips"), (0.098, 0.063, "Body"), (0.046, 0.066, "Body"))):
    pot(shell((0, y + 0.050, 0.392), (0, y - 0.022, 0.394), [(0, r * 0.70), (0.35, r * 0.93), (0.8, r), (1, r * 1.06)]), 0.080, 5, b, R, (CREAM, GREEN, BLUE)[i], wide=0.40, gone=())
# ---- the hips: a round pot ----
pot(shell((0, 0.150, 0.390), (0, 0.375, 0.365), [(0, 0.056), (0.22, 0.088), (0.5, 0.098), (0.8, 0.076), (1, 0.040)], (0.95, 1.05)), 0.27, 14, "Hips", R, GREEN, gone=(6,), wide=0.55, makes=[GREEN, GREEN, BLUE, GREEN, CREAM])
pot(shell((0, 0.17, 0.390), (0, 0.35, 0.367), [(0, 0.03), (0.4, 0.068), (0.8, 0.05), (1, 0.02)]), 0.2, 5, "Hips", R, BROWN, gold=False, wide=0.36)

# ---- the crest: plates stood on edge from the neck to the root of the tail, each leaning on the next ----
way = bend([NECK + (0, 0.03, 0.035), SHO + (0, 0.0, 0.110), MID + (0, 0.05, 0.075), HIP + (0, 0.02, 0.085), HIP + (0, 0.115, 0.035)], 12)
sizes = [0.058, 0.082, 0.105, 0.118, 0.110, 0.094, 0.078, 0.062, 0.046]
for i, r in enumerate(sizes):
    p = way[int((i + 0.35) / len(sizes) * (len(way) - 1))]
    b = "Neck1" if i == 0 else "Chest" if p[1] < -0.03 else "Body" if p[1] < 0.12 else "Hips"
    name = f"Crest{i}"
    lean = 0.62 + 0.05 * i
    face = unit((0.10 * (-1) ** i, -math.cos(lean), math.sin(lean) * 0.9))
    up = unit((0.06 * R.uniform(-1, 1), math.sin(lean), math.cos(lean)))
    # what is left of the plate: more than half, a wedge or two gone, its break set down into the back
    a0, a1 = R.uniform(-0.50, -0.15), math.pi + R.uniform(0.15, 0.50)
    out = [(math.cos(a) * 1.02, math.sin(a) * 1.02) for a in np.linspace(a0, a1, 24)] + [(-0.30, -0.42), (0.05, -0.62), (0.36, -0.36)]
    keep = Polygon(out).buffer(0)
    if i in (2, 4, 6):                                      # a bite out of the rim
        g = R.uniform(0.7, 2.4)
        keep = K.largest(keep.difference(Polygon([(math.cos(g) * 0.66, math.sin(g) * 0.66), (math.cos(g - 0.22) * 1.2, math.sin(g - 0.22) * 1.2), (math.cos(g + 0.26) * 1.2, math.sin(g + 0.26) * 1.2)])))
    at = p + up * r * 0.42
    bone(name, b, p, at + up * r * 0.8, r * 0.30, r * 0.18)
    plate(at, face, up, r, keep, name, R, (BLUE, CREAM, BLUE, BLUE, GREEN, BLUE, CREAM, BLUE, BLUE)[i], thick=0.0046)
    # mended across, once
    T = K.turn_to(face, up)
    g = R.uniform(0.6, 1.2)
    ends = [(-0.88 * math.cos(g), -0.05), (R.uniform(-0.15, 0.15), 0.20), (0.75 * math.cos(g), 0.62)]
    line = bend([at + T[:, 0] * x * r + T[:, 1] * y * r + T[:, 2] * (0.0030 + 0.16 * r * max(0, (math.hypot(x, y) - 0.52) / 0.48)) for x, y in ends], 7)
    cord("gold", line, [0.0016 + 0.0007 * math.sin(2.3 * t) for t in range(len(line))], name, 5)
# ---- smaller pieces laid like scales over its shoulders and flanks ----
for s in (-1, 1):
    for i in range(17):
        t = i / 16
        y = -0.235 + 0.56 * t + R.uniform(-0.012, 0.012)
        hang = R.uniform(0.25, 1.05) + (0.30 if i % 2 else 0)
        r = R.uniform(0.030, 0.047)
        big = 0.112 if y < 0.0 else 0.072 if y < 0.13 else 0.094
        c = V((s * math.sin(hang) * big, y, 0.398 + math.cos(hang) * big * 1.05))
        face = unit((s * math.sin(hang), -0.36, math.cos(hang)))
        n = R.integers(4, 7)
        g0 = R.uniform(0, TAU)
        keep = Polygon([(math.cos(g0 + TAU * k / n) * R.uniform(0.65, 1.0), math.sin(g0 + TAU * k / n) * R.uniform(0.65, 1.0)) for k in range(n)]).buffer(0)
        plate(c + face * 0.008, face, (0, 1, 0.2), r * 1.15, keep, "Chest" if y < 0.0 else "Body" if y < 0.13 else "Hips", R, R.choice([BLUE, BLUE, CREAM, GREEN, BROWN]), thick=0.0040, deep=0.30)

# ---- the neck: rims of cups in a stack ----
for i, t in enumerate((0.05, 0.45, 0.85)):
    c = (SHO + (0, -0.105, 0.025)) * (1 - t) + ((NECK + SKULL) / 2) * t
    d = unit(SKULL - SHO)
    pot(shell(c + d * -0.020, c + d * 0.030, [(0, 0.030), (0.5, 0.046 - 0.004 * i), (1, 0.052 - 0.004 * i)]), 0.055, 4, "Chest" if i == 0 else "Neck1", R, (CREAM, BLUE, GREEN)[i], wide=0.28, fine=0.006)

# ---- the head: two bowls mouth to mouth, and the break between them is its teeth ----
HX = K.turn_to(NOSE - SKULL)


def skull(side):
    """Half a long bowl: side 1 the upper, -1 the jaw. u from the hinge to the nose, a across from one edge over the top to the other."""
    L = np.linalg.norm(NOSE - SKULL) + 0.045
    at = SKULL - HX[:, 2] * 0.035 + V((0, 0, 0.004 if side > 0 else -0.012))

    def spot(p):
        u, a = np.clip(p[:, 1], 0, 1), p[:, 0] * math.pi / 2
        w = (0.060 * np.sin(np.clip(u * 0.80 + 0.20, 0, 1) * math.pi) ** 0.55 + 0.006) * (1.0 if side > 0 else 0.86)
        h = (0.058 if side > 0 else 0.034) * np.sin(np.clip(u * 0.78 + 0.22, 0, 1) * math.pi) ** 0.62 + 0.002
        return at + HX[:, 2] * (u * L)[:, None] + V((1, 0, 0)) * (np.sin(a) * w)[:, None] * side + HX[:, 1] * (np.cos(a) * h * side)[:, None]
    return spot


def teeth(n, deep, lo=-1.0, hi=1.0):
    """The outline of a half bowl in (across, along), its two long edges broken into teeth."""
    left = [(lo + (deep * R.uniform(0.5, 1.2) if k % 2 else 0.0), t) for k, t in enumerate(np.linspace(0.16, 0.97, n))]
    right = [(hi - (deep * R.uniform(0.5, 1.2) if k % 2 else 0.0), t) for k, t in enumerate(np.linspace(0.97, 0.16, n))]
    return Polygon([(lo * 0.8, 0.0)] + left + [(0, 1.0)] + right + [(hi * 0.8, 0.0)]).buffer(0)


for side, bone_, make, deep in ((1, "Head", BLUE, 0.20), (-1, "Jaw", CREAM, 0.26)):
    spot = skull(side)
    whole = teeth(23, deep)
    # broken in four, and mended
    cuts = [[(-0.42, -0.2), (-0.25, 0.42), (0.10, 0.55), (0.55, 1.2)], [(1.3, 0.30), (0.35, 0.36), (0.0, 0.52)], [(-1.3, 0.62), (-0.55, 0.66), (0.02, 0.54)]][: 3 if side > 0 else 1]
    from shapely.geometry import LineString
    from shapely.ops import unary_union
    seams = unary_union([LineString(bend([(*q, 0) for q in c], 6)[:, :2]) for c in cuts])
    parts = whole.difference(seams.buffer(0.012))
    for q in getattr(parts, "geoms", [parts]):
        # shard() works in metres; this map is in shares, so it goes through a stretch
        k = 0.12
        K.shard(Polygon(np.array(q.exterior.coords) * k), lambda p: spot(p / k), 0.0044, bone_, 0.0055, "china", make, (0, k * 0.55), k * 0.58)  # (so the painted rim runs round over the teeth)
    for g in getattr(seams, "geoms", [seams]):
        c = g.intersection(whole.buffer(0.01))
        for h in getattr(c, "geoms", [c]):
            if h.length > 0.05:
                line = spot(np.array([h.interpolate(t, normalized=True).coords[0] for t in np.linspace(0, 1, 16)]))
                cord("gold", line, 0.0021, bone_, 5)
# teeth that were handles' ends and saucers' rims: a few long ones in front
for s in (-1, 1):
    for y, l in ((0.86, 0.030), (0.70, 0.022), (0.52, 0.017)):
        c = skull(1)(V([(s * 0.90, y)]))[0]
        splinter(c + (0, 0, 0.004), (s * 0.12, -0.25, -1), (0, 1, 0), l, 0.0060, 0.0036, "Head", R, CREAM)
        c = skull(-1)(V([(-s * 0.86, y - 0.08)]))[0]
        splinter(c + (0, 0, -0.004), (s * 0.10, -0.2, 1), (0, 1, 0), l * 0.8, 0.0052, 0.0034, "Jaw", R, BLUE)
# its ears are the handles of two cups that didn't match
for s, make in ((-1, BLUE), (1, GREEN)):
    c = SKULL + V((s * 0.040, 0.004, 0.052))
    up = unit((s * 0.55, 0.45, 1.0))
    line = bend([c, c + up * 0.040 + V((s * 0.016, 0.008, 0)), c + up * 0.066 + V((s * 0.004, 0.034, 0)), c + up * 0.045 + V((-s * 0.004, 0.054, 0)), c + V((s * 0.002, 0.040, -0.004))], 6)
    cord("china", line, np.interp(np.linspace(0, 1, len(line)), (0, 0.5, 1), (0.0085, 0.0062, 0.0075)), "Head", 9, {"edge": 0, "make": make, "back": 0})
# what is inside it shows between the bowls: nothing, and one gold bead where the light gets in
cord("dust", [SKULL + V((0, 0.02, -0.004)), SKULL + V((0, -0.05, -0.004)), SKULL + V((0, -0.12, -0.012))], [0.026, 0.030, 0.016], "Head", 10)

# ---- legs: spindles, spouts and cup feet, stacked ----
SPINDLE = [(0.0, 0.62), (0.04, 0.95), (0.10, 1.0), (0.15, 0.72), (0.24, 0.62), (0.36, 0.92), (0.50, 1.06), (0.62, 0.86), (0.74, 0.55), (0.82, 0.50), (0.88, 0.74), (0.94, 0.78), (1.0, 0.45)]
SPOUT = [(0.0, 0.75), (0.05, 1.05), (0.12, 1.02), (0.20, 0.74), (0.45, 0.60), (0.70, 0.50), (0.84, 0.46), (0.90, 0.66), (0.96, 0.62), (1.0, 0.40)]


def smooth(prof, n=22):
    from scipy.interpolate import PchipInterpolator
    f = PchipInterpolator([p[0] for p in prof], [p[1] for p in prof])
    return [(t, float(f(t))) for t in np.linspace(0, 1, n)]


def leg(name, body, joints, rads, makes):
    a, b, c, foot = (V(q, float) for q in joints)
    bone(f"{name}_Upper", body, a, b, rads[0], rads[1])
    bone(f"{name}_Fore", f"{name}_Upper", b, c, rads[1], rads[2])
    bone(f"{name}_Hand", f"{name}_Fore", c, foot, rads[2], rads[2])
    s = math.copysign(1, a[0])
    turned_piece("china", a + (b - a) * 0.02, b, [(t, r * rads[0]) for t, r in smooth(SPINDLE)], f"{name}_Upper", make=makes[0])
    turned_piece("china", b + (c - b) * 0.03, c, [(t, r * rads[1] * 0.92) for t, r in smooth(SPOUT)], f"{name}_Fore", make=makes[1])
    # a shoulder cap: half a saucer over the top joint, and one over the knee
    out = unit((s, -0.1, 0.45))
    plate(a + out * rads[0] * 1.15, out, (0, 0.3, 1), rads[0] * 1.9, Polygon([(math.cos(g) * 0.98, math.sin(g) * 0.98) for g in np.linspace(-0.6, 3.9, 20)]).buffer(0), f"{name}_Upper", R, makes[2], deep=-0.45, thick=0.0042)
    k = unit(b - (a + c) / 2)
    plate(b + k * rads[1] * 0.95, k, (0, 0, 1), rads[1] * 1.35, Polygon([(math.cos(g) * R.uniform(0.75, 1), math.sin(g) * R.uniform(0.75, 1)) for g in np.linspace(0, TAU, 9)[:-1]]).buffer(0), f"{name}_Fore", R, makes[0], deep=-0.5, thick=0.0038, fine=0.005)
    # gold in every joint, stretched between the two
    for g in range(3):
        o = V((math.cos(g * 2.1), math.sin(g * 2.1), 0)) * rads[1] * 0.42
        cord("gold", bend([b - unit(b - a) * 0.030 + o, b + o * 1.5 + k * 0.004, b + unit(c - b) * 0.030 + o], 4), [0.0030, 0.0024, 0.0020, 0.0018, 0.0018, 0.0020, 0.0022, 0.0026, 0.0030], (f"{name}_Upper", f"{name}_Fore"), 5)
        cord("gold", bend([c - unit(c - b) * 0.024 + o * 0.7, c + o * 1.1, c + unit(foot - c) * 0.020 + o * 0.7], 4), [0.0026, 0.0021, 0.0018, 0.0016, 0.0016, 0.0018, 0.0020, 0.0022, 0.0026], (f"{name}_Fore", f"{name}_Hand"), 5)
        q = V((0, math.cos(g * 2.1 + 0.5), math.sin(g * 2.1 + 0.5))) * rads[0] * 0.6
        cord("gold", bend([a - V((s * 0.045, 0, 0)) + q, a + q * 1.3, a + (b - a) * 0.25 + q * 0.7], 4), 0.0024, (body, f"{name}_Upper"), 5)
    # the foot: an upturned egg cup, and three long splinters to stand on
    turned_piece("china", c, foot + (0, 0, 0.010), [(0, 0.50 * rads[2]), (0.2, 0.95 * rads[2]), (0.5, 1.35 * rads[2]), (0.8, 1.30 * rads[2]), (1.0, 0.6 * rads[2]), (1.0, 0.02 * rads[2])], f"{name}_Hand", make=makes[1], n=16)
    for i, g in enumerate((-0.55, 0.0, 0.55)):
        d = unit((math.sin(g), -math.cos(g), 0))
        k0 = foot + d * rads[2] * 0.95 + V((0, 0, 0.012))
        k1 = k0 + d * 0.028 + V((0, 0, 0.010))
        k2 = k1 + d * 0.034 + V((0, 0, -0.0215))
        bone(f"{name}_F{i}a", f"{name}_Hand", k0, k1, 0.0080, 0.0075)
        bone(f"{name}_F{i}b", f"{name}_F{i}a", k1, k2, 0.0075, 0.0030)
        turned_piece("china", k0 - d * 0.004, k1 + d * 0.002, [(0, 0.004), (0.15, 0.0085), (0.5, 0.0078), (0.85, 0.0088), (1, 0.004)], f"{name}_F{i}a", 10, makes[0])
        splinter(k1 - d * 0.003, k2 - k1, np.cross(d, (0, 0, 1)), 0.044, 0.0095, 0.0050, f"{name}_F{i}b", R, makes[1], -0.10)


for s, n in ((1, "L"), (-1, "R")):
    leg(f"Front{n}", "Chest", [(s * 0.096, -0.175, 0.375), (s * 0.142, -0.095, 0.215), (s * 0.128, -0.190, 0.062), (s * 0.128, -0.205, 0.016)], (0.036, 0.029, 0.021), (BLUE, CREAM, BLUE) if s > 0 else (GREEN, BLUE, CREAM))
    leg(f"Back{n}", "Hips", [(s * 0.082, 0.270, 0.365), (s * 0.140, 0.165, 0.225), (s * 0.122, 0.315, 0.075), (s * 0.122, 0.290, 0.016)], (0.041, 0.030, 0.021), (CREAM, BLUE, BLUE) if s > 0 else (BLUE, GREEN, BLUE))

# ---- the tail: cups in one another, smaller and smaller, and at the end the longest splinter it has ----
TAIL = bend([HIP + (0, 0.085, 0.000), (0, 0.46, 0.395), (0, 0.58, 0.455), (0, 0.69, 0.545), (0, 0.76, 0.655)], 9)
N = 8
for i in range(N):
    a, b = TAIL[int(i / N * (len(TAIL) - 1))], TAIL[int((i + 1) / N * (len(TAIL) - 1))]
    r = 0.040 * (1 - i / N) + 0.013
    name = f"Tail{i}"
    bone(name, f"Tail{i - 1}" if i else "Hips", a, b, r, r * 0.8)
    turned_piece("china", a - (b - a) * 0.12, b + (b - a) * 0.10, [(0, r * 0.30), (0.02, r * 0.55), (0.25, r * 0.88), (0.60, r), (0.92, r * 1.10), (0.97, r * 1.12), (0.965, r * 1.04), (0.6, r * 0.90), (0.3, r * 0.5)], name, 18, (BLUE, CREAM, BLUE, GREEN, BLUE, BROWN, CREAM, BLUE)[i])
    if i:
        cord("gold", bend([TAIL[int(i / N * (len(TAIL) - 1)) - 2], a + (0.004, 0, 0.003), (a + b) / 2], 3), 0.0032, (f"Tail{i - 1}", name), 5)
d = unit(TAIL[-1] - TAIL[-4])
bone("Tail8", "Tail7", TAIL[-1], TAIL[-1] + d * 0.17, 0.014, 0.004)
splinter(TAIL[-1] - d * 0.012, d, (1, 0, 0), 0.185, 0.021, 0.0060, "Tail8", R, BLUE, -0.12)
for s in (-1, 1):
    splinter(TAIL[-1] - d * 0.004 + V((s * 0.006, 0, 0)), d + V((s * 0.55, 0, 0.1)), (1, 0.2, 0), 0.066, 0.011, 0.0045, "Tail8", R, CREAM, -0.10)

K.save(sys.argv[1], ("FrontL", "FrontR", "BackL", "BackR"), head_at=SKULL)
