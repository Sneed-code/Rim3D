"""The mindleech (docs/design/dungeon-monsters.md), our own tentacle-faced thinker: a starved body that is only there to carry its head about, four
feelers where a face should be, and dress it takes trouble over. Body by rule here; its cloth is hung on it by drape.py.

  python3 tools/monsters/mindleech.py <thinker|elder|husk> <out.npz> [step] [--rough] [--apose]     (--apose: arms down beside it, for its skeleton)"""
import math
import random
import sys

import numpy as np
from scipy import ndimage

import sculpt
from sculpt import V, ball, begin, bend, bone, chain, cone, cut, frame, hard, limb, mark, on_skin, save, tube, unit

KINDS = {
    # feelers: how many, how long, how thick at the root; crown: how far its skull runs back
    "thinker": dict(feelers=4, long=0.44, thick=0.0215, crown=1.0, seed=4),
    "elder": dict(feelers=6, fan=36, long=0.62, thick=0.0230, crown=1.28, seed=6),
    "husk": dict(feelers=4, long=0.30, thick=0.0180, crown=0.86, seed=9),
}
NAME, OUT = sys.argv[1:3]
K = KINDS[NAME]
R = random.Random(K["seed"])
begin((-0.78, -0.72, -0.02), (0.78, 0.46, 2.16), float(sys.argv[3]) if len(sys.argv) > 3 and sys.argv[3][0] != "-" else 0.0046)
H = V((0, -0.015, 1.790))                                                 # the middle of its skull; it carries it forward, chin down
N0 = V((0, 0.062, 1.545))                                                 # the root of its neck


# ---- trunk: a ribcage, a hollow under it, hips that stand out ----
chain([(0, 0.055, 1.02), (0, 0.040, 1.14), (0, 0.035, 1.27), (0, 0.055, 1.43)], [0.092, 0.072, 0.100, 0.082], 0.05, ((0, 1, 0), 0.74))
ball((0, 0.045, 1.335), (0.142, 0.098, 0.165), 0.04)
for s in (-1, 1):
    ball((0.075 * s, 0.045, 1.005), (0.068, 0.070, 0.082), 0.04)
    chain(bend([(0.012 * s, -0.022, 1.472), (0.08 * s, -0.020, 1.490), (0.165 * s, 0.035, 1.482)], 5), 0.0125, 0.018)                                       # collar bones
    for i in range(8):
        z = 1.42 - 0.030 * i
        w = 0.125 + 0.020 * math.sin(i / 7 * math.pi)
        rib = bend([on_skin((0, 0.045, z + dz), V((s * math.sin(a), -math.cos(a), 0)), 0.24, -0.002) for a, dz in ((0.25, -0.030), (0.8, -0.014), (1.4, 0.004), (2.1, 0.026), (2.7, 0.040))], 4)
        chain(rib, 0.0068, 0.010)
    for a in (0.0,):
        cone((0.055 * s, 0.05, 1.47), (0.170 * s, 0.045, 1.462), 0.046, 0.040, 0.04)
for i in range(16):                                                       # its spine
    z = 1.00 + 0.036 * i
    ball(on_skin((0, 0.045, z), (0, 1, 0), 0.24, 0.0), (0.011, 0.011, 0.012), 0.012)

# ---- legs, seldom seen ----
for s, n in ((1, "L"), (-1, "R")):
    hip, knee, ankle = V((0.082 * s, 0.045, 0.985)), V((0.100 * s, 0.000, 0.530)), V((0.105 * s, 0.060, 0.095))
    limb([hip, knee, ankle], [0.070, 0.045, 0.030], 11 + s, 0.03, lean=1.0)
    bone(f"Leg{n}_Upper", "Hips", hip, knee, 0.075, 0.05, 0.03)
    bone(f"Leg{n}_Fore", f"Leg{n}_Upper", knee, ankle, 0.05, 0.03, 0.025)
    bone(f"Leg{n}_Hand", f"Leg{n}_Fore", ankle, ankle + V((0, -0.08, -0.07)), 0.03, 0.03, 0.02)
    sculpt.digits(f"Leg{n}", ankle + V((0, -0.01, -0.03)), V((0.06 * s, -0.95, -0.33)), V((0, -0.3, 1)), [(-0.8, -0.18, 0.62), (-0.1, 0.0, 0.66), (0.7, 0.16, 0.58)], 1.05, (0.05, 0.25, 0.25), 1.6, 31 + s, wide=0.026, knuckles=0.120, thick=0.0175)

# ---- arms: one raised, spread, the other turned up before it, holding nothing you can see ----
REST = "--apose" in sys.argv
ARMS = {"L": (V((0.182, 0.045, 1.452)), V((0.330, 0.085, 1.225)), V((0.455, -0.170, 1.395))), "R": (V((-0.182, 0.045, 1.452)), V((-0.300, 0.110, 1.200)), V((-0.255, -0.180, 1.115)))}
AIM = {"L": (V((0.32, -0.42, 0.85)), V((0.30, 0.85, 0.25))), "R": (V((0.10, -0.97, 0.10)), V((-0.35, 0.05, -0.93)))}
if REST:
    ARMS = {n: (V((0.182 * s, 0.045, 1.452)), V((0.365 * s, 0.065, 1.250)), V((0.535 * s, 0.000, 1.055))) for s, n in ((1, "L"), (-1, "R"))}
    AIM = {n: (V((0.66 * s, -0.20, -0.72)), V((0.70 * s, 0.10, 0.70))) for s, n in ((1, "L"), (-1, "R"))}
for s, n in ((1, "L"), (-1, "R")):
    sh, el, wr = ARMS[n]
    limb([sh, el, wr], [0.044, 0.034, 0.022], 21 + s, 0.026, lean=1.0)
    bone(f"Collar{n}", "Chest", V((0.03 * s, 0.03, 1.47)), sh, 0.05, 0.05, 0.03)
    bone(f"Arm{n}_Upper", f"Collar{n}", sh, el, 0.05, 0.036, 0.025)
    bone(f"Arm{n}_Fore", f"Arm{n}_Upper", el, wr, 0.036, 0.024, 0.02)
    bone(f"Arm{n}_Hand", f"Arm{n}_Fore", wr, wr + unit(AIM[n][0]) * 0.09, 0.030, 0.030, 0.015)
    curl = (0.10, 0.34, 0.26) if n == "L" else (0.42, 0.55, 0.38)
    sculpt.digits(f"Arm{n}", wr, AIM[n][0], AIM[n][1], [(-0.85, -0.34, 1.22), (0.0, -0.02, 1.42), (0.85, 0.30, 1.24)], 1.08, curl if not REST else (0.12, 0.22, 0.2), 2.1, 41 + s, parts=(0.086, 0.062, 0.044), wide=0.031, knuckles=0.092, thick=0.0125, thumb=(-s if n == "L" else s, 0.95, 0.35))

# ---- neck: cords, and a windpipe that shows ----
JAW = H + V((0, -0.035, -0.095))
chain(bend([N0 - V((0, 0, 0.03)), N0 + V((0, 0.005, 0.09)), H + V((0, 0.045, -0.06))], 5), 0.050, 0.035)
for s in (-1, 1):
    chain(bend([H + V((0.062 * s, 0.045, -0.045)), V((0.052 * s, 0.010, 1.590)), V((0.018 * s, -0.018, 1.482))], 5), 0.0125, 0.016)
    chain(bend([H + V((0.030 * s, 0.085, -0.04)), V((0.050 * s, 0.100, 1.60)), V((0.120 * s, 0.070, 1.505))], 5), 0.019, 0.030)
chain([JAW + V((0, 0.03, -0.01)), V((0, -0.004, 1.60)), V((0, -0.012, 1.49))], 0.0165, 0.018)

# ---- head: a small face under a great brain ----
c = K["crown"]
ball(H + V((0, 0.010, 0.030)), (0.086, 0.106, 0.098), 0.02)
ball(H + V((0, 0.060 * c, 0.070 * c)), (0.094 * (0.6 + 0.4 * c), 0.108 * c, 0.090 * c), 0.055)
ball(H + V((0, 0.130 * c, 0.125 * c)), (0.080 * c, 0.092 * c, 0.088 * c), 0.060)
ball(H + V((0, 0.205 * c, 0.165 * c)), (0.052 * c, 0.070 * c, 0.062 * c), 0.055)     # it runs up and back, long as a gourd
ball(H + V((0, -0.055, -0.045)), (0.060, 0.052, 0.064), 0.035)
for s in (-1, 1):
    ball(H + V((0.044 * s, 0.085 * c, 0.105 * c)), (0.048, 0.105 * c, 0.072), 0.030)                     # the two halves of it press up under the skin
    ball(H + V((0.088 * s, 0.075 * c, 0.035)), (0.026, 0.075 * c, 0.050), 0.030)
    chain(bend([H + V((0.012 * s, -0.112, 0.018)), H + V((0.045 * s, -0.108, 0.041)), H + V((0.082 * s, -0.065, 0.034)), H + V((0.098 * s, 0.000, 0.012))], 5), 0.0095, 0.022)     # brow
    chain(bend([H + V((0.022 * s, -0.102, -0.022)), H + V((0.056 * s, -0.088, -0.030)), H + V((0.080 * s, -0.045, -0.020))], 5), 0.0080, 0.020)              # cheekbone
    ball(H + V((0.068 * s, -0.045, -0.062)), (0.018, 0.024, 0.030), 0.018, op=cut)                                                       # hollow cheeks
    for q in range(3):                                                    # gill slits down the side of the neck
        a = H + V((0.066 * s, 0.045 + 0.015 * q, -0.055 - 0.010 * q))
        chain(bend([on_skin(a + V((-0.05 * s, 0, -0.004 * j)), V((s, -0.1, 0)), 0.11, 0.001) + V((0, 0.012 * math.sin(j * 1.0), -0.016 * j)) for j in range(4)], 3), 0.0026, 0.004, op=cut)
        mark("wet", a, 0.014)
for y in np.linspace(-0.05, 0.22 * c, 18):                                 # the furrow over its crown, never straight
    p = on_skin(H + V((0.004 * math.sin(y * 70), y, 0.02)), (0, 0.25, 1), 0.34, 0.002)
    ball(p, (0.0055, 0.012, 0.007), 0.012, op=cut)
LOCAL, EYES = [], []
for s in (-1, 1):
    r = 0.0205
    e = H + V((0.041 * s, -0.087, 0.002))
    ball(H + V((0.069 * s, -0.056, 0.002)), (0.022, 0.034, 0.027), 0.016)                                                                # the temple: the outer corner of the eye lies in it
    way = unit(V((0.24 * s, -1, -0.06)))
    ball(e + way * 0.008, (0.023, 0.018, 0.0155), 0.010, frame(way, (0, 0, 1))[:, [0, 2, 1]], op=cut)
    ball(e, (r * 1.16,) * 3, 0.004)
    for g in np.linspace(0, 2 * math.pi, 25):
        q = e + frame(way, (0.10 * s, 0, 1)) @ V((math.cos(g) * r * 1.08, math.sin(g) * r * (0.60 if math.sin(g) > 0 else 0.66), r * (0.70 + 0.12 * abs(math.sin(g)))))
        ball(q, (0.0042,) * 3, 0.004)
        mark("lids", q, 0.0068)
    ball(e + V((0.027 * s, 0.010, -0.001)), (0.013, 0.021, 0.019), 0.009)                                                               # flesh behind the outer corner, or the lid stands free there
    ball(e + V((0.012 * s, 0.004, 0.021)), (0.020, 0.018, 0.008), 0.007)
    ball(e, (r * 1.03,) * 3, 0.0012, op=cut)
    EYES.append((e, way, r))
    T_, pts, n, m = frame(way, (0, 0, 1)), [], 40, 28
    for j in range(m):
        a = math.pi * (j / (m - 1)) ** 1.25 if j else 0.0
        for k in range(n):
            g = 2 * math.pi * k / n
            q = V((math.sin(a) * math.cos(g), math.sin(a) * math.sin(g), math.cos(a)))
            LOCAL.append(q)
            pts.append(e + T_ @ q * r * (1 + 0.07 * max(0.0, 1 - (a / 0.70) ** 2) ** 0.9))
    hard("eye", pts, [(j * n + k, j * n + (k + 1) % n, j * n + n + (k + 1) % n, j * n + n + k) for j in range(m - 1) for k in range(n)], "Eye" + ("L" if s > 0 else "R"))
    bone("Eye" + ("L" if s > 0 else "R"), "Head", e, e + way * 0.01, 0.004, 0.004, 0.002)
    ball(H + V((0.010 * s, -0.106, -0.018)), (0.0030, 0.010, 0.0085), 0.004, op=cut)                                    # breathes through slits

# ---- feelers ----
M0 = H + V((0, -0.078, -0.068))
ball(M0 + V((0, 0.010, 0.0)), (0.040, 0.034, 0.036), 0.020)
ball(M0 + V((0, -0.012, -0.030)), (0.020, 0.034, 0.022), 0.008, op=cut)
mark("mouth", M0 + V((0, 0.0, -0.024)), 0.032)
count, FEEL, FAN = K["feelers"], [], K.get("fan", 0)
for i in range(count):
    q = (i + 0.5) / count * 2 - 1                                         # across its face
    outer = abs(q)
    s = math.copysign(1, q)
    long = K["long"] * (1.0 if outer < 0.6 else 0.86) * R.uniform(0.95, 1.06)
    root = M0 + V((0.040 * q * (1.15 if count > 4 else 1.35), -0.020 + 0.022 * outer, 0.006 - 0.004 * outer))
    sway, curl = R.uniform(-0.03, 0.03), R.choice((-1, 1))
    if REST:                                                              # hanging apart: feelers that touch as they are made grow together
        sway, curl = 0.045 * q, s
        root = root + V((0.006 * q, 0, 0))
    line = bend([root + V((0, 0.018, 0.012)), root, root + V((0.018 * q, -0.040, -0.075)) * (long / 0.44), root + V((0.055 * q + sway, -0.048 + 0.02 * outer, -0.190)) * (long / 0.44),
                 root + V((0.095 * q - sway, -0.062, -0.300)) * (long / 0.44), root + V((0.110 * q + 0.018 * curl, -0.100, -0.375)) * (long / 0.44), root + V((0.100 * q + 0.048 * curl, -0.128, -0.350)) * (long / 0.44), root + V((0.095 * q + 0.040 * curl, -0.120, -0.318)) * (long / 0.44)], 7)
    t = np.linspace(0, 1, len(line))
    rad = K["thick"] * np.interp(t, (0, 0.12, 0.35, 0.7, 1), (1.0, 1.10, 0.80, 0.46, 0.16)) * (1 if outer < 0.6 else 0.86)
    rad = np.maximum(rad, 0.0066)                                         # thinner than the grid it is made on, a tip breaks off and floats
    if REST and FAN:                                                      # six of them only stay six if they stand apart; "fan" in rigs.json folds them again
        k, w = int(0.05 * (len(line) - 1)), math.radians(FAN * q)
        o = line[k + 1:] - line[k]
        line[k + 1:] = line[k] + np.stack([o[:, 0] * math.cos(w) - o[:, 2] * math.sin(w), o[:, 1], o[:, 0] * math.sin(w) + o[:, 2] * math.cos(w)], 1)
    s_, p_ = sculpt.near(line.min(0) - 0.03, line.max(0) + 0.03, 0.05)
    d = np.full(p_.shape[:3], 9.0)
    for a, b, ra, rb in zip(line[:-1], line[1:], rad[:-1], rad[1:]):
        ab = b - a
        u = np.clip(((p_ - a) @ ab) / (ab @ ab), 0, 1)
        d = np.minimum(d, np.linalg.norm(p_ - a - u[..., None] * ab, axis=-1) - (ra + (rb - ra) * u))
    sculpt.F[s_] = np.where(t.max() > 0, sculpt.smin(sculpt.F[s_], d.astype(np.float32), 0.010), 0)
    FEEL.append((line, rad))
    for a, r in zip(line, rad):
        mark("feeler", a, r * 1.25)
    J = [line[int(k * (len(line) - 1))] for k in np.linspace(0.05, 1, 8)]
    for k in range(7):
        bone(f"Feeler{i + 1}_{k + 1}", f"Feeler{i + 1}_{k}" if k else "Head", J[k], J[k + 1], float(np.interp(k / 7, t, rad)), float(np.interp((k + 1) / 7, t, rad)), 0.010)

bone("Hips", "", (0, 0.05, 0.96), (0, 0.045, 1.08), 0.13, 0.10, 0.05)
bone("Belly", "Hips", (0, 0.045, 1.08), (0, 0.040, 1.25), 0.09, 0.11, 0.05)
bone("Chest", "Belly", (0, 0.040, 1.25), (0, 0.055, 1.47), 0.14, 0.12, 0.05)
bone("Neck", "Chest", N0 - V((0, 0, 0.03)), H + V((0, 0.045, -0.06)), 0.055, 0.050, 0.025)
bone("Head", "Neck", H + V((0, 0.045, -0.06)), H + V((0, 0.08, 0.12)), 0.10, 0.11, 0.03)


def fine(P, N, M):
    def noise(size, seed, octaves=3, squash=(1, 1, 1)):
        out, amp, tot, s = np.zeros(len(P)), 1.0, 0.0, size
        for o in range(octaves):
            g = np.random.RandomState(seed + o).uniform(-1, 1, (40, 40, 40)).astype(np.float32)
            out += amp * ndimage.map_coordinates(g, ((P * squash) / s + 100).T, order=1 if octaves > 1 else 3, mode="grid-wrap")
            tot, amp, s = tot + amp, amp * 0.55, s * 0.5
        return out / tot
    st = lambda x, a, b: np.clip((x - a) / (b - a), 0, 1)
    head = st(P[:, 2], H[2] - 0.10, H[2] - 0.03)
    feel = np.clip(M["feeler"] * 1.5, 0, 1) * (P[:, 2] < H[2] - 0.055)
    crown = head * st(P[:, 2] + 0.6 * P[:, 1], H[2] + 0.01, H[2] + 0.09)
    ridge = lambda x: 1 - np.abs(((x % 1) * 2 - 1)) ** 1.6
    # the brain's own folds show through the crown, wandering, never a pattern
    warp = noise(0.055, 3) * 0.040
    fold = 1 - np.abs(noise(0.030, 7, 1, (1, 0.62, 1)) + warp) / 0.16
    out = crown * np.clip(fold, -0.6, 1) * -0.0048
    lines = ridge((np.abs(P[:, 0]) * 0.18 + P[:, 2] + 0.45 * P[:, 1] + warp * 0.55 + 0.007 * noise(0.022, 51, 2)) / 0.0115)      # its brow, creased by one long thought
    out += head * (1 - crown) * (1 - feel) * (lines - 0.6) * 0.0022 * (0.35 + 0.65 * st(noise(0.045, 61, 2), -0.25, 0.25))
    vein = np.clip(1 - np.abs(noise(0.060, 14, 2)) / 0.05, 0, 1) * (1 - feel)
    out += vein * 0.0011 * (0.4 + 0.6 * head)
    along = np.zeros(len(P))
    best = np.full(len(P), 9.0)
    from scipy.spatial import cKDTree
    under = np.zeros(len(P))
    for line, rad in FEEL:
        d, i = cKDTree(line).query(P)
        ok = d < best
        seg = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))]
        tan = np.gradient(line, axis=0)
        tan /= np.linalg.norm(tan, axis=1, keepdims=True)
        along[ok] = (seg[i] + ((P - line[i]) * tan[i]).sum(1))[ok]
        under[ok] = ((P - line[i])[:, 1] / np.maximum(rad[i], 1e-3))[ok]
        best[ok] = d[ok]
    out += feel * (ridge((along + 0.004 * noise(0.02, 21)) / 0.0085) - 0.6) * 0.0011
    suck = feel * st(under, 0.35, 0.7)                                    # suckers on the side that touches
    out += suck * (np.cos(along / 0.0125 * 2 * math.pi) * 0.0016)
    wart = np.clip(noise(0.012, 31, 1) - 0.52, 0, 1) * (1 - feel)
    out += wart * 0.0040 * (0.3 + 0.7 * head)
    out += 0.0008 * noise(0.010, 41)
    out[np.clip(M["lids"], 0, 1) > 0.5] *= 0.25
    return out, {"head": head, "feel": feel, "crown": crown, "vein": vein, "under": suck, "wart": wart, "crease": crown * np.clip(fold, 0, 1)}


L = V(LOCAL, np.float32)
save(OUT, ("feeler", "lids", "mouth", "wet", "red"), fine=fine, splits=0 if "--rough" in sys.argv else 1, eyes=[], H_eye_M_ex=L[:, 0], H_eye_M_ey=L[:, 1], H_eye_M_ez=L[:, 2],
     arms=V([[*ARMS["L"]], [*ARMS["R"]]], np.float32), legs=["LegL", "LegR"])
