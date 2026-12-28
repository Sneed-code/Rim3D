"""The Old Growth (docs/design/old-growth.md): the biggest tree in the wood, and it is not rooted. A solid trunk that splits into two legs, buttress roots like
the skirts of a coat, a bole that has healed over something with a face. Not the Widow Fig: that one is hollow, a net, and hangs.
  python3 tools/monsters/old_growth.py <out.npz> [step]"""
import math
import random
import sys

import numpy as np

import pieces as K
from sculpt import V, ball, begin, bend, bone, chain, cone, cut, mark, on_skin, save, sheet, unit

import more_j4 as detail
R = random.Random(31)
TAU = 2 * math.pi
STEP = float(sys.argv[2]) if len(sys.argv) > 2 else 0.017
begin((-2.5, -2.3, -0.06), (2.5, 2.2, 6.1), STEP)
MID = bend([(0, 0.05, 1.7), (0.03, 0.08, 2.5), (-0.03, 0.02, 3.3), (0.0, -0.12, 4.0), (0.04, -0.16, 4.5)], 8)
at = lambda z: V([np.interp(z, MID[:, 2], MID[:, 0]), np.interp(z, MID[:, 2], MID[:, 1]), z])

# ---- trunk ----
chain(MID, np.interp(MID[:, 2], (1.7, 2.3, 3.0, 3.6, 4.1, 4.5), (0.50, 0.47, 0.50, 0.62, 0.56, 0.36)), 0.12)
for i in range(15):                                                          # flutes: every one goes up into a bough and down into a leg
    a, r = TAU * i / 15 + R.uniform(-0.12, 0.12), R.uniform(0.10, 0.17)
    tw = R.uniform(-0.5, 0.5)
    line = []
    for z in np.linspace(1.5, 4.45, 14):
        g = a + tw * (z - 1.5) / 3
        w = float(np.interp(z, (1.5, 2.3, 3.0, 3.6, 4.1, 4.5), (0.50, 0.42, 0.45, 0.58, 0.53, 0.33)))
        line.append(at(z) + V((math.cos(g) * w * 1.08, math.sin(g) * w * 0.92, 0)))
    chain(line, [r * (1 + 0.18 * math.sin(j * 1.3 + i)) for j in range(14)], 0.045)
bone("Body", "", at(1.75), at(2.45), 0.55, 0.50, 0.14), bone("Trunk1", "Body", at(2.45), at(3.25), 0.50, 0.58, 0.16), bone("Trunk2", "Trunk1", at(3.25), at(4.05), 0.62, 0.55, 0.16), bone("Crown", "Trunk2", at(4.05), at(4.6), 0.5, 0.3, 0.12)

# ---- what looks out of it: no face, only where one would be. Two knots that rotted out, not level, and a frost crack that runs down between them and opens ----
def hollow(c, r, tilt, out):
    """A knot hole: the wood has rolled over its edge in three healed rings and stopped."""
    c, o = V(c), unit(out)
    x = unit(np.cross((0, 0, 1), o))
    y = np.cross(o, x)
    for q, (w, lift) in enumerate(((1.75, -0.05), (1.40, 0.0), (1.10, 0.03))):
        loop = [c + x * math.cos(t) * r[0] * w + y * (math.sin(t) * r[1] * w + math.cos(t) * tilt * r[0]) + o * (lift + 0.022 * math.sin(3 * t + q)) for t in np.linspace(0, TAU, 17)]
        chain(loop, [0.036 + 0.010 * math.sin(2 * a + q) for a in range(17)], 0.03)
    for d in (0.05, -0.08, -0.20):
        ball(c + o * d, (r[0] * 0.92, 0.12, r[1] * 0.92), 0.02, op=cut)
        mark("hollow", c + o * d, max(r) * 1.05)


hollow((0.235, -0.60, 3.86), (0.088, 0.066), 0.30, (0.30, -1, 0.05)), hollow((-0.215, -0.61, 3.70), (0.066, 0.094), -0.22, (-0.32, -1, 0.0))
for a, b, c, r in (((0.52, -0.42, 4.14), (0.26, -0.70, 4.02), (0.03, -0.72, 3.84), 0.085), ((-0.50, -0.45, 3.98), (-0.24, -0.70, 3.90), (-0.02, -0.72, 3.76), 0.075)):      # boughs' roots come down over them
    chain(bend([a, b, c, V(c) + (0.02, 0.02, -0.35)], 6), np.linspace(r, r * 0.55, 19), 0.05)
M = bend([(0.05, -0.70, 3.62), (-0.03, -0.70, 3.42), (0.07, -0.68, 3.22), (-0.05, -0.64, 3.00), (0.03, -0.60, 2.74), (-0.02, -0.56, 2.50)], 7)
W_ = np.interp(np.linspace(0, 1, len(M)), (0, 0.18, 0.42, 0.62, 0.85, 1), (0.006, 0.060, 0.150, 0.125, 0.045, 0.006))
for s in (1, -1):                                                           # its lips: bark standing off the wood
    chain(M + np.outer(W_ + 0.045, (s, 0, 0)) + V((0, 0.03, 0)), 0.052 + 0.012 * np.sin(np.arange(len(M)) * 1.3), 0.03)
for d in (0.0, 0.10, 0.20):
    for i in range(len(M) - 1):
        cone(M[i] + V((0, d, 0)), M[i + 1] + V((0, d, 0)), W_[i], W_[i + 1], 0.012, op=cut)
for i in range(3, len(M) - 2, 3):
    mark("hollow", M[i] + V((0, 0.12, 0)), W_[i] + 0.10)
for i in range(6, len(M) - 5, 2):                                           # long splinters from both sides, some still across
    s = 1 if i % 4 else -1
    long = W_[i] * (1.9 if i % 3 == 0 else R.uniform(0.8, 1.3))
    cone(M[i] + V((s * (W_[i] + 0.02), 0.05, 0.05)), M[i] + V((s * (W_[i] - long), 0.03, -0.10 * R.random() - 0.03)), 0.026, 0.008, 0.008)
bone("Jaw", "Trunk2", (0, -0.28, 3.22), (0, -0.62, 3.05), 0.10, 0.10, 0.05)


def root(a, b, ra, rb, seed, wob=0.05, k=0.04, n=12):
    r = random.Random(seed)
    a, b = V(a, float), V(b, float)
    L = np.linalg.norm(b - a)
    line = [a + (b - a) * t + V((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1, 1))) * wob * L * math.sin(math.pi * t) for t in np.linspace(0, 1, n // 2)]
    line = bend(line, 4)
    chain(line, [(ra + (rb - ra) * i / (len(line) - 1)) * (1 + 0.15 * math.sin(i * 1.1 + seed)) for i in range(len(line))], k)
    return line


# ---- legs: the trunk split up the middle, each half stands on its own roots ----
for s, n in ((1, "L"), (-1, "R")):
    a, b, c = V((s * 0.34, 0.06, 1.72)), V((s * 0.56, -0.16, 0.98)), V((s * 0.62, 0.05, 0.32))
    chain(bend([at(2.1) + (s * 0.12, 0, 0), a, b, c], 6), np.interp(np.linspace(0, 1, 19), (0, 0.33, 0.66, 1), (0.36, 0.37, 0.30, 0.29)), 0.10)
    for i in range(9):
        g = TAU * i / 9 + s
        o = V((math.cos(g), math.sin(g), 0))
        root(at(2.2) + V((s * 0.15, 0, 0)) + o * 0.34, b + o * 0.25, 0.10, 0.085, 100 + i + 10 * s, 0.05)
        root(b + o * 0.25, c + o * 0.27 + V((0, 0, -0.12)), 0.085, 0.10, 130 + i + 10 * s, 0.05)
    ball(b + V((0, -0.16, 0.03)), (0.20, 0.15, 0.20), 0.06)                      # a burl for a knee
    bone(f"{n}_Upper", "Body", a, b, 0.38, 0.32, 0.12), bone(f"{n}_Fore", f"{n}_Upper", b, c, 0.32, 0.30, 0.10), bone(f"{n}_Hand", f"{n}_Fore", c, c + V((s * 0.02, -0.14, -0.17)), 0.30, 0.28, 0.07)
    for g, top, far in ((-0.30, 1.25, 0.95), (0.55 * s + 0.0, 1.0, 0.9), (2.3 * s, 0.95, 0.85), (3.4 * s, 0.75, 0.7)):      # buttresses: thin walls of wood
        o = V((math.sin(g), -math.cos(g), 0))
        rows = []
        for t in np.linspace(0, 1, 9):
            edge = c * V((1, 1, 0)) + o * (0.24 + (far - 0.24) * t ** 1.5) + V((0, 0, 0.055 + top * (1 - t) ** 2.0))
            foot = V((edge[0], edge[1], 0.03))
            rows.append([foot, (foot + edge) / 2 + V((-o[1], o[0], 0)) * 0.02 * math.sin(5 * t + g), edge])
        sheet(V(rows), 0.042, 0.05)
        chain([q[2] for q in rows], np.linspace(0.060, 0.050, 9), 0.03)
    for i, g in enumerate((-0.95, -0.35, 0.25, 0.85, 2.4, 3.6)):                 # toes: roots that let go of the ground a moment ago
        d = V((math.sin(g), -math.cos(g), 0))
        p = c * V((1, 1, 0)) + d * 0.26 + V((0, 0, 0.12))
        m, e = p + d * 0.30 + V((0, 0, -0.05)), p + d * R.uniform(0.62, 0.80) + V((0, 0, -0.095))
        line = bend([p, m, e], 8)
        side = V((-d[1], d[0], 0))
        line += np.outer(np.sin(np.linspace(0, 5, len(line)) + i), side) * 0.035
        chain(line, np.linspace(0.105, 0.028, len(line)), 0.04)
        for q in (7, 11):
            chain(bend([line[q], line[q] + d * 0.14 + side * 0.12 * (1 if q == 7 else -1), line[q] + d * 0.30 + side * 0.17 * (1 if q == 7 else -1) - V((0, 0, line[q][2] - 0.03))], 4), np.linspace(0.045, 0.015, 9), 0.025)
        bone(f"{n}_F{i}a", f"{n}_Hand", p, m, 0.10, 0.075, 0.05), bone(f"{n}_F{i}b", f"{n}_F{i}a", m, e, 0.075, 0.03, 0.04)

# ---- arms: two boughs, the left one stripped by lightning ----
for s, n in ((1, "ArmL"), (-1, "ArmR")):
    a, b, c = V((s * 0.62, -0.06, 4.02)), V((s * 1.34, 0.02, 3.30)), V((s * 1.42, -0.62, 2.35))
    J = bend([at(3.95) + (s * 0.15, 0, 0), a, b, c], 7)
    chain(J, np.interp(np.linspace(0, 1, len(J)), (0, 0.33, 0.66, 1), (0.30, 0.27, 0.20, 0.17)), 0.09)
    detail.arm(J,n)
    for i in range(5):
        g = TAU * i / 5
        o = V((0.3 * math.cos(g), math.sin(g), math.cos(g)))
        root(a + o * 0.19, b + o * 0.14, 0.075, 0.065, 160 + i + 7 * s, 0.06), root(b + o * 0.14, c + V((math.cos(g), math.sin(g), 0)) * 0.12, 0.065, 0.055, 180 + i + 7 * s, 0.06)
    ball(b + V((s * 0.06, 0.08, 0.05)), (0.23, 0.21, 0.22), 0.07)
    bone(f"{n}_Upper", "Trunk2", a, b, 0.28, 0.22, 0.10), bone(f"{n}_Fore", f"{n}_Upper", b, c, 0.22, 0.18, 0.09), bone(f"{n}_Hand", f"{n}_Fore", c, c + V((0, -0.10, -0.20)), 0.18, 0.16, 0.06)
    for i, (x, y, l) in enumerate(((-0.15, -0.10, 1.0), (-0.05, -0.17, 1.15), (0.07, -0.16, 1.1), (0.17, -0.07, 0.95), (-s * 0.02, 0.15, 0.8))):
        p = c + V((x * 0.7, y * 0.7, -0.10))
        m, e = c + V((x * 1.9, y * 2.0 - 0.02, -0.46 * l)), c + V((x * 1.75, y * 1.9 - 0.09, -0.98 * l))
        line = bend([p, m, e], 8) + V([(0.018 * math.sin(j * 1.4 + i), 0.018 * math.cos(j * 1.7 + i), 0) for j in range(17)])
        detail.digit(line,n,i)
        chain(line, np.linspace(0.072, 0.019, 17), 0.03)
        ball(m, (0.066,) * 3, 0.02)
        for q in (5, 11, 13):
            d = unit(V((R.uniform(-1, 1), R.uniform(-1, 1), -0.4)))
            chain(bend([line[q], line[q] + d * 0.10, line[q] + d * 0.17 + V((0, 0, -0.10))], 3), np.linspace(0.024, 0.010, 7), 0.014)
        bone(f"{n}_F{i}a", f"{n}_Hand", p, m, 0.07, 0.055, 0.035), bone(f"{n}_F{i}b", f"{n}_F{i}a", m, e, 0.055, 0.02, 0.03)
    if s > 0:                                                                # where the bolt ran down it
        for t in np.linspace(0.15, 0.95, 12):
            p = J[int(t * (len(J) - 1))]
            mark("torn", p + V((0.10, -0.16, 0.06)), 0.11)
for _ in range(16):                                                          # burls and healed-over branch stubs
    a, z = R.uniform(0, TAU), R.uniform(2.0, 4.2)
    p = on_skin(at(z), (math.cos(a), math.sin(a), 0), 0.95, -0.02, True)
    if p is not None and not (abs(p[0]) < 0.5 and p[1] < -0.4 and z > 3.1):
        r = R.uniform(0.05, 0.13)
        ball(p, (r, r, r * 1.2), 0.04)
        if r > 0.09:
            ball(p + V((math.cos(a), math.sin(a), 0)) * r * 0.8, (r * 0.45,) * 3, 0.03, op=cut)
            mark("hollow", p + V((math.cos(a), math.sin(a), 0)) * r * 0.8, r * 0.5)

# ---- crown ----
ENDS = []
for i, (deg, up, long) in enumerate(((-150, 0.62, 1.55), (-60, 0.80, 1.15), (-15, 0.50, 1.70), (35, 0.85, 1.35), (85, 0.60, 1.55), (135, 0.90, 1.35), (180, 0.48, 1.70), (-105, 1.35, 0.95), (60, 1.6, 0.85))):
    a = math.radians(deg)
    o = V((math.cos(a), math.sin(a), 0))
    b = at(4.35) + o * 0.20
    m = b + o * long * 0.45 + V((0, 0, long * up * 0.42))
    e = b + o * long + V((0, 0, long * up * 0.90))
    e[2] = min(e[2], 5.80)
    side = V((-o[1], o[0], 0))
    line = bend([b, b + (m - b) * 0.5 + side * 0.10, m, m + (e - m) * 0.5 - side * 0.13 + V((0, 0, 0.06)), e], 5)
    chain(line, np.linspace(0.155, 0.032, len(line)) * [1 + 0.12 * math.sin(1.7 * q + i) for q in range(len(line))], 0.05)
    bone(f"Bough{i}a", "Crown", b, m, 0.15, 0.09, 0.08), bone(f"Bough{i}b", f"Bough{i}a", m, e, 0.09, 0.035, 0.06)
    for j in range(8, len(line)):
        for _ in range(3):
            g = R.uniform(0, TAU)
            d = unit(line[min(j + 1, len(line) - 1)] - line[j - 1] + V((math.cos(g), math.sin(g), R.uniform(-0.1, 0.9))) * 0.14)
            l = R.uniform(0.30, 0.70)
            t = np.clip(bend([line[j], line[j] + d * l * 0.5 + V((0, 0, 0.05)), line[j] + d * l], 4), (-2.4, -2.2, 0), (2.4, 2.1, 6.0))
            chain(t, np.linspace(0.028, 0.017, len(t)), 0.018)
            ENDS += [(q, d, f"Bough{i}{'a' if j <= 9 else 'b'}") for q in t[2:]]
detail.split_lip(M,W_)
def bark(P, N, m):
    """Ridges that run with the wood, broken across, deepest on the trunk and gone on the twigs and in the hollows."""
    from stones import noise3
    thick = np.clip((np.hypot(P[:, 0], P[:, 1]) < 0.95) * 1.0 + 0.85 * (P[:, 2] < 4.4), 0, 1) * np.clip((4.9 - P[:, 2]) / 0.8, 0.12, 1) * np.clip(P[:, 2] / 0.25, 0.25, 1)
    # Keep full relief above the wrist, easing off where the branches are thinner than a furrow.
    fingers = np.clip((np.abs(P[:,0])-.93)*8, 0, 1)*np.clip((2.53-P[:,2])*2.4,0,1)
    thick *= (1-.83*fingers)*np.clip((5.05-P[:,2])*1.5,.45,1)
    warp = 0.35 * noise3(P * 1.6, 3, 2)
    q = P * V((1, 1, 0.22))
    a = 1 - np.abs(noise3(q * 5.5 + warp[:, None] * 0.5, 7, 2)) * 1.6
    b = 1 - np.abs(noise3(q * 12 + warp[:, None], 8, 2)) * 1.6
    across = np.clip(noise3(P * V((3, 3, 7)), 9, 2) - 0.35, 0, 1)
    out = -0.050 * np.clip(a, 0, 1) ** 2 - 0.020 * np.clip(b, 0, 1) ** 2 - 0.02 * across
    keep = thick * (1 - np.clip(m["hollow"] * 1.2, 0, 1)) * (1 - 0.8 * m["torn"])
    return out * keep, {"deepbark": np.clip(a, 0, 1) ** 2 * keep}


save(sys.argv[1], ("hollow", "torn"), legs=("L", "R"), blur=0.5, head_at=V((0, -0.6, 3.6)), fine=bark, splits=0)

# ---- what grows on it ----
import tree_dress  # noqa: E402
tree_dress.dress(sys.argv[1], ENDS, R, at, on_skin)
