"""The Guess (docs/design/party-line.md): what the thing on the other end of the line builds when it wants a body. It has heard
thousands of people and seen none of them. Modelled by rules, no picture or model of a living thing goes in:

  python3 tools/party_line/guess.py <out folder>     writes Guess.npz: skin (points, faces, colour, wet) and the hard parts

The flesh is one distance field: bones as tapered capsules melted into each other, then muscles, tendons, folds and veins put on and
cut in, each only where it is near. Metres, face to -Y, standing on z = 0."""
import math
import random
import sys

import numpy as np
from scipy import ndimage
from skimage.measure import marching_cubes

V = np.array
STEP = float(sys.argv[2]) if len(sys.argv) > 2 else 0.0075
LO, HI = V((-1.15, -1.25, -0.03)), V((1.15, 1.30, 2.95))
SIZE = tuple(int(math.ceil(n)) for n in (HI - LO) / STEP)
F = np.full(SIZE, 0.5, np.float32)          # the distance field
AX = [np.arange(n, dtype=np.float32) * STEP + LO[i] for i, n in enumerate(SIZE)]
R = random.Random(9)


def near(lo, hi, pad):
    s = []
    for i in range(3):
        a, b = int((lo[i] - pad - LO[i]) / STEP), int((hi[i] + pad - LO[i]) / STEP) + 2
        s.append(slice(max(0, a), min(SIZE[i], max(1, b))))
    s = tuple(s)
    return s, np.stack(np.meshgrid(*(AX[i][s[i]] for i in range(3)), indexing="ij"), -1)


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b * (1 - h) + a * h - k * h * (1 - h)


def add(s, d, k):
    F[s] = smin(F[s], d.astype(np.float32), k)


def cut(s, d, k):
    F[s] = -smin(-F[s], d.astype(np.float32), k)


def cone(a, b, ra, rb, k=0.03, flat=None, op=add):
    """A capsule from a to b, ra thick at a and rb at b. `flat`: (axis, f): squeezed along an axis to f."""
    a, b = V(a, float), V(b, float)
    m = max(ra, rb)
    s, p = near(np.minimum(a, b) - m, np.maximum(a, b) + m, 0.03 + 2 * k)
    ab = b - a
    q = p - a
    t = np.clip((q @ ab) / max(1e-9, ab @ ab), 0, 1)
    d = q - t[..., None] * ab
    if flat is not None:
        ax = V(flat[0], float) / np.linalg.norm(flat[0])
        along = (d @ ax)[..., None] * ax
        d = d - along + along / flat[1]
    op(s, np.linalg.norm(d, axis=-1) - (ra + (rb - ra) * t), k)


def chain(pts, rads, k=0.03, flat=None, op=add):
    for i in range(len(pts) - 1):
        cone(pts[i], pts[i + 1], rads[i], rads[i + 1], k, flat, op)


def ball(c, r, k=0.03, turn=None, op=add):
    """An ellipsoid with half axes r, turned by the matrix `turn` (its columns are its axes)."""
    c, r = V(c, float), V(r, float)
    s, p = near(c - max(r), c + max(r), 0.03 + 2 * k)
    q = (p - c) @ (turn if turn is not None else np.eye(3))
    n = np.linalg.norm(q / r, axis=-1)
    g = np.linalg.norm(q / (r * r), axis=-1)
    op(s, n * (n - 1) / np.maximum(g, 1e-6), k)


def bend(pts, n=10):
    """A smooth line through pts (Catmull-Rom)."""
    p = [V(q, float) for q in pts]
    p = [2 * p[0] - p[1]] + p + [2 * p[-1] - p[-2]]
    out = []
    for i in range(1, len(p) - 2):
        for j in range(n):
            t = j / n
            out.append(0.5 * (2 * p[i] + (p[i + 1] - p[i - 1]) * t + (2 * p[i - 1] - 5 * p[i] + 4 * p[i + 1] - p[i + 2]) * t * t + (3 * p[i] - p[i - 1] - 3 * p[i + 1] + p[i + 2]) * t ** 3))
    return out + [p[-2]]


def unit(v):
    v = V(v, float)
    return v / np.linalg.norm(v)


def frame(front, up):
    """Columns: right, up, front."""
    f = unit(front)
    r = unit(np.cross(up, f))
    return np.stack([r, np.cross(f, r), f], 1)


HARD = {"nail": [], "tooth": [], "brass": [], "cord": [], "hair": []}      # lists of (points, faces)
WET = []                                                      # (centre, radius): spit and raw skin
JOINTS = {}                                                   # name: the joints of a limb or finger, for its skeleton (body.py)
RED = []                                                      # (centre, radius): knuckles, elbows, rims


def on_skin(c, way, far, lift=0.0):
    """The point where the flesh round c ends, looking along `way`: veins and tendons lie on it, not in the air beside it."""
    way = unit(way)
    for r in np.arange(far, 0.0, -STEP * 0.5):
        i = tuple(int(round(q)) for q in (V(c) + way * r - LO) / STEP)
        if F[i] <= 0:
            return V(c) + way * (r + lift)
    return V(c) + way * far * 0.7


# ---- the trunk: a bellows, because all it was ever told of a chest is that air goes in and voices come out ----
spine = bend([(0, 0.66, 1.30), (0, 0.42, 1.46), (0, 0.10, 1.56), (0, -0.20, 1.66), (0, -0.36, 1.82)], 8)
rads = np.interp(np.linspace(0, 1, len(spine)), (0, 0.2, 0.5, 0.78, 1), (0.10, 0.155, 0.175, 0.235, 0.13))
chain(spine, rads, 0.05)
ARCS = []
for i in range(3, len(spine) - 5, 2):       # ribs show through on both sides, one more on the left
    for s in (-1, 1):
        if s == 1 and i == 7:
            continue
        c, r = spine[i], rads[i]
        arc = [on_skin(c + V((0, 0.05 * a - 0.03, 0)), (s * math.sin(a), 0, math.cos(a)), r * 1.7, -0.004) for a in np.linspace(0.25, 2.35, 12)]
        ARCS.append((arc, [0.013 + 0.003 * math.sin(j) for j in range(12)]))
for arc, thick in ARCS:
    chain(arc, thick, 0.012)
for i in range(1, len(spine) - 3, 2):    # and its backbone
    top = on_skin(spine[i], (0, 0, 1), rads[i] * 1.8, -0.006)
    ball(top, (0.022, 0.030, 0.026), 0.016)
    for s in (-1, 1):                    # and a small wing of bone each side of it
        chain([top + V((s * 0.012, 0.005, -0.004)), on_skin(spine[i] + V((0, 0.02, 0)), (s * 0.42, 0, 1), rads[i] * 1.8, -0.004)], [0.010, 0.006], 0.014)
# Folds round the throat of the bellows, and three slits it speaks through.
for i in range(2, 7):
    c = V((0, -0.245 - 0.012 * i, 1.44 + 0.052 * i))
    w = 0.205 - 0.010 * abs(i - 2)
    fold = [c + V((math.sin(a) * w, 0.17 - math.cos(a) * 0.235, 0.02 * math.cos(2 * a + i))) for a in np.linspace(-1.15, 1.15, 13)]
    chain(fold, [0.016 + 0.006 * math.sin(j * 1.7 + i) for j in range(13)], 0.014)
for i, (z, w) in enumerate(((1.505, 0.085), (1.612, 0.115), (1.716, 0.075))):
    y = -0.462 - 0.022 * i
    slit = bend([(-w, y + 0.028, z + 0.008), (-w * 0.4, y - 0.006, z - 0.006), (w * 0.5, y - 0.008, z + 0.006), (w, y + 0.03, z - 0.008)], 6)
    chain([p + V((0, 0.002, 0.014)) for p in slit], [0.016] * len(slit), 0.012)
    chain([p - V((0, -0.002, 0.014)) for p in slit], [0.017] * len(slit), 0.012)
    chain([p - V((0, 0.02, 0)) for p in slit], [0.0075] * len(slit), 0.006, op=cut)
    chain([p + V((0, 0.02, 0)) for p in slit], [0.011] * len(slit), 0.006, op=cut)
    WET.append((V((0, y, z)), w * 0.95))


for s in (-1, 1):                                                                                 # shoulder blades, too low
    ball((s * 0.13, 0.02, 1.70), (0.075, 0.125, 0.022), 0.03, frame((s * 0.55, 0.0, 1.0), (0, 1, 0.1)))
    cone((s * 0.185, -0.10, 1.70), (s * 0.075, 0.13, 1.745), 0.012, 0.010, 0.02)

# ---- hands: it has been told of fingers, and nobody said how many ----
def hand(wrist, palm_to, up, fingers, spread, reach, lift, curl, seed):
    """`palm_to`: from the wrist to the knuckles; `up`: the back of the hand; `lift`, `curl`: how each joint bends, radians."""
    r = random.Random(seed)
    w, f, u = V(wrist, float), unit(palm_to), unit(up)
    side = unit(np.cross(f, u))
    u = np.cross(side, f)
    long = 0.115 * reach
    ends = []
    cone(w - f * 0.02, w + f * long * 0.55, 0.033, 0.036, 0.03, (u, 0.72))
    for i in range(fingers):
        q = (i / (fingers - 1) - 0.5) * 2
        a = q * spread
        out = unit(f * math.cos(a) + side * math.sin(a))
        size = (1 - 0.20 * q * q) * r.uniform(0.92, 1.10)
        knuckle = w + f * long * 0.62 + side * q * 0.050 + out * long * 0.42 + u * 0.004
        cone(w + f * 0.02 + side * q * 0.018, knuckle, 0.020, 0.0165, 0.018)
        cone(w + u * 0.026 + side * q * 0.012, knuckle + u * 0.014, 0.0045, 0.0050, 0.008)        # the tendon over it
        ball(knuckle + u * 0.006, (0.0195, 0.0195, 0.0170), 0.012)
        RED.append((knuckle + u * 0.012, 0.024))
        p, d = knuckle, unit(out + u * math.tan(lift))
        joints = [p]
        rad = 0.0150 * size
        for j, part in enumerate((0.078, 0.058, 0.044)):
            e = p + d * part * size * reach
            cone(p, e, rad, rad * 0.88, 0.008)
            if j < 2:
                ball(e, (rad * 1.10,) * 3, 0.010)
                RED.append((e + u * 0.006, 0.016))
                for g in (-0.006, 0.0, 0.006):                                                    # creases over the joint
                    cone(e + d * g + u * rad * 1.05 - side * rad * 0.7, e + d * g + u * rad * 1.05 + side * rad * 0.7, 0.0016, 0.0016, 0.003, op=cut)
            ax = unit(np.cross(d, u))
            turn = curl * r.uniform(0.85, 1.15)
            d = unit(d * math.cos(turn) - np.cross(ax, d) * math.sin(turn))
            p, rad = e, rad * 0.90
            joints.append(p)
        JOINTS[f"finger{seed}_{i}"] = joints
        ends.append((p, d))
        # The nail, on the back of the last bone, grown too long.
        b = unit(np.cross(np.cross(d, u), d))
        s2 = unit(np.cross(d, b))
        n0 = p - d * 0.020 + b * rad * 0.80
        pts, faces = [], []
        for a_ in range(6):
            for c_ in range(7):
                x = (c_ / 6 - 0.5) * 2
                pts.append(n0 + d * (a_ / 5) * 0.036 * size + s2 * x * rad * 0.82 + b * (rad * 0.34 * (1 - x * x) - 0.0035 * (a_ / 5) ** 2))
        for a_ in range(5):
            for c_ in range(6):
                i0 = a_ * 7 + c_
                faces.append((i0, i0 + 1, i0 + 8, i0 + 7))
        HARD["nail"].append((np.array(pts), faces))
    return ends


def limb(pts, rads_, seed, k=0.035):
    """An arm with an elbow too many: bones, muscle, two tendons, a vein that wanders."""
    r = random.Random(seed)
    pts = [V(p, float) for p in pts]
    JOINTS[f"limb{seed}"] = pts
    for i in range(len(pts) - 1):
        a, b, ra, rb = pts[i], pts[i + 1], rads_[i], rads_[i + 1]
        d = b - a
        n = unit(np.cross(d, (0.3, 0.9, 0.2)))
        m = unit(np.cross(d, n))
        cone(a, b, ra * 0.72, rb * 0.80, k)
        long = np.linalg.norm(d)
        belly = a + d * 0.34
        T = np.stack([n, m, d / long], 1)
        ball(belly + n * ra * 0.34, (ra * 0.72, ra * 0.62, long * 0.27), 0.03, T)
        ball(belly - n * ra * 0.30 + m * ra * 0.2 + d * 0.06, (ra * 0.60, ra * 0.60, long * 0.23), 0.03, T)
        for q in (-1, 1):
            off = (n * q * 0.55 + m * 0.62)
            line = [on_skin(a + d * t, off, ra * 1.6, -0.0015) for t in np.linspace(0.40, 0.97, 9)]
            chain(line, np.linspace(0.0085, 0.0075, 9), 0.010)
            cone(a + d * 0.42 + (off * 0.4 + m * 0.5) * ra * 1.25, b - d * 0.06 + (off * 0.4 + m * 0.5) * rb * 1.30, 0.006, 0.005, 0.014, op=cut)
        way = [on_skin(a + d * t, m * math.cos(2.2 * t + seed) + n * math.sin(3.1 * t + seed) + V([r.uniform(-1, 1) for _ in range(3)]) * 0.12, ra * 1.7, 0.0) for t in np.linspace(0.08, 0.96, 12)]
        chain(bend(way, 3), [0.0052] * (11 * 3 + 1), 0.005)
        if i:
            ball(a, (rads_[i] * 1.14,) * 3, 0.03)
            up = unit(a - (pts[i - 1] + b) / 2)
            ball(a + up * rads_[i] * 0.55, (rads_[i] * 0.72,) * 3, 0.02)
            RED.append((a + up * rads_[i], 0.06))
            ball(a + up * rads_[i] * 0.92, (rads_[i] * 0.42,) * 3, 0.012)
            for g in range(-3, 4):                                                            # loose skin over the point of the elbow
                c = a + up * rads_[i] * 1.16 + unit(d) * g * 0.013
                x = unit(np.cross(up, d))
                cone(c - x * 0.032 - up * 0.010, c + x * 0.032 - up * 0.010, 0.0028, 0.0028, 0.005, op=cut)


FRONT = [(-0.17, -0.22, 1.66), (-0.66, -0.36, 1.98), (-0.80, -0.74, 1.02), (-0.62, -0.88, 0.225)]
limb(FRONT, (0.078, 0.052, 0.044, 0.032), 1)
hand(FRONT[-1], (0.10, -0.42, -0.62), (-0.1, -0.75, 0.5), 7, 0.85, 1.05, 0.50, 0.42, 1)
BACK_L = [(0.13, 0.50, 1.44), (0.60, 0.66, 1.74), (0.80, 0.98, 0.86), (0.62, 0.92, 0.215)]
limb(BACK_L, (0.072, 0.050, 0.043, 0.032), 2)
hand(BACK_L[-1], (0.05, -0.32, -0.62), (0.2, -0.75, 0.5), 7, 0.80, 1.0, 0.50, 0.42, 2)
BACK_R = [(-0.13, 0.50, 1.44), (-0.58, 0.78, 1.70), (-0.74, 1.06, 0.80), (-0.52, 0.86, 0.215)]
limb(BACK_R, (0.072, 0.050, 0.043, 0.032), 3)
hand(BACK_R[-1], (0.10, -0.40, -0.62), (-0.1, -0.75, 0.5), 7, 0.80, 1.0, 0.50, 0.42, 3)
STEP_L = [(0.17, -0.22, 1.66), (0.70, -0.20, 1.92), (0.86, -0.42, 1.02), (0.78, -0.62, 0.225)]
limb(STEP_L, (0.078, 0.052, 0.044, 0.032), 4)
hand(STEP_L[-1], (-0.04, -0.42, -0.62), (0.1, -0.75, 0.5), 7, 0.85, 1.05, 0.50, 0.42, 4)
# A fifth arm, smaller, from the middle of the chest. This one holds the receiver, the way it has been told one does.
FIFTH = [(0.05, -0.40, 1.52), (0.40, -0.72, 1.46), (0.42, -0.92, 1.92), (0.235, -0.865, 2.115)]
limb(FIFTH, (0.050, 0.036, 0.030, 0.024), 5, 0.028)
HOLD = hand(FIFTH[-1], (-0.55, 0.10, 0.62), (0.60, -0.50, 0.50), 6, 0.55, 0.88, -0.05, 0.55, 5)

# ---- the neck, and in the place of a head the one part of us it knows well ----
neck = bend([(0, -0.34, 1.80), (0.02, -0.40, 2.00), (-0.03, -0.36, 2.18), (-0.05, -0.42, 2.34)], 8)
chain(neck, np.interp(np.linspace(0, 1, len(neck)), (0, 0.4, 1), (0.118, 0.066, 0.085)), 0.04)
for s in (-1, 1):
    chain([p + V((s * 0.052, -0.030 + 0.03 * i / len(neck), 0)) for i, p in enumerate(neck)], [0.015] * len(neck), 0.02)
for i in range(6):                                                                            # rings of the windpipe
    c = neck[3 + i * 3] + V((0, -0.062, 0))
    cone(c - V((0.026, -0.008, 0)), c + V((0.026, 0.008, 0)), 0.0085, 0.0085, 0.010)

T = frame((-0.16, -1.0, -0.06), (0.17, 0.0, 1.0))                                              # right, up, front of the ear
E = V((-0.06, -0.52, 2.40))
S = 1.18


def ear(u, v, w=0.0):
    return E + T @ V((u, v, w)) * S


ball(ear(0.01, 0.0, -0.105), (0.158, 0.222, 0.150), 0.05, T)                                   # what it grows out of
ball(ear(-0.022, 0.030, 0.000), (0.172, 0.262, 0.046), 0.03, T)                                   # its plate
ball(ear(0.012, 0.02, 0.066), (0.135, 0.215, 0.054), 0.035, T, cut)                            # hollowed
helix = bend([ear(0.030, -0.035, 0.012), ear(0.085, 0.030, 0.030), ear(0.125, 0.135, 0.044), ear(0.078, 0.238, 0.052), ear(-0.030, 0.268, 0.058), ear(-0.130, 0.205, 0.058),
              ear(-0.172, 0.075, 0.050), ear(-0.158, -0.070, 0.040), ear(-0.110, -0.180, 0.024)], 6)
chain(helix, np.interp(np.linspace(0, 1, len(helix)), (0, 0.2, 0.5, 0.8, 1), (0.014, 0.026, 0.032, 0.029, 0.022)), 0.016)
chain(bend([ear(0.108, 0.060, 0.004), ear(0.104, 0.135, 0.008), ear(0.062, 0.212, 0.012), ear(-0.030, 0.240, 0.014), ear(-0.105, 0.190, 0.014), ear(-0.140, 0.100, 0.010)], 6), [0.030] * 31, 0.02)    # skin up to the rim
inner = [ear(-0.112, 0.055, 0.020), ear(-0.115, -0.040, 0.026), ear(-0.082, -0.118, 0.028), ear(-0.030, -0.150, 0.030)]
chain(bend([ear(-0.058, 0.185, 0.012)] + inner, 6), [0.024] * 25, 0.022)                        # the antihelix, forked at its top
chain(bend([ear(0.030, 0.150, 0.006), ear(-0.040, 0.108, 0.014), ear(-0.105, 0.050, 0.020)], 6), [0.019] * 13, 0.022)
ball(ear(-0.022, -0.146, 0.040), (0.040, 0.032, 0.030), 0.025, T)                              # antitragus
ball(ear(0.098, -0.050, 0.036), (0.036, 0.058, 0.038), 0.030, T)                               # tragus
ball(ear(-0.058, -0.248, 0.010), (0.078, 0.082, 0.032), 0.035, T)                              # the lobe
for q, (u, w_) in enumerate(((-0.10, 0.030), (-0.035, 0.022), (0.035, 0.026), (0.10, 0.020))):   # behind it: folds from the rim down to the neck, a vein beside each
    fold, vein = [], []
    for t in np.linspace(0, 1, 12):
        c = ear(u * (1 - 0.55 * t) + 0.012 * math.sin(5 * t + q), 0.13 - 0.34 * t, -0.090)
        if F[tuple(int(round(g)) for g in (c - LO) / STEP)] > -0.02:
            continue
        fold.append(on_skin(c, T @ V((u * 1.5, 0.45 - 0.7 * t, -1.0)), 0.30, -0.006))
        vein.append(on_skin(c + T @ V((0.028 + 0.012 * math.sin(9 * t + q), 0, 0)), T @ V((u * 1.5 + 0.2, 0.45 - 0.7 * t, -1.0)), 0.30, 0.0))
    chain(fold, [w_ * (0.6 + 0.4 * math.sin(3.0 * t)) * 0.62 for t in np.linspace(0.1, 1, len(fold))], 0.018)
    chain(bend(vein, 3), [0.0045] * (3 * len(vein)), 0.005)
for q in (0.4, 0.9, 1.5, 2.2):                                                                 # the skin gathers where it joins the neck
    fold = [c for c in bend([ear(0.10, -0.18 - 0.03 * q, -0.02 - 0.05 * q), ear(0.02, -0.27 - 0.012 * q, 0.0 - 0.05 * q), ear(-0.08, -0.29, -0.03 - 0.05 * q)], 5)
            if F[tuple(int(round(g)) for g in (c - LO) / STEP)] < 0.012]
    chain(fold, [0.010] * len(fold), 0.014)
# Where the hole should be is a mouth. It knew that people have one, and that it is near the telephone.
M = V((0.012, -0.012))
chain([ear(M[0], M[1], w) for w in (0.09, 0.02, -0.06, -0.12)], (0.092, 0.079, 0.074, 0.050), 0.018, op=cut)
lips = [ear(M[0] + 0.077 * math.cos(a) * (1 + 0.10 * math.cos(2 * a)), M[1] + 0.070 * math.sin(a) + 0.004 * math.sin(5 * a), 0.012 + 0.008 * math.sin(2 * a)) for a in np.linspace(0, 2 * math.pi, 29)]
chain(lips, [0.0165 + 0.0022 * math.sin(3 * j) for j in range(29)], 0.010)
for j in range(30):                                                                             # lips crack
    a = j / 30 * 2 * math.pi + 0.05 * math.sin(j * 5)
    d = V((math.cos(a), math.sin(a)))
    cone(ear(M[0] + d[0] * 0.060, M[1] + d[1] * 0.055, 0.022), ear(M[0] + d[0] * 0.090, M[1] + d[1] * 0.083, 0.030), 0.0011, 0.0016, 0.003, op=cut)
tongue = bend([ear(0.012, -0.055, -0.10), ear(0.014, -0.040, -0.055), ear(0.010, -0.040, -0.020), ear(0.004, -0.058, 0.008)], 6)
chain(tongue, np.interp(np.linspace(0, 1, len(tongue)), (0, 0.6, 1), (0.044, 0.042, 0.022)), 0.004, (T[:, 1], 0.45))
WET.append((ear(M[0], M[1], 0.0), 0.085))
TONGUE = [(p, 0.040) for p in tongue]
for row, (n, z, sign) in enumerate(((13, -0.006, 1), (13, -0.006, -1), (12, -0.044, 1), (12, -0.048, -1))):   # two rows, both human, neither matching
    for i in range(n):
        a = math.pi * (0.10 + 0.80 * (i + 0.5) / n) * sign
        size = (0.92 + 0.35 * abs(math.sin(a)) ** 4) * R.uniform(0.86, 1.10)
        c = V((M[0] + 0.0720 * math.cos(a), M[1] + 0.0650 * math.sin(a)))
        inwards = -V((math.cos(a), math.sin(a)))
        across = V((-inwards[1], inwards[0]))
        tilt = R.uniform(-0.12, 0.12)
        inwards = inwards * math.cos(tilt) + across * math.sin(tilt)
        across = V((-inwards[1], inwards[0]))
        pts, faces = [], []
        rows = ((0.0, 0.66, 0.62), (0.25, 0.86, 0.72), (0.6, 1.0, 0.70), (0.85, 0.96, 0.46), (1.0, 0.80, 0.20))
        for t, wide, deep in rows:
            for q in range(10):
                g = 2 * math.pi * q / 10
                x, y = math.copysign(abs(math.cos(g)) ** 0.7, math.cos(g)) * wide * 0.0078 * size, math.copysign(abs(math.sin(g)) ** 0.7, math.sin(g)) * deep * 0.0062 * size
                uv = c + inwards * (t * 0.0265 * size) + across * x
                pts.append(ear(uv[0], uv[1], z + y))
        for t in range(len(rows) - 1):
            for q in range(10):
                faces.append((t * 10 + q, t * 10 + (q + 1) % 10, t * 10 + 10 + (q + 1) % 10, t * 10 + 10 + q))
        faces.append(tuple(40 + q for q in range(10)))
        HARD["tooth"].append((np.array(pts), faces))


# ---- brass: the receiver in its fifth hand, and what it has been given to wear ----
def turned(at, axis, prof, n=28):
    """A body of revolution: (radius, along) from `at`."""
    d = unit(axis)
    x = unit(np.cross(d, (0.31, 0.2, 0.9)))
    y = np.cross(d, x)
    pts = [V(at) + d * z + (x * math.cos(g) + y * math.sin(g)) * r for r, z in prof for g in [2 * math.pi * q / n for q in range(n)]]
    faces = [(j * n + q, j * n + (q + 1) % n, j * n + n + (q + 1) % n, j * n + n + q) for j in range(len(prof) - 1) for q in range(n)]
    return np.array(pts), faces


def ring(at, axis, big, small, n=26, m=9):
    d = unit(axis)
    x = unit(np.cross(d, (0.31, 0.2, 0.9)))
    y = np.cross(d, x)
    pts, faces = [], []
    for i in range(n):
        g = 2 * math.pi * i / n
        o = x * math.cos(g) + y * math.sin(g)
        for j in range(m):
            h = 2 * math.pi * j / m
            pts.append(V(at) + o * (big + small * math.cos(h)) + d * small * math.sin(h))
            faces.append((i * m + j, i * m + (j + 1) % m, ((i + 1) % n) * m + (j + 1) % m, ((i + 1) % n) * m + j))
    return np.array(pts), faces


def hair(at, way, long, thick, seed):
    q = random.Random(seed)
    way = unit(way)
    droop = V((q.uniform(-0.3, 0.3), q.uniform(-0.3, 0.3), -0.75))
    pts = [V(at) + way * long * t + droop * long * t * t * 0.6 for t in (0, 0.3, 0.6, 1.0)]
    n1 = unit(np.cross(way, (0.3, 0.5, 0.8)))
    n2 = np.cross(way, n1)
    rows = [p + (n1 * math.cos(g) + n2 * math.sin(g)) * thick * w for p, w in zip(pts, (1, 0.9, 0.7, 0.15)) for g in (0, 2.1, 4.2)]
    HARD["hair"].append((np.array(rows), [(j * 3 + i, j * 3 + (i + 1) % 3, j * 3 + 3 + (i + 1) % 3, j * 3 + 3 + i) for j in range(3) for i in range(3)]))


for i in range(150):                                                                            # what grows in old ears
    a, b = R.gauss(0.35, 0.75), R.uniform(0.92, 1.35)
    hair(ear(M[0] + 0.088 * math.cos(a) * b, M[1] + 0.080 * math.sin(a) * b, 0.012 + 0.030 * max(0, math.cos(a)) * (b - 0.8)), T @ V((-0.3 * math.cos(a), R.uniform(-0.3, 0.5), 1)), R.uniform(0.018, 0.055), 0.00055, i)

hold = np.mean([p for p, d in HOLD], 0) * 0.55 + (V(FIFTH[-1]) + unit((-0.55, 0.10, 0.62)) * 0.085) * 0.45
goal = ear(0.14, -0.045, 0.085)
way = unit(goal - hold)
HARD["brass"].append(turned(hold - way * 0.080, way, [(0.001, 0), (0.017, 0.002), (0.021, 0.010), (0.019, 0.060), (0.022, 0.105), (0.040, 0.135), (0.047, 0.155), (0.047, 0.166), (0.040, 0.170), (0.020, 0.162), (0.001, 0.160)]))
back = hold - way * 0.080
# Its cord is torn off: it leads nowhere, and whips behind when the thing runs.
CORD = bend([back, back + V((0.05, -0.03, -0.10)), (0.35, -0.83, 1.72), (0.33, -0.78, 1.42), (0.36, -0.80, 1.12)], 9)
HARD["cord"] += [turned(a, b - a, [(0.0052, 0), (0.0052, np.linalg.norm(b - a) * 1.04)], 8) for a, b in zip(CORD[:-1], CORD[1:])]
for i in range(9):                                                                              # the wires in it, fanned out where it tore
    g = 0.7 * i
    end = CORD[-1] + V((0.030 * math.cos(g), 0.030 * math.sin(g), -0.035 - 0.02 * (i % 3)))
    HARD["brass"].append(turned(CORD[-1], end - CORD[-1], [(0.0013, -0.004), (0.0013, np.linalg.norm(end - CORD[-1]))], 5))
JOINTS["cord"], JOINTS["spine"], JOINTS["neck"] = CORD, spine, neck
JOINTS["mouth"] = [ear(M[0], M[1], 0.01), ear(M[0] + 0.077, M[1], 0.01), ear(M[0], M[1] + 0.070, 0.01), ear(M[0], M[1], 0.11)]     # its middle, right, up, front
for i, (u, v, big) in enumerate(((-0.100, -0.262, 0.019), (-0.072, -0.292, 0.024), (-0.034, -0.300, 0.017), (-0.165, 0.090, 0.018), (-0.160, 0.130, 0.018), (-0.147, 0.168, 0.018), (-0.126, 0.205, 0.021))):
    HARD["brass"].append(ring(ear(u * 1.03, v * 1.02 - (big * 0.75 if i < 3 else 0), 0.030 if i > 2 else 0.012), T[:, 0] + T[:, 1] * 0.3 * (i % 3) if i < 3 else T @ unit((v, -u, 0.25 * (i % 2))), big, 0.0028))


# ---- out of the field ----
F = ndimage.gaussian_filter(F, 0.55)
P, tris, N, _ = marching_cubes(F, 0.0, spacing=(STEP,) * 3)
P = P + LO
# Only the one body: specks left by the cuts go.
from scipy.sparse import coo_matrix                       # noqa: E402
from scipy.sparse.csgraph import connected_components     # noqa: E402
_, lab = connected_components(coo_matrix((np.ones(len(tris) * 2), (np.r_[tris[:, 0], tris[:, 1]], np.r_[tris[:, 1], tris[:, 2]])), shape=(len(P),) * 2), directed=False)
keep = lab == np.bincount(lab).argmax()
new = np.cumsum(keep) - 1
tris = new[tris[keep[tris].all(1)]]
P = P[keep]


def soft(places):
    out = np.zeros(len(P), np.float32)
    for c, r in places:
        out = np.maximum(out, np.exp(-((P - c) ** 2).sum(1) / (r * r)))
    return out


# How thick the flesh is under each point, for the light that comes through the rim of the ear.
inside = np.maximum(0, -F)
deep = ndimage.maximum_filter(inside, size=5)
idx = tuple(np.clip(((P - LO) / STEP).astype(int).T, 0, V(SIZE)[:, None] - 1))
np.savez_compressed(sys.argv[1] + "/Guess.npz", P=P.astype(np.float32), F=tris.astype(np.int32), red=soft(RED), wet=np.clip(soft(WET) + soft(TONGUE), 0, 1), tongue=soft(TONGUE),
                    mouth=soft([(ear(M[0], M[1], -0.06), 0.085)]), deep=deep[idx], ear=soft([(ear(0, 0, 0.0), 0.30)]), lips=soft([(p, 0.022) for p in lips]),
                    **{f"J_{k}": np.array(v, np.float32) for k, v in JOINTS.items()},
                    **{f"{k}_P": np.concatenate([p for p, _ in v]) for k, v in HARD.items()},
                    **{f"{k}_F": np.array([list(f) + [-1] * (10 - len(f)) for i, (_, fs) in enumerate(v) for f in [tuple(x + sum(len(q) for q, _ in v[:i]) for x in f) for f in fs]], np.int32) for k, v in HARD.items()})
print(len(P), "points", P.min(0).round(2), P.max(0).round(2))
