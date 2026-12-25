"""The Tollgate (docs/design/monsters.md "Three that aren't flesh"): two posts, a lintel and a pair of stone doors, with no wall on either
side of it. Dressed blocks, each stiff on its own bone; it walks on its posts and hits people with its doors. By rules.

  python3 tools/monsters/tollgate.py <out.npz> [step]"""
import math
import sys

import numpy as np

import pieces as K
from pieces import TAU, V, bend, bone, cord, put, stone, turned_piece, unit

R = np.random.default_rng(11)
STEP = float(sys.argv[2]) if len(sys.argv) > 2 else 0.009
TOP = 3.36                                                # the middle of its lintel

bone("Body", "", (0, 0, TOP), (0, 0, TOP + 0.38), 0.36, 0.36)
bone("Beam", "Body", (-1.75, 0, TOP), (1.75, 0, TOP), 0.38, 0.38)
bone("Crown", "Body", (0, 0, 3.90), (0, 0, 4.34), 0.26, 0.22)


def lean(x, y, about):
    """A block that has settled: its top leans to (x, y), and it has shifted round."""
    z = unit((x, y, 1))
    a = unit(V((math.cos(about), math.sin(about), 0)) - z * (V((math.cos(about), math.sin(about), 0)) @ z))
    return np.stack([a, np.cross(z, a), z], 1)


def cap2(x, z, a, b, r):
    """Distance in the flat to a line from a to b, r thick."""
    ax, az = a
    dx, dz = b[0] - ax, b[1] - az
    t = np.clip(((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz + 1e-9), 0, 1)
    return np.hypot(x - ax - dx * t, z - az - dz * t) - r


def walkers(x, z, high, seed):
    """People in single file, all going the same way: towards the middle."""
    r = np.random.default_rng(seed)
    d = np.full(x.shape, 9.0, np.float32)
    gap = high * 0.62
    n = int(1.42 / gap)
    for s in (-1, 1):
        for i in range(n):
            c = s * (0.34 + gap * (i + 0.5))
            w = -s                                          # the way they walk
            h = high * r.uniform(0.84, 1.0)
            f = -high / 2
            st = r.uniform(0.10, 0.17) * h
            hip, neck = (c, f + 0.47 * h), (c + w * 0.03 * h, f + 0.78 * h)
            bits = [cap2(x, z, hip, neck, 0.080 * h), np.hypot(x - neck[0] - w * 0.02 * h, z - neck[1] - 0.115 * h) - 0.078 * h]
            for q in (-1, 1):
                knee = (hip[0] + w * st * q * 0.6 + w * 0.03 * h, f + 0.25 * h)
                bits += [cap2(x, z, hip, knee, 0.046 * h), cap2(x, z, knee, (hip[0] + w * st * q * 1.25, f + 0.02 * h), 0.036 * h)]
            carry = r.integers(3)
            hand = (neck[0] + w * 0.20 * h, f + (0.62 if carry else 0.86) * h)
            bits += [cap2(x, z, (neck[0], neck[1] - 0.05 * h), hand, 0.032 * h)]
            if carry == 1:
                bits += [cap2(x, z, (hand[0], f + 0.02 * h), (hand[0], f + 1.02 * h), 0.013 * h)]             # a staff
            if carry == 2:
                bits += [np.hypot(x - hand[0] - w * 0.03 * h, z - hand[1]) - 0.070 * h]                      # what they brought to pay with
            d = np.minimum(d, np.minimum.reduce(bits))
    return d


def carve(p, d, face, depth, flat):
    """Takes `depth` off a face where `flat` (a distance in the plane) is above 0: what is below 0 stays proud. `face`: (axis, sign, half)."""
    k, s, half = face
    into = half - s * p[..., k]                             # how far under the face
    return np.maximum(d, -np.maximum(np.maximum(into - depth, -flat), -(into + 0.05)))


def lintel(p, d):
    x, y, z = p[..., 0], p[..., 1], p[..., 2]
    frame = np.minimum(1.68 - np.abs(x), 0.262 - np.abs(z))                                    # above 0 inside the panel
    who = walkers(x, z, 0.44, 5)
    hole = np.hypot(x, z) - 0.245
    d = carve(p, d, (1, -1, 0.37), 0.040, np.minimum(np.minimum(frame, who), hole))
    # the slot in the middle: a ring, a bowl cut into it, and the way down it
    d = carve(p, d, (1, -1, 0.37), 0.030, np.minimum(-(np.hypot(x, z) - 0.200), np.hypot(x, z) - 0.165))
    bowl = np.linalg.norm(p - V((0, -0.42, 0.0)), axis=-1) - 0.165
    slit = np.maximum(np.maximum(np.abs(x) - 0.016, np.abs(z) - 0.105), y + 0.05)
    d = np.maximum(d, -np.minimum(bowl, slit))
    # on the back, the same panel, and nobody in it
    return carve(p, d, (1, 1, 0.37), 0.040, frame)


stone("Body", (0, 0, TOP), (1.86, 0.37, 0.345), R, step=STEP, round_=0.018, rough=0.006, chips=13, chip=0.15, shape=lintel)
# coins in the bowl, of every age
for i in range(16):
    a, r = R.uniform(0, TAU), 0.075 * math.sqrt(R.uniform(0, 1))
    c = V((math.cos(a) * r, -0.290 - 0.05 * R.uniform(0, 1) + 0.0, TOP - 0.108 + abs(math.cos(a) * r) * 0.35 + 0.008 * (i % 4)))
    turned_piece("bronze", c, c + unit((R.normal(0, 0.3), R.normal(0, 0.3), 1)) * 0.0045, [(0, 0.0), (0, 0.017), (1, 0.017), (1, 0.0)], "Body", 12)


def cornice(p, d):
    z = p[..., 2]
    d = np.maximum(d, -(np.hypot(np.abs(p[..., 1]) - 0.49, z + 0.075) - 0.055))                 # a hollow run along under its lip
    broken = (p[..., 0] - 1.52) * 0.86 + (p[..., 1] + 0.1) * 0.5 + 0.05 * np.sin(p[..., 1] * 22) + 0.04 * np.sin(p[..., 2] * 40)
    return np.maximum(d, broken)                                                                # one end fell off long ago


stone("Body", (0, 0, 3.80), (2.02, 0.48, 0.105), R, step=STEP, round_=0.012, chips=16, chip=0.12, shape=cornice)


def crest(p, d):
    x, z = p[..., 0], p[..., 2]
    d = np.maximum(d, (np.abs(x) * 0.52 + z - 0.235) * 0.88)
    eye = np.hypot(x, z + 0.03)
    return carve(p, d, (1, -1, 0.30), 0.032, np.minimum(-(eye - 0.150), np.maximum(eye - 0.115, -(eye - 0.060))))


stone("Crown", (0.02, 0.02, 4.10), (0.56, 0.30, 0.225), R, step=STEP, round_=0.016, chips=6, shape=crest)
stone("Body", (-1.05, 0.03, 4.00), (0.40, 0.29, 0.115), R, turn=lean(-0.10, 0.03, 0.08), step=STEP, chips=5)
stone("Body", (1.02, -0.02, 3.985), (0.30, 0.26, 0.100), R, turn=lean(0.06, -0.05, -0.12), step=STEP, chips=7, chip=0.13)
stone("Body", (-1.66, 0.05, 3.965), (0.20, 0.22, 0.080), R, turn=lean(0.03, 0.10, 0.35), step=STEP, chips=4)

# ---- the posts ----
def drum(face_, cut=0.030):
    """A block of a post: a groove above and below, a sunk panel in front with a square coil in it, bulged ends so it can turn on the next."""
    def shape(p, d):
        x, y, z = p[..., 0], p[..., 1], p[..., 2]
        h = face_[2]
        for q in (-1, 1):
            d = np.maximum(d, -(np.hypot(np.maximum(np.abs(x) - face_[0], np.abs(y) - face_[1]), z - q * (h - 0.115)) - 0.022))
        w, t = np.abs(x), np.abs(z)
        panel = np.minimum(face_[0] - 0.085 - w, h - 0.175 - t)
        m = np.maximum(w / max(face_[0] - 0.085, 0.01), t / max(h - 0.175, 0.01))
        coil = np.abs(((m * 3.0 + 0.16 * np.arctan2(z, x) / math.pi) % 1.0) - 0.5) - 0.24      # raised where below 0
        d = carve(p, d, (1, -1, face_[1]), cut, np.minimum(panel, coil * 0.08))
        d = np.maximum(d, np.sqrt((x / 1.25) ** 2 + (y / 1.25) ** 2 + (z / h * 0.62) ** 2) * 1.0 - 0.665 * 1.0)
        return d
    return shape


for s, n in ((1, "L"), (-1, "R")):
    x = s * 1.33
    J = [V((x, 0.00, 2.98)), V((x + s * 0.015, -0.085, 2.22)), V((x + s * 0.02, 0.045, 1.38)), V((x, 0.0, 0.52)), V((x, -0.05, 0.05))]
    for i, (k, r) in enumerate((("Upper", 0.33), ("Mid", 0.33), ("Fore", 0.34))):
        bone(f"{n}_{k}", f"{n}_{('Upper', 'Mid', 'Fore')[i - 1]}" if i else "Body", J[i], J[i + 1], r, r)
        c, d = (J[i] + J[i + 1]) / 2, J[i] - J[i + 1]
        half = (0.335 + 0.012 * i, 0.315 + 0.015 * i, np.linalg.norm(d) / 2 - 0.004)
        worn = (lambda p: np.exp(-((p[:, 2] + 0.08) / 0.30) ** 2) * (np.abs(p[:, 0]) > 0.26)) if i == 1 else None
        T = K.turn_to(d, (0, 1, 0))
        T = np.stack([T[:, 0] * np.sign(T[0, 0]), T[:, 1] * np.sign(T[1, 1]), T[:, 2]], 1)
        stone(f"{n}_{k}", c, half, R, turn=T, step=STEP, round_=0.030, chips=9, chip=0.13, shape=drum(half), marks={"worn": worn} if worn else None)
    bone(f"{n}_Hand", f"{n}_Fore", J[3], J[4], 0.36, 0.40)

    def foot(p, d, s=s):
        """A paw, or it was once: the block swells forward and down."""
        d = np.maximum(d, (p[..., 2] * 0.80 - p[..., 1] * 0.60 - 0.285))
        return np.maximum(d, -(np.hypot(p[..., 2] - 0.120, np.maximum(np.abs(p[..., 0]) - 0.43, np.abs(p[..., 1]) - 0.40)) - 0.025))
    stone(f"{n}_Hand", (x, 0.01, 0.275), (0.430, 0.400, 0.245), R, step=STEP, round_=0.070, chips=7, chip=0.12, shape=foot)
    for i, (dx, g) in enumerate(((-0.29, -0.16), (0.0, 0.0), (0.29, 0.16))):
        d = unit((math.sin(g), -math.cos(g), 0))
        a = V((x + dx, -0.37, 0.155))
        b, c = a + d * 0.21 + V((0, 0, -0.005)), a + d * 0.40 + V((0, 0, -0.060))
        bone(f"{n}_F{i}a", f"{n}_Hand", a, b, 0.125, 0.115)
        bone(f"{n}_F{i}b", f"{n}_F{i}a", b, c, 0.105, 0.070)
        T = np.stack([unit(np.cross((0, 0, 1.0), d)) * 1.0, d, V((0, 0, 1.0))], 1)
        T[:, 0] = np.cross(T[:, 1], T[:, 2])
        stone(f"{n}_F{i}a", a + d * 0.075 + V((0, 0, -0.012)), (0.135, 0.150, 0.138), R, turn=T, step=0.007, round_=0.060, chips=2, chip=0.05)
        stone(f"{n}_F{i}b", b + d * 0.085 + V((0, 0, -0.040)), (0.120, 0.130, 0.105), R, turn=T, step=0.007, round_=0.065, chips=2, chip=0.05,
              shape=lambda p, d_: np.maximum(d_, -(np.hypot(p[..., 0], np.maximum(-(p[..., 1] - 0.05), 0) + np.maximum(p[..., 2] - 0.3, 0)) - 0.0)) if False else np.maximum(d_, p[..., 1] * 0.62 + p[..., 2] * 0.78 - 0.115))

# ---- the doors ----
for s, n in ((1, "L"), (-1, "R")):
    hinge = V((s * 0.900, -0.02, 2.90))
    bone(f"Door{n}", "Body", hinge, (s * 0.900, -0.02, 0.60), 0.085, 0.085)
    bone(f"Leaf{n}", f"Door{n}", (s * 0.46, -0.02, 2.60), (s * 0.46, -0.02, 0.85), 0.090, 0.090)

    def leaf(p, d, s=s):
        x, z = p[..., 0], p[..., 2]
        cx = (x + 0.42) / 0.42
        cz = (z + 1.14) / 0.456
        fx, fz = np.abs(cx - np.floor(cx) - 0.5) * 0.42, np.abs(cz - np.floor(cz) - 0.5) * 0.456
        into = np.minimum(0.158 - fx, 0.176 - fz)                                               # sunk squares, two across and five up
        d = carve(p, d, (1, -1, 0.062), 0.030, into)
        d = carve(p, d, (1, 1, 0.062), 0.020, np.minimum(0.36 - np.abs(x), 1.05 - np.abs(z)))
        return d
    hands = lambda p, s=s: np.exp(-(((p[:, 0] + s * 0.27) / 0.12) ** 2 + ((p[:, 2] + 0.10) / 0.30) ** 2)) * (p[:, 1] < 0)
    stone(f"Leaf{n}", (s * 0.455, -0.02, 1.735), (0.430, 0.062, 1.150), R, step=0.008, round_=0.014, rough=0.004, chips=9, chip=0.085, shape=leaf, marks={"worn": hands})
    turned_piece("bronze", hinge + (0, 0, 0.06), hinge + (0, 0, -2.36), [(0, 0.0), (0, 0.030), (0.02, 0.030), (0.02, 0.022), (0.98, 0.022), (0.98, 0.030), (1, 0.030), (1, 0.0)], f"Door{n}", 14)
    for z in (2.62, 1.76, 0.86):                                                                 # straps
        a, b = V((s * 0.915, -0.094, z)), V((s * 0.40, -0.094, z))
        w = V((0, 0, 0.034))
        t = V((0, -0.010, 0))
        rows = [(a, 1.0), (a * 0.5 + b * 0.5, 0.85), (b * 0.9 + a * 0.1, 0.62), (b + V((-s * 0.03, 0, 0)), 0.06)]
        pts = [c + w * q * k + t * f for c, k in rows for q, f in ((-1, 0), (-0.8, 1), (0.8, 1), (1, 0))]
        faces = [(i * 4 + j, i * 4 + j + 1, i * 4 + j + 5, i * 4 + j + 4)[::s] for i in range(3) for j in range(3)]
        put("bronze", pts, faces, f"Leaf{n}")
        for k in (0.12, 0.42, 0.74):
            c = a * (1 - k) + b * k
            turned_piece("bronze", c, c + (0, -0.022, 0), [(0, 0.017), (0.4, 0.016), (0.8, 0.010), (1, 0.0)], f"Leaf{n}", 10)
    c = V((s * 0.175, -0.083, 1.63))                                                             # a boss, and a ring too big for a hand
    turned_piece("bronze", c, c + (0, -0.075, 0), [(0, 0.080), (0.15, 0.078), (0.30, 0.058), (0.62, 0.042), (0.90, 0.030), (1, 0.0)], f"Leaf{n}", 20)
    bone(f"Ring{n}", f"Leaf{n}", c + (0, -0.052, -0.030), c + (0, -0.058, -0.250), 0.014, 0.014)
    m = c + V((0, -0.055, -0.135))
    cord("bronze", [m + V((math.sin(a) * 0.110, 0.006 * math.cos(a), math.cos(a) * 0.110)) for a in np.linspace(0, TAU, 33)], [0.0125 + 0.002 * math.cos(a) for a in np.linspace(0, TAU, 33)], f"Ring{n}", 9)

# ---- what the birds planted along its top, and roots down its shoulders ----
def blade(at, way, long, wide, bone_, old):
    d = unit(way)
    x = unit(np.cross(d, (0.2, 0.1, 1.0)))
    pts, px, py = [], [], []
    for i, t in enumerate(np.linspace(0, 1, 5)):
        c = V(at) + d * long * t + V((0, 0, -0.55)) * long * t * t
        w = wide * (1 - t) ** 0.7 * (0.5 + 0.5 * min(1, t * 5))
        for q in (-1, 0, 1):
            pts.append(c + x * q * w + V((0, 0, -0.25 * w * abs(q)))), px.append(q * 1.0), py.append(t)
    f = [(i * 3 + j, i * 3 + j + 1, i * 3 + j + 4, i * 3 + j + 3) for i in range(4) for j in range(2)]
    put("leaf", pts, f, bone_, {"px": px, "py": py, "make": old})


for (cx, cy, cz, n, l) in ((-1.45, -0.20, 3.90, 30, 0.34), (-0.66, 0.12, 3.92, 24, 0.30), (0.62, -0.10, 3.90, 34, 0.40), (1.32, 0.1, 3.90, 22, 0.28), (0.15, 0.25, 4.24, 18, 0.24), (-1.75, 0.1, 3.90, 16, 0.26), (0.9, 0.25, 3.90, 18, 0.3)):
    for _ in range(n):
        a = R.uniform(0, TAU)
        blade((cx + R.normal(0, 0.07), cy + R.normal(0, 0.05), cz), (math.cos(a) * 0.7, math.sin(a) * 0.7, R.uniform(0.6, 1.6)), l * R.uniform(0.5, 1.1), 0.011, "Crown" if cz > 4 else "Body", R.uniform(0, 1))
for i in range(15):
    x = R.uniform(-1.8, 1.6)
    y = -0.385 if i % 3 else 0.385
    l = R.uniform(0.35, 1.05)
    line = bend([(x, y * 1.18, 3.90), (x + 0.02, y * 1.30, 3.80), (x + R.normal(0, 0.03), y * 1.20, 3.62), (x + R.normal(0, 0.05), y * 1.10, 3.90 - l)], 6)
    cord("rootlet", line, np.linspace(0.011, 0.002, len(line)) * R.uniform(0.6, 1.2), "Body", 6)

K.save(sys.argv[1], ("L", "R"), head_at=V((0, -0.37, TOP)))
