"""Three that are weather and not beasts (docs/design/elementals.md). What is hard in them is only what they carry along; fire, frost and lightning are the
game's own, drawn live round it (WildFire, FrostBits, lightningLeap).

  python3 tools/monsters/elementals.py <Slagheart|Calving|Fulgurite> <out.npz>"""
import math
import random
import sys

import numpy as np

from stones import *  # noqa: F403

TAU = 2 * math.pi


def slagheart():
    """What a burnt-out smelter left: a crust of clinker that floats on its own heat. No legs: under the ribs there is only fire, down to the ground."""
    R = random.Random(2)
    sp = bend([(0, 0.05, 0.85), (0.03, 0.07, 1.25), (-0.02, 0.02, 1.70), (0, -0.10, 2.12)], 6)
    K.bone("Body", "", sp[0], sp[6], 0.2, 0.26), K.bone("Belly", "Body", sp[6], sp[12], 0.26, 0.36), K.bone("Chest", "Belly", sp[12], sp[-1], 0.38, 0.40), K.bone("Head", "Chest", (0, -0.20, 2.24), (0, -0.40, 2.46), 0.16, 0.15)
    def plate(c, out, w, h, bone_, seed, thick=0.05, up=(0, 0, 1)):
        way = K.turn_to(out, up)                                                # its inner side is the one in the fire
        rock("slag", c, (w, h, thick), bone_, seed, way, planes=14, n=22, rough=0.075, keep=0.55, round_=0.03, marks={"hot": np.clip(0.5 - 1.4 * ball_mesh(22)[0][:, 2], 0, 1)})
    n = 0
    for ring_, z, r, count, w, h, b in ((0, 2.08, 0.33, 7, 0.17, 0.15, "Chest"), (1, 1.84, 0.39, 9, 0.18, 0.18, "Chest"), (2, 1.55, 0.31, 7, 0.16, 0.16, "Belly"), (3, 1.28, 0.22, 6, 0.12, 0.14, "Belly"), (4, 1.02, 0.15, 4, 0.10, 0.13, "Body")):
        c = V([np.interp(z, sp[:, 2], sp[:, k]) for k in range(3)])
        for i in range(count):
            a = TAU * i / count + ring_ * 0.4 + R.uniform(-0.12, 0.12)
            if ring_ in (1, 2) and abs(math.sin(a) + 1) < 0.10:                   # the breast is open: that is where it burns
                continue
            o = V((math.cos(a), math.sin(a) * 0.85, R.uniform(-0.1, 0.35)))
            n += 1
            plate(c + o * V((r, r, 0.12)) + V((0, 0, R.uniform(-0.04, 0.04))), o, w * R.uniform(0.75, 1.1), h * R.uniform(0.8, 1.2), b, 300 + n)
    for i in range(5):                                                       # its back: a comb of slag that ran and set
        shard("slag", (R.uniform(-0.25, 0.25), 0.26, 1.7 + 0.09 * i), (R.uniform(-0.6, 0.6), 0.8, 0.9), R.uniform(0.25, 0.45), 0.055, "Chest", 40 + i, 6, 0.15)
    # head: a cracked crucible, spout to the front
    for i in range(9):
        a = TAU * i / 9
        if 4.1 < a < 5.3:
            continue
        o = V((math.cos(a), math.sin(a), 0.1))
        plate(V((0, -0.34, 2.38)) + o * (0.135, 0.15, 0.1), o, 0.085, 0.13, "Head", 360 + i, 0.030)
    plate((0, -0.36, 2.53), (0, -0.2, 1), 0.16, 0.17, "Head", 380, 0.035, (0, 1, 0)), plate((0, -0.46, 2.24), (0, -1, -0.5), 0.10, 0.06, "Head", 381, 0.03)
    for s in (1, -1):
        shard("slag", (s * 0.12, -0.32, 2.50), (s * 0.9, 0.5, 0.8), 0.34, 0.045, "Head", 390 + s, 6, 0.08)
    for s, m in ((1, "ArmL"), (-1, "ArmR")):
        a, b, c = V((s * 0.55, 0.0, 2.08)), V((s * 0.86, 0.06, 1.50)), V((s * 0.84, -0.34, 1.02))
        K.bone(f"{m}_Upper", "Chest", a, b, 0.15, 0.12), K.bone(f"{m}_Fore", f"{m}_Upper", b, c, 0.13, 0.15), K.bone(f"{m}_Hand", f"{m}_Fore", c, c + V((0, -0.08, -0.17)), 0.14, 0.1)
        for p, q, r, k, bn, seed in ((a, b, 0.115, 3, f"{m}_Upper", 400), (b, c, 0.125, 4, f"{m}_Fore", 440)):
            d = unit(q - p)
            T = K.turn_to(d, (0, 1, 0.01))
            for t in (0.12, 0.48, 0.84):
                for i in range(k):
                    g = TAU * i / k + t * 5 + s
                    o = T[:, 0] * math.cos(g) + T[:, 1] * math.sin(g)
                    n += 1
                    plate(p + (q - p) * t + o * r, o, 0.080 * R.uniform(0.8, 1.2), 0.115 * R.uniform(0.8, 1.2), bn, seed + n, 0.034, d)
        plate(a + V((s * 0.05, 0, 0.13)), (s * 0.5, 0, 1), 0.21, 0.19, f"{m}_Upper", 470 + s, 0.07, (0, 1, 0))
        for i, (x, y) in enumerate(((-0.10, -0.06), (-0.02, -0.12), (0.07, -0.10), (0.13, -0.01), (-s * 0.06, 0.10))):
            p = c + V((x * 0.7, y * 0.7, -0.10))
            q, e = p + V((x * 0.6, y * 0.7, -0.15)), p + V((x * 0.5, y * 0.9 - 0.03, -0.37))
            K.bone(f"{m}_F{i}a", f"{m}_Hand", p, q, 0.035, 0.03), K.bone(f"{m}_F{i}b", f"{m}_F{i}a", q, e, 0.03, 0.02)
            shard("slag", p, q - p, float(np.linalg.norm(q - p)) * 0.92, 0.036, f"{m}_F{i}a", 480 + i, 6, 0.6), shard("slag", q, e - q, float(np.linalg.norm(e - q)), 0.032, f"{m}_F{i}b", 490 + i, 6, 0.08)
    for i in range(46):                                                      # cinders that turn round it as it burns
        z = R.uniform(0.12, 1.3)
        a, r = R.uniform(0, TAU), (0.10 + 0.22 * R.random()) * (0.6 + z * 0.5)
        rock("slag", (math.cos(a) * r, math.sin(a) * r, z), [R.uniform(0.012, 0.045) for _ in range(3)], "Body", 600 + i, n=7, planes=9, keep=0.55)
    K.save(sys.argv[2], (), head_at=V((0, -0.35, 2.4)))


def calving():
    """The front of a glacier that broke off and stood up: old blue ice inside, white and rotten outside, gravel in it from the valley floor."""
    R = random.Random(3)
    K.bone("Body", "", (0, 0.10, 1.10), (0, 0.06, 1.50), 0.30, 0.36), K.bone("Chest", "Body", (0, 0.06, 1.50), (0, -0.16, 2.20), 0.46, 0.46), K.bone("Head", "Chest", (0, -0.48, 2.12), (0, -0.78, 2.10), 0.17, 0.12)
    n = 0
    def block(c, r, b, turn=None, **k):
        nonlocal n
        n += 1
        rock("ice", c, r, b, 1000 + n * 3, turn, planes=k.pop("planes", 13), round_=0.022, rough=0.020, keep=0.58, **k)
    block((0, 0.10, 1.16), (0.33, 0.26, 0.24), "Body"), block((0.04, 0.05, 1.50), (0.36, 0.28, 0.24), "Body")
    block((0, 0.06, 1.98), (0.66, 0.44, 0.46), "Chest", between((0, 0, 0), (0, -0.45, 1)), n=40, planes=17)
    block((0.27, -0.24, 1.86), (0.32, 0.26, 0.32), "Chest", n=30), block((-0.28, -0.22, 1.88), (0.32, 0.26, 0.34), "Chest", n=30)
    for i in range(20):                                                      # seracs down its back
        x, t = R.uniform(-0.55, 0.55), R.random()
        p = V((x, 0.10 + 0.32 * t, 2.40 - 0.75 * t - 0.25 * abs(x)))
        shard("ice", p, (x * 0.9, 0.5 + 0.5 * t, 1.1 - 0.6 * t), R.uniform(0.30, 0.85) * (1.1 - 0.5 * t) * (1.2 - abs(x)), R.uniform(0.07, 0.14), "Chest", 1200 + i, R.choice((5, 6, 7)), 0.12)
    # head: a wedge, split: the lower half hangs
    block((0, -0.56, 2.16), (0.19, 0.27, 0.13), "Head", between((0, 0, 0), (0, -0.25, 1)), n=30)
    block((0, -0.55, 1.98), (0.14, 0.23, 0.065), "Head", between((0, 0, 0), (0, 0.30, 1)), n=24)
    for i in range(12):
        s = 1 if i % 2 else -1
        y = -0.80 + 0.045 * (i // 2)
        shard("ice", (s * (0.05 + 0.014 * (i // 2)), y, 2.09), (0, -0.05, -1), R.uniform(0.07, 0.13), 0.017, "Head", 1300 + i, 5, 0.05)
        shard("ice", (s * (0.04 + 0.013 * (i // 2)), y + 0.03, 1.99), (0, -0.05, 1), R.uniform(0.05, 0.09), 0.014, "Head", 1320 + i, 5, 0.05)
    for s in (1, -1):
        for q in range(3):
            shard("ice", (s * (0.10 + 0.03 * q), -0.42 + 0.06 * q, 2.22), (s * (0.5 + 0.3 * q), 1.0, 0.7), 0.42 - 0.09 * q, 0.045, "Head", 1340 + q + s, 5, 0.06)
        P, F = ball_mesh(8)
        K.put("eye", P * 0.022 + V((s * 0.105, -0.70, 2.145)), F, "Head", {})
    for s, m in ((1, "ArmL"), (-1, "ArmR")):
        a, b, c = V((s * 0.66, -0.06, 2.10)), V((s * 0.96, 0.10, 1.36)), V((s * 0.90, -0.38, 0.72))
        K.bone(f"{m}_Upper", "Chest", a, b, 0.22, 0.17), K.bone(f"{m}_Fore", f"{m}_Upper", b, c, 0.17, 0.2), K.bone(f"{m}_Hand", f"{m}_Fore", c, c + V((0, -0.08, -0.22)), 0.18, 0.15)
        block(a, (0.30, 0.28, 0.27), f"{m}_Upper", n=30), block(a + (b - a) * 0.6, (0.17, 0.17, 0.27), f"{m}_Upper", between(a, b, (0, 1, 0)))
        block(b, (0.17, 0.17, 0.15), f"{m}_Fore"), block(b + (c - b) * 0.55, (0.21, 0.20, 0.34), f"{m}_Fore", between(b, c, (0, 1, 0)), n=30)
        for i in range(5):
            shard("ice", b + (c - b) * (0.05 + 0.17 * i) + V((s * 0.10, 0.10, 0)), (s * 0.7, 0.8, 0.5), R.uniform(0.25, 0.42), 0.05, f"{m}_Fore", 1400 + i + 9 * s, 5, 0.06)
            shard("ice", a + V((s * R.uniform(-0.1, 0.2), R.uniform(-0.12, 0.15), 0.12)), (s * R.uniform(0.2, 0.9), R.uniform(-0.2, 0.4), 1), R.uniform(0.25, 0.5), 0.07, f"{m}_Upper", 1430 + i + 9 * s, 6, 0.10)
        block(c + (0, -0.02, -0.08), (0.19, 0.18, 0.16), f"{m}_Hand", n=24)
        for i, (x, y) in enumerate(((-0.13, -0.09), (-0.02, -0.15), (0.10, -0.12), (0.16, 0.02))):
            p = c + V((x, y, -0.14))
            q, e = p + V((x * 0.4, y * 0.6, -0.15)), p + V((x * 0.5, y * 0.9 - 0.03, -0.44))
            K.bone(f"{m}_F{i}a", f"{m}_Hand", p, q, 0.05, 0.045), K.bone(f"{m}_F{i}b", f"{m}_F{i}a", q, e, 0.045, 0.02)
            shard("ice", p, q - p, 0.17, 0.055, f"{m}_F{i}a", 1460 + i, 6, 0.7), shard("ice", q, e - q, 0.31, 0.048, f"{m}_F{i}b", 1470 + i, 5, 0.03)
    for s, m in ((1, "L"), (-1, "R")):
        a, b, c = V((s * 0.27, 0.12, 1.06)), V((s * 0.40, -0.12, 0.62)), V((s * 0.40, 0.08, 0.20))
        K.bone(f"{m}_Upper", "Body", a, b, 0.2, 0.17), K.bone(f"{m}_Fore", f"{m}_Upper", b, c, 0.17, 0.16), K.bone(f"{m}_Hand", f"{m}_Fore", c, c + V((0, -0.10, -0.1)), 0.17, 0.16)
        block(a + (b - a) * 0.4, (0.23, 0.23, 0.30), f"{m}_Upper", between(a, b, (0, 1, 0)), n=28), block(b, (0.17, 0.17, 0.15), f"{m}_Fore"), block(b + (c - b) * 0.62, (0.19, 0.20, 0.24), f"{m}_Fore", between(b, c, (0, 1, 0)))
        shard("ice", b + V((0, -0.08, 0.05)), (0, -1, 0.9), 0.30, 0.07, f"{m}_Fore", 1500 + s, 5, 0.05)
        block(c + (0, 0, -0.09), (0.24, 0.24, 0.115), f"{m}_Hand", flat=(((0, 0, -1), 0.8),))
        for i, x in enumerate((-0.14, 0.0, 0.14)):
            p, e = c + V((x, -0.16, -0.10)), c + V((x * 1.4, -0.42, -0.175))
            K.bone(f"{m}_F{i}a", f"{m}_Hand", p, (p + e) / 2, 0.06, 0.05), K.bone(f"{m}_F{i}b", f"{m}_F{i}a", (p + e) / 2, e, 0.05, 0.03)
            shard("ice", p, e - p, 0.30, 0.065, f"{m}_F{i}b", 1520 + i, 5, 0.05)
    K.save(sys.argv[2], ("L", "R"), head_at=V((0, -0.55, 2.1)))


def fulgurite():
    """Where lightning went into a beach it left a root of glass. This is what it left where it went into the same beach ten thousand times."""
    R = random.Random(8)
    def tube(line, r0, r1, bone_, seed, twigs=0, n=9, wild=0.020):
        rng = np.random.default_rng(seed)
        line = bend(line, 8)
        t = np.linspace(0, 1, len(line))
        L = np.linalg.norm(line[-1] - line[0])
        line = line + rng.normal(0, wild * L * 0.5, line.shape) * (np.sin(t * math.pi) ** 0.5)[:, None]
        rad = (r0 + (r1 - r0) * t) * rng.uniform(0.72, 1.35, len(line))
        K.cord("glass", line, rad, bone_, n)
        for _ in range(twigs):
            i = int(rng.integers(2, len(line) - 1))
            d = unit(unit(line[-1] - line[0]) * 0.6 + rng.normal(0, 0.8, 3))
            l = rng.uniform(0.10, 0.30) * min(1.0, L * 1.6)
            q = line[i] + d * l
            K.cord("glass", bend([line[i], line[i] + d * l * 0.5 + rng.normal(0, 0.02, 3), q], 4) + rng.normal(0, 0.004, (9, 3)), np.linspace(rad[i] * 0.55, 0.004, 9), bone_, 6)
            for _ in range(2):
                e = q + unit(d + rng.normal(0, 0.7, 3)) * l * 0.55
                K.cord("glass", [line[i] + d * l * 0.6, (line[i] + d * l * 0.6 + e) / 2 + rng.normal(0, 0.008, 3), e], [rad[i] * 0.32, 0.005, 0.0025], bone_, 5)
        return line
    sp = [V(p) for p in ((0, 0.10, 1.18), (0.02, 0.14, 1.42), (-0.01, 0.05, 1.70), (0, -0.08, 1.95), (0, -0.20, 2.10))]
    K.bone("Body", "", sp[0], sp[1], 0.08, 0.08), K.bone("Belly", "Body", sp[1], sp[2], 0.08, 0.14), K.bone("Chest", "Belly", sp[2], sp[4], 0.16, 0.14), K.bone("Head", "Chest", (0, -0.24, 2.14), (0, -0.40, 2.36), 0.09, 0.08)
    for i in range(4):
        o = V((R.uniform(-0.04, 0.04), R.uniform(-0.03, 0.03), 0))
        tube([sp[0] + o, sp[1] - o, sp[2] + o], 0.030, 0.034, "Belly", 10 + i, 2), tube([sp[2] + o, sp[3] - o, sp[4]], 0.034, 0.026, "Chest", 20 + i, 2)
    for i in range(7):                                                      # ribs: each a fork that closed on itself
        for s in (1, -1):
            z = 1.98 - i * 0.075
            w = 0.27 - 0.018 * abs(i - 2)
            tube([(s * 0.02, 0.06, z + 0.04), (s * w, 0.04, z), (s * w * 0.75, -0.17, z - 0.07), (s * 0.03, -0.22 + 0.012 * i, z - 0.05)], 0.019, 0.012, "Chest" if i < 5 else "Belly", 40 + i * 2 + s, 2)
    for s in (1, -1):
        tube([(0, -0.02, 2.02), (s * 0.18, -0.06, 2.07), (s * 0.36, -0.02, 2.03)], 0.034, 0.030, "Chest", 70 + s, 3), tube([(0, 0.10, 1.22), (s * 0.10, 0.12, 1.24), (s * 0.17, 0.10, 1.16)], 0.034, 0.030, "Body", 74 + s, 2)
    # head: no skull; a crown where the bolt always comes in, a cage below it with the light inside
    tube([(0, -0.16, 2.08), (0, -0.25, 2.20), (0, -0.30, 2.27)], 0.030, 0.034, "Head", 80, 2)
    for i in range(8):
        a = TAU * i / 8
        o = V((math.cos(a), math.sin(a), 0))
        tube([V((0, -0.31, 2.24)) + o * 0.02, V((0, -0.33, 2.34)) + o * 0.098, V((0, -0.33, 2.45)) + o * 0.03], 0.014, 0.012, "Head", 90 + i, 1)
        if i % 2 == 0 or i in (1, 3):
            tube([V((0, -0.33, 2.44)) + o * 0.03, V((0, -0.31, 2.60)) + o * 0.13, V((0, -0.26, 2.80 + 0.10 * R.random())) + o * R.uniform(0.18, 0.36)], 0.020, 0.005, "Head", 100 + i, 5)
    P, F = ball_mesh(12)
    K.put("spark", P * (0.045, 0.045, 0.055) + V((0, -0.33, 2.35)), F, "Head", {}), K.put("spark", P * (0.06, 0.05, 0.09) + V((0, -0.06, 1.82)), F, "Chest", {})
    def limb(m, J, root_, rads, hand, fan, bn, foot):
        K.bone(f"{m}_{bn[0]}", root_, J[0], J[1], rads[0], rads[1])
        for i in range(1, len(J) - 1):
            K.bone(f"{m}_{bn[i]}", f"{m}_{bn[i - 1]}", J[i], J[i + 1], rads[i], rads[i + 1])
        K.bone(f"{m}_Hand", f"{m}_{bn[len(J) - 2]}", J[-1], V(J[-1]) + V(hand), rads[-1], rads[-1])
        for i in range(len(J) - 1):
            for q in range(3 if i == 0 else 2):
                o = V((R.uniform(-1, 1), R.uniform(-1, 1), 0)) * 0.022
                tube([V(J[i]) + o, (V(J[i]) + V(J[i + 1])) / 2 - o * 1.6, V(J[i + 1]) + o * 0.6], rads[i] * 0.62, rads[i + 1] * 0.66, f"{m}_{bn[i]}", hash_(m) + 7 * i + q, 3)
        w = V(J[-1])
        for i, (x, y, l) in enumerate(fan):
            d = V((x, y, 0))
            if foot:
                p, q, e = w, w + d * 0.5 + V((0, 0, -w[2] * 0.55)), w + d + V((0, 0, -w[2] + 0.006))
            else:
                p, q, e = w + V(hand) * 0.3, w + d * 0.9 + V(hand) * 0.95, w + d * 1.1 + V(hand) * (1.0 + l)
            K.bone(f"{m}_F{i}a", f"{m}_Hand", p, q, 0.016, 0.013), K.bone(f"{m}_F{i}b", f"{m}_F{i}a", q, e, 0.013, 0.006)
            tube([p, (p + q) / 2, q], 0.019, 0.015, f"{m}_F{i}a", hash_(m) + 60 + i, 1), tube([q, (q + e) / 2 + V((0, 0, 0.012)), e], 0.014, 0.0035, f"{m}_F{i}b", hash_(m) + 70 + i, 2)
    hash_ = lambda m: sum(map(ord, m)) * 13
    for s, m in ((1, "ArmL"), (-1, "ArmR")):
        limb(m, [(s * 0.36, -0.02, 2.03), (s * 0.58, 0.10, 1.52), (s * 0.55, -0.22, 1.05)], "Chest", (0.040, 0.034, 0.028), (0, -0.04, -0.14), [(-0.09, -0.03, 1.5), (-0.03, -0.08, 1.9), (0.04, -0.07, 1.8), (0.10, -0.02, 1.4), (-s * 0.05, 0.07, 1.1)], ("Upper", "Fore"), False)
    for s, m in ((1, "L"), (-1, "R")):
        limb(m, [(s * 0.16, 0.10, 1.16), (s * 0.27, -0.16, 0.76), (s * 0.25, 0.20, 0.40), (s * 0.25, 0.06, 0.10)], "Body", (0.044, 0.036, 0.028, 0.026), (0, -0.09, -0.06), [(-0.12, -0.20, 1), (0.0, -0.28, 1), (0.12, -0.20, 1), (0.02, 0.15, 1)], ("Upper", "Mid", "Fore"), True)
    K.save(sys.argv[2], ("L", "R"), head_at=V((0, -0.33, 2.35)))


{"Slagheart": slagheart, "Calving": calving, "Fulgurite": fulgurite}[sys.argv[1]]()
