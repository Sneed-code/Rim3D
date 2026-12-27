"""The mimic (docs/design/dungeon-monsters.md): shut, it is a chest or a crate and nothing else. Open, its rims are splinters that turn into teeth,
its lining is a mouth, and four legs that lay folded under its floor stand it up. Its shell is real boards and iron; only what is inside is flesh.

  python3 tools/monsters/mimic.py <chest|crate> <out.npz> [step] [--rough] [--game]"""
import math
import random
import sys

import numpy as np
from scipy import ndimage

import sculpt
from sculpt import V, ball, begin, bend, bone, chain, cone, cut, frame, hard, limb, mark, save, tooth, turned, unit

KIND, OUT = sys.argv[1:3]
R = random.Random(12)
Q = np.random.RandomState(12)
GAME = "--game" in sys.argv
LX, LY = 0.62, 0.36                                                       # half its width and depth
RISE = 0.40                                                               # its legs hold it so far off the ground
Z0, Z1 = RISE, RISE + 0.46                                                # floor and rim of the box
OPEN = math.radians(62)
begin((-1.25, -1.20, -0.02), (1.25, 0.95, 1.85), float(sys.argv[3]) if len(sys.argv) > 3 and sys.argv[3][0] != "-" else 0.006)
HINGE = V((0, LY + 0.01, Z1))
UV, NN = {}, {}


def lift(p, a=OPEN):
    """The lid turned open about its hinge."""
    p = np.asarray(p, float) - HINGE
    c, s = math.cos(a), math.sin(a)
    return np.stack([p[..., 0], p[..., 1] * c + p[..., 2] * s, -p[..., 1] * s + p[..., 2] * c], -1) + HINGE


def lift_dir(p):
    return lift(np.asarray(p, float) + HINGE) - HINGE


def solid(kind, c, axes, half, r, bone_, warp=0.0, seg=(14, 3, 2), taper=None, ends=0.0):
    """A rounded bar or board with its own normals and its own place on the scan (metres along the grain, across). `axes`: columns along, across, out."""
    c, axes, half = V(c, float), np.asarray(axes, float), V(half, float)
    ph = Q.uniform(0, 6.3, 6)
    hand = np.linalg.det(axes)
    off = Q.uniform(0, 5, 2)
    pts, faces, uv, nn, tag = [], [], [], [], []
    for ax in range(3):
        for s in (-1, 1):
            i, j = [(1, 2), (0, 2), (0, 1)][ax]
            a = np.r_[-1, np.linspace(-1, 1, seg[i] + 1) * (1 - r / half[i] * 0.999), 1]
            b = np.r_[-1, np.linspace(-1, 1, seg[j] + 1) * (1 - r / half[j] * 0.999), 1]
            A, B = np.meshgrid(a, b, indexing="ij")
            q = np.zeros((*A.shape, 3))
            q[..., i], q[..., j], q[..., ax] = A * half[i], B * half[j], s * half[ax]
            core = np.clip(q, -(half - r), half - r)
            d = q - core
            d /= np.maximum(np.linalg.norm(d, axis=-1, keepdims=True), 1e-9)
            p = core + d * r
            if ends:                                                      # sawn and split ends, never square
                e = np.clip((np.abs(p[..., 0]) / half[0] - 0.90) / 0.10, 0, 1)
                p[..., 0] -= np.sign(p[..., 0]) * e * ends * (0.5 + 0.5 * np.sin(p[..., 1] * 160 + ph[4]))
            if taper is not None:
                p[..., 1] *= 1 + taper * p[..., 0] / half[0]
            x = p[..., 0]
            p[..., 1] += warp * np.sin(x * 5 + ph[0]) * 0.8 + warp * 0.35 * np.sin(x * 23 + ph[1])
            p[..., 2] += warp * np.sin(x * 4 + ph[2]) + warp * 0.6 * np.sin(p[..., 1] * 30 + ph[3])
            base = sum(len(z) for z in pts)
            w, h = A.shape
            pts.append((c + p @ axes.T).reshape(-1, 3))
            nn.append((d @ axes.T).reshape(-1, 3))
            uv.append(np.stack([(q[..., 0] if ax else q[..., 2]), (q[..., 1] if ax != 1 else q[..., 2])], -1).reshape(-1, 2) + off)
            f = [(base + u * h + v, base + (u + 1) * h + v, base + (u + 1) * h + v + 1, base + u * h + v + 1) for u in range(w - 1) for v in range(h - 1)]
            out = np.cross(p[1, 0] - p[0, 0], p[0, 1] - p[0, 0]) @ d[w // 2, h // 2]
            faces += f if out * hand > 0 else [z[::-1] for z in f]
    P_ = np.concatenate(pts)
    hard(kind, P_, faces, bone_)
    UV.setdefault(kind, []).append(np.concatenate(uv))
    NN.setdefault(kind, []).append(np.concatenate(nn))
    TONE.setdefault(kind, []).append(np.full(len(P_), Q.uniform(0, 1)))
    return P_


TONE = {}
E3 = np.eye(3)
AX = lambda *c: np.stack([V(q, float) for q in c], 1)
X, Y, Z = E3


def dome(kind, at, out, r, bone_, high=0.55, n=14, rings=5):
    """A nail's or a bolt's head."""
    T = frame(out, (0.1, 0.2, 1))
    pts, nn = [], []
    for j in range(rings + 1):
        a = j / rings * math.pi / 2
        for k in range(n):
            g = 2 * math.pi * k / n
            w = 1 + 0.06 * math.sin(3 * g + at[0] * 90)
            q = V((math.cos(g) * math.cos(a) * w, math.sin(g) * math.cos(a) * w, math.sin(a)))
            pts.append(V(at) + T @ (q * (r, r, r * high)))
            nn.append(T @ unit(q * (1, 1, 1 / high)))
    hard(kind, pts, [(j * n + k, j * n + (k + 1) % n, j * n + n + (k + 1) % n, j * n + n + k) for j in range(rings) for k in range(n)], bone_)
    UV.setdefault(kind, []).append(V(pts)[:, [0, 2]] + Q.uniform(0, 5, 2))
    NN.setdefault(kind, []).append(V(nn))
    TONE.setdefault(kind, []).append(np.full(len(pts), Q.uniform(0, 1)))


T = 0.014                                                                 # half the thickness of a board
LIDR = LY + 0.012
LID_H = 0.60 if KIND == "chest" else 0.0                                  # how high its round lid stands, over its depth


def lid_arc(t, r=0.0):
    """The lid's round, t from 0 (front rim) to 1 (hinge), shut."""
    a = math.pi * t
    return V((0, -math.cos(a) * (LIDR + r), Z1 + 0.012 + math.sin(a) * (LIDR + r) * LID_H + 0.05)), unit(V((0, -math.cos(a) * LID_H, math.sin(a))))


if KIND == "chest":
    WOOD, IRON = "board", "iron"
    n = 4
    for s, face in ((-1, "front"), (1, "back")):                          # long sides: four boards each, none quite as wide as the next
        z = Z0
        for i in range(n):
            h = (Z1 - Z0) / n * (1 + (0.08, -0.06, 0.05, -0.07)[i])
            solid(WOOD, (0, s * (LY - T), z + h / 2), AX(X, Z, Y * s), (LX - 0.004, h / 2 - 0.0016, T), 0.005, "Root", 0.0016, (26, 3, 1), ends=0.004)
            z += h
    for s in (-1, 1):                                                     # the short ends
        z = Z0
        for i in range(n):
            h = (Z1 - Z0) / n * (1 + (-0.05, 0.07, -0.06, 0.04)[i])
            solid(WOOD, (s * (LX - T), 0, z + h / 2), AX(Y, Z, X * s), (LY - 2 * T, h / 2 - 0.0016, T), 0.005, "Root", 0.0016, (16, 3, 1))
            z += h
    for i in range(4):
        w = 2 * LY / 4
        solid(WOOD, (0, -LY + w * (i + 0.5), Z0 + 0.010), AX(X, Y, Z), (LX - 0.03, w / 2 - 0.002, 0.012), 0.004, "Root", 0.0012, (20, 2, 1))
    m = 9                                                                 # the lid: staves
    for i in range(m):
        a, na = lid_arc((i + 0.5) / m)
        p0, p1 = lid_arc(i / m)[0], lid_arc((i + 1) / m)[0]
        w = np.linalg.norm(p1 - p0)
        side = unit(p1 - p0)
        out = unit(np.cross(X, side))
        out = out if out @ na > 0 else -out
        solid(WOOD, lift((p0 + p1) / 2 - out * T * 0.6), AX(X, lift_dir(side), lift_dir(out)), (LX + 0.004, w / 2 - 0.0012, T), 0.005, "Lid", 0.0016, (26, 2, 1), ends=0.004)
    for s in (-1, 1):                                                     # its half-round ends, three boards cut to the curve
        k = 5
        top = LIDR * LID_H + 0.05
        for i in range(k):
            y0, y1 = -LIDR + 2 * LIDR * i / k, -LIDR + 2 * LIDR * (i + 1) / k
            ym = (y0 + y1) / 2
            h = max(0.05, math.sqrt(max(0, 1 - (ym / LIDR) ** 2)) * LIDR * LID_H + 0.042)
            solid(WOOD, lift((s * (LX - T - 0.006), ym, Z1 + 0.012 + h / 2)), AX(lift_dir(Z), lift_dir(Y), X * s), (h / 2, (y1 - y0) / 2 - 0.0015, T * 0.9), 0.004, "Lid", 0.001, (6, 2, 1))
        rail = LIDR
    for s in (-1, 1):                                                     # the lid's lower frame
        solid(WOOD, lift((0, s * (LIDR - 0.004), Z1 + 0.034)), AX(X, lift_dir(Z), lift_dir(Y * s)), (LX + 0.008, 0.027, T), 0.005, "Lid", 0.0012, (26, 2, 1), ends=0.003)
        solid(WOOD, (0, s * (LY + 0.004), Z0 + 0.030), AX(X, Z, Y * s), (LX + 0.012, 0.030, 0.012), 0.005, "Root", 0.0012, (26, 2, 1), ends=0.003)
    # iron: straps over lid and box, corners, hinges, a hasp and its torn lock
    I = 0.0042
    for x in (-0.40, 0.0, 0.40):
        w = 0.030 if x else 0.036
        for s in (-1, 1):
            solid(IRON, (x, s * (LY + I + 0.002), (Z0 + Z1) / 2), AX(Z, X, Y * s), ((Z1 - Z0) / 2 - 0.004, w, I), 0.002, "Root", 0.0008, (12, 3, 1))
            for z in np.linspace(Z0 + 0.05, Z1 - 0.04, 4):
                for q in (-1, 1):
                    dome(IRON, (x + q * w * 0.55, s * (LY + 2 * I + 0.001), z + R.uniform(-0.004, 0.004)), Y * s, 0.0092, "Root")
        for i in range(12):
            p0, p1 = lid_arc(i / 12, 0.004)[0], lid_arc((i + 1) / 12, 0.004)[0]
            side = unit(p1 - p0)
            out = unit(np.cross(X, side))
            out = out if out[2] > 0 or out @ lid_arc((i + .5) / 12)[1] > 0 else -out
            solid(IRON, lift((p0 + p1) / 2 + V((x, 0, 0)) + out * 0.004), AX(lift_dir(side), X, lift_dir(out)), (np.linalg.norm(p1 - p0) / 2 + 0.0015, w, I), 0.002, "Lid", 0.0004, (2, 3, 1))
            if i % 2:
                for q in (-1, 1):
                    dome(IRON, lift(p0 + V((x + q * w * 0.55, 0, 0)) + out * (0.004 + I)), lift_dir(out), 0.0092, "Lid")
    for sx in (-1, 1):
        for sy in (-1, 1):                                                # corner irons, two leaves each
            for z, h in ((Z0 + 0.075, 0.075), (Z1 - 0.050, 0.046)):
                solid(IRON, (sx * (LX - 0.045), sy * (LY + I + 0.0165 * (z < Z0 + 0.1) + 0.002), z), AX(X, Z, Y * sy), (0.055, h, I), 0.002, "Root", 0.0008, (4, 4, 1))
                solid(IRON, (sx * (LX + I + 0.003), sy * (LY - 0.045), z), AX(Y, Z, X * sx), (0.055, h, I), 0.002, "Root", 0.0008, (4, 4, 1))
                for q in (0.024, 0.068):
                    dome(IRON, (sx * (LX - q), sy * (LY + 2 * I + 0.0165 * (z < Z0 + 0.1)), z + h * 0.55), Y * sy, 0.008, "Root")
                    dome(IRON, (sx * (LX + 2 * I + 0.002), sy * (LY - q), z - h * 0.5), X * sx, 0.008, "Root")
    lock = lift((0, -LIDR - 0.014, Z1 + 0.030))
    for part in range(2):
        a = lock + lift_dir(V((0, -0.004, -0.050 - 0.075 * part)))
        solid(IRON, a, AX(lift_dir(Z), X, lift_dir(-Y)), (0.042, 0.022 - 0.003 * part, 0.004), 0.002, "Lid", 0.0004, (4, 2, 1))
    solid(IRON, (0, -LY - 0.014, Z1 - 0.115), AX(Z, X, -Y), (0.066, 0.058, 0.006), 0.0035, "Root", 0.0008, (4, 4, 1))
    for q in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
        dome(IRON, (0.044 * q[0], -LY - 0.021, Z1 - 0.115 + 0.052 * q[1]), -Y, 0.0075, "Root")
    dome("dark", (0, -LY - 0.0195, Z1 - 0.105), -Y, 0.012, "Root", 0.12)
    solid("dark", (0, -LY - 0.0197, Z1 - 0.128), AX(Z, X, -Y), (0.018, 0.0042, 0.0008), 0.0005, "Root", 0, (2, 1, 1))
    for s in (-1, 1):                                                     # ring handles on the ends
        c = V((s * (LX + 0.012), 0, (Z0 + Z1) / 2 + 0.05))
        solid(IRON, c, AX(Y, Z, X * s), (0.062, 0.030, 0.005), 0.003, "Root", 0.0006, (4, 3, 1))
        ring = [c + V((s * (0.020 + 0.014 * math.sin(g / 2)), math.cos(g) * 0.060, -0.050 + math.sin(g) * 0.052)) for g in np.linspace(0, 2 * math.pi, 29)]
        sculpt.tube("ring", ring, 0.0085, 10, "Root")
else:
    WOOD, IRON = "panel", "edge"                                          # the colony's own supply crate: pressed steel, the kind stacked in every store
    LID_IN = 0.09
    for s in (-1, 1):
        solid(WOOD, (0, s * (LY - T), (Z0 + Z1) / 2), AX(X, Z, Y * s), (LX, (Z1 - Z0) / 2, T), 0.006, "Root", 0.0016, (30, 12, 1))
        solid(WOOD, (s * (LX - T), 0, (Z0 + Z1) / 2), AX(Y, Z, X * s), (LY - T, (Z1 - Z0) / 2, T), 0.006, "Root", 0.0016, (18, 12, 1))
        for x in np.linspace(-0.45, 0.45, 5):                             # pressed ribs
            solid(WOOD, (x, s * (LY + 0.006), (Z0 + Z1) / 2), AX(Z, X, Y * s), ((Z1 - Z0) / 2 - 0.055, 0.026, 0.010), 0.0095, "Root", 0.0008, (10, 3, 1))
        for y in (-0.17, 0.17):
            solid(WOOD, (s * (LX + 0.006), y, (Z0 + Z1) / 2), AX(Z, Y, X * s), ((Z1 - Z0) / 2 - 0.055, 0.026, 0.010), 0.0095, "Root", 0.0008, (10, 3, 1))
    solid(WOOD, (0, 0, Z0 + 0.012), AX(X, Y, Z), (LX - 0.01, LY - 0.01, 0.012), 0.004, "Root", 0.001, (20, 12, 1))
    solid(WOOD, lift((0, 0, Z1 + LID_IN)), AX(X, lift_dir(Y), lift_dir(Z)), (LX + 0.012, LY + 0.012, 0.013), 0.007, "Lid", 0.002, (30, 14, 1))
    for y in (-0.20, 0.0, 0.20):
        solid(WOOD, lift((0, y, Z1 + LID_IN + 0.015)), AX(X, lift_dir(Y), lift_dir(Z)), (LX - 0.09, 0.040, 0.009), 0.0085, "Lid", 0.0008, (24, 3, 1))
    for s in (-1, 1):
        solid(WOOD, lift((0, s * (LY + 0.004), Z1 + 0.055)), AX(X, lift_dir(Z), lift_dir(Y * s)), (LX + 0.012, 0.046, 0.009), 0.005, "Lid", 0.001, (26, 3, 1))
        solid(WOOD, lift((s * (LX + 0.004), 0, Z1 + 0.055)), AX(lift_dir(Y), lift_dir(Z), X * s), (LY, 0.046, 0.009), 0.005, "Lid", 0.001, (16, 3, 1))
        solid(IRON, (0, s * (LY + 0.009), Z1 - 0.020), AX(X, Z, Y * s), (LX + 0.016, 0.017, 0.009), 0.005, "Root", 0.0006, (26, 2, 1))
        solid(IRON, (0, s * (LY + 0.009), Z0 + 0.018), AX(X, Z, Y * s), (LX + 0.016, 0.017, 0.009), 0.005, "Root", 0.0006, (26, 2, 1))
        solid(IRON, (s * (LX + 0.009), 0, Z1 - 0.020), AX(Y, Z, X * s), (LY, 0.017, 0.009), 0.005, "Root", 0.0006, (16, 2, 1))
        solid(IRON, (s * (LX + 0.009), 0, Z0 + 0.018), AX(Y, Z, X * s), (LY, 0.017, 0.009), 0.005, "Root", 0.0006, (16, 2, 1))
        for t in (-1, 1):
            solid(IRON, (s * (LX + 0.004), t * (LY + 0.004), (Z0 + Z1) / 2), AX(Z, unit(V((s, t, 0))), unit(V((-t, s, 0)))), ((Z1 - Z0) / 2, 0.020, 0.024), 0.008, "Root", 0.0006, (10, 2, 2))
            for z in (Z0 + 0.018, Z1 - 0.020):
                for x in (0.16, 0.50):
                    dome(IRON, (t * x, s * (LY + 0.018), z), Y * s, 0.0085, "Root", 0.5, 6)
        c = V((s * 0.33, -LY - 0.022, Z1 - 0.055))                        # two latches, sprung open
        solid(IRON, c, AX(Z, X, -Y), (0.055, 0.030, 0.006), 0.003, "Root", 0.0004, (4, 3, 1))
        solid(IRON, c + V((0, -0.022, -0.040)), AX(unit(V((0, -0.75, -0.65))), X, unit(V((0, -0.65, 0.75)))), (0.046, 0.020, 0.0045), 0.003, "Root", 0.0004, (4, 3, 1))
        sculpt.tube("ring", [c + V((0.020 * q, -0.010 - 0.012 * abs(q), 0.030)) for q in np.linspace(-1, 1, 9)], 0.0045, 8, "Root")
        h = V((s * (LX + 0.018), 0, Z1 - 0.12))
        sculpt.tube("ring", bend([h + V((0, -0.085, 0)), h + V((s * 0.034, -0.080, -0.010)), h + V((s * 0.038, 0, -0.014)), h + V((s * 0.034, 0.080, -0.010)), h + V((0, 0.085, 0))], 7), 0.0085, 10, "Root")

# ---------------------------------------------------------------- flesh: a mouth that fills it to the rim
top = Z1 - 0.035
ball((0, 0.02, Z0 + 0.17), (LX - 0.065, LY - 0.060, 0.17), 0.03)
for i in range(26):                                                       # its lining swells against the boards
    x, y = R.uniform(-0.50, 0.50), R.uniform(-0.25, 0.27)
    ball((x, y, Z0 + 0.16 + R.uniform(0, 0.10)), (R.uniform(0.07, 0.13), R.uniform(0.06, 0.10), R.uniform(0.05, 0.10)), 0.045)
RIMS = {"Root": [V((x, y, top)) for x, y in [(q, -LY + 0.072) for q in np.linspace(-LX + 0.070, LX - 0.070, 40)] + [(LX - 0.070, q) for q in np.linspace(-LY + 0.06, LY - 0.05, 20)] + [(q, LY - 0.045) for q in np.linspace(LX - 0.045, -LX + 0.045, 40)] + [(-LX + 0.070, q) for q in np.linspace(LY - 0.05, -LY + 0.06, 20)]]}
chain(RIMS["Root"], [0.036 + 0.007 * math.sin(k * 1.7) + 0.005 * math.sin(k * 0.53) for k in range(len(RIMS["Root"]))], 0.030)
for p in RIMS["Root"]:
    mark("gum", p, 0.050)
for s in (-1, 1):
    for y in np.linspace(-0.22, 0.24, 6):                                 # walls down from the rim
        cone((s * (LX - 0.070), y, top), (s * (LX - 0.08), y, Z0 + 0.10), 0.030, 0.050, 0.04)
for x in np.linspace(-0.5, 0.5, 14):
    cone((x, -LY + 0.072, top), (x, -LY + 0.080, Z0 + 0.10), 0.028, 0.050, 0.04)
    cone((x, LY - 0.050, top), (x, LY - 0.080, Z0 + 0.10), 0.028, 0.050, 0.04)
ball((0, 0.03, top + 0.02), (0.44, 0.20, 0.125), 0.06, op=cut)            # the hollow of it
ball((0, 0.12, Z0 + 0.20), (0.22, 0.12, 0.15), 0.07, op=cut)              # and where things go down
for k in range(24):
    mark("throat", V((R.uniform(-0.18, 0.18), 0.12 + R.uniform(-0.08, 0.08), Z0 + 0.14 + R.uniform(-0.05, 0.05))), 0.10)
roof = lambda x, t, d: lift(lid_arc(t, -d)[0] + V((x, 0, 0))) if KIND == "chest" else lift((x, -LY + 0.03 + (2 * LY - 0.06) * t, Z1 + 0.078 - max(0, d - 0.03)))
for t in np.linspace(0.03, 0.97, 15):                                     # the lid's lining, ribbed like a palate
    chain([roof(x, t, 0.052 + 0.010 * math.sin(9 * x + 5 * t)) for x in np.linspace(-LX + 0.06, LX - 0.06, 23)], [0.032 + 0.008 * abs(math.sin(19 * t)) + 0.004 * math.sin(x * 30) for x in np.linspace(-1, 1, 23)], 0.035)
rim = [lift((x, -LY + 0.040, Z1 + 0.030)) for x in np.linspace(-LX + 0.045, LX - 0.045, 40)]
sides = [[lift((s * (LX - 0.045), y, Z1 + 0.034)) for y in np.linspace(-LY + 0.045, LY - 0.03, 18)] for s in (-1, 1)]
for line in (rim, *sides):
    chain(line, [0.032 + 0.006 * math.sin(k * 1.9) for k in range(len(line))], 0.028)
    for p in line:
        mark("gum", p, 0.050)
for s in (-1, 1):                                                         # skin stretched from lid to box at the corners of its mouth
    for q in range(5):
        y = LY - 0.03 - 0.055 * q
        a, b = V((s * (LX - 0.055), y, top)), lift((s * (LX - 0.055), y, Z1 + 0.03))
        m = (a + b) / 2 + V((-0.03 * s, 0.020 * q * 0.3, -0.004 * q))
        chain(bend([a, m, b], 8), np.r_[np.linspace(0.022, 0.0085, 8), np.linspace(0.0085, 0.022, 9)] if q else 0.024, 0.020)
        mark("web", m, 0.10)

TOOTH_T = []


def fang(p, way, out, size, bone_, kind="fang"):
    side = unit(np.cross(out, way))
    if np.cross(way, side) @ out < 0:
        side = -side
    ball(V(p), (size * 0.20 + 0.007,) * 3, 0.012)
    tooth(V(p) - way * 0.010, way, side, size, size * 0.150 + 0.0042, size * 0.125 + 0.0040, kind, bone_, hook=-R.uniform(0.10, 0.26), n=12)
    TOOTH_T.append(np.repeat((0, 0, 0.3, 0.6, 0.85, 1.0), 12))


def gum(name, on, a, b):
    """What a row of teeth stands on: it lays them back into the mouth as that shuts (acts_den.py `shut`)."""
    bone(name, on, a, b, 0.004, 0.004, 0.002)


def row(n, place, up, out, big, bone_, inner=False):
    for i in range(n):
        q = (i + 0.5) / n
        size = big * R.choice((1.25, 1.0, 0.85, 0.7, 1.1, 0.55)) * (1.15 - 0.35 * abs(2 * q - 1))
        o = out(q)
        way = unit(up + o * R.uniform(-0.05, 0.22) + V((R.uniform(-0.22, 0.22), 0, 0)))
        fang(place(q + R.uniform(-0.2, 0.2) / n), way, o, size * (0.55 if inner else 1), bone_)


UPZ = lift_dir(-Z)
row(17, lambda q: V((-0.545 + 1.09 * q, -LY + 0.066, top + 0.024)), Z, lambda q: -Y, 0.165, "TeethDF")
row(13, lambda q: V((-0.46 + 0.92 * q, -LY + 0.122, top + 0.004)), Z, lambda q: -Y, 0.115, "TeethDI", True)
row(16, lambda q: lift((-0.545 + 1.09 * q, -LY + 0.040, Z1 + 0.012)), UPZ, lambda q: lift_dir(-Y), 0.185, "TeethUF")
row(12, lambda q: lift((-0.45 + 0.90 * q, -LY + 0.095, Z1 + 0.022)), UPZ, lambda q: lift_dir(-Y), 0.120, "TeethUI", True)
for s in (-1, 1):
    row(7, lambda q: V((s * (LX - 0.066), -LY + 0.09 + 0.47 * q, top + 0.022)), Z, lambda q: X * s, 0.090, "TeethD" + "RL"[s > 0])
    row(7, lambda q: lift((s * (LX - 0.045), -LY + 0.09 + 0.45 * q, Z1 + 0.012)), UPZ, lambda q: X * s, 0.090, "TeethU" + "RL"[s > 0])

for u, on, z in (("D", "Root", top + 0.02), ("U", "Lid", Z1 + 0.012)):
    go = (lambda p: V(p, float)) if u == "D" else lift
    gum(f"Teeth{u}F", on, go((-0.5, -LY + 0.055, z)), go((0.5, -LY + 0.055, z)))
    gum(f"Teeth{u}I", on, go((-0.5, -LY + 0.110, z)), go((0.5, -LY + 0.110, z)))
    gum(f"Splint{u}", on, go((-0.5, -LY + 0.010, z)), go((0.5, -LY + 0.010, z)))
    for s, n in ((1, "L"), (-1, "R")):
        gum(f"Teeth{u}{n}", on, go((s * (LX - 0.055), -LY + 0.09, z)), go((s * (LX - 0.055), LY - 0.08, z)))

# its rims splinter: thin slivers of its own wood or steel bent up between the teeth
for i in range(44):
    lidside = i % 2
    x = R.uniform(-LX + 0.03, LX - 0.03)
    h = R.uniform(0.018, 0.070)
    b = V((x, -LY + 0.012, Z1 - 0.004)) if not lidside else lift((x, -LY - 0.002, Z1 + 0.012))
    w = unit((Z if not lidside else UPZ) + V((R.uniform(-0.25, 0.25), 0, 0)) + (V((0, -1, 0)) if not lidside else lift_dir(-Y)) * R.uniform(0, 0.25))
    s_ = unit(np.cross(w, Y))
    o = np.cross(w, s_)
    wd = R.uniform(0.005, 0.013)
    pts = [b + s_ * a * wd + o * c * 0.0045 - w * 0.02 for a, c in ((-1, -1), (1, -1), (1, 1), (-1, 1))] + [b + s_ * a * wd * 0.6 + o * c * 0.0035 + w * h * 0.55 for a, c in ((-1, -1), (1, -1), (1, 1), (-1, 1))] + [b + w * h + s_ * wd * R.uniform(-0.6, 0.6)]
    hard("splinter", pts, [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 8), (5, 6, 8), (6, 7, 8), (7, 4, 8)], "SplintU" if lidside else "SplintD")
    TONE.setdefault("splinter", []).append(np.full(len(pts), Q.uniform(0, 1)))
    UV.setdefault("splinter", []).append(np.stack([V(pts) @ w, V(pts) @ s_], 1) + Q.uniform(0, 4, 2))

# ---- tongue: far too long, out over the lip and hunting along the ground ----
TONGUE = bend([(0.02, 0.13, Z0 + 0.22), (0.03, 0.0, Z0 + 0.35), (0.05, -0.20, Z1 + 0.055), (0.065, -LY - 0.05, Z1 + 0.085), (0.13, -LY - 0.21, Z1 - 0.01), (0.10, -LY - 0.31, Z0 + 0.17), (-0.06, -LY - 0.36, Z0 + 0.02), (-0.24, -LY - 0.40, Z0 + 0.03), (-0.36, -LY - 0.42, Z0 + 0.17), (-0.33, -LY - 0.42, Z0 + 0.32), (-0.23, -LY - 0.41, Z0 + 0.30)], 7)
rt = np.interp(np.linspace(0, 1, len(TONGUE)), (0, 0.25, 0.55, 0.85, 1), (0.085, 0.100, 0.076, 0.036, 0.010))
for a, b, r0, r1 in zip(TONGUE[:-1], TONGUE[1:], rt[:-1], rt[1:]):
    d = unit(b - a)
    flat = unit(np.cross(d, X)) if abs(d[0]) < 0.9 else Z
    cone(a, b, r0, r1, 0.008, (flat, 0.56))
    mark("tongue", (a + b) / 2, r0 * 1.25)
TN = 11                                                                   # its tongue: enough links to coil up inside
at = np.r_[0, np.cumsum(np.linalg.norm(np.diff(TONGUE, axis=0), axis=1))]
JOINTS = np.stack([np.interp(np.linspace(0, at[-1], TN + 1), at, TONGUE[:, k]) for k in range(3)], 1)
for i in range(TN):
    q = [float(np.interp(t, np.linspace(0, 1, len(rt)), rt)) for t in (i / TN, (i + 1) / TN)]
    bone(f"Tongue{i + 1}", f"Tongue{i}" if i else "Root", JOINTS[i], JOINTS[i + 1], q[0], q[1], 0.06)
for i in range(3, len(TONGUE) - 6, 1):
    d = unit(TONGUE[i + 1] - TONGUE[i - 1])
    up = unit(np.cross(d, X)) if abs(d[0]) < 0.9 else Z
    up = up if (up[2] - up[1]) > 0 else -up
    ball(TONGUE[i] + up * rt[i] * 0.60, (0.006, 0.006, 0.006), 0.010, op=cut)
    for s in (-1, 1):                                                     # suckers down its edges
        c = TONGUE[i] + unit(np.cross(d, up)) * s * rt[i] * 0.72 + up * rt[i] * 0.34
        ball(c, (0.0125 * rt[i] / 0.06,) * 3, 0.004)
        ball(c + up * 0.010 * rt[i] / 0.06, (0.0075 * rt[i] / 0.06,) * 3, 0.002, op=cut)

# ---- none of it may show through the boards when the lid is shut ----
def kept_in(kind_):
    f, n = sculpt.F, sculpt.F.shape
    x, y = (sculpt.LO[k] + np.arange(n[k]) * sculpt.STEP for k in (0, 1))
    z = sculpt.LO[2] + np.arange(n[2]) * sculpt.STEP
    Y_, Z_ = np.meshgrid(y, z, indexing="ij")
    q = lift(np.stack([0 * Y_, Y_, Z_], -1), -OPEN)
    qy, qz = q[..., 1], q[..., 2]
    ang = np.arctan2(Z_ - HINGE[2] + 0.02, HINGE[1] - Y_)
    if kind_ == "chest":
        roof_ = (np.sqrt((qy / LIDR) ** 2 + (np.maximum(qz - Z1 - 0.062, 0) / (LIDR * LID_H)) ** 2) - 1) * LIDR * LID_H + 0.030
    else:
        roof_ = qz - Z1 - LID_IN + 0.016
    lid_ = (ang > OPEN / 2) & (qz > Z1 - 0.01) & (qz < Z1 + 0.45) & (np.abs(qy) < LY + 0.12)
    box_ = (Z_ > Z0 + 0.02) & (Z_ < Z1) & (np.abs(Y_) < LY + 0.02)
    side = np.where(lid_, np.maximum(np.abs(qy) - (LY - 0.022), roof_), np.where(box_, np.abs(Y_) - (LY - 0.026), -9.0))
    on = lid_ | box_
    for i, x_ in enumerate(x):
        if abs(x_) < LX + 0.05:
            f[i] = np.where(on, np.maximum(f[i], np.maximum(side, abs(x_) - (LX - 0.028))), f[i])


# ---- eyes, sunk in the roof of its mouth and one in the cheek ----
LOCAL, EYES = [], []
for x, t, r in ((-0.250, 0.40, 0.066), (0.175, 0.46, 0.088), (0.40, 0.34, 0.044), (-0.43, 0.56, 0.036), (-0.020, 0.64, 0.034), (0.42, 0.62, 0.026)):
    c = roof(x, t, 0.035 + 1.5 * r)                                        # deep enough that the lid hides its back
    way = unit(V((0.05 + x * 0.3, -2.4, 0.95)) - c)
    ball(c - way * r * 0.3, (r * 1.25,) * 3, 0.028)
    for g in np.linspace(0, 2 * math.pi, 13):                             # a lid all round, thick
        T_ = frame(way, Z)
        q = c + T_ @ V((math.cos(g) * r * 0.98, math.sin(g) * r * 0.66, r * 0.62))
        ball(q, (r * 0.26,) * 3, 0.010)
        mark("lids", q, r * 0.42)
    ball(c, (r * 1.02,) * 3, 0.003, op=cut)
    EYES.append((c, way, r))
    T_, pts, n, m = frame(way, Z), [], *((20, 14) if GAME else (40, 28))
    for j in range(m):
        a = math.pi * (j / (m - 1)) ** 1.25 if j else 0.0
        for k in range(n):
            g = 2 * math.pi * k / n
            q = V((math.sin(a) * math.cos(g), math.sin(a) * math.sin(g), math.cos(a)))
            LOCAL.append(q)
            pts.append(c + T_ @ q * r * (1 + 0.085 * max(0.0, 1 - (a / 0.70) ** 2) ** 0.9))
    i = len(EYES) - 1
    hard("eye", pts, [(j * n + k, j * n + (k + 1) % n, j * n + n + (k + 1) % n, j * n + n + k) for j in range(m - 1) for k in range(n)], f"Eye{i}")
    bone(f"Eye{i}", "Lid", c, c + way * r, 0.002, 0.002, 0.001)
    for q in "UD":
        bone(f"Eye{i}_Lid{q}", "Lid", c, c + way * r * 1.05, 0.002, 0.002, 0.001)

kept_in(KIND)

# ---- legs that unfold from under its floor: arms, really ----
bone("Root", "", (0, 0.2, Z0 + 0.1), (0, -0.2, Z0 + 0.1), 0.10, 0.10, 0.03)
bone("Lid", "Root", HINGE, lift((0, -LY, Z1)), 0.05, 0.05, 0.03)
for sx, a in ((1, "L"), (-1, "R")):
    for sy, b in ((-1, "F"), (1, "B")):
        hip = V((sx * (LX - 0.17), sy * (LY - 0.12), Z0 + 0.03))
        knee = hip + V((sx * 0.30, sy * 0.10, 0.10))
        wrist = V((sx * (LX + 0.20), sy * (LY + 0.12), 0.085))
        limb([hip - V((0, 0, -0.05)), hip + V((sx * 0.05, sy * 0.02, -0.075)), knee, wrist], [0.070, 0.062, 0.046, 0.032], 3 + sx + 2 * sy, 0.022, lean=1.25)
        n = f"Leg{b}{a}"
        bone(f"{n}_1", "Root", hip, knee, 0.06, 0.045, 0.02)
        bone(f"{n}_2", f"{n}_1", knee, wrist, 0.045, 0.03, 0.02)
        bone(f"{n}_Hand", f"{n}_2", wrist, wrist + V((sx * 0.05, sy * 0.05, -0.05)), 0.03, 0.03, 0.015)
        way = unit(V((sx * 0.75, sy * 0.45, -0.48)))
        sculpt.digits(n, wrist, way, unit(V((sx * 0.3, sy * 0.2, 1.0))), [(-0.8, -0.42, 1.15), (0.0, 0.0, 1.32), (0.8, 0.42, 1.15)], 0.95, (0.12, 0.35, 0.40), 2.4, 5 + sx + sy, wide=0.034, knuckles=0.055, thick=0.0165, thumb=(-sx * sy, 1.9, 0.5))


def fine(P, N_, M):
    q = np.random.RandomState(4)
    def noise(size, seed, octaves=3):
        out, amp, tot, s = np.zeros(len(P)), 1.0, 0.0, size
        for o in range(octaves):
            grid = np.random.RandomState(seed + o).uniform(-1, 1, (40, 40, 40)).astype(np.float32)
            out += amp * ndimage.map_coordinates(grid, ((P / s) + 100).T, order=1, mode="grid-wrap")
            tot, amp, s = tot + amp, amp * 0.55, s * 0.5
        return out / tot
    st = lambda x, a, b: np.clip((x - a) / (b - a), 0, 1)
    inside = (np.abs(P[:, 0]) < LX) & (np.abs(P[:, 1]) < LY + 0.01) & (P[:, 2] > Z0 + 0.02)
    inside |= (lift(P, -OPEN)[:, 2] > Z1 - 0.01) & (np.abs(P[:, 0]) < LX) & (P[:, 2] > Z1 - 0.02)
    ins = np.maximum(inside.astype(float), np.clip(M["tongue"] * 1.6, 0, 1))
    leg = 1 - ins
    vein = np.clip(1 - np.abs(noise(0.075, 31, 2)) / 0.045, 0, 1)
    bump = np.clip(noise(0.022, 41, 1) - 0.2, 0, 1)
    fold = 1 - np.abs(((P[:, 0] + 0.03 * noise(0.1, 51)) / 0.021 % 1) * 2 - 1) ** 1.5
    out = 0.0050 * noise(0.05, 11) + ins * (vein * 0.0030 + bump * 0.0045 * (1 - np.clip(M["tongue"] * 1.5, 0, 1)))
    out += np.clip(M["gum"], 0, 1) * (fold - 0.5) * 0.0055 + leg * 0.0030 * noise(0.014, 61)
    out[np.clip(M["lids"], 0, 1) > 0.4] *= 0.3
    # Whose it is: what lies along the box is the box's, along the lid the lid's, the skin between them shared by how far round it is.
    d = P - HINGE
    round_ = np.clip(np.arctan2(d[:, 2] + 0.02, np.maximum(-d[:, 1], 0.03)) / OPEN, 0, 1)
    round_ = round_ * round_ * (3 - 2 * round_)
    own = inside * (1 - np.clip(M["tongue"] * 2.2, 0, 1))
    hold = {}
    for i, (c, way, r) in enumerate(EYES):
        q = (P - c) @ frame(way, Z)
        near = np.clip((1.75 - np.linalg.norm(q, axis=1) / r) / 0.45, 0, 1) * (q[:, 2] > 0) * own
        for n, s in (("U", 1), ("D", -1)):
            hold[f"HOLD_Eye{i}_Lid{n}"] = near * np.clip(s * q[:, 1] / (r * 0.35), 0, 1)
    lids = np.clip(sum(hold.values()), 0, 1)
    hold["HOLD_Lid"], hold["HOLD_Root"] = own * round_ * (1 - lids), own * (1 - round_) * (1 - lids)
    return out, {"in": ins, "vein": vein * ins, "bump": bump * ins, **hold}


more = {}
for k in UV:
    u = np.concatenate(UV[k]).astype(np.float32)
    more[f"H_{k}_M_u"], more[f"H_{k}_M_v"] = u[:, 0], u[:, 1]
    if k in NN:
        more[f"H_{k}_NN"] = np.concatenate(NN[k]).astype(np.float32)
    if k in TONE:
        more[f"H_{k}_M_one"] = np.concatenate(TONE[k]).astype(np.float32)
L = V(LOCAL, np.float32)
save(OUT, ("gum", "throat", "tongue", "lids", "web", "red"), fine=fine, splits=0 if "--rough" in sys.argv else 1, eyes=[], legs=["LegFL", "LegFR", "LegBL", "LegBR"], H_fang_M_t=np.concatenate(TOOTH_T).astype(np.float32),
     H_eye_M_ex=L[:, 0], H_eye_M_ey=L[:, 1], H_eye_M_ez=L[:, 2], **more)
