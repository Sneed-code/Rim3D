"""The Tor (docs/design/golems.md): field stones that were cleared from one valley and piled up at its edge for a thousand years. They got tired of being moved.
No mortar: each stone hangs on the next by its own weight, and moss has closed the joints.  python3 tools/monsters/stone_golem.py <out.npz>"""
import math
import random
import sys

import numpy as np

from stones import *  # noqa: F403

import more_j4 as J
R = random.Random(5)
S = 0


def stone(c, r, b, turn=None, **k):
    global S
    S += 1
    return J.crag(c,r,b,turn,100+S*7, **k)


K.bone("Body", "", (0, 0.05, 1.30), (0, 0.0, 1.72), 0.36, 0.42)
K.bone("Chest", "Body", (0, 0.0, 1.72), (0, -0.10, 2.55), 0.50, 0.55)
K.bone("Head", "Chest", (0, -0.42, 2.42), (0, -0.66, 2.60), 0.20, 0.20)
stone((0, 0.05, 1.34), (0.40, 0.30, 0.25), "Body", planes=13)
stone((0.10, 0.02, 1.68), (0.36, 0.30, 0.20), "Body", planes=12)
stone((-0.24, -0.02, 1.62), (0.20, 0.22, 0.17), "Body")
# the back is one great slab, the chest three stones leaning on it
stone((0.04, 0.16, 2.30), (0.78, 0.40, 0.56), "Chest", between((0, 0, 0), (0.08, -0.35, 1)), planes=15, n=44, rough=0.045)
stone((0.34, -0.22, 2.12), (0.40, 0.32, 0.34), "Chest", planes=13, n=32)
stone((-0.36, -0.20, 2.16), (0.36, 0.30, 0.38), "Chest", planes=13, n=32)
stone((0.0, -0.28, 1.88), (0.24, 0.20, 0.17), "Chest")
stone((-0.30, 0.10, 2.82), (0.40, 0.32, 0.20), "Chest", between((0, 0, 0), (-0.3, -0.1, 1)), planes=11, n=30)
stone((0.36, 0.12, 2.76), (0.32, 0.30, 0.18), "Chest", between((0, 0, 0), (0.35, -0.1, 1)), planes=11, n=30)
for i in range(16):                                                          # small ones wedged in the gaps
    a = R.uniform(0, 6.28)
    z = R.uniform(1.5, 2.6)
    w = 0.34 if z < 1.85 else 0.60
    stone((math.cos(a) * w, math.sin(a) * w * 0.62 - 0.03, z), [R.uniform(0.06, 0.13) for _ in range(3)], "Body" if z < 1.8 else "Chest", n=12)
# its head: a brow stone over a jaw stone, and dark between them
stone((0.0, -0.56, 2.66), (0.25, 0.25, 0.125), "Head", between((0, 0, 0), (0.05, -0.28, 1)), planes=11, n=30)
stone((0.01, -0.54, 2.40), (0.21, 0.21, 0.13), "Head", between((0, 0, 0), (0, 0.15, 1)), planes=10, n=28)
stone((0.0, -0.40, 2.53), (0.15, 0.15, 0.12), "Head", n=16)
for s in (1, -1):
    stone((s * 0.165, -0.56, 2.525), (0.055, 0.12, 0.06), "Head", n=12)
    J.lens(V((s*.075,-.589,2.533)),(0,-1,0),.017,"Head")
J.lump("pitch",V((0,-.542,2.528)),(.164,.046,.065),"Head",7)
# arms: the left ends in one huge boulder, the right in four stones it can close
for s, n in ((1, "ArmL"), (-1, "ArmR")):
    a, b, c = V((s * 0.82, 0.0, 2.50)), V((s * 1.13, 0.06, 1.72)), V((s * 1.08, -0.34, 0.98))
    K.bone(f"{n}_Upper", "Chest", a, b, 0.24, 0.20), K.bone(f"{n}_Fore", f"{n}_Upper", b, c, 0.22, 0.26), K.bone(f"{n}_Hand", f"{n}_Fore", c, c + V((0, -0.08, -0.30)), 0.24, 0.2)
    stone(a + (s * 0.04, 0, 0.06), (0.34, 0.33, 0.30), f"{n}_Upper", planes=13, n=32)
    stone(a + (b - a) * 0.60, (0.19, 0.19, 0.27), f"{n}_Upper", between(a, b, (0, 1, 0)), planes=12)
    stone(b + (0, 0, 0.0), (0.17, 0.18, 0.15), f"{n}_Fore", planes=11, n=20)
    stone(b + (c - b) * 0.40, (0.23, 0.22, 0.31), f"{n}_Fore", between(b, c, (0, 1, 0)), planes=13, n=30)
    stone(b + (c - b) * 0.78, (0.26, 0.24, 0.20), f"{n}_Fore", between(b, c, (0, 1, 0)), planes=12, n=28)
    if s > 0:
        stone(c + (0.02, -0.06, -0.22), (0.35, 0.36, 0.34), f"{n}_Hand", planes=14, n=40)
        K.bone(f"{n}_F0a", f"{n}_Hand", c + V((0, -0.08, -0.30)), c + V((0, -0.10, -0.46)), 0.1, 0.1), K.bone(f"{n}_F0b", f"{n}_F0a", c + V((0, -0.10, -0.46)), c + V((0, -0.10, -0.56)), 0.1, 0.1)
    else:
        stone(c + (0, -0.03, -0.10), (0.21, 0.19, 0.17), f"{n}_Hand", planes=11, n=24)
        for i, (x, y) in enumerate(((-0.14, -0.10), (0.02, -0.16), (0.16, -0.08), (0.03, 0.13))):
            p = c + V((x, y, -0.22))
            m, e = p + V((x * 0.25, y * 0.5, -0.17)), p + V((x * 0.05, y * 0.4 - 0.02, -0.34))
            K.bone(f"{n}_F{i}a", f"{n}_Hand", p, m, 0.07, 0.06), K.bone(f"{n}_F{i}b", f"{n}_F{i}a", m, e, 0.06, 0.05)
            stone((p + m) / 2, (0.078, 0.082, 0.115), f"{n}_F{i}a", between(p, m, (0, 1, 0)), n=16)
            stone((m + e) / 2, (0.064, 0.068, 0.105), f"{n}_F{i}b", between(m, e, (0, 1, 0)), n=16)
# legs: short, two stones and a flat one to stand on
for s, n in ((1, "L"), (-1, "R")):
    a, b, c = V((s * 0.32, 0.06, 1.22)), V((s * 0.45, -0.12, 0.70)), V((s * 0.47, 0.05, 0.22))
    K.bone(f"{n}_Upper", "Body", a, b, 0.24, 0.20), K.bone(f"{n}_Fore", f"{n}_Upper", b, c, 0.20, 0.18), K.bone(f"{n}_Hand", f"{n}_Fore", c, c + V((0, -0.10, -0.12)), 0.2, 0.2)
    stone(a + (b - a) * 0.35, (0.27, 0.27, 0.32), f"{n}_Upper", between(a, b, (0, 1, 0)), planes=13, n=30)
    stone(b, (0.20, 0.19, 0.17), f"{n}_Fore", planes=11, n=24)
    stone(b + (c - b) * 0.62, (0.245, 0.24, 0.22), f"{n}_Fore", between(b, c, (0, 1, 0)), planes=12, n=28)
    stone(c + (0, 0.01, -0.105), (0.29, 0.27, 0.13), f"{n}_Hand", planes=11, n=28, flat=(((0, 0, -1), 0.75),))
    for i, x in enumerate((-0.17, 0.0, 0.17)):
        p, e = c + V((x, -0.20, -0.14)), c + V((x * 1.25, -0.42, -0.165))
        m = (p + e) / 2
        K.bone(f"{n}_F{i}a", f"{n}_Hand", p, m, 0.07, 0.06), K.bone(f"{n}_F{i}b", f"{n}_F{i}a", m, e, 0.06, 0.05)
        stone(m, (0.095, 0.15, 0.08), f"{n}_F{i}b", n=14)
# cotton grass and fern in its joints come with the paint and the pack
K.save(sys.argv[1], ("L", "R"), head_at=V((0, -0.56, 2.55)))
