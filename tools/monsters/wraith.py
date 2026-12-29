"""The wraith (docs/design/undead.md): a shroud with nobody in it. Two points of cold light where a face would be, two hands of bone with nothing to hang on, and
cloth that never comes to rest. It has no legs and doesn't miss them.

  python3 tools/monsters/wraith.py <out.npz> [--draft]"""
import math
import sys

import numpy as np

from undead import SIDES, Dead, V, rot, unit, unit_rows

TAU = 2 * math.pi
S = 1.26
b = Dead(S, arms=30, elbows=24, seed=31, stoop=20)
on = b.at
ARM = ("finger", "metacarpal", "capitate", "lunate", "scaphoid", "trapez", "hamate", "triquetral", "pisiform", "ulna", "radius")
b.bones(fine=1 if "--draft" in sys.argv else 2, less=[n for n in b.rawp if not n.startswith(ARM)], big={"distal": 1.35, "middle": 1.12}, wear=1.2)
b.rig = [q for q in b.rig if not (q[0].startswith(("L_", "R_")) or q[0] == "Jaw")]
for k, s in SIDES:
    for q in range(5):
        a, z = b.J[f"Arm{s}_F{q}b"], b.E[f"Arm{s}_F{q}b"]
        d = unit(z - a)
        b.tube("bone", [z - d * 0.014, z + d * 0.006, z + d * 0.030 + (0, -0.004, -0.002), z + d * 0.058 + (0, -0.014, -0.008)], [0.0068, 0.0064, 0.0046, 0.0007], f"Arm{s}_F{q}b", 10, low=5)
oval = lambda c, rx, ry, a: V(c, float) + (math.sin(a) * rx, -math.cos(a) * ry, 0)

# ---- what the cloth lies on: the shape of somebody who isn't there ----
b.capsule(on("Chest", (0, 0.03, 1.14)), on("Chest", (0, 0.03, 1.32)), 0.118 * S, 0.140 * S)
b.capsule(on("Body", (0, 0.03, 0.80)), on("Body", (0, 0.03, 1.05)), 0.120 * S, 0.110 * S)
for k, s in SIDES:
    b.capsule(on("Chest", (k * 0.04, 0.03, 1.40)), b.J[f"Arm{s}_Upper"], 0.055 * S, 0.056 * S)
    b.capsule(b.J[f"Arm{s}_Upper"], b.J[f"Arm{s}_Fore"], 0.050 * S, 0.042 * S)
    b.capsule(b.J[f"Arm{s}_Fore"], b.J[f"Arm{s}_Hand"], 0.042 * S, 0.030 * S)
b.solid(np.array([(-3, -3, 0), (3, -3, 0), (3, 3, 0), (-3, 3, 0)]) + (0, 0, b.floor + 0.02), [(0, 1, 2, 3)])


def robe():
    n, m = 104, 64
    A = np.linspace(-math.pi, math.pi, n, endpoint=False)
    rows = []
    for t in np.linspace(0, 1, m):
        z = 1.435 - t * 1.36
        rx = np.interp(t, (0, 0.10, 0.30, 0.45, 1), (0.085, 0.185, 0.175, 0.165, 0.33))
        ry = np.interp(t, (0, 0.10, 0.30, 0.45, 1), (0.070, 0.118, 0.158, 0.150, 0.33))
        c = on("Chest" if t < 0.35 else "Body", (0, 0.03 + 0.16 * max(0, t - 0.4), z))
        rows.append([c + (math.sin(a) * rx * S * (1 + 0.05 * t * math.sin(8 * a)), -math.cos(a) * ry * S * (1 + 0.05 * t * math.sin(8 * a + 1)), 0) for a in A])
    b.cloth("Robe", rows, 4, ["Chest", "Spine2", "Spine1", "Body"], chains=10, links=5, hang=26, parent="Body", torn=46, holes=16, tail=1.0, kind="shroud", seed=3, frames=55, wind=(0.1, 1.0, 0.05, 260))


def sleeves():
    for k, s in SIDES:
        a, e, w = b.J[f"Arm{s}_Upper"], b.J[f"Arm{s}_Fore"], b.J[f"Arm{s}_Hand"]
        rows = []
        for t in np.linspace(-0.06, 1, 40):
            c = a + (e - a) * (t / 0.5) if t < 0.5 else e + (w - e) * ((t - 0.5) / 0.52)
            d = unit(unit(e - a) * np.interp(t, (0.4, 0.6), (1, 0)) + unit(w - e) * np.interp(t, (0.4, 0.6), (0, 1)))
            x = unit(np.cross(d, (0, 1, 0)))
            y = np.cross(d, x)
            q = (0.066 + 0.02 * max(t, 0) + 0.24 * max(0, t - 0.40) ** 1.2) * S
            rows.append([c + x * math.sin(g) * q + y * math.cos(g) * q + (0, 0, -0.16 * max(0, t - 0.45) * S) for g in np.linspace(0, TAU, 46, endpoint=False)])
        b.cloth(f"Sleeve{s}", rows, 3, [f"Shoulder{s}", f"Arm{s}_Upper", f"Arm{s}_Fore"], chains=5, links=3, hang=22, parent=f"Arm{s}_Fore", torn=26, holes=8, tail=0.9, kind="shroud", seed=5 + (k > 0), frames=45)


def ribbons():
    """Strips of itself that hang on by a thread and go wherever they like."""
    for i, (x, y, z, w, l, bone) in enumerate(((-0.105, 0.158, 1.385, 0.030, 1.22, "Chest"), (0.070, 0.168, 1.385, 0.036, 1.40, "Chest"), (-0.020, 0.172, 1.380, 0.022, 1.02, "Chest"), (0.140, 0.140, 1.385, 0.020, 1.10, "Chest"))):
        top = on(bone, (x, y, z))
        rows = [[top + V((u * w * (1 - 0.7 * t) * (1 + 0.25 * math.sin(9 * t + 2 * i)), 0.16 * l * t + 0.02 * math.sin(7 * t + i), -l * t * 0.97)) * S for u in np.linspace(-1, 1, 7)] for t in np.linspace(0, 1, 34)]
        b.cloth(f"Ribbon{i}", rows, 2, [bone], chains=1, links=5, hang=2, parent=bone, closed=False, torn=6, holes=2, tail=0.9, kind="shroud", seed=40 + i, frames=12)


def hood():
    """Stiff with age, open at the front; there is only dark in it."""
    A = np.linspace(0, TAU, 60, endpoint=False)
    #        y      z      wide   high   how far it sags at the back
    prof = [(-0.128, 1.592, 0.098, 0.150), (-0.138, 1.594, 0.106, 0.160), (-0.120, 1.596, 0.112, 0.164), (-0.070, 1.602, 0.122, 0.164), (-0.010, 1.606, 0.128, 0.160), (0.050, 1.606, 0.126, 0.152), (0.100, 1.598, 0.110, 0.134), (0.142, 1.580, 0.082, 0.106), (0.176, 1.556, 0.050, 0.070), (0.205, 1.520, 0.024, 0.036), (0.228, 1.478, 0.008, 0.012), (0.236, 1.455, 0.001, 0.002)]
    r = np.random.default_rng(12)
    fold = r.uniform(0, TAU, 4)

    def ring(y, z, w, h, j, k=1.0):
        out = []
        for a in A:
            s, c = math.sin(a), math.cos(a)
            peak = 0.030 * max(0, c) ** 6 * (y < 0.05)         # it comes to a point over the brow
            wave = 1 + 0.045 * math.sin(5 * a + 0.7 * j + fold[0]) * min(1, (y + 0.14) / 0.08) + 0.026 * math.sin(11 * a - 0.9 * j + fold[1])
            low = 1 + 0.45 * max(0, -c) ** 2 * (0.6 if y < 0.0 else 0.3)      # and runs down over its throat on to the shoulders
            out.append(on("Head", (s * w * wave * k * (1 - 0.15 * max(0, -c)), y + 0.018 * max(0, -c) ** 2 - peak, z + c * h * wave * k * low + peak * 0.5)))
        return out
    rows = [ring(*q, j) for j, q in enumerate(prof)]
    gone = np.zeros((len(prof) - 1, 60), bool)
    for i, d in ((7, 2), (8, 1), (22, 3), (23, 1), (41, 2), (52, 1), (53, 2)):
        gone[:d, i] = True
    gone[5, 12:15] = gone[6, 13] = True
    b.shell("shroud", rows, 0.0045 * S, "Head", 0.0010, True, 2, gone, few=2600, edge=0.35)
    b.shell("void", [ring(*q, j, 0.955) for j, q in enumerate(prof[2:-1], 2)], 0.001, "Head", 0, True, 1, few=500)
    c = on("Head", (0, 0.030, 1.590))
    b.lathe("void", c, unit(on("Head", (0, -1, 1.59)) - on("Head", (0, 0, 1.59))), [(0.135 * S, -0.02), (0.10 * S, 0.0), (0.0001, 0.006)], "Head", 28, 12)
    for k in (-1, 1):
        b.lathe("glow", on("Head", (k * 0.030, -0.030, 1.600)), (k * 0.12, -1, 0), [(0.0001, -0.004), (0.0042, -0.002), (0.0055, 0), (0.0038, 0.003), (0.0001, 0.005)], "Head", 14, 8)
    # the collar the hood grows out of: a mantle, in rags over its shoulders
    n, m = 84, 22
    B = np.linspace(-math.pi, math.pi, n, endpoint=False)
    rows = []
    for t in np.linspace(0, 1, m):
        rx, ry = np.interp(t, (0, 0.35, 1), (0.090, 0.215, 0.285)), np.interp(t, (0, 0.35, 1), (0.085, 0.135, 0.205))
        rows.append([on("Chest", (math.sin(a) * rx, 0.030 - math.cos(a) * ry, 1.475 - 0.03 * min(1, t / 0.35) - 0.22 * max(0, t - 0.25))) for a in B])
    b.cloth("Mantle", rows, 4, ["Chest", "ShoulderL", "ShoulderR"], chains=8, links=2, hang=8, parent="Chest", torn=22, holes=6, tail=0.9, kind="shroud", seed=9, frames=45, thick=0.005)


def chain(a, z, bone, size=0.0125):
    a, z = V(a, float), V(z, float)
    n = max(3, int(np.linalg.norm(z - a) / (size * 1.45)))
    pts = [a + (z - a) * t for t in np.linspace(0, 1, n + 1)]
    for i in range(n):
        p, d = (pts[i] + pts[i + 1]) / 2, unit(pts[i + 1] - pts[i])
        x = unit(np.cross(d, (0.2, 1, 0.1) if i % 2 else (1, 0.1, 0.2)))
        b.tube("iron", [p + d * math.cos(g) * size + x * math.sin(g) * size * 0.62 for g in np.linspace(0, TAU, 14, endpoint=False)], size * 0.23, bone, 8, low=3, closed=True)


def irons():
    """It was chained once. The irons are still on its wrists; what they were made fast to isn't."""
    for (k, s), links in zip(SIDES, (3, 2)):
        a, w = b.J[f"Arm{s}_Fore"], b.J[f"Arm{s}_Hand"]
        d = unit(w - a)
        b.lathe("iron", w - d * 0.040, d, [(0.040, 0), (0.044, 0.002), (0.044, 0.030), (0.040, 0.032), (0.037, 0.030), (0.037, 0.002), (0.040, 0)], f"Arm{s}_Fore", 32, 12)
        x = unit(np.cross(d, (0, 1, 0))) * -k
        b.tube("iron", [w - d * 0.040 + x * 0.046 + d * h for h in (-0.004, 0.036)], 0.0065, f"Arm{s}_Fore", 10, low=5)
        p, top = w - d * 0.024 + (0, 0.044, 0), f"Arm{s}_Fore"
        for i in range(links):
            z = p + (0, 0, -0.125)
            name = b.swing(f"Hang{s}{i}", top, p, z, 0.012)
            chain(p, z, name)
            p, top = z, name


sleeves(), robe(), ribbons(), hood(), irons()
b.save(sys.argv[1], {"bone": 14000, "shroud": 38000}, legs=np.array([], dtype="<U2"))
