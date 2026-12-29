"""Slimes (docs/design/dungeon-monsters.md): see-through bodies with what they ate still hanging in them. The skin is one closed shell, the bones
are a real skeleton (BodyParts3D, CC BY 4.0) come apart at its joints, each bone hanging by itself so it drifts and lags as the slime moves.

  python3 tools/monsters/slime.py <cube|ooze|tar> <out.npz> [step] [--rough] [--game]"""
import math
import random
import sys

import numpy as np
from scipy import ndimage

import sculpt
from sculpt import V, ball, begin, bend, bone, cone, frame, hard, near, save, turned, unit

KIND, OUT = sys.argv[1:3]
BONES = "/mnt/project-files/shared-monsters/skeleton/HumanSkeleton.npz"
R = random.Random({"cube": 21, "ooze": 8, "tar": 5}[KIND])
Q = np.random.RandomState(R.randrange(9999))
GAME = "--game" in sys.argv
STEP = float(sys.argv[3]) if len(sys.argv) > 3 and sys.argv[3][0] != "-" else 0.012
begin((-1.75, -1.75, -0.03), (1.75, 1.75, 2.45), STEP)


def smooth(size, seed, shape):
    g = np.random.RandomState(seed).uniform(-1, 1, [int(n * STEP / size) + 4 for n in shape]).astype(np.float32)
    return ndimage.zoom(g, [n / (m - 3) for n, m in zip(shape, g.shape)], order=3)[:shape[0], :shape[1], :shape[2]]


ARMS = []
HALF = V((0.98, 0.98, 1.02))
if KIND == "cube":
    s, p = near((-1.7, -1.7, 0), (1.7, 1.7, 2.4), 0)
    z = np.clip(p[..., 2] / 2.04, 0, 1)
    k = 1 + 0.085 * (1 - z) ** 2.2 - 0.030 * z                             # it stands in its own weight: wider at the foot, slack at the shoulders
    lean = 0.05 * np.sin(z * 2.2)
    q = np.stack([np.abs((p[..., 0] - lean) / k), np.abs(p[..., 1] / k), np.abs(p[..., 2] - 1.02 + 0.045 * (p[..., 0] ** 2 + p[..., 1] ** 2 < 0.7) * 0)], -1)
    r = 0.20
    d = q - (HALF - r)
    sdf = np.linalg.norm(np.maximum(d, 0), axis=-1) + np.minimum(d.max(-1), 0) - r
    w = smooth(0.55, 3, sdf.shape) * 0.030 + smooth(0.22, 4, sdf.shape) * 0.009
    dip = 0.055 * np.exp(-((p[..., 0] - 0.1) ** 2 + (p[..., 1] + 0.05) ** 2) / 0.35) * (p[..., 2] > 1.0)                    # its top sinks in the middle
    F0 = sdf + w + dip
    sculpt.F[s] = np.minimum(sculpt.F[s], F0)
    for i in range(18):                                                   # a skirt that creeps ahead of it
        a = 2 * math.pi * i / 18 + R.uniform(-0.1, 0.1)
        e = V((max(-1, min(1, 1.45 * math.cos(a))), max(-1, min(1, 1.45 * math.sin(a))), 0)) * 1.02
        ball(e + V((0, 0, 0.02)), (R.uniform(0.14, 0.30), R.uniform(0.14, 0.30), R.uniform(0.04, 0.075)), 0.16)
else:
    big = 1.0 if KIND == "ooze" else 1.05
    if KIND == "ooze":
        ball((0, 0.1, 0.42), (0.85, 0.78, 0.50), 0.05)
        ball((0.05, -0.12, 0.80), (0.50, 0.46, 0.42), 0.30)
    else:                                                                 # it wears whoever it ate: head, shoulders, a back bent over long arms
        ball((0, 0.20, 0.26), (0.80, 0.74, 0.34), 0.05)
        ball((0, 0.12, 0.66), (0.50, 0.46, 0.46), 0.26)
        ball((0, 0.04, 1.06), (0.40, 0.33, 0.40), 0.20)
        for q in (-1, 1):
            ball((0.27 * q, 0.02, 1.24), (0.21, 0.20, 0.17), 0.14)
        cone((0, 0.0, 1.30), (0, -0.20, 1.52), 0.17, 0.16, 0.10)
        ball((0, -0.18, 1.56), (0.160, 0.160, 0.205), 0.09)
        ball((0, -0.27, 1.690), (0.120, 0.080, 0.045), 0.05)               # it hangs over the brow like a hood, and drips past the cheeks
        for q in (-1, 1):
            cone((0.098 * q, -0.315, 1.68), (0.108 * q, -0.300, 1.44), 0.022, 0.012, 0.03)
    n = 9 if KIND == "ooze" else 11
    for i in range(n):                                                    # it runs out along the floor, flat as spilt oil at its rim
        a = 2 * math.pi * (i + R.uniform(-0.35, 0.35)) / n
        long = R.uniform(0.85, 1.35)
        if KIND == "tar" and math.sin(a + 0.3) < -0.3:
            long *= 0.72                                                  # clear of its own hands
        line = bend([(0.4 * math.cos(a), 0.4 * math.sin(a), 0.16), (0.75 * math.cos(a + 0.15), 0.75 * math.sin(a + 0.15), 0.055), (long * math.cos(a + 0.3), long * math.sin(a + 0.3), 0.030)], 6)
        for j, p in enumerate(line):
            q = j / (len(line) - 1)
            ball(p, (0.30 - 0.12 * q, 0.30 - 0.12 * q, 0.16 - 0.115 * q), 0.12)
    if KIND == "tar":                                                     # arms of it, long and heavy, that sag and drip from the elbow and the end
        for q in (1, -1):
            line = bend([(0.14 * q, 0.0, 1.24), (0.40 * q, -0.02, 1.27), (0.72 * q, -0.14, 1.07), (0.91 * q, -0.40, 0.84), (0.93 * q, -0.70, 0.62), (0.88 * q, -0.97, 0.46)], 8)
            t = np.linspace(0, 1, len(line))
            rad = np.interp(t, (0, 0.2, 0.42, 0.55, 0.72, 0.92, 1), (0.16, 0.165, 0.105, 0.120, 0.090, 0.125, 0.105)) + 0.008 * np.sin(t * 17 + q)
            sp, pp = near(line.min(0) - 0.2, line.max(0) + 0.2, 0.1)
            d = np.full(pp.shape[:3], 9.0)
            for p, q_, ra, rb in zip(line[:-1], line[1:], rad[:-1], rad[1:]):
                ab = q_ - p
                w = np.clip(((pp - p) @ ab) / (ab @ ab), 0, 1)
                d = np.minimum(d, np.linalg.norm(pp - p - w[..., None] * ab, axis=-1) - (ra + (rb - ra) * w))
            sculpt.add(sp, d, 0.070)
            for k in (-0.55, 0.0, 0.55):                                  # three thick fingers, melting
                c, way = line[-1], V((0.12 * q + 0.55 * k, -1.0, -0.10))
                f_ = [c, c + way * 0.13 + V((0, 0, 0.02)), c + way * 0.24 + V((0, 0, -0.045)), c + way * 0.29 + V((0, 0, -0.075))]
                for p, q_, ra, rb in zip(f_[:-1], f_[1:], (0.060, 0.046, 0.036), (0.046, 0.036, 0.020)):
                    cone(p, q_, ra, rb, 0.030)
            for k in (0.36, 0.48, 0.66):                                  # what drips from its underside hangs in threads
                p = line[int(k * (len(line) - 1))]
                n_ = R.uniform(0.025, 0.055)                            # (short: when the arm goes up they go with it)
                cone(p - V((0, 0, rad[int(k * (len(line) - 1))] * 0.6)), p - V((0, 0, n_ + 0.03)), 0.034, 0.016, 0.035)
                ball(p - V((0, 0, n_ + 0.04)), (0.021, 0.021, 0.026), 0.016)
            ARMS.append((line, rad))
    sculpt.F += smooth(0.40, 3, sculpt.F.shape) * 0.030 + smooth(0.15, 5, sculpt.F.shape) * 0.012
for i in range(26 if KIND == "cube" else 40):                              # where it runs down itself
    a = R.uniform(0, 2 * math.pi)
    o = V((math.cos(a), math.sin(a), 0))
    z = R.uniform(0.5, 1.9) if KIND == "cube" else R.uniform(0.3, 0.9)
    p = sculpt.on_skin(V((0, 0, z)), o, 1.7, -0.012)
    long = R.uniform(0.10, 0.42)
    q = sculpt.on_skin(V((0, 0, max(0.06, z - long))), o, 1.7, -0.006)
    if math.hypot(p[0], p[1]) > math.hypot(q[0], q[1]) + 0.10:            # it began on an arm: nothing runs down through the air
        continue
    cone(p, q, 0.010, 0.026, 0.035)
    ball(q, (0.032, 0.032, 0.040), 0.030)
sculpt.F[:, :, :int(0.03 / STEP)] = np.maximum(sculpt.F[:, :, :int(0.03 / STEP)], 0.02)


def room(c):
    """How far inside the slime a place is."""
    i = tuple(int(np.clip(round(x), 0, n - 1)) for x, n in zip((V(c) - sculpt.LO) / STEP, sculpt.SIZE))
    return -sculpt.F[i]


# ---------------------------------------------------------------- what it ate
def spin(v, a):
    return np.stack([turned(e, v, a) for e in np.eye(3)], 1)


BITS = {}


def bit(name, *_):
    """The bone one drifting thing hangs on, at its middle: found once all of it is there."""
    P = _[-1]
    BITS.setdefault("Bit" + name[0].upper() + name[1:], []).append(P)
    return "Bit" + name[0].upper() + name[1:]


def eat(place, turn, seed, loose=0.05, size=1.0, only=None, skip=(), to=None):
    """The skeleton, limb by limb, hung so in the slime. `loose`: how far the joints have let go."""
    g = np.load(BONES)
    q = np.random.RandomState(seed)
    names = [str(n) for n in g["names"]]
    side = lambda n: n[-1] if n[-2:-1] == "_" else ""
    has = lambda n, *w: any(k in n for k in w)

    def group(n):
        if n.startswith("sesamoid"):
            return "foot" + ("L" if "left" in n else "R")
        if has(n, "finger", "metacarpal", "thumb", "scaphoid", "lunate", "triquet", "pisiform", "trapez", "capitate", "hamate"):
            return "hand" + side(n)
        if has(n, "toe", "metatarsal", "calcaneus", "talus", "navicular", "cuneiform", "cuboid"):
            return "foot" + side(n)
        for a, b in (("radius", "fore"), ("ulna", "fore"), ("humerus", "arm"), ("femur", "thigh"), ("patella", "shank"), ("tibia", "shank"), ("fibula", "shank"), ("clavicle", "chest"), ("scapula", "blade")):
            if n.startswith(a):
                return b + (side(n) if b != "chest" else "")
        if has(n, "rib", "cartilage", "sternum", "manubrium", "xiphoid") or (n[0] == "T" and n[1:].isdigit()):
            return "chest"
        if n[0] == "L" and n[1:].isdigit() or has(n, "hip", "sacrum", "coccyx"):
            return "hips"
        if n[0] == "C" and n[1:].isdigit():
            return "neck"
        if n == "mandible" or n.startswith("tooth_D"):
            return "jaw"
        return "skull"
    parts = {}
    for n in names:
        parts.setdefault(group(n), []).append(n)
    mid = lambda n: g["P_" + n].mean(0)
    end = lambda n, top: g["P_" + n][g["P_" + n][:, 2].argsort()[-40:] if top else g["P_" + n][:, 2].argsort()[:40]].mean(0)
    # joint: parent, where it turns, how far it has turned about x (nod), y (roll), z (twist)
    J = {"chest": ("", mid("T8"), (0, 0, 0)), "hips": ("chest", mid("L1"), (0.35, 0.10, 0.25)), "neck": ("chest", mid("C7"), (-0.25, 0.15, 0)), "skull": ("neck", mid("C1"), (-0.40, 0.25, 0.45)), "jaw": ("skull", end("mandible", True), (0.45, 0, 0))}
    for s, k in (("L", 1), ("R", -1)):
        up = 1 if s == "L" else 0
        J["blade" + s] = ("chest", mid("clavicle_" + s), (0, 0.1 * k, 0))
        J["arm" + s] = ("chest", end("humerus_" + s, True), ((-1.9, -0.5 * k, 0.3) if up else (-0.6, 0.75 * k * -1, 0.2)))
        J["fore" + s] = ("arm" + s, end("humerus_" + s, False), (-0.9, 0, 0.3 * k) if up else (-1.1, 0, 0))
        J["hand" + s] = ("fore" + s, end("radius_" + s, False), (-0.5, 0.2, 0))
        J["thigh" + s] = ("hips", end("femur_" + s, True), (-1.15, -0.25 * k, 0) if up else (-0.45, -0.35 * k, 0.2))
        J["shank" + s] = ("thigh" + s, end("femur_" + s, False), (1.35, 0, 0) if up else (0.95, 0, 0))
        J["foot" + s] = ("shank" + s, end("tibia_" + s, False), (0.5, 0.2 * k, 0))
    T = {}

    def way(j):
        if j not in T:
            par, c, (a, b, z) = J[j]
            c = V(c, float)
            M = spin((0, 0, 1), z) @ spin((0, 1, 0), b) @ spin((1, 0, 0), a) @ spin(unit(q.normal(size=3)), q.uniform(0, 0.25))
            P0, t0 = way(par) if par else (turn, V(place) - turn @ (c * size))
            away = q.normal(0, loose, 3)
            T[j] = (P0 @ M, P0 @ (c * size) + t0 - P0 @ M @ (c * size) + away)
        return T[j]
    tone, left = [], 0
    if to is not None:                                                     # the middle of the first of them stands just there
        M, t = way(only[0])
        to = V(to) - np.concatenate([g["P_" + n].astype(float) * size @ M.T + t for n in parts[only[0]]]).mean(0)
    for j, ns in parts.items():
        if (only and j not in only) or j in skip or j not in J:
            continue
        M, t = way(j)
        t = t if to is None else t + to
        for n in ns:
            P = g["P_" + n].astype(float) * size @ M.T + t
            if KIND != "tar" and room(P.mean(0)) < 0.045:
                left += 1
                continue
            if KIND == "tar":                                                # nobody sees into it: only what breaks its skin is there
                if P[:, 2].mean() < 0.03:
                    continue
                P[:, 2] += max(0.0, 0.004 - P[:, 2].min())                    # it lies on the floor, not in it
                if room(P[P[:, 1].argmin()]) > 0.004 and min(room(q_) for q_ in P[::max(1, len(P) // 60)]) > 0.004:
                    continue
            hard("oldbone", P, g["F_" + n].tolist(), bit(f"{j}{seed}" if KIND == "tar" else j, V(place) if j == "chest" else None, t, M, J[j][1] * size, P))
            tone.append(np.full(len(P), q.uniform(0, 1)))
    print("bones outside, left out:", left)
    return np.concatenate(tone) if tone else np.zeros(0)


TONE = []
if KIND == "cube":
    TONE.append(eat((0.10, -0.12, 1.24), spin((0, 0, 1), 0.35) @ spin((1, 0, 0), 0.30) @ spin((0, 1, 0), 0.22), 3, 0.012, 0.98))
elif KIND == "ooze":
    TONE.append(eat((0.05, -0.15, 0.62), spin((0, 0, 1), 0.7) @ spin((1, 0, 0), 1.2), 5, 0.02, 0.9, only=("skull", "jaw", "neck", "chest", "armR", "foreR", "handR", "armL")))
else:
    TONE.append(eat((0.02, -0.200, 1.10), spin((0, 0, 1), 0.20) @ spin((1, 0, 0), 0.10), 6, 0.004, 0.95, only=("chest",)))
    TONE.append(eat((0.0, -0.225, 1.50), spin((0, 1, 0), 0.16), 9, 0.002, 1.12, only=("skull", "jaw"), to=(0.004, -0.318, 1.556)))
    for at_, how, seed, what in (((0.52, -0.52, 0.17), spin((0, 0, 1), 0.9) @ spin((1, 0, 0), 1.5), 4, ("armL", "foreL", "handL")), ((-0.62, 0.34, 0.20), spin((0, 0, 1), -0.8) @ spin((1, 0, 0), 1.2), 7, ("chest", "skull")),
                                 ((-0.42, -0.62, 0.10), spin((0, 0, 1), 2.1) @ spin((1, 0, 0), 1.4), 11, ("thighR", "shankR"))):
        TONE.append(eat(at_, how, seed, 0.01, 0.95, only=what))


ON = ""


def sword(at, T, long=0.86):
    prof = [(-1, 0), (-0.25, 1), (0, 0.55), (0.25, 1), (1, 0), (0.25, -1), (0, -0.55), (-0.25, -1)]
    pts, faces = [], []
    for i, t in enumerate(np.linspace(0, 1, 40)):
        w = 0.026 * (1 - 0.25 * t) * (1 if t < 0.93 else (1 - t) / 0.07 + 0.02) + 0.0012 * math.sin(i * 2.7) * (R.random() < 0.4)
        pts += [(a * w, b * 0.0042 * (1 if t < 0.97 else 0.4), 0.10 + long * t) for a, b in prof]
    faces = [(i * 8 + k, i * 8 + (k + 1) % 8, i * 8 + 8 + (k + 1) % 8, i * 8 + 8 + k) for i in range(39) for k in range(8)]
    hard("steel", V(pts) @ T.T + at, faces, ON)
    g = bend([(-0.115, 0, 0.112), (-0.05, 0, 0.098), (0.05, 0, 0.098), (0.115, 0, 0.112)], 6)
    sculpt.tube("steel", g @ T.T + at, 0.0095, 10, ON)
    sculpt.lathe("grip", at + T @ V((0, 0, -0.04)), T[:, 2], [(0.013 + 0.0022 * (i % 2), 0.013 * i / 1.2) for i in range(13)], 14, ON)
    sculpt.lathe("steel", at + T @ V((0, 0, -0.075)), T[:, 2], [(0.002, 0), (0.016, 0.004), (0.024, 0.016), (0.022, 0.030), (0.012, 0.040)], 18, ON)


def helm(at, T):
    prof = [(0.150, -0.02), (0.146, 0.0), (0.128, 0.012), (0.121, 0.03), (0.119, 0.08), (0.106, 0.13), (0.075, 0.168), (0.030, 0.188), (0.004, 0.192)]
    inner = [(r - 0.004, z - 0.002) for r, z in prof[::-1]]
    sculpt.lathe("steel", at, T[:, 2], prof + inner, 48, ON)
    for k in range(16):
        a = 2 * math.pi * k / 16
        c = at + T @ V((0.1225 * math.cos(a), 0.1225 * math.sin(a), 0.030))
        sculpt.lathe("steel", c, T @ V((math.cos(a), math.sin(a), 0)), [(0.0055, -0.002), (0.005, 0.002), (0.0025, 0.004), (0.0004, 0.0045)], 8, ON)


if KIND == "cube":
    ON = bit("sword", V([(-0.48, -0.30, 0.55), (-0.30, -0.20, 1.2)]))
    sword(V((-0.48, -0.30, 0.55)), spin((0, 1, 0), 0.45) @ spin((1, 0, 0), -0.35) @ spin((0, 0, 1), 0.5))
    ON = bit("helm", V([(0.52, -0.45, 0.50), (0.52, -0.40, 0.40)]))
    helm(V((0.52, -0.45, 0.50)), spin((1, 0, 0), 2.3) @ spin((0, 1, 0), 0.5))
if KIND == "tar":                                                          # each on a bone of its own: it lies down when the tar runs flat, and comes loose
    for name, at, make, *how in (("sword", (0.16, 0.10, 1.62), sword, spin((0, 1, 0), 0.42) @ spin((1, 0, 0), math.pi - 0.55)),       # in its back, to the hilt: it never noticed
                                 ("helm", (-0.30, -0.04, 1.36), helm, spin((0, 1, 0), -0.55) @ spin((1, 0, 0), 2.6)),              # and what somebody wore, sunk in the shoulder
                                 ("blade", (0.34, 0.62, 0.26), sword, spin((0, 1, 0), -1.0) @ spin((1, 0, 0), -0.7), 0.6)):
        ON = "Bit" + name.capitalize()
        k = len(sculpt.HARD)
        make(V(at), *how)
        bit(name, np.concatenate([V(h[1]) for h in sculpt.HARD[k:]]))
if KIND != "tar":
    for i in range(46 if KIND == "cube" else 16):                          # coins and buttons sink slowest-moving of all: they lie deep
        for _ in range(60):
            c = V((R.uniform(-0.85, 0.85), R.uniform(-0.85, 0.85), 0.05 + abs(R.gauss(0, 0.22))))
            if room(c) > 0.05:
                break
        T = frame(Q.normal(size=3), Q.normal(size=3))
        sculpt.lathe("coin", c, T[:, 2], [(0.0005, -0.0012), (0.0125, -0.0012), (0.0138, -0.0016), (0.0142, 0), (0.0138, 0.0016), (0.0125, 0.0012), (0.0005, 0.0012)], 22, "Body")
for i in range({"cube": 420, "ooze": 260, "tar": 0}[KIND] // (3 if GAME else 1)):               # bubbles, in strings that go up from what is being digested
    if i % 14 == 0:
        o = V((R.uniform(-0.8, 0.8), R.uniform(-0.8, 0.8), R.uniform(0.1, 1.2)))
    c = o + V((R.gauss(0, 0.05), R.gauss(0, 0.05), (i % 14) * R.uniform(0.02, 0.07)))
    r = min(0.030, 0.0045 * math.exp(R.gauss(0, 0.65)))
    if room(c) < r + 0.02:
        continue
    n, m = (6, 5) if GAME else (12, 9)
    pts = [c + r * V((math.sin(math.pi * j / (m - 1)) * math.cos(2 * math.pi * k / n), math.sin(math.pi * j / (m - 1)) * math.sin(2 * math.pi * k / n), math.cos(math.pi * j / (m - 1)) * 0.92)) for j in range(m) for k in range(n)]
    hard("bubble", pts, [(j * n + k, j * n + (k + 1) % n, j * n + n + (k + 1) % n, j * n + n + k)[::-1] for j in range(m - 1) for k in range(n)], "Body")
# ---------------------------------------------------------------- its bones: a net of points all through it, which only shift
bone("Body", "", (0, 0, 0.1), (0, 0, 0.5), 0.05, 0.05, 0.2)
top = {"cube": 2.10, "ooze": 1.35, "tar": 1.80}[KIND]
wide = {"cube": 1.10, "ooze": 1.30, "tar": 1.30}[KIND]
GX, GY, GZ = np.linspace(-wide, wide, 4), np.linspace(-wide, wide, 4), np.linspace(0, top, 4)
NODES = [(i, j, k) for k in range(4) for j in range(4) for i in range(4)]
for i, j, k in NODES:
    p = V((GX[i], GY[j], GZ[k]))
    bone(f"Net{i}{j}{k}", "Body", p, p + V((0, 0, 0.05)), 0.02, 0.02, 0.1)
for name, ps in BITS.items():
    P_ = np.concatenate(ps)
    c = (P_.min(0) + P_.max(0)) / 2
    long_ = np.linalg.svd(P_[::7] - P_[::7].mean(0) if len(P_) > 40 else P_ - P_.mean(0), full_matrices=False)[2][0]
    bone(name, "Body", c, c + long_ * 0.06, 0.01, 0.01, 0.01)               # it points the way the thing is long, so that can be laid down flat
AN = 6
for a, (line, rad) in enumerate(ARMS):
    far = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))]
    at = np.linspace(0.14 * far[-1], far[-1], AN + 1)
    J_ = np.stack([np.interp(at, far, line[:, q]) for q in range(3)], 1)
    for q in range(AN):
        bone(f"Whip{a + 1}_{q + 1}", f"Whip{a + 1}_{q}" if q else "Body", J_[q], J_[q + 1], float(np.interp(at[q], far, rad)), float(np.interp(at[q + 1], far, rad)), 0.05)


def net(P):
    """Each place between the four points of the net round it: no seams, and never more than four."""
    lo, hi = V((GX[0], GY[0], GZ[0])) + 1e-6, V((GX[-1], GY[-1], GZ[-1])) - 1e-6
    u = np.clip(P, lo, hi)
    u = (u - (GX[0], GY[0], GZ[0])) / (GX[1] - GX[0], GY[1] - GY[0], GZ[1] - GZ[0])
    c = np.floor(u).astype(int)
    f = u - c
    order = np.argsort(-f, 1)
    fs = np.take_along_axis(f, order, 1)
    w = np.stack([1 - fs[:, 0], fs[:, 0] - fs[:, 1], fs[:, 1] - fs[:, 2], fs[:, 2]], 1)
    at, idx = c.copy(), []
    for s in range(4):
        idx.append(at[:, 0] + 4 * at[:, 1] + 16 * at[:, 2])
        if s < 3:
            at = at.copy()
            at[np.arange(len(P)), order[:, s]] += 1
    return np.stack(idx, 1), w


def fine(P, N, M):
    out = np.zeros(len(P))
    for size, amp, seed in ((0.09, 0.0040, 1), (0.034, 0.0014, 2)):
        g = np.random.RandomState(seed).uniform(-1, 1, (40, 40, 40)).astype(np.float32)
        out += amp * ndimage.map_coordinates(g, (P / (size, size, size * 2.2) + 100).T, order=3, mode="grid-wrap")
    if KIND == "tar":                                                     # it runs in ropes that lie over one another, and wrinkles where it piles up at the foot
        def ridge(size, seed):
            g = np.random.RandomState(seed).uniform(-1, 1, (48, 48, 48)).astype(np.float32)
            return 1 - np.abs(ndimage.map_coordinates(g, (P / size + 100).T, order=3, mode="grid-wrap")) * 2.2
        up = np.clip((P[:, 2] - 0.16) / 0.25, 0, 1) * np.clip(1.3 - np.abs(N[:, 2]) * 1.2, 0, 1)
        face = np.clip(np.linalg.norm((P - (0, -0.36, 1.55)) / (0.13, 0.10, 0.15), axis=1) - 0.6, 0, 1)
        out += up * face * (0.0130 * np.clip(ridge((0.050, 0.050, 0.42), 5), 0, 1) ** 2 + 0.0050 * np.clip(ridge((0.018, 0.018, 0.20), 6), 0, 1) ** 2)
        r = np.linalg.norm(P[:, :2], axis=1)
        bend_ = ndimage.map_coordinates(np.random.RandomState(9).uniform(-1, 1, (40, 40, 40)).astype(np.float32), (P / 0.16 + 100).T, order=3, mode="grid-wrap")
        out += (1 - up) * np.clip((P[:, 2] - 0.02) / 0.05, 0, 1) * 0.0050 * (1 - np.abs(np.sin(r * 34 + bend_ * 4.5))) ** 0.7
    idx, w = net(P)
    hold = {f"HOLD_Net{i}{j}{k}": np.zeros(len(P), np.float32) for i, j, k in NODES}
    keep = np.ones(len(P))
    if ARMS:                                                              # an arm is its own, and runs into the heap at its root
        from scipy.spatial import cKDTree
        allp = np.concatenate([l for l, _ in ARMS])
        d, i = cKDTree(allp).query(P, workers=-1)
        t = np.concatenate([np.linspace(0, 1, len(l)) for l, _ in ARMS])[i]
        r_ = np.concatenate([q for _, q in ARMS])[i]
        keep = 1 - np.clip((t - 0.10) / 0.24, 0, 1) * np.clip((np.where((t > 0.42) & (P[:, 2] > 0.45), r_ * 2.6 + 0.05, r_ * 1.9 + 0.02) - d) / 0.03, 0, 1)
        keep[(P[:, 1] < -0.86) & (np.abs(P[:, 0]) > 0.5) & (P[:, 2] > 0.26) & (d < 0.36) & (t > 0.9)] = 0
        thread = (P[:, 2] < allp[i][:, 2]) & (t < 0.86) & (np.linalg.norm((P - allp[i])[:, :2], axis=1) < 0.05) & (P[:, 2] > 0.30) & (t > 0.3)
        keep[thread] = 0
    names = list(hold)
    for q in range(4):
        for m, n in enumerate(names):
            on = idx[:, q] == m
            hold[n][on] += (w[:, q] * keep)[on]
    return out, {"low": np.clip(1 - P[:, 2] / 0.35, 0, 1), **hold}


own = {}
NAMES = [b[0] for b in sculpt.BONES if not b[1]] + [b[0] for b in sculpt.BONES if b[1] == "Body"]
for k in ("coin", "bubble"):                                              # these go wherever the slime round them goes
    ps = [p for kind, p, _, _ in sculpt.HARD if kind == k]
    if ps:
        P_ = np.concatenate([np.tile(p.mean(0), (len(p), 1)) for p in ps])
        i, w = net(P_)
        own[f"H_{k}_I"], own[f"H_{k}_W"] = np.array([NAMES.index(f"Net{a}{b}{c}") for a, b, c in NODES])[i].astype(np.int32), w.astype(np.float32)
save(OUT, (), blur=1.0, fine=fine, splits=0 if "--rough" in sys.argv else 1, eyes=[], legs=np.array([], "U8"), **own, H_oldbone_M_one=np.concatenate(TONE).astype(np.float32))
