"""The troll (docs/design/troll.md): three and a half metres of it, and it would be more if it stood up. True anatomy (anatomy.py) carried to a
troll's joints; belly, folds, scars, warts, face, hands and feet by rule. Its loincloth and whatever else it wears are made apart.

  python3 tools/monsters/troll.py <out.npz> [step] [--head]      --head: only its head, to work on the face"""
import math
import random
import sys

import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree

import anatomy
import sculpt
from sculpt import V, ball, begin, bend, bone, chain, cone, cut, digits, frame, hard, mark, on_skin, save, sheet, step_of, tooth, tube, turned, unit

ONLY = "--head" in sys.argv
R = random.Random(7)
if ONLY:
    begin((-0.62, -1.50, 2.35), (0.62, -0.20, 3.42), step_of(sys.argv, 0.006))
else:
    begin((-1.62, -1.36, -0.03), (1.62, 0.92, 3.42), step_of(sys.argv, 0.010))
m = lambda p, s: V((p[0] * s, p[1], p[2]))
SIDES = ((1, "L"), (-1, "R"))

# ---- where its joints are ----
HIP, KNEE, ANK, TOE = V((0.29, 0.10, 1.42)), V((0.50, -0.22, 0.82)), V((0.53, 0.08, 0.21)), V((0.64, -0.36, 0.07))
CLAV, SHO, ELB, WRI = V((0.07, -0.44, 2.56)), V((0.74, -0.14, 2.66)), V((1.06, 0.10, 1.80)), V((1.02, -0.38, 1.02))
PALM = unit((-0.06, -0.42, -0.90))
TAIL, LOIN, WAIST, NAPE, SKULL, CROWN = V((0, 0.34, 1.38)), V((0, 0.30, 1.64)), V((0, 0.26, 2.00)), V((0, -0.20, 2.84)), V((0, -0.50, 2.84)), V((0, -0.80, 3.06))
HEAD = V((0, -0.80, 2.88))
HT = frame((0, -1, -0.16), (0, 0, 1))
H = lambda x, y, z: HEAD + HT @ V((x, z, y), float)                     # to its left, ahead, up, from the middle of its head


# ================================================================ body
def body():
    G = {"Pelvis": (TAIL, LOIN, (0, -1, -0.1), (3.3, 3.0)), "Loin": (LOIN, WAIST, (0, -1, 0), (3.6, 3.2)), "Chest": (WAIST, NAPE, (0, -1, -0.45), (3.40, 2.95)), "Neck": (NAPE, SKULL, (0, -0.4, -1), (3.6, 3.4))}
    for s, k in ((1, "_L"), (-1, "_R")):
        G["Clav" + k] = (m(CLAV, s), m(SHO, s), (0, -0.1, 1), (2.7, 2.9))
        G["Arm" + k] = (m(SHO, s), m(ELB, s), (-0.25 * s, -1, -0.1), (4.0, 3.9))
        G["Fore" + k] = (m(ELB, s), m(WRI, s), (-0.35 * s, -1, 0.2), (5.0, 4.4))
        G["Thigh" + k] = (m(HIP, s), m(KNEE, s), (0.25 * s, -1, 0.2), (3.2, 3.2))
        G["Shin" + k] = (m(KNEE, s), m(ANK, s), (0.2 * s, -1, 0), (3.5, 3.5))
        G["Foot" + k] = (m(ANK, s), m(TOE, s), (0, -0.4, 1), (3.0, 3.0))
    anatomy.flesh(G, skin=0.018, close=0.030, soft=1.3, without=("digastric", "hyoid", "platysma", "capitis", "finger", "of left hand", "of right hand", "of left foot", "of right foot", "pollicis", "hallucis", "digitorum", "palmaris", "indicis"),
                  big={"trapezius": 1.3, "deltoid": 1.2, "brachioradialis": 1.35, "triceps": 1.15, "carpi": 1.2, "gastroc": 0.62, "soleus": 0.8})
    for s, _ in SIDES:
        a, b = m(ELB, s), m(WRI, s)
        chain([a + (b - a) * t for t in (0.10, 0.38, 0.75, 1.0)], (0.135, 0.150, 0.105, 0.085), 0.05)
        cone((s * 0.14, 0.26, 2.12), (s * 0.20, 0.27, 1.62), 0.15, 0.16, 0.08)
        ball((s * 0.20, -0.02, 1.50), (0.18, 0.17, 0.16), 0.08)
        chain([m(KNEE, s) + (0, 0.06, -0.04), m(KNEE, s) * 0.6 + m(ANK, s) * 0.4 + (0, 0.085, 0), m(ANK, s) + (0, 0.02, 0.03)], (0.135, 0.128, 0.090), 0.07)
        chain([m(HIP, s) * 0.45 + m(KNEE, s) * 0.55, m(KNEE, s) + (0, 0.02, 0.02), m(KNEE, s) * 0.62 + m(ANK, s) * 0.38 + (0, 0.05, 0), m(KNEE, s) * 0.25 + m(ANK, s) * 0.75 + (0, 0.03, 0)], (0.205, 0.172, 0.158, 0.118), 0.12)      # a knee like a tree's
        ball(m(SHO, s) + (s * 0.00, 0.0, 0.00), (0.20, 0.22, 0.19), 0.12)
        chain([m(SHO, s) + (m(ELB, s) - m(SHO, s)) * t + (s * 0.015, 0, 0) for t in (0.05, 0.30, 0.55, 0.85)], (0.185, 0.178, 0.160, 0.125), 0.10)      # no waist between shoulder and arm
        ball((s * 0.40, -0.07, 2.76), (0.30, 0.22, 0.155), 0.12)                                         # from neck to shoulder
    # the hump its neck grows out of the front of
    ball((0, 0.03, 2.86), (0.40, 0.25, 0.20), 0.14)
    for i, t in enumerate(np.linspace(0.05, 1, 9)):                                                     # the backbone's knobs over it
        p = bend([WAIST, (0, 0.20, 2.42), (0, 0.06, 2.86), (0, -0.28, 3.02)], 8)
        q = on_skin(p[int(t * (len(p) - 1))], (0, 1, 0.35 + 0.6 * t), 0.62, -0.012)
        ball(q, (0.034, 0.040, 0.044), 0.030)
    # the belly: it hangs, over whatever holds the loincloth up
    ball((0, -0.20, 1.86), (0.45, 0.36, 0.36), 0.14)
    ball((0, -0.36, 1.68), (0.45, 0.32, 0.28), 0.11)
    ball((0, -0.49, 1.575), (0.37, 0.24, 0.195), 0.09)
    for s, _ in SIDES:
        ball((s * 0.42, 0.06, 1.68), (0.15, 0.20, 0.13), 0.07)                                           # rolls over its hips
        ball((s * 0.40, 0.10, 1.90), (0.13, 0.19, 0.11), 0.06)
        ball((s * 0.25, -0.33, 2.36), (0.25, 0.20, 0.13), 0.11, frame((s * 0.25, -1, -0.25), (0, 0, 1)))
        ball((s * 0.27, -0.42, 2.25), (0.17, 0.085, 0.10), 0.09, frame((s * 0.25, -1, -0.2), (0, 0, 1)))     # a chest that has slipped
        q = on_skin((s * 0.31, -0.2, 2.24), (s * 0.12, -1, -0.08), 0.6, -0.008)
        ball(q, (0.026, 0.020, 0.022), 0.02), mark("red", q, 0.055)
    ball((0.01, -0.76, 1.70), (0.020, 0.040, 0.030), 0.03, op=cut)
    for z, w, y in ((1.96, 0.36, -0.02), (2.05, 0.30, 0.0), (1.485, 0.30, 0.02)):                        # creases between the rolls
        way = [on_skin(V((0, 0.0, z + 0.03 * math.cos(2.2 * a))), (math.sin(a), -math.cos(a), 0), 0.95, 0.004) for a in np.linspace(-1.15, 1.15, 15)]
        chain(way, [0.010 + 0.006 * math.sin(3 * i) for i in range(15)], 0.03, op=cut)
    for s, side in SIDES:
        # an elbow and a knee with callus on them
        q = on_skin(m(ELB, s), (s * 0.3, 1, 0.05), 0.35, -0.02)
        ball(q, (0.055, 0.05, 0.060), 0.03), mark("callus", q, 0.11)
        q = on_skin(m(KNEE, s), (s * 0.1, -1, 0.1), 0.35, -0.025)
        ball(q, (0.075, 0.05, 0.080), 0.03), mark("callus", q, 0.12)
        # ---- hands like shovels ----
        w = m(WRI, s)
        back = unit((s * 0.80, -0.50, 0.25))
        cone(w - m(PALM, s) * 0.12, w + m(PALM, s) * 0.05, 0.095, 0.088, 0.05)
        fan = [(s * q, s * a, l) for q, a, l in ((1.0, 0.16, 0.92), (0.36, 0.05, 1.06), (-0.32, -0.05, 1.00), (-1.0, -0.17, 0.80))]
        ends, mid = digits(f"Arm{side}", w, m(PALM, s), back, fan, 2.55, (0.30, 0.42, 0.34), 1.55, 50 + s, wide=0.058, thick=0.0225, thumb=(1.15 * s, 0.80 * s, 0.35), web=0.22, soft=0.010)
        ball((w + mid) / 2 - back * 0.02, (0.110, 0.062, 0.125), 0.05, np.stack([np.cross(back, m(PALM, s)), back, m(PALM, s)], 1))
        ball(w + m(PALM, s) * 0.10 - back * 0.055 + np.cross(m(PALM, s), back) * s * 0.075, (0.060, 0.050, 0.080), 0.04)   # the thumb's own muscle
        for q in np.linspace(-0.9, 0.9, 4):
            mark("callus", mid + back * 0.05 + np.cross(m(PALM, s), back) * q * 0.14, 0.05)
        bone(f"Arm{side}_Upper", f"Shoulder{side}", m(SHO, s), m(ELB, s), 0.20, 0.17, 0.09)
        bone(f"Arm{side}_Fore", f"Arm{side}_Upper", m(ELB, s), w, 0.18, 0.11, 0.07)
        bone(f"Arm{side}_Hand", f"Arm{side}_Fore", w, mid, 0.10, 0.13, 0.04)
        bone(f"Shoulder{side}", "Chest", m(CLAV, s) + (s * 0.10, 0.08, 0.05), m(SHO, s), 0.20, 0.24, 0.14)
        # ---- feet flat as spades ----
        a = m(ANK, s)
        f = unit((s * 0.24, -1, -0.10))
        f0 = a + (s * 0.02, -0.12, -0.105)
        cone(a + (0, 0.01, -0.06), f0 + f * 0.12, 0.115, 0.085, 0.07, ((0, 0, 1), 0.75))
        ball(a + (0, 0.085, -0.135), (0.088, 0.10, 0.072), 0.05)                                          # the heel
        mark("callus", a + (0, 0.10, -0.15), 0.11)
        fan = [(-s * q, -s * b, l) for q, b, l in ((1.05, 0.10, 1.18), (0.42, 0.02, 1.02), (-0.18, -0.10, 0.94), (-0.72, -0.22, 0.86), (-1.18, -0.36, 0.76))]
        ends, mid = digits(side, f0, f, (0, -0.08, 1), fan, 2.70, (-0.10, 0.32, 0.26), 1.25, 70 + s, parts=(0.045, 0.032, 0.030), knuckles=0.095, wide=0.046, thick=0.0215, web=0.10, soft=0.010)
        ball((f0 + mid) / 2 + (0, 0.02, -0.005), (0.125, 0.16, 0.058), 0.06, frame((0, 0, 1), -f)[:, [0, 1, 2]])
        bone(f"{side}_Upper", "Body", m(HIP, s), m(KNEE, s), 0.24, 0.17, 0.10)
        bone(f"{side}_Fore", f"{side}_Upper", m(KNEE, s), a, 0.17, 0.11, 0.07)
        bone(f"{side}_Hand", f"{side}_Fore", a, mid, 0.12, 0.12, 0.05)
    # what was done to it once: long scars, grown shut too thick, and a stump of new growth where something was cut off it
    def scar(c, a0, a1, z0, z1, r, n=14):
        way = [on_skin(V(c) + (0, 0, z0 + (z1 - z0) * t), (math.sin(a0 + (a1 - a0) * t), -math.cos(a0 + (a1 - a0) * t), 0), 0.95, 0.002) for t in np.linspace(0, 1, n)]
        chain(way, [r * (0.6 + 0.6 * math.sin(math.pi * i / (n - 1))) for i in range(n)], 0.012)
        for i, p in enumerate(way):
            mark("scar", p, r * 2.0)
            if 0 < i < n - 1:
                d = unit(way[i + 1] - way[i - 1])
                x = unit(np.cross(d, p - V(c) - (0, 0, z0 + (z1 - z0) * i / (n - 1))))
                cone(p - x * r * 2.6, p + x * r * 2.6, r * 0.35, r * 0.35, 0.008)
    scar((0, 0.05, 0), 0.55, 1.25, 2.05, 1.70, 0.012)
    scar((0, 0.0, 0), -0.75, -0.15, 2.52, 2.18, 0.014)
    scar((0, 0.0, 0), 2.3, 3.4, 2.55, 2.20, 0.013)
    bone("Body", "", TAIL, LOIN, 0.36, 0.34, 0.14)
    MIDC = (WAIST + NAPE) / 2 + (0, 0.08, 0)
    bone("Spine1", "Body", LOIN, WAIST, 0.36, 0.38, 0.16)
    bone("Spine2", "Spine1", WAIST, MIDC, 0.40, 0.44, 0.16)
    bone("Chest", "Spine2", MIDC, NAPE, 0.44, 0.34, 0.14)
    bone("Belly", "Spine1", (0, -0.18, 1.86), (0, -0.52, 1.60), 0.30, 0.26, 0.12)
    # ---- a mane like a burnt hedge, down over the hump ----
    for i in range(330 if sculpt.STEP < 0.009 else 150):                                                  # it grows and mats in locks
        t = R.random() ** 0.8
        x = R.gauss(0, 0.17 + 0.05 * (1 - t))
        c = V((x, *(NAPE + (WAIST - NAPE) * t * 0.75)[1:]))
        l0 = R.uniform(0.16, 0.42) * (1.15 - 0.6 * t)
        lean0 = V((R.gauss(0, 0.30) + x * 1.1, 0.50, -0.45))
        for _ in range(R.randint(8, 15)):
            o = c + (R.gauss(0, 0.020), 0, R.gauss(0, 0.020))
            way = unit((o[0] * 1.2, 0.75 + 0.5 * t, 1.1 - 1.0 * t))
            p = on_skin(o, way, 0.75, -0.006, True)
            if p is None:
                continue
            l = l0 * R.uniform(0.6, 1.1)
            lean = unit(way * 0.45 + lean0 + V([R.gauss(0, 0.09) for _ in range(3)]))
            to = (c - o) * 0.6                                                                            # a lock draws together at its end
            tube("hair", [p + to * u * u + (way * 0.45 * (1 - u) + lean * (0.55 + 0.45 * u)) * l * u + V((0, 0, -0.42)) * l * u * u for u in np.linspace(0, 1, 6)], R.uniform(0.0022, 0.0044), 4, "", 0.25)

# ================================================================ head
LOCAL, EYES, EYE_R = [], {}, 0.036
AM = 80.0                                                                                              # the mouth goes this far round, degrees


def mouth(u, up=0.0, out=0.0):
    """Its bite from corner (-1) to corner (1)."""
    a = math.radians(AM) * u
    return H((0.172 + out) * math.sin(a), 0.055 + (0.235 + out) * math.cos(a), -0.172 - 0.045 * u * u + 0.012 * math.sin(2.3 * u) + up)


def globe(c, look, er, bone_, n=64, k=44):
    T = frame(look, (0, 0, 1))
    pts = []
    for j in range(k):
        a = math.pi * (j / (k - 1)) ** 1.25 if j else 0.0
        for i in range(n):
            g = 2 * math.pi * i / n
            q = V((math.sin(a) * math.cos(g), math.sin(a) * math.sin(g), math.cos(a)))
            LOCAL.append(q)
            pts.append(c + T @ q * er * (1 + 0.085 * max(0.0, 1 - (a / 0.70) ** 2) ** 0.9))
    hard("eye", pts, [(j * n + i, j * n + (i + 1) % n, j * n + n + (i + 1) % n, j * n + n + i) for j in range(k - 1) for i in range(n)], bone_)


def head():
    # neck and gullet, thick as a man
    cone(NAPE + (0, 0.05, -0.05), H(0, -0.10, -0.03), 0.235, 0.185, 0.10)
    cone((0, -0.40, 2.54), H(0, 0.03, -0.22), 0.170, 0.130, 0.08)
    for s in (-1, 1):
        chain(bend([m(CLAV, s) + (0, -0.02, 0.03), (s * 0.15, -0.50, 2.70), H(s * 0.165, -0.12, -0.06)], 6), 0.050, 0.05)
    # the skull: low, sloping, not much kept in it
    ball(H(0, -0.09, 0.075), (0.185, 0.150, 0.225), 0.06, HT)
    ball(H(0, 0.02, -0.03), (0.200, 0.155, 0.200), 0.06, HT)
    ball(H(0, 0.115, -0.115), (0.158, 0.105, 0.145), 0.05, HT)                                             # muzzle
    for s in (-1, 1):
        ball(H(s * 0.168, 0.070, -0.030), (0.052, 0.045, 0.085), 0.035, HT)                                # cheekbones
        ball(H(s * 0.150, 0.010, -0.150), (0.060, 0.085, 0.080), 0.04, HT)                                 # jowls
    # the jaw: a drawer pulled out
    chain(bend([H(-0.185, -0.075, -0.120), H(-0.175, 0.05, -0.250), H(-0.100, 0.230, -0.285), H(0, 0.285, -0.285), H(0.100, 0.230, -0.285), H(0.175, 0.05, -0.250), H(0.185, -0.075, -0.120)], 6), 0.066, 0.04)
    ball(H(0, 0.12, -0.255), (0.125, 0.050, 0.130), 0.05, HT)
    ball(H(0.012, 0.315, -0.292), (0.058, 0.042, 0.036), 0.03, HT)                                          # chin
    for i in range(3):                                                                                    # wattles from chin to breast
        w = 0.135 + 0.018 * i
        c = H(0, 0.13 - 0.055 * i, -0.300 - 0.040 * i)
        chain([c + HT @ V((math.sin(a) * w, 0.028 * (1 - math.cos(a)) * 3, math.cos(a) * w * 0.55)) for a in np.linspace(-1.3, 1.3, 11)], 0.026, 0.022)
    # ---- mouth ----
    US = np.linspace(-1, 1, 25)
    chain([mouth(u, 0.0, -0.02) for u in US], [0.012 + 0.022 * (1 - u * u) ** 0.5 for u in US], 0.012, op=cut)
    for d in (0.055, 0.085, 0.115):
        chain([mouth(u * 0.92, 0.0, -d) for u in US], [0.012 + 0.024 * (1 - u * u) ** 0.5 for u in US], 0.012, op=cut)
    ball(H(0, 0.10, -0.165), (0.105, 0.034, 0.125), 0.02, HT, op=cut)
    chain([mouth(u, 0.042 + 0.010 * math.cos(9 * u), 0.006) for u in US], [0.016 + 0.008 * (1 - u * u) for u in US], 0.018)                 # upper lip
    chain([mouth(u, -0.046 - 0.010 * (1 - u * u), 0.022 * (1 - u * u) + 0.004) for u in US], [0.017 + 0.015 * (1 - u * u) for u in US], 0.018)  # the lower hangs
    for u in US:
        mark("lips", mouth(u, 0.026, -0.006), 0.018), mark("lips", mouth(u, -0.030, 0.004), 0.024)
        for d in (0.05, 0.09, 0.13):
            mark("in", mouth(u * 0.9, 0.0, -d), 0.045)
    mark("in", H(0, 0.10, -0.165), 0.11), mark("in", H(0, 0.02, -0.165), 0.08), mark("in", H(0, 0.17, -0.165), 0.06)
    for s in (-1, 1):                                                                                     # folds that run down from nose to corner and on to the jaw
        ball(H(s * 0.112, 0.150, -0.070), (0.075, 0.075, 0.080), 0.045, HT)                                  # cheeks behind them
        lie = lambda p, lift: on_skin(H(0, 0.02, p[2]), H(*p) - H(0, 0.02, p[2]), 0.36, lift)
        chain([lie(p, 0.002) for p in bend([(s * 0.080, 0.215, -0.050), (s * 0.150, 0.190, -0.105), (s * 0.188, 0.110, -0.205), (s * 0.180, 0.110, -0.275)], 6)], 0.0145, 0.022)
        chain([lie(p, 0.004) for p in bend([(s * 0.108, 0.200, -0.050), (s * 0.178, 0.165, -0.105), (s * 0.206, 0.080, -0.200)], 6)], 0.0070, 0.012, op=cut)
    tongue = bend([H(0, 0.02, -0.190), H(0.0, 0.12, -0.178), H(0.008, 0.200, -0.182), H(0.014, 0.236, -0.192)], 5)
    chain(tongue, np.linspace(0.044, 0.026, len(tongue)), 0.010, ((0, 0, 1), 0.50))
    for p in tongue:
        mark("tongue", p, 0.05)
    # ---- brow ----
    B = bend([H(-0.196, 0.055, 0.045), H(-0.150, 0.165, 0.082), H(-0.060, 0.212, 0.072), H(0, 0.206, 0.052), H(0.060, 0.212, 0.076), H(0.150, 0.165, 0.092), H(0.196, 0.055, 0.050)], 6)
    chain(B, [0.030 + 0.016 * math.sin(math.pi * i / (len(B) - 1)) + 0.004 * math.sin(2.7 * i) for i in range(len(B))], 0.030)
    for i, z in enumerate((0.128, 0.160, 0.192)):                                                         # and what it wrinkles when it thinks
        chain([on_skin(H(0, -0.02, 0.05), HT @ V((math.sin(a), (z - 0.05) / 0.22, math.cos(a))), 0.42, 0.002) for a in np.linspace(-0.8, 0.8, 9)], 0.0075, 0.012, op=cut)
    # ---- eyes: small, wet, set deep ----
    for s, side in SIDES:
        c = H(s * 0.092, 0.172, 0.022)
        look = HT @ V((s * 0.16, -0.05, 1.0))
        ball(c - look * 0.030, (0.075, 0.060, 0.045), 0.03, frame(look, (0, 0, 1)))
        ball(c, EYE_R + 0.004, 0.010, op=cut)
        T = frame(look, (0, 0, 1))
        rim = lambda a, r, d: c + T @ V((math.cos(a) * r * 1.12, math.sin(a) * r * 0.92, d))
        low = [rim(a, EYE_R * 1.00, EYE_R * 0.42) for a in np.linspace(math.pi * 1.02, math.pi * 1.98, 13)]
        up = [rim(a, EYE_R * 0.98, EYE_R * 0.50) + (0, 0, -0.010) for a in np.linspace(0.02 * math.pi, 0.98 * math.pi, 13)]
        ball(c + T @ V((0, -EYE_R * 1.05, 0)), (EYE_R * 1.4, EYE_R * 0.60, EYE_R * 0.9), 0.012, T)
        chain(low, 0.0125, 0.010), chain(up, 0.0135, 0.010)
        for p in low + up:
            mark("lids", p, 0.017)
        for k, r in enumerate((1.60, 1.98)):                                                              # bags
            chain([rim(a, EYE_R * r, EYE_R * (0.30 - 0.18 * k)) for a in np.linspace(math.pi * 1.08, math.pi * 1.92, 11)], 0.0105, 0.010)
        globe(c, look, EYE_R, f"Eye{side}")
        EYES[f"Eye{side}"] = (c, look)
    # ---- the nose: it hangs, and it has been broken ----
    N = bend([H(0.0, 0.200, 0.048), H(0.013, 0.262, 0.022), H(0.018, 0.318, -0.018), H(0.006, 0.358, -0.060), H(0.0, 0.362, -0.100)], 6)
    chain(N, np.interp(np.linspace(0, 1, len(N)), (0, 0.3, 0.42, 0.75, 1), (0.030, 0.037, 0.043, 0.056, 0.050)), 0.024)
    ball(H(0.012, 0.278, 0.018), (0.036, 0.026, 0.034), 0.02, HT)
    for s in (-1, 1):
        ball(H(s * 0.058, 0.300, -0.088), (0.042, 0.034, 0.046), 0.018, HT)
        ball(H(s * 0.034, 0.330, -0.128), (0.020, 0.034, 0.026), 0.010, HT, op=cut)
        mark("in", H(s * 0.034, 0.325, -0.120), 0.024)
        chain(bend([H(s * 0.040, 0.262, -0.050), H(s * 0.092, 0.268, -0.068), H(s * 0.098, 0.300, -0.118)], 5), 0.0085, 0.010, op=cut)
    mark("nose", N[-4], 0.085), mark("nose", N[-1], 0.07)
    for x, y, z, r in ((0.040, 0.370, -0.040, 0.013), (-0.045, 0.290, -0.010, 0.010), (0.130, 0.215, -0.070, 0.013), (-0.105, 0.120, 0.160, 0.017), (-0.140, 0.195, -0.205, 0.014), (0.035, 0.300, -0.285, 0.013)):
        q = on_skin(H(x * 0.6, y - 0.12, z), H(x, y, z) - H(x * 0.6, y - 0.12, z), 0.30, -0.002)                # warts, each with its hair
        ball(q, (r, r, r), 0.008), mark("wart", q, r * 1.3)
        for _ in range(3):
            d = unit(q - H(0, 0.05, z)) + V([R.gauss(0, 0.3) for _ in range(3)])
            tube("hair", [q + d * 0.055 * t + V((0, 0, -0.030)) * t * t for t in np.linspace(0, 1, 5)], 0.0009, 4, "Head", 0.3)
    # ---- ears, one of them chewed ----
    for s, side in SIDES:
        base, tip = H(s * 0.190, -0.050, 0.030), H(s * 0.520, -0.215, 0.075)
        d = tip - base
        upw = unit(np.cross(d, HT[:, 2]) * -s)
        upw = upw if upw[2] > 0 else -upw
        fwd = unit(np.cross(upw, d))
        fwd = fwd if fwd[1] < 0 else -fwd
        rows = []
        for t in np.linspace(0, 1, 13):
            wide = 0.118 * (math.sin(math.pi * min(1, 0.22 + t * 0.80)) ** 0.8) * (1 - 0.25 * t) + 0.004
            bite = 0.45 if s < 0 and 0.52 < t < 0.68 else (0.70 if s > 0 and 0.70 < t < 0.76 else 1.0)
            c = base + d * t + V((0, 0, -0.075)) * t * t
            rows.append([c + upw * wide * (v * (bite if v > 0 else 1)) + fwd * (0.055 * (v * v) * (1 - t * 0.7) - 0.030 * (1 - t) - 0.012 * math.sin(9 * t + 2 * v) * t) for v in np.linspace(-1, 1, 9)])
        sheet(rows, 0.0095, 0.012)
        rim = [r[-1] for r in rows[:-1]] + [r[0] for r in rows[::-1]]
        chain(rim, 0.0125, 0.010)
        chain([rows[i][4] - fwd * 0.004 for i in range(1, 10)], np.linspace(0.016, 0.008, 9), 0.012)          # the gristle down its middle
        ball(base + d * 0.06, (0.055, 0.050, 0.050), 0.03)
        ball(base + d * 0.10 + fwd * 0.045, (0.024, 0.030, 0.030), 0.012, op=cut)                            # and the hole
        mark("in", base + d * 0.09 + fwd * 0.03, 0.032)
        for r in rows[2:11:2]:
            mark("ear", r[4], 0.075)
        bone(f"Ear{side}a", "Head", base, base + d * 0.45 + V((0, 0, -0.014)), 0.06, 0.05, 0.05)
        bone(f"Ear{side}b", f"Ear{side}a", base + d * 0.45 + V((0, 0, -0.014)), tip + (0, 0, -0.07), 0.05, 0.02, 0.05)
        for _ in range(26):                                                                                # hair out of them
            p = base + d * R.uniform(0.05, 0.22) + fwd * 0.012 + upw * R.gauss(0, 0.022)
            v = unit(fwd + d * 0.8 + V([R.gauss(0, 0.35) for _ in range(3)]))
            tube("hair", [p + v * 0.10 * t + V((0, 0, -0.05)) * t * t for t in np.linspace(0, 1, 5)], 0.0011, 4, f"Ear{side}a", 0.3)
    # ---- teeth: few, and each its own idea ----
    def peg(u, up, long, wide, kind="fang", lean=0.0, hook=0.0):
        side = unit(mouth(u + 0.02) - mouth(u - 0.02))
        ahead = unit(np.cross(side, HT[:, 1]))
        ahead = ahead if ahead @ HT[:, 2] > 0 else -ahead
        z = HT[:, 1]
        base = mouth(u, 0.034 if up else -0.034, -0.040)
        way = unit((-z if up else z) + side * lean + ahead * (0.10 if up else 0.12))
        ball(base + (z if up else -z) * 0.010, (wide * 1.7, wide * 1.6, 0.020), 0.010, np.stack([side, ahead, z], 1))
        mark("gum", base, wide * 2.4 + 0.006)
        tooth(base, way, side, long, wide, wide * 0.82, kind, "" if up else "Jaw", hook, 12)
        return base
    for u, l, w, k in ((-0.86, 0.040, 0.014, .1), (-0.62, 0.046, 0.016, -.1), (-0.40, 0.050, 0.013, .15), (-0.17, 0.042, 0.017, 0), (0.05, 0.048, 0.018, -.08), (0.44, 0.052, 0.013, -.1), (0.66, 0.038, 0.017, .1), (0.88, 0.040, 0.014, 0)):
        peg(u, True, l, w, lean=k)
    for u, l, w, k in ((-0.80, 0.044, 0.016, 0), (-0.27, 0.040, 0.016, .2), (-0.06, 0.034, 0.017, -.1), (0.16, 0.044, 0.015, .15), (0.33, 0.032, 0.014, -.2), (0.79, 0.046, 0.016, 0)):
        peg(u, False, l, w, lean=k)
    for s in (-1, 1):                                                                                      # the tusks outside its lip
        long = 0.150 if s > 0 else 0.105
        b = mouth(s * 0.55, -0.045, -0.012)
        side = unit(mouth(s * 0.57) - mouth(s * 0.53))
        ball(b + HT @ V((0, -0.006, 0.004)), (0.032, 0.030, 0.030), 0.016)
        tooth(b, HT @ V((s * 0.30, 1.0, 0.28)), side, long, 0.0215, 0.020, "fang", "Jaw", -0.16 * s, 14)
        mark("gum", b + HT @ V((0, 0.012, 0.004)), 0.034)
    for _ in range(110):                                                                                   # what is left of its hair: long greasy locks round a bald top
        a = R.uniform(-1.75, 1.75)
        q = HT @ V((math.sin(a) * 0.85, R.uniform(0.35, 1.0), R.uniform(-1.1, 0.05)))
        l0, v0 = R.uniform(0.16, 0.44), V((R.gauss(0, 0.15) + math.sin(a) * 0.65, 0.55, -0.05))
        for _ in range(R.randint(5, 10)):
            p = on_skin(H(0, -0.08, 0.05), q + V([R.gauss(0, 0.05) for _ in range(3)]), 0.40, -0.004, True)
            if p is None:
                continue
            v = unit(unit(q) * 0.5 + v0 + V([R.gauss(0, 0.06) for _ in range(3)]))
            l = l0 * R.uniform(0.6, 1.1)
            tube("hair", [p + v * l * t + V((0, 0, -0.80)) * l * t * t for t in np.linspace(0, 1, 6)], R.uniform(0.0014, 0.0028), 4, "Head", 0.3)
    bone("Neck", "Chest", NAPE, SKULL + (0, 0.02, 0), 0.26, 0.22, 0.10)
    bone("Head", "Neck", SKULL + (0, 0.02, 0), H(0, 0.10, 0.10), 0.22, 0.20, 0.06)
    bone("Jaw", "Head", H(0, -0.06, -0.10), H(0, 0.26, -0.25), 0.10, 0.08, 0.04)
    bone("Nose", "Head", N[4], N[-1], 0.05, 0.07, 0.04)
    bone("Brow", "Head", H(0, 0.16, 0.085), H(0, 0.23, 0.085), 0.02, 0.02, 0.01)
    k = [tongue[int(q * (len(tongue) - 1))] for q in (0.0, 0.5, 1.0)]
    for i in range(2):
        bone(f"Tongue{i + 1}", f"Tongue{i}" if i else "Jaw", k[i], k[i + 1], 0.035, 0.03, 0.02)
    for side, (c, look) in ((n[-1], e) for n, e in EYES.items()):
        bone(f"Eye{side}", "Head", c, c + look * 0.03, 0.02, 0.02, 0.004)
        bone(f"LidU{side}", "Head", c + (0, 0, 0.01), c + look * 0.03 + (0, 0, 0.01), 0.01, 0.01, 0.004)
        bone(f"LidD{side}", "Head", c - (0, 0, 0.01), c + look * 0.03 - (0, 0, 0.01), 0.01, 0.01, 0.004)


# ================================================================ hide
def noise(P, size, seed, octaves=3):
    """Soft noise about 0, features `size` metres long."""
    q = np.random.RandomState(seed)
    out, amp, tot = np.zeros(len(P)), 1.0, 0.0
    for _ in range(octaves):
        grid = q.uniform(-1, 1, (48, 48, 48)).astype(np.float32)
        out += amp * ndimage.map_coordinates(grid, ((P / size) + 100).T, order=1 if octaves > 1 else 3, mode="grid-wrap")
        tot, amp, size = tot + amp, amp * 0.55, size * 0.5
    return out / tot


def step(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def plates(P, gap, seed, warp=0.3, squash=(1, 1, 1)):
    """Hide cracked into plates `gap` apart: 0 in the crack, 1 on top; and each plate's own number."""
    q = np.random.RandomState(seed)
    W = (P + np.stack([noise(P, gap * 3, seed + k, 2) for k in range(3)], 1) * gap * warp) * V(squash, float)
    pick = W[q.choice(len(W), min(len(W), 400000), replace=False)]
    seeds = pick[np.unique(np.floor(pick / gap).astype(int) @ (1, 1009, 1018081), return_index=True)[1]]
    d, i = cKDTree(seeds).query(W, k=2, workers=-1)
    return np.clip((d[:, 1] - d[:, 0]) / gap, 0, 1), q.uniform(0, 1, len(seeds))[i[:, 0]]


def hide(P, N, M):
    q = (P - HEAD) @ HT                                                                                   # left, up, ahead of the head
    near = step(0.62 - np.linalg.norm(P - H(0, 0.1, -0.05), axis=1), 0, 0.25)                               # how much it is face
    inn = np.clip(M["in"] * 1.4 - 0.2, 0, 1)
    lids = np.clip(M["lids"] * 1.3, 0, 1)
    eye = np.min([np.linalg.norm(P - c, axis=1) for c, _ in EYES.values()], 0)
    # thick and cracked on back, shoulders, outside of the arms and shins; soft on belly, throat, inside of the limbs
    thick = np.clip(0.50 + 0.55 * N[:, 1] + 0.25 * N[:, 2] + 0.45 * noise(P, 0.45, 3) + 0.25 * (np.abs(P[:, 0]) > 0.7) - 0.35 * near, 0, 1) * (1 - inn)
    thick = np.maximum(thick, np.clip(M["callus"] * 1.5, 0, 1)) if "callus" in M else thick
    big, tone = plates(P, 0.085, 21)
    mid, tone2 = plates(P, 0.030, 22)
    fine, _ = plates(P, 0.0115, 23, 0.35)
    dome = lambda c, w: np.sqrt(np.clip(c / w, 0, 1))
    out = 0.012 * noise(P, 0.22, 5) * (1 - near * 0.7)
    out += thick * ((dome(big, 0.40) - 0.7) * (0.0075 + 0.0055 * tone) + (dome(mid, 0.45) - 0.65) * 0.0042)
    out += (1 - thick) * (1 - inn) * (1 - lids) * (dome(mid, 0.30) - 0.75) * 0.0020
    out += (dome(fine, 0.5) - 0.6) * 0.0014 * (1 - inn) * (1 - lids)
    # skin that has somewhere to go folds: rings round joints, sags across the belly, creases in the face
    ridge = lambda x: 1 - np.abs(((x % 1) * 2 - 1)) ** 1.6
    warp = noise(P, 0.10, 9) * 0.05 + noise(P, 0.30, 10) * 0.10
    joint = np.zeros(len(P))
    along = np.zeros(len(P))
    for s in (1, -1):
        for a, b, c, w in ((SHO, ELB, WRI, 0.20), (ELB, WRI, WRI + PALM * 0.3, 0.16), (HIP, KNEE, ANK, 0.20), (KNEE, ANK, TOE, 0.13)):
            d = P - m(b, s)
            j = np.exp(-(np.linalg.norm(d, axis=1) / w) ** 2)
            t = d @ unit(m(c, s) - m(a, s))
            along = np.where(j > joint, t, along)
            joint = np.maximum(joint, j)
    out += joint * (ridge((along + warp * 0.35) / 0.038) - 0.6) * 0.0075 * (1 - near)
    belly = np.exp(-((P[:, 2] - 1.72) / 0.32) ** 2) * step(-N[:, 1], -0.2, 0.6) * (np.abs(P[:, 0]) < 0.62)
    out += belly * (ridge((P[:, 2] + 0.10 * P[:, 0] ** 2 + warp * 0.5) / 0.075) - 0.6) * 0.0045
    fold = near * (1 - inn) * (1 - lids)
    r = q[:, 0:3].copy()
    e = np.exp(-((eye - 0.075) / 0.045) ** 2)
    out += fold * e * (ridge((eye + warp * 0.10) / 0.0165) - 0.6) * 0.0036
    lip = np.clip(M["lips"] * 1.2, 0, 1)
    out += lip * (ridge((np.arctan2(q[:, 0], q[:, 2]) + warp * 0.4) / 0.075) - 0.6) * 0.0040
    out += fold * (1 - e) * (1 - lip) * (ridge((np.hypot(q[:, 0], q[:, 1] * 0.9) + warp * 0.55) / 0.036) - 0.6) * 0.0032 * step(noise(P, 0.12, 8), -0.35, 0.25)
    pore = np.clip(M["nose"] * 1.3, 0, 1)
    pit, _ = plates(P, 0.0090, 29, 0.2)
    out += pore * (dome(pit, 0.4) - 0.7) * 0.0022 + pore * 0.004 * noise(P, 0.035, 30)
    vein = np.clip(1 - np.abs(noise(P, 0.13, 14, 2)) / 0.022, 0, 1) * step(noise(P, 0.35, 15), -0.10, 0.12) * (1 - thick) * (1 - inn) * (1 - near * 0.6)
    out += vein * 0.0050
    wart = step(noise(P, 0.050, 17, 1), 0.48, 0.95) * step(noise(P, 0.5, 18), -0.05, 0.3) * (1 - inn) * (1 - lids)
    out += wart * 0.0110
    if "scar" in M:
        out *= 1 - 0.75 * np.clip(M["scar"] * 1.3, 0, 1)
    out[(eye < EYE_R + 0.010) | (lids > 0.7)] *= 0.25
    crack = np.clip(thick * (1 - dome(big, 0.20)) + 0.7 * thick * (1 - dome(mid, 0.22)) + 1.4 * joint * np.clip(0.5 - ridge((along + warp * 0.35) / 0.038), 0, 1) + 0.8 * fold * np.clip(0.5 - ridge((np.hypot(q[:, 0], q[:, 1] * 0.9) + warp * 0.55) / 0.036), 0, 1), 0, 1)
    # who holds what in the face
    low = np.array([mouth(u) for u in np.linspace(-1, 1, 41)])
    _, i = cKDTree(low).query(P, workers=-1)
    under = step((low[i] - P) @ HT[:, 1], -0.010, 0.012)
    hinge = H(0, -0.06, -0.10)
    ang = np.arctan2((hinge - P) @ HT[:, 1], (P - hinge) @ HT[:, 2])
    lowq = step(ang, 0.05, 0.42) * step(q[:, 2], -0.10, 0.03) * step(-np.linalg.norm(P - H(0, 0.10, -0.20), axis=1), -0.36, -0.24)
    lipz = step(0.30 - np.linalg.norm(P - H(0, 0.12, -0.17), axis=1), 0, 0.06) * (q[:, 2] > 0.04)
    hold = {"HOLD_Jaw": np.where(lipz > 0, lowq * (1 - lipz) + under * lipz, lowq)}
    for side, (c, look) in ((n[-1], e_) for n, e_ in EYES.items()):
        t = (P - c) @ frame(look, (0, 0, 1))
        z = step(EYE_R * 1.75 - np.linalg.norm(t, axis=1), 0, EYE_R * 0.45) * step(t[:, 2], -0.2 * EYE_R, 0.3 * EYE_R)
        hold[f"HOLD_LidU{side}"], hold[f"HOLD_LidD{side}"] = z * step(t[:, 1], -0.004, 0.006), z * step(-t[:, 1], -0.004, 0.006)
    hold["HOLD_Brow"] = np.exp(-((q[:, 1] - 0.09) / 0.055) ** 2) * step(q[:, 2], 0.06, 0.15) * (eye > EYE_R * 1.4)
    t1 = step(M["tongue"], 0.35, 0.65) * inn
    hold["HOLD_Tongue2"] = t1 * step(q[:, 2], 0.08, 0.17)
    hold["HOLD_Tongue1"] = t1 - hold["HOLD_Tongue2"]
    return out, {"thick": thick, "crack": crack, "tone": tone, "tone2": tone2, "vein": vein, "wart2": wart, "inside": inn, "face": near, **hold}


if not ONLY:
    body()
head()
if ONLY:
    bone("Chest", "", (0, 0, 2.4), NAPE, 0.3, 0.3, 0.1)
L = V(LOCAL, np.float32)
fangs = sum(h[0] == "fang" for h in sculpt.HARD)
rows = np.concatenate([(-0.25, 0, 0.3, 0.6, 0.85, 1.0) if len(h[1]) in (72, 84) else (-0.25, 0.25, 0.6, 0.85, 1.0) for h in sculpt.HARD if h[0] == "fang"])
wide = np.concatenate([np.full(6 if len(h[1]) in (72, 84) else 5, 14 if len(h[1]) in (84, 70) else 12) for h in sculpt.HARD if h[0] == "fang"])
save(sys.argv[1], ("red", "callus", "scar", "lips", "in", "gum", "tongue", "lids", "nose", "wart", "ear"), fine=hide, splits=1, legs=("L", "R"), H_fang_M_t=np.clip(np.repeat(rows, wide), 0, 1).astype(np.float32),
     H_eye_M_ex=L[:, 0], H_eye_M_ey=L[:, 1], H_eye_M_ez=L[:, 2], eyes=list(EYES), eye_at=V([e[0] for e in EYES.values()], np.float32), eye_look=V([e[1] for e in EYES.values()], np.float32), eye_size=np.full(2, EYE_R, np.float32), hinge_at=H(0, -0.06, -0.10).astype(np.float32))
