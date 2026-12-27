"""The Hogshead (docs/design/golems.md): a wine cask, a wrecked boat and a cooper who would not stop. Staves bent to bodies, hoops shrunk on hot; when a hoop
goes, everything it held goes too.  python3 tools/monsters/wood_golem.py <out.npz>"""
import math
import random
import sys

import numpy as np

from stones import *  # noqa: F403

import more_j4 as J
from more_j4 import lash as lashing
R = random.Random(9)
TAU = 2 * math.pi


def cask(c, axis, long, r_end, r_mid, count, bone_, seed, hoops, gone=(), thick=0.030, oval=0.88, lid=None, wide=0.055):
    """Staves round c. `hoops`: where along it. `gone`: staves that broke off, (number, share left)."""
    rng = np.random.default_rng(seed)
    T = K.turn_to(axis, (0, 1, 0.01))
    gone = dict(gone)
    cuts = np.cumsum(np.r_[0, rng.uniform(0.75, 1.25, count)])
    cuts = cuts / cuts[-1] * TAU
    rad = lambda v: r_end + (r_mid - r_end) * np.sin(np.clip(v, 0, 1) * math.pi) ** 0.8
    at = lambda g, v, out=0.0: V(c) + np.outer((v - 0.5) * long, T[:, 2]) + np.outer(np.cos(g) * (rad(v) + out), T[:, 0]) + np.outer(np.sin(g) * (rad(v) + out) * oval, T[:, 1])
    for i in range(count):
        a, b, left, off = cuts[i] + 0.006, cuts[i + 1] - 0.006, gone.get(i, 1.0), rng.uniform(-0.006, 0.006)
        end = rng.uniform(-0.015, 0.015, 2)
        def spot(u, v, a=a, b=b, left=left, off=off, end=end):
            v2 = v * left + (1 - v) * end[0] + v * end[1]
            if left < 1:
                v2 = v2 - (v > 0.80) * (v - 0.80) * 0.9 * (0.5 + 0.5 * np.sin(u * 17 + i * 3))         # snapped, not sawn
            return at(a + (b - a) * u, v2, off + 0.006 * np.sin(u * math.pi) - .006*np.clip(1-np.minimum(v,1-v)*26,0,1) - .004*np.exp(-((np.minimum(v,1-v)-.076)*66)**2))
        sheet("stave", spot, 7, 26, thick, bone_, {"make": rng.uniform(0, 1)}, 0.22)
        J.stave(spot,bone_,i,T[:,2],left)
    for v0 in hoops:
        w = wide / long
        g0 = rng.uniform(0, TAU)
        sheet("hoop", lambda u, v: at(g0 + u * TAU * 1.03, v0 + (v - 0.5) * w, 0.010 + 0.007 * u), 72, 2, 0.007, bone_, {"make": rng.uniform(0, 1)}, 0.3)
        for q in (-0.25, 0.25):
            p = at(V([g0 + 0.10]), V([v0 + q * w]), 0.018)[0]
            rivet("stud", p, p - (V(c) + T[:, 2] * ((v0 - 0.5) * long)), 0.012, bone_)
        for g in cuts[:-1:2]:
            p=at(g+.079,v0,.013)[0]
            o=unit(p-V(c)-T[:,2]*((v0-.5)*long))
            rivet("stud",p,o,.009 if long<.7 else .013,bone_)
    if lid is not None:
        for v0 in np.atleast_1d(lid):
            if bone_ == "ArmL_Hand" and v0<.5:
                centre=V(c)+T[:,2]*((v0-.5)*long-.012)
                J.brand(centre,-T[:,2],T[:,1],bone_,.064,0)
                for sign in (-1,1):
                    J.plug(centre+sign*T[:,0]*.098,-T[:,2],bone_,.01)
            r = float(rad(v0)) - thick
            x = -r
            while x < r - 0.01:
                w = min(rng.uniform(0.09, 0.15), r - x)
                h = math.sqrt(max(r * r - (x + w / 2) ** 2, 0.0004)) * oval
                o = V(c) + T[:, 2] * (v0 - 0.5) * long + T[:, 0] * (x + w / 2)
                beam("timber", [o - T[:, 1] * h, o + T[:, 1] * h], w / 2 - 0.002, 0.012, bone_, int(rng.integers(1e6)), up=T[:, 2], chew=0.001)
                x += w
    return at


K.bone("Body", "", (0, 0.03, 1.02), (0, 0.02, 1.32), 0.30, 0.34)
K.bone("Chest", "Body", (0, 0.02, 1.32), (0, -0.10, 2.10), 0.42, 0.40)
K.bone("Head", "Chest", (0, -0.24, 2.06), (0, -0.48, 2.22), 0.16, 0.18)
# hips: a capstan drum; belly and chest: the great cask, open at the top where it was broached
cask((0, 0.03, 1.10), (0, 0.05, 1), 0.34, 0.25, 0.27, 15, "Body", 1, (0.2, 0.8), lid=(0.05, 0.95), wide=0.045)
at = cask((0, -0.03, 1.76), (0, -0.14, 1), 1.02, 0.36, 0.52, 21, "Chest", 2, (0.07, 0.25, 0.71, 0.90), gone=((4, 0.80), (5, 0.66), (12, 0.88)), lid=(0.05, 0.86), thick=0.034)
# head: a keg on a neck of rope, its bung out: that hole is its eye; the tap below is what it speaks through
K.turned_piece("timber", (0, -0.14, 2.04), (0, -0.40, 2.18), [(0, 0.10), (0.5, 0.075), (1, 0.09)], "Head", 14)
lashing("rope", (0, -0.17, 2.06), (0, -0.33, 2.15), 0.098, 0.086, 7, 0.013, "Head")
hc, hx = V((0.01, -0.50, 2.20)), unit((0.06, -1, -0.30))
cask(hc, hx, 0.46, 0.155, 0.195, 13, "Head", 3, (0.10, 0.30, 0.72, 0.92), lid=(0.10,), thick=0.020, oval=1.0, wide=0.032)
# front lid, with the bung hole left open
T = K.turn_to(hx, (0, 0, 1))
f = hc + hx * 0.20
for i, x in enumerate((-0.112, -0.040, 0.040, 0.112)):
    h = math.sqrt(0.148 ** 2 - x * x) if abs(x) < 0.14 else 0.05
    if abs(x) < 0.05:
        beam("timber", [f + T[:, 0] * x + T[:, 1] * 0.055, f + T[:, 0] * x + T[:, 1] * h], 0.036, 0.010, "Head", 60 + i, up=hx, chew=0.001)
        beam("timber", [f + T[:, 0] * x - T[:, 1] * h, f + T[:, 0] * x - T[:, 1] * 0.035], 0.036, 0.010, "Head", 70 + i, up=hx, chew=0.001)
    else:
        beam("timber", [f + T[:, 0] * x - T[:, 1] * h, f + T[:, 0] * x + T[:, 1] * h], 0.033, 0.010, "Head", 60 + i, up=hx, chew=0.001)
J.bunghole(f,T)
K.turned_piece("brass", f - T[:, 1] * 0.095, f - T[:, 1] * 0.095 + hx * 0.13, [(0, 0.030), (0.12, 0.030), (0.14, 0.018), (0.5, 0.018), (0.55, 0.026), (0.8, 0.026), (0.82, 0.016), (1, 0.019), (1.0, 0.010)], "Head", 14)
K.turned_piece("brass", f - T[:, 1] * 0.095 + hx * 0.088, f - T[:, 1] * 0.03 + hx * 0.088, [(0, 0.012), (0.6, 0.010), (0.62, 0.030), (0.9, 0.030), (1, 0.012)], "Head", 12)
for i, (x, l) in enumerate(((-0.42, 0.80), (-0.25, 1.05), (-0.08, 1.20), (0.10, 1.12), (0.27, 0.92), (0.43, 0.62))):      # what is left of the boat, still fast to its keel
    p = V((x, 0.30 - 0.25 * abs(x), 2.02))
    beam("timber", [p + (0, -0.02, -0.5), p + (x * 0.1, 0.10, 0), p + (x * 0.35, 0.16, 0.45 * l), p + (x * 0.75, -0.10, 0.80 * l)], 0.030, 0.046, "Chest", 200 + i, up=(1, 0, 0), taper=0.35, chew=0.004)
beam("timber", [(-0.48, 0.41, 1.86), (0, 0.52, 1.88), (0.48, 0.41, 1.86)], 0.035, 0.06, "Chest", 210, up=(0, 1, 0))
# a yoke across the shoulders carries the arms: a boat's own ribs, grown crooked
beam("timber", [(-0.72, 0.05, 2.08), (-0.34, 0.12, 2.20), (0, 0.12, 2.18), (0.34, 0.12, 2.20), (0.72, 0.05, 2.08)], 0.085, 0.095, "Chest", 11, up=(0, 1, 0))
for s in (1, -1):
    lashing("rope", (s * 0.30, 0.11, 2.19), (s * 0.44, 0.115, 2.165), 0.135, 0.135, 5, 0.016, "Chest", s)
for s, n in ((1, "ArmL"), (-1, "ArmR")):
    a, b, c = V((s * 0.74, 0.02, 2.04)), V((s * 0.98, 0.10, 1.36)), V((s * 0.92, -0.26, 0.80))
    K.bone(f"{n}_Upper", "Chest", a, b, 0.13, 0.11), K.bone(f"{n}_Fore", f"{n}_Upper", b, c, 0.13, 0.12), K.bone(f"{n}_Hand", f"{n}_Fore", c, c + V((0, -0.06, -0.22)), 0.13, 0.1)
    for q, x in enumerate((-0.075, 0.075)):                                 # two timbers side by side, the lower arm runs between them
        beam("timber", [a + (x, 0.01, 0.10), (a + b) / 2 + (x + s * 0.045, 0.03, 0), b + (x, 0, -0.08)], 0.042, 0.085, f"{n}_Upper", 20 + q + s, up=(0, 1, 0))
    J.plug(a+V((s*.074,-.077,.026)),V((0,-1,0)),f"{n}_Upper",.026)
    K.turned_piece("hoop", a - (0.15, 0, 0), a + (0.15, 0, 0), [(0, 0.0), (0, 0.045), (0.08, 0.045), (0.1, 0.024), (0.9, 0.024), (0.92, 0.045), (1, 0.045), (1, 0)], f"{n}_Upper", 14)
    K.turned_piece("hoop", b - (0.15, 0, 0), b + (0.15, 0, 0), [(0, 0.0), (0, 0.042), (0.08, 0.042), (0.1, 0.022), (0.9, 0.022), (0.92, 0.042), (1, 0.042), (1, 0)], f"{n}_Fore", 14)
    beam("timber", [b + (0, 0.03, 0.13), b, (b + c) / 2 + (s * 0.02, 0.03, 0), c], 0.031, 0.085, f"{n}_Fore", 30 + s, up=(0, 1, 0))
    cask(b + (c - b) * 0.66, c - b, 0.40, 0.105, 0.135, 11, f"{n}_Fore", 40 + s, (0.12, 0.86), thick=0.020, lid=(0.04, 0.96), wide=0.040, oval=1.0)
    lashing("rope", (a + b) / 2 + (0, 0.02, 0.06), (a + b) / 2 + (s * 0.02, 0.03, -0.06), 0.150, 0.150, 5, 0.014, f"{n}_Upper", 2)
    d = unit(c - b)
    if s > 0:                                                                # a cooper's maul
        h = c + d * 0.17
        cask(h, (0.15, 1, -0.45), 0.58, 0.155, 0.185, 12, f"{n}_Hand", 50, (0.10, 0.30, 0.70, 0.90), lid=(0.03, 0.97), thick=0.028, oval=1.0, wide=0.05)
        beam("timber", [c - d * 0.05, h], 0.05, 0.05, f"{n}_Hand", 51)
        K.bone(f"{n}_F0a", f"{n}_Hand", h, h + d * 0.10, 0.1, 0.1), K.bone(f"{n}_F0b", f"{n}_F0a", h + d * 0.10, h + d * 0.18, 0.1, 0.1)
    else:                                                                    # hand of broken staves
        palm = c + d * .05
        beam("timber", [palm-(.111,0,0),palm+(.111,0,0)], .071, .085, f"{n}_Hand",77,up=(0,1,0))
        for off in (-.067, .057):
            J.plug(palm+(off,-.085,0),V((0,-1,0)),f"{n}_Hand",.017)
        for i, (x, y, l) in enumerate(((-0.10, -0.05, 0.9), (-0.03, -0.09, 1.1), (0.05, -0.08, 1.05), (0.11, -0.02, 0.85), (0.02, 0.11, 0.8))):
            p = c + d * 0.09 + (x, y, 0)
            m, e = p + V((x * 0.5, y * 0.7, -0.17 * l)), p + V((x * 0.35, y * 0.5 - 0.03, -0.36 * l))
            K.bone(f"{n}_F{i}a", f"{n}_Hand", p, m, 0.03, 0.03), K.bone(f"{n}_F{i}b", f"{n}_F{i}a", m, e, 0.03, 0.02)
            beam("timber", [p, m], 0.032, 0.014, f"{n}_F{i}a", 80 + i, up=(x, y, 0.01), chew=0.003)
            beam("timber", [m + (0, 0, 0.02), e], 0.029, 0.012, f"{n}_F{i}b", 90 + i, up=(x, y, 0.01), taper=0.35, chew=0.003)
            K.turned_piece("hoop", m - unit((y, -x, 0)) * 0.042, m + unit((y, -x, 0)) * 0.042, [(0, 0.0), (0, 0.016), (1, 0.016), (1, 0)], f"{n}_F{i}b", 8)
# legs: knees out of a hull, feet of keel
for s, n in ((1, "L"), (-1, "R")):
    a, b, c = V((s * 0.25, 0.03, 1.04)), V((s * 0.36, -0.13, 0.58)), V((s * 0.37, 0.06, 0.15))
    K.bone(f"{n}_Upper", "Body", a, b, 0.13, 0.10), K.bone(f"{n}_Fore", f"{n}_Upper", b, c, 0.10, 0.09), K.bone(f"{n}_Hand", f"{n}_Fore", c, c + V((0, -0.10, -0.09)), 0.1, 0.1)
    K.turned_piece("hoop", a - (0.13, 0, 0), a + (0.13, 0, 0), [(0, 0.0), (0, 0.05), (1, 0.05), (1, 0)], f"{n}_Upper", 14)
    for x in (-0.072, 0.072):
        beam("timber", [a + (x, 0.02, 0.05), (a + b) / 2 + (x, -0.02, 0), b + (x, 0, -0.07)], 0.040, 0.092, f"{n}_Upper", 100 + s + int(x * 100), up=(0, 1, 0))
    K.turned_piece("hoop", b - (0.14, 0, 0), b + (0.14, 0, 0), [(0, 0.0), (0, 0.04), (0.08, 0.04), (0.1, 0.022), (0.9, 0.022), (0.92, 0.04), (1, 0.04), (1, 0)], f"{n}_Fore", 14)
    beam("timber", [b + (0, -0.01, 0.11), (b + c) / 2 + (0, -0.02, 0), c + (0, 0, -0.03)], 0.030, 0.095, f"{n}_Fore", 110 + s, up=(0, 1, 0))
    cask(b + (c - b) * 0.60, c - b, 0.30, 0.12, 0.14, 11, f"{n}_Fore", 120 + s, (0.14, 0.84), thick=0.020, lid=(0.05, 0.95), wide=0.04, oval=1.0)
    beam("timber", [c + (0, 0.17, -0.07), c + (0, -0.12, -0.075)], 0.12, 0.052, f"{n}_Hand", 130 + s)
    lashing("rope", c + (0, -0.03, -0.075), c + (0, 0.05, -0.075), 0.115, 0.115, 3, 0.013, f"{n}_Hand", 1)
    for i, x in enumerate((-0.085, 0.0, 0.085)):
        p, e = c + V((x, -0.11, -0.09)), c + V((x * 1.3, -0.32, -0.115))
        K.bone(f"{n}_F{i}a", f"{n}_Hand", p, (p + e) / 2, 0.04, 0.035), K.bone(f"{n}_F{i}b", f"{n}_F{i}a", (p + e) / 2, e, 0.035, 0.03)
        beam("timber", [p + (0, 0.03, 0), e], 0.036, 0.030, f"{n}_F{i}b", 140 + i + 5 * s, chew=0.004, taper=0.75)
K.save(sys.argv[1], ("L", "R"), head_at=hc)
