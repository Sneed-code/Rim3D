"""The Slip (docs/design/golems.md): river clay, dug and shaped in one night by somebody in a hurry. The finger marks are still in it. It dries and cracks
where it stands still and stays wet where it bends.  python3 tools/monsters/clay_golem.py <out.npz> [step]"""
import math
import random
import sys

import numpy as np

from sculpt import V, ball, begin, bend, bone, chain, cone, cut, frame, mark, on_skin, save, step_of, unit

R = random.Random(21)
begin((-1.35, -0.95, -0.03), (1.35, 0.75, 2.55), step_of(sys.argv, 0.010))

# ---- lumps, slapped one on another ----
ball((0, 0.02, 1.10), (0.40, 0.33, 0.30), 0.10)
ball((0, -0.09, 1.34), (0.47, 0.39, 0.36), 0.12)                             # a belly that has sunk
ball((0, 0.03, 1.76), (0.52, 0.32, 0.32), 0.14)
ball((0.04, 0.13, 1.98), (0.50, 0.26, 0.20), 0.10)
ball((-0.27, -0.16, 1.80), (0.25, 0.17, 0.18), 0.06), ball((0.25, -0.17, 1.77), (0.26, 0.17, 0.19), 0.06)
cone((0, -0.02, 2.0), (0.01, -0.24, 2.16), 0.19, 0.15, 0.08)
ball((0.01, -0.30, 2.22), (0.165, 0.175, 0.20), 0.05)                          # the head: one lump pushed on, never finished
ball((0.01, -0.42, 2.27), (0.125, 0.07, 0.05), 0.04)
cone((0.01, -0.45, 2.24), (0.02, -0.475, 2.15), 0.030, 0.040, 0.03)
ball((0.01, -0.40, 2.09), (0.115, 0.10, 0.075), 0.04)
bone("Body", "", (0, 0.0, 1.05), (0, -0.03, 1.40), 0.36, 0.40, 0.14)
bone("Belly", "Body", (0, -0.03, 1.40), (0, 0.0, 1.66), 0.42, 0.42, 0.14)
bone("Chest", "Belly", (0, 0.0, 1.66), (0, 0.0, 2.02), 0.45, 0.42, 0.12)
bone("Neck", "Chest", (0, -0.06, 2.02), (0.01, -0.24, 2.14), 0.2, 0.16, 0.07)
bone("Head", "Neck", (0.01, -0.24, 2.14), (0.01, -0.36, 2.36), 0.16, 0.16, 0.05)
bone("Jaw", "Head", (0.01, -0.28, 2.12), (0.01, -0.46, 2.07), 0.08, 0.07, 0.035)


def arm(pts, rads, seed):
    r = random.Random(seed)
    for i in range(len(pts) - 1):
        a, b = V(pts[i]), V(pts[i + 1])
        cone(a, b, rads[i], rads[i + 1], 0.07)
        for t in np.linspace(0.12, 0.88, 4):                                 # it was rolled on a board, then patted
            o = V([r.uniform(-1, 1) for _ in range(3)])
            ball(a + (b - a) * t + unit(o) * rads[i] * 0.30, (rads[i] * r.uniform(0.7, 0.9),) * 3, 0.05)


def fingers(name, w, way, up, fan, long, thick, floor=False, bends=0.12):
    f, u = unit(way), unit(up)
    side = unit(np.cross(f, u))
    for i, (q, a) in enumerate(fan):
        d = unit(f * math.cos(a) + side * math.sin(a))
        p0 = V(w) + side * q + f * thick * 0.4
        p1 = p0 + d * long * 0.5
        p2 = p1 + unit(d - u * bends * 3) * long * 0.5
        if floor:
            p1[2], p2[2] = thick * 0.95, thick * 0.80
        chain([p0, p1, p2], [thick * 1.06, thick, thick * 0.92], 0.035)
        ball(p1, (thick * 1.10,) * 3, 0.03)
        bone(f"{name}_F{i}a", f"{name}_Hand", p0, p1, thick * 1.05, thick, 0.03), bone(f"{name}_F{i}b", f"{name}_F{i}a", p1, p2 + unit(p2 - p1) * thick * 0.6, thick, thick * 0.8, 0.03)
        mark("wet", p1, thick * 1.5)


for s, n in ((1, "ArmL"), (-1, "ArmR")):
    a, b, c = V((s * 0.55, 0.03, 1.94)), V((s * 0.80, 0.06, 1.38)), V((s * 0.78, -0.25, 0.86))
    arm([a, b, c], (0.215, 0.165, 0.175), 5 + s)
    ball(b + (0, 0.05, 0), (0.17, 0.16, 0.17), 0.06)
    ball(c + (0, -0.03, -0.08), (0.175, 0.16, 0.16), 0.06)
    bone(f"{n}_Upper", "Chest", a, b, 0.20, 0.17, 0.10), bone(f"{n}_Fore", f"{n}_Upper", b, c, 0.17, 0.17, 0.09), bone(f"{n}_Hand", f"{n}_Fore", c, c + V((0, -0.06, -0.16)), 0.17, 0.16, 0.06)
    fingers(n, c + V((0, -0.05, -0.15)), (0, -0.30, -1), (s * 1, -0.25, 0.1), ((-0.125, -0.24), (-0.005, 0.0), (0.12, 0.22)), 0.27, 0.060)
    th = c + V((-s * 0.03, -0.15, -0.06))
    chain([th, th + (-s * 0.03, -0.09, -0.09), th + (-s * 0.04, -0.10, -0.20)], [0.062, 0.058, 0.050], 0.03)
    bone(f"{n}_F3a", f"{n}_Hand", th, th + V((-s * 0.03, -0.09, -0.09)), 0.06, 0.055, 0.03), bone(f"{n}_F3b", f"{n}_F3a", th + V((-s * 0.03, -0.09, -0.09)), th + V((-s * 0.04, -0.10, -0.23)), 0.055, 0.05, 0.03)
    for q in (b, a + (0, 0, -0.18)):
        mark("wet", q, 0.24)
for s, n in ((1, "L"), (-1, "R")):
    a, b, c = V((s * 0.23, 0.03, 1.02)), V((s * 0.33, -0.10, 0.58)), V((s * 0.34, 0.05, 0.17))
    arm([a, b, c], (0.215, 0.175, 0.165), 15 + s)
    ball(b + (0, -0.05, 0.01), (0.15, 0.13, 0.15), 0.05)
    ball(c + (0, -0.02, -0.055), (0.185, 0.22, 0.105), 0.06)
    bone(f"{n}_Upper", "Body", a, b, 0.20, 0.17, 0.10), bone(f"{n}_Fore", f"{n}_Upper", b, c, 0.17, 0.16, 0.08), bone(f"{n}_Hand", f"{n}_Fore", c, c + V((0, -0.14, -0.09)), 0.16, 0.15, 0.05)
    fingers(n, (c[0], c[1] - 0.16, 0.075), (0, -1, 0), (0, 0, 1), ((-0.12, -0.20), (0.0, 0.0), (0.12, 0.20)), 0.17, 0.066, True)
    mark("wet", b, 0.22), mark("wet", c, 0.18)

# ---- what the hands left: four fingers drawn down it, over and over; thumbs pushed in ----
def drag(a, b, bow, wide=0.030, deep=0.010, n=4):
    """Fingers side by side from a to b over the surface; `bow`: out from the middle they press in from."""
    a, b, bow = V(a), V(b), V(bow)
    side = unit(np.cross(b - a, a - bow))
    for i in range(n):
        o = side * (i - (n - 1) / 2) * wide
        line = []
        for t in np.linspace(0, 1, 9):
            q = a + (b - a) * t + o * (1 + 0.25 * t)
            m = bow * V((1, 1, 0)) + V((0, 0, q[2]))
            p = on_skin(m, q - m, 0.75, 0.004, True)
            if p is not None:
                line.append(p)
        if len(line) > 3:
            m = len(line)
            chain(line, [wide * 0.50 * math.sin(math.pi * (0.12 + 0.86 * j / (m - 1))) ** 0.5 for j in range(m)], 0.006, op=cut)


for a, b in (((-0.42, -0.42, 1.98), (-0.12, -0.55, 1.50)), ((0.44, -0.40, 1.92), (0.22, -0.55, 1.42)), ((-0.05, -0.6, 1.66), (-0.12, -0.6, 1.12)), ((0.40, -0.42, 1.40), (0.12, -0.6, 1.05)), ((-0.46, -0.3, 1.45), (-0.2, -0.5, 1.02)),
             ((0.35, 0.5, 2.05), (0.15, 0.55, 1.45)), ((-0.35, 0.5, 2.0), (-0.22, 0.55, 1.35)), ((0.05, 0.6, 1.80), (0.0, 0.5, 1.10)), ((0.6, 0.0, 1.70), (0.55, 0.0, 1.2)), ((-0.6, 0.1, 1.75), (-0.55, 0.05, 1.2))):
    drag(a, b, (0, 0, 0))
for s in (1, -1):
    drag((s * 1.1, -0.1, 1.82), (s * 1.05, -0.12, 1.42), (s * 0.68, 0.04, 0), 0.026)
    drag((s * 0.80, -0.55, 1.24), (s * 0.80, -0.60, 0.92), (s * 0.79, -0.12, 0), 0.026, 0.01, 3)
    drag((s * 0.36, -0.4, 0.95), (s * 0.38, -0.4, 0.66), (s * 0.28, -0.03, 0), 0.026, 0.01, 3)
    ball((0.01 + s * 0.062, -0.462, 2.235), (0.030, 0.045, 0.026), 0.012, op=cut)                                     # two thumbs for eyes
    mark("deep", (0.01 + s * 0.062, -0.435, 2.235), 0.030)
    cone((0.01 + s * 0.062, -0.46, 2.262), (0.01 + s * 0.12, -0.42, 2.262), 0.016, 0.010, 0.012)
cone((-0.075, -0.480, 2.118), (0.10, -0.475, 2.126), 0.013, 0.012, 0.008, op=cut)                                 # a mouth pulled open with one finger
cone((-0.05, -0.44, 2.118), (0.07, -0.44, 2.124), 0.018, 0.017, 0.008, op=cut)
mark("deep", (0.01, -0.44, 2.12), 0.06)
for _ in range(30):                                                          # pats of clay smeared on after: flat, thumbed down at one side
    a, z = R.uniform(0, 6.28), R.uniform(1.0, 2.05)
    o = V((math.cos(a), math.sin(a), 0))
    p = on_skin((0, 0, z), o, 0.75, 0.0, True)
    if p is not None:
        T = frame(o, (0.2 * R.random(), 0.1, 1))
        ball(p - o * 0.012, (R.uniform(0.05, 0.11), R.uniform(0.07, 0.15), R.uniform(0.018, 0.030)), 0.012, T)
for _ in range(14):                                                          # runs
    a, z = R.uniform(0, 6.28), R.uniform(1.1, 1.7)
    q = [on_skin((0, 0, z - t), (math.cos(a), math.sin(a), 0), 0.75, 0.0, True) for t in np.linspace(0, R.uniform(0.08, 0.2), 6)]
    if all(p is not None for p in q):
        chain(q, np.linspace(0.007, 0.013, 6), 0.008)
save(sys.argv[1], ("wet", "deep"), legs=("L", "R"), head_at=V((0.01, -0.36, 2.22)), blur=0.6)
# the word it was given, on a strip of lead between its lips
