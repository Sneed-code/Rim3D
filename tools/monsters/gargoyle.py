"""The Gutterfiend (docs/design/gargoyles.md): cut to carry rain off a roof, and it has been swallowing it for six hundred years. Limestone on the
move: the crust cracks at every joint.  python3 tools/monsters/gargoyle.py <out.npz> [step]"""
import math
import more_j2 as detail
import random
import sys

import numpy as np

from sculpt import V, ball, begin, bend, bone, chain, cone, cut, digits, limb, mark, on_skin, save, sheet, step_of, tooth, unit

R = random.Random(6)
begin((-2.15, -0.95, -0.03), (2.15, 1.55, 2.65), step_of(sys.argv, 0.0068))
SP = bend([(0, 0.20, 0.98), (0, 0.24, 1.20), (0, 0.10, 1.48), (0, -0.14, 1.70), (0, -0.34, 1.84), (0, -0.46, 1.92)], 8)
at = lambda t: V([np.interp(t * (len(SP) - 1), range(len(SP)), SP[:, i]) for i in range(3)])

# trunk: starved in the waist, a cage of ribs, a keel of breastbone for the wings to pull on
ball((0, 0.18, 1.00), (0.17, 0.15, 0.13), 0.06)
chain([at(t) for t in (0.05, 0.2, 0.4)], [0.135, 0.130, 0.165], 0.06)
chain([(0, 0.10, 1.02), (0, 0.06, 1.20), (0, -0.04, 1.40)], [0.125, 0.115, 0.15], 0.06)
ball((0, -0.02, 1.50), (0.235, 0.24, 0.26), 0.08)
ball((0, -0.17, 1.62), (0.27, 0.17, 0.17), 0.08)
chain([(0, -0.22, 1.72), (0, -0.30, 1.55), (0, -0.22, 1.36)], [0.035, 0.045, 0.025], 0.04)
for s in (1, -1):
    ball((s * 0.12, -0.24, 1.60), (0.115, 0.07, 0.10), 0.03)
    for i in range(7):
        z = 1.62 - i * 0.055
        chain(bend([(s * 0.04, 0.20 - 0.02 * i, z + 0.05), (s * (0.225 - 0.008 * i), 0.05, z), (s * 0.13, -0.225 + 0.014 * i, z - 0.085)], 6), 0.021, 0.011)
    for z in (1.12, 1.20, 1.28):
        ball((s * 0.045, -0.035 - (z - 1.12) * 0.40, z), (0.045, 0.030, 0.035), 0.020)
for i in range(13):                                                           # spine: a row of worn crockets
    p = at(i / 12.5) + V((0, 0.115 + 0.02 * math.sin(i), 0.05))
    cone(p + (0, -0.04, -0.03), p + (0, 0.050, 0.035), 0.036, 0.012, 0.018)
bone("Body", "", (0, 0.20, 0.98), at(0.25), 0.15, 0.13, 0.08), bone("Belly", "Body", at(0.25), at(0.45), 0.13, 0.18, 0.08), bone("Chest", "Belly", at(0.45), at(0.76), 0.22, 0.2, 0.07)

# neck and head: half dog, half old man, mouth stretched into a spout
chain(bend([at(0.70), at(0.86), (0, -0.46, 1.95), (0, -0.56, 1.98)], 5), 0.088, 0.05)
for s in (1, -1):
    chain(bend([(s * 0.10, -0.24, 1.72), (s * 0.075, -0.40, 1.83), (s * 0.06, -0.54, 1.95)], 5), 0.022, 0.02)
bone("Neck", "Chest", at(0.76), (0, -0.50, 1.95), 0.12, 0.1, 0.05)
H = V((0, -0.62, 2.02))
ball(H, (0.112, 0.135, 0.112), 0.03)
ball(H + (0, -0.12, -0.02), (0.075, 0.12, 0.060), 0.03)
cone(H + (0, -0.09, 0.005), H + (0, -0.245, -0.012), 0.050, 0.038, 0.025)
ball(H + (0, -0.255, -0.006), (0.043, 0.026, 0.027), 0.012)
for s in (1, -1):
    cone(H + (s * 0.012, -0.185, 0.045), H + (s * 0.10, -0.055, 0.075), 0.022, 0.026, 0.014)       # brow
    ball(H + (s * 0.052, -0.128, 0.022), (0.024, 0.021, 0.021), 0.004)
    chain(bend([H + (s * 0.078, -0.12, 0.012), H + (s * 0.050, -0.150, -0.002), H + (s * 0.030, -0.15, 0.012)], 4), 0.0075, 0.006)
    ball(H + (s * 0.080, -0.075, -0.020), (0.030, 0.055, 0.025), 0.015)                                 # cheek
    cone(H + (s * 0.017, -0.272, 0.000), H + (s * 0.030, -0.285, -0.004), 0.0085, 0.007, 0.004, op=cut)
    for q in range(3):
        cone(H + (s * 0.040, -0.175 - 0.022 * q, 0.004), H + (s * 0.010, -0.19 - 0.022 * q, 0.036), 0.0035, 0.0035, 0.006, op=cut)
    e = [H + (s * 0.095, 0.00, 0.02), H + (s * 0.20, 0.10, 0.075), H + (s * 0.255, 0.20, 0.15)]         # ears
    sheet(np.stack([bend([p + V(o) for p, o in zip(e, ((0, 0, -0.045), (0, 0, -0.055), (0, 0, -0.004)))], 4), bend([p + V((-s * 0.02, 0.02, 0)) for p in e], 4), bend([p + V(o) for p, o in zip(e, ((0, 0, 0.040), (0, 0, 0.045), (0, 0, 0.004)))], 4)], 1), 0.011, 0.012)
    horn = bend([H + (s * 0.055, 0.02, 0.085), H + (s * 0.105, 0.09, 0.20), H + (s * 0.15, 0.23, 0.245), H + (s * 0.155, 0.35, 0.20)], 8)
    detail.carving(H,s,horn)
detail.spout(H)
J = [H + (0, -0.02, -0.075), H + (0, -0.13, -0.150), H + (0, -0.215, -0.172)]
chain(J, [0.060, 0.048, 0.034], 0.025)
for s in (1, -1):
    cone(H + (s * 0.075, -0.01, -0.05), H + (s * 0.035, -0.20, -0.160), 0.022, 0.020, 0.015)
ball(H + (0, -0.150, -0.088), (0.052, 0.125, 0.038), 0.012, op=cut)
cone(H + (0, -0.02, -0.075), H + (0, -0.25, -0.10), 0.030, 0.038, 0.01, op=cut)
chain(bend([H + (0, -0.05, -0.105), H + (0, -0.15, -0.128), H + (0, -0.235, -0.125), H + (0, -0.27, -0.150)], 5), 0.021, 0.008, ((1, 0, 0), 1.5))
mark("mouth", H + V((0, -0.12, -0.09)), 0.10), mark("runs", H + V((0, -0.25, -0.16)), 0.09)
for s in (1, -1):
    for i, (y, l) in enumerate(((-0.262, 0.026), (-0.235, 0.052), (-0.205, 0.028), (-0.18, 0.026), (-0.155, 0.024), (-0.13, 0.022))):
        x = 0.012 + 0.009 * i if i < 2 else 0.034 + 0.004 * i
        tooth(H + V((s * x, y, -0.030 - 0.003 * i)), (0, 0, -1), (1, 0, 0) if i < 2 else (0, 1, 0), l, 0.0085, 0.0075, "tooth", "Head", hook=0.1)
        tooth(H + V((s * x * 0.86, y + 0.030, -0.146 + 0.010 * i)), (0, -0.05, 1), (1, 0, 0) if i < 2 else (0, 1, 0), l * 0.8, 0.0080, 0.007, "tooth", "Jaw")
bone("Head", "Neck", (0, -0.52, 1.98), H + (0, -0.20, 0.0), 0.12, 0.06, 0.03), bone("Jaw", "Head", H + (0, -0.01, -0.06), H + (0, -0.22, -0.17), 0.045, 0.035, 0.018)

# arms and legs
for s, n in ((1, "ArmL"), (-1, "ArmR")):
    a, b, c = V((s * 0.31, -0.13, 1.68)), V((s * 0.50, 0.04, 1.27)), V((s * 0.46, -0.32, 0.98))
    ball(a, (0.10, 0.095, 0.105), 0.05), cone((s * 0.12, -0.12, 1.70), a, 0.08, 0.08, 0.05)
    limb([a, b, c], (0.082, 0.060, 0.042), 30 + s, 0.03, veins=False, lean=1.35)
    detail.tendons(b,c,.12)
    detail.tendons(a,b,.13)
    digits(n, c, (s * 0.05, -0.62, -0.78), (s * 0.35, -0.78, 0.62), [(-1.0, -0.22, 1.0), (0.0, 0.0, 1.15), (1.0, 0.22, 1.0)], 1.55, (0.30, 0.5, 0.45), 2.3, 40 + s, thumb=(-s * 1.1, -s * 0.8, 0.2), wide=0.042, thick=0.0165)
    bone(f"{n}_Upper", "Chest", a, b, 0.09, 0.065, 0.05), bone(f"{n}_Fore", f"{n}_Upper", b, c, 0.065, 0.045, 0.035), bone(f"{n}_Hand", f"{n}_Fore", c, c + unit((s * 0.05, -0.62, -0.78)) * 0.13, 0.045, 0.06, 0.02)
for s, n in ((1, "L"), (-1, "R")):
    a, b, m, c = V((s * 0.16, 0.16, 0.98)), V((s * 0.29, -0.20, 0.68)), V((s * 0.28, 0.21, 0.36)), V((s * 0.28, 0.07, 0.105))
    ball(a, (0.12, 0.13, 0.13), 0.05)
    limb([a, b, m, c], (0.112, 0.074, 0.050, 0.042), 50 + s, 0.035, veins=False, lean=1.35)
    cone(m, c + (0, 0.0, 0.0), 0.028, 0.03, 0.02)
    detail.tendons(a,b,.16)
    detail.tendons(b,m,.12)
    digits(n, c, (s * 0.10, -0.97, -0.24), (0, -0.25, 0.97), [(-1.0, -0.30, 1.0), (0.0, 0.0, 1.2), (1.0, 0.30, 1.0)], 1.55, (-0.02, 0.10, 0.22), 2.3, 60 + s, wide=0.046, thick=0.0200, knuckles=0.075)
    cone(c, c + (0, 0.13, -0.055), 0.030, 0.018, 0.02)
    bone(f"{n}_Upper", "Body", a, b, 0.12, 0.08, 0.06), bone(f"{n}_Mid", f"{n}_Upper", b, m, 0.08, 0.052, 0.04), bone(f"{n}_Fore", f"{n}_Mid", m, c, 0.05, 0.045, 0.03), bone(f"{n}_Hand", f"{n}_Fore", c, c + V((s * 0.012, -0.12, -0.06)), 0.05, 0.05, 0.02)
# tail, broken off once and pinned back on
T = bend([(0, 0.28, 0.98), (0, 0.55, 0.86), (0.10, 0.85, 0.70), (0.30, 1.05, 0.74), (0.42, 1.10, 0.95)], 8)
chain(T, np.linspace(0.080, 0.020, len(T)), 0.03)
for i in range(4):
    a, b = T[i * 8], T[min(i * 8 + 8, len(T) - 1)]
    bone(f"Tail{i + 1}", f"Tail{i}" if i else "Body", a, b, 0.08 - 0.015 * i, 0.065 - 0.015 * i, 0.05)
for s in (1, -1):
    ball(T[-1] + V((s * 0.03, 0.0, 0.04)), (0.045, 0.014, 0.060), 0.015)

# wings: half open; a bat's, but slab-thick where the mason did not dare cut thinner
for s, n in ((1, "WingL"), (-1, "WingR")):
    a, b, w = V((s * 0.17, 0.16, 1.70)), V((s * 0.62, 0.42, 2.00)), V((s * 1.02, 0.40, 2.42))
    ball(a, (0.10, 0.09, 0.12), 0.05)
    limb([a, b, w], (0.068, 0.048, 0.036), 70 + s, 0.025, veins=False, lean=1.1)
    cone(w, w + (s * 0.02, -0.09, 0.10), 0.026, 0.008, 0.01)
    tips = [V((s * 1.98, 0.62, 2.10)), V((s * 1.86, 0.70, 1.44)), V((s * 1.36, 0.74, 1.06)), V((s * 0.80, 0.66, 0.92))]
    F = [bend([w, w + (t - w) * 0.5 + V((s * 0.05, 0.06, 0.09 * (1 - i * 0.25))), t], 7) for i, t in enumerate(tips)]
    F.append(bend([b, (s * 0.50, 0.48, 1.55), (s * 0.40, 0.42, 1.10)], 7))
    F.append(bend([a, (s * 0.20, 0.30, 1.45), (s * 0.19, 0.30, 1.16)], 7))
    for i, l in enumerate(F[:4]):
        detail.ornament.extend(bend(l, 5))
        chain(l, np.linspace(0.034, 0.016, len(l)), 0.012)
        for j in (0, 7):
            ball(l[j], (0.031,) * 3, 0.01)
    for i in range(5):
        A, B = F[i], F[i + 1]
        rows = []
        for t in np.linspace(0, 1, 9):
            sag = math.sin(t * math.pi)
            keep = 1 - 0.20 * sag                                             # scalloped edge
            idx = np.linspace(0, keep, len(A))
            pa = V([[np.interp(q * (len(A) - 1), range(len(A)), A[:, k]) for k in range(3)] for q in idx])
            pb = V([[np.interp(q * (len(B) - 1), range(len(B)), B[:, k]) for k in range(3)] for q in idx])
            rows.append(pa * (1 - t) + pb * t + V((0, 0.05, 0)) * sag)
        sheet(np.stack(rows, 0), 0.013, 0.014, fine=.72)
        detail.fluting(rows)
    bone(f"{n}_1", "Chest", a, b, 0.08, 0.05, 0.05), bone(f"{n}_2", f"{n}_1", b, w, 0.05, 0.04, 0.04)
    for i, l in enumerate(F[:4]):
        bone(f"{n}_{'ABCD'[i]}1", f"{n}_2", l[0], l[7], 0.03, 0.025, 0.12), bone(f"{n}_{'ABCD'[i]}2", f"{n}_{'ABCD'[i]}1", l[7], l[-1], 0.025, 0.02, 0.12)
for c, r in (((0.24, -0.30, 1.68), 0.05), ((-0.2, 0.05, 1.32), 0.06), ((-0.30, -0.24, 0.70), 0.045), ((1.0, 0.36, 2.45), 0.05)):      # lost to frost
    ball(c, (r, r * 0.8, r * 0.7), 0.004, op=cut)
    mark("fresh", c, r * 1.2)
detail.keel()
detail.stone_claws()
save(sys.argv[1], ("mouth", "runs", "fresh", "rust"), fine=detail.relief, legs=("L", "R"), head_at=H, blur=0.5)
