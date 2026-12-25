"""The Widow Fig (docs/design/monsters.md "Three that aren't flesh"): a strangler fig whose tree has rotted away inside it. The net of
roots kept its shape, and got up to look for something else to hold. By rules.

  python3 tools/monsters/widow_fig.py <out.npz> [step]"""
import math
import random
import sys

import numpy as np

import pieces as K
from sculpt import V, ball, begin, bend, bone, chain, cone, mark, save, unit

R = random.Random(12)
TAU = 2 * math.pi
STEP = float(sys.argv[2]) if len(sys.argv) > 2 else 0.011
begin((-2.25, -2.25, -0.05), (2.25, 2.25, 5.55), STEP)

# ---- the net: roots that came down round a tree from every side, met, and grew into one another ----
Z = np.linspace(1.18, 3.66, 40)
HOLD = np.interp(Z, (1.18, 1.45, 1.9, 2.5, 3.0, 3.35, 3.66), (0.50, 0.415, 0.36, 0.35, 0.41, 0.46, 0.38))       # how thick the tree was
LEANS = lambda z: V((0.10 * math.sin((z - 1.2) * 1.1), -0.02 - 0.17 * ((z - 1.2) / 2.4) ** 2, 0))                # it stoops a little, forwards


def on_tree(a, z, out=0.0):
    r = float(np.interp(z, Z, HOLD)) * (1 + 0.10 * math.sin(2 * a + z * 1.3) + 0.05 * math.sin(3 * a - z * 2.1)) + out
    return LEANS(z) + V((math.cos(a) * r, math.sin(a) * r * 0.90, z))


def root(a0, turn, z0, z1, r0, r1, seed, k=0.020, wild=0.16):
    r = random.Random(seed)
    p1, p2 = r.uniform(0, 6), r.uniform(0, 6)
    line = [on_tree(a0 + turn * t + wild * math.sin(4.2 * t + p1) + wild * 0.5 * math.sin(9.5 * t + p2), z1 + (z0 - z1) * t, 0.012 * math.sin(7 * t + p2)) for t in np.linspace(0, 1, 30)]
    rads = [(r1 + (r0 - r1) * t) * (1 + 0.16 * math.sin(11 * t + p1) + 0.09 * math.sin(23 * t + p2)) for t in np.linspace(0, 1, 30)]
    chain(line, rads, k)
    return line


for i in range(9):                                                          # the thick ones, nearly straight down
    root(TAU * i / 9 + R.uniform(-0.15, 0.15), R.uniform(-0.9, 0.9), 1.18, 3.66, R.uniform(0.058, 0.082), R.uniform(0.040, 0.062), i)
for i in range(20):                                                         # thinner ones that go round both ways and tie them
    root(R.uniform(0, TAU), R.choice((-1, 1)) * R.uniform(1.6, 3.4), R.uniform(1.25, 1.9), R.uniform(2.7, 3.6), R.uniform(0.018, 0.038), R.uniform(0.014, 0.030), 100 + i, 0.014)
for i in range(16):                                                         # short bridges
    z = R.uniform(1.35, 3.45)
    a = R.uniform(0, TAU)
    chain([on_tree(a + t * 0.75, z + 0.14 * math.sin(t * 3 + i) + t * R.uniform(-0.2, 0.2)) for t in np.linspace(0, 1, 9)], [0.018 + 0.012 * abs(t - 0.5) * 2 for t in np.linspace(0, 1, 9)], 0.018)
for z in (1.22, 3.58):                                                      # where they all run together, below and above
    c = [on_tree(a, z + 0.05 * math.sin(3 * a), -0.02) for a in np.linspace(0, TAU, 25)]
    chain(c, [0.060 + 0.024 * math.sin(2 * i) for i in range(25)], 0.03)
for i in range(7):                                                          # above, over the top of the hole
    a, b = R.uniform(0, TAU), R.uniform(2.2, 4.0)
    chain(bend([on_tree(a, 3.55), LEANS(3.7) + V((0.05 * math.cos(i), 0.05 * math.sin(i), 3.80)), on_tree(a + b, 3.55)], 8), 0.052, 0.028)
for z in np.arange(1.2, 3.75, 0.13):
    mark("inner", LEANS(z) + V((0, 0, z)), float(np.interp(z, Z, HOLD)) * 0.80)

bone("Body", "", LEANS(1.2) + V((0, 0, 1.20)), LEANS(2.0) + V((0, 0, 2.0)), 0.44, 0.36, 0.10)
bone("Trunk1", "Body", LEANS(2.0) + V((0, 0, 2.0)), LEANS(2.8) + V((0, 0, 2.8)), 0.36, 0.38, 0.10)
bone("Trunk2", "Trunk1", LEANS(2.8) + V((0, 0, 2.8)), LEANS(3.6) + V((0, 0, 3.6)), 0.38, 0.42, 0.10)
bone("Crown", "Trunk2", LEANS(3.6) + V((0, 0, 3.6)), LEANS(3.9) + V((0, 0, 3.95)), 0.30, 0.16, 0.06)


def rope(pts, rads, seed, strands=3, k=0.035, twist=2.2, knots=True):
    """A limb of several roots wound round one another."""
    r = random.Random(seed)
    line = bend(pts, 12)
    n = len(line)
    rad = np.interp(np.linspace(0, len(pts) - 1, n), range(len(pts)), rads)
    d = np.gradient(line, axis=0)
    d /= np.linalg.norm(d, axis=1, keepdims=True)
    x = unit(np.cross(d[0], (0.3, 0.2, 0.9)))
    fr = []
    for q in d:
        x = unit(x - q * (x @ q))
        fr.append((x, np.cross(q, x)))
    chain(line, rad * 0.55, k * 0.5)
    strands += 2
    for s in range(strands):
        p0, w = TAU * s / strands + r.uniform(-0.3, 0.3), r.uniform(0, 6)
        tw = twist * r.uniform(0.35, 1.25) * (1 if s % 4 else -1)
        fat = r.uniform(0.26, 0.46)
        out = lambda i: rad[i] * (0.72 + 0.16 * math.sin(i * 0.45 + w))
        chain([line[i] + (fr[i][0] * math.cos(p0 + tw * i / 12) + fr[i][1] * math.sin(p0 + tw * i / 12)) * out(i) for i in range(n)],
              [rad[i] * fat * (1 + 0.18 * math.sin(i * 0.7 + s)) for i in range(n)], 0.010)
    if knots:
        for i in range(8, n - 6, 9):
            a = r.uniform(0, TAU)
            ball(line[i] + (fr[i][0] * math.cos(a) + fr[i][1] * math.sin(a)) * rad[i] * 0.75, (rad[i] * 0.42,) * 3, 0.03)
    return line, rad


def toes(name, wrist, way, fan, long, thick, seed, floor):
    """Roots that spread from the end of a limb: feet on the ground, or fingers."""
    r = random.Random(seed)
    w, f = V(wrist), unit(way)
    side = unit(np.cross((0, 0, 1.0) if floor or abs(f[2]) < 0.8 else (0, 1.0, 0), f))
    for i, g in enumerate(fan):
        d = unit(f * math.cos(g) + side * math.sin(g))
        l = long * r.uniform(0.85, 1.15)
        if floor:
            p = [w - d * 0.02, w + d * l * 0.34 + V((0, 0, -0.35 * w[2])), w + d * l * 0.62, w + d * l]
            p[2][2], p[3][2] = thick * 0.62, thick * 0.22
            if w[2] > 0.1:
                p[1][2] = max(p[1][2], thick)
        else:
            drop = V((0, 0, -0.10 * l))
            p = [w - d * 0.02, w + d * l * 0.36, w + d * l * 0.68 + drop + side * 0.03 * r.uniform(-1, 1), w + d * l + drop * 3.4]
        line = bend(p, 7)
        rads = np.linspace(thick, thick * 0.24, len(line))
        chain(line, [q * (1 + 0.14 * math.sin(3 * j + seed)) for j, q in enumerate(rads)], 0.022)
        j = len(line) // 2
        for s, at in ((1, 9), (-1, 13)):                                     # each splits again
            if at < len(line) - 2:
                e = line[at] + unit(d + side * s * 0.8) * l * 0.24
                e[2] = thick * 0.15 if floor else e[2] - 0.05
                chain(bend([line[at], (line[at] + e) / 2 + V((0, 0, 0.012 if floor else 0)), e], 4), np.linspace(rads[at] * 0.6, thick * 0.14, 9), 0.014)
        mark("tip", line[-1], l * 0.20)
        bone(f"{name}_F{i}a", f"{name}_Hand", line[1], line[j], thick, thick * 0.65, 0.022)
        bone(f"{name}_F{i}b", f"{name}_F{i}a", line[j], line[-1], thick * 0.65, thick * 0.26, 0.018)


# ---- six legs, from the bottom ring out and down ----
LEGS = {"FrontL": (-62, 1.06), "FrontR": (-118, 1.02), "MidL": (4, 1.18), "MidR": (176, 1.20), "BackL": (64, 1.06), "BackR": (117, 1.10)}
for n, (deg, far) in LEGS.items():
    a = math.radians(deg)
    o = V((math.cos(a), math.sin(a), 0))
    s = V((-o[1], o[0], 0)) * R.uniform(-0.06, 0.06)
    hip = on_tree(a, 1.36, 0.0)
    J = [hip, hip + o * 0.38 * far + s + V((0, 0, 0.24)), hip * V((1, 1, 0)) + o * 0.74 * far - s + V((0, 0, 0.88)), hip * V((1, 1, 0)) + o * 0.86 * far + V((0, 0, 0.165))]
    rads = (0.150, 0.118, 0.088, 0.064)
    rope(J, rads, 40 + deg, 3, 0.045)
    chain(bend([on_tree(a + 0.45, 1.85), on_tree(a + 0.12, 1.55, 0.05), J[1] - o * 0.10], 6), 0.050, 0.05)                 # buttresses into the net
    chain(bend([on_tree(a - 0.45, 1.75), on_tree(a - 0.12, 1.50, 0.05), J[1] - o * 0.06], 6), 0.044, 0.05)
    for q, k in enumerate(("1", "2", "3")):
        bone(f"{n}_{k}", f"{n}_{q}" if q else "Body", J[q], J[q + 1], rads[q], rads[q + 1], 0.075)
    way = unit(o + V((0, -0.35, 0)))
    bone(f"{n}_Hand", f"{n}_3", J[3], J[3] + way * 0.12 + V((0, 0, -0.10)), 0.064, 0.055, 0.030)
    toes(n, J[3], way, (-1.15, -0.40, 0.35, 1.10), 0.50, 0.050, 60 + deg, True)
    mark("torn", J[2] + o * 0.05, 0.05)

# ---- two arms: whole ropes of hanging root ----
for s, n in ((1, "ArmL"), (-1, "ArmR")):
    sh = on_tree(-0.45 if s > 0 else math.pi + 0.45, 3.22, 0.02)
    J = [sh, sh + V((s * 0.52, -0.10, 0.20)), sh + V((s * 0.98, -0.42, -0.34)), sh + V((s * 1.02, -0.86, -1.02)), sh + V((s * 0.84, -1.16, -1.62))]
    rads = (0.140, 0.112, 0.094, 0.082, 0.070)
    rope(J, rads, 80 + s, 3, 0.042, 2.8)
    for w in (0.42, -0.42):
        chain(bend([on_tree((-0.45 if s > 0 else math.pi + 0.45) + w, 3.45), on_tree((-0.45 if s > 0 else math.pi + 0.45) + w * 0.4, 3.32, 0.05), (J[0] + J[1]) / 2], 6), 0.050, 0.05)
    for q in range(4):
        bone(f"{n}_{q + 1}", f"{n}_{q}" if q else "Trunk2", J[q], J[q + 1], rads[q], rads[q + 1], 0.080)
    way = unit(J[4] - J[3] + V((0, -0.25, 0)))
    bone(f"{n}_Hand", f"{n}_4", J[4], J[4] + way * 0.12, 0.070, 0.055, 0.035)
    toes(n, J[4], way, (-0.75, -0.25, 0.25, 0.75), 0.62, 0.038, 90 + s, False)

# ---- boughs, and the ends where the leaves are ----
ENDS = []
for i, (deg, up, long) in enumerate(((-80, 0.85, 1.45), (-22, 0.62, 1.75), (28, 1.05, 1.45), (75, 0.75, 1.60), (122, 1.00, 1.50), (170, 0.62, 1.75), (-140, 0.95, 1.50), (-105, 1.70, 1.00))):
    a = math.radians(deg)
    o = V((math.cos(a), math.sin(a), 0))
    b = LEANS(3.6) + V((0, 0, 3.66)) + o * 0.16
    m = b + o * long * 0.42 + V((0, 0, long * up * 0.52))
    e = b + o * long + V((0, 0, long * up * 0.80))
    e[2] = min(e[2], 5.25)
    line = bend([b, m, e], 9)
    chain(line, np.linspace(0.088, 0.026, len(line)) * [1 + 0.13 * math.sin(1.7 * q + i) for q in range(len(line))], 0.025)
    bone(f"Bough{i}a", "Crown", b, m, 0.10, 0.065, 0.06)
    bone(f"Bough{i}b", f"Bough{i}a", m, e, 0.065, 0.03, 0.05)
    for j in range(6, len(line)):
        for _ in range(2):
            g = R.uniform(0, TAU)
            d = unit(line[min(j + 1, len(line) - 1)] - line[j - 1] + V((math.cos(g), math.sin(g), R.uniform(-0.1, 0.8))) * 1.0)
            l = R.uniform(0.30, 0.62)
            t = bend([line[j], line[j] + d * l * 0.5 + V((0, 0, 0.03)), line[j] + d * l + V((0, 0, -0.02))], 4)
            t = np.clip(t, (-2.15, -2.15, 0), (2.15, 2.15, 5.45))
            chain(t, np.linspace(0.021, 0.0115, len(t)), 0.012)
            ENDS += [(q, d, f"Bough{i}{'a' if j <= 9 else 'b'}") for q in t[2:]]

save(sys.argv[1], ("inner", "torn", "tip"), legs=tuple(LEGS), blur=0.5, head_at=LEANS(3.2) + V((0, -0.4, 3.2)))

# ---- leaves, figs, roots that hang, and what it holds ----
def leaf(at, way, face, long, bone_, old):
    d = unit(way)
    x = unit(np.cross(d, face))
    n = np.cross(x, d)
    pts, px, py = [], [], []
    for i, (t, w) in enumerate(((0.0, 0.02), (0.16, 0.02), (0.36, 0.23), (0.62, 0.27), (0.86, 0.15), (1.05, 0.0))):
        for q in (-1, 0, 1):
            pts.append(V(at) + d * long * t + x * q * w * long + n * long * (0.10 * abs(q) * (w > 0.1) - 0.24 * t * t))
            px.append(q), py.append(t)
    f = [(i * 3 + j, i * 3 + j + 1, i * 3 + j + 4, i * 3 + j + 3) for i in range(5) for j in range(2)]
    K.put("leaf", pts, f, bone_, {"px": px, "py": py, "make": old})


for at, d, b in ENDS:
    for _ in range(4 if R.random() < 0.6 else 3):
        g = R.uniform(0, TAU)
        out = unit(d * 0.7 + V((math.cos(g), math.sin(g), R.uniform(-0.45, 0.5))))
        leaf(at, out, unit(V((R.gauss(0, 0.35), R.gauss(0, 0.35), 1))), R.uniform(0.13, 0.225), b, R.random())
    if R.random() < 0.30:
        c = at + V((R.uniform(-0.02, 0.02), R.uniform(-0.02, 0.02), -0.022))
        r = R.uniform(0.011, 0.017)
        K.turned_piece("fig", c + V((0, 0, r)), c - V((0, 0, r * 1.1)), [(0, 0.0), (0.08, r * 0.45), (0.3, r * 0.92), (0.6, r), (0.85, r * 0.62), (1, 0.0)], b, 8)
rng = np.random.default_rng(3)
for i in range(34):                                                         # roots that have not reached the ground yet
    at, d, b = ENDS[R.randrange(len(ENDS))]
    l = R.uniform(0.6, 1.9)
    line = bend([at, at + V((R.gauss(0, 0.04), R.gauss(0, 0.04), -l * 0.4)), at + V((R.gauss(0, 0.09), R.gauss(0, 0.09), -l))], 6)
    K.cord("rootlet", line, np.linspace(R.uniform(0.006, 0.011), 0.003, len(line)), b, 5)
for i in range(46):
    a, z = R.uniform(0, TAU), R.uniform(1.6, 3.5)
    p = on_tree(a, z, 0.05)
    l = R.uniform(0.2, 0.75)
    line = bend([p, p + V((math.cos(a) * 0.05, math.sin(a) * 0.05, -l * 0.35)), p + V((math.cos(a) * 0.02 + R.gauss(0, 0.03), math.sin(a) * 0.02, -l))], 5)
    K.cord("rootlet", line, np.linspace(R.uniform(0.004, 0.008), 0.0022, len(line)), "Body" if z < 2 else "Trunk1" if z < 2.8 else "Trunk2", 5)


def bar(a, b, w, t, kind="wood"):
    """A stick of a chair."""
    a, b = V(a), V(b)
    d = unit(b - a)
    x = unit(np.cross(d, (0.21, 0.35, 0.91)))
    y = np.cross(d, x)
    pts = [c + x * p * w + y * q * t for c in (a, b) for p, q in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    faces = [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (3, 2, 1, 0), (4, 5, 6, 7)]
    K.put(kind, [pts[i] for f in faces for i in f], [tuple(range(i * 4, i * 4 + 4)) for i in range(6)], "Trunk1")


# A kitchen chair: somebody used to sit under this tree. It has been growing round it ever since.
C = LEANS(2.45) + V((0.03, 0.02, 2.47))
tilt = K.turn_to((0.32, -0.42, 1), (0.3, 1, 0))
at = lambda x, y, z: C + tilt @ V((x, y, z))
for x in (-0.18, 0.18):
    bar(at(x, -0.18, -0.42), at(x, -0.17, 0.02), 0.016, 0.016)
    bar(at(x, 0.18, -0.42), at(x * 0.92, 0.24, 0.50), 0.016, 0.016)
    bar(at(x, -0.18, -0.20), at(x, 0.18, -0.20), 0.010, 0.010)
for y in np.linspace(-0.17, 0.17, 5):
    bar(at(-0.20, y, 0.02), at(0.20, y, 0.02), 0.036, 0.009)
for z in (0.22, 0.34, 0.46):
    bar(at(-0.175, 0.21 + 0.06 * z, z), at(0.175, 0.21 + 0.06 * z, z), 0.022, 0.007)
K.add_to(sys.argv[1])
