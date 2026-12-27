"""Slimes (docs/design/dungeon-monsters.md): see-through bodies with what they ate still hanging in them. The skin is one closed shell, the bones
are a real skeleton (BodyParts3D, CC BY 4.0) come apart at its joints, each bone hanging by itself so it drifts and lags as the slime moves.

  python3 tools/monsters/slime.py <cube|ooze|tar> <out.npz> [step] [--rough]"""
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
STEP = float(sys.argv[3]) if len(sys.argv) > 3 and sys.argv[3][0] != "-" else 0.012
begin((-1.75, -1.75, -0.03), (1.75, 1.75, 2.45), STEP)


def smooth(size, seed, shape):
    g = np.random.RandomState(seed).uniform(-1, 1, [int(n * STEP / size) + 4 for n in shape]).astype(np.float32)
    return ndimage.zoom(g, [n / (m - 3) for n, m in zip(shape, g.shape)], order=3)[:shape[0], :shape[1], :shape[2]]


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
    ball((0, 0.1, 0.42 * big), (0.85 * big, 0.78 * big, 0.50 * big), 0.05)
    ball((0.05, -0.12, 0.80 * big), (0.50 * big, 0.46 * big, 0.42 * big), 0.30)
    if KIND == "tar":
        ball((-0.02, -0.22, 1.22), (0.30, 0.30, 0.42), 0.26)              # it has stood up to look
        ball((-0.02, -0.36, 1.50), (0.21, 0.24, 0.23), 0.16)
    n = 9 if KIND == "ooze" else 11
    for i in range(n):                                                    # it runs out along the floor, flat as spilt oil at its rim
        a = 2 * math.pi * (i + R.uniform(-0.35, 0.35)) / n
        long = R.uniform(0.85, 1.35)
        line = bend([(0.4 * math.cos(a), 0.4 * math.sin(a), 0.16), (0.75 * math.cos(a + 0.15), 0.75 * math.sin(a + 0.15), 0.055), (long * math.cos(a + 0.3), long * math.sin(a + 0.3), 0.030)], 6)
        for j, p in enumerate(line):
            q = j / (len(line) - 1)
            ball(p, (0.30 - 0.12 * q, 0.30 - 0.12 * q, 0.16 - 0.115 * q), 0.12)
    if KIND == "tar":
        for i in range(9):                                                # whips of it, drawn out until they nearly part
            a = -math.pi / 2 + (i - 4) * 0.42 + R.uniform(-0.12, 0.12)
            z = R.uniform(0.55, 1.35)
            o = V((math.cos(a), math.sin(a), 0))
            u = V((-o[1], o[0], 0)) * R.choice((-1, 1))
            long = R.uniform(0.45, 0.85)
            line = bend([o * 0.25 + V((0, 0, z)), o * 0.55 + V((0, 0, z + 0.10)), o * (0.55 + long * 0.45) + u * 0.10 + V((0, 0, z + 0.20 * R.uniform(-0.2, 1))), o * (0.55 + long * 0.75) + u * 0.26 + V((0, 0, z - 0.02)), o * (0.55 + long * 0.80) + u * 0.40 + V((0, 0, z - 0.22))], 8)
            for j, (p, q_) in enumerate(zip(line[:-1], line[1:])):
                t = j / (len(line) - 1)
                cone(p, q_, 0.105 * (1 - t) ** 1.5 + 0.016, 0.105 * (1 - t - 0.03) ** 1.5 + 0.016 if t < 0.96 else 0.014, 0.05 * (1 - t) + 0.010)
    sculpt.F += smooth(0.40, 3, sculpt.F.shape) * 0.030 + smooth(0.15, 5, sculpt.F.shape) * 0.012
for i in range(26 if KIND == "cube" else 40):                              # where it runs down itself
    a = R.uniform(0, 2 * math.pi)
    o = V((math.cos(a), math.sin(a), 0))
    z = R.uniform(0.5, 1.9) if KIND == "cube" else R.uniform(0.3, 0.9)
    p = sculpt.on_skin(V((0, 0, z)), o, 1.7, -0.012)
    long = R.uniform(0.10, 0.42)
    q = sculpt.on_skin(V((0, 0, max(0.06, z - long))), o, 1.7, -0.006)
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


def drift(P, c, T, to):
    return (P - c) @ T.T + to


def eat(place, turn, seed, loose=0.05, size=1.0, only=None, skip=()):
    """The skeleton, limb by limb, hung so in the slime. `loose`: how far the joints have let go."""
    g = np.load(BONES)
    q = np.random.RandomState(seed)
    names = [str(n) for n in g["names"]]
    side = lambda n: n[-1] if n[-2:-1] == "_" else ""
    has = lambda n, *w: any(k in n for k in w)

    def group(n):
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
    for j, ns in parts.items():
        if (only and j not in only) or j in skip or j not in J:
            continue
        M, t = way(j)
        for n in ns:
            P = g["P_" + n].astype(float) * size @ M.T + t
            if room(P.mean(0)) < 0.045:
                left += 1
                continue
            hard("oldbone", P, g["F_" + n].tolist(), "Body")
            tone.append(np.full(len(P), q.uniform(0, 1)))
    print("bones outside, left out:", left)
    return np.concatenate(tone)


TONE = []
if KIND == "cube":
    TONE.append(eat((0.10, -0.12, 1.24), spin((0, 0, 1), 0.35) @ spin((1, 0, 0), 0.30) @ spin((0, 1, 0), 0.22), 3, 0.012, 0.98))
elif KIND == "ooze":
    TONE.append(eat((0.05, -0.15, 0.62), spin((0, 0, 1), 0.7) @ spin((1, 0, 0), 1.2), 5, 0.02, 0.9, only=("skull", "jaw", "neck", "chest", "armR", "foreR", "handR", "armL")))
else:
    TONE.append(eat((-0.02, -0.36, 1.10), spin((0, 0, 1), 0.1) @ spin((1, 0, 0), 0.15), 6, 0.01, 0.95, only=("skull", "jaw")))


def sword(at, T, long=0.86):
    prof = [(-1, 0), (-0.25, 1), (0, 0.55), (0.25, 1), (1, 0), (0.25, -1), (0, -0.55), (-0.25, -1)]
    pts, faces = [], []
    for i, t in enumerate(np.linspace(0, 1, 40)):
        w = 0.026 * (1 - 0.25 * t) * (1 if t < 0.93 else (1 - t) / 0.07 + 0.02) + 0.0012 * math.sin(i * 2.7) * (R.random() < 0.4)
        pts += [(a * w, b * 0.0042 * (1 if t < 0.97 else 0.4), 0.10 + long * t) for a, b in prof]
    faces = [(i * 8 + k, i * 8 + (k + 1) % 8, i * 8 + 8 + (k + 1) % 8, i * 8 + 8 + k) for i in range(39) for k in range(8)]
    hard("steel", V(pts) @ T.T + at, faces, "Body")
    g = bend([(-0.115, 0, 0.112), (-0.05, 0, 0.098), (0.05, 0, 0.098), (0.115, 0, 0.112)], 6)
    sculpt.tube("steel", g @ T.T + at, 0.0095, 10, "Body")
    sculpt.lathe("grip", at + T @ V((0, 0, -0.04)), T[:, 2], [(0.013 + 0.0022 * (i % 2), 0.013 * i / 1.2) for i in range(13)], 14, "Body")
    sculpt.lathe("steel", at + T @ V((0, 0, -0.075)), T[:, 2], [(0.002, 0), (0.016, 0.004), (0.024, 0.016), (0.022, 0.030), (0.012, 0.040)], 18, "Body")


def helm(at, T):
    prof = [(0.150, -0.02), (0.146, 0.0), (0.128, 0.012), (0.121, 0.03), (0.119, 0.08), (0.106, 0.13), (0.075, 0.168), (0.030, 0.188), (0.004, 0.192)]
    inner = [(r - 0.004, z - 0.002) for r, z in prof[::-1]]
    sculpt.lathe("steel", at, T[:, 2], prof + inner, 48, "Body")
    for k in range(16):
        a = 2 * math.pi * k / 16
        c = at + T @ V((0.1225 * math.cos(a), 0.1225 * math.sin(a), 0.030))
        sculpt.lathe("steel", c, T @ V((math.cos(a), math.sin(a), 0)), [(0.0055, -0.002), (0.005, 0.002), (0.0025, 0.004), (0.0004, 0.0045)], 8, "Body")


if KIND == "cube":
    sword(V((-0.48, -0.30, 0.55)), spin((0, 1, 0), 0.45) @ spin((1, 0, 0), -0.35) @ spin((0, 0, 1), 0.5))
    helm(V((0.52, -0.45, 0.50)), spin((1, 0, 0), 2.3) @ spin((0, 1, 0), 0.5))
if KIND != "tar":
    for i in range(46 if KIND == "cube" else 16):                          # coins and buttons sink slowest-moving of all: they lie deep
        for _ in range(60):
            c = V((R.uniform(-0.85, 0.85), R.uniform(-0.85, 0.85), 0.05 + abs(R.gauss(0, 0.22))))
            if room(c) > 0.05:
                break
        T = frame(Q.normal(size=3), Q.normal(size=3))
        sculpt.lathe("coin", c, T[:, 2], [(0.0005, -0.0012), (0.0125, -0.0012), (0.0138, -0.0016), (0.0142, 0), (0.0138, 0.0016), (0.0125, 0.0012), (0.0005, 0.0012)], 22, "Body")
for i in range({"cube": 420, "ooze": 260, "tar": 60}[KIND]):               # bubbles, in strings that go up from what is being digested
    if i % 14 == 0:
        o = V((R.uniform(-0.8, 0.8), R.uniform(-0.8, 0.8), R.uniform(0.1, 1.2)))
    c = o + V((R.gauss(0, 0.05), R.gauss(0, 0.05), (i % 14) * R.uniform(0.02, 0.07)))
    r = min(0.030, 0.0045 * math.exp(R.gauss(0, 0.65)))
    if room(c) < r + 0.02:
        continue
    n, m = 12, 9
    pts = [c + r * V((math.sin(math.pi * j / (m - 1)) * math.cos(2 * math.pi * k / n), math.sin(math.pi * j / (m - 1)) * math.sin(2 * math.pi * k / n), math.cos(math.pi * j / (m - 1)) * 0.92)) for j in range(m) for k in range(n)]
    hard("bubble", pts, [(j * n + k, j * n + (k + 1) % n, j * n + n + (k + 1) % n, j * n + n + k)[::-1] for j in range(m - 1) for k in range(n)], "Body")
bone("Body", "", (0, 0, 0.1), (0, 0, 1.0), 0.8, 0.8, 0.2)


def fine(P, N, M):
    out = np.zeros(len(P))
    for size, amp, seed in ((0.09, 0.0040, 1), (0.034, 0.0014, 2)):
        g = np.random.RandomState(seed).uniform(-1, 1, (40, 40, 40)).astype(np.float32)
        out += amp * ndimage.map_coordinates(g, (P / (size, size, size * 2.2) + 100).T, order=3, mode="grid-wrap")
    return out, {"low": np.clip(1 - P[:, 2] / 0.35, 0, 1)}


save(OUT, (), blur=1.0, fine=fine, splits=0 if "--rough" in sys.argv else 1, eyes=[], H_oldbone_M_one=np.concatenate(TONE).astype(np.float32))
