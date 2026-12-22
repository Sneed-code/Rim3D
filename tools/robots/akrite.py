"""Robot_Akrite: the spacer guard robot, four wheels on folding legs, twin charge guns (docs/design/robots.md). x forward, y left, z up.

The akritai were an old empire's border guards; the Concord names its machines that way.
"""
from kit import *

LX, LY, HZ = 0.40, 0.30, 0.62     # leg hip
WX, WY, WR = 0.74, 0.60, 0.215    # wheel middle, its radius


def shellplate(pts, th, b=0.006):
    return prism(pts, th, b, 3)


def build():
    M = Model("Robot_Akrite")
    M.palette = {"shell": dict(PALETTE["shell"], tint=(142, 141, 134)), "frame": dict(PALETTE["frame"], tint=(34, 36, 39), rough=0.42), "glow": dict(PALETTE["glow"], tint=(120, 170, 175), emit=(70, 165, 180))}
    b = M.part("Body")
    # ---- core: a dark machined frame inside a ceramic shell in separate plates, gaps showing the works ----
    core = loft([(-0.56, 0.16, 0.56, 0.74, 5), (-0.48, 0.23, 0.50, 0.80, 5), (0.0, 0.26, 0.47, 0.82, 5), (0.42, 0.22, 0.50, 0.79, 5), (0.56, 0.13, 0.56, 0.72, 5)], 40, 5, sub=3)
    b.add(core, None, "frame")
    for x in np.linspace(-0.44, 0.40, 15):
        b.add(box((0.012, 0.545 - 0.25 * abs(x) ** 2, 0.20), 0.003, 1), T(x, 0, 0.645), "frame")
    top = lambda x0, x1, w0, w1, y0: [(x0, y0), (x1, y0), (x1, w1), (x0, w0)]
    for s in (-1, 1):
        # back plates: thick curved-looking slabs in three facets each side of a spine channel
        for (x0, x1, a0, a1) in ((0.19, 0.52, 0.20, 0.13), (-0.16, 0.175, 0.235, 0.215), (-0.53, -0.175, 0.16, 0.235)):
            m = T(0, 0, 0.838) @ R("x", -9 * s)
            pts = [(x0, 0.035 * s), (x1, 0.035 * s), (x1, a1 * s), (x0, a0 * s)]
            b.add(moved(shellplate(pts, 0.026), R("x", 90)) if False else moved(shellplate([(p[0], p[1]) for p in pts], 0.026), R("x", 90)), m, "shell")
            q = 0.235
            pts = [(x0, -0.135), (x1, -0.135), (x1, 0.0), (x0, 0.0)] if abs(x0 + x1) < 0.1 else [(x0 + (0.05 if x0 > 0 else 0.10), -0.13), (x1 - (0.10 if x0 > 0 else 0.05), -0.13), (x1, 0.0), (x0, 0.0)]
            yaw = (0 if abs(x0 + x1) < 0.1 else (-12 if x0 > 0 else 12)) * s
            cx = (x0 + x1) / 2
            b.add(shellplate([(p[0] - cx, p[1]) for p in pts], 0.022), T(cx, ((a0 + a1) / 2 + 0.036) * s, 0.795) @ R("z", yaw) @ R("x", 14 * s), "shell")
        # belly keel plates
        b.add(shellplate([(-0.44, 0.46), (0.36, 0.46), (0.46, 0.56), (0.40, 0.60), (-0.46, 0.60), (-0.52, 0.55)], 0.018), T(0, 0.258 * s, 0) @ R("x", 0), "shell")
        # hip housings
        for sx in (-1, 1):
            b.add(cyl(0.094, 0.13, 0.010, 44), T(LX * sx, 0.265 * s, HZ) @ AX["y"], "frame")
            b.add(lathe([(0.094, -0.02), (0.104, -0.012), (0.104, 0.030), (0.094, 0.038), (0.094, -0.02)], 44), T(LX * sx, 0.265 * s, HZ) @ AX["y"], "alloy")
        # power cell windows, vents along the flank
        for i in range(4):
            b.add(box((0.032, 0.010, 0.012), 0.003, 2), T(-0.10 + i * 0.05, 0.2685 * s, 0.632), "glow")
        b.add(box((0.24, 0.012, 0.034), 0.005, 2), T(-0.025, 0.264 * s, 0.632), "polymer")
        b.tube([(0.20, 0.24 * s, 0.55), (0.26, 0.30 * s, 0.52), (0.33, 0.315 * s, 0.55), (0.37, 0.31 * s, 0.60)], 0.010, "cable", 12, ribs=0.009)
        b.tube([(-0.20, 0.24 * s, 0.55), (-0.26, 0.30 * s, 0.52), (-0.33, 0.315 * s, 0.55), (-0.37, 0.31 * s, 0.60)], 0.010, "cable", 12, ribs=0.009)
    # spine channel: heat pipes under a lattice
    for y in (-0.018, 0.0, 0.018):
        b.cyl(0.007, 0.90, (-0.02, y, 0.832), "x", "alloy", 0.002, 12)
    for x in np.linspace(-0.45, 0.10, 12):
        b.box((0.010, 0.066, 0.006), (x, 0, 0.843), "frame", 0.002)
    # face: a recessed sensor slit in a visor, side cheeks
    b.add(cut(shellplate([(0.40, 0.55), (0.60, 0.60), (0.64, 0.68), (0.60, 0.76), (0.44, 0.815), (0.42, 0.70)], 0.30, 0.014), [moved(box((0.10, 0.22, 0.036), 0.008, 2), T(0.625, 0, 0.685))]), None, "shell")
    b.box((0.02, 0.21, 0.030), (0.592, 0, 0.685), "glass", 0.003)
    for y in (-0.070, 0.0, 0.070):
        b.lathe([(0.0135, 0), (0.0135, 0.010), (0.011, 0.012), (0.010, 0.004)], (0.600, y, 0.685), "x", "alloy", 28)
        b.lathe([(0.010, 0.004), (0.006, 0.008), (0, 0.009)], (0.600, y, 0.685), "x", "glass" if y else "glow", 28)
    b.add(shellplate([(0.50, 0.48), (0.60, 0.53), (0.58, 0.565), (0.46, 0.53)], 0.20, 0.008), None, "frame")
    # tail: heat sink block and its fan grilles
    for i in range(14):
        b.add(box((0.055, 0.004, 0.15), 0.0012, 1), T(-0.585, -0.13 + 0.02 * i, 0.65), "alloy")
    b.box((0.03, 0.30, 0.17), (-0.553, 0, 0.65), "frame", 0.006)
    b.add(shellplate([(-0.64, 0.75), (-0.50, 0.80), (-0.50, 0.82), (-0.65, 0.77)], 0.32, 0.005), None, "shell")
    # turret race
    b.lathe([(0.150, 0), (0.150, 0.030), (0.142, 0.036), (0.10, 0.036), (0.10, 0)], (0.02, 0, 0.842), "z", "alloy", 64)
    # ---- legs: hip fork, shin with a gas strut, hub motor ----
    l = M.part("LegFL", (LX, LY, HZ), leg=1, shed=0.0)
    hip, axle = Vector((LX, 0.385, HZ)), Vector((WX, 0.46, WR))
    d = axle - hip; L = math.hypot(d.x, d.z); a = math.degrees(math.atan2(-d.z, d.x)); m = T(*hip) @ R("y", a)
    l.add(cyl(0.080, 0.10, 0.008, 44), T(LX, 0.375, HZ) @ AX["y"], "frame")
    l.add(lathe([(0.050, 0), (0.062, 0.004), (0.062, 0.014), (0.05, 0.020), (0.02, 0.022), (0, 0.022)], 40), T(LX, 0.425, HZ) @ AX["y"], "alloy")
    sh = cut(prism([(-0.02, -0.068), (0.16, -0.060), (L - 0.06, -0.040), (L + 0.03, -0.035), (L + 0.045, 0), (L + 0.03, 0.035), (L - 0.06, 0.044), (0.20, 0.070), (-0.02, 0.072), (-0.07, 0.0)], 0.058, 0.010, 3),
             [moved(prism([(0.12, -0.030), (L - 0.13, -0.020), (L - 0.13, 0.022), (0.12, 0.036)], 0.2, 0.012, 2), Matrix())])
    l.add(sh, m @ T(0, 0.012, 0), "frame")
    l.add(shellplate([(0.02, 0.052), (0.20, 0.050), (L - 0.10, 0.030), (L - 0.12, 0.075), (0.18, 0.112), (0.0, 0.112), (-0.075, 0.075), (-0.04, 0.052)], 0.092, 0.010), m @ T(0, 0.012, 0), "shell")
    l.add(cyl(0.015, L * 0.52, 0.003, 24), m @ T(L * 0.36, 0.012, 0.002) @ AX["x"], "alloy")
    l.add(cyl(0.0095, L * 0.45, 0.001, 20), m @ T(L * 0.68, 0.012, 0.001) @ AX["x"], "chrome")
    l.tube([tuple(m @ Vector(p)) for p in ((0.0, -0.030, 0.03), (0.12, -0.032, 0.05), (0.26, -0.030, 0.035), (L - 0.08, -0.02, 0.02))], 0.0075, "cable", 10)
    l.add(cyl(0.060, 0.11, 0.008, 40), T(WX, 0.505, WR) @ AX["y"], "frame")
    l.add(lathe([(0.060, 0), (0.066, 0.006), (0.066, 0.016), (0.058, 0.022)], 40), T(WX, 0.455, WR) @ AX["-y"], "alloy")
    # stabiliser spade above the tyre: a mudguard that is armour too
    g = [(WR + 0.030) * np.array([math.cos(t), math.sin(t)]) for t in np.linspace(math.radians(35), math.radians(128), 14)]
    g2 = [(WR + 0.046) * np.array([math.cos(t), math.sin(t)]) for t in np.linspace(math.radians(128), math.radians(35), 14)]
    l.add(prism([tuple(p) for p in g + g2], 0.17, 0.004, 1), T(WX, WY, WR), "shell")
    l.add(prism([(0.0, 0.05), (0.03, 0.05), (0.0, WR + 0.034), (-0.05, WR + 0.030)], 0.014, 0.004, 2), T(WX - 0.02, 0.505, WR), "frame")
    w = M.part("WheelFL", (WX, WY, WR), "LegFL", wheel=1)
    # airless tyre: tread, spoke lattice, rim
    w.lathe([(WR - 0.006, -0.066), (WR, -0.055), (WR, 0.055), (WR - 0.006, 0.066), (WR - 0.022, 0.066), (WR - 0.022, -0.066), (WR - 0.006, -0.066)], (WX, WY, WR), "y", "rubber", 72)
    for i in range(36):
        for s in (-1, 1):
            w.add(box((0.0125, 0.058, 0.026), 0.002, 1), T(WX, WY + 0.030 * s, WR) @ R("y", i * 10 + (5 if s > 0 else 0)) @ T(WR - 0.0015, 0, 0) @ R("x", 24 * s), "rubber")
    for i in range(24):
        w.add(prism([(0.128, -0.004), (0.165, 0.014), (0.198, -0.004), (0.198, 0.004), (0.165, 0.022), (0.128, 0.004)], 0.104, 0.001, 1), T(WX, WY, WR) @ R("y", i * 15), "polymer")
    w.lathe([(0.134, -0.056), (0.134, 0.056), (0.122, 0.060), (0.116, 0.050), (0.116, -0.050), (0.122, -0.060), (0.134, -0.056)], (WX, WY, WR), "y", "alloy", 60)
    disc = cut(cyl(0.118, 0.022, 0.004, 60), [moved(prism([(0.052, -0.012), (0.100, -0.022), (0.106, 0.0), (0.100, 0.022), (0.052, 0.012)], 0.1, 0.004, 1), R("z", 60 * i) @ R("x", 90)) for i in range(6)])
    w.add(disc, T(WX, WY + 0.022, WR) @ AX["y"], "alloy")
    w.lathe([(0.046, 0), (0.046, 0.018), (0.036, 0.028), (0.014, 0.030), (0, 0.030)], (WX, WY + 0.030, WR), "y", "frame", 40)
    w.lathe([(0.030, 0.0285), (0.030, 0.0325), (0.026, 0.0325), (0.026, 0.0285)], (WX, WY + 0.030, WR), "y", "glow", 40)
    for i in range(6):
        t = math.radians(60 * i + 30)
        w.add(cyl(0.006, 0.010, 0.001, 6), T(WX + 0.076 * math.cos(t), WY + 0.036, WR + 0.076 * math.sin(t)) @ AX["y"], "steel", smooth=False)
    for nm, k, sx, sy in (("FR", MIRROR, 1, -1), ("BL", S(-1, 1, 1), -1, 1), ("BR", S(-1, -1, 1), -1, -1)):
        M.like("Leg" + nm, "LegFL", k, (LX * sx, LY * sy, HZ), leg=1)
        M.like("Wheel" + nm, "WheelFL", k, (WX * sx, WY * sy, WR), "Leg" + nm, wheel=1)
    # ---- turret: a slim neck and yoke, two charge guns either side of the sight ----
    t = M.part("Turret", (0.02, 0, 0.88))
    t.lathe([(0, 0), (0.135, 0), (0.138, 0.012), (0.120, 0.030), (0.080, 0.045), (0.070, 0.09), (0, 0.09)], (0.02, 0, 0.880), "z", "frame", 56)
    t.add(shellplate([(-0.15, 0.905), (0.12, 0.905), (0.09, 0.965), (0.05, 1.0), (-0.08, 1.0), (-0.16, 0.95)], 0.15, 0.012), T(0.02, 0, 0), "shell")
    for s in (-1, 1):
        t.add(prism([(-0.055, 0.93), (0.055, 0.93), (0.040, 1.05), (0.025, 1.10), (-0.025, 1.10), (-0.045, 1.05)], 0.026, 0.007, 3), T(0.02, 0.088 * s, 0), "frame")
        t.lathe([(0.030, 0), (0.030, 0.008), (0.018, 0.012), (0, 0.012)], (0.02, 0.100 * s, 1.07), "y" if s > 0 else "-y", "alloy", 32)
    u = M.part("Gun", (0.02, 0, 1.07), "Turret")
    u.cyl(0.024, 0.34, (0.02, 0, 1.07), "y", "alloy", 0.003, 32)
    # the sight head between the guns
    u.add(cut(shellplate([(-0.10, 1.03), (0.12, 1.03), (0.15, 1.07), (0.13, 1.125), (0.02, 1.15), (-0.11, 1.135)], 0.125, 0.012), [moved(box((0.08, 0.085, 0.048), 0.008, 2), T(0.142, 0, 1.078))]), None, "shell")
    u.lathe([(0.021, 0), (0.021, 0.022), (0.018, 0.024), (0.017, 0.008), (0, 0.012)], (0.106, 0.018, 1.080), "x", "glass", 36)
    u.lathe([(0.011, 0), (0.011, 0.020), (0, 0.016)], (0.106, -0.022, 1.080), "x", "glow", 28)
    for i in range(5):
        u.box((0.006, 0.090, 0.05), (-0.115 - 0.0 * i + 0.0, 0, 1.085), "frame", 0.002) if i == 0 else None
    for s in (-1, 1):
        y = 0.165 * s
        rec = prism([(-0.26, 1.035), (0.16, 1.030), (0.19, 1.050), (0.19, 1.095), (0.15, 1.112), (-0.05, 1.120), (-0.24, 1.112), (-0.28, 1.080)], 0.078, 0.009, 3)
        u.add(rec, T(0, y, 0), "frame")
        u.add(shellplate([(-0.22, 1.075), (0.13, 1.075), (0.16, 1.095), (0.12, 1.128), (-0.05, 1.136), (-0.23, 1.126), (-0.25, 1.10)], 0.092, 0.009), T(0, y, 0), "shell")
        for i in range(6):  # capacitor row seen through the housing's side
            u.add(cyl(0.011, 0.088, 0.002, 18), T(-0.19 + i * 0.030, y, 1.052) @ AX["y"], "brass")
        u.lathe([(0.030, 0), (0.030, 0.05), (0.024, 0.060), (0, 0.060)], (-0.265, y, 1.075), "-x", "alloy", 32)
        u.lathe([(0.019, 0.055), (0.019, 0.066), (0, 0.066)], (-0.265, y, 1.075), "-x", "glow", 28)
        u.tube([(-0.20, y - 0.030 * s, 1.03), (-0.20, y - 0.055 * s, 0.98), (-0.12, y - 0.085 * s, 0.945), (-0.06, y - 0.09 * s, 0.93)], 0.011, "cable", 12, ribs=0.010)
    for s, nm in ((1, "BarrelL"),):
        y = 0.165
        c = M.part(nm, (0.18, y, 1.072), "Gun", recoil=0.035)
        c.lathe([(0, 0), (0.021, 0), (0.021, 0.05), (0.013, 0.056), (0.013, 0.40), (0.0055, 0.40), (0.005, 0.32), (0, 0.32)], (0.17, y, 1.072), "x", "gun", 32)
        for i in range(5):  # coils: dark rings with a lit seam
            x = 0.245 + i * 0.052
            c.lathe([(0.013, 0), (0.027, 0.002), (0.030, 0.006), (0.030, 0.022), (0.027, 0.026), (0.013, 0.028)], (x, y, 1.072), "x", "alloy", 40)
            c.lathe([(0.014, 0.028), (0.0225, 0.029), (0.0225, 0.034), (0.014, 0.035)], (x, y, 1.072), "x", "glow", 40)
        for a in (60, 180, 300):
            c.add(box((0.33, 0.010, 0.012), 0.003, 2), T(0.385, y, 1.072) @ R("x", a) @ T(0, 0, 0.033), "frame")
        c.add(cut(cyl(0.030, 0.050, 0.005, 40), [cyl(0.011, 0.2, 0, 24)] + [moved(box((0.012, 0.1, 0.022), 0.003, 1), R("z", 60 * i)) for i in range(3)]), T(0.565, y, 1.072) @ AX["x"], "gun")
    M.like("BarrelR", "BarrelL", MIRROR, (0.18, -0.165, 1.072), "Gun", recoil=0.035)
    # ---- radiator fins on the back: open when the guns run hot ----
    for s, nm in ((1, "FinL"),):
        f = M.part(nm, (-0.30, 0.045, 0.875), heat=1)
        f.add(shellplate([(-0.17, 0.0), (0.13, 0.0), (0.10, 0.012), (-0.17, 0.012)], 0.15, 0.003), T(-0.30, 0.125, 0.876) @ R("x", -9), "shell")
        for i in range(9):
            f.add(box((0.008, 0.14, 0.014), 0.001, 1), T(-0.44 + i * 0.034, 0.125, 0.868) @ R("x", -9), "alloy")
    M.like("FinR", "FinL", MIRROR, (-0.30, -0.045, 0.875), heat=1)
    # ---- plates that are shot off ----
    c = M.part("PlateL", (0.0, 0.31, 0.70), shed=0.7)
    c.add(shellplate([(-0.24, 0.52), (0.24, 0.52), (0.275, 0.60), (0.22, 0.715), (-0.22, 0.715), (-0.275, 0.60)], 0.020, 0.007), T(0, 0.300, 0), "shell")
    c.add(shellplate([(-0.16, 0.555), (0.16, 0.555), (0.185, 0.61), (0.15, 0.675), (-0.15, 0.675), (-0.185, 0.61)], 0.014, 0.005), T(0, 0.315, 0), "shell")
    for x in (-0.19, 0.19):
        for z in (0.555, 0.685):
            c.add(cyl(0.008, 0.012, 0.002, 6), T(x, 0.312, z) @ AX["y"], "steel", smooth=False)
        c.add(box((0.03, 0.05, 0.03), 0.005, 1), T(x, 0.278, 0.62), "frame")
    M.like("PlateR", "PlateL", MIRROR, (0.0, -0.31, 0.70), shed=0.45)
    M.info_mud, M.dirt, M.chips = 0.30, 0.75, -0.06
    M.lift = 0.003
    M.seams = [("Body", 0, v) for v in (-0.35, 0.02, 0.36)]
    M.seam = 0.0014
    M.muzzles = [("BarrelL", (0.60, 0.165, 1.072)), ("BarrelR", (0.60, -0.165, 1.072))]
    M.fx = {"smoke": [(-0.55, 0, 0.75)], "spark": [(LX, 0.3, HZ), (-LX, -0.3, HZ), (0.02, 0.1, 0.95)], "fire": [(-0.4, 0, 0.84)]}
    M.decals = [("IV", "PlateL", (0.0, 0.322, 0.615), "y", 0.055)]
    return M
