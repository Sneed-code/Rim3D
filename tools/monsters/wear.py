"""What the armed dead still have on (docs/design/undead.md): plate, helms, shields, swords. Each function takes the skeleton (undead.Dead) and hangs its pieces
on the right bones. Places are those of a person of 1.70 standing straight; `Dead.at` puts them where they are on this one."""
import math

import numpy as np

from undead import SIDES, V, rot, unit, unit_rows

TAU = 2 * math.pi


def ellipse(c, rx, ry, a):
    return V(c, float) + (math.sin(a) * rx, -math.cos(a) * ry, 0)


def rivet(b, kind, p, d, bone, r=0.0055):
    b.lathe(kind, p, d, [(r, 0), (r * 0.95, r * 0.5), (r * 0.55, r * 0.95), (0.0001, r * 1.1)], bone, 14, 5)


def holes(shape, seed, much):
    """Where a plate has been hit: a few ragged holes in its squares."""
    q = np.random.default_rng(seed)
    gone = np.zeros(shape, bool)
    jj, ii = np.mgrid[0:shape[0], 0:shape[1]]
    for _ in range(much):
        j, i, r = q.uniform(shape[0] * 0.2, shape[0] * 0.9), q.uniform(shape[1] * 0.1, shape[1] * 0.9), q.uniform(0.8, 2.0)
        gone |= ((jj - j) * 1.3) ** 2 + (ii - i) ** 2 < r * r * (0.5 + q.random(shape))
    return gone


def edge(b, kind, line, r, bone, closed=False):
    b.tube(kind, line, r, bone, 10, low=4, closed=closed)


def cuirass(b, seed=1, hits=2, kind="steel", trim="gold"):
    """Breast and back, laced at the sides, with room for the ribs."""
    on = lambda x: b.at("Chest", x)
    prof = [(1.075, 0.146, 0.128), (1.10, 0.143, 0.124), (1.14, 0.154, 0.142), (1.20, 0.170, 0.166), (1.27, 0.178, 0.172), (1.33, 0.176, 0.160), (1.38, 0.156, 0.134), (1.415, 0.112, 0.106)]
    z = np.linspace(prof[0][0], prof[-1][0], 22)
    rx, ry = (np.interp(z, [q[0] for q in prof], [q[k] for q in prof]) for k in (1, 2))
    for front in (True, False):
        A = np.linspace(-1.52, 1.52, 33) + (0 if front else math.pi)
        rows, gone = [], holes((len(z) - 1, 32), seed + front, hits)
        for j, h in enumerate(z):
            row = []
            for a in A:
                f = abs((a + math.pi) % TAU - math.pi) if front else abs(a - math.pi)
                keel = 0.013 * math.exp(-(f / 0.16) ** 2) * (1 if front else -0.5) + 0.006 * math.exp(-((f - 0.55) / 0.07) ** 2) * front     # a ridge down the middle, two flutes beside it
                row.append(on(ellipse((0, 0.030, h), rx[j] + keel, ry[j] + keel, a)))
            rows.append(row)
        rows = np.array(rows)
        arm = np.array([[z[j] > 1.305 and abs(abs((A[i] + A[i + 1]) / 2 - (0 if front else math.pi)) - 1.52) < 0.75 * ((z[j] - 1.305) / 0.11) ** 0.6 for i in range(32)] for j in range(len(z) - 1)])   # arm holes
        b.shell(kind, rows, 0.0032 * b.scale, "Chest", 0.0009, False, 1, gone | arm, few=1500)
        edge(b, trim, rows[0], 0.0050, "Chest"), edge(b, trim, rows[-1][8:25], 0.0055, "Chest")
        for i in range(2, 32, 4):
            if not gone[1, i]:
                rivet(b, trim, rows[2][i], unit(rows[2][i] - on((0, 0.03, z[2]))), "Chest", 0.0045)
        for h in (4, 9):                                      # straps from breast to back
            for i in (0, 32):
                p = rows[h][i]
                w = unit(np.cross((0, 0, 1), p - on((0, 0.03, z[h]))))
                if front:
                    b.shell("leather", [[p + w * u * 0.030 * (1 if i else -1) + unit(p - on((0, 0.03, z[h]))) * 0.004 + V((0, 0, e)) for u in (-0.8, 0.0, 0.8)] for e in (-0.011, 0.011)], 0.004, "Chest", 0.0008, False, 1)
                    rivet(b, trim, p - w * 0.018 * (1 if i else -1) + unit(p - on((0, 0.03, z[h]))) * 0.008, unit(p - on((0, 0.03, z[h]))), "Chest", 0.0050)
    for k, _ in SIDES:                                        # and over its shoulders
        line = [on((k * 0.080, y, h)) for y, h in ((-0.075, 1.405), (-0.045, 1.440), (0.0, 1.455), (0.045, 1.458), (0.090, 1.440), (0.125, 1.405))]
        b.shell("leather", [[p + V((e, 0, 0)) for p in line] for e in (-0.016, 0.016)], 0.005, "Chest", 0.001, False, 1)


def fauld(b, kind="steel", trim="gold", lames=3):
    """Bands round its hips, and a plate that hangs over each thigh."""
    A = np.linspace(0, TAU, 40, endpoint=False)
    for i in range(lames):
        z = 1.055 - 0.036 * i
        rows = [[b.at("Body", ellipse((0, 0.028, z - h), 0.150 + 0.012 * i + o, 0.124 + 0.012 * i + o, a)) for a in A] for h, o in ((-0.012, -0.003), (0.0, 0.0), (0.018, 0.004), (0.034, 0.007))]
        b.shell(kind, rows, 0.0030 * b.scale, "Body", 0.0008, True, 0)
        for a in range(1, 40, 5):
            rivet(b, trim, V(rows[1][a]), unit(V(rows[1][a]) - b.at("Body", (0, 0.028, z))), "Body", 0.0042)
    z = 1.055 - 0.036 * lames
    for k, s in SIDES:
        top, low = b.at("Body", (k * 0.105, -0.110, z)), b.at("Body", (k * 0.125, -0.165, z - 0.20))
        b.swing(f"HangTasset{s}", "Body", top, low, 0.03)
        rows = [[b.at("Body", (k * (0.105 + 0.010 * t) + 0.068 * (1 - 0.22 * t * t) * u, -0.118 - 0.045 * t + 0.045 * u * u, z + 0.012 - 0.215 * t - 0.012 * (1 - u * u) * (t > 0.95))) for u in np.linspace(-1, 1, 11)] for t in np.linspace(0, 1, 12)]
        b.shell(kind, rows, 0.0030 * b.scale, f"HangTasset{s}", 0.0009, False, 1, holes((11, 10), 5 + k, 1), few=360)
        edge(b, trim, rows[-1], 0.0042, f"HangTasset{s}")
        for u in (1, 9):
            rivet(b, trim, V(rows[1][u]), (0, -1, 0), f"HangTasset{s}", 0.0050)


def pauldrons(b, plates=4, size=0.098, kind="steel", trim="gold", spikes=0, only="LR"):
    S = b.scale
    for k, s in SIDES:
        if s not in only:
            continue
        c = b.J[f"Arm{s}_Upper"]
        out = unit((k * 0.72, 0.02, 0.70))
        for q in range(plates):                              # the top one is on the shoulder, the others go down its arm with it
            bone = f"Shoulder{s}" if q == 0 else f"Arm{s}_Upper"
            d = rot("Y", k * (-6 + 27 * q)) @ out
            x = unit(np.cross((0, 1, 0), d)) * k
            r, long = size * (1 - 0.085 * q) * S, (1.12, 0.92, 0.86, 0.82, 0.8)[q]
            rows = [[c + (d * math.cos(t * 1.02) + (x * math.cos(g) + V((0, 1, 0)) * math.sin(g) * long) * math.sin(t * 1.02)) * r * (1 + 0.035 * (t > 0.93)) for g in np.linspace(-1.95, 1.95, 27)] for t in np.linspace(0.14 if q == 0 else 0.45, 1.0, 9)]
            b.shell(kind, rows, 0.0032, bone, 0.0009, False, 1, holes((8, 26), 11 + q + k, int(q == 1)), few=560)
            edge(b, trim if q == 0 else kind, rows[-1], 0.0042, bone)
            for g in (3, 13, 23):
                rivet(b, trim, V(rows[6][g]), unit(V(rows[6][g]) - c), bone, 0.0060)
        for i in range(spikes):
            a = (i - (spikes - 1) / 2) * 0.55
            p = c + unit(out + V((0, a, 0))) * size * 1.02 * S
            w = unit(out + V((0, a * 0.8, 0.1)))
            b.tube(kind, [p - w * 0.01, p + w * 0.035, p + w * 0.085], [0.013, 0.0095, 0.0008], f"Shoulder{s}", 12, low=6)


def arms(b, kind="steel", trim="gold", only="LR", fingers=True):
    """Vambrace, elbow and gauntlet, open on the inside, where the straps are."""
    S = b.scale
    for k, s in SIDES:
        if s not in only:
            continue
        a, w = b.J[f"Arm{s}_Fore"], b.J[f"Arm{s}_Hand"]
        d = unit(w - a)
        long = np.linalg.norm(w - a)
        y = unit(V((0, 1.0, 0)) - d * d[1])                  # the back of the arm
        x = np.cross(d, y)
        rows = [[a + d * long * t + (y * math.cos(g) + x * math.sin(g)) * (0.041 - 0.010 * t + 0.004 * (t > 0.94)) * S for g in np.linspace(-2.2, 2.2, 21)] for t in np.linspace(0.16, 0.97, 13)]
        b.shell(kind, rows, 0.0028, f"Arm{s}_Fore", 0.0008, False, 1, holes((12, 20), 21 + k, 1), few=420)
        edge(b, trim, rows[0], 0.0036, f"Arm{s}_Fore"), edge(b, trim, rows[-1], 0.0036, f"Arm{s}_Fore")
        for t in (0.35, 0.72):
            b.tube("leather", [a + d * long * t + (y * math.cos(g) + x * math.sin(g)) * (0.040 - 0.010 * t) * S for g in np.linspace(1.9, TAU - 1.9, 10)], 0.0048, f"Arm{s}_Fore", 8, low=4)
        b.lathe(kind, a + y * 0.012 * S, unit(y + V((k * 0.25, 0, 0))), [(0.046 * S, -0.004), (0.045 * S, 0.004), (0.036 * S, 0.020), (0.018 * S, 0.032), (0.0001, 0.036)], f"Arm{s}_Fore", 30, 12)
        rivet(b, trim, a + y * (0.047 * S), y, f"Arm{s}_Fore", 0.0080)
        h, e = b.J[f"Arm{s}_Hand"], b.E[f"Arm{s}_Hand"]
        f1, f4 = b.J[f"Arm{s}_F1a"], b.J[f"Arm{s}_F4a"]
        n = unit(np.cross(f1 - h, f4 - h)) * k
        n = n if n @ y > 0 else -n
        rows = [[h * (1 - t) + (f1 * (1 - u) + f4 * u) * t + n * (0.018 + 0.006 * math.sin(math.pi * u)) * S + (f1 - f4) * 0.18 * (0.5 - u) for u in np.linspace(-0.1, 1.1, 9)] for t in np.linspace(0.12, 1.02, 7)]
        b.shell(kind, rows, 0.0024, f"Arm{s}_Hand", 0.0007, False, 1, few=160)
        edge(b, trim, rows[-1], 0.0030, f"Arm{s}_Hand")
        for q in range(5) if fingers else ():
            for part in "ab":
                p, z = b.J[f"Arm{s}_F{q}{part}"], b.E[f"Arm{s}_F{q}{part}"]
                g = unit(z - p)
                L = np.linalg.norm(z - p)
                for t in ((0.10, 0.52) if part == "a" else (0.05, 0.40)):
                    b.lathe(kind, p + g * L * t, g, [(0.0088 * S, 0), (0.0098 * S, 0.001), (0.0092 * S, L * 0.36), (0.0080 * S, L * 0.38)], f"Arm{s}_F{q}{part}", 14, 6)


def legs(b, kind="steel", trim="gold", only="LR"):
    S = b.scale
    for k, s in SIDES:
        if s not in only:
            continue
        a, w = b.J[f"{s}_Fore"] + (0, 0.022 * S, 0), b.J[f"{s}_Hand"]
        rows = [[a + (w - a) * t + V((math.sin(g), -math.cos(g), 0)) * (np.interp(t, (0.1, 0.35, 0.8, 0.95), (0.047, 0.050, 0.036, 0.044)) + 0.006 * math.exp(-(g / 0.14) ** 2)) * S + (0, 0.004, 0) for g in np.linspace(-2.0, 2.0, 21)] for t in np.linspace(0.10, 0.96, 15)]
        b.shell(kind, rows, 0.0030, f"{s}_Fore", 0.0008, False, 1, holes((14, 20), 31 + k, 1), few=480)
        edge(b, trim, rows[0], 0.0040, f"{s}_Fore"), edge(b, trim, rows[-1], 0.0040, f"{s}_Fore")
        b.lathe(kind, a + (0, -0.018 * S, 0.004), unit((k * 0.05, -1, 0.05)), [(0.058 * S, -0.012), (0.056 * S, 0.0), (0.046 * S, 0.020), (0.024 * S, 0.036), (0.0001, 0.041)], f"{s}_Fore", 32, 12)
        rivet(b, trim, a + (0, -0.060 * S, 0.006), (0, -1, 0), f"{s}_Fore", 0.0090)
        for t in (0.30, 0.66):
            r = np.interp(t, (0.1, 0.35, 0.8), (0.047, 0.050, 0.036)) * S
            b.tube("leather", [a + (w - a) * t + V((math.sin(g), -math.cos(g), 0)) * r for g in np.linspace(1.8, TAU - 1.8, 10)], 0.0050, f"{s}_Fore", 8, low=4)


def great_helm(b, kind="steel", trim="gold", horns=False):
    """A closed helm: a slit to see through, holes to breathe that nobody uses, a comb along the top."""
    on = lambda x: b.at("Head", x)
    A = np.linspace(-math.pi, math.pi, 84, endpoint=False)
    prof = [(1.468, 0.082, 0.100), (1.50, 0.082, 0.104), (1.56, 0.088, 0.116), (1.62, 0.090, 0.122), (1.67, 0.087, 0.118), (1.705, 0.074, 0.102), (1.728, 0.050, 0.072), (1.738, 0.020, 0.030), (1.740, 0.002, 0.003)]
    z = np.array(sorted({*np.linspace(1.468, 1.67, 31).round(4), *(q[0] for q in prof[5:]), 1.69, 1.718}))
    rx, ry = (np.interp(z, [q[0] for q in prof], [q[i] for q in prof]) for i in (1, 2))
    rows, gone = [], np.zeros((len(z) - 1, 84), bool)
    for j, h in enumerate(z):
        row = []
        for a in A:
            keel = (0.014 * math.exp(-(a / 0.13) ** 2) + 0.008 * math.exp(-((abs(a) - math.pi) / 0.2) ** 2)) * min(1, rx[j] / 0.05)
            row.append(on(ellipse((0, 0.018, h + 0.012 * min(1, max(0, 1.50 - h) / 0.03) * math.cos(a) * -1), rx[j], ry[j] + keel, a)))
        rows.append(row)
    for j in range(len(z) - 1):
        h = (z[j] + z[j + 1]) / 2
        for i, a in enumerate(A + math.pi / 84):
            f = abs(a)
            gone[j, i] = 0.10 < f < 0.95 and abs(h - 1.594 + 0.010 * f) < 0.0085 or f < 0.02 and 0 or (0.16 < f < 0.62 and 1.50 < h < 1.56 and (int(f / 0.075) + int(h / 0.0068 / 2)) % 2 == 0 and int(f / 0.0375) % 2 == 0)
    b.shell(kind, rows, 0.0034, "Head", 0.0008, True, 1, gone | (holes(gone.shape, 9, 1) & (z[:-1, None] > 1.63)), few=2600)
    edge(b, trim, rows[0], 0.0050, "Head", True)
    band = int(np.argmin(np.abs(z - 1.622)))
    edge(b, trim, [on(ellipse((0, 0.018, z[band]), rx[band] + 0.004, ry[band] + 0.004 + 0.014 * math.exp(-(a / 0.13) ** 2), a)) for a in A], 0.0042, "Head", True)
    for a in np.linspace(-math.pi, math.pi, 14, endpoint=False) + 0.2:
        p = on(ellipse((0, 0.018, 1.634), 0.0935, 0.1255, a))
        rivet(b, trim, p, unit(p - on((0, 0.018, 1.634))), "Head", 0.0042)
    b.tube(trim, [on((0, y, h)) for y, h in ((-0.118, 1.622), (-0.112, 1.672), (-0.082, 1.720), (-0.040, 1.750), (0.018, 1.763), (0.075, 1.755), (0.120, 1.720), (0.146, 1.662), (0.150, 1.60))], np.array((0.004, 0.006, 0.008, 0.009, 0.0095, 0.009, 0.008, 0.006, 0.003)), "Head", 12, low=6)
    for k in (-1, 1) if horns else ():
        p = on((k * 0.080, 0.004, 1.665))
        line = [p + V((k * x, y, h)) for x, y, h in ((-0.01, 0, 0), (0.030, -0.004, 0.010), (0.072, -0.012, 0.040), (0.096, -0.026, 0.092), (0.090, -0.046, 0.150), (0.066, -0.066, 0.196))]
        n = len(line) if k > 0 else 4                         # one is broken off
        b.tube("bone", line[:n], np.array((0.021, 0.020, 0.0165, 0.012, 0.007, 0.001))[:n], "Head", 16, low=8)
        b.lathe(trim, p + V((k * 0.008, 0, 0.002)), (k, -0.05, 0.3), [(0.027, -0.006), (0.028, 0.002), (0.0235, 0.012), (0.020, 0.012)], "Head", 24, 10)


def kettle_hat(b, kind="iron", trim="steel"):
    on = lambda x: b.at("Head", x)
    A = np.linspace(-math.pi, math.pi, 64, endpoint=False)
    tip = lambda x: V(x) + (0, 0, -0.16 * (x[1] - 0.018))
    q = np.random.default_rng(3)
    dent = q.normal(0, 0.0016, (9, 64))
    prof = [(1.640, 0.168, 0.186), (1.652, 0.140, 0.158), (1.664, 0.104, 0.122), (1.672, 0.088, 0.106), (1.690, 0.086, 0.104), (1.716, 0.078, 0.094), (1.738, 0.056, 0.070), (1.750, 0.026, 0.034), (1.753, 0.001, 0.002)]
    rows = [[on(tip(ellipse((0, 0.018, h + dent[j][i]), rx, ry, a))) for i, a in enumerate(A)] for j, (h, rx, ry) in enumerate(prof)]
    gone = np.zeros((8, 64), bool)
    gone[0, 9:15] = gone[1, 11:13] = True                     # a bite out of the brim
    b.shell(kind, rows, 0.0030, "Head", 0.0008, True, 1, gone, few=1100)
    edge(b, trim, rows[3], 0.0040, "Head", True)
    for i in range(0, 64, 7):
        rivet(b, trim, V(rows[4][i]), unit(V(rows[4][i]) - on((0, 0.018, 1.69))), "Head", 0.0046)
    for k in (-1, 1):
        b.tube("leather", [on((k * x, y, h)) for x, y, h in ((0.088, 0.0, 1.670), (0.083, -0.012, 1.60), (0.066, -0.030, 1.535), (0.034, -0.052, 1.492), (0.0, -0.060, 1.482))], 0.0046, "Head", 8, low=4)


def upright(b, s, thick, bone):
    """Things for its fist are made standing, x to its side, -y ahead of its knuckles turned round; `lay` puts them in."""
    g, lie = b.fist(s, thick)
    return g, lie, {k: len(v) for k, v in b.parts.items()}, bone


def sword(b, long=0.80, wide=0.026, grip=0.12, kind="steel", trim="gold", seed=4, guard=0.10, broken=0.0, side="R"):
    """Its edge eaten by rust and by other swords. Held where the guard is a thumb above the fist."""
    g, lie, first, _ = upright(b, side, 0.013, "Weapon")
    q = np.random.default_rng(seed)
    base = 0.055
    n = max(20, int(long / 0.012))
    h = np.linspace(0, long * (1 - broken), n)
    w = wide * np.interp(h / long, (0, 0.75, 0.93, 1.0), (1.0, 0.82, 0.55, 0.03))
    nick = lambda: 1 - np.clip(q.normal(-0.02, 0.055, n), 0, 0.30) * (h > 0.05)
    left, right = nick(), nick()
    sec = lambda j: [(0, w[j] * right[j]), (0.0026, w[j] * 0.55), (0.0034 - 0.0016 * (h[j] < long * 0.6), w[j] * 0.10), (0.0034 - 0.0016 * (h[j] < long * 0.6), -w[j] * 0.10), (0.0026, -w[j] * 0.55), (0, -w[j] * left[j]), (-0.0026, -w[j] * 0.55), (-0.0034 + 0.0016 * (h[j] < long * 0.6), -w[j] * 0.10), (-0.0034 + 0.0016 * (h[j] < long * 0.6), w[j] * 0.10), (-0.0026, w[j] * 0.55)]
    p = np.array([g + V((x, y, base + h[j])) for j in range(n) for x, y in sec(j)])
    f = [t for j in range(n - 1) for i in range(10) for t in ((j * 10 + i, j * 10 + (i + 1) % 10, j * 10 + 10 + (i + 1) % 10), (j * 10 + i, j * 10 + 10 + (i + 1) % 10, j * 10 + 10 + i))]
    f += [((n - 1) * 10, (n - 1) * 10 + i, (n - 1) * 10 + i + 1) for i in range(1, 9)]
    b.piece(kind, p, np.array(f), "Weapon", (p, np.array(f)))
    b.tube(trim, [g + V((0.0, y, base - 0.008 + 0.010 * abs(y / guard) ** 2)) for y in np.linspace(-guard, guard, 9)], np.interp(np.linspace(-1, 1, 9), (-1, -0.86, -0.7, 0, 0.7, 0.86, 1), (0.0040, 0.0115, 0.0070, 0.0105, 0.0070, 0.0115, 0.0040)), "Weapon", 12, low=6)
    low = base - 0.016 - grip
    b.tube("leather", [g + V((0, 0, z)) for z in np.linspace(base - 0.012, low, 12)], 0.0118 * (1 + 0.10 * np.sin(np.arange(12) * 2.2)), "Weapon", 12, low=6)
    b.lathe(trim, g + V((0, 0, low)), (0, 0, -1), [(0.010, 0), (0.0135, 0.003), (0.021, 0.012), (0.021, 0.022), (0.012, 0.032), (0.0001, 0.035)], "Weapon", 20, 8)
    b.rig.append(["Weapon", f"Arm{side}_Hand", g + V((0, 0, base)), g + V((0, 0, base + long * (1 - broken))), 0.012])
    b.J["Weapon"], b.E["Weapon"] = b.rig[-1][2], b.rig[-1][3]
    b.lay("Weapon", first, g, lie)


def spear(b, long=2.15, low=0.95, kind="iron"):
    g, lie, first, _ = upright(b, "R", 0.0145, "Weapon")
    z = np.linspace(-low, long - low, 26)
    q = np.random.default_rng(8)
    b.tube("wood", np.stack([g[0] + 0.004 * np.sin(2.3 * z), g[1] + 0.005 * np.sin(1.7 * z + 1), g[2] + z], 1), 0.0135 * (1 + 0.05 * q.normal(size=26)), "Weapon", 12, low=6)
    top = g + V((0, 0, long - low))
    b.lathe(kind, top + V((0, 0, -0.10)), (0, 0, 1), [(0.0165, 0), (0.0180, 0.004), (0.0165, 0.012), (0.0150, 0.10), (0.011, 0.14)], "Weapon", 20, 8)
    n = 18
    h = np.linspace(0, 0.30, n)
    w = np.interp(h / 0.30, (0, 0.18, 0.32, 0.7, 1), (0.010, 0.036, 0.040, 0.024, 0.001)) * (1 - np.clip(q.normal(-0.02, 0.05, n), 0, 0.25))
    p = np.array([top + V((x, y, 0.02 + h[j])) for j in range(n) for x, y in ((0, w[j]), (0.0068 * min(1, w[j] / 0.02), 0), (0, -w[j]), (-0.0068 * min(1, w[j] / 0.02), 0))])
    f = np.array([t for j in range(n - 1) for i in range(4) for t in ((j * 4 + i, j * 4 + (i + 1) % 4, j * 4 + 4 + (i + 1) % 4), (j * 4 + i, j * 4 + 4 + (i + 1) % 4, j * 4 + 4 + i))])
    b.piece(kind, p, f, "Weapon", (p, f))
    for k in (-1, 1):                                         # lugs
        b.tube(kind, [top + V((0, k * y, h)) for y, h in ((0.010, -0.03), (0.034, -0.026), (0.058, -0.010))], [0.008, 0.0065, 0.002], "Weapon", 8, low=5)
    b.tube("leather", [top + V((math.cos(t) * 0.0165, math.sin(t) * 0.0165, -0.13 - 0.0026 * t)) for t in np.linspace(0, 26, 90)], 0.0028, "Weapon", 6, low=3)
    b.lathe(kind, g + V((0, 0, -low + 0.03)), (0, 0, -1), [(0.0155, 0), (0.015, 0.03), (0.006, 0.06), (0.0001, 0.085)], "Weapon", 14, 6)
    b.rig.append(["Weapon", "ArmR_Hand", g, top + V((0, 0, 0.3)), 0.014])
    b.J["Weapon"], b.E["Weapon"] = b.rig[-1][2], b.rig[-1][3]
    b.lay("Weapon", first, g, lie)


def shield(b, r=0.34, seed=6, kind="iron", bite=True):
    """A round one of boards, held in the fist behind its boss; somebody has had a piece out of it."""
    import bpy
    from undead import tris_of, world
    g, lie, first, _ = upright(b, "L", 0.012, "Shield")
    g0 = g + V((0, 0.052, 0))                                 # in front of the knuckles
    q = np.random.default_rng(seed)
    bow = lambda x, z: 0.045 * (1 - (x * x + z * z) / (r * r))
    edges = np.linspace(-r, r, 7)
    hole = lambda x, z: bite and math.hypot(x - r * 0.80, z - r * 0.62) < 0.105 + 0.018 * math.sin(9 * math.atan2(z - r * 0.62, x - r * 0.80))
    for i in range(6):
        a, c = edges[i] + 0.0018, edges[i + 1] - 0.0018
        cols, rows_ = 7, 40
        zs = np.linspace(-1, 1, rows_)
        off = q.normal(0, 0.0016)
        pts, gone = [], np.zeros((rows_ - 1, cols - 1), bool)
        for t in zs:
            row = []
            for x in np.linspace(a, c, cols):
                z = t * math.sqrt(max(r * r - x * x, 0.0004))
                row.append(g0 + V((x, bow(x, z) + off, z)))
            pts.append(row)
        for j in range(rows_ - 1):
            for m in range(cols - 1):
                p = (V(pts[j][m]) + V(pts[j + 1][m + 1])) / 2 - g0
                gone[j, m] = hole(p[0], p[2]) or math.hypot(p[0], p[2]) < 0.055
        b.shell("wood", pts, 0.010, "Shield", 0.0012, False, 1, gone, few=260)
    ring = [t for t in np.linspace(0, TAU, 90, endpoint=False) if not hole(r * math.sin(t), r * math.cos(t))]
    start = next((i for i in range(len(ring)) if ring[i] - ring[i - 1] > 0.1), 0)
    line = [g0 + V((math.sin(t) * (r + 0.001), 0.003, math.cos(t) * (r + 0.001))) for t in ring[start:] + ring[:start]]
    b.shell(kind, [[p + unit((p - g0) * (1, 0, 1)) * o + V((0, y, 0)) for p in line] for y, o in ((-0.010, -0.014), (-0.010, 0.002), (0.008, 0.002), (0.008, -0.016))], 0.0024, "Shield", 0.0006, False, 0, few=700)
    b.lathe(kind, g0 + V((0, 0.040, 0)), (0, 1, 0), [(0.092, 0.0), (0.092, 0.004), (0.066, 0.007), (0.063, 0.022), (0.050, 0.044), (0.026, 0.058), (0.010, 0.062), (0.0001, 0.070)], "Shield", 40, 14)
    for t in np.linspace(0, TAU, 8, endpoint=False):
        rivet(b, kind, g0 + V((math.sin(t) * 0.079, 0.046, math.cos(t) * 0.079)), (0, 1, 0), "Shield", 0.0065)
    for t in np.linspace(0.2, TAU + 0.2, 14, endpoint=False):
        if not hole(math.sin(t) * (r - 0.02), math.cos(t) * (r - 0.02)):
            rivet(b, kind, g0 + V((math.sin(t) * (r - 0.007), 0.012, math.cos(t) * (r - 0.007))), (0, 1, 0), "Shield", 0.0055)
    for z in (-0.16, 0.16):
        b.shell(kind, [[g0 + V((x, bow(x, z) + 0.011, z + e)) for x in np.linspace(-0.27, 0.24 if z > 0 else 0.27, 13)] for e in (-0.012, 0.012)], 0.0026, "Shield", 0.0006, False, 0)
    b.tube("wood", [g + V((0, 0, z)) for z in np.linspace(-0.13, 0.13, 7)], 0.0115, "Shield", 10, low=6)
    for z in (-0.12, 0.12):
        b.tube(kind, [g + V((0, y, z)) for y in (-0.008, 0.02, 0.06, 0.085)], 0.0055, "Shield", 8, low=4)
    b.rig.append(["Shield", "ArmL_Hand", g0, g0 + V((0, 0, r)), 0.03])
    b.J["Shield"], b.E["Shield"] = b.rig[-1][2], b.rig[-1][3]
    b.lay("Shield", first, g, lie)


def belt(b, z=1.0, rx=0.150, ry=0.122, kind="leather", trim="gold", bone="Body"):
    A = np.linspace(0, TAU, 48, endpoint=False)
    at = lambda a, o, h: b.at(bone, ellipse((0, 0.028, z + h), rx + o, ry + o, a))
    b.shell(kind, [[at(a, 0.0, h) for a in A] for h in (-0.021, 0.021)], 0.005, bone, 0.001, True, 1)
    c = at(0.0, 0.010, 0.0)
    b.tube(trim, [c + V((x, -0.002, h)) for x, h in ((-0.026, -0.026), (0.026, -0.026), (0.026, 0.026), (-0.026, 0.026))], 0.0050, bone, 8, low=4, closed=True)
    b.tube(trim, [c + V((-0.026, -0.004, 0)), c + V((0.030, -0.006, 0.002))], 0.0036, bone, 8, low=4)
    for i in range(2, 46, 4):
        p = at(A[i], 0.006, 0)
        rivet(b, trim, p, unit(p - at(0, -0.122, 0)), bone, 0.0046)
    tail = [at(0.35, 0.010, -0.02), at(0.42, 0.016, -0.08), at(0.40, 0.024, -0.15)]
    b.swing("HangBelt", bone, tail[0], tail[-1], 0.01)
    b.shell(kind, [[p + V((e, 0, 0)) for p in tail] for e in (-0.016, 0.016)], 0.004, "HangBelt", 0.0008, False, 1)
