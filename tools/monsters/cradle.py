"""The Cradle (docs/design/party-line.md "The Cradle"): somebody has to bring the people to the door. A breast laid on its back and
left open, its ribs the bars, on six legs that walk in step so that whoever lies in it is carried level. By rules, no picture of a living thing.

  python3 tools/monsters/cradle.py <out.npz> [step]"""
import math
import random
import sys

import numpy as np

from sculpt import V, ball, begin, bend, bone, chain, cone, cut, digits, frame, lathe, limb, mark, nail, on_skin, save, sheet, step_of, tooth, tube, unit

R = random.Random(12)
begin((-0.98, -1.95, -0.03), (0.98, 1.42, 1.78), step_of(sys.argv))

# ---- the keel: a backbone, sagging a little under what it is made to carry ----
KEEL = bend([(0, 1.13, 0.74), (0, 0.88, 0.79), (0, 0.40, 0.74), (0, 0.0, 0.73), (0, -0.40, 0.75), (0, -0.78, 0.83), (0, -1.06, 0.96)], 8)
KR = np.interp(np.linspace(0, 1, len(KEEL)), (0, 0.14, 0.5, 0.88, 1), (0.018, 0.092, 0.115, 0.105, 0.080))
chain(KEEL, KR, 0.05, ((0, 0, 1), 0.72))
for i in range(1, len(KEEL) - 1, 2):                                                                # its knobs underneath, like a dog's back turned over
    p = on_skin(KEEL[i], (0, 0, -1), 0.26, -0.004)
    ball(p, (0.024, 0.036, 0.026), 0.016)
    for s in (-1, 1):
        chain([p + V((s * 0.016, 0, 0.004)), on_skin(KEEL[i], (s, 0, -0.75), 0.28, -0.004)], [0.012, 0.007], 0.014)

# ---- the ribs, up both sides and over, each ending in the last two bones of a finger ----
PAIRS = 9
RIBS = []
for i in range(PAIRS):
    y = 0.86 - 1.66 * i / (PAIRS - 1)
    k = KEEL[int(np.abs(KEEL[:, 1] - y).argmin())]
    w = 0.415 + 0.075 * math.sin(math.pi * (i + 0.6) / PAIRS)                                         # widest in the middle, for shoulders
    top = 1.40 + 0.09 * math.sin(math.pi * (i + 0.3) / PAIRS)
    for s in (-1, 1):
        q = lambda d: R.uniform(-d, d)
        lean = -0.10 + 0.03 * i / PAIRS
        pts = [k + V((s * 0.05, 0, -0.01)), k + V((s * w * 0.62, 0.0, 0.005 + q(0.01))), V((s * w * (0.99 + q(0.02)), y + lean * 0.3, k[2] + 0.17)), V((s * w * (1.05 + q(0.02)), y + lean * 0.7, k[2] + 0.385)),
               V((s * w * 0.90, y + lean + q(0.02), top - 0.10)), V((s * w * 0.55, y + lean * 1.3 + q(0.025), top + q(0.015))), V((s * (0.085 + 0.02 * (i % 2)), y + lean * 1.5 + s * 0.020 + q(0.02), top - 0.055 + 0.02 * ((i + (s > 0)) % 2)))]
        line = bend(pts, 7)
        rad = np.interp(np.linspace(0, 1, len(line)), (0, 0.25, 0.6, 0.84, 1), (0.036, 0.030, 0.024, 0.0185, 0.0135))
        chain(line, rad, 0.024, (unit(np.cross(line[20] - line[14], (0, 1, 0))), 0.80))
        RIBS.append((i, s, line, rad))
        for j in (29, 36):                                                                            # the two finger joints
            ball(line[j], (rad[j] * 1.24,) * 3, 0.010)
            mark("red", line[j] + V((0, 0, 0.012)), rad[j] * 1.25)
            ax, d = V((0, 1, 0)), unit(line[j + 1] - line[j - 1])
            o = unit(np.cross(ax, d) * -s)
            for g in (-0.007, 0, 0.007):
                cone(line[j] + d * g + o * rad[j] * 1.10 - ax * rad[j] * 0.8, line[j] + d * g + o * rad[j] * 1.10 + ax * rad[j] * 0.8, 0.0016, 0.0016, 0.003, op=cut)
        d = unit(line[-1] - line[-3])
        o = unit(np.cross((0, 1, 0), d) * -s)
        nail(line[-1] + d * rad[-1] * 0.6, d, o, rad[-1] * 1.05, 0.95, 1.5, f"Rib{'L' if s > 0 else 'R'}{i}c")
# Muscle and skin between the ribs, half way up: the side of the bed. Torn lower in places, where somebody held on.
for s in (-1, 1):
    side = [r for r in RIBS if r[1] == s]
    for a, b in zip(side[:-1], side[1:]):
        hi = 21 + int(2.5 * math.sin(a[0] * 2.3 + s))
        rows = [a[2][3:hi] * (1 - u) + b[2][3:hi] * u - V((s * 0.016 * math.sin(math.pi * u), 0, 0.012 * math.sin(math.pi * u))) for u in np.linspace(0, 1, 6)]
        rim = np.linspace(0, 1, 6)
        for u, row in zip(rim, rows):                                                                 # the edge sags between two ribs
            row[-4:, 2] -= 0.05 * math.sin(math.pi * u) * np.linspace(0.2, 1, 4)
        sheet(rows, 0.011, 0.014)
        chain([row[-1] for row in rows], 0.012, 0.010)
        for g in range(5, hi - 5, 2):                                                                  # its fibres run from rib to rib
            chain([rows[q][min(len(rows[q]) - 2, g + q // 2)] + V((s * 0.010, 0, 0)) for q in range(6)], 0.0046, 0.006)
        mark("fresh", rows[3][-2], 0.05)
# What it lies people on: a lining in fat soft rolls, deep in the middle, with a hollow worn at one end for a head.
for i in range(15):
    y = 0.84 - 0.112 * i
    k = KEEL[int(np.abs(KEEL[:, 1] - y).argmin())]
    roll = [V((x, y + 0.018 * math.sin(4 * x + i), k[2] + 0.085 + 0.42 * x * x + 0.010 * math.sin(9 * x + 2 * i))) for x in np.linspace(-0.35, 0.35, 13)]
    chain(roll, [0.054 + 0.007 * math.sin(j * 1.7 + i) for j in range(13)], 0.014)
    mark("bed", V((0, y, k[2] + 0.13)), 0.12)
    for x in (-0.24, -0.12, 0.12, 0.24):
        mark("bed", V((x, y, k[2] + 0.13 + 0.42 * x * x)), 0.10)
ball((0, -0.66, 0.985), (0.115, 0.125, 0.075), 0.03, op=cut)
mark("wet", (0, -0.66, 0.92), 0.12)
for i in range(9):
    mark("wet", (0.07 * math.sin(i * 2.1), 0.66 - 0.16 * i, 0.86), 0.09)

# ---- in front: shoulders for two long arms, and a lower jaw with no head over it. The bed is its tongue ----
for s in (-1, 1):
    chain(bend([(s * 0.10, -0.80, 0.86), (s * 0.24, -0.93, 0.95), (s * 0.335, -1.00, 1.045)], 6), np.linspace(0.095, 0.066, 13), 0.06, ((0, 0, 1), 0.85))
    cone((s * 0.10, -1.02, 0.94), (s * 0.31, -0.99, 1.10), 0.017, 0.017, 0.022)                       # collarbones
    for q in range(4):                                                                                  # sinew from the shoulder to the jaw
        cone((s * (0.30 - 0.03 * q), -0.93 - 0.02 * q, 1.09 - 0.045 * q), (s * 0.150, -1.10 + 0.03 * q, 1.04 - 0.02 * q), 0.009, 0.008, 0.014)
ARCH = bend([(-0.205, -0.80, 1.075), (-0.200, -0.96, 1.035), (-0.172, -1.12, 1.020), (-0.095, -1.235, 1.018), (0, -1.265, 1.016), (0.095, -1.235, 1.018), (0.172, -1.12, 1.020), (0.200, -0.96, 1.035), (0.205, -0.80, 1.075)], 6)
chain(ARCH - V((0, 0, 0.050)), 0.036, 0.03)                                                            # the bone of it
chain(ARCH - V((0, 0, 0.012)), 0.0225, 0.012)                                                          # gums
chain(bend([(-0.085, -1.235, 0.935), (0, -1.262, 0.915), (0.085, -1.235, 0.935)], 6), 0.034, 0.03)         # chin
for s in (-1, 1):                                                                                      # the hinge, with nothing on it
    chain([ARCH[0] * V((-s, 1, 1)), V((s * 0.222, -0.745, 1.17)), V((s * 0.226, -0.725, 1.245))], [0.034, 0.026, 0.021], 0.025)
    ball((s * 0.226, -0.722, 1.250), (0.030, 0.018, 0.018), 0.010)
    mark("fresh", (s * 0.226, -0.722, 1.255), 0.035)
ball((0, -1.00, 0.945), (0.185, 0.215, 0.075), 0.04)                                                   # the floor of it
for i in range(7):                                                                                      # skin gathers under the chin
    w = 0.16 + 0.012 * i
    chain([V((w * math.sin(a), -1.13 + 0.030 * i - 0.10 * math.cos(a), 0.905 - 0.016 * i - 0.02 * math.cos(a) + 0.004 * math.sin(5 * a + i))) for a in np.linspace(-1.2, 1.2, 11)], 0.0105, 0.013)
n = len(ARCH)
run = np.r_[0, np.cumsum(np.linalg.norm(np.diff(ARCH, axis=0), axis=1))]
along, i = 0.045, 0
while along < run[-1] - 0.045:
    c = V([np.interp(along, run, ARCH[:, k]) for k in range(3)])
    c2 = V([np.interp(along + 0.01, run, ARCH[:, k]) for k in range(3)])
    far = abs(along / run[-1] - 0.5) * 2                                                              # 0 in front, 1 at the back: cutters, a dog tooth, grinders
    wide = 0.0125 if far < 0.30 else 0.0135 if far < 0.42 else 0.0185
    long = R.uniform(0.92, 1.1) * (0.038 if far < 0.30 else 0.050 if far < 0.42 else 0.032)
    if R.random() > 0.09:                                                                              # some are gone
        tooth(c + V((0, 0, 0.004)), (R.uniform(-0.12, 0.12), R.uniform(-0.12, 0.12), 1), c2 - c, long, wide, 0.0095 if far < 0.42 else 0.0165, "tooth", "Jaw")
    mark("gum", c + V((0, 0, 0.012)), 0.034)
    along += wide * 2.10
TONGUE = bend([(0, -0.70, 0.905), (0.004, -0.90, 0.965), (-0.004, -1.06, 1.000), (0.004, -1.185, 1.012)], 7)
for t in (-1, 1):                                                                                       # it lies in the jaw in two halves, and goes back to be what one lies on
    chain(TONGUE + V((t * 0.052, 0, 0)), np.interp(np.linspace(0, 1, len(TONGUE)), (0, 0.6, 1), (0.078, 0.066, 0.040)), 0.022, ((0, 0, 1), 0.62))
for p in TONGUE[::3]:
    mark("bed", p, 0.12), mark("wet", p, 0.08)

for s, side in ((1, "ArmL"), (-1, "ArmR")):                                                             # the arms that lift people in
    pts = [V((s * 0.285, -1.02, 1.00)), V((s * 0.60, -1.12, 1.30)), V((s * 0.52, -1.52, 0.96)), V((s * 0.33, -1.60, 0.62))]
    limb(pts, (0.070, 0.050, 0.042, 0.030), 61 + s, lean=1.1)
    ends, mid = digits(side, pts[3], (-s * 0.18, -0.18, -0.96), (s * 0.45, -0.85, 0.05), [(-1.0, -0.20, 0.86), (-0.35, -0.07, 1.04), (0.35, 0.06, 1.0), (1.0, 0.22, 0.84)], 1.38, (0.28, 0.42, 0.34), 1.0, 70 + s, thumb=(1.1 * s, s * 0.8, 0.2), thick=0.0142)
    for i, part in enumerate(("Upper", "Mid", "Fore")):
        bone(f"{side}_{part}", f"{side}_{('Upper', 'Mid', 'Fore')[i - 1]}" if i else "Front", pts[i], pts[i + 1], (0.078, 0.056, 0.047)[i], (0.056, 0.047, 0.033)[i], (0.055, 0.038, 0.030)[i])
    bone(f"{side}_Hand", f"{side}_Fore", pts[3], mid, 0.038, 0.050, 0.020)

# ---- six legs out of one lot of people, walking in step ----
LEGS = {"Front": -0.66, "Mid": 0.04, "Back": 0.74}
for n, (where, y) in enumerate(LEGS.items()):
    for s, side in ((1, "L"), (-1, "R")):
        z = float(np.interp(-y, -KEEL[:, 1], KEEL[:, 2]))
        a = V((s * 0.20, y, z + 0.005))
        knee = V((s * 0.545, y - 0.225, 0.560))
        heel = V((s * 0.520, y + 0.040, 0.105))
        ball(a + V((s * 0.05, 0, 0.0)), (0.115, 0.105, 0.080), 0.05)                                    # the seat of the leg under the keel
        limb([a, knee, heel], (0.088, 0.056, 0.036), 81 + n * 2 + (s > 0), lean=1.24, knees=True)
        ball(knee + V((s * 0.012, -0.034, 0.012)), (0.036, 0.024, 0.040), 0.015)                          # kneecap
        calf = knee + (heel - knee) * 0.32 + V((0, 0.040, 0))
        ball(calf, (0.046, 0.046, 0.105), 0.03)
        cone(calf + V((0, 0.012, -0.08)), heel + V((0, 0.045, 0.02)), 0.018, 0.012, 0.015)                # down to the heel
        ball(heel + V((0, 0.036, -0.055)), (0.034, 0.040, 0.040), 0.020)
        for t in (-1, 1):
            ball(heel + V((t * 0.034, 0.004, 0.012)), (0.014, 0.017, 0.017), 0.012)                       # ankle bones
        ends, mid = digits(f"{where}{side}", heel + V((0, -0.005, -0.022)), (s * 0.10, -0.99, -0.36), (0, -0.30, 0.95), [(-s * 1.0, -s * 0.05, 1.08), (-s * 0.42, 0, 0.92), (0.0, 0.03 * s, 0.86), (s * 0.46, 0.06 * s, 0.78), (s * 0.95, 0.12 * s, 0.68)],
                           1.02, (-0.22, 0.10, 0.30), 0.8, 90 + n * 2 + (s > 0), parts=(0.030, 0.024, 0.022), knuckles=0.150, wide=0.042, thick=0.0148, soft=0.008)
        cone(heel + V((0, 0.02, -0.055)), mid + V((0, 0.02, -0.004)), 0.034, 0.030, 0.03, ((0, 0, 1), 0.62))   # the sole
        for i, part in enumerate(("Upper", "Fore")):
            bone(f"{where}{side}_{part}", f"{where}{side}_Upper" if i else {"Front": "Front", "Mid": "Body", "Back": "Hind"}[where], (a, knee)[i], (knee, heel)[i], (0.10, 0.062)[i], (0.062, 0.040)[i], (0.060, 0.036)[i])
        bone(f"{where}{side}_Hand", f"{where}{side}_Fore", heel, mid, 0.050, 0.042, 0.022)

# ---- the skeleton of the rest ----
at = lambda y: KEEL[int(np.abs(KEEL[:, 1] - y).argmin())]
bone("Body", "", at(0.40), at(-0.32), 0.13, 0.13, 0.10)
bone("Hind", "Body", at(0.40), at(1.10), 0.13, 0.09, 0.10)
bone("Front", "Body", at(-0.32), at(-1.06), 0.13, 0.12, 0.10)
bone("Jaw", "Front", V((0, -0.76, 1.10)), V((0, -1.24, 0.98)), 0.21, 0.10, 0.030)
for i, s, line, rad in RIBS:
    n = f"Rib{'L' if s > 0 else 'R'}{i}"
    y = line[0][1]
    bone(n + "a", "Hind" if y > 0.40 else "Front" if y < -0.32 else "Body", line[4], line[22], 0.040, 0.034, 0.045)
    bone(n + "b", n + "a", line[22], line[33], 0.026, 0.021, 0.022)
    bone(n + "c", n + "b", line[33], line[-1], 0.021, 0.0145, 0.011)

# ---- what the Party Line hung on it: telephone cord round the ribs, and the bells out of old telephones ----
def wound(rib, j0, turns, bone_, seed):
    """Cord wound round a rib, its end hanging."""
    i, s, line, rad = rib
    pts = []
    for q in range(turns * 9):
        j = j0 + q / 9 * 0.55
        k = int(j)
        c = line[k] * (1 - (j - k)) + line[k + 1] * (j - k)
        d = unit(line[k + 1] - line[k])
        x = V((0, 1, 0))
        o = np.cross(d, x)
        a = q / 9 * 2 * math.pi
        pts.append(c + (x * math.cos(a) + o * math.sin(a)) * (rad[k] * 0.92 + 0.004))
    end = pts[-1]
    pts += [end + V((s * 0.012 * t, 0.03 * math.sin(3 * t + seed), -0.05 * t)) for t in range(1, 5)]
    tube("cord", bend(pts, 2), 0.0046, 7, bone_)
    return pts[-1]


for n, (i, s, j0) in enumerate(((1, 1, 23), (3, -1, 24), (4, 1, 25), (6, 1, 22), (6, -1, 25), (7, -1, 23), (2, -1, 22), (7, 1, 25))):
    rib = next(r for r in RIBS if r[0] == i and r[1] == s)
    name = f"Rib{'L' if s > 0 else 'R'}{i}b"
    end = wound(rib, j0, 4, name, n)
    # A brass gong off a ringer, on the end of it, some with their clapper.
    big = 0.036 + 0.006 * (n % 3)
    bone(f"Bell{n}", name, end + V((0, 0, 0.02)), end + V((0, 0, -0.06)), 0.01, 0.01, 0.01)
    lathe("brass", end + V((0, 0, 0.004)), (0.12 * s, 0.1 * math.sin(n), -1), [(0.004, -0.004), (0.010, -0.002), (0.011, 0.004), (big * 0.55, 0.008), (big * 0.86, 0.018), (big, 0.034), (big * 1.05, 0.036), (big * 1.05, 0.039), (big * 0.95, 0.038), (big * 0.80, 0.021), (big * 0.5, 0.012), (0.002, 0.010)], 26, f"Bell{n}")
    lathe("brass", end + V((0, 0, -0.006)), (0.05, 0, -1), [(0.0022, 0), (0.0022, 0.030), (0.0065, 0.034), (0.0080, 0.041), (0.0065, 0.048), (0.001, 0.051)], 10, f"Bell{n}")
# Its passengers held with a strap of plaited cord, slack now, from rib to rib across the front.
for s, i, j in ((1, 5, 19), (-1, 3, 20)):
    rib = next(r for r in RIBS if r[0] == i and r[1] == s)
    base = rib[2][j] + V((-s * 0.028, 0, 0))
    drop = bend([base, base + V((-s * 0.06, 0.02, -0.10)), base + V((-s * 0.20, 0.05, -0.22)), V((s * 0.02, base[1] + 0.12, 0.905))], 8)
    for w in range(3):
        tube("cord", [p + V((0.006 * math.sin(k * 0.9 + w * 2.1), 0.010 * math.cos(k * 0.9 + w * 2.1), 0.004 * math.sin(2 * k))) for k, p in enumerate(drop)], 0.0052, 7, f"Rib{'L' if s > 0 else 'R'}{i}a" if w == 0 else f"Rib{'L' if s > 0 else 'R'}{i}a")

save(sys.argv[1], ("red", "bed", "wet", "fresh", "gum"), legs=("FrontL", "FrontR", "MidL", "MidR", "BackL", "BackR"))
