"""The Undertow (docs/design/undertow.md): people made a chain of hands to reach somebody in the surf, more than once. What came of
it holds on still: a heap that gasps, with arms held up out of it, on six chains of forearms, each hand round the next arm. By rules, no picture of a living thing.

  python3 tools/monsters/undertow.py <out.npz> [step]"""
import math
import random
import sys

import numpy as np

from sculpt import V, ball, begin, bend, bone, chain, cone, cut, digits, frame, lathe, limb, mark, on_skin, save, step_of, tooth, tube, turned, unit

R = random.Random(31)
begin((-2.60, -2.60, -0.03), (2.60, 2.60, 1.88), step_of(sys.argv))
MID = V((0, 0, 0.47))

# ---- the knot: a heap of backs and shoulders grown together ----
ball(MID, (0.40, 0.42, 0.20), 0.06)
ball(MID + V((0.02, 0.03, 0.12)), (0.29, 0.31, 0.19), 0.08)
def lump(i, a, e):
    """One of the backs: a shoulder blade, a spine with its ribs, or a shoulder, whichever comes up."""
    o = V((math.cos(a) * math.cos(e), math.sin(a) * math.cos(e), math.sin(e)))
    t = unit(np.cross(o, (0.2, 0.3, 1.0)))
    t = unit(turned(t, o, i * 1.7))
    c = on_skin(MID, o, 0.7, -0.030)
    if i % 3 == 0 or e < -0.15:                                                                                      # a back: its spine and three ribs a side
        for k in range(-4, 5):
            p = on_skin(MID + t * k * 0.040, o, 0.7, -0.004, True)
            if p is None:
                continue
            ball(p, (0.019, 0.019, 0.017), 0.012)
            if k % 2 == 0:
                for s in (-1, 1):
                    w = np.cross(o, t) * s
                    rib = [on_skin(MID + t * (k * 0.040 - 0.012 * u) + w * 0.032 * u, o, 0.7, -0.006, True) for u in range(1, 6)]
                    rib = rib[:next((j for j, q in enumerate(rib) if q is None or np.linalg.norm(q - (rib[j - 1] if j else p)) > 0.07), 5)]
                    if len(rib) > 1:                                                                    # it ends where the back does
                        chain(rib, 0.0115, 0.013)
    elif i % 3 == 1:                                                                                    # a shoulder, with its collarbone
        ball(c, (0.095, 0.095, 0.085), 0.05)
        chain(bend([c + t * 0.05 + o * 0.060, on_skin(MID + t * 0.13, o, 0.7, 0.0), on_skin(MID + t * 0.21, o, 0.7, -0.01)], 4), 0.0155, 0.018)
    else:                                                                                               # a shoulder blade standing out
        ball(c + o * 0.02, (0.075, 0.105, 0.026), 0.022, frame(unit(o + t * 0.45), t))


for i in range(20):
    lump(i, i * 2.4, math.asin(max(-0.92, 0.95 - 0.093 * i)))

# ---- six chains ----
ANGLES = {"FrontL": 30, "MidL": 90, "BackL": 150, "BackR": 210, "MidR": 270, "FrontR": 330}
REACH = [(0.27, 0.47), (0.57, 0.720), (0.94, 0.850), (1.32, 0.790), (1.62, 0.510), (1.80, 0.165)]
THICK = (0.074, 0.060, 0.057, 0.054, 0.049, 0.033)
for n, (name, deg) in enumerate(ANGLES.items()):
    a = math.radians(deg)
    o = V((math.sin(a), -math.cos(a), 0))                                                              # 0 is ahead, -Y; its left +X
    t = np.cross((0, 0, 1), o)
    r = random.Random(100 + n)
    J = [o * d * r.uniform(0.99, 1.01) + V((0, 0, z)) + t * (0.055 * math.sin(1.9 * k + n * 1.3) if 0 < k < 5 else 0) for k, (d, z) in enumerate(REACH)]
    ball(J[0] + (J[1] - J[0]) * 0.25, (0.105, 0.105, 0.105), 0.07)
    for k in range(5):
        p, q = J[k], J[k + 1]
        d = unit(q - p)
        long = np.linalg.norm(q - p)
        # A forearm: thick at the elbow, thin at the wrist, two bones showing.
        limb([p - d * 0.035, q], (THICK[k], 0.034 + 0.003 * (k == 0)), 200 + n * 7 + k, 0.026, knees=False, lean=1.06)
        up = unit(np.cross(d, t)) * (1 if np.cross(d, t)[2] >= 0 else -1)
        for s in (-1, 1):                                                                               # both knobs of the wrist
            ball(q - d * 0.012 + t * s * 0.021, (0.012, 0.012, 0.012), 0.010)
        if k:
            ball(p - d * 0.040, (THICK[k] * 0.74, THICK[k] * 0.80, THICK[k] * 1.15), 0.034, frame(d, t))                                            # the elbow somebody else has hold of
            mark("red", p - d * 0.06 + up * THICK[k], 0.05)
        if k < 4:                                                                                         # and this hand has the next one's
            d2 = unit(J[k + 2] - q)
            side = 1 if (k + n) % 2 else -1
            spin = r.uniform(0, 6.28)
            over = turned(up, d2, spin * 0.35 + side * 0.9)
            across = np.cross(d2, over) * side
            w = q + d * 0.004 + over * 0.024
            digits(f"{name}_G{k}", w, unit(d2 * 0.62 + across * 0.70 + over * 0.12), over, [(-1.0, -0.10, 0.92), (-0.35, -0.03, 1.05), (0.35, 0.04, 1.0), (1.0, 0.10, 0.82)], 1.10, (0.72, 1.02, 0.80), 0.95, 300 + n * 5 + k,
                   thumb=(-1.1 if side > 0 else 1.1, -0.95 if side > 0 else 0.95, 0.75), wide=0.040, bones=False, on=f"{name}_{k + 1}")
            for q_ in range(3):                                                                           # skin rucked up under the grip
                c = q + d2 * (0.085 + 0.016 * q_)
                chain([c + turned(over, d2, b) * THICK[k + 1] * 1.03 for b in np.linspace(0.3, 5.0, 9)], 0.006, 0.008)
            mark("pale", q + d2 * 0.03, 0.075)
        for g in range(4):                                                                                # barnacles where nothing rubs
            if r.random() < 0.55:
                c = on_skin(p + d * long * r.uniform(0.25, 0.7), turned(up, d, r.uniform(-1.4, 1.4)), 0.12, -0.002, True)
                if c is None:
                    continue
                w_ = unit(c - (p + d * ((c - p) @ d)))
                size = r.uniform(0.007, 0.014)
                lathe("shell", c, w_ + V([r.gauss(0, 0.15) for _ in range(3)]), [(size * 1.25, -0.003), (size * 1.05, size * 0.5), (size * 0.66, size * 1.15), (size * 0.50, size * 1.10), (size * 0.34, size * 0.45), (0.0005, size * 0.35)], 9, f"{name}_{k + 1}")
                mark("crust", c, 0.024)
        bone(f"{name}_{k + 1}", f"{name}_{k}" if k else "Body", p, q, THICK[k] * 1.05, 0.034, 0.030 if k else 0.055)
    # The last hand is empty. It is the one to look out for.
    end = J[5]
    d = unit(J[5] - J[4])
    palm = unit(o * 0.86 + V((0, 0, -0.50)))
    side = 1 if deg < 180 else -1
    ends, mid = digits(name, end, palm, unit(o * 0.50 + V((0, 0, 0.86))), [(-1.0, -0.42, 0.90), (-0.35, -0.14, 1.06), (0.35, 0.14, 1.02), (1.0, 0.42, 0.86)], 1.22, (-0.34, 0.42, 0.34), 1.5, 400 + n, thumb=(-1.1 * side, -1.25 * side, -0.05), web=0.5, thick=0.0142, soft=0.009)
    bone(f"{name}_Hand", f"{name}_5", end, mid, 0.036, 0.042, 0.020)
    mark("pale", mid, 0.07)

# ---- arms with nobody left to hold, held up all the same ----
UP = [(0.10, 0.02, 0.98), (-0.16, 0.10, 0.90), (0.20, 0.20, 0.74), (-0.05, -0.20, 0.80), (0.26, -0.12, 0.66), (-0.25, -0.05, 0.68), (0.02, 0.29, 0.82), (-0.19, 0.22, 0.70), (0.13, -0.25, 0.66)]
for n, (x, y, high) in enumerate(UP):
    r = random.Random(700 + n)
    a = on_skin(MID + V((x * 0.9, y * 0.9, 0)), (x * 0.5, y * 0.5, 1), 0.6, -0.05)
    lean = V((x, y, 0)) * 0.75 + V((r.gauss(0, 0.05), r.gauss(0, 0.05), 0))
    b = a + V((lean[0] * 0.8, lean[1] * 0.8, high * 0.42))
    side = V((-lean[1], lean[0], 0))
    c = b + V((lean[0] * 0.5, lean[1] * 0.5, high * 0.40)) + side * r.choice((-1, 1)) * 0.35 - unit(lean) * 0.05
    thin = 0.80 + 0.25 * high
    limb([a, b, c], (0.056 * thin, 0.041 * thin, 0.027 * thin), 720 + n, 0.028, lean=1.08)
    out = unit(lean + V((0, 0, 0.0)))
    s = r.choice((-1, 1))
    ends, mid = digits(f"Up{n}", c, unit((c - b) / np.linalg.norm(c - b) + out * 0.35), unit(np.cross(c - b, side) * (1 if np.cross(c - b, side) @ out < 0 else -1)), [(-1.0, -0.26, 0.88), (-0.35, -0.08, 1.04), (0.35, 0.09, 1.0), (1.0, 0.28, 0.82)],
                       1.02, (r.uniform(0.0, 0.5), r.uniform(0.2, 0.75), r.uniform(0.2, 0.5)), 1.1, 740 + n, thumb=(1.1 * s, 0.9 * s, 0.15), bones=False, on=f"Up{n}_Hand")
    bone(f"Up{n}_Upper", "Crown", a, b, 0.056 * thin, 0.044 * thin, 0.035)
    bone(f"Up{n}_Fore", f"Up{n}_Upper", b, c, 0.044 * thin, 0.030 * thin, 0.026)
    bone(f"Up{n}_Hand", f"Up{n}_Fore", c, c + (mid - c) * 1.9, 0.034, 0.042, 0.018)
    mark("pale", c, 0.06), mark("pale", mid, 0.07)

# ---- mouths, one between each two chains, that come up for air ----
def mouth(c, out, seed, size):
    r = random.Random(seed)
    T = frame(out, (0, 0, 1))
    T = T @ V(((math.cos(q := r.uniform(-0.35, 0.35)), -math.sin(q), 0), (math.sin(q), math.cos(q), 0), (0, 0, 1)))
    at = lambda u, v, w=0.0: V(c) + T @ V((u, v, w)) * size
    ball(at(0, 0, -0.02), V((0.085, 0.080, 0.050)) * size, 0.03, T)                                    # chin and lip stand out of the heap
    ring = [at(0.060 * math.cos(a), (0.043 if math.sin(a) > 0 else 0.052) * math.sin(a) + 0.006 * math.cos(4 * a), 0.030 - 0.018 * math.cos(a) ** 2) for a in np.linspace(0, 2 * math.pi, 25)]
    chain([at(0, 0, 0.09), at(0, 0, 0.01), at(0, 0.004, -0.07)], V((0.050, 0.043, 0.030)) * size, 0.012, (T[:, 1], 0.86), cut)
    chain(ring, [0.0135 * size * (1 + 0.16 * math.sin(3 * j)) for j in range(25)], 0.008)
    for j in range(22):                                                                                 # lips split by the salt
        a = j / 22 * 2 * math.pi
        u, v = math.cos(a), math.sin(a)
        cone(at(0.050 * u, 0.040 * v, 0.040), at(0.074 * u, 0.060 * v, 0.034), 0.0011, 0.0016, 0.003, op=cut)
    chain([at(0.0, -0.036, -0.055), at(0.004, -0.026, -0.015), at(0.0, -0.030, 0.014)], V((0.026, 0.026, 0.015)) * size, 0.004, (T[:, 1], 0.5))
    mark("tongue", at(0, -0.028, -0.005), 0.026 * size), mark("throat", at(0, 0, -0.035), 0.046 * size)
    for p in ring:
        mark("lips", p, 0.017 * size)
    for s in (1, -1):
        for i in range(9):
            a = math.pi * (0.14 + 0.72 * (i + 0.5) / 9)
            if r.random() < 0.13:
                continue
            p = at(0.0475 * math.cos(a), s * (0.036 if s > 0 else 0.041) * math.sin(a), 0.004)
            tooth(p, T @ V((-0.35 * math.cos(a), -s, 0.15 + r.uniform(-0.1, 0.1))), T @ V((math.sin(a), -s * math.cos(a) * 0.6, 0)), 0.0155 * size * r.uniform(0.85, 1.15), 0.0058 * size, 0.0045 * size, "tooth", "Body")


for i in range(6):
    a = math.radians(60 * i)
    out = unit((math.sin(a) * 0.80, -math.cos(a) * 0.80, 0.34))
    c = on_skin(MID + V((0, 0, 0.02)), out, 0.7, -0.012)
    mouth(c, out, 500 + i, (1.40, 1.12, 1.25, 1.18, 1.32, 1.08)[i])
    bone(f"Mouth{i}", "Body", c - out * 0.07, c + out * 0.03, 0.06, 0.065, 0.028)
bone("Body", "", MID + V((0, 0.12, 0)), MID + V((0, -0.12, 0)), 0.36, 0.36, 0.06)
bone("Crown", "Body", MID + V((0, 0, 0.13)), MID + V((0, 0, 0.27)), 0.24, 0.20, 0.05)

# ---- what the sea hung on it ----
def strand(p, first, long, rad, bone_, kind="weed", wave=0.02):
    q = R.uniform(0, 6)
    line = [V(p) + unit(first) * 0.05 * min(1, 3 * t) + V((first[0], first[1], 0)) * long * 0.24 * t + V((0, 0, -long * 0.96 * t ** 1.2)) + V((math.sin(6 * t + q), math.cos(5 * t + q), 0)) * wave * t for t in np.linspace(0, 1, 8)]
    line = [V((x[0], x[1], max(x[2], 0.012 + 0.006 * R.random()))) for x in line]
    tube(kind, line, rad, 3, bone_, 0.35)


for i in range(300):                                                                                    # hair or weed: nobody has looked closely
    a, e = R.uniform(0, 6.28), R.uniform(0.35, 1.45)
    o = V((math.cos(a) * math.cos(e), math.sin(a) * math.cos(e), math.sin(e)))
    if any(abs((math.degrees(a) + 90 - 60 * k + 180) % 360 - 180) < 13 and e < 0.8 for k in range(6)):
        continue                                                                                       # the mouths keep clear
    p = on_skin(MID + V((0, 0, 0.02)), o, 0.8, -0.003, True)
    if p is not None:
        strand(p, o, R.uniform(0.18, 0.50), R.uniform(0.0012, 0.0030), "Crown" if e > 0.9 else "Body")
for name, deg in ANGLES.items():
    a = math.radians(deg)
    o = V((math.sin(a), -math.cos(a), 0))
    for k in range(4):
        for _ in range(R.randrange(3, 9)):
            c = o * (REACH[k][0] + (REACH[k + 1][0] - REACH[k][0]) * (u := R.random())) + V((0, 0, REACH[k][1] + (REACH[k + 1][1] - REACH[k][1]) * u))
            p = on_skin(c, (R.gauss(0, 0.6), R.gauss(0, 0.6), 1), 0.14, -0.003, True)
            if p is not None:
                strand(p, V((R.gauss(0, 1), R.gauss(0, 1), 0.3)), R.uniform(0.12, 0.42), R.uniform(0.0012, 0.0034), f"{name}_{k + 1}")
for i in range(120):                                                                                    # mussels and barnacles crowd on the knot
    a, e = R.gauss(0.8, 0.9), R.uniform(0.25, 1.3)
    o = V((math.cos(a) * math.cos(e), math.sin(a) * math.cos(e), math.sin(e)))
    c = on_skin(MID + V((0, 0, 0.0)), o, 0.8, -0.002, True)
    if c is None or any(abs((math.degrees(a) + 90 - 60 * k + 180) % 360 - 180) < 16 and 0.35 < e < 0.95 for k in range(6)):
        continue
    size = R.uniform(0.006, 0.015)
    if i % 4:
        lathe("shell", c, o + V([R.gauss(0, 0.15) for _ in range(3)]), [(size * 1.25, -0.003), (size * 1.05, size * 0.5), (size * 0.66, size * 1.15), (size * 0.50, size * 1.10), (size * 0.34, size * 0.45), (0.0005, size * 0.35)], 9, "Body")
    else:
        lathe("mussel", c - o * 0.004, o + V([R.gauss(0, 0.5) for _ in range(3)]), [(0.002, 0), (0.0075, 0.006), (0.0115, 0.018), (0.0100, 0.032), (0.004, 0.041), (0.0005, 0.043)], 9, "Body")
    mark("crust", c, 0.022)
# A net that didn't hold it, over the knot, with two of its floats.
def over(x, y):
    p = on_skin(MID + V((x * 0.70, y * 0.70, 0.0)), (x, y, 0.42 - 0.6 * (x * x + y * y)), 0.8, 0.005, True)
    return p


for k in range(-4, 5):
    for flip in (False, True):
        line = []
        for u in np.linspace(-0.36, 0.42 if k % 2 else 0.30, 22):
            x, y = (u, k * 0.062 + 0.012 * math.sin(9 * u + k)) if not flip else (k * 0.062 + 0.012 * math.sin(8 * u + k), u)
            c, s = math.cos(0.75), math.sin(0.75)
            p = over(c * x - s * y + 0.06, s * x + c * y + 0.05)
            if p is not None and (not line or np.linalg.norm(p - line[-1]) < 0.075):                    # it lies on the heap, not up the arms
                line.append(p)
            else:
                if len(line) > 3:
                    tube("cord", line, 0.0023, 5, "Body")
                line = [p] if p is not None else []
        if len(line) > 3:
            tube("cord", line, 0.0023, 5, "Body")
for p in (over(0.30, 0.18), over(-0.20, 0.12)):
    if p is not None:
        o = unit(p - MID)
        lathe("float", p - V((0.02, 0, 0)), (1, 0.3, 0.1), [(0.008, -0.030), (0.022, -0.026), (0.029, -0.012), (0.029, 0.012), (0.022, 0.026), (0.008, 0.030), (0.007, 0.0), (0.008, -0.030)], 18, "Body")

save(sys.argv[1], ("red", "pale", "crust", "tongue", "throat", "lips"), legs=("FrontL", "FrontR", "MidL", "MidR", "BackL", "BackR"))
