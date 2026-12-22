"""Robot_Picket: the modern tracked gun robot (docs/design/robots.md). x forward, y left, z up, metres."""
import math
import numpy as np
from kit import *

PITCH = 0.065
WHEELS = [(0.60, 0.275, 0.124, "sprocket"), (0.37, 0.105, 0.0828, "road"), (0.185, 0.105, 0.0828, "road"), (0.0, 0.105, 0.0828, "road"),
          (-0.185, 0.105, 0.0828, "road"), (-0.37, 0.105, 0.0828, "road"), (-0.60, 0.235, 0.1035, "idler")]
PHASES = 4


def belt():
    """The track's pin line round the wheels: the hull of the circles, evenly spaced."""
    pts = np.array([(x + (r + 0.012) * math.cos(a), z + (r + 0.012) * math.sin(a)) for x, z, r, _ in WHEELS for a in np.linspace(0, 2 * math.pi, 240, endpoint=False)])
    p = sorted(map(tuple, pts))
    def half(q):
        h = []
        for c in q:
            while len(h) > 1 and (h[-1][0] - h[-2][0]) * (c[1] - h[-2][1]) - (h[-1][1] - h[-2][1]) * (c[0] - h[-2][0]) <= 0:
                h.pop()
            h.append(c)
        return h[:-1]
    h = np.array(half(p) + half(p[::-1]))
    # The top run hangs a little between the return rollers.
    d = []
    for a, b in zip(h, np.roll(h, -1, 0)):
        for t in np.linspace(0, 1, max(2, int(np.hypot(*(b - a)) / 0.01)), endpoint=False):
            q = a + (b - a) * t
            if q[1] > 0.3 and abs(q[0]) < 0.5:
                q = q - (0, 0.010 * abs(math.sin(3 * math.pi * (q[0] + 0.5))))
            d.append(q)
    d = np.array(d)
    s = np.r_[0, np.cumsum(np.hypot(*(np.roll(d, -1, 0) - d).T))]
    n = round(s[-1] / PITCH)
    return np.vstack([d, d[:1]]), s, n


def track(p, phase):
    d, s, n = belt()
    y0 = 0.40
    f = phase / PHASES
    for i in range(n):
        q = ((i + f) / n) * s[-1]
        a, b = [np.array([np.interp((q + e) % s[-1], s, d[:, k]) for k in (0, 1)]) for e in (-0.02, 0.02)]
        c, t = (a + b) / 2, b - a
        m = T(c[0], y0, c[1]) @ R("y", -math.degrees(math.atan2(t[1], t[0])))
        # The belt runs anticlockwise seen from the left: outward is -z of the link's own frame.
        p.add(box((0.056, 0.19, 0.012), 0.002, 1), m @ T(0, 0, -0.004), "steel")
        p.add(box((0.026, 0.186, 0.016), 0.003, 1, (0.6, 0.98)), m @ T(0, 0, -0.017) @ R("x", 180), "rubber")
        p.add(prism([(-0.014, 0), (0.014, 0), (0.007, 0.030), (-0.007, 0.030)], 0.012, 0.002, 1), m, "steel")
        for e in (-0.0325,):
            p.add(cyl(0.0065, 0.2, 0.001, 8), m @ T(e, 0, 0) @ AX["y"], "gun")
        if i == 0:
            unit = len(p.bm.faces)
    p.repeat = (unit, n, 12)
    for x, z, r, kind in WHEELS:
        turn = R("y", math.degrees(f * PITCH / r))
        w = T(x, y0, z) @ turn
        if kind == "road" or kind == "idler":
            tyre = "rubber" if kind == "road" else "steel"
            k = round(2 * math.pi * r / PITCH)
            for side in (-0.045, 0.045):
                p.add(lathe([(r, -0.024), (r, 0.024), (r - 0.004, 0.028), (r - 0.018, 0.028), (r - 0.018, -0.028), (r - 0.004, -0.028), (r, -0.024)], 40), w @ T(0, side, 0) @ AX["y"], tyre)
                disc = cut(cyl(r - 0.017, 0.012, 0.002, 40), [moved(cyl(0.011, 0.05, 0, 12), T((r - 0.036) * math.cos(2 * math.pi * j / k), (r - 0.036) * math.sin(2 * math.pi * j / k), 0)) for j in range(k)])
                p.add(disc, w @ T(0, side + math.copysign(0.012, side), 0) @ AX["y"], "frame")
                p.add(lathe([(0.036, 0), (0.036, 0.012), (0.03, 0.018), (0.016, 0.02), (0.014, 0.026), (0, 0.026)], 24), w @ T(0, side + math.copysign(0.018, side), 0) @ AX["y" if side > 0 else "-y"], "steel")
        else:
            for side in (-0.05, 0.05):
                pts = []
                for j in range(12):
                    for da, rr in ((-9, 0.104), (-4, 0.134), (4, 0.134), (9, 0.104)):
                        a = math.radians(j * 30 + da)
                        pts.append((rr * math.cos(a), rr * math.sin(a)))
                p.add(prism(pts, 0.014, 0.002, 1), w @ T(0, side, 0), "steel")
            p.add(cyl(0.085, 0.11, 0.003, 32), w @ AX["y"], "frame")
            p.add(lathe([(0.075, 0), (0.075, 0.02), (0.06, 0.03), (0.03, 0.034), (0.03, 0.044), (0, 0.044)], 32), w @ T(0, 0.055, 0) @ AX["y"], "frame")
            for j in range(6):
                a = math.radians(j * 60)
                p.add(cyl(0.006, 0.01, 0.001, 6), w @ T(0.056 * math.cos(a), 0.088, 0.056 * math.sin(a)) @ AX["y"], "steel", smooth=False)


def build():
    M = Model("Robot_Picket")
    b = M.part("Body")
    # ---- hull: a welded tub between the tracks, sloped nose, engine deck behind ----
    tub = prism([(-0.66, 0.17), (-0.60, 0.11), (0.50, 0.11), (0.68, 0.24), (0.66, 0.33), (0.40, 0.45), (-0.66, 0.45)], 0.54, 0.010, 3)
    tub = cut(tub, [moved(box((0.30, 0.40, 0.08), 0.006, 1), T(-0.43, 0, 0.46)), moved(box((0.05, 0.30, 0.05), 0.004, 1), T(-0.68, 0, 0.36))])
    b.add(tub, None, "armour")
    # glacis plate, welded on, with lifting eyes and a service hatch
    g = T(0.535, 0, 0.402) @ R("y", 24.8)
    b.add(box((0.27, 0.46, 0.016), 0.005, 2), g @ T(0, 0, 0.004), "armour")
    b.add(box((0.13, 0.22, 0.012), 0.004, 2), g @ T(0.02, 0, 0.018), "armour")
    for x in (-0.115, 0.115):
        for y in (-0.205, -0.135, 0.135, 0.205):
            b.add(cyl(0.0075, 0.008, 0.0015, 6), g @ T(x, y, 0.015), "steel", smooth=False)
    for y in (-0.08, 0.08):
        b.add(cyl(0.005, 0.006, 0.001, 6), g @ T(-0.03, y, 0.026), "steel", smooth=False)
        b.add(cyl(0.005, 0.006, 0.001, 6), g @ T(0.07, y, 0.026), "steel", smooth=False)
    # nose: lamp boxes behind bars, tow shackles
    for s in (-1, 1):
        lb = cut(box((0.10, 0.105, 0.085), 0.008, 2), [moved(box((0.06, 0.082, 0.062), 0.004, 1), T(0.04, 0, 0))])
        m = T(0.665, 0.205 * s, 0.285)
        b.add(lb, m, "frame")
        b.add(lathe([(0.030, 0), (0.030, 0.024), (0.027, 0.028), (0.024, 0.010), (0, 0.004)], 28), m @ T(0.012, 0, 0) @ AX["x"], "chrome")
        b.add(lathe([(0.028, 0.02), (0.02, 0.026), (0, 0.029)], 28), m @ T(0.012, 0, 0) @ AX["x"], "lamp")
        for z in (-0.018, 0.018):
            b.add(cyl(0.0035, 0.105, 0, 8), m @ T(0.054, 0, z) @ AX["y"], "steel")
        b.add(box((0.05, 0.016, 0.05), 0.004, 2), T(0.665, 0.10 * s, 0.205), "steel")
        b.tube([(0.68, 0.10 * s - 0.022, 0.20), (0.715, 0.10 * s - 0.02, 0.195), (0.728, 0.10 * s, 0.193), (0.715, 0.10 * s + 0.02, 0.195), (0.68, 0.10 * s + 0.022, 0.20)], 0.0075, "steel", 10)
    # front lower sensor bar: four small parking cameras' housing
    b.box((0.03, 0.12, 0.034), (0.685, 0, 0.30), "polymer", 0.006)
    b.cyl(0.010, 0.012, (0.70, 0.03, 0.30), "x", "glass", 0.002, 20)
    b.cyl(0.010, 0.012, (0.70, -0.03, 0.30), "x", "glass", 0.002, 20)
    # fenders over the tracks, with bent edges and brackets
    for s in (-1, 1):
        fen = prism([(-0.795, 0.315), (-0.70, 0.405), (0.46, 0.422), (0.55, 0.452), (0.675, 0.448), (0.805, 0.36), (0.811, 0.366), (0.679, 0.456), (0.548, 0.460), (0.458, 0.430), (-0.704, 0.413), (-0.801, 0.320)], 0.235, 0.0012, 1)
        b.add(fen, T(0, 0.39 * s, 0), "armour")
        for x in (-0.5, -0.17, 0.17, 0.5):
            b.add(prism([(0, 0), (0.055, 0), (0, -0.05)], 0.006, 0.001, 1), T(x, 0.27 * s + 0.028 * s, 0.415) @ R("z", 90 * s), "frame")
        # stowage: battery box ahead, tool box behind, jerrican rack
        bx = T(0.20, 0.395 * s, 0.487)
        b.add(box((0.34, 0.185, 0.115), 0.008, 3), bx, "armour")
        b.add(box((0.352, 0.197, 0.018), 0.005, 2), bx @ T(0, 0, 0.052), "armour")
        for x in (-0.11, 0.11):
            b.add(box((0.026, 0.008, 0.045), 0.002, 1), bx @ T(x, 0.097 * s, 0.026), "steel")
            b.add(cyl(0.005, 0.03, 0.001, 10), bx @ T(x, 0.103 * s, 0.045) @ AX["x"], "steel")
        for x in np.linspace(-0.13, 0.13, 7):
            b.add(box((0.008, 0.012, 0.06), 0.002, 1), bx @ T(x, 0.094 * s, -0.018), "armour")
        b.tube([(0.03, 0.31 * s, 0.50), (-0.03, 0.30 * s, 0.50), (-0.05, 0.27 * s, 0.47)], 0.012, "cable", 12, ribs=0.008)
        # suspension: rocker arms and hull-side dampers seen past the wheels
        for x in (-0.37, -0.185, 0.0, 0.185, 0.37):
            b.add(prism([(-0.02, -0.02), (0.02, -0.02), (0.085, 0.07), (0.05, 0.085)], 0.022, 0.005, 2), T(x, 0.295 * s, 0.105), "frame")
            b.add(cyl(0.024, 0.05, 0.003, 20), T(x + 0.067, 0.285 * s, 0.182) @ AX["y"], "steel")
        b.add(box((1.0, 0.03, 0.05), 0.006, 2), T(-0.02, 0.28 * s, 0.25), "frame")
        for x in (0.22, -0.22):  # return rollers
            b.add(cyl(0.032, 0.13, 0.004, 24), T(x, 0.395 * s, 0.345) @ AX["y"], "rubber")
            b.add(cyl(0.012, 0.16, 0.002, 12), T(x, 0.35 * s, 0.345) @ AX["y"], "steel")
    # stowage on the rear fenders: a rolled tarpaulin in its straps, a fuel can in its rack
    tarp = lathe([(0, -0.20), (0.02, -0.20), (0.055, -0.196), (0.062, -0.17), (0.060, -0.10), (0.064, -0.05), (0.059, 0.0), (0.064, 0.06), (0.061, 0.12), (0.063, 0.17), (0.055, 0.197), (0.02, 0.20), (0, 0.20)], 36)
    for v in tarp.verts:
        a = math.atan2(v.co.y, v.co.x)
        v.co.x *= 1 + 0.035 * math.sin(5 * a + 9 * v.co.z) + 0.02 * math.sin(11 * a - 23 * v.co.z)
        v.co.y *= 1 + 0.035 * math.sin(4 * a - 12 * v.co.z)
    b.add(tarp, T(-0.42, 0.40, 0.474) @ AX["x"], "fabric")
    for x in (-0.55, -0.30):
        b.lathe([(0.0655, -0.012), (0.0675, -0.012), (0.0675, 0.012), (0.0655, 0.012), (0.0655, -0.012)], (x, 0.40, 0.474), "x", "polymer", 36)
        b.box((0.03, 0.012, 0.02), (x, 0.462, 0.49), "steel", 0.003)
    can = cut(box((0.30, 0.14, 0.13), 0.022, 4), [moved(prism([(-0.10, -0.045), (-0.03, -0.045), (0.0, -0.015), (0.03, -0.045), (0.10, -0.045), (0.10, -0.040), (0.035, -0.040), (0.0, -0.005), (-0.035, -0.040), (-0.10, -0.040)], 0.01, 0, 1), T(0, 0.07 * k, 0.02)) for k in (-1, 1)])
    b.add(can, T(-0.45, -0.395, 0.487), "armour")
    b.cyl(0.022, 0.03, (-0.285, -0.395, 0.51), "x", "steel", 0.004, 24)
    for x in (-0.58, -0.33):
        b.box((0.022, 0.156, 0.006), (x, -0.395, 0.555), "polymer", 0.002)
        b.box((0.022, 0.005, 0.125), (x, -0.469, 0.495), "polymer", 0.002)
        b.box((0.022, 0.005, 0.125), (x, -0.321, 0.495), "polymer", 0.002)
    # engine deck: louvres in the recess, a fan under a mesh, muffler across the tail
    for i in range(9):
        b.add(box((0.026, 0.385, 0.004), 0.001, 1), T(-0.565 + i * 0.034, 0, 0.44) @ R("y", 38), "frame")
    b.box((0.30, 0.012, 0.03), (-0.43, 0.0, 0.437), "frame", 0.002)
    b.box((0.31, 0.41, 0.004), (-0.43, 0, 0.422), "soot", 0.001)
    b.cyl(0.05, 0.40, (-0.715, 0, 0.375), "y", "soot", 0.008, 32)
    for y in (-0.13, 0.0, 0.13):
        b.cyl(0.0525, 0.012, (-0.715, y, 0.375), "y", "steel", 0.002, 32)
    shield = cut(prism([(0.06 * math.cos(a), 0.06 * math.sin(a)) for a in np.linspace(1.2, 4.2, 14)] + [(0.057 * math.cos(a), 0.057 * math.sin(a)) for a in np.linspace(4.2, 1.2, 14)], 0.34, 0.0005, 1),
                 [moved(cyl(0.007, 0.3, 0, 10), T(-0.0, y, 0) @ R("y", a) @ T(0, 0, 0) @ AX["-x"] @ T(0, 0, 0.1)) for y in np.linspace(-0.15, 0.15, 11) for a in (-15, 10, 35)])
    b.add(shield, T(-0.715, 0, 0.375), "steel")
    b.tube([(-0.715, 0.17, 0.375), (-0.72, 0.215, 0.38), (-0.74, 0.225, 0.42), (-0.75, 0.225, 0.47)], 0.017, "soot", 16)
    b.box((0.012, 0.30, 0.10), (-0.668, 0, 0.27), "frame", 0.004)
    for y in (-0.1, 0, 0.1):
        b.box((0.012, 0.075, 0.075), (-0.677, y, 0.27), "polymer", 0.004)
        b.cyl(0.018, 0.02, (-0.688, y, 0.27), "x", "steel", 0.003, 20)
    b.add(prism([(0, -0.03), (0.05, -0.03), (0.05, 0.03), (0, 0.03)], 0.05, 0.006, 2), T(-0.72, 0, 0.18), "steel")
    b.cyl(0.02, 0.07, (-0.715, 0, 0.18), "z", "steel", 0.003, 20)
    # turret ring
    b.lathe([(0.205, 0), (0.205, 0.022), (0.198, 0.028), (0.15, 0.028), (0.15, 0)], (0.06, 0, 0.449), "z", "frame", 56)
    b.bolts([(0.06 + 0.182 * math.cos(a), 0.182 * math.sin(a), 0.479) for a in np.linspace(0, 2 * math.pi, 16, endpoint=False)], 0.006, 0.006)
    # deck cables, grab rails, filler cap, aerial foot
    b.tube([(-0.15, 0.12, 0.455), (-0.22, 0.17, 0.463), (-0.25, 0.235, 0.462), (-0.5, 0.245, 0.462), (-0.62, 0.23, 0.458)], 0.009, "cable", 10)
    b.tube([(-0.15, 0.10, 0.455), (-0.21, 0.15, 0.460), (-0.24, 0.215, 0.460), (-0.5, 0.225, 0.460), (-0.60, 0.21, 0.455)], 0.007, "cable", 10)
    for x in (-0.3, -0.45, -0.57):
        b.box((0.014, 0.05, 0.02), (x, 0.235, 0.464), "steel", 0.003)
    b.lathe([(0.032, 0), (0.032, 0.012), (0.028, 0.016), (0.024, 0.016), (0.024, 0.02), (0, 0.02)], (-0.2, -0.21, 0.45), "z", "steel", 28)
    b.tube([(-0.30, -0.245, 0.45), (-0.30, -0.245, 0.49), (-0.33, -0.245, 0.50), (-0.52, -0.245, 0.50), (-0.55, -0.245, 0.49), (-0.55, -0.245, 0.45)], 0.007, "steel", 10)
    # ---- running gear ----
    for k in range(PHASES):
        t = M.part(f"TrackL{k}", (0, 0.4, 0.2))
        track(t, k)
        t.uvfrom = "TrackL0" if k else None
        M.like(f"TrackR{k}", f"TrackL{k}", MIRROR, (0, -0.4, 0.2))
    # ---- side skirts: come off as it is shot up ----
    sk = M.part("SkirtL", (0, 0.505, 0.33), shed=0.7)
    pl = prism([(-0.60, 0.225), (0.46, 0.225), (0.56, 0.32), (0.56, 0.440), (0.45, 0.408), (-0.66, 0.392), (-0.66, 0.29)], 0.010, 0.003, 2)
    sk.add(pl, T(0, 0.512, 0), "armour")
    for x in (-0.41, -0.05, 0.31):
        sk.add(prism([(-0.155, 0.245), (0.155, 0.245), (0.155, 0.385), (-0.155, 0.385)], 0.008, 0.003, 2), T(x, 0.521, 0), "armour")
        for dx in (-0.135, 0.135):
            for z in (0.262, 0.368):
                sk.add(cyl(0.0075, 0.010, 0.0015, 6), T(x + dx, 0.527, z) @ AX["y"], "steel", smooth=False)
    for x in (-0.52, -0.2, 0.12, 0.45):
        sk.add(box((0.03, 0.03, 0.02), 0.004, 1), T(x, 0.498, 0.405), "steel")
    M.like("SkirtR", "SkirtL", MIRROR, (0, -0.505, 0.33), shed=0.45)
    # ---- turret: a yoke on the ring, the gun hung between its arms ----
    ry = (0.06, 0, 0.0)
    t = M.part("Turret", (0.06, 0, 0.48))
    t.lathe([(0.0, 0.0), (0.172, 0.0), (0.178, 0.006), (0.178, 0.030), (0.170, 0.038), (0.12, 0.042), (0, 0.042)], (0.06, 0, 0.478), "z", "frame", 56)
    t.bolts([(0.06 + 0.15 * math.cos(a), 0.15 * math.sin(a), 0.520) for a in np.linspace(0.2, 2 * math.pi + 0.2, 12, endpoint=False)], 0.006, 0.006)
    t.add(prism([(-0.10, 0.51), (0.13, 0.51), (0.10, 0.575), (-0.08, 0.575)], 0.24, 0.008, 3), T(0.05, 0, 0), "armour")
    for s in (-1, 1):
        arm = prism([(-0.10, 0.52), (0.10, 0.52), (0.072, 0.66), (0.062, 0.80), (0.03, 0.84), (-0.03, 0.84), (-0.062, 0.80), (-0.085, 0.64)], 0.034, 0.008, 3)
        arm = cut(arm, [moved(prism([(-0.045, 0.60), (0.045, 0.60), (0.032, 0.70), (-0.04, 0.70)], 0.08, 0.006, 1), Matrix())])
        t.add(arm, T(0.06, 0.135 * s, 0), "armour")
        t.add(lathe([(0.052, 0), (0.052, 0.016), (0.046, 0.022), (0.026, 0.024), (0.026, 0.034), (0.02, 0.038), (0, 0.038)], 32), T(0.06, 0.152 * s, 0.785) @ AX["y" if s > 0 else "-y"], "steel")
        t.bolts([(0.06 + 0.038 * math.cos(a), 0.176 * s, 0.785 + 0.038 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 6, endpoint=False)], 0.0045, 0.005, "y" if s > 0 else "-y")
    # elevation motor on the right arm, slip-ring cable up to the gun
    t.cyl(0.032, 0.09, (-0.035, -0.19, 0.60), "x", "frame", 0.004, 28)
    t.cyl(0.026, 0.03, (-0.095, -0.19, 0.60), "x", "steel", 0.003, 24)
    t.box((0.05, 0.05, 0.07), (0.03, -0.18, 0.60), "frame", 0.006)
    for i in range(5):
        t.cyl(0.0345, 0.005, (-0.068 + i * 0.015, -0.19, 0.60), "x", "frame", 0.001, 28)
    # ammunition: a 400-round box on the left arm, chute up to the feed tray
    ab = M.part("AmmoBox", (0.02, 0.27, 0.62), "Turret", shed=0.3)
    ab.box((0.27, 0.135, 0.20), (0.02, 0.265, 0.635), "armour", 0.008, 3)
    ab.box((0.28, 0.145, 0.016), (0.02, 0.265, 0.728), "armour", 0.005)
    for x in (-0.07, 0.11):
        ab.box((0.022, 0.008, 0.05), (x, 0.336, 0.70), "steel", 0.002)
    for z in (0.57, 0.605, 0.64):
        ab.box((0.22, 0.010, 0.010), (0.02, 0.334, z), "armour", 0.003)
    ab.box((0.18, 0.03, 0.03), (0.02, 0.19, 0.56), "steel", 0.004)
    ab.tube([(-0.03, 0.265, 0.785), (0.05, 0.265, 0.785)], 0.006, "steel", 8)
    ab.tube([(-0.03, 0.265, 0.74), (-0.03, 0.265, 0.785)], 0.006, "steel", 8)
    ab.tube([(0.05, 0.265, 0.74), (0.05, 0.265, 0.785)], 0.006, "steel", 8)
    # smoke launchers either side of the yoke
    for s in (-1, 1):
        for i in range(3):
            m = T(0.15 - 0.045 * i, (0.150 + 0.035 * i) * s, 0.545) @ R("z", s * (10 + 18 * i)) @ R("y", -35)
            t.add(cut(cyl(0.0215, 0.10, 0.002, 24), [moved(cyl(0.0175, 0.06, 0, 24), T(0, 0, 0.035))]), m @ AX["x"], "frame")
            t.add(cyl(0.0178, 0.006, 0.001, 24), m @ T(0.030, 0, 0) @ AX["x"], "rubber")
    # ---- the gun: a belt-fed 7.62 machine gun in a cradle with its sight ----
    gp = (0.06, 0, 0.785)
    g = M.part("Gun", gp, "Turret")
    cr = cut(box((0.46, 0.105, 0.075), 0.006, 2), [moved(box((0.36, 0.074, 0.08), 0.004, 1), T(0.0, 0, 0.022))])
    g.add(cr, T(0.08, 0, 0.752), "frame")
    g.cyl(0.024, 0.23, gp, "y", "steel", 0.003, 28)
    for x in (-0.09, 0.0, 0.09, 0.18, 0.27):
        g.box((0.03, 0.11, 0.006), (x, 0, 0.718), "frame", 0.002)
    rec = prism([(-0.20, 0.755), (0.20, 0.755), (0.20, 0.812), (0.175, 0.824), (-0.02, 0.828), (-0.05, 0.842), (-0.17, 0.842), (-0.20, 0.815)], 0.062, 0.004, 2)
    g.add(rec, None, "gun")
    g.add(prism([(-0.02, 0.828), (0.13, 0.826), (0.12, 0.846), (-0.01, 0.849)], 0.070, 0.004, 2), None, "gun")
    g.box((0.10, 0.045, 0.020), (0.055, 0.055, 0.822), "gun", 0.003)
    for x in np.linspace(-0.14, 0.17, 6):
        g.cyl(0.0035, 0.066, (x, 0, 0.775), "y", "steel", 0.0005, 10)
    g.box((0.055, 0.004, 0.026), (0.06, -0.032, 0.80), "soot", 0.001)
    g.lathe([(0.026, 0), (0.026, 0.05), (0.022, 0.056), (0, 0.056)], (-0.20, 0, 0.79), "-x", "gun", 24)
    g.cyl(0.008, 0.05, (-0.10, -0.055, 0.795), "y", "steel", 0.002, 12)
    # feed chute: a flexible steel belt guide from the box, cartridges showing at the tray
    n = 15
    P = [(0.05, 0.265, 0.745), (0.05, 0.262, 0.83), (0.052, 0.20, 0.885), (0.055, 0.125, 0.872), (0.055, 0.075, 0.838)]
    c = np.array(P)
    tt = np.linspace(0, 1, n)
    cs = np.array([np.interp(tt, np.linspace(0, 1, len(c)), c[:, k]) for k in range(3)]).T
    for _ in range(2):
        cs[1:-1] = (cs[:-2] + 2 * cs[1:-1] + cs[2:]) / 4
    for i in range(n):
        d = cs[min(i + 1, n - 1)] - cs[max(i - 1, 0)]
        a = math.degrees(math.atan2(d[2], -d[1]))
        g.add(cut(box((0.084, 0.021, 0.022), 0.002, 1), [box((0.072, 0.05, 0.013), 0, 1)]), T(*cs[i]) @ R("x", -a), "steel")
    for i in range(3):
        g.add(lathe([(0, 0), (0.006, 0), (0.006, 0.045), (0.004, 0.052), (0.004, 0.06), (0, 0.07)], 12), T(0.02, 0.075 - i * 0.014, 0.836) @ AX["x"], "brass")
    # the sight: day camera, thermal window and range finder in an armoured pod, on the cradle's right
    e = T(0.09, -0.118, 0.905)
    pod = cut(box((0.21, 0.125, 0.115), 0.012, 3), [moved(box((0.03, 0.105, 0.095), 0.006, 1), T(0.105, 0, 0))])
    g.add(pod, e, "armour")
    g.add(box((0.235, 0.14, 0.010), 0.004, 2), e @ T(0.012, 0, 0.063), "armour")
    g.add(box((0.006, 0.100, 0.090), 0.001, 1), e @ T(0.088, 0, 0), "polymer")
    for y, z, r in ((0.024, 0.016, 0.026), (-0.030, 0.020, 0.017), (-0.030, -0.024, 0.014), (0.026, -0.030, 0.008)):
        g.add(lathe([(r, 0), (r, 0.012), (r - 0.003, 0.014), (r - 0.004, 0.005)], 32), e @ T(0.090, y, z) @ AX["x"], "steel")
        g.add(lathe([(r - 0.003, 0.004), (r * 0.6, 0.0075), (0, 0.009)], 32), e @ T(0.090, y, z) @ AX["x"], "glass")
    g.add(box((0.08, 0.05, 0.05), 0.006, 2), e @ T(-0.02, 0.02, -0.075), "frame")
    g.add(box((0.05, 0.085, 0.02), 0.004, 2), e @ T(-0.02, 0.06, -0.09), "frame")
    for x in np.linspace(-0.08, 0.02, 6):
        g.add(box((0.007, 0.004, 0.075), 0.001, 1), e @ T(x, -0.064, 0), "frame")
    g.tube([(-0.01, -0.10, 0.90), (-0.07, -0.09, 0.88), (-0.10, -0.06, 0.80), (-0.10, -0.055, 0.74), (0.0, -0.06, 0.70)], 0.008, "cable", 10)
    # gun shield: two plates ahead of the arms
    for s in (-1, 1):
        g.add(prism([(-0.075, -0.085), (0.075, -0.085), (0.085, 0.03), (0.055, 0.085), (-0.075, 0.085)], 0.009, 0.003, 2),
              T(0.245, 0.105 * s, 0.80) @ R("z", 90 - 14 * s) @ S(s, 1, 1) if s > 0 else T(0.245, 0.105 * s, 0.80) @ R("z", 90 + 14) @ S(-1, 1, 1), "armour")
        g.add(box((0.02, 0.05, 0.02), 0.003, 1), T(0.235, 0.06 * s, 0.765), "frame")
        for z in (0.745, 0.85):
            g.add(cyl(0.006, 0.014, 0.001, 6), T(0.252, 0.10 * s, z) @ AX["x"], "steel", smooth=False)
    # ---- barrel: slides back on each shot ----
    br = M.part("Barrel", (0.30, 0, 0.79), "Gun", recoil=0.03)
    br.lathe([(0.0, -0.10), (0.017, -0.10), (0.017, 0.02), (0.0145, 0.03), (0.0145, 0.10), (0.0125, 0.12), (0.0115, 0.36), (0.0115, 0.405), (0.0155, 0.41), (0.0155, 0.462), (0.012, 0.468), (0.005, 0.468), (0.004, 0.40), (0, 0.40)], (0.27, 0, 0.79), "x", "gun", 28)
    for i in range(5):
        br.lathe([(0.0145, 0), (0.0195, 0.001), (0.0195, 0.005), (0.0145, 0.006), (0.0145, 0)], (0.32 + i * 0.012, 0, 0.79), "x", "gun", 28)
    br.cyl(0.0065, 0.26, (0.40, 0, 0.765), "x", "steel", 0.001, 16)
    br.box((0.026, 0.026, 0.045), (0.53, 0, 0.782), "gun", 0.004)
    for a in range(0, 360, 60):
        br.add(box((0.032, 0.005, 0.004), 0.001, 1), T(0.708, 0, 0.79) @ R("x", a) @ T(0, 0, 0.0148), "soot")
    # ---- aerials, sway in the game ----
    a = M.part("Antenna", (-0.02, -0.10, 0.575), "Turret", sway=1)
    a.lathe([(0.016, 0), (0.016, 0.02), (0.010, 0.03), (0.010, 0.06), (0.006, 0.07), (0, 0.07)], (-0.045, -0.095, 0.572), "z", "rubber", 20)
    a.tube([(-0.045, -0.095, 0.63), (-0.047, -0.095, 0.80), (-0.052, -0.095, 0.98), (-0.062, -0.095, 1.18)], 0.0028, "polymer", 8)
    a.lathe([(0.005, 0), (0.005, 0.012), (0, 0.014)], (-0.062, -0.095, 1.18), "z", "rubber", 12)
    M.lift, M.info_mud = 0.016, 0.30
    M.camo = ((62, 66, 54), 0.42)
    M.seams = [("Body", 0, v) for v in (-0.64, -0.12, 0.38)]
    M.muzzles = [("Barrel", (0.74, 0, 0.79))]
    M.fx = {"smoke": [(-0.43, 0, 0.45)], "spark": [(0.05, 0.12, 0.60), (-0.2, 0.2, 0.46), (0.3, -0.2, 0.44)], "fire": [(-0.4, 0, 0.44)], "exhaust": [(-0.75, 0.225, 0.47)]}
    M.decals = [("P-07", "Body", (0.20, 0.395, 0.548), "z", 0.055), ("P-07", "Body", (0.20, -0.395, 0.548), "z", 0.055), ("7.62x51", "AmmoBox", (0.02, 0.333, 0.685), "y", 0.026), ("P-07", "Gun", (0.09, -0.18, 0.905), "-y", 0.03)]
    return M
