"""The lich (docs/design/undead.md): bare bones, no flesh on them, in the robes of whatever court it outlived. Two metres and a crown.

  python3 tools/monsters/lich.py <out.npz> [--only bones|cloth]"""
import math
import sys

import numpy as np

from undead import SIDES, Dead, V, rot, unit, unit_rows

TAU = 2 * math.pi
S = 1.17
b = Dead(S, arms=24, elbows=16, seed=11, stoop=10)
on = b.at
r = np.random.default_rng(5)

# ---------------------------------------------------------------- its bones, with signs cut into brow and breastbone
line = lambda *p: list(zip(p[:-1], p[1:]))
ring = lambda x, z, q, n=14, a=0.0, e=TAU: line(*[(x + q * math.cos(t), z + q * math.sin(t)) for t in np.linspace(a, e, n)])
BROW = ring(0, 1.657, 0.0105) + line((0, 1.680), (0, 1.634)) + line((-0.020, 1.657), (0.020, 1.657)) + ring(0, 1.657, 0.0042, 9)
for k in (-1, 1):
    BROW += line((k * 0.026, 1.668), (k * 0.032, 1.655), (k * 0.026, 1.642)) + line((k * 0.036, 1.662), (k * 0.042, 1.648)) + line((k * 0.012, 1.683), (k * 0.020, 1.690), (k * 0.028, 1.683))
CHEST = [q for z in (1.345, 1.318, 1.291, 1.264) for q in line((-0.010, z), (0, z + 0.010), (0.010, z), (0, z - 0.010), (-0.010, z))] + line((0, 1.355), (0, 1.254))
b.bones(fine=1 if "--draft" in sys.argv else 2, runes={"frontal": BROW, "body_of_sternum": CHEST}, big={"distal": 1.12})
for k, s in SIDES:                                          # finger ends grown into claws
    for q in range(5):
        a, z = b.J[f"Arm{s}_F{q}b"], b.E[f"Arm{s}_F{q}b"]
        d = unit(z - a)
        b.tube("bone", [z - d * 0.012, z + d * 0.004, z + d * 0.020 + (0, -0.002, -0.001), z + d * 0.036 + (0, -0.006, -0.004)], [0.0062, 0.0058, 0.0040, 0.0008], f"Arm{s}_F{q}b", 10, low=5)
# ---- what looks out of it ----
for k in (-1, 1):
    b.lathe("glow", on("Head", (k * 0.0315, -0.036, 1.5925)), (0, -1, 0), [(0.0001, -0.0050), (0.0034, -0.0034), (0.0050, 0), (0.0034, 0.0036), (0.0001, 0.0060)], "Head", 14, 8)

# ---------------------------------------------------------------- what its robes lie on
b.lie_on(["rib_", "clavicle", "scapula", "hip_", "sacrum", "femur", "tibia", "body_of_sternum", "calcaneus", "patella"])
b.capsule(on("Body", (0, 0.03, 0.95)), on("Chest", (0, 0.03, 1.30)), 0.075 * S, 0.095 * S)
for _, s in SIDES:                                          # sleeves lie on its arms as if there were a little more to them
    b.capsule(b.J[f"Arm{s}_Upper"], b.J[f"Arm{s}_Fore"], 0.036 * S, 0.034 * S)
    b.capsule(b.J[f"Arm{s}_Fore"], b.J[f"Arm{s}_Hand"], 0.034 * S, 0.026 * S)
    b.capsule(on("Chest", (0.05 if s == "L" else -0.05, 0.03, 1.40)), b.J[f"Arm{s}_Upper"], 0.030 * S, 0.044 * S)
floor = b.solid(np.array([(-3, -3, 0), (3, -3, 0), (3, 3, 0), (-3, 3, 0)]) + (0, 0, b.floor), [(0, 1, 2, 3)])

oval = lambda c, rx, ry, a: V(c, float) + (math.sin(a) * rx, -math.cos(a) * ry, 0)
H = on("Body", (0, 0.028, 1.0))


def skirt():
    n, m = 110, 46
    A = np.linspace(-math.pi, math.pi, n, endpoint=False)
    rows = []
    for t in np.linspace(0, 1, m):
        z = H[2] + 0.02 - t * (H[2] - b.floor - 0.012)
        rx, ry = (0.165 + 0.27 * t ** 0.85) * S, (0.135 + 0.27 * t ** 0.85) * S
        rows.append([oval((0, H[1] + 0.10 * t, z), rx * (1 + 0.05 * t * math.sin(11 * a)), ry * (1 + 0.05 * t * math.sin(11 * a + 1)), a) for a in A])
    b.cloth("Robe", rows, 2, ["Body"], chains=9, links=4, hang=3, parent="Body", torn=26, holes=12, tail=0.75, seed=2, frames=55)


def stole():
    """The long panel in front, and one behind, of the better cloth."""
    for name, k, w, z0, z1, seed in (("Stole", -1, 0.085, 1.008, 0.10, 7),):
        rows = [[on("Body", (x * w * (1 + 0.25 * t), 0.028 + k * (0.158 + 0.33 * t), z0 + (z1 - z0) * t)) for x in np.linspace(-1, 1, 15)] for t in np.linspace(0, 1, 40)]
        b.cloth(name, rows, 2, ["Body"], chains=2, links=4, hang=2, parent="Body", closed=False, torn=8, holes=4, tail=0.7, kind="cloth2", seed=seed, frames=45)


def cloak():
    """From its shoulders to the floor and along it; open in front, so that the ribs show."""
    n, m = 96, 56
    A = np.linspace(0.22 * math.pi, 1.78 * math.pi, n)
    rows = []
    top = on("Chest", (0, 0.045, 1.425))
    for t in np.linspace(0, 1, m):
        z = top[2] + 0.020 * S - 0.045 * S * min(1, t * 8) - max(0, t - 0.06) / 0.94 * (top[2] - b.floor - 0.04)
        k = min(1.0, t * 8)
        rx, ry = (0.088 + 0.140 * k + 0.24 * t) * S, (0.070 + 0.060 * k + 0.30 * t) * S
        rows.append([oval((0, top[1] + 0.015 * k + 0.26 * t ** 1.6, z + (0.05 * (1 - k) * abs(math.sin(a)) * -0.5)), rx * (1 + 0.045 * t * math.sin(9 * a)), ry * (1 + 0.045 * t * math.sin(9 * a)), a) for a in A])
    b.cloth("Cloak", rows, 3, ["Chest", "ShoulderL", "ShoulderR"], chains=8, links=5, hang=7, parent="Chest", closed=False, torn=24, holes=12, tail=0.7, seed=3, frames=60, stiff=1.7)


def sleeves():
    for k, s in SIDES:
        a, e, w = b.J[f"Arm{s}_Upper"], b.J[f"Arm{s}_Fore"], b.J[f"Arm{s}_Hand"]
        n, m = 44, 34
        rows = []
        for t in np.linspace(0, 1, m):
            c = a + (e - a) * (t / 0.5) if t < 0.5 else e + (w - e) * ((t - 0.5) / 0.46)
            d = unit(e - a) if t < 0.45 else unit(w - e) if t > 0.55 else unit(unit(e - a) * (0.55 - t) + unit(w - e) * (t - 0.45))
            x = unit(np.cross(d, (0, 1, 0)))
            y = np.cross(d, x)
            q = (0.062 + 0.018 * t + 0.115 * max(0, t - 0.42) ** 1.2 * 1.8) * S
            low = 0.10 * max(0, t - 0.45) / 0.55 * S
            rows.append([c + x * math.sin(g) * q + y * math.cos(g) * q + (0, 0.25 * low, -low) for g in np.linspace(0, TAU, n, endpoint=False)])
        b.cloth(f"Sleeve{s}", rows, 3, [f"Arm{s}_Upper", f"Arm{s}_Fore"], chains=4, links=3, hang=19, parent=f"Arm{s}_Fore", torn=6, holes=5, tail=0.5, seed=4 + (k > 0), frames=45)


def collar():
    """Stands up behind its skull like an open shell."""
    n, m = 40, 12
    A = np.linspace(0.22 * math.pi, 1.78 * math.pi, n)
    rows = []
    for t in np.linspace(0, 1, m):
        row = []
        for a in A:
            back = (1 - math.cos(a)) / 2
            h = (0.05 + 0.19 * back ** 1.3) * t
            row.append(on("Chest", (math.sin(a) * (0.085 + 0.085 * t ** 1.4), 0.040 - math.cos(a) * (0.070 + 0.090 * t ** 1.4) + 0.02 * t, 1.418 + 0.012 * back + h + 0.006 * t * math.sin(13 * a))))
        rows.append(row)
    full = b.cloth("Collar", rows, 2, ["Chest"], closed=False, holes=2, kind="cloth2", thick=0.007, seed=9, flat=True)
    b.tube("gold", full[-1], 0.0050, "Chest", 10, low=5)
    for i in range(3, n - 3, 4):                             # ribs of gilt up its outside
        b.tube("gold", full[:, i] + unit_rows(full[:, i] - on("Chest", (0, 0.04, 1.5)))[:, :] * 0.004, 0.0028, "Chest", 8, low=4, taper=0.6)


# ---------------------------------------------------------------- metal
def crown():
    c = V((0, 0.018, 1.662))
    A = np.linspace(0, TAU, 72, endpoint=False)
    rx, ry = 0.0765, 0.1010
    tilt = lambda y: -0.10 * (y - 0.018)                      # it sits back on the skull
    rows = [[on("Head", (math.sin(a) * (rx + o), c[1] - math.cos(a) * (ry + o), c[2] + h + 0.0035 * abs(math.sin(4.5 * a)) * (h > 0.01) - tilt(-math.cos(a) * ry))) for a in A] for h, o in ((-0.012, 0.004), (-0.006, 0.0045), (0.010, 0.0035), (0.020, 0.0045), (0.026, 0.006))]
    b.shell("gold", rows, 0.0035, "Head", 0.0008, True, 1)
    for j in (0, 4):
        b.tube("gold", rows[j], 0.0036, "Head", 10, low=5, closed=True)
    for i in range(11):
        a = TAU * i / 11
        front = (1 + math.cos(a)) / 2
        h = (0.070 + 0.075 * front ** 2 + 0.018 * (i % 2)) * r.uniform(0.9, 1.08)
        if i == 7:
            h *= 0.35                                        # one is broken off
        o = V((math.sin(a), -math.cos(a), 0))
        base = V((math.sin(a) * (rx + 0.006), c[1] - math.cos(a) * (ry + 0.006), c[2] + 0.018))
        bend = r.normal(0, 0.004, 3)
        pts = [on("Head", base + o * (0.020 * t - 0.012 * t * t) + bend * t * t + (0, 0, h * t)) for t in np.linspace(0, 1, 9)]
        b.tube("gold", pts, np.interp(np.linspace(0, 1, 9), (0, 0.12, 0.2, 0.5, 1), (0.0085, 0.0070, 0.0080, 0.0050, 0.0010 if i != 7 else 0.0045)), "Head", 10, low=5)
        for t in (0.35, 0.6):                                # thorns
            if i != 7:
                q = on("Head", base + o * (0.020 * t - 0.012 * t * t) + bend * t * t + (0, 0, h * t))
                w = V((math.cos(a), math.sin(a), 0.9)) * (1 if t < 0.5 else -1) * (1, 1, 1 if t < 0.5 else -1)
                b.tube("gold", [q, q + unit(w) * 0.010, q + unit(w) * 0.017 + (0, 0, 0.004)], [0.0040, 0.0028, 0.0006], "Head", 8, low=4)
        a += TAU / 22
        if i % 2 == 0:
            q = on("Head", (math.sin(a) * (rx + 0.0055), c[1] - math.cos(a) * (ry + 0.0055), c[2] + 0.004 - tilt(-math.cos(a) * ry)))
            d = (math.sin(a), -math.cos(a), 0)
            b.lathe("gold", q, d, [(0.0085, -0.002), (0.0090, 0.002), (0.0070, 0.0034)], "Head", 20, 8)
            b.lathe("glow" if i == 0 else "gem", q, d, [(0.0068, 0.001), (0.0060, 0.0042), (0.0034, 0.0062), (0.0001, 0.0068)], "Head", 16, 6)


def pauldrons():
    for k, s in SIDES:
        c = b.J[f"Arm{s}_Upper"]
        out = unit((k * 0.80, 0.02, 0.60))
        for q, (size, turn, long) in enumerate(((0.098, -4, 1.15), (0.088, 22, 0.85), (0.079, 46, 0.80))):       # three plates over one another
            d = rot("Y", k * turn) @ out
            x = unit(np.cross((0, 1, 0), d)) * k
            y = np.cross(d, x)
            rows = []
            for t in np.linspace(0.16, 1.0, 9):
                w = t * 1.02
                rows.append([c + (d * math.cos(w) + (x * math.cos(g) * 1.0 + V((0, 1, 0)) * math.sin(g) * long) * math.sin(w)) * size * S * (1 + 0.03 * (t > 0.93)) for g in np.linspace(-1.95, 1.95, 25)])
            b.shell("gold", rows, 0.0035, f"Shoulder{s}", 0.0010, False, 1)
            b.tube("gold", rows[-1], 0.0042, f"Shoulder{s}", 10, low=5)
            for g in (3, 12, 21):
                p = V(rows[6][g])
                b.lathe("gold", p, unit(p - c), [(0.0075, 0), (0.0072, 0.004), (0.0045, 0.0075), (0.0001, 0.0085)], f"Shoulder{s}", 14, 6)
        for i, (a, l) in enumerate(((-0.55, 0.075), (0.0, 0.115), (0.55, 0.070))):                                 # and horns on the top one
            p = c + unit(out + V((0, a, 0))) * 0.100 * S
            w = unit(out + V((k * 0.15, a * 0.9, 0.35)))
            b.tube("gold", [p + w * l * t + V((-k * 0.03, 0, 0.055)) * t * t for t in np.linspace(-0.08, 1, 8)], np.linspace(0.0125, 0.0012, 8), f"Shoulder{s}", 12, low=6)


def chain(a, z, sag, bone, size=0.0085, kind="gold"):
    a, z = V(a, float), V(z, float)
    n = max(3, int(np.linalg.norm(z - a) * (1 + 1.5 * sag) / (size * 1.45)))
    pts = [a + (z - a) * t + V((0, 0, -4 * sag * np.linalg.norm(z - a) * t * (1 - t))) for t in np.linspace(0, 1, n + 1)]
    for i in range(n):
        p, d = (pts[i] + pts[i + 1]) / 2, unit(pts[i + 1] - pts[i])
        x = unit(np.cross(d, (0.2, 1, 0.1) if i % 2 else (1, 0.1, 0.2)))
        b.tube(kind, [p + d * math.cos(g) * size + x * math.sin(g) * size * 0.62 for g in np.linspace(0, TAU, 14, endpoint=False)], size * 0.21, bone, 8, low=3, closed=True)


def amulet():
    """Where it keeps itself: a glass heart in a cage, on a chain on its breast."""
    c = on("Chest", (0, -0.135, 1.235))
    b.swing("HangHeart", "Chest", on("Chest", (0, -0.085, 1.395)), c, 0.02)
    for k in (-1, 1):
        chain(on("Chest", (k * 0.085, -0.035, 1.418)), c + (k * 0.016, 0, 0.040), 0.06, "HangHeart")
    b.lathe("glow", c, (0, 0, 1), [(0.0001, -0.030), (0.010, -0.024), (0.0175, -0.008), (0.018, 0.006), (0.011, 0.020), (0.0001, 0.026)], "HangHeart", 24, 10)
    for i in range(6):
        a = TAU * i / 6
        b.tube("gold", [c + (math.sin(a) * q, -math.cos(a) * q, h) for q, h in ((0.004, -0.044), (0.014, -0.032), (0.0215, -0.010), (0.0215, 0.010), (0.013, 0.027), (0.006, 0.036))], 0.0024, "HangHeart", 8, low=4)
    b.lathe("gold", c + (0, 0, 0.030), (0, 0, 1), [(0.012, 0), (0.014, 0.004), (0.010, 0.010), (0.004, 0.013)], "HangHeart", 18, 8)
    b.lathe("gold", c - (0, 0, 0.036), (0, 0, -1), [(0.009, 0), (0.010, 0.004), (0.004, 0.010), (0.0001, 0.026)], "HangHeart", 16, 7)


def belt():
    A = np.linspace(0, TAU, 60, endpoint=False)
    at = lambda a, o, h: oval((0, H[1], H[2] + h), (0.172 + o) * S, (0.142 + o) * S, a)
    b.shell("leather", [[at(a, 0.004 * math.sin(3 * a) * 0, h) for a in A] for h in (-0.026, -0.010, 0.010, 0.026)], 0.006, "Body", 0.001, True, 1)
    for i in range(14):
        a = TAU * (i + 0.5) / 14
        d = unit((math.sin(a) * 0.142, -math.cos(a) * 0.172, 0))
        x = unit(np.cross((0, 0, 1), d))
        c = at(a, 0.007, 0)
        b.shell("gold", [[c + x * u * 0.027 + V((0, 0, v * 0.030)) + d * 0.004 * (1 - max(abs(u), abs(v)) ** 2) for u in np.linspace(-1, 1, 5)] for v in np.linspace(-1, 1, 5)], 0.004, "Body", 0.001, False, 1)
        b.lathe("gem" if i % 3 else "gold", c + d * 0.008, d, [(0.0095, 0), (0.0085, 0.0045), (0.0045, 0.0075), (0.0001, 0.0082)], "Body", 16, 6)
    # a book it can't do without, chained shut, and the keys to doors that aren't there any more
    a = 1.15
    top, c = at(a, 0.02, -0.02), at(a, 0.075, -0.20)
    d = unit((math.sin(a), -math.cos(a), 0))
    x = np.cross((0, 0, 1), d)
    b.swing("HangBook", "Body", top, c, 0.05)
    box = lambda w, h, t, o=0.0: [[c + d * (t * v + o) + x * w * u + V((0, 0, h * z)) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))] for z in (-1, 1)]

    def slab(kind, w, h, t, o=0.0, bevel=0.003):
        q = np.array(box(w, h, t, o)).reshape(8, 3)
        import bpy
        from undead import tris_of, world
        m = world("slab", q, [(3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])
        lp, lf, _ = tris_of(m)
        e = m.modifiers.new("b", "BEVEL")
        e.width, e.segments = bevel, 3
        p, f, _ = tris_of(m)
        bpy.data.objects.remove(m)
        b.piece(kind, p, f, "HangBook", (lp, lf))
    slab("cloth2", 0.056, 0.080, 0.017)                      # its pages
    slab("leather", 0.062, 0.088, 0.004, 0.021), slab("leather", 0.062, 0.088, 0.004, -0.021)
    for v in (-1, 1):
        for w in (-1, 1):
            slab_c = c + d * 0.026 + x * 0.047 * v + V((0, 0, 0.072 * w))
            b.lathe("gold", slab_c, d, [(0.0135, 0), (0.0125, 0.003), (0.006, 0.005), (0.0001, 0.007)], "HangBook", 16, 6)
    b.lathe("gold", c + d * 0.025, d, [(0.024, 0), (0.023, 0.004), (0.016, 0.005), (0.014, 0.003), (0.008, 0.006), (0.0001, 0.009)], "HangBook", 24, 10)
    for v in (-0.045, 0.045):
        b.shell("leather", [[c + d * q[0] + x * q[1] + V((0, 0, v + e)) for q in ((0.028, -0.066), (0.028, 0.066), (0.010, 0.070), (-0.010, 0.070), (-0.028, 0.066), (-0.028, -0.066))] for e in (-0.007, 0.007)], 0.003, "HangBook", 0.0006, False, 0)
    for v in (-1, 1):
        chain(top + x * 0.03 * v, c + x * 0.045 * v + V((0, 0, 0.088)), 0.02, "HangBook", 0.0075)
    a = -1.2
    top, d = at(a, 0.02, -0.02), unit((math.sin(-1.2), -math.cos(-1.2), 0))
    end = top + d * 0.03 + (0, 0, -0.13)
    b.swing("HangKeys", "Body", top, end, 0.02)
    chain(top, end, 0.0, "HangKeys", 0.0075)
    b.tube("iron", [end + (math.sin(g) * 0.022 * 0.9, math.cos(g) * 0.006, -0.02 + math.cos(g) * 0.022) for g in np.linspace(0, TAU, 20, endpoint=False)], 0.0024, "HangKeys", 8, low=4, closed=True)
    for i, tilt in enumerate((-0.35, -0.1, 0.15, 0.4)):
        w = V((math.sin(tilt), 0.05 * i, -math.cos(tilt)))
        p = end + (0, 0, -0.040) + w * 0.002
        l = (0.085, 0.105, 0.070, 0.095)[i]
        s = unit(np.cross(w, (0, 1, 0)))
        b.tube("iron", [p, p + w * l], 0.0032, "HangKeys", 8, low=4)
        b.tube("iron", [p + (s * math.cos(g) - w * math.sin(g)) * 0.010 - w * 0.008 for g in np.linspace(0, TAU, 14, endpoint=False)], 0.0024, "HangKeys", 8, low=4, closed=True)
        for q in (0.80, 0.95):
            b.tube("iron", [p + w * l * q, p + w * l * q + s * 0.016], 0.0030, "HangKeys", 6, low=4)


def arms():
    for k, s in SIDES:
        a, w = b.J[f"Arm{s}_Fore"], b.J[f"Arm{s}_Hand"]
        d = unit(w - a)
        b.lathe("gold", a + (w - a) * 0.62, d, [(0.036, 0), (0.038, 0.004), (0.034, 0.010), (0.0335, 0.034), (0.0315, 0.040), (0.0315, 0.064), (0.034, 0.070), (0.032, 0.078), (0.029, 0.076)], f"Arm{s}_Fore", 36, 14)
        for i in range(6):
            g = TAU * i / 6
            x = unit(np.cross(d, (0, 1, 0)))
            o = x * math.cos(g) + np.cross(d, x) * math.sin(g)
            b.lathe("gem", a + (w - a) * 0.62 + d * 0.052 + o * 0.031, o, [(0.006, 0), (0.005, 0.0035), (0.0001, 0.0055)], f"Arm{s}_Fore", 12, 5)
        for q in ((1, 3) if k > 0 else (2,)):                # rings, loose on the bone
            f, e = b.J[f"Arm{s}_F{q}a"], b.E[f"Arm{s}_F{q}a"]
            u = unit(e - f)
            p = f + (e - f) * 0.55
            b.lathe("gold", p - u * 0.003, u, [(0.0088, 0), (0.0100, 0.001), (0.0100, 0.005), (0.0088, 0.006)], f"Arm{s}_F{q}a", 20, 8)
            b.lathe("gem", p + V((0, -0.0095, 0)), (0, -1, 0), [(0.0060, 0), (0.0050, 0.003), (0.0001, 0.005)], f"Arm{s}_F{q}a", 12, 5)


def staff():
    """Black wood twisted round itself, iron shod; three claws at its head hold what burns there, and a small skull looks out under them."""
    g, lie = b.fist("R", 0.021)
    foot, head = g - (0, 0, 1.16), g + (0, 0, 1.02)
    first = {k: len(v) for k, v in b.parts.items()}
    b.rig.append(["Staff", "ArmR_Hand", g, head, 0.02])
    b.J["Staff"], b.E["Staff"] = g, head
    z = np.linspace(0, 1, 60)
    for k in range(3):
        a = z * 21 + k * TAU / 3
        c = foot + (head - foot) * z[:, None]
        q = 0.0085 + 0.002 * np.sin(9 * z)
        b.tube("wood", c + np.stack([np.cos(a) * q, np.sin(a) * q, 0 * a], 1), 0.0098 * (1 + 0.12 * np.sin(23 * z + k)), "Staff", 10, low=5)
    for h, w in ((0.0, 0.021), (0.44, 0.020), (0.60, 0.020), (0.965, 0.022)):
        c = foot + (head - foot) * h
        b.lathe("gold", c, (0, 0, 1), [(w, 0), (w + 0.003, 0.004), (w + 0.001, 0.010), (w + 0.001, 0.022), (w + 0.003, 0.028), (w, 0.032)], "Staff", 24, 10)
    b.lathe("iron", foot + (0, 0, 0.012), (0, 0, -1), [(0.022, -0.05), (0.022, 0), (0.014, 0.010), (0.0001, 0.030)], "Staff", 16, 8)
    c = head + (0, 0, 0.115)
    for i in range(4):
        a = TAU * i / 4 + 0.4
        o = V((math.cos(a), math.sin(a), 0))
        b.tube("gold", [head + o * q + (0, 0, h) for q, h in ((0.010, -0.02), (0.030, 0.012), (0.062, 0.055), (0.070, 0.110), (0.052, 0.165), (0.022, 0.215), (0.012, 0.250))], [0.011, 0.0105, 0.0092, 0.0082, 0.0066, 0.0040, 0.0008], "Staff", 12, low=6)
        b.tube("gold", [head + o * q + (0, 0, h) for q, h in ((0.068, 0.085), (0.092, 0.098), (0.108, 0.128))], [0.0060, 0.0042, 0.0006], "Staff", 8, low=4)
    import bpy
    from undead import tris_of, world
    rows = [(0.0001, -0.052), (0.026, -0.030), (0.034, 0.0), (0.024, 0.036), (0.0001, 0.066)]                       # a crystal: six faces, no lathe's roundness
    p = np.array([c + (math.cos(TAU * i / 6 + 0.3 * j) * q * (1 + 0.12 * math.sin(3 * i + j)), math.sin(TAU * i / 6 + 0.3 * j) * q, h) for j, (q, h) in enumerate(rows) for i in range(6)])
    f = [t for j in range(4) for i in range(6) for t in ((j * 6 + i, j * 6 + (i + 1) % 6, j * 6 + 6 + (i + 1) % 6), (j * 6 + i, j * 6 + 6 + (i + 1) % 6, j * 6 + 6 + i))]
    b.piece("glow", p, np.array(f), "Staff")
    # the skull on it, somebody small
    names = [n for n in b.rawp if any(w in n for w in ("frontal", "parietal", "occipital", "temporal", "zygomatic", "maxilla", "nasal_", "sphenoid", "tooth_U"))]
    mid = V((0, 0.02, 1.60))
    for n in names:
        q = (b.rawp[n] - mid) * 0.62 + head + (0, -0.018, -0.055)
        o = world("few", q, b.raw["F_" + n].astype(int))
        mo = o.modifiers.new("d", "DECIMATE")
        mo.ratio, mo.use_collapse_triangulate = min(1.0, (240 if "tooth" not in n else 40) / len(b.raw["F_" + n])), True
        lp, lf, _ = tris_of(o)
        bpy.data.objects.remove(o)
        b.piece("bone", q, b.raw["F_" + n].astype(int), "Staff", (lp, lf), own=np.full(len(q), 0.8))
    b.lay("Staff", first, g, lie)                             # made upright; it lies across the hand


crown(), pauldrons(), collar(), amulet(), belt(), arms(), staff()
if "--bare" not in sys.argv:
    skirt(), stole(), sleeves()
    b.capsule(on("Body", (-0.045, 0.028, 1.0)), on("Body", (0.045, 0.028, 1.0)), 0.135 * S, 0.135 * S)     # the cloak goes over its belt
    cloak()
b.save(sys.argv[1], {"bone": 56000, "cloth": 40000, "gold": 28000, "tooth": 2400}, legs=np.array(["L", "R"]), grip_at=b.J["Staff"].astype(np.float32))
