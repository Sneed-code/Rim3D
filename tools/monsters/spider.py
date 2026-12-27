"""Giant spiders (docs/design/dungeon-monsters.md): one body plan, real proportions, and a table of kinds. Nothing here copies a picture; the
order of the joints, eyes, jaws and spinnerets is a living spider's.

  python3 tools/monsters/spider.py <kind> <out.npz> [step] [--rough] [--game]"""
import math
import random
import sys

import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree

import sculpt
from sculpt import V, ball, begin, bend, bone, chain, cone, cut, frame, hard, mark, on_skin, save, unit

KINDS = {
    # belly: half axes; head: half axes; thick: of the legs; reach: how far each pair stands out; knee: how high; hair: bristles, their length
    "widow": dict(belly=(0.40, 0.46, 0.43), lift=0.22, head=(0.205, 0.265, 0.140), thick=0.88, reach=(1.72, 1.32, 1.02, 1.58), knee=0.62, stand=0.66, hair=(5000, 0.030), jaw=0.86, seed=3),
    "huntsman": dict(belly=(0.27, 0.44, 0.225), lift=0.02, head=(0.300, 0.330, 0.150), thick=1.38, reach=(1.55, 1.66, 1.40, 1.45), knee=0.40, stand=0.52, hair=(75000, 0.042), jaw=1.12, seed=5),
    "pale": dict(belly=(0.215, 0.36, 0.235), lift=0.10, head=(0.185, 0.270, 0.125), thick=0.70, reach=(2.05, 1.62, 1.35, 1.85), knee=0.80, stand=0.80, hair=(3500, 0.085), jaw=0.95, seed=8),
}
NAME, OUT = sys.argv[1:3]
K = KINDS[NAME]
R = random.Random(K["seed"])
Q = np.random.RandomState(K["seed"])
GAME = "--game" in sys.argv                                               # as many hairs as the game can draw
far = max(K["reach"]) + 0.12
begin((-far, -far, -0.02), (far, far + 0.35, K["stand"] + K["knee"] + 0.35), float(sys.argv[3]) if len(sys.argv) > 3 and sys.argv[3][0] != "-" else 0.0075)
H = K["stand"]
hx, hy, hz = K["head"]
C = V((0, -0.20, H))                                                      # the middle of the front half
W = K["thick"]


def flesh(line, rads, k):
    """A chain that melts into the rest once, whole: link by link each joint would swell into a bead."""
    line = V(line, float)
    s, p = sculpt.near(line.min(0) - max(rads), line.max(0) + max(rads), 0.03 + 2 * k)
    d = np.full(p.shape[:3], 9.0)
    for a, b, ra, rb in zip(line[:-1], line[1:], rads[:-1], rads[1:]):
        ab = b - a
        t = np.clip(((p - a) @ ab) / max(1e-9, ab @ ab), 0, 1)
        d = np.minimum(d, np.linalg.norm(p - a - t[..., None] * ab, axis=-1) - (ra + (rb - ra) * t))
    sculpt.add(s, d, k)


def noise(P, size, seed, octaves=3):
    q = np.random.RandomState(seed)
    out, amp, tot = np.zeros(len(P)), 1.0, 0.0
    for _ in range(octaves):
        grid = q.uniform(-1, 1, (40, 40, 40)).astype(np.float32)
        out += amp * ndimage.map_coordinates(grid, ((P / size) + 100).T, order=1 if octaves > 1 else 3, mode="grid-wrap")
        tot, amp, size = tot + amp, amp * 0.55, size * 0.5
    return out / tot


def step(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


# ---- the front half: a shield with a raised head, grooves running to the pit in its middle ----
ball(C, (hx, hy, hz), 0.05)
ball(C + V((0, -hy * 0.52, hz * 0.34)), (hx * 0.62, hy * 0.52, hz * 0.88), 0.05)
ball(C + V((0, 0.02, -hz * 0.62)), (hx * 0.72, hy * 0.78, hz * 0.45), 0.05)          # the plate under it
PIT = C + V((0, hy * 0.22, 0))
for s in (-1, 1):
    for a in (28, 72, 112, 150):
        w = V((math.sin(math.radians(a)) * s * hx, -math.cos(math.radians(a)) * hy, 0))
        line = [on_skin(PIT + w * t - V((0, 0, hz * 0.3)), (0, 0, 1), hz * 2.2, 0.004) for t in np.linspace(0.12, 0.86, 9)]
        chain(line, np.linspace(0.015, 0.006, 9), 0.018, op=cut)
ball(on_skin(PIT, (0, 0, 1), hz * 2, 0.0), (0.012, 0.045, 0.02), 0.015, op=cut)

# ---- the waist and the belly ----
bx, by, bz = K["belly"]
B = C + V((0, hy + by * 0.93, K["lift"]))
cone(C + V((0, hy * 0.80, 0)), B - V((0, by * 0.80, K["lift"] * 0.45)), 0.055, 0.060, 0.025)
bone_waist = C + V((0, hy * 0.98, 0.0))
ball(B, (bx, by, bz), 0.04)
ball(B + V((0, by * 0.30, -bz * 0.06)), (bx * 0.98, by * 0.66, bz * 0.96), 0.08)
for s in (-1, 1):
    ball(B + V((bx * 0.30 * s, -by * 0.72, -bz * 0.30)), (bx * 0.36, by * 0.24, bz * 0.36), 0.05)       # book lungs
    mark("lung", B + V((bx * 0.34 * s, -by * 0.66, -bz * 0.62)), 0.09)
    for i, (y, z) in enumerate(((-0.45, 0.80), (-0.12, 0.95), (0.22, 0.90))):                               # dimples where muscles pull from inside
        p = on_skin(B + V((bx * 0.26 * s, by * y, 0)), (0.12 * s, 0, 1), bz * 1.4, 0.002)
        ball(p, (0.016, 0.022, 0.014), 0.020, op=cut)
        mark("dimple", p, 0.032)
SPIN = B + V((0, by * 0.93, -bz * 0.42))
for s in (-1, 1):
    for i, (dx, dy, long, r) in enumerate(((0.040, 0.05, 0.125, 0.026), (0.028, 0.0, 0.080, 0.022), (0.014, 0.085, 0.10, 0.018))):
        a = SPIN + V((dx * s, dy - 0.05, 0.02 * (i == 2)))
        cone(a, a + V((0.20 * s, 0.9, -0.45)) * long, r, r * 0.45, 0.012)
        mark("spin", a + V((0, long * 0.7, -long * 0.4)), 0.035)

# ---- eyes: four and four, the front middle pair the largest ----
LOCAL = []
FACE = C + V((0, -hy * 0.60, hz * 0.20))
EYES = []
for s in (-1, 1):
    for x, z, r in ((0.17, 0.60, 0.030), (0.46, 0.64, 0.021), (0.20, 1.08, 0.023), (0.52, 1.02, 0.021)):
        way = unit(V((x * s * 1.15, -1.0 + 0.45 * (z > 1), (z - 0.62) * 1.1 + 0.12)))
        c = on_skin(FACE + V((x * s * hx * 0.45, 0, (z - 0.55) * hz * 0.45)), way, hy * 1.2, 0.0)
        r *= (1.02 if NAME == "huntsman" else 0.62 if NAME == "pale" else 1.0) * hx / 0.25
        ball(c - way * r * 0.55, (r * 1.32,) * 3, 0.018)
        ball(c + way * r * 0.1, (r * 1.03,) * 3, 0.004, op=cut)
        mark("socket", c, r * 1.7)
        EYES.append((c + way * r * 0.10, way, r))
for c, way, r in EYES:
    T, pts = frame(way, (0, 0, 1)), []
    m_, n_ = (11, 16) if GAME else (20, 28)
    for j in range(m_):
        a = math.pi * j / (m_ - 1)
        for k in range(n_):
            g = 2 * math.pi * k / n_
            q = V((math.sin(a) * math.cos(g), math.sin(a) * math.sin(g), math.cos(a)))
            LOCAL.append(q)
            pts.append(c + T @ q * r)
    hard("bead", pts, [(j * n_ + k, j * n_ + (k + 1) % n_, j * n_ + n_ + (k + 1) % n_, j * n_ + n_ + k) for j in range(m_ - 1) for k in range(n_)], "Front")

# ---- jaws: two heavy columns, a fang folded under each ----
bone("Front", "", C + V((0, hy * 0.7, 0)), C - V((0, hy * 0.7, 0)), hx * 0.9, hx * 0.7, 0.05)
bone("Belly", "Front", bone_waist, B + V((0, by * 0.8, 0)), bx * 0.6, bx, 0.05)
J = K["jaw"]
FANG_T = []
for s, n in ((1, "L"), (-1, "R")):
    a = C + V((0.070 * s * J, -hy * 0.90, -hz * 0.10))
    m = a + V((0.012 * s, -0.115, -0.050)) * J
    e = m + V((0.006 * s, -0.030, -0.170)) * J
    chain([a, m, e], [0.062 * J, 0.078 * J, 0.060 * J], 0.022)
    mark("jaw", (m + e) / 2, 0.10 * J)
    bone(f"Jaw{n}", "Front", a, e, 0.075 * J, 0.06 * J, 0.02)
    for k in range(5):                                                    # the furrow's teeth, which the fang shuts against
        p = e + V((-0.045 * s, 0.012, 0.005 + 0.024 * k)) * J
        sculpt.tooth(p, V((-0.5 * s, 0.35, -0.75)), (0, 1, 0), 0.026 * J, 0.008 * J, 0.008 * J, "fang", f"Jaw{n}")
        FANG_T += [0, 0, 0.3, 0.6, 0.85, 1.0]
    root = e + V((0.012 * s, -0.018, -0.030)) * J
    line = bend([root, root + V((0.012 * s, -0.045, -0.075)) * J, root + V((-0.008 * s, -0.020, -0.165)) * J, root + V((-0.040 * s, 0.050, -0.215)) * J], 6)
    d = np.gradient(line, axis=0)
    pts, m_, n_ = [], len(line), 14
    x = unit(np.cross(d[0], (0, 1, 0)))
    for i, p in enumerate(line):
        t = unit(d[i])
        x = unit(x - t * (x @ t))
        y = np.cross(t, x)
        r = 0.031 * J * (1 - (i / (m_ - 1)) ** 1.5) + 0.0012
        pts += [p + (x * math.cos(g) + y * math.sin(g)) * r for g in np.linspace(0, 2 * math.pi, n_, endpoint=False)]
    hard("fang_long", pts, [(i * n_ + k, i * n_ + (k + 1) % n_, i * n_ + n_ + (k + 1) % n_, i * n_ + n_ + k) for i in range(m_ - 1) for k in range(n_)] + [tuple((m_ - 1) * n_ + k for k in range(0, n_, 2))], f"Fang{n}")
    bone(f"Fang{n}", f"Jaw{n}", root, line[-1], 0.03, 0.01, 0.006)
    ball(root, (0.036 * J,) * 3, 0.012)
    mark("joint", root, 0.040 * J)

# ---- legs and feelers ----
LINES = []                                                                # (points, radii, part) for its fine shape: rings, bristles
def leg(name, root, joints, rads, claws=True):
    """Thigh, knee piece, shin, long foot, foot: each fat in its own way, pinched where soft skin joins them."""
    P_ = [root] + joints
    for i in range(len(P_) - 1):
        a, b = P_[i], P_[i + 1]
        r0, r1 = rads[i], rads[i + 1]
        belly = (1.30, 1.48, 1.16, 1.22, 1.05, 1.0)[i]
        long = np.linalg.norm(b - a)
        t = np.linspace(0, 1, 11)
        rr = (r0 * (1 - t) + r1 * t) * (1 + (belly - 1) * np.sin(math.pi * t ** 0.75)) * np.clip(np.minimum(t, 1 - t) * long / 0.05 + 0.66, 0, 1)
        up = V((0, 0, 1)) - unit(b - a) * unit(b - a)[2]
        sag = long * (0.045 if i == 1 else -0.030 if i >= 3 else 0.012)
        line = [a + (b - a) * q + up * sag * math.sin(math.pi * q) for q in t]
        flesh(line, rr, 0.009)
        LINES.append((V(line), rr, i))
        if i:
            ball(a, (r0 * 0.80,) * 3, 0.010)
            mark("joint", a, r0 * 1.02)
        end = f"{name}_Hand" if claws and i == len(P_) - 2 else f"{name}_{i}"     # the foot, that the game puts down
        bone(end, f"{name}_{i - 1}" if i else "Front", a, b, max(r0, 0.012), max(r1, 0.010), 0.012)
    if claws:
        e, d = P_[-1], unit(P_[-1] - P_[-2])
        side = unit(np.cross(d, (0, 0, 1)))
        ball(e, (rads[-1] * 1.25,) * 3, 0.010)
        out = unit(d * (1, 1, 0))
        for s in (-1, 1):
            c = bend([e + side * s * 0.008, e + side * s * 0.016 + out * 0.028 + V((0, 0, 0.004)), e + side * s * 0.018 + out * 0.046 + V((0, 0, -0.020))], 4)
            sculpt.tube("claw", c, 0.0075, 7, end, 0.15)


for k, (az, r_, scale) in enumerate(zip((33, 68, 112, 152), K["reach"], (1.05, 0.98, 0.88, 1.0))):
    for s, n in ((1, "L"), (-1, "R")):
        a = math.radians(az)
        o0 = V((math.sin(a) * s, -math.cos(a), 0))
        root = C + V((o0[0] * hx * 0.72, o0[1] * hy * 0.62 + 0.01, -hz * 0.42))
        a = math.radians(az + (5, 2, 4, 6)[k] + R.uniform(-3, 3))
        o = V((math.sin(a) * s, -math.cos(a), 0))
        coxa = root + o0 * 0.105 * (hx / 0.25) + V((0, 0, -0.012))
        foot = V((C[0], C[1], 0)) + o * r_
        d = foot - V((coxa[0], coxa[1], 0))
        L_, u = np.linalg.norm(d), unit(d)
        peak = H + K["knee"] * (1.0, 0.92, 0.80, 1.0)[k] * R.uniform(0.96, 1.04)
        # a spider's leg is an arch: up steeply, over the knee piece, down in a long slant, the last joints nearly upright
        at = lambda f, z: V((coxa[0], coxa[1], 0)) + u * L_ * f + V((0, 0, z))
        w = W * scale
        leg(f"Leg{k + 1}{n}", root, [coxa, at(0.30, peak * 0.93), at(0.43, peak), at(0.70, peak * 0.60), at(0.93, peak * 0.135), at(1.0, 0.016)],
            [0.052 * w, 0.048 * w, 0.046 * w, 0.044 * w, 0.034 * w, 0.023 * w, 0.017 * w])
for s, n in ((1, "L"), (-1, "R")):
    root = C + V((0.105 * s * J, -hy * 0.80, -hz * 0.45))
    leg(f"Palp{n}", root, [root + V(q) * (1, 1, 1) * J for q in ((0.060 * s, -0.06, -0.01), (0.135 * s, -0.150, 0.070), (0.150 * s, -0.195, 0.065), (0.150 * s, -0.265, -0.035), (0.120 * s, -0.300, -0.140))],
        [0.027 * W, 0.024 * W, 0.022 * W, 0.022 * W, 0.024 * W, 0.013 * W], claws=False)


# ---- its fine shape: pores, sockets of its bristles, rings at the joints, a belly of soft skin ----
def fine(P, N, M):
    belly = step(P[:, 1], bone_waist[1] - 0.01, bone_waist[1] + 0.05) * (np.linalg.norm((P - B) / (bx, by, bz), axis=1) < 1.35)
    on_leg, along = np.zeros(len(P)), np.zeros(len(P))
    allp = np.concatenate([l for l, _, _ in LINES])
    part = np.concatenate([np.full(len(l), i) for i, (l, _, _) in enumerate(LINES)])
    d, i = cKDTree(allp).query(P, workers=-1)
    rr = np.concatenate([r for _, r, _ in LINES])
    on_leg = step(rr[i] * 1.6 - d, 0, 0.01)
    out = belly * (0.010 * noise(P, 0.16, 2) + 0.0030 * noise(P, 0.035, 4))
    fold = 1 - np.abs(((((P[:, 1] - B[1]) + 0.05 * noise(P, 0.20, 5)) / 0.030) % 1) * 2 - 1) ** 1.4
    out += belly * step(-(P[:, 2] - B[2]), -0.10, bz) * (fold - 0.5) * 0.0040
    out += (1 - belly) * (0.0028 * noise(P, 0.045, 6) + 0.0010 * noise(P, 0.012, 7))
    joint = np.clip(M["joint"] * 1.3, 0, 1)
    ring = 1 - np.abs(((d + along) / 0.006 % 1) * 2 - 1)
    out += joint * (noise(P, 0.010, 8) * 0.0022 - 0.0020)
    bump = np.clip(noise(P, 0.013, 9, 1) - 0.45, 0, 1)                    # little sockets the bristles stand in
    out += bump * 0.0050 * (1 - joint)
    mid = np.exp(-(P[:, 0] / (bx * 0.36 * (1 + 0.5 * np.sin((P[:, 1] - B[1]) * 24)))) ** 2) * belly * step(P[:, 2], B[2], B[2] + bz * 0.5)
    under = belly * step(B[2] - P[:, 2], bz * 0.30, bz * 0.62)
    out *= 0.42 if NAME == "widow" else 1.0                               # polished like lacquer, that one
    return out, {"belly": belly, "leg": on_leg, "stripe": mid, "under": under, "bump": bump, "seg": (part[i] * 0.37) % 1.0}


def bristles(count, long):
    """Over the finished field: many fine tapering hairs, leaning towards the tip of whatever they grow on."""
    from skimage.measure import marching_cubes
    f = ndimage.gaussian_filter(sculpt.F, 0.55)
    P, F_, Nn, _ = marching_cubes(f[::2, ::2, ::2], 0.0, spacing=(sculpt.STEP * 2,) * 3)
    P += sculpt.LO
    area = np.linalg.norm(np.cross(P[F_[:, 1]] - P[F_[:, 0]], P[F_[:, 2]] - P[F_[:, 0]]), axis=1)
    n0 = sculpt.normals(P, F_)
    if (n0 @ np.ones(3) * 0).sum() == 0 and ((P + n0 * 0.01 - C) ** 2).sum() < ((P - n0 * 0.01 - C) ** 2).sum():
        n0 = -n0
    # legs carry more than their share: that is where a spider feels with
    allp = np.concatenate([l for l, _, _ in LINES])
    tan = np.concatenate([np.gradient(l, axis=0) for l, _, _ in LINES])
    tan /= np.linalg.norm(tan, axis=1, keepdims=True)
    rad = np.concatenate([r for _, r, _ in LINES])
    mid = P[F_].mean(1)
    d, i = cKDTree(allp).query(mid, workers=-1)
    legs = d < rad[i] * 1.7
    share = area * np.where(legs, 2.2, 0.75)
    jaws = np.zeros(len(mid), bool)
    for c, r in sculpt.MARKS["jaw"]:
        jaws |= np.linalg.norm(mid - c, axis=1) < r * 1.5
    share[jaws] *= 3.2
    face = (np.linalg.norm(mid - V([e[0] for e in EYES])[:, None], axis=2).min(0) < 0.035)
    share[face] = 0
    for c, _ in sculpt.MARKS["joint"]:
        share[np.linalg.norm(mid - c, axis=1) < 0.028] *= 0.15
    t = Q.choice(len(F_), count, p=share / share.sum())
    w = Q.dirichlet((1, 1, 1), count)
    root = (P[F_[t]] * w[..., None]).sum(1)
    nn = (n0[F_[t]] * w[..., None]).sum(1)
    nn /= np.linalg.norm(nn, axis=1, keepdims=True)
    lean = np.where(legs[t][:, None], tan[i[t]], V((0, 1.0, -0.15)))
    way = nn * 0.75 + lean * 0.8 + Q.normal(0, 0.16, (count, 3))
    way /= np.linalg.norm(way, axis=1, keepdims=True)
    ln = long * Q.lognormal(-0.25, 0.45, count) * np.where(legs[t], 1.0, 0.75)
    stiff = Q.uniform(0, 1, count) < 0.035                                # a few long black spines among them
    ln[stiff & legs[t]] *= 2.0
    th = np.where(stiff & legs[t], 0.0030, 0.00095) * (0.7 + 0.4 * W)
    x = np.cross(way, Q.normal(size=(count, 3)))
    x /= np.linalg.norm(x, axis=1, keepdims=True)
    y = np.cross(way, x)
    pts = []
    if GAME:                                                              # one spike of three triangles, thicker for being fewer
        th *= 2.1
        for g in range(3):
            pts.append(root - nn * 0.004 + (x * math.cos(g * 2.094) + y * math.sin(g * 2.094)) * th[:, None])
        pts.append(root + way * ln[:, None] + lean * (ln * 0.30)[:, None])
        base = np.arange(count)[:, None, None] * 4
        hard("bristle", np.stack(pts, 1).reshape(-1, 3), (base + np.array([(0, 1, 3), (1, 2, 3), (2, 0, 3)])[None]).reshape(-1, 3).tolist(), "")
        return np.tile(V((0, 0, 0, 1)), count), np.repeat(Q.uniform(0, 1, count), 4)
    for k in range(4):
        q = k / 3
        mid_ = root - nn * 0.003 + way * (ln * q)[:, None] + lean * (ln * 0.30 * q * q)[:, None]
        for g in range(3):
            pts.append(mid_ + (x * math.cos(g * 2.094) + y * math.sin(g * 2.094)) * (th * (1 - q * 0.92))[:, None])
    pts = np.stack(pts, 1).reshape(-1, 3)
    base = np.arange(count)[:, None] * 12
    one = np.array([(k * 3 + g, k * 3 + (g + 1) % 3, k * 3 + 3 + (g + 1) % 3, k * 3 + 3 + g) for k in range(3) for g in range(3)])
    hard("bristle", pts, (base[:, None] + one[None]).reshape(-1, 4).tolist(), "")
    return np.tile(np.repeat(np.linspace(0, 1, 4), 3), count), np.repeat(Q.uniform(0, 1, count), 12)


bt, bk = bristles(min(K["hair"][0], 11000) if GAME else K["hair"][0], K["hair"][1])
L = V(LOCAL, np.float32)
save(OUT, ("joint", "jaw", "socket", "lung", "dimple", "spin"), fine=fine, splits=0 if "--rough" in sys.argv else 1, eyes=[],
     legs=[f"Leg{k}{n}" for k in (1, 2, 3, 4) for n in "LR"], H_bristle_M_t=bt.astype(np.float32), H_bristle_M_one=bk.astype(np.float32), H_fang_M_t=np.repeat(FANG_T, 10).astype(np.float32), belly_at=B.astype(np.float32))
