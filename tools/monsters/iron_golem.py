"""The Firebox (docs/design/golems.md): foundry men made it to feed itself. Boiler plate over a furnace that has never been let go out; you see the coals through
its ribs, and it walks to the nearest thing that burns.  python3 tools/monsters/iron_golem.py <out.npz>"""
import math
import random
import sys

import numpy as np
import more_j3 as fittings

from stones import *  # noqa: F403

R = random.Random(4)
TAU = 2 * math.pi


def shell(c, axis, prof, bone_, a0=0.0, a1=TAU, thick=0.014, oval=1.0, up=(0, 1, 0.01), rows=True, step=0.075, kind="iron", nu=48, nv=20, rr=0.0125):
    """A bent plate round c: `prof` lists (along, radius). Rivets round both ends and down its seam."""
    T = K.turn_to(axis, up)
    z, r = (V(q, float) for q in zip(*prof))
    t = np.linspace(0, 1, len(z))
    def spot(u, v, out=0.0):
        g = a0 + (a1 - a0) * np.asarray(u)
        rad = np.interp(v, t, r) + out
        return V(c) + np.outer(np.interp(v, t, z), T[:, 2]) + np.outer(np.cos(g) * rad, T[:, 0]) + np.outer(np.sin(g) * rad * oval, T[:, 1])
    dent = np.random.default_rng(int(abs(c[0] * 700 + c[2] * 911)) + 1)
    d0 = dent.uniform(0, 6.3, 4)
    sheet(kind, lambda u, v: spot(u, v, 0.004 * np.sin(u * 13 + d0[0]) * np.sin(v * 7 + d0[1]) + 0.003 * np.sin(u * 29 + d0[2]) * np.sin(v * 17 + d0[3])), nu, nv, thick, bone_, {"make": dent.uniform(0, 1)}, 0.3)
    fittings.seams(spot,bone_,nu,nv,rows)
    if rows:
        for v0 in (0.045, 0.955):
            rad = float(np.interp(v0, t, r))
            n = max(4, int(abs(a1 - a0) * rad / step))
            for u in (np.arange(n) + 0.5) / n:
                p, q = spot(V([u]), V([v0]))[0], spot(V([u]), V([v0]), 0.05)[0]
                rivet(kind, p, q - p, rr, bone_)
        if a1 - a0 < TAU - 0.1:
            n = max(2, int((z.max() - z.min()) / step))
            for u0 in (0.02, 0.98):
                for v in (np.arange(n) + 0.5) / n * 0.86 + 0.07:
                    p, q = spot(V([u0]), V([v]))[0], spot(V([u0]), V([v]), 0.05)[0]
                    rivet(kind, p, q - p, rr, bone_)
    return spot


def drum(a, b, prof, bone_, kind="iron", n=26):
    K.turned_piece(kind, a, b, prof, bone_, n)


K.bone("Body", "", (0, 0.02, 1.22), (0, 0.0, 1.55), 0.34, 0.36)
K.bone("Chest", "Body", (0, 0.0, 1.55), (0, -0.05, 2.35), 0.50, 0.46)
K.bone("Head", "Chest", (0, -0.24, 2.36), (0, -0.44, 2.62), 0.18, 0.2)
# hips and a waist of rings that slide in one another
shell((0, 0.02, 1.20), (0, 0, 1), ((-0.16, 0.24), (-0.10, 0.31), (0.14, 0.34)), "Body", oval=0.80)
for i in range(3):
    shell((0, 0.01, 1.40 + i * 0.075), (0, 0, 1), ((-0.05, 0.30 + 0.02 * i), (0.05, 0.315 + 0.02 * i)), "Body", oval=0.78, rows=False, nv=4)
# the furnace: back and sides of boiler plate, a cast front with bars
c = V((0, 0.0, 1.98))
prof = ((-0.40, 0.40), (-0.30, 0.49), (0.0, 0.56), (0.24, 0.56), (0.40, 0.44))
shell(c, (0, -0.05, 1), prof, "Chest", -0.62, math.pi + 0.62, 0.020, 0.80, step=0.085, nu=60, rr=0.017)
shell(c, (0, -0.05, 1), ((0.20, 0.575), (0.30, 0.545)), "Chest", -0.62, math.pi + 0.62, 0.014, 0.80, rows=False, nv=4)
shell(c, (0, -0.05, 1), ((-0.16, 0.560), (-0.06, 0.580)), "Chest", -0.62, math.pi + 0.62, 0.014, 0.80, nv=4, rr=0.012)
shell(c + (0, 0, 0.40), (0, -0.05, 1), ((0.0, 0.44), (0.08, 0.32), (0.12, 0.16)), "Chest", oval=0.80, rows=False)
shell(c + (0, 0, -0.40), (0, 0.05, -1), ((0.0, 0.40), (0.06, 0.30), (0.08, 0.16)), "Chest", oval=0.80, rows=False)
front = lambda a, z, out=0.0: c + V((math.cos(a) * (float(np.interp(z, *zip(*prof))) + out), math.sin(a) * (float(np.interp(z, *zip(*prof))) + out) * 0.80 - 0.05 * z, z))
for z0, z1 in ((-0.40, -0.26), (0.26, 0.40)):                                  # sill and lintel
    shell(c, (0, -0.05, 1), ((z0, float(np.interp(z0, *zip(*prof))) + 0.012), (z1, float(np.interp(z1, *zip(*prof))) + 0.012)), "Chest", math.pi + 0.55, TAU - 0.55, 0.03, 0.80, nv=5, nu=30, rr=0.016)
for i, a in enumerate(np.linspace(math.pi + 0.66, TAU - 0.66, 8)):            # ribs: the grate
    K.cord("firebar", bend([front(a, -0.27, 0.0), front(a, -0.1, 0.035), front(a, 0.1, 0.035), front(a, 0.27, 0.0)], 6), (0.024 + 0.003 * np.sin(i*2+np.arange(19)*.94)) * (1-.49*np.exp(-((np.arange(19)-7-i%5)/2.1)**2)), "Chest", 8)
for a in (math.pi + 0.60, TAU - 0.60):
    beam("iron", [front(a, -0.33, 0.01), front(a, 0, 0.02), front(a, 0.33, 0.01)], 0.035, 0.03, "Chest", 3, up=(0, 1, 0), chew=0.002)
for i in range(110):                                                         # coals
    a, r = R.uniform(0, TAU), math.sqrt(R.random()) * 0.40
    z = -0.34 + 0.24 * R.random() + 0.10 * (1 - r / 0.4)
    rock("coal", c + V((math.cos(a) * r, math.sin(a) * r * 0.72, z)), [R.uniform(0.035, 0.07) for _ in range(3)], "Chest", 500 + i, n=7, planes=9, marks={"heat": R.random()})
# flues out of its shoulders, one bent
drum((0.27, 0.22, 2.30), (0.30, 0.30, 2.86), [(0, 0.095), (0.1, 0.085), (0.86, 0.080), (0.88, 0.105), (0.96, 0.105), (0.97, 0.080), (1, 0.080), (1, 0.066), (0.8, 0.066)], "Chest")
drum((-0.27, 0.22, 2.30), (-0.29, 0.28, 2.66), [(0, 0.095), (0.1, 0.085), (0.80, 0.080), (0.82, 0.105), (0.94, 0.105), (0.95, 0.080), (1, 0.080), (1, 0.066), (0.7, 0.066)], "Chest")
# head: a cowl with a slot in it, a smelter's visor
hx = unit((0, -1, -0.22))
drum((0, -0.10, 2.36), (0, -0.34, 2.50), [(0, 0.17), (0.3, 0.15), (0.34, 0.165), (0.6, 0.165), (0.64, 0.14), (1, 0.14)], "Head")
hc = V((0, -0.42, 2.56))
shell(hc, (0, 0.18, 1), ((-0.20, 0.155), (-0.10, 0.205), (0.055, 0.215)), "Head", oval=1.12, step=0.055, rr=0.0095, nu=40)
shell(hc, (0, 0.18, 1), ((0.095, 0.218), (0.17, 0.20), (0.235, 0.13), (0.262, 0.02)), "Head", oval=1.12, rows=False, nu=40)
shell(hc, (0, 0.18, 1), ((0.085, 0.236), (0.125, 0.232)), "Head", oval=1.12, step=0.055, rr=0.0095, nv=3)
shell(hc, (0, 0.18, 1), ((0.03, 0.220), (0.10, 0.224)), "Head", 0.15, math.pi - 0.15, oval=1.12, rows=False, nv=3)
# A recessed bank of embers follows the slope of the viewing slot.
visor=K.turn_to((0,.18,1),(0,1,.01))
for i,a in enumerate(np.linspace(-1.18,1.18,15)):
    q = hc + visor @ V((math.sin(a)*.172,-math.cos(a)*.198,.069))
    P,F = ball_mesh(4)
    K.put("coal", q + (P*(.027,.023,.017)) @ visor.T, F,"Head",{"heat":.86+.11*math.cos(i*2)})
for i in range(5):                                                           # a broken chin: teeth of slag
    rock("cinder", hc + V((-0.08 + i * 0.04, -0.215, -0.10 - 0.02 * (i % 2))), (0.018, 0.02, 0.035), "Head", 700 + i, n=6, planes=8, marks={"heat": 0.1})
fittings.furnace(front,hc)
for s, n in ((1, "ArmL"), (-1, "ArmR")):
    a, b, d = V((s * 0.70, 0.0, 2.24)), V((s * 0.93, 0.08, 1.54)), V((s * 0.90, -0.26, 0.96))
    K.bone(f"{n}_Upper", "Chest", a, b, 0.20, 0.15), K.bone(f"{n}_Fore", f"{n}_Upper", b, d, 0.16, 0.2), K.bone(f"{n}_Hand", f"{n}_Fore", d, d + V((0, -0.08, -0.28)), 0.2, 0.18)
    drum(a - (s * 0.20, 0, 0), a + (s * 0.12, 0, 0), [(0, 0.13), (0.5, 0.13), (0.55, 0.17), (1, 0.17), (1, 0)], f"{n}_Upper")
    for i in range(4):                                                       # lames over the shoulder
        shell(a + V((s * (0.02 + 0.035 * i), 0, 0.055 - 0.085 * i)), (s * 0.55, 0, 1), ((-0.075, 0.262 - 0.018 * i), (0.0, 0.255 - 0.018 * i), (0.06, 0.20 - 0.012 * i)), f"{n}_Upper", (-1.75 if s > 0 else 1.39), (1.75 if s > 0 else 4.89), 0.013, up=(0, 1, 0), step=0.07, nv=8, rr=0.011)
    u = unit(b - a)
    drum(a + u * 0.12, b - u * 0.10, [(0, 0.115), (0.1, 0.13), (0.14, 0.15), (0.24, 0.15), (0.28, 0.122), (0.7, 0.112), (0.74, 0.14), (0.86, 0.14), (0.9, 0.11), (1, 0.10)], f"{n}_Upper")
    drum(b - (0.17, 0, 0), b + (0.17, 0, 0), [(0, 0), (0, 0.085), (0.10, 0.10), (0.2, 0.10), (0.24, 0.125), (0.76, 0.125), (0.8, 0.10), (0.9, 0.10), (1, 0.085), (1, 0)], f"{n}_Fore")
    w = unit(d - b)
    shell(b + w * 0.36, w, ((-0.24, 0.125), (-0.14, 0.165), (0.12, 0.215), (0.24, 0.20)), f"{n}_Fore", oval=0.95, step=0.07, rr=0.013)
    shell(b + w * 0.36, w, ((0.08, 0.228), (0.15, 0.230)), f"{n}_Fore", oval=0.95, rows=False, nv=3)
    fittings.bush(b+V((.165*s,0,0)),(s,0,0),.079,n+"_Fore")
    fittings.bush(d-w*.056,w,.139,n+"_Hand")
    # hands: tongs and an anvil
    drum(d - w * 0.05, d + w * 0.10, [(0, 0.12), (1, 0.12), (1, 0)], f"{n}_Hand")
    if s > 0:
        T = K.turn_to(w, (0, 1, 0))
        fittings.anvil(d,w)
        K.bone(f"{n}_F0a", f"{n}_Hand", d + w * 0.26, d + w * 0.34, 0.1, 0.1), K.bone(f"{n}_F0b", f"{n}_F0a", d + w * 0.34, d + w * 0.41, 0.1, 0.1)
    else:
        for i, (g, l) in enumerate(((0.5, 1.0), (1.35, 1.1), (2.2, 1.1), (3.0, 0.95), (4.7, 0.95))):
            o = V((math.cos(g), -math.sin(g), 0))
            p = d + w * 0.09 + o * 0.10
            m, e = p + o * 0.055 * l + w * 0.17 * l, p + o * 0.01 + w * 0.36 * l
            K.bone(f"{n}_F{i}a", f"{n}_Hand", p, m, 0.045, 0.04), K.bone(f"{n}_F{i}b", f"{n}_F{i}a", m, e, 0.04, 0.03)
            beam("iron", [p - w * 0.03, m], 0.036, 0.030, f"{n}_F{i}a", 60 + i, up=o, chew=0.002)
            beam("iron", [m - w * 0.02, e], 0.033, 0.026, f"{n}_F{i}b", 70 + i, up=o, chew=0.002, taper=0.55)
            x = unit(np.cross(o, w))
            fittings.jaws(p,m,e,x,o,n+f"_F{i}a",n+f"_F{i}b")
            drum(m - x * 0.045, m + x * 0.045, [(0, 0), (0, 0.030), (1, 0.030), (1, 0)], f"{n}_F{i}b", n=12)
for s, n in ((1, "L"), (-1, "R")):
    a, b, d = V((s * 0.27, 0.02, 1.14)), V((s * 0.37, -0.12, 0.66)), V((s * 0.38, 0.05, 0.20))
    K.bone(f"{n}_Upper", "Body", a, b, 0.18, 0.15), K.bone(f"{n}_Fore", f"{n}_Upper", b, d, 0.15, 0.15), K.bone(f"{n}_Hand", f"{n}_Fore", d, d + V((0, -0.10, -0.11)), 0.15, 0.15)
    u, w = unit(b - a), unit(d - b)
    drum(a - (0.15, 0, 0), a + (0.15, 0, 0), [(0, 0), (0, 0.13), (1, 0.13), (1, 0)], f"{n}_Upper")
    shell(a + u * 0.26, u, ((-0.18, 0.15), (-0.10, 0.185), (0.08, 0.17), (0.14, 0.13)), f"{n}_Upper", step=0.07)
    drum(b - (0.16, 0, 0), b + (0.16, 0, 0), [(0, 0), (0, 0.075), (0.10, 0.09), (0.2, 0.09), (0.24, 0.115), (0.76, 0.115), (0.8, 0.09), (0.9, 0.09), (1, 0.075), (1, 0)], f"{n}_Fore")
    shell(b + (0, -0.05, 0.0), (0, -1, 0.1), ((0.0, 0.13), (0.06, 0.11), (0.10, 0.05), (0.11, 0.005)), f"{n}_Fore", rows=False, up=(0, 0, 1))
    shell(b + w * 0.29, w, ((-0.17, 0.125), (-0.08, 0.165), (0.12, 0.195), (0.18, 0.18)), f"{n}_Fore", step=0.07)
    shell(d + (0, -0.02, -0.10), (0, 0, 1), ((-0.10, 0.27), (-0.02, 0.265), (0.05, 0.20), (0.09, 0.14)), f"{n}_Hand", oval=1.0, step=0.08)
    fittings.bush(b+V((.154*s,0,0)),(s,0,0),.074,n+"_Fore")
    for i, x in enumerate((-0.16, 0.0, 0.16)):
        p, e = d + V((x, -0.20, -0.13)), d + V((x * 1.15, -0.40, -0.15))
        K.bone(f"{n}_F{i}a", f"{n}_Hand", p, (p + e) / 2, 0.06, 0.055), K.bone(f"{n}_F{i}b", f"{n}_F{i}a", (p + e) / 2, e, 0.055, 0.05)
        fittings.tread(p,e,n+f"_F{i}b")
        beam("iron", [p, e], 0.066, 0.045, f"{n}_F{i}b", 90 + i, chew=0.002, taper=0.8)
# a chain nobody has taken off it
at_ = V((0.50, -0.20, 1.60))
for i in range(15):
    p = V((0.40 - 0.050 * i, -0.335 + 0.0014 * (i - 7) ** 2, 1.555 - 0.09 * math.sin(math.pi * i / 14)))
    q = V((0.0 if i % 2 else 0.9, 0.4 if i % 2 else 0, 0.9 if i % 2 else 0.0))
    T = K.turn_to((1, 0, 0), q)
    g = np.linspace(0, TAU, 15)
    K.cord("iron", p + np.outer(np.cos(g) * 0.042, T[:, 2]) + np.outer(np.sin(g) * 0.024, T[:, 0]), 0.0085, "Body", 6)
K.save(sys.argv[1], ("L", "R"), head_at=hc)
