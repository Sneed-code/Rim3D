"""The Porch Light (docs/design/porch-light.md): a warm lamp among the trees, at the height a lamp hangs over a door. Two wading
legs, a neck like a shepherd's crook, and at the end of it a lantern of skin on six jaws. By rules, no picture of a living thing.

  python3 tools/monsters/porch_light.py <out.npz> [step]"""
import math
import random
import sys

import numpy as np

from sculpt import V, ball, begin, bend, bone, chain, cone, cut, digits, frame, limb, mark, on_skin, save, sheet, step_of, tooth, tube, turned, unit

R = random.Random(4)
begin((-0.80, -1.62, -0.03), (0.80, 0.78, 4.12), step_of(sys.argv))

# ---- the trunk: narrow, hunched, hung between its hips like a coat on a peg ----
SPINE = bend([(0, 0.36, 2.46), (0, 0.27, 2.66), (0, 0.10, 2.90), (0, -0.02, 3.14), (0, -0.10, 3.36)], 8)
GIRTH = np.interp(np.linspace(0, 1, len(SPINE)), (0, 0.18, 0.40, 0.68, 0.88, 1), (0.085, 0.112, 0.092, 0.165, 0.150, 0.095))
chain(SPINE, GIRTH, 0.05)
for s in (-1, 1):
    ball((s * 0.110, 0.31, 2.51), (0.066, 0.090, 0.080), 0.05)                                       # hips
    chain(bend([(s * 0.03, 0.44, 2.60), (s * 0.125, 0.36, 2.60), (s * 0.165, 0.22, 2.55)], 5), 0.017, 0.02)      # their crest under the skin
    ball((s * 0.165, -0.06, 3.27), (0.070, 0.085, 0.065), 0.05)                                      # shoulders
    ball((s * 0.105, 0.115, 3.20), (0.070, 0.020, 0.125), 0.025, frame((s * 0.35, 1.0, 0.45), (0, 0, 1)))        # blades that stick out
    cone((s * 0.02, -0.22, 3.30), (s * 0.17, -0.12, 3.33), 0.013, 0.013, 0.016)                       # collarbones
for i in range(12, 27, 2):                                                                           # ribs, each side its own
    for s in (-1, 1):
        c, r = SPINE[i], GIRTH[i]
        arc = [on_skin(c + V((0, 0.02 - 0.03 * a, 0.03 - 0.055 * a)), (s * math.sin(a), math.cos(a), 0), r * 1.8, -0.004) for a in np.linspace(0.25, 2.55, 13)]
        chain(arc, [0.0125 + 0.0022 * math.sin(j + i) for j in range(13)], 0.010)
for i in range(2, len(SPINE) - 1, 2):                                                                 # the backbone, every knob of it
    top = on_skin(SPINE[i], (0, 1, 0.25), GIRTH[i] * 1.9, -0.004)
    ball(top, (0.017, 0.022, 0.021), 0.013)
    for s in (-1, 1):
        chain([top + V((s * 0.010, -0.004, 0)), on_skin(SPINE[i], (s * 0.5, 1, 0.1), GIRTH[i] * 1.9, -0.004)], [0.009, 0.005], 0.012)
for i in range(7):                                                                                    # the belly hangs in empty folds
    c = V((0, 0.13 + 0.022 * i, 2.79 - 0.040 * i))
    w = 0.090 + 0.004 * i
    chain([c + V((math.sin(a) * w, -math.cos(a) * w * 1.05, 0.014 * math.cos(2 * a + i))) for a in np.linspace(-1.35, 1.35, 13)], [0.0085 + 0.003 * math.sin(j * 1.9 + i * 2) for j in range(13)], 0.012)
# Its breastbone, worn to a hard plate: this is what it knocks on.
PLATE = V((0, -0.205, 3.10))
ball(PLATE, (0.050, 0.026, 0.115), 0.018)
ball(PLATE + V((0.004, -0.030, 0.010)), (0.028, 0.012, 0.036), 0.012, op=cut)
mark("callus", PLATE + V((0, -0.03, 0)), 0.075)

# ---- the neck, up, over and down ----
NECK = bend([(0, -0.10, 3.36), (0.01, -0.13, 3.56), (0.0, -0.27, 3.78), (-0.01, -0.54, 3.90), (0.0, -0.84, 3.86), (0.01, -1.03, 3.66), (0.0, -1.09, 3.42)], 8)
NR = np.interp(np.linspace(0, 1, len(NECK)), (0, 0.12, 0.5, 0.86, 1), (0.105, 0.068, 0.050, 0.046, 0.060))
chain(NECK, NR, 0.035)
WAY = np.gradient(NECK, axis=0)
WAY /= np.linalg.norm(WAY, axis=1, keepdims=True)
for i in range(3, len(NECK) - 1, 2):                                                                  # neck bones along the outside of the crook
    out = unit(np.cross(WAY[i], (1, 0, 0)))
    out = -out if out @ (NECK[i] - V((0, -0.55, 3.45))) < 0 else out
    p = on_skin(NECK[i], out, NR[i] * 1.8, -0.003)
    ball(p, (0.012, 0.016, 0.016), 0.012)
    for s in (-1, 1):                                                                                 # cords down both sides
        q = NECK[i] + V((s * NR[i] * 0.80, 0, 0)) - out * NR[i] * 0.45
        q2 = NECK[max(0, i - 2)] + V((s * NR[max(0, i - 2)] * 0.80, 0, 0)) - out * NR[max(0, i - 2)] * 0.45
        cone(q2, q, 0.0105, 0.0105, 0.012)
for i in range(4, len(NECK) - 4, 1):                                                                  # windpipe rings on the inside of it
    inn = -unit(np.cross(WAY[i], (1, 0, 0)))
    inn = -inn if inn @ (NECK[i] - V((0, -0.55, 3.45))) > 0 else inn
    c = on_skin(NECK[i], inn, NR[i] * 1.6, -0.005)
    cone(c - V((0.017, 0, 0)), c + V((0.017, 0, 0)), 0.0070, 0.0070, 0.007)

# ---- the lantern: a cap of skull, six jaws that close to a cage, and skin like oiled paper between them ----
HEAD = V((0.0, -1.10, 3.36))
ball(HEAD + V((0, 0, -0.005)), (0.108, 0.108, 0.072), 0.035)
ball(HEAD + V((0, 0, -0.050)), (0.130, 0.130, 0.030), 0.020)                                           # its brim, like a lamp's hood
N = 6
PROFILE = [(0.112, -0.055), (0.158, -0.130), (0.186, -0.230), (0.188, -0.330), (0.160, -0.440), (0.112, -0.535), (0.055, -0.605)]
CAGE = []
for j in range(N):
    a = 2 * math.pi * (j + 0.5) / N
    o = V((math.cos(a), math.sin(a), 0))
    t = V((-o[1], o[0], 0))
    line = bend([HEAD + o * r * (1 + 0.03 * math.sin(3 * j + k)) + V((0, 0, z)) + t * 0.006 * math.sin(2 * j + 1.3 * k) for k, (r, z) in enumerate(PROFILE)], 5)
    CAGE.append((o, t, line))
for j, (o, t, line) in enumerate(CAGE):                                                               # the panes, sucked in a little between the bones
    o2, t2, line2 = CAGE[(j + 1) % N]
    rows = []
    for u in np.linspace(0, 1, 7):
        mid = (o + o2) / np.linalg.norm(o + o2)
        belly = math.sin(math.pi * u)
        row = line * (1 - u) + line2 * u
        out = row - V((HEAD[0], HEAD[1], 0)) * V((1, 1, 0))
        flat = np.linalg.norm(row[:, :2] - HEAD[:2], axis=1, keepdims=True)
        way = (row - HEAD) * V((1, 1, 0)) / np.maximum(flat, 1e-6)
        long = np.linalg.norm(line[:, :2] - HEAD[:2], axis=1, keepdims=True)
        rows.append(row + way * ((long - flat) * 0.30 - 0.0035 * belly * np.sin(np.linspace(0, 7, len(line)) + j)[:, None]))
    sheet(rows, 0.0085, 0.008)
    for k in range(2, len(line) - 4, 3):
        mark("pane", rows[3][k], 0.052 if k > 3 else 0.040)
        mark("pane", rows[2][k], 0.036), mark("pane", rows[4][k], 0.036)
    for q in range(3):                                                                                # veins in the panes
        k0 = 3 + q * 8 + (j % 3) * 2
        way = [rows[int(round(u * 6))][min(len(line) - 5, k0 + int(4 * u + 2 * math.sin(3 * u + j)))] for u in np.linspace(0.0, 0.84, 7)]
        chain(bend(way, 3), 0.0042, 0.004)
for j, (o, t, line) in enumerate(CAGE):
    chain(line, np.interp(np.linspace(0, 1, len(line)), (0, 0.3, 0.75, 1), (0.026, 0.0185, 0.0150, 0.0135)), 0.012, (t, 0.72))
    k = 13
    ball(line[k] + o * 0.004, (0.022, 0.022, 0.025), 0.012)                                            # the joint half way down each
    mark("red", line[k] + o * 0.018, 0.030)
    for k in range(3, len(line) - 2):                                                                  # a low crest of spurs along the outside
        if k % 3 == 0:
            ball(line[k] + o * 0.015, (0.006, 0.006, 0.013), 0.006)
    mark("lip", line[-1], 0.045), mark("lip", line[-6], 0.022)
    d = unit(line[-1] - line[-3])
    tooth(line[-1] - d * 0.004, unit(d - o * 0.25), t, 0.082, 0.0105, 0.0125, "claw", f"Jaw{j}b", -0.30)  # and ends in a hook that shuts on the others
    for k in range(6, len(line) - 1, 2):                                                               # backward teeth inside: what goes in stays
        for s in (-1, 1):
            tooth(line[k] - o * 0.012 + t * s * 0.007, unit(-o + V((0, 0, 0.75)) + t * s * 0.3), t, R.uniform(0.022, 0.036), 0.0040, 0.0040, "tooth", f"Jaw{j}{'a' if k < 14 else 'b'}", 0.25, 7)
# What burns in it: a wet bulb on a stalk.
BULB = HEAD + V((0, 0, -0.285))
chain([HEAD + V((0, 0, -0.03)), HEAD + V((0.012, 0.006, -0.13)), BULB], [0.036, 0.018, 0.024], 0.02)
ball(BULB, (0.066, 0.066, 0.082), 0.02)
for q in range(9):
    a = q * 2.4
    ball(BULB + V((math.cos(a) * 0.052, math.sin(a) * 0.052, 0.012 * (q - 4.5))), 0.021, 0.012)
mark("bulb", BULB, 0.100), mark("bulb", BULB + V((0, 0, 0.05)), 0.07)
for z in np.arange(-0.08, -0.60, -0.05):
    mark("throat", HEAD + V((0, 0, z)), 0.115 * math.sin(math.pi * min(1, (-z + 0.05) / 0.62)) + 0.012)

# ---- the legs of something that stands in water and waits, on feet that are nearly ours ----
LEG = [(0.150, 0.27, 2.50), (0.285, -0.20, 1.98), (0.315, 0.34, 1.04), (0.290, 0.02, 0.262)]
for s, side in ((1, "L"), (-1, "R")):
    pts = [V((s * x, y, z)) for x, y, z in LEG]
    limb(pts, (0.092, 0.060, 0.044, 0.034), 11 + s, lean=1.12)
    ball(pts[0] + (pts[1] - pts[0]) * 0.30, (0.078, 0.095, 0.15), 0.05, frame(pts[1] - pts[0], (0, 0, 1))[:, [0, 1, 2]])      # the thigh
    cone(pts[2] + V((0, 0.022, 0.02)), pts[3] + V((0, 0.034, 0.02)), 0.012, 0.015, 0.012)              # the long tendon to the heel
    palm = unit((s * 0.02, -0.62, -0.60))
    ends, mid = digits(f"{side}", pts[3], palm, (0, -0.70, 0.72), [(-1.0, -0.62, 0.92), (-0.5, -0.30, 1.12), (0.0, 0.0, 1.18), (0.5, 0.30, 1.12), (1.0, 0.62, 0.92)], 1.62, (-0.30, 0.34, 0.26), 1.9, 20 + s,
                       knuckles=0.080, wide=0.040, thick=0.0125, web=0.55, soft=0.008)
    # A heel spur behind, to stand on.
    tooth(pts[3] + V((0, 0.045, -0.010)), (0, 0.55, -0.85), (1, 0, 0), 0.185, 0.016, 0.017, "claw", f"{side}_Hand", 0.18)
    hands = [pts[0], pts[1], pts[2], pts[3]]
    for i, part in enumerate(("Upper", "Mid", "Fore")):
        bone(f"{side}_{part}", f"{side}_{('Upper', 'Mid', 'Fore')[i - 1]}" if i else "Body", hands[i], hands[i + 1], (0.100, 0.066, 0.048)[i], (0.064, 0.050, 0.036)[i], (0.060, 0.040, 0.034)[i])
    bone(f"{side}_Hand", f"{side}_Fore", pts[3], mid, 0.044, 0.062, 0.022)
    mark("red", pts[2] + V((0, 0.05, 0)), 0.07)

# ---- two arms it has no other use for, folded on its chest, knuckles ready ----
for s, side in ((1, "ArmL"), (-1, "ArmR")):
    a = V((s * 0.185, -0.07, 3.26))
    b = a + V((s * 0.165, 0.05, -0.36))
    c = V((s * 0.075, -0.40, 2.90 + 0.10 * (s > 0)))
    limb([a, b, c], (0.044, 0.030, 0.021), 31 + s, 0.026)
    f = unit((-s * 0.55, -0.10, 0.85))
    ends, mid = digits(side, c, f, (s * 0.15, -1.0, 0.1), [(-1.0, -0.20, 0.90), (-0.35, -0.06, 1.05), (0.35, 0.06, 1.03), (1.0, 0.20, 0.84)], 1.10, (0.75, 0.85, 0.45), 1.5, 40 + s, thumb=(-1.15 if s > 0 else 1.15, -0.75 if s > 0 else 0.75, 0.15), wide=0.040, thick=0.0125, parts=(0.092, 0.062, 0.046))
    bone(f"{side}_Upper", "Chest2", a, b, 0.048, 0.034, 0.035)
    bone(f"{side}_Fore", f"{side}_Upper", b, c, 0.034, 0.024, 0.026)
    bone(f"{side}_Hand", f"{side}_Fore", c, mid, 0.030, 0.036, 0.016)
    mark("callus", mid + V((0, -0.01, 0.01)), 0.045)

# ---- the skeleton of the rest ----
at = lambda line, t: line[int(round(t * (len(line) - 1)))]
bone("Body", "", at(SPINE, 0.12), at(SPINE, 0.40), 0.11, 0.10, 0.08)
bone("Chest1", "Body", at(SPINE, 0.40), at(SPINE, 0.70), 0.10, 0.165, 0.08)
bone("Chest2", "Chest1", at(SPINE, 0.70), at(SPINE, 1.0), 0.165, 0.10, 0.07)
CUTS = np.linspace(0, 1, 7)
for i in range(6):
    bone(f"Neck{i + 1}", f"Neck{i}" if i else "Chest2", at(NECK, CUTS[i]), at(NECK, CUTS[i + 1]), float(np.interp(CUTS[i], (0, 0.12, 0.5, 1), (0.105, 0.07, 0.05, 0.055))), float(np.interp(CUTS[i + 1], (0, 0.12, 0.5, 1), (0.105, 0.07, 0.05, 0.055))), 0.045)
bone("Head", "Neck6", HEAD + V((0, 0, 0.055)), HEAD + V((0, 0, -0.045)), 0.10, 0.12, 0.018)
for j, (o, t, line) in enumerate(CAGE):
    bone(f"Jaw{j}a", "Head", line[1], line[13], 0.024, 0.019, 0.055)
    bone(f"Jaw{j}b", f"Jaw{j}a", line[13], line[-1], 0.019, 0.014, 0.050)
bone("Bulb", "Head", HEAD + V((0, 0, -0.07)), BULB, 0.022, 0.078, 0.012)

# ---- what has grown on it while it stood: beard moss, by the handful, where rain runs off ----
def moss(c, way, n, long, spread, bone_):
    for _ in range(n):
        p = on_skin(V(c) + V([R.gauss(0, spread) for _ in range(3)]), unit(V(way) + V([R.gauss(0, 0.35) for _ in range(3)])), 0.26, -0.003, True)
        if p is None:
            continue
        l = long * R.uniform(0.35, 1.0)
        sway = V((R.gauss(0, 0.10), R.gauss(0, 0.10), 0))
        first = unit(V(way) * 0.6 + V((R.gauss(0, 0.4), R.gauss(0, 0.4), 0.1)))
        line = [p + first * 0.022 * min(1, t * 4) + V((0, 0, -1)) * l * t ** 1.15 + sway * l * t * t + V((math.sin(7 * t + _), math.cos(6 * t + 2 * _), 0)) * 0.006 for t in np.linspace(0, 1, 7)]
        tube("moss", line, R.uniform(0.0011, 0.0024), 4, bone_, 0.35)


for i in range(4, 44, 2):
    part = next(k for k in range(6) if i / (len(NECK) - 1) <= CUTS[k + 1] + 1e-9)
    moss(NECK[i], (R.choice((-1, 1)) * 0.8, 0, 0.3), 9 if i < 34 else 4, 0.34 if i < 34 else 0.13, 0.012, f"Neck{part + 1}")
for s in (-1, 1):
    moss((s * 0.17, -0.04, 3.27), (s, 0.2, 0.6), 34, 0.42, 0.035, "Chest2")
    moss((s * 0.05, 0.02, 3.20), (s * 0.3, 1, 0.3), 26, 0.36, 0.05, "Chest2")
    moss((s * 0.285, -0.18, 1.99), (s * 0.4, -1, 0.3), 18, 0.24, 0.022, f"{'L' if s > 0 else 'R'}_Mid")
    moss((s * 0.315, 0.34, 1.04), (s * 0.3, 1, 0.3), 14, 0.20, 0.018, f"{'L' if s > 0 else 'R'}_Fore")
    moss((s * 0.13, 0.32, 2.48), (s, 0.6, 0.2), 20, 0.36, 0.035, "Body")
for i in range(18):                                                                                   # caps of bracket fungus on its back
    p = SPINE[R.randrange(8, 30)]
    a = R.uniform(-1.0, 1.0)
    way = unit((math.sin(a), math.cos(a), 0.15))
    q = on_skin(p, way, 0.32, -0.004)
    r = R.uniform(0.018, 0.042)
    ball(q + way * r * 0.45, (r, r, r * 0.28), 0.006, frame(way, (0, 0, 1))[:, [0, 2, 1]])
    mark("fungus", q + way * r * 0.6, r * 0.95)

save(sys.argv[1], ("red", "callus", "pane", "lip", "bulb", "throat", "fungus"), head_at=HEAD, legs=("L", "R"))
