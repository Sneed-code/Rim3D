"""The Onlooker (docs/design/onlooker.md): something that only ever watched, until it was all eye and all mouth. It hangs in the air,
one great eye over a wide jaw, nine more on stalks that each look where they like. By rules, no picture of a living thing.

  python3 tools/monsters/onlooker.py <out.npz> [step] [--rough]"""
import math
import random
import sys

import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree

import sculpt
from sculpt import V, add, ball, begin, bend, bone, chain, cone, cut, frame, hard, mark, near, on_skin, save, sheet, step_of, tooth, tube, turned, unit

R = random.Random(9)
ROUGH = "--rough" in sys.argv
begin((-1.50, -1.02, 0.00), (1.50, 0.88, 2.46), step_of(sys.argv, 0.005))
MID = V((0, 0, 1.13))
EYE, EYE_R = MID + V((0, -0.335, 0.185)), 0.268
JAW = MID + V((0, -0.05, -0.335))                                          # the middle of the bite: mouth angles are seen from here
HINGE = MID + V((0, 0.10, -0.25))


def at(az, el, c=MID):
    """A direction: az in degrees from ahead to its left, el up."""
    a, e = math.radians(az), math.radians(el)
    return V((math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e)))


def flesh(line, rads, k):
    """A chain that melts into the body once, whole: link by link a wide `k` would blow it up like a sausage."""
    line = V(line, float)
    s, p = near(line.min(0) - max(rads), line.max(0) + max(rads), 0.03 + 2 * k)
    d = np.full(p.shape[:3], 9.0)
    for a, b, ra, rb in zip(line[:-1], line[1:], rads[:-1], rads[1:]):
        ab = b - a
        t = np.clip(((p - a) @ ab) / max(1e-9, ab @ ab), 0, 1)
        d = np.minimum(d, np.linalg.norm(p - a - t[..., None] * ab, axis=-1) - (ra + (rb - ra) * t))
    add(s, d, k)


# ---- the body: a skull with nothing under it ----
ball(MID + V((0, 0.05, 0.07)), (0.565, 0.545, 0.530), 0.05)
ball(MID + V((0, -0.10, -0.32)), (0.385, 0.400, 0.350), 0.20)             # the jaw hangs from it, narrower
ball(MID + V((0.01, -0.13, -0.53)), (0.255, 0.270, 0.200), 0.14)
ball(MID + V((0, 0.27, 0.14)), (0.42, 0.36, 0.40), 0.14)
for s in (-1, 1):
    ball(MID + V((0.335 * s, -0.10, -0.14)), (0.17, 0.23, 0.21), 0.12)    # the muscle that shuts it
    ball(MID + V((0.27 * s, 0.28, -0.06)), (0.25, 0.25, 0.27), 0.14)
    ball(MID + V((0.22 * s, 0.10, 0.44)), (0.23, 0.30, 0.17), 0.10)       # two halves to its crown, a furrow between
ball(MID + V((0, -0.20, 0.33)), (0.40, 0.27, 0.22), 0.14)                 # the brow is part of the skull
for s in (-1, 1):
    ball(MID + V((0.300 * s, -0.26, 0.12)), (0.17, 0.20, 0.24), 0.12)     # and so are the bones beside the eye
    ball(MID + V((0.215 * s, -0.375, -0.115)), (0.15, 0.130, 0.085), 0.08)       # cheeks
ball(MID + V((0, -0.42, -0.145)), (0.19, 0.12, 0.06), 0.06)
for k in range(9):                                                        # its spine, which only goes over the top and down the back
    o = at(180 + 7 * math.sin(k), 78 - 17 * k)
    ball(on_skin(MID, o, 0.95, -0.012), (0.052, 0.052, 0.044), 0.035)
r = random.Random(4)
for i in range(46):                                                       # lumps: nothing on it is quite round
    o = at(r.uniform(35, 325), r.uniform(-60, 88))
    q = r.uniform(0.04, 0.11)
    ball(on_skin(MID, o, 0.95, -q * 0.55), (q, q * r.uniform(0.7, 1.1), q * 0.8), 0.05, frame(o, (0.3, 0.2, 1)))

# ---- the eye: brow, two lids and the hole between them ----
SLANT = 0.115


def lid_way(P):
    """Where a point lies round the eye: 0 in the middle, 1 on the edge of the lids, and how far from the eye's middle."""
    q = P - EYE
    far = np.linalg.norm(q, axis=-1)
    u, v = np.arctan2(q[..., 0], -q[..., 1]), np.arcsin(np.clip(q[..., 2] / np.maximum(far, 1e-6), -1, 1))
    v = v + 0.10 * u * u - 0.02 - SLANT * u                               # its corners hang, one more than the other
    return ((np.abs(u) / 1.02) ** 1.9 + np.abs(v / np.where(v > 0, 0.40 + 0.11 * np.minimum(np.abs(u), 1.0), 0.53)) ** 1.9) ** (1 / 1.9), far, u, v


def lid_edge(a, far):
    u = 1.02 * math.copysign(abs(math.cos(a)) ** (2 / 1.9), math.cos(a))
    v = math.copysign(abs(math.sin(a)) ** (2 / 1.9), math.sin(a)) * (0.40 + 0.11 * abs(u) if math.sin(a) > 0 else 0.53)
    v = v - 0.10 * u * u + 0.02 + SLANT * u
    return EYE + V((math.sin(u) * math.cos(v), -math.cos(u) * math.cos(v), math.sin(v))) * far


ball(EYE, (EYE_R + 0.062,) * 3, 0.055)
BROW = [lid_edge(a, EYE_R + 0.082) + V((0, 0.020, 0.066 + 0.050 * math.cos(a) + 0.03 * abs(math.cos(a)))) for a in np.linspace(0.05, math.pi - 0.05, 17)]
flesh(BROW, [0.048 + 0.034 * math.sin(a) for a in np.linspace(0.05, math.pi - 0.05, 17)], 0.05)                                 # the brow, heavy and down on one side
flesh([p + V((0, 0.055, 0.085)) for p in BROW[2:-2]], [0.038] * 13, 0.05)
chain([lid_edge(a, EYE_R + 0.040) + V((0, 0.045, -0.055)) for a in np.linspace(math.pi + 0.3, 2 * math.pi - 0.3, 13)], 0.030, 0.05)                             # the bag under it
ball(EYE, (EYE_R + 0.007,) * 3, 0.004, op=cut)
S, P_ = near(EYE - 0.45, EYE + 0.45, 0)
g, far, u, v = lid_way(P_)
cut(S, np.where((far > EYE_R * 0.9) & (np.abs(u) < 1.7), (g - 1) * 0.125, 0.5), 0.010)
RIM = [lid_edge(a, EYE_R + 0.021) for a in np.linspace(0, 2 * math.pi, 49)]
chain(RIM, [0.0190 + 0.0030 * math.sin(5 * a) for a in np.linspace(0, 2 * math.pi, 49)], 0.010)
ball(EYE, (EYE_R + 0.0035,) * 3, 0.002, op=cut)
for s in (0.0, math.pi):                                                  # the wet corners
    c = lid_edge(s, EYE_R + 0.004)
    ball(c, (0.018, 0.014, 0.014), 0.010)
    mark("lids", c, 0.045)
for p in RIM:
    mark("lids", p, 0.036)

# ---- the mouth ----
MU, MH = 0.94, (0.325, 0.720)                                             # half as wide as this, open so far up and down


def mouth_way(P):
    q = P - JAW
    far = np.linalg.norm(q, axis=-1)
    u, v = np.arctan2(q[..., 0], -q[..., 1]), np.arcsin(np.clip(q[..., 2] / np.maximum(far, 1e-6), -1, 1))
    v = v + 0.13 - 0.10 * u * u + 0.09 * u ** 4                                           # its ends hang
    wide = np.sqrt(np.clip(1 - (u / MU) ** 2, 0, 1)) + 1e-3
    h = np.where(v > 0, MH[0], MH[1])
    return np.where(np.abs(u) < MU, np.maximum(np.abs(v) - h * wide ** 0.8, (np.abs(u) - MU) * 0.7), np.hypot(np.abs(u) - MU, v)), far, u, v


def lip(u, up, far):
    v = (MH[0] if up else -MH[1]) * max(0.0, 1 - (u / MU) ** 2) ** 0.4 - 0.13 + 0.10 * u * u - 0.09 * u ** 4
    return JAW + V((math.sin(u) * math.cos(v), -math.cos(u) * math.cos(v), math.sin(v))) * far


US = np.linspace(-MU, MU, 41)
LIPS = {up: [on_skin(JAW, lip(u, up, 1.0) - JAW, 0.80, 0.0) for u in US] for up in (True, False)}
DEEP = {up: [np.linalg.norm(p - JAW) for p in LIPS[up]] for up in LIPS}   # how far out the skin is, all along both lips
S, P_ = near(JAW + V((-0.55, -0.75, -0.48)), JAW + V((0.55, 0.10, 0.42)), 0)
g, far, u, v = mouth_way(P_)
cut(S, np.where(P_[..., 1] < JAW[1] - 0.02, np.maximum(g * 0.42, 0.17 - far), 0.5), 0.030)
ball(JAW + V((0, -0.10, -0.020)), (0.268, 0.275, 0.165), 0.03, op=cut)    # the hole behind it
chain([JAW + V((0, 0.02, 0.0)), JAW + V((0, 0.20, 0.02)), JAW + V((0, 0.34, -0.04))], (0.12, 0.085, 0.05), 0.04, op=cut)
for up in (True, False):
    line = [lip(u, up, d - 0.022) for u, d in zip(US, DEEP[up])]
    chain(line, [0.011 + 0.004 * math.sin(7 * u + up) + 0.002 * math.sin(17 * u) for u in US], 0.014)      # lips
    gum = [lip(u, up, d - 0.074) + V((0, 0, 0.012 if up else -0.012)) for u, d in zip(US[2:-2], DEEP[up][2:-2])]
    chain(gum, 0.030, 0.020)
    for p in line:
        mark("lips", p, 0.024)
    for p in gum:
        mark("gum", p, 0.042)
for i in range(60):
    mark("throat", JAW + V((R.uniform(-0.21, 0.21), R.uniform(-0.28, 0.12), R.uniform(-0.06, 0.06))), 0.115)
for i in range(7):                                                        # ribs over the roof of its mouth
    y = -0.30 + 0.055 * i
    chain([JAW + V((x, y + 0.5 * x * x, 0.112 - 0.75 * x * x)) for x in np.linspace(-0.18, 0.18, 11)], 0.008, 0.012)
TONGUE = bend([JAW + V(p) for p in ((0, 0.20, -0.115), (0, 0.06, -0.115), (0.004, -0.06, -0.095), (0.014, -0.135, -0.100), (0.020, -0.205, -0.120))], 6)
chain(TONGUE, np.interp(np.linspace(0, 1, len(TONGUE)), (0, 0.45, 0.8, 1), (0.100, 0.105, 0.082, 0.036)), 0.012, ((0, 0, 1), 0.46))
chain(TONGUE[3:-2] + V((0, 0, 0.052)), 0.005, 0.010, op=cut)
for p in TONGUE:
    mark("tongue", p + V((0, 0, 0.02)), 0.075)
TEETH = []


def fang(u, up, size, back=0.0, lean=0.0):
    i = float(np.interp(u, US, range(len(US))))
    d = float(np.interp(i, range(len(US)), DEEP[up])) - 0.062 - back
    p = lip(u, up, d) if up else lip(u, up, d + 0.020) + V((0, 0, 0.022))
    out = unit((p - JAW) * (1, 1, 0))
    way = unit(V((0, 0, -1 if up else 1)) + out * (0.20 if up else 0.30) + np.cross((0, 0, 1), out) * (lean - 0.16 * u))
    side = unit(np.cross(out, way))
    root = p - way * 0.012
    ball(root - way * 0.004, (size * 0.25 + 0.006,) * 3, 0.012)           # the gum stands up round it
    if (np.cross(way, side) @ out) < 0:
        side = -side
    tooth(root, way, side, size, size * 0.165 + 0.0035, size * 0.145 + 0.0035, "fang", "" if up else "Jaw", hook=-R.uniform(0.10, 0.22), n=12)
    TEETH.append((root + way * size * 0.96, way, up, size))


for up, n in ((True, 13), (False, 11)):
    for i in range(n):
        u = (i + 0.5 - n / 2) / (n / 2) * 0.90 * MU + R.uniform(-0.018, 0.018)
        big = 1 - 0.50 * abs(u / MU) ** 1.6
        size = (0.178 if up else 0.172) * big * R.choice((1.12, 1.0, 0.9, 0.78, 0.62, 0.95))
        fang(u, up, size, lean=R.uniform(-0.24, 0.24))
        if abs(u) < 0.70 and i % 3 != 1:                                       # a second row coming up behind
            fang(u + 0.045, up, (0.178 if up else 0.150) * R.uniform(0.34, 0.60), 0.046, R.uniform(-0.2, 0.2))

# ---- gills behind the cheeks: it breathes with its whole body ----
GILLS = {}
for s, name in ((1, "L"), (-1, "R")):
    for k in range(4):
        az = 104 + 10 * k
        line = [on_skin(MID, at(s * (az + 5 * math.cos(e / 22)), e - 9), 0.95, 0.004) for e in np.linspace(-24 + 3 * k, 26 - 3 * k, 13)]
        chain([p + unit(p - MID) * 0.006 for p in line], [0.004 + 0.012 * math.sin(a) for a in np.linspace(0.2, 2.94, 13)], 0.016, op=cut)
        ridge = [p + turned(unit(p - MID), (0, 0, 1), -s * 0.0) * 0.004 + np.cross((0, 0, 1), unit(p - MID)) * -s * 0.026 for p in line]
        chain(ridge, [0.010 + 0.014 * math.sin(a) for a in np.linspace(0.2, 2.94, 13)], 0.018)
        for p in line:
            mark("gill", p, 0.020)
    GILLS[name] = on_skin(MID, at(s * 120, -9), 0.95, 0.0)

# ---- horns, and the skin that hangs in points where a chin would be ----
def horn(base, way, long, wide, over, seed, bone_=""):
    """Grown in rings, split along its length, worn at the tip; `over`: the way it bends."""
    q = random.Random(seed)
    way, over = unit(way), V(over, float)
    rows, n = 17, 18
    x = unit(np.cross(way, (0.31, 0.2, 0.9)))
    pts, tip = [], None
    ph = [q.uniform(0, 6.28) for _ in range(4)]
    for j in range(rows):
        t = j / (rows - 1)
        c = V(base) + way * long * t + over * long * t * t * 0.5
        d = unit(way + over * t)
        x = unit(x - d * (x @ d))
        y = np.cross(d, x)
        w = wide * ((1 - t) ** 0.80 * 0.97 + 0.03) * (1 + 0.05 * math.sin(26 * t + ph[0]) * (1 - t) + (0.10 * (1 - t) ** 6))
        for a in np.linspace(0, 2 * math.pi, n, endpoint=False):
            rib = 1 + (0.055 * math.sin(5 * a + ph[1] + 1.5 * t) + 0.035 * math.sin(9 * a + ph[2])) * (1 - 0.6 * t)
            pts.append(c + (x * math.cos(a) + y * math.sin(a) * 0.86) * w * rib)
    hard("horn", pts, [(j * n + k, j * n + (k + 1) % n, j * n + n + (k + 1) % n, j * n + n + k) for j in range(rows - 1) for k in range(n)]
         + [((rows - 1) * n + k, (rows - 1) * n + (k + 1) % n, (rows - 1) * n + (k + 2) % n) for k in range(1)], bone_)


HORNS = [(-38, 52, .235, .046), (6, 73, .250, .050), (33, 58, .180, .040), (-14, 60, .120, .026), (17, 66, .100, .022), (-52, 34, .200, .040), (54, 37, .190, .040), (-66, 14, .160, .034), (68, 16, .175, .036),
         (-27, 66, .090, .022), (45, 50, .090, .022), (-72, 40, .110, .026), (74, 44, .120, .028), (-84, -6, .130, .030), (83, -7, .120, .028), (-64, -2, .080, .020), (64, 1, .085, .021),
         (180, 62, .200, .044), (172, 38, .180, .042), (188, 14, .160, .038), (176, -12, .140, .034), (140, 50, .130, .030), (-140, 46, .140, .032), (120, 66, .110, .026), (-118, 64, .120, .028),
         (150, 18, .110, .028), (-152, 20, .110, .028), (142, -32, .120, .028), (-146, -30, .115, .028), (-100, 30, .090, .022), (102, 28, .090, .022)]
HORNS += [(-20, 40, .100, .026), (24, 44, .120, .028), (-47, 60, .085, .022), (60, 56, .100, .024), (-58, 20, .080, .020), (57, 22, .085, .022), (-92, 12, .110, .026), (94, 10, .105, .026), (-76, -20, .090, .022), (76, -22, .095, .022), (165, 78, .130, .032), (-160, 42, .150, .034), (158, 34, .140, .032)]
HORN_AT = []
for i, (az, el, long, wide) in enumerate(HORNS):
    o = at(az, el)
    long, wide = long * 1.42, wide * 1.62
    p = on_skin(MID, o, 0.95, 0.0)
    back = V((0, 0.55, 0.15)) if abs(az) < 100 else V((0, 0.2, -0.45))
    way = unit(o + back * 0.45)
    ball(p - o * wide * 0.35, (wide * 1.75, wide * 1.75, wide * 1.25), 0.040, frame(o, (0.2, 0.1, 1)))
    cone(p, p + way * wide * 0.95, wide * 1.36, wide * 1.10, 0.022)       # it comes up through the skin, which is thick there
    horn(p + way * wide * 0.10 - o * 0.012, way, long, wide, back * 0.9 + V((R.uniform(-.15, .15), 0, R.uniform(-.15, .15))), 40 + i)
    HORN_AT.append((p, wide))
    mark("root", p + way * wide * 0.6, wide * 1.9)

DRIPS = []
r = random.Random(12)
for az, el, long in [(-34, -57, .22), (-14, -66, .27), (9, -61, .30), (30, -60, .20), (-52, -46, .17), (50, -45, .19), (-72, -30, .20), (71, -29, .18), (-88, -40, .16), (90, -42, .17), (-66, -58, .15), (68, -60, .16),
                     (-22, -44, .15), (20, -46, .16), (0, -82, .20), (-40, -76, .16), (42, -78, .17), (118, -48, .17), (-120, -46, .16), (150, -52, .19), (-154, -54, .18), (180, -62, .17), (100, -66, .14), (-102, -68, .15), (180, -36, .14)]:
    o = at(az, el)
    p = on_skin(MID, o, 0.95, -0.02)
    way = unit(o * V((1, 1, 0.5)) * 0.55 + V((0, 0.10, -0.85)))
    line = bend([p - way * 0.03, p + way * long * 0.30 + o * 0.012, p + way * long * 0.62, p + way * long * 0.80 + V((0, 0, -0.01))], 5)
    flesh(line, np.linspace(1, 0, len(line)) ** 2.0 * (0.048 + 0.13 * long) + 0.0085, 0.046)
    for s in (-1, 1):                                                     # the skin runs down to it in folds
        side = unit(np.cross(way, o)) * s
        cone(p + side * 0.085 + V((0, 0, 0.040)), p + way * long * 0.45, 0.011, 0.006, 0.030)
    w = 0.0150 + 0.050 * long
    cone(line[-10], line[-4], w * 1.70, w * 1.02, 0.030)                  # the skin runs out onto it, thinner and thinner
    horn(line[-8], unit(line[-1] - line[-8]), long * 1.20, w, V((0, r.uniform(-.1, .25), -0.1)), 90 + len(DRIPS))
    DRIPS.append((az % 360, el, p, way, long))
    mark("tan", p + way * long * 0.4, 0.14)
ringed = sorted(d for d in DRIPS if d[1] > -70)
for a, b in zip(ringed, ringed[1:] + ringed[:1]):                         # and it hangs in rags from one to the next
    if (b[0] - a[0]) % 360 > 45 or np.linalg.norm(a[2] - b[2]) > 0.34:
        continue
    q = np.linspace(0, 1, 9)[:, None]
    top = a[2] * (1 - q) + b[2] * q
    low = (a[2] + a[3] * a[4] * 0.62) * (1 - q) + (b[2] + b[3] * b[4] * 0.62) * q
    low = low + (top - low) * (4 * q * (1 - q)) ** 0.7 * (0.62 + 0.12 * np.sin(9 * q + a[0]))
    sheet(np.stack([top, (top + low) / 2 + V((0, 0.006, 0)), low]), 0.0085, 0.022)
for s in (-1, 1):                                                         # tusks of skin at the corners of the mouth
    for k, (u, up, long) in enumerate(((0.80, True, .135), (0.60, True, .080), (0.94, False, .12))):
        p = on_skin(JAW, lip(min(u, 0.83) * s, up, 1.0) + V((0.05 * s * k, 0, 0.055 if up else -0.05)) - JAW, 0.9, -0.012)
        way = unit(unit(p - MID) * 0.35 + V((0.12 * s, -0.10, -1)))
        chain([p, p + way * long * 0.5, p + way * long * 0.8], (0.036, 0.018, 0.009), 0.035)
        horn(p + way * long * 0.52, way, long * 0.62, 0.0125, V((0, -0.1, 0)), 130 + k)
        mark("tan", p + way * long * 0.5, 0.07)

# ---- nine stalks ----
STALKS = [("A", (0.33, -0.42, 0.90), (30, 58), 0.080, (0.10, 0.10, 0.02)), ("B", (0.86, -0.22, 0.98), (58, 46), 0.112, (0.05, 0.10, -0.17)), ("C", (1.02, -0.50, 0.44), (80, 27), 0.084, (0.02, 0.12, 0.17)),
          ("D", (1.32, -0.30, 0.02), (90, 5), 0.106, (-0.04, 0.10, 0.20)), ("E", (0.80, -0.56, -0.50), (86, -20), 0.074, (0.17, 0.10, -0.02)),
          ("F", (-0.24, -0.34, 1.16), (-16, 64), 0.108, (-0.15, 0.12, -0.02)), ("G", (-0.70, -0.44, 0.78), (-54, 50), 0.078, (-0.05, 0.12, 0.17)), ("H", (-1.30, -0.16, 0.60), (-80, 30), 0.114, (0.06, 0.10, -0.15)),
          ("I", (-0.98, -0.56, -0.20), (-90, 0), 0.090, (-0.10, 0.13, 0.17))]                                      # name, where it ends, where it starts, how thick, which way it sags
LINES, EYES = {}, {"Eye": (EYE, V((0, -1.0, 0.0)), EYE_R)}
for i, (n, end, (az, el), thick, sag) in enumerate(STALKS):
    r = random.Random(60 + i)
    o = at(az * 1.12, el)
    a, e = on_skin(MID, o, 0.95, -0.055), MID + V(end)
    look = unit(V((0, -1, 0)) + (e - MID) * V((0.22, 0, 0.12)) + V([r.uniform(-.08, .08) for _ in range(3)]))
    long = np.linalg.norm(e - a)
    kink = unit(np.cross(e - a, look)) * r.uniform(-0.05, 0.05)
    line = bend([a, a + o * long * 0.30 + V((0, 0.06, 0.055)), (a + e) / 2 + V(sag) * (0.68, 1, 0.68) + kink, e - look * 0.150 + V((0, 0.02, 0.035)) + (a - e) * 0.10, e - look * 0.050], 9)
    t = np.linspace(0, 1, len(line))
    rad = thick * np.interp(t, (0, 0.10, 0.35, 0.72, 0.90, 1), (1.18, 0.84, 0.64, 0.48, 0.50, 0.60)) * (1 + 0.10 * np.sin(t * r.uniform(9, 16) + i) + 0.05 * np.sin(t * 31 + 2 * i))
    chain(line, rad, 0.018)
    ball(a + o * 0.03, (thick * 1.38,) * 3, 0.060)
    for k in range(3):                                                    # sinews that hold it up
        w = unit(np.cross(o, (0.2, 0.1, 1.0)) * math.cos(2.1 * k + i) + V((0, 0, 1)) * math.sin(2.1 * k + i))
        cone(a + w * thick * 1.25 - o * 0.02, line[9] + w * thick * 0.42, 0.018, 0.009, 0.030)
    for k in range(4):                                                    # cords under its skin, that wind round it
        g = t[4:-4]
        T_ = np.gradient(line, axis=0)[4:-4]
        x_ = np.cross(T_, (0.3, 0.2, 0.9))
        x_ /= np.linalg.norm(x_, axis=1, keepdims=True)
        y_ = np.cross(T_, x_) / np.linalg.norm(T_, axis=1, keepdims=True)
        w = k * 1.57 + g * r.uniform(-2.5, 2.5)
        chain(line[4:-4] + (x_ * np.cos(w)[:, None] + y_ * np.sin(w)[:, None]) * rad[4:-4, None] * 0.86, rad[4:-4] * 0.24, 0.010)
    er = 0.0600 * (0.55 + 0.45 * thick / 0.092) * (0.95 + 0.10 * r.random())
    c = e
    ball(c - look * 0.012, (er * 1.42,) * 3, 0.030)                      # the bulb
    for k in range(9):
        g = k * 2.4 + i
        d = unit(frame(look, (0, 0, 1)) @ V((math.cos(g), math.sin(g), r.uniform(-0.9, 0.15))))
        ball(c - look * 0.012 + d * er * 1.30, (er * r.uniform(0.28, 0.48),) * 3, 0.018)
    T = frame(look, (0, 0, 1))
    ball(c, (er + 0.003,) * 3, 0.002, op=cut)
    chain([c + look * er * 0.75, c + look * er * 2.2], (er * 0.80, er * 1.25), 0.007, op=cut)                      # how far its lids are open
    ring = [c + (T[:, 0] * math.cos(g) * 1.02 + T[:, 1] * math.sin(g) * (0.93 if math.sin(g) > 0 else 1.0)) * er * 0.90 + look * er * 0.62 for g in np.linspace(0, 2 * math.pi, 25)]
    chain(ring, [er * (0.17 + 0.02 * math.sin(3 * g + i)) for g in range(25)], 0.006)
    ball(c, (er + 0.0018,) * 3, 0.001, op=cut)
    for p in ring:
        mark("lids", p, er * 0.30)
    mark("bulb", c, er * 2.0)
    LINES[n], EYES[f"Stalk{n}_Eye"] = (line, rad), (c, look, er)
    # its bones: five down its length, the bulb, the eye, the lid
    J = [line[int(round(q * (len(line) - 1)))] for q in (0, 0.22, 0.42, 0.62, 0.82, 1.0)]
    for k in range(5):
        w = thick * (0.95, 0.70, 0.60, 0.54, 0.56)[k]
        bone(f"Stalk{n}_{k + 1}", f"Stalk{n}_{k}" if k else "Body", J[k], J[k + 1], w, w * 0.92, 0.050 if k else 0.045)
    bone(f"Stalk{n}_Head", f"Stalk{n}_5", J[5], c + look * er * 0.5, er * 1.2, er * 1.25, 0.022)
    bone(f"Stalk{n}_Eye", f"Stalk{n}_Head", c, c + look * er * 0.4, er * 0.5, er * 0.5, 0.004)
    bone(f"Stalk{n}_Lid", f"Stalk{n}_Head", c + T[:, 1] * er * 0.2, c + T[:, 1] * er * 0.5, er * 0.2, er * 0.2, 0.004)

# ---- the eyes themselves ----
LOCAL = []


def globe(c, look, er, bone_, n=64, m=44):
    """An eyeball with its clear bulge in front. Its paint needs to know where on it a point lies: LOCAL, in radii."""
    T = frame(look, (0, 0, 1))
    pts = []
    for j in range(m):
        a = math.pi * (j / (m - 1)) ** 1.25 if j else 0.0
        for k in range(n):
            g = 2 * math.pi * k / n
            q = V((math.sin(a) * math.cos(g), math.sin(a) * math.sin(g), math.cos(a)))
            up = 0.085 * max(0.0, 1 - (a / 0.70) ** 2) ** 0.9             # the cornea
            LOCAL.append(q)
            pts.append(c + T @ q * er * (1 + up))
    hard("eye", pts, [(j * n + k, j * n + (k + 1) % n, j * n + n + (k + 1) % n, j * n + n + k) for j in range(m - 1) for k in range(n)], bone_)


for name, (c, look, er) in EYES.items():
    globe(c, look, er, name, *((96, 64) if name == "Eye" else (48, 32)))

# ---- spit, hanging where it would ----
r = random.Random(77)
for p, way, up, size in TEETH:
    if up and size > 0.055 and r.random() < 0.85:
        long = r.choice((0.025, 0.05, 0.09, 0.14))
        line = [p + V((0, 0, 0.016)) + V((0.0020 * math.sin(4 * t + size * 90), 0, -long * t)) for t in np.linspace(0, 1, 9)]
        tube("spit", line, 0.0034, 7, "", 0.28)
        sculpt.lathe("spit", line[-1] + V((0, 0, 0.006)), (0, 0, -1), [(0.0006, 0), (0.0022, 0.004), (0.0036, 0.009), (0.0030, 0.0130), (0.0004, 0.0150)], 8, "")

# ---- the skeleton of the rest ----
bone("Body", "", MID + V((0, 0.20, 0)), MID + V((0, -0.05, 0.05)), 0.50, 0.48, 0.05)
bone("Jaw", "Body", HINGE, HINGE + V((0, -0.35, -0.32)), 0.10, 0.10, 0.05)
bone("Eye", "Body", EYE, EYE + V((0, -0.10, 0)), 0.02, 0.02, 0.004)
for n, z in (("LidU", 0.08), ("LidD", -0.08), ("Brow", 0.24)):
    bone(n, "Body", EYE + V((0, 0, z)), EYE + V((0, -0.05, z)), 0.01, 0.01, 0.004)
for s, n in ((1, "L"), (-1, "R")):
    bone(f"Gill{n}", "Body", GILLS[n], GILLS[n] + unit(GILLS[n] - MID) * 0.03, 0.01, 0.01, 0.004)
K = [TONGUE[int(q * (len(TONGUE) - 1))] for q in (0.0, 0.36, 0.68, 1.0)]
for k in range(3):
    bone(f"Tongue{k + 1}", f"Tongue{k}" if k else "Jaw", K[k], K[k + 1], 0.045, 0.040, 0.03)


# ---- its hide: scales, folds and rings, by where they are ----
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


def scales(P, gap, seed, stretch=0.25):
    """Plates `gap` apart: 0 in the crack, 1 on top; and a number of its own for each."""
    q = np.random.RandomState(seed)
    W = P + np.stack([noise(P, gap * 3, seed + k, 2) for k in range(3)], 1) * gap * stretch
    pick = W[q.choice(len(W), min(len(W), 240000), replace=False)]
    seeds = pick[np.unique(np.floor(pick / gap).astype(int) @ (1, 1009, 1018081), return_index=True)[1]]
    d, i = cKDTree(seeds).query(W, k=2, workers=-1)
    return np.clip((d[:, 1] - d[:, 0]) / gap, 0, 1), q.uniform(0, 1, len(seeds))[i[:, 0]]


def hide(P, N, M):
    g, far, eu, ev = lid_way(P)
    eye_side = (P[:, 1] < EYE[1] + 0.12) & (far < 0.50)
    round_eye = np.where(eye_side, g, 9.0)
    mg, mfar, mu, mv = mouth_way(P)
    front = step(-P[:, 1] + MID[1], 0.05, 0.30)
    mg = np.where(P[:, 1] < JAW[1], mg, 1.5)
    sill = np.where(mv > -0.13, np.interp(mu, US, DEEP[True]), np.interp(mu, US, DEEP[False])) - mfar     # how far behind the lips
    inner = step(sill, 0.012, 0.045) * np.clip(np.maximum.reduce([M["throat"], M["gum"], M["tongue"] * (mfar < 0.42)]) * 1.4, 0, 1) * (mfar < 0.60)
    in_mouth = np.maximum(inner, step(-mg, -0.02, 0.06) * step(sill, 0.012, 0.045) * (mfar < 0.7) * front)
    # the stalks: which one, how far along it, how far from its middle
    stalk, along, ring = np.zeros(len(P)), np.zeros(len(P)), np.full(len(P), 9.0)
    for n, (line, rad) in LINES.items():
        d, i = cKDTree(line).query(P, distance_upper_bound=0.16, workers=-1)
        ok = np.isfinite(d) & (d < ring)
        seg = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))]
        tan = np.gradient(line, axis=0)
        tan /= np.linalg.norm(tan, axis=1, keepdims=True)
        j = i[ok]
        along[ok] = seg[j] + ((P[ok] - line[j]) * tan[j]).sum(1)
        ring[ok] = d[ok]
        stalk[ok] = step(seg[j], 0.04, 0.13)
    bulb = np.clip(M["bulb"] * 1.5, 0, 1) * (stalk > 0)
    lids = np.clip(M["lids"] * 1.3, 0, 1)
    face = np.clip(np.maximum(step(-round_eye, -1.75, -1.15), step(-mg, -0.42, -0.05) * front) + 0.7 * step(MID[2] - P[:, 2], 0.10, 0.40), 0, 1) * (1 - stalk)
    face = np.clip(face + 0.25 * noise(P, 0.10, 3), 0, 1)
    crust = (1 - face) * (1 - stalk * 0.75) * (1 - in_mouth)
    out = 0.012 * noise(P, 0.16, 5) * (1 - lids) * (1 - in_mouth)
    big, tone = scales(P, 0.060, 21)
    small, tone2 = scales(P, 0.021, 22)
    fine, _ = scales(P, 0.0100, 23)
    dome = lambda c, w: np.sqrt(np.clip(c / w, 0, 1))
    out += crust * ((dome(big, 0.55) - 0.6) * (0.0065 + 0.004 * tone) + (dome(small, 0.5) - 0.6) * 0.0032)
    out += crust * 0.010 * np.clip(noise(P, 0.045, 7), 0, 1) ** 1.5
    out += (dome(fine, 0.5) - 0.6) * 0.0011 * (1 - in_mouth) * (1 - lids) * (0.5 + 0.5 * step(noise(P, 0.12, 8), -0.2, 0.2))
    # folds run round the eye and out from the mouth, deeper the nearer
    warp = noise(P, 0.07, 9) * 0.10 + noise(P, 0.22, 10) * 0.13
    ridge = lambda x: 1 - np.abs(((x % 1) * 2 - 1)) ** 1.6
    e = step(-round_eye, -2.05, -1.12) * step(round_eye, 1.03, 1.16) * (1 - in_mouth)
    out += e * (ridge((round_eye + warp) / 0.150) - 0.6) * 0.0085 + e * (ridge((round_eye + warp * 1.6) / 0.047) - 0.6) * 0.0024
    m = step(-mg, -0.36, -0.04) * front * (1 - in_mouth) * (1 - step(-round_eye, -1.5, -1.2))
    out += m * (ridge((mu + warp * 0.55 + 0.25 * mg * np.sign(mu)) / 0.115) - 0.6) * 0.0100 + m * (ridge((mu + warp * 0.8) / 0.036) - 0.6) * 0.0026
    # rings round the stalks, never quite closed
    q = along + 0.020 * noise(P, 0.05, 11) + 0.035 * noise(P, 0.13, 12)
    s = stalk * (1 - bulb)
    much = step(noise(P, 0.11, 18), -0.45, 0.35)
    out += s * ((ridge(q / 0.031) - 0.6) * 0.0052 * much + (ridge(q / 0.0095 + 0.3) - 0.6) * 0.0016 * much + (1 - much) * (dome(small, 0.5) - 0.6) * 0.0040)
    out += bulb * (1 - lids) * ((dome(small, 0.5) - 0.6) * 0.0022 + 0.004 * noise(P, 0.03, 13))
    # veins under thin skin, and warts
    thin = np.clip(face + bulb + 0.5 * stalk, 0, 1) * (1 - in_mouth)
    vein = np.clip(1 - np.abs(noise(P, 0.085, 14, 2)) / 0.030, 0, 1) * step(noise(P, 0.25, 15), -0.05, 0.12)
    out += thin * vein * 0.0032 * (1 - lids)
    out += inner * (0.0022 * noise(P, 0.018, 16) + (dome(fine, 0.6) - 0.6) * 0.0012)
    wart = step(noise(P, 0.030, 17, 1), 0.42, 0.95)
    out += wart * 0.0065 * (1 - in_mouth) * (1 - lids)
    out *= 1 - 0.85 * np.clip(M["gill"] * 1.2, 0, 1)
    out[(far < EYE_R + 0.012) | (lids > 0.75)] *= 0.25
    crack = np.clip(crust * (1 - dome(big, 0.28)) + crust * 0.6 * (1 - dome(small, 0.30)) + e * np.clip(0.45 - ridge((round_eye + warp) / 0.150), 0, 1) * 1.6 + m * np.clip(0.45 - ridge((mu + warp * 0.55 + 0.25 * mg * np.sign(mu)) / 0.115), 0, 1) * 1.6 + s * much * np.clip(0.5 - ridge(q / 0.031), 0, 1) * 1.2, 0, 1)
    # who holds what: the lids turn about the eye, the jaw about its hinge
    near_eye = step(-round_eye, -1.80, -1.02) * step(EYE_R + 0.14 - far, 0.0, 0.05)
    hold = {"HOLD_LidU": near_eye * step(ev, -0.03, 0.10), "HOLD_LidD": near_eye * step(-ev, -0.03, 0.10)}
    brow = np.exp(-((P[:, 2] - EYE[2] - 0.31) / 0.11) ** 2) * step(-P[:, 1], 0.12, 0.34) * step(0.36 - np.abs(P[:, 0]), 0, 0.2) * (1 - near_eye)
    hold["HOLD_Brow"] = brow * 0.9
    low = step(-mv, -0.05, 0.10) * (1 - stalk)
    ang = np.arctan2(HINGE[2] - P[:, 2], HINGE[1] - P[:, 1])              # under the line from the hinge to the bite
    body = step(ang, 0.10, 0.62) * step(HINGE[1] + 0.20 - P[:, 1], 0.0, 0.24)
    t = step(-mg, -0.02, 0.04)
    hold["HOLD_Jaw"] = np.where((mfar < 0.75) & (np.abs(mu) < MU * 1.02) & (P[:, 1] < JAW[1] + 0.05), np.maximum(low * step(MU * 1.02 - np.abs(mu), 0, 0.10), body * low), body * low)
    roof = (mfar < 0.40) & (P[:, 2] > JAW[2] + 0.02)
    hold["HOLD_Jaw"][roof] = 0
    for k in (1, 2, 3):
        a, b = K[k - 1], K[k]
        w = np.clip(((P - a) @ (b - a)) / ((b - a) @ (b - a)), -0.5, 1.5)
        hold[f"HOLD_Tongue{k}"] = step(M["tongue"], 0.30, 0.62) * np.clip(1.5 - np.abs(w - 0.5) * 1.0 - 0.5, 0, 1) ** 2 * (mfar < 0.40)
    for s_, n in ((1, "L"), (-1, "R")):
        hold[f"HOLD_Gill{n}"] = step(0.20 - np.linalg.norm(P - GILLS[n], axis=1), 0.0, 0.14) * (1 - stalk)
    for n, (c, look, er) in EYES.items():
        if n != "Eye":
            q_ = (P - c) @ frame(look, (0, 0, 1))
            hold[n.replace("_Eye", "_Lid")] = 0 * ring                    # filled below
            hold["HOLD_" + n.replace("_Eye", "_Lid")] = step(q_[:, 1] / er, 0.05, 0.45) * step(q_[:, 2] / er, 0.0, 0.5) * (np.linalg.norm(q_, axis=1) < er * 1.42)
            del hold[n.replace("_Eye", "_Lid")]
    return out, {"face": face, "crust": crust, "crack": crack, "tone": tone, "stalk": stalk, "vein": thin * vein, "in": in_mouth, "bulb": bulb, "wart": wart * (1 - in_mouth) * (1 - lids), **hold}


L = V(LOCAL, np.float32)
save(sys.argv[1], ("lids", "lips", "gum", "throat", "tongue", "gill", "root", "tan", "bulb"), fine=hide, splits=0 if ROUGH else 1, legs=(),
     eyes=[f"{n}" for n in EYES], eye_at=V([e[0] for e in EYES.values()], np.float32), eye_look=V([e[1] for e in EYES.values()], np.float32), eye_size=V([e[2] for e in EYES.values()], np.float32),
     hinge_at=HINGE.astype(np.float32), H_horn_M_t=np.concatenate([np.repeat(np.linspace(0, 1, 17), 18)] * sum(h[0] == "horn" for h in sculpt.HARD)).astype(np.float32),
     H_fang_M_t=np.concatenate([np.repeat((0, 0, 0.3, 0.6, 0.85, 1.0), 12)] * sum(h[0] == "fang" for h in sculpt.HARD)).astype(np.float32), H_eye_M_ex=L[:, 0], H_eye_M_ey=L[:, 1], H_eye_M_ez=L[:, 2])
