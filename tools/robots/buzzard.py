"""Drone_Buzzard: the large modern gunship drone, 5 m long, four tilting ducted fans (docs/design/robots.md). x forward, y left, z up."""
from kit import *

DX, DY, DZ, DR = 1.32, 1.52, 1.25, 0.72
G = 1.0  # height of the fuselage's belly


def panel(p, pts, th, m, mat="armour", bolts=0.0, sym=False):
    """A skin plate with a row of fasteners round its edge."""
    p.add(prism(pts, th, 0.003, 2), m, mat, sym=sym)
    if bolts:
        q = pts + pts[:1]
        cx, cz = sum(a[0] for a in pts) / len(pts), sum(a[1] for a in pts) / len(pts)
        for (x0, z0), (x1, z1) in zip(q, q[1:]):
            n = max(1, int(math.hypot(x1 - x0, z1 - z0) / bolts))
            for i in range(n):
                t = (i + 0.5) / n
                x, z = x0 + (x1 - x0) * t, z0 + (z1 - z0) * t
                k = 1 - 0.03 / max(0.05, math.hypot(x - cx, z - cz))
                p.add(cyl(0.007, th + 0.006, 0.001, 8), m @ T(cx + (x - cx) * k, 0, cz + (z - cz) * k) @ AX["y"], "steel", smooth=False, sym=sym)


def build():
    M = Model("Drone_Buzzard")
    M.palette = {"armour": dict(PALETTE["armour"], tint=(82, 86, 80), tile=1.1), "frame": dict(PALETTE["frame"], tint=(46, 48, 48), tile=0.9), "stencil": (150, 150, 142)}
    b = M.part("Body")
    # ---- fuselage: faceted armoured spine, sensor nose, engine hump, tail boom ----
    fus = loft([(-2.35, 0.10, 1.30, 1.50, 3.5), (-2.0, 0.17, 1.22, 1.56, 3.5), (-1.45, 0.34, 1.06, 1.72, 4), (-0.70, 0.44, 0.98, 1.80, 4.5), (0.10, 0.44, 0.98, 1.74, 4.5), (0.85, 0.42, 1.00, 1.62, 4.2),
                (1.45, 0.36, 1.03, 1.52, 3.8), (1.95, 0.25, 1.08, 1.42, 3.2), (2.25, 0.13, 1.14, 1.34, 2.6), (2.34, 0.05, 1.20, 1.29, 2.2)], 44, 4.0, sub=4)
    cuts = []
    for s in (-1, 1):
        cuts += [moved(box((0.34, 0.16, 0.20), 0.02, 1), T(-0.32, 0.47 * s, 1.60)), moved(box((0.42, 0.05, 0.16), 0.01, 1), T(-1.05, 0.435 * s, 1.45))]
    # panel seams: real grooves
    for x in (-1.7, -0.62, 0.02, 0.62, 1.18, 1.72):
        cuts.append(moved(cut(box((0.008, 1.2, 1.2), 0, 1), [box((0.02, 1.16 * 0.0 + 0.01, 0.01), 0, 1)]), T(x, 0, 1.4)) if False else moved(box((0.006, 1.4, 0.012), 0, 1), T(x, 0, 1.0 - 0.02)))
    b.add(cut(fus, cuts), None, "armour")
    # ring seams stand as thin raised straps with rivets
    # side armour: big overlapping plates over the crew-less middle
    for s in (-1, 1):
        panel(b, [(-0.62, 1.10), (0.58, 1.10), (0.70, 1.24), (0.62, 1.44), (-0.10, 1.48), (-0.62, 1.48)], 0.022, T(0, 0.452 * s, 0), bolts=0.12)
        panel(b, [(0.72, 1.12), (1.32, 1.14), (1.42, 1.26), (1.30, 1.42), (0.80, 1.44), (0.76, 1.24)], 0.018, T(0, 0.418 * s, 0) @ R("z", -4.5 * s), bolts=0.12)
        for x in np.linspace(-0.19, -0.45, 7):  # intake splitter vanes
            b.add(box((0.008, 0.10, 0.18), 0.002, 1), T(x, 0.42 * s, 1.60) @ R("z", 30 * s), "frame")
        b.add(box((0.33, 0.02, 0.19), 0.004, 1), T(-0.32, 0.385 * s, 1.60), "soot")
        for i in range(6):  # cooler louvres
            b.add(box((0.40, 0.030, 0.005), 0.001, 1), T(-1.05, 0.432 * s, 1.385 + i * 0.026) @ R("x", 35 * s), "frame")
        b.add(box((0.40, 0.01, 0.15), 0.002, 1), T(-1.05, 0.405 * s, 1.45), "soot")
        # hand holds and steps, grounding lug, vents
        b.tube([(0.2, 0.455 * s, 1.56), (0.2, 0.50 * s, 1.57), (0.40, 0.50 * s, 1.57), (0.40, 0.455 * s, 1.56)], 0.010, "steel", 10)
        # exhaust: a hot stub each side of the hump, with a cooling shroud
        m = T(-1.30, 0.27 * s, 1.76) @ R("z", 180 - 24 * s) @ R("y", -18)
        b.add(lathe([(0.085, -0.16), (0.095, 0.0), (0.105, 0.16), (0.098, 0.165), (0.088, 0.0), (0.080, -0.10), (0, -0.10)], 40), m @ AX["x"], "soot")
        b.add(lathe([(0.118, -0.12), (0.126, 0.08), (0.120, 0.082), (0.112, -0.12), (0.118, -0.12)], 40), m @ AX["x"], "alloy")
        for i in range(8):
            b.add(box((0.02, 0.026, 0.006), 0.001, 1), m @ R("x", 45 * i) @ T(-0.02, 0, 0.108), "steel")
    # engine hump with its hatch, filler caps, spine beacon off
    b.add(loft([(-1.55, 0.10, 1.66, 1.74), (-1.35, 0.24, 1.64, 1.86), (-0.75, 0.29, 1.66, 1.95), (-0.20, 0.25, 1.64, 1.90), (0.10, 0.10, 1.62, 1.76)], 32, 3.6), None, "armour")
    b.add(cut(box((0.44, 0.34, 0.014), 0.005, 2), [moved(box((0.30, 0.010, 0.05), 0, 1), T(0, y, 0)) for y in np.linspace(-0.11, 0.11, 7)]), T(-0.62, 0, 1.952), "frame")
    for x in (-0.80, -0.44):
        for y in (-0.145, 0.145):
            b.bolts([(x, y, 1.960)], 0.009, 0.008)
    for x in (0.30, 0.52):
        b.lathe([(0.045, 0), (0.045, 0.012), (0.035, 0.02), (0, 0.02)], (x, 0.12, 1.700 - (x - 0.3) * 0.13), "z", "steel", 28)
    b.lathe([(0, 0), (0.07, 0), (0.075, 0.02), (0.055, 0.05), (0, 0.06)], (0.75, 0, 1.63), "z", "polymer", 32)
    b.lathe([(0, 0), (0.05, 0), (0.052, 0.015), (0.035, 0.034), (0, 0.04)], (1.02, 0, 1.585), "z", "polymer", 32)
    for i, (x, h) in enumerate(((-0.05, 0.34), (-1.75, 0.42))):
        b.add(prism([(0.05, 0), (-0.06, 0), (-0.09, h), (-0.045, h)], 0.012, 0.004, 2), T(x, 0, 1.69 if i == 0 else 1.60), "polymer")
    # ---- cross beams out to the ducts, faired, with their actuators ----
    for sx in (-1, 1):
        x = DX * sx
        zc = 1.33 if sx > 0 else 1.40
        for s in (-1, 1):
            w = loft([(0.0, 0.17, -0.075, 0.075), (0.25, 0.15, -0.065, 0.065), (0.46, 0.12, -0.055, 0.055), (0.50, 0.12, -0.055, 0.055)], 28, 2.8)
            x0 = 0.26 if sx > 0 else 0.27
            dz = DZ + 0.02 - zc
            m = T(x, x0 * s, zc) @ R("z", 90 * s) @ R("y", -math.degrees(math.atan2(dz, 0.5)))
            b.add(w, m, "armour")
            b.add(cyl(0.095, 0.06, 0.008, 36), T(x, (DY - DR - 0.085) * s, DZ) @ AX["y"], "steel")
            b.add(cyl(0.070, 0.09, 0.006, 36), T(x, (DY - DR - 0.060) * s, DZ) @ AX["y"], "chrome")
            for i in range(10):
                a = math.radians(36 * i)
                b.add(cyl(0.007, 0.012, 0.001, 6), T(x + 0.082 * math.cos(a), (DY - DR - 0.052) * s, DZ + 0.082 * math.sin(a)) @ AX["y"], "steel", smooth=False)
            b.tube([(x - 0.10, 0.36 * s, zc + 0.03), (x - 0.15, 0.50 * s, DZ + 0.10), (x - 0.12, 0.66 * s, DZ + 0.12), (x - 0.05, 0.74 * s, DZ + 0.08)], 0.016, "cable", 12, ribs=0.014)
            b.tube([(x - 0.12, 0.36 * s, zc), (x - 0.18, 0.50 * s, DZ + 0.05), (x - 0.14, 0.66 * s, DZ + 0.07), (x - 0.07, 0.73 * s, DZ + 0.03)], 0.010, "cable", 10)
    # ---- V tail ----
    for s in (-1, 1):
        f = prism([(-0.36, 0), (0.18, 0), (-0.12, 0.62), (-0.34, 0.62)], 0.034, 0.012, 3)
        m = T(-2.0, 0.10 * s, 1.46) @ R("x", -34 * s)
        b.add(f, m, "armour")
        b.add(prism([(-0.375, 0.05), (-0.365, 0.05), (-0.345, 0.58), (-0.355, 0.58)], 0.02, 0.002, 1), m, "frame")
        b.add(box((0.26, 0.05, 0.035), 0.008, 2), m @ T(-0.23, 0, 0.625), "frame")
    b.tube([(-2.34, 0, 1.40), (-2.55, 0, 1.40), (-2.72, 0, 1.405)], 0.012, "polymer", 10)
    # nose: forward cameras in armoured glass, pitot
    for s in (-1, 1):
        m = T(1.98, 0.205 * s, 1.235) @ R("z", 14 * s)
        b.add(cut(box((0.26, 0.13, 0.15), 0.022, 3), [moved(box((0.08, 0.10, 0.115), 0.008, 1), T(0.13, 0, 0))]), m, "armour")
        b.add(box((0.012, 0.10, 0.115), 0.002, 1), m @ T(0.086, 0, 0), "polymer")
        for z, r in ((0.024, 0.030), (-0.030, 0.019)):
            b.add(lathe([(r, 0), (r, 0.020), (r - 0.004, 0.022), (r - 0.005, 0.006)], 32), m @ T(0.09, 0, z) @ AX["x"], "steel")
            b.add(lathe([(r - 0.004, 0.006), (r * 0.6, 0.011), (0, 0.013)], 32), m @ T(0.09, 0, z) @ AX["x"], "glass")
        b.add(prism([(-0.55, -0.02), (0.30, -0.02), (0.36, 0.01), (0.30, 0.05), (-0.50, 0.09)], 0.014, 0.004, 2), T(1.72, 0.222 * s, 1.43) @ R("z", -14 * s) @ R("x", 34 * s), "armour")
    b.tube([(2.30, 0, 1.20), (2.50, 0, 1.195), (2.62, 0, 1.195)], 0.009, "steel", 10)
    # stub racks for the pods, ammunition fairing behind the turret
    for s in (-1, 1):
        b.add(prism([(-0.30, -0.10), (0.30, -0.10), (0.20, 0.10), (-0.24, 0.10)], 0.10, 0.012, 2), T(0.0, 0.60 * s, 1.13) @ R("x", 0), "armour")
        b.add(box((0.44, 0.24, 0.07), 0.012, 2), T(0.0, 0.50 * s, 1.21), "armour")
        for x in (-0.18, 0.18):
            b.add(box((0.05, 0.05, 0.05), 0.008, 2), T(x, 0.62 * s, 1.03), "steel")
    b.add(loft([(0.45, 0.10, 0.93, 1.02), (0.70, 0.24, 0.90, 1.05), (1.15, 0.25, 0.90, 1.05), (1.30, 0.20, 0.93, 1.05)], 28, 3.2), None, "frame")
    b.lathe([(0.20, 0), (0.20, -0.05), (0.185, -0.06), (0.0, -0.06)], (1.55, 0, 1.06), "z", "steel", 48)
    # ---- skirted struts: fore and aft on each side, fold in after take-off ----
    g = M.part("GearL", (0.0, 0.36, 1.05), gear=1)
    for x in (-0.95, 0.80):
        g.add(cyl(0.032, 0.62, 0.004, 24), T(x, 0.50, 0.75) @ R("x", 26), "steel")
        g.add(cyl(0.021, 0.42, 0.003, 20), T(x, 0.615, 0.50) @ R("x", 26), "chrome")
        g.add(cyl(0.042, 0.05, 0.004, 24), T(x, 0.545, 0.655) @ R("x", 26), "frame")
        g.add(cyl(0.040, 0.14, 0.005, 24), T(x, 0.37, 1.03) @ AX["x"], "frame")
        g.add(cyl(0.019, 0.50, 0.002, 16), T(x + 0.17, 0.485, 0.80) @ R("x", 26) @ R("y", 38), "steel")
        g.add(box((0.20, 0.11, 0.05), 0.012, 3, (0.8, 0.7)), T(x, 0.705, 0.315), "frame")
        g.add(cyl(0.017, 0.13, 0.002, 14), T(x, 0.690, 0.33) @ AX["x"], "steel")
        g.tube([(x - 0.03, 0.40, 0.98), (x - 0.055, 0.52, 0.76), (x - 0.045, 0.60, 0.55)], 0.007, "cable", 8)
    g.tube([(-1.15, 0.72, 0.31), (-1.12, 0.72, 0.29), (0.0, 0.72, 0.285), (0.98, 0.72, 0.29), (1.10, 0.72, 0.34)], 0.030, "alloy", 16)
    for x in (-0.95, 0.0, 0.80):
        g.tube([(x - 0.10, 0.72, 0.279), (x + 0.10, 0.72, 0.279)], 0.035, "rubber", 16)
    M.like("GearR", "GearL", MIRROR, (0.0, -0.36, 1.05), gear=1)
    # ---- ducts: a real aerofoil ring, stator vanes, motor pod ----
    d = M.part("DuctFL", (DX, DY, DZ), tilt=1)
    ring = [(DR, 0.17), (DR + 0.012, 0.195), (DR + 0.045, 0.210), (DR + 0.085, 0.195), (DR + 0.105, 0.15), (DR + 0.100, 0.0), (DR + 0.070, -0.13), (DR + 0.030, -0.215), (DR + 0.018, -0.215), (DR + 0.012, -0.12), (DR, -0.02), (DR, 0.17)]
    d.add(lathe(ring, 88), T(DX, DY, DZ), "armour")
    d.lathe([(DR + 0.018, -0.200), (DR + 0.034, -0.214), (DR + 0.034, -0.224), (DR + 0.012, -0.224), (DR + 0.012, -0.205), (DR + 0.018, -0.200)], (DX, DY, DZ), "z", "steel", 88)
    d.lathe([(DR - 0.001, 0.04), (DR - 0.004, 0.035), (DR - 0.004, -0.035), (DR - 0.001, -0.04)], (DX, DY, DZ), "z", "rubber", 88)
    for a in range(0, 360, 30):  # ring straps and access covers
        m = T(DX, DY, DZ) @ R("z", a + 15)
        d.add(box((0.012, 0.055, 0.20), 0.004, 1), m @ T(DR + 0.101, 0, 0.055) @ R("y", 2), "frame")
        d.bolts([tuple(m @ Vector((DR + 0.045, y, 0.211))) for y in (-0.10, 0.10)], 0.007, 0.004)
    d.add(cyl(0.10, 0.07, 0.008, 36), T(DX, DY - DR - 0.118 + 0.02, DZ) @ AX["y"], "steel")
    d.add(box((0.26, 0.10, 0.20), 0.02, 3), T(DX, DY - DR - 0.075, DZ - 0.01), "armour")
    for k in range(5):  # stators, below the fan
        m = T(DX, DY, DZ - 0.11) @ R("z", 72 * k - 90)
        v = loft([(0.10, 0.012, -0.055, 0.055, 2.2), (0.40, 0.010, -0.045, 0.045, 2.2), (DR + 0.015, 0.012, -0.055, 0.055, 2.2)], 16, 2.2, sub=2)
        d.add(v, m, "frame")
    d.lathe([(0, -0.24), (0.03, -0.235), (0.075, -0.20), (0.115, -0.14), (0.125, -0.06), (0.125, 0.0), (0.110, 0.015), (0, 0.015)], (DX, DY, DZ), "z", "frame", 48)
    for i in range(12):
        d.add(box((0.05, 0.006, 0.06), 0.001, 1), T(DX, DY, DZ - 0.09) @ R("z", 30 * i + 6) @ T(0.118, 0, 0), "alloy")
    d.tube([(DX, DY - DR - 0.05, DZ - 0.17), (DX, DY - 0.45, DZ - 0.165), (DX, DY - 0.13, DZ - 0.15)], 0.010, "cable", 10)
    f = M.part("FanFL", (DX, DY, DZ + 0.06), "DuctFL", spin=1)
    f.lathe([(0, 0.17), (0.03, 0.165), (0.07, 0.135), (0.10, 0.08), (0.112, 0.02), (0.112, -0.035), (0, -0.035)], (DX, DY, DZ + 0.06), "z", "alloy", 48)
    for i in range(6):
        m = T(DX, DY, DZ + 0.06) @ R("z", 60 * i)
        f.add(blade(0.10, DR - 0.012, 0.16, 0.115, 38, 14, 0.10, 18, 9, sweep=-0.05), m, "carbon")
        f.add(cyl(0.030, 0.05, 0.004, 20), m @ T(0.115, 0, 0.0) @ AX["x"], "steel")
    for nm, k, sx, sy, sp in (("FR", MIRROR, 1, -1, -1), ("BL", S(-1, 1, 1), -1, 1, -1), ("BR", S(-1, -1, 1), -1, -1, 1)):
        M.like("Duct" + nm, "DuctFL", k, (DX * sx, DY * sy, DZ), tilt=1)
        M.like("Fan" + nm, "FanFL", k, (DX * sx, DY * sy, DZ + 0.06), "Duct" + nm, spin=sp)
    # ---- chin turret with a three-barrel gun and its own sight ----
    t = M.part("Turret", (1.55, 0, 1.0))
    t.lathe([(0, 0), (0.175, 0), (0.18, -0.015), (0.17, -0.07), (0.14, -0.09), (0, -0.09)], (1.55, 0, 1.0), "z", "frame", 48)
    for s in (-1, 1):
        t.add(prism([(-0.11, 0.94), (0.11, 0.94), (0.075, 0.80), (0.05, 0.75), (-0.05, 0.75), (-0.09, 0.80)], 0.035, 0.008, 3), T(1.55, 0.145 * s, 0), "armour")
        t.lathe([(0.055, 0), (0.055, 0.016), (0.03, 0.024), (0, 0.024)], (1.55, 0.163 * s, 0.80), "y" if s > 0 else "-y", "steel", 32)
    u = M.part("Gun", (1.55, 0, 0.80), "Turret")
    u.cyl(0.030, 0.26, (1.55, 0, 0.80), "y", "steel", 0.004, 28)
    u.box((0.42, 0.17, 0.15), (1.50, 0, 0.80), "frame", 0.014, 3)
    u.cyl(0.078, 0.12, (1.74, 0, 0.79), "x", "gun", 0.006, 40)
    u.cyl(0.045, 0.16, (1.36, 0.0, 0.875), "x", "steel", 0.005, 28)
    u.box((0.16, 0.10, 0.09), (1.42, -0.13, 0.80), "gun", 0.01)
    u.tube([(1.42, -0.18, 0.80), (1.36, -0.215, 0.85), (1.30, -0.18, 0.93), (1.28, -0.10, 0.98)], 0.036, "steel", 16, ribs=0.022)
    u.add(cut(box((0.17, 0.11, 0.11), 0.014, 3), [moved(box((0.03, 0.088, 0.088), 0.006, 1), T(0.085, 0, 0))]), T(1.60, 0.10 + 0.0, 0.70 - 0.02), "armour")
    u.lathe([(0.030, 0), (0.030, 0.012), (0.026, 0.004), (0, 0.010)], (1.672, 0.085, 0.69), "x", "glass", 32)
    u.lathe([(0.015, 0), (0.015, 0.010), (0, 0.008)], (1.672, 0.130, 0.665), "x", "glass", 24)
    r = M.part("Barrels", (1.80, 0, 0.79), "Gun", barrels=1)
    r.cyl(0.066, 0.05, (1.82, 0, 0.79), "x", "gun", 0.005, 36)
    for i in range(3):
        a = math.radians(120 * i + 90)
        y, z = 0.034 * math.cos(a), 0.79 + 0.034 * math.sin(a)
        r.lathe([(0, 0), (0.0205, 0), (0.0195, 0.12), (0.0165, 0.14), (0.0155, 0.62), (0.0195, 0.625), (0.0195, 0.70), (0.0165, 0.705), (0.010, 0.705), (0.009, 0.62), (0, 0.62)], (1.84, y, z), "x", "gun", 24)
    for x in (2.06, 2.36, 2.47):
        r.add(cut(cyl(0.062, 0.018, 0.003, 36), [moved(cyl(0.012, 0.1, 0, 16), R("z", 120 * i + 60) @ T(0.040, 0, 0)) for i in range(3)]), T(x, 0, 0.79) @ AX["x"], "steel")
    # ---- rocket pods: nineteen tubes each; shot off or dropped as it is hurt ----
    p = M.part("PodL", (0.0, 0.62, 0.90), shed=0.55)
    p.add(cut(lathe([(0, -0.52), (0.05, -0.52), (0.11, -0.44), (0.135, -0.32), (0.140, 0.30), (0.135, 0.36), (0.128, 0.375), (0, 0.375)], 48),
              [moved(cyl(0.0215, 0.34, 0, 18), T(0.054 * k * math.cos(math.radians(a)), 0.054 * k * math.sin(math.radians(a)), 0.30)) for k, a in [(0, 0)] + [(1, 60 * i) for i in range(6)] + [(1.93, 30 * i) for i in range(12)]]), T(0.05, 0.62, 0.86) @ AX["x"], "armour")
    for k, a in [(0, 0)] + [(1, 60 * i) for i in range(6)] + [(1.93, 30 * i) for i in range(12)]:
        p.lathe([(0.017, -0.05), (0.016, 0.0), (0.009, 0.045), (0, 0.06)], (0.33, 0.62 + 0.054 * k * math.cos(math.radians(a)), 0.86 + 0.054 * k * math.sin(math.radians(a))), "x", "alloy", 14)
    for x in (-0.18, 0.02, 0.30):
        p.lathe([(0.139, -0.014), (0.145, -0.012), (0.145, 0.012), (0.139, 0.014), (0.139, -0.014)], (x, 0.62, 0.86), "x", "steel", 48)
    for x in (-0.18, 0.18):
        p.box((0.06, 0.03, 0.04), (x, 0.62, 1.005), "steel", 0.006)
    M.like("PodR", "PodL", MIRROR, (0.0, -0.62, 0.90), shed=0.4)
    # ---- skins that come away: engine cowl, side plate ----
    c = M.part("CowlL", (-1.05, 0.40, 1.25), shed=0.75)
    panel(c, [(-1.42, 1.12), (-0.72, 1.08), (-0.70, 1.34), (-1.40, 1.36)], 0.016, T(0, 0.440, 0) @ T(-1.05, 0, 0) @ R("z", 7.5) @ T(1.05, 0, 0), bolts=0.10)
    M.like("CowlR", "CowlL", MIRROR, (-1.05, -0.40, 1.25), shed=0.6)
    M.lift = -0.244
    M.camo = ((58, 62, 56), 0.75)
    M.seams = [("Body", 0, v) for v in (-1.72, -1.46, -0.66, 0.0, 0.66, 1.12, 1.62, 2.06)] + [("Body", 2, v) for v in (1.34, 1.60)] + [("DuctFL", 0, DX), ("DuctFL", 1, DY), ("DuctFL", 2, DZ - 0.06)]
    M.rivets = 0.055
    M.dirt = 0.55
    M.muzzles = [("Barrels", (2.56, 0, 0.79))]
    M.fx = {"smoke": [(-1.0, 0, 1.7), (-1.3, 0.3, 1.5)], "spark": [(DX, 0.75, DZ), (-DX, -0.75, DZ), (-0.6, 0.45, 1.4)], "fire": [(-1.0, 0, 1.65)], "exhaust": [(-1.45, 0.33, 1.56), (-1.45, -0.33, 1.56)]}
    M.decals = [("B-31", "Body", (0.0, 0.463, 1.30), "y", 0.15), ("B-31", "Body", (0.0, -0.463, 1.30), "-y", 0.15)]
    return M
