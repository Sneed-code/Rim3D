"""The lamp kit's metal: rims, cages, collars, holders and housings (docs/design/lamps.md). Runs inside Blender through
tools/robots/paint.py, which gives every piece its scanned metal and wear on one shared sheet:

    blender -b --factory-startup -P tools/lamps/paint_kit.py -- <out> <scans> 4096

Every piece faces +x with up +z. Pieces that go round a light have it at the origin with radius (or half size) 0.1 m; fit.py
scales them, the square ones by moving their corners apart so that nothing is stretched."""
import math

from kit import *
import kit

U = 0.1  # the light's radius in every rim
# colony olive, Concord enamel, city cast alloy, Remnant bone white, pirate rust; steel, brass and rubber as they are
PAINTS = {
    "armour": dict(kit.PALETTE["armour"], tint=(74, 76, 64), tile=0.45),
    "frame": dict(kit.PALETTE["frame"], tint=(40, 41, 40), tile=0.4),
    "shell": dict(kit.PALETTE["armour"], tint=(188, 183, 170), tile=0.5, rough=0.42, detail=0.35),
    "polymer": dict(kit.PALETTE["armour"], tint=(168, 166, 156), tile=0.35, rough=0.55, detail=0.6),
    "alloy": dict(kit.PALETTE["alloy"], tint=(132, 133, 132), rough=0.40),
    "patina": (120, 88, 52),
}


def ring(p, prof, mat, n=56):
    """A closed profile (radius, forward) in units of the light's radius, turned round the facing."""
    q = [(r * U, h * U) for r, h in prof]
    p.lathe(q + q[:1], ax="x", mat=mat, n=n)


def around(n, r, start=0.0):
    for i in range(n):
        a = 2 * math.pi * i / n + math.radians(start)
        yield a, (0, r * U * math.cos(a), r * U * math.sin(a))


def seal(p, r=0.86, h=0.05):
    """The black rubber between rim and glass."""
    ring(p, [(r - 0.035, h - 0.06), (r - 0.035, h + 0.02), (r - 0.012, h + 0.045), (r + 0.025, h + 0.03), (r + 0.025, h - 0.06)], "rubber")


def screws(p, n, r, h, size=0.0045, start=0.0, mat="steel"):
    for a, (x, y, z) in around(n, r, start):
        p.bolts([(h * U, y, z)], r=size, h=size * 0.8, ax="x", mat=mat)


def cross_bars(p, h, mat="steel", n=3, t=0.0032, bow=0.10):
    """Stone guard: bent wires across the glass, held in the rim."""
    for i in range(n):
        y = (i - (n - 1) / 2) * 0.52
        w = math.sqrt(max(0.05, 0.98 ** 2 - y * y))
        pts = [(h * U * 0.2, y * U, -w * U), (h * U, y * U, -w * U * 0.93), ((h + bow) * U, y * U, 0), (h * U, y * U, w * U * 0.93), (h * U * 0.2, y * U, w * U)]
        p.tube(pts, t, mat, n=8, sub=4)
    w = 0.98
    p.tube([(h * U * 0.2, -w * U, 0), ((h + 0.03) * U, -w * U * 0.93, 0), ((h + bow + 0.05) * U, 0, 0), ((h + 0.03) * U, w * U * 0.93, 0), (h * U * 0.2, w * U, 0)], t, mat, n=8, sub=4)


# ---- round rims ----
def rim_colony(p):
    """Pressed steel rim with a rolled edge, a clamp screw below and lugs with hexagon bolts."""
    ring(p, [(0.86, -0.20), (0.86, 0.06), (0.90, 0.13), (0.96, 0.165), (1.02, 0.15), (1.06, 0.10), (1.07, 0.02), (1.115, 0.00), (1.12, -0.05), (1.07, -0.07), (1.06, -0.20)], "armour")
    seal(p, 0.86, 0.04)
    for a, (x, y, z) in around(4, 1.10, 45):
        m = T(0, y, z) @ R("x", math.degrees(a) - 90)
        p.add(box((0.012, 0.024, 0.017), 0.003), T(-0.001, 0, 0) @ m, "armour")
        p.bolts([(0.0055, y, z)], r=0.0045, h=0.004, ax="x")
    p.box((0.020, 0.010, 0.016), (0.002, 0.005 + 0.006, -1.12 * U), "steel", 0.002)
    p.box((0.020, 0.010, 0.016), (0.002, -0.005 - 0.006, -1.12 * U), "steel", 0.002)
    p.cyl(0.0032, 0.040, (0.002, 0, -1.135 * U), ax="y", mat="steel", n=14)
    p.box((0.016, 0.030, 0.010), (0.0, 0, 1.11 * U), "steel", 0.0025)


def rim_guard(p):
    """The same rim for rough work: a wire stone guard over the glass."""
    rim_colony(p)
    cross_bars(p, 0.19)


def rim_concord(p):
    """White enamel, a gold bead each side and fine teeth between, flush screws."""
    ring(p, [(0.86, -0.20), (0.86, 0.04), (0.885, 0.10), (0.92, 0.115), (0.945, 0.09), (0.945, -0.20)], "brass")
    ring(p, [(0.945, -0.20), (0.945, 0.085), (0.985, 0.165), (1.05, 0.175), (1.10, 0.13), (1.115, 0.04), (1.115, -0.20)], "shell")
    ring(p, [(1.115, -0.10), (1.115, 0.03), (1.135, 0.055), (1.165, 0.045), (1.18, 0.00), (1.18, -0.10)], "brass")
    seal(p, 0.86, 0.02)
    for a, (x, y, z) in around(36, 0.965):
        p.add(box((0.0035, 0.0032, 0.0085), 0.0008, 1), T(0.0128, y, z) @ R("x", math.degrees(a) - 90), "brass")
    for a, (x, y, z) in around(8, 1.055, 22.5):
        p.cyl(0.0036, 0.0025, (0.0170, y, z), ax="x", mat="brass", n=16)
        p.add(box((0.0012, 0.0055, 0.0010), 0.0002, 1), T(0.0185, y, z) @ R("x", 30 + math.degrees(a) * 3), "gun")


def rim_city(p):
    """Cast alloy with a polished step, three spring clips."""
    ring(p, [(0.86, -0.20), (0.86, 0.05), (0.88, 0.09), (0.92, 0.10), (0.94, 0.07), (0.98, 0.07), (1.03, 0.11), (1.08, 0.09), (1.10, 0.02), (1.10, -0.20)], "alloy")
    seal(p, 0.86, 0.03)
    for a, (x, y, z) in around(3, 1.07, 90):
        m = T(0, y, z) @ R("x", math.degrees(a) - 90)
        p.add(box((0.010, 0.020, 0.030), 0.003), T(0.004, 0, 0) @ m, "steel")
        p.add(box((0.004, 0.013, 0.018), 0.0015), T(0.011, 0, 0) @ m, "steel")
        p.bolts([(0.0125, y * 0.985, z * 0.985)], r=0.003, h=0.0025, ax="x")


def rim_pirate(p):
    """Cut from pipe: a rough ring held by weld beads, odd bolts, a hose clamp and rebar across the glass."""
    ring(p, [(0.86, -0.20), (0.86, 0.13), (0.90, 0.16), (1.02, 0.15), (1.05, 0.11), (1.05, -0.20)], "soot", 44)
    ring(p, [(1.05, -0.12), (1.05, 0.03), (1.075, 0.035), (1.08, 0.01), (1.08, -0.11)], "steel", 44)
    p.box((0.018, 0.018, 0.012), (-0.004, 0.70 * U, 0.86 * U), "steel", 0.002, rot=R("x", -39))
    p.cyl(0.0035, 0.034, (-0.004, 0.77 * U, 0.90 * U), ax="y", mat="steel", n=10, rot=R("x", -39))
    for k, (a, s) in enumerate(((20, 0.0055), (100, 0.0042), (163, 0.0062), (248, 0.0045), (301, 0.0052))):
        y, z = 0.975 * U * math.cos(math.radians(a)), 0.975 * U * math.sin(math.radians(a))
        p.bolts([(0.0165, y, z)], r=s, h=s * 0.8, ax="x", mat="steel" if k % 2 else "soot")
    for t, off, lean in ((0.0042, -0.42, 4), (0.0036, 0.10, -6), (0.0042, 0.52, 3)):
        w = math.sqrt(1 - off * off) * 0.98
        p.add(tube([(0.017, 0, -w * U), (0.0185, 0.0015, -w * U * 0.4), (0.018, -0.001, w * U * 0.4), (0.017, 0, w * U)], t, 8, 5, 0.012), T(0, off * U, 0) @ R("x", lean), "soot")
        for e in (-1, 1):
            y, z = off * U - e * w * U * math.sin(math.radians(lean)), e * w * U
            for j in range(3):
                p.add(cyl(0.0052, 0.0050, 0.0018, 9), T(0.0165, y + (j - 1) * 0.0045, z * (0.985 + 0.01 * j)) @ R("y", 78 + 9 * j), "gun")


def rim_remnant(p):
    """Eight bone-white plates closing on the lens like an iris, dark metal between them."""
    ring(p, [(0.86, -0.20), (0.86, 0.03), (0.90, 0.07), (1.08, 0.05), (1.10, 0.00), (1.10, -0.20)], "gun")
    for i in range(8):
        a0 = i * 45 + 2.2
        out, back = [], []
        for k in range(7):
            a = math.radians(a0 + k * 40.6 / 6)
            r1 = 1.16 + 0.05 * math.sin(math.pi * k / 6)
            out.append((r1 * U * math.cos(a), r1 * U * math.sin(a)))
            b = math.radians(a0 + 6 + k * 34 / 6)
            back.append((0.885 * U * math.cos(b), 0.885 * U * math.sin(b)))
        p.add(prism(out + back[::-1], 0.014, 0.0028, 2), T(0.010 + 0.0015 * (i % 2), 0, 0) @ R("z", 90), "polymer")
        a = math.radians(a0 + 20)
        p.cyl(0.0042, 0.006, (0.0180, 1.075 * U * math.cos(a), 1.075 * U * math.sin(a)), ax="x", mat="gun", n=14)


def rim_small(p):
    """For indicators and signals: a turned bezel on a gasket."""
    ring(p, [(0.84, -0.30), (0.84, 0.10), (0.90, 0.22), (1.00, 0.24), (1.10, 0.16), (1.14, 0.04), (1.14, -0.30)], "chrome", 36)
    ring(p, [(1.14, -0.30), (1.14, -0.02), (1.24, -0.04), (1.26, -0.10), (1.26, -0.30)], "rubber", 36)


# ---- square rims: corners are moved apart to the light's size, so what lies at the middle of a side stays there ----
def square(p, w, h, mat, out=1.0, inner=0.86, b=0.0035):
    """A frame of four mitred bars: w how wide a bar is, h how far it stands out (metres)."""
    a = inner * U
    for turn in range(4):
        pts = [(-a, a), (a, a), (a + w, a + w), (-a - w, a + w)]
        p.add(prism(pts, h, b, 2), T(h / 2 - 0.018, 0, 0) @ R("x", 90 * turn) @ R("z", 90), mat)


def rim_square_colony(p):
    """Floodlight front: angle-iron frame, corner bolts, a hinge above and a latch below."""
    square(p, 0.020, 0.032, "armour")
    square(p, 0.0045, 0.028, "rubber", inner=0.835, b=0.0012)
    for y in (-1, 1):
        for z in (-1, 1):
            p.bolts([(0.0142, y * 0.096, z * 0.096)], r=0.0052, h=0.0045, ax="x")
            p.box((0.006, 0.020, 0.020), (0.0125, y * 0.0965, z * 0.0965), "steel", 0.0015)
    for y in (-0.05, 0.05):
        p.cyl(0.006, 0.024, (0.006, y, 0.108), ax="y", mat="steel", n=16)
    p.box((0.010, 0.026, 0.018), (0.012, 0, -0.100), "steel", 0.002)
    p.cyl(0.0035, 0.030, (0.018, 0, -0.106), ax="y", mat="steel", n=12)


def rim_square_concord(p):
    """The Concord's floodlight front: enamel with a gold fillet and gold corner plates."""
    square(p, 0.007, 0.029, "brass", b=0.002)
    square(p, 0.024, 0.033, "shell", inner=0.93, b=0.006)
    square(p, 0.004, 0.026, "brass", inner=1.17, b=0.0014)
    for y in (-1, 1):
        for z in (-1, 1):
            m = T(0.0155, y * 0.104, z * 0.104) @ R("x", {(1, 1): 0, (-1, 1): 90, (-1, -1): 180, (1, -1): 270}[(y, z)])
            p.add(prism([(-0.020, 0.006), (0.006, 0.006), (0.006, -0.020), (0.000, -0.020), (-0.004, -0.004), (-0.020, 0.000)], 0.004, 0.0012, 2), m @ R("z", 90), "brass")
            p.cyl(0.0032, 0.003, (0.0180, y * 0.106, z * 0.106), ax="x", mat="gun", n=14)


def rim_square_city(p):
    square(p, 0.015, 0.026, "alloy", b=0.005)
    square(p, 0.004, 0.022, "rubber", inner=0.835, b=0.001)
    for y in (-1, 1):
        for z in (-1, 1):
            p.bolts([(0.0082, y * 0.0935, z * 0.0935)], r=0.0036, h=0.0025, ax="x")


def rim_strip(p):
    """A light strip's channel: thin folded steel, clips along it at the ends."""
    square(p, 0.010, 0.024, "frame", b=0.002)
    for y in (-1, 1):
        p.box((0.008, 0.012, 0.215), (0.008, y * 0.098, 0), "steel", 0.002)
        p.bolts([(0.0125, y * 0.098, 0.0)], r=0.0036, h=0.003, ax="x")


# ---- for bulbs and tubes ----
def collar_colony(p):
    """Holds a glass globe (radius 0.1, its middle at the origin) from behind (-x): cast cap, gasket and conduit gland."""
    ring(p, [(0.02, -1.46), (0.30, -1.46), (0.36, -1.40), (0.52, -1.30), (0.68, -1.10), (0.74, -0.92), (0.74, -0.70), (0.68, -0.66), (0.66, -0.76), (0.02, -0.98)], "armour", 40)
    ring(p, [(0.66, -0.78), (0.72, -0.66), (0.76, -0.62), (0.80, -0.66), (0.78, -0.80)], "rubber", 40)
    ring(p, [(0.02, -1.80), (0.18, -1.80), (0.20, -1.74), (0.20, -1.44), (0.02, -1.44)], "steel", 24)
    p.add(cyl(0.029, 0.014, 0.002, 6), T(-0.153, 0, 0) @ AX["x"], "steel", smooth=False)
    for a, (x, y, z) in around(3, 0.80, 90):
        p.bolts([(-0.074, y * 0.96, z * 0.96)], r=0.0042, h=0.012, ax="x")


def collar_concord(p):
    """The same in gold gallery work under white enamel."""
    ring(p, [(0.02, -1.42), (0.26, -1.42), (0.34, -1.34), (0.60, -1.24), (0.74, -1.02), (0.76, -0.84), (0.70, -0.80), (0.02, -0.98)], "shell", 40)
    ring(p, [(0.70, -0.88), (0.76, -0.86), (0.84, -0.78), (0.84, -0.70), (0.78, -0.60), (0.70, -0.62)], "brass", 40)
    ring(p, [(0.02, -1.62), (0.14, -1.62), (0.20, -1.54), (0.14, -1.46), (0.16, -1.40), (0.02, -1.40)], "brass", 28)
    for a, (x, y, z) in around(12, 0.80):
        p.add(prism([(-0.006, 0), (0.006, 0), (0.0035, 0.018), (0, 0.024), (-0.0035, 0.018)], 0.004, 0.001, 1),
              T(-0.064, y * 0.985, z * 0.985) @ R("x", math.degrees(a) - 90) @ R("y", 84) @ R("z", 90), "brass")


def cage(p):
    """Wire guard over a globe, from the collar round the front."""
    for i in range(3):
        pts = [(-0.070, -0.082, 0), (-0.040, -0.104, 0), (0.030, -0.110, 0), (0.090, -0.072, 0), (0.114, 0, 0), (0.090, 0.072, 0), (0.030, 0.110, 0), (-0.040, 0.104, 0), (-0.070, 0.082, 0)]
        p.add(tube(pts, 0.0030, 8, 3), R("x", 60 * i), "steel")
    for x, r in ((-0.066, 0.0865), (0.028, 0.1125)):
        q = [(r + 0.0032 * math.cos(t), x + 0.0032 * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 9)]
        q[-1] = q[0]
        p.lathe(q, ax="x", mat="steel", n=40)


def socket(p):
    """A bare bulb's brass screw cap and black holder; the glass (radius 0.1) has its middle at the origin."""
    prof = [(0.02, -2.36), (0.30, -2.36), (0.42, -2.28), (0.44, -1.66), (0.40, -1.60)]
    ring(p, prof + [(0.02, -1.60)], "rubber", 28)
    q = [(0.02, -1.62)]
    for k in range(6):
        q += [(0.345, -1.60 + k * 0.10), (0.385, -1.55 + k * 0.10)]
    ring(p, q + [(0.36, -0.98), (0.44, -0.86), (0.40, -0.82), (0.02, -0.82)], "brass", 28)
    p.tube([(-0.235, 0, 0), (-0.27, 0, 0), (-0.30, 0, 0)], 0.007, "cable", n=8, sub=2)


def holder(p):
    """A tube's end (radius 0.1): aluminium cap, two pins, black spring holder. The glass goes towards +x."""
    ring(p, [(0.02, -0.02), (0.97, -0.02), (1.03, 0.04), (1.05, 0.10), (1.05, 0.95), (1.00, 1.00), (0.02, 1.00)], "alloy", 32)
    p.box((0.055, 0.215, 0.23), (-0.030, 0, -0.012), "rubber", 0.010)
    p.box((0.030, 0.150, 0.09), (-0.032, 0, 0.115), "rubber", 0.008)
    p.bolts([(-0.030, 0.045, 0.161), (-0.030, -0.045, 0.161)], r=0.010, h=0.006)


# ---- housings of whole lamps: the light at the origin like a rim's ----
def pod(p, mat="armour", trim="steel"):
    """Headlight bowl behind the rim: ribbed back, cable gland, U-bracket with pivot bolts."""
    ring(p, [(0.02, -1.36), (0.34, -1.36), (0.44, -1.30), (0.72, -1.06), (0.93, -0.66), (1.03, -0.22), (1.04, -0.06), (0.98, -0.05), (0.90, -0.16), (0.02, -0.40)], mat)
    for i in range(12):
        a = i * 30 + 15
        p.add(prism([(-0.108, 0.060), (-0.060, 0.099), (-0.030, 0.1085), (-0.030, 0.090), (-0.108, 0.050)], 0.0045, 0.0012, 1), R("x", a), mat)
    ring(p, [(0.02, -1.62), (0.16, -1.62), (0.19, -1.56), (0.19, -1.34), (0.02, -1.34)], trim, 24)
    p.add(cyl(0.026, 0.012, 0.002, 6), T(-0.142, 0, 0) @ AX["x"], trim, smooth=False)
    p.tube([(-0.158, 0, 0), (-0.185, 0, -0.004), (-0.20, 0, -0.04), (-0.185, 0.0, -0.09), (-0.150, 0.0, -0.132)], 0.0075, "cable", n=10)
    for s in (-1, 1):
        p.box((0.030, 0.007, 0.150), (-0.045, s * 0.121, -0.065), trim, 0.002)
        p.cyl(0.015, 0.012, (-0.045, s * 0.111, 0), ax="y", mat=trim, n=20)
        p.bolts([(-0.045, s * 0.1265, 0)], r=0.008, h=0.007, ax="y" if s > 0 else "-y")
    p.box((0.038, 0.249, 0.008), (-0.045, 0, -0.140), trim, 0.002)
    p.bolts([(-0.045, 0.07, -0.134), (-0.045, -0.07, -0.134)], r=0.007, h=0.006)


def pod_concord(p):
    pod(p, "shell", "brass")


def flood(p, mat="armour", trim="steel"):
    """Floodlight box (light 0.32 x 0.20 m): finned back, driver box, yoke."""
    w, h = 0.172, 0.112
    p.add(box((0.055, 2 * w, 2 * h), 0.010, 3), T(-0.040, 0, 0), mat)
    for i in range(17):
        y = (i - 8) * 0.0195
        p.add(prism([(-0.066, -0.098), (-0.066, 0.098), (-0.098, 0.080), (-0.104, 0.060), (-0.104, -0.060), (-0.098, -0.080)], 0.0045, 0.0012, 1), T(0, y, 0), mat)
    p.box((0.036, 0.120, 0.070), (-0.112, 0, -0.010), "frame", 0.005)
    p.bolts([(-0.131, y, z) for y in (-0.05, 0.05) for z in (-0.036, 0.016)], r=0.004, h=0.003, ax="-x")
    p.cyl(0.011, 0.02, (-0.112, 0.03, -0.052), mat=trim, n=6)
    p.tube([(-0.112, 0.03, -0.060), (-0.112, 0.03, -0.09), (-0.100, 0.05, -0.13), (-0.075, 0.08, -0.160)], 0.0065, "cable", n=10)
    for s in (-1, 1):
        p.box((0.034, 0.007, 0.190), (-0.045, s * 0.190, -0.075), trim, 0.002)
        p.cyl(0.022, 0.014, (-0.045, s * 0.180, 0), ax="y", mat=trim, n=24)
        p.bolts([(-0.045, s * 0.1945, 0)], r=0.010, h=0.009, ax="y" if s > 0 else "-y")
    p.box((0.042, 0.387, 0.009), (-0.045, 0, -0.170), trim, 0.002)
    p.bolts([(-0.045, 0.0, -0.163)], r=0.011, h=0.009)


def flood_concord(p):
    flood(p, "shell", "brass")


def wall_plate(p, mat="armour", trim="steel"):
    """Behind a globe on a wall: round cast plate with a conduit coming down to it. The wall is at x = -0.19."""
    ring(p, [(0.02, -1.90), (1.02, -1.90), (1.05, -1.84), (1.05, -1.72), (0.98, -1.64), (0.60, -1.56), (0.44, -1.42), (0.02, -1.42)], mat, 44)
    screws(p, 4, 0.90, -1.615, 0.0055, 45, trim)
    p.tube([(-0.178, 0, 0.09), (-0.178, 0, 0.16), (-0.178, 0, 0.30)], 0.0095, trim, n=12)
    p.cyl(0.015, 0.022, (-0.178, 0, 0.112), mat=trim, n=6)
    for z in (0.20,):
        p.box((0.006, 0.046, 0.016), (-0.187, 0, z), trim, 0.0015)
        p.add(tube([(-0.186, -0.016, z), (-0.172, -0.014, z), (-0.1665, 0, z), (-0.172, 0.014, z), (-0.186, 0.016, z)], 0.0035, 6, 4), None, trim)


def wall_plate_concord(p):
    wall_plate(p, "shell", "brass")


def street(p):
    """Street lamp head: the light faces +x (hang it downwards), a long cast shell runs back along +z to its pole clamp."""
    out = [(-0.112, -0.105), (-0.126, -0.02), (-0.120, 0.12), (-0.098, 0.26), (-0.075, 0.34), (-0.020, 0.34), (-0.012, 0.13), (-0.006, 0.112), (-0.006, -0.112), (-0.030, -0.135), (-0.080, -0.132)]
    p.add(prism(out, 0.236, 0.022, 4), None, "alloy")
    for i in range(9):
        z = -0.06 + i * 0.026
        p.add(prism([(-0.112, z - 0.004), (-0.148, z), (-0.148, z + 0.004), (-0.112, z + 0.008)], 0.150 - abs(i - 4) * 0.008, 0.0015, 1), None, "alloy")
    p.cyl(0.031, 0.16, (-0.048, 0, 0.40), mat="steel", n=28)
    for z in (0.355, 0.42):
        p.cyl(0.039, 0.022, (-0.048, 0, z), mat="alloy", n=28)
        p.bolts([(-0.010, 0, z)], r=0.007, h=0.007, ax="x")
    p.cyl(0.017, 0.032, (-0.158, 0, 0.215), ax="x", mat="polymer", n=24)   # the light sensor on top
    p.box((0.006, 0.17, 0.10), (-0.009, 0, 0.19), "alloy", 0.003)
    p.bolts([(-0.004, y, z) for y in (-0.07, 0.07) for z in (0.152, 0.228)], r=0.0045, h=0.003, ax="x")


def batten(p):
    """A 1.2 m tube fitting. The tube (radius 13 mm) lies along y at the origin; the ceiling is at x = -0.085."""
    p.add(prism([(-0.085, -0.036), (-0.085, 0.036), (-0.052, 0.036), (-0.036, 0.020), (-0.036, -0.020), (-0.052, -0.036)], 1.24, 0.003, 2), None, "shell")
    for s in (-1, 1):
        p.box((0.062, 0.022, 0.040), (-0.024, s * 0.600, 0), "rubber", 0.004)
        p.cyl(0.0136, 0.030, (0, s * 0.577, 0), ax="y", mat="alloy", n=24)
        p.bolts([(-0.0355, s * 0.48, 0)], r=0.0045, h=0.003, ax="x")
        p.box((0.003, 0.060, 0.076), (-0.0835, s * 0.40, 0), "steel", 0.001)
    p.box((0.012, 0.150, 0.026), (-0.034, 0.10, 0), "frame", 0.003)
    p.tube([(-0.075, 0.62, 0), (-0.075, 0.66, 0), (-0.075, 0.74, 0)], 0.007, "steel", n=10)


def lantern(p, mat="steel", trim="frame"):
    """A carried or hung lantern: four panes (0.13 x 0.18 m) round the origin, roof, chimney, base, ring. Up is +z."""
    for y in (-1, 1):
        for x in (-1, 1):
            p.box((0.011, 0.011, 0.205), (x * 0.069, y * 0.069, 0), mat, 0.002)
    for z in (-0.098, 0.098):
        for turn in range(4):
            p.add(box((0.012, 0.148, 0.014), 0.002), R("z", 90 * turn) @ T(0.069, 0, z), mat)
    for turn in range(4):   # wires that keep the panes
        for z in (-0.034, 0.034):
            p.add(cyl(0.0022, 0.130, 0.0004, 8), R("z", 90 * turn) @ T(0.0755, 0, z) @ AX["y"], "steel")
    p.lathe([(0.0, -0.140), (0.090, -0.140), (0.095, -0.134), (0.095, -0.116), (0.086, -0.104), (0.0, -0.104)], mat=trim, n=36)
    p.lathe([(0.0, 0.103), (0.094, 0.103), (0.099, 0.108), (0.094, 0.116), (0.044, 0.150), (0.036, 0.156), (0.0, 0.156)], mat=trim, n=36)
    p.lathe([(0.0, 0.152), (0.034, 0.152), (0.034, 0.182), (0.046, 0.186), (0.048, 0.192), (0.014, 0.206), (0.0, 0.206)], mat=mat, n=28)
    for i in range(8):
        a = math.radians(45 * i)
        p.cyl(0.0052, 0.004, (0.0335 * math.cos(a), 0.0335 * math.sin(a), 0.168), ax="x", mat="soot", n=10, rot=R("z", 45 * i))
    p.tube([(0, -0.070, 0.112), (0, -0.074, 0.18), (0, -0.045, 0.245), (0, 0, 0.268), (0, 0.045, 0.245), (0, 0.074, 0.18), (0, 0.070, 0.112)], 0.0032, "steel", n=8)
    p.cyl(0.013, 0.026, (0.074, 0.030, -0.121), ax="x", mat="brass", n=18)


def lantern_concord(p):
    lantern(p, "brass", "shell")


def beacon(p):
    """Under a marker light's dome (radius 0.1, standing on z = 0, up +z): cast foot with three lugs."""
    p.lathe([(0.0, -0.075), (0.128, -0.075), (0.134, -0.069), (0.134, -0.050), (0.120, -0.030), (0.112, 0.004), (0.106, 0.010), (0.100, 0.006), (0.0, 0.006)], mat="armour", n=44)
    p.lathe([(0.100, 0.0), (0.112, 0.002), (0.114, 0.010), (0.106, 0.014), (0.099, 0.010), (0.100, 0.0)], mat="rubber", n=44)
    for i in range(3):
        m = R("z", 120 * i)
        p.add(box((0.050, 0.036, 0.012), 0.004), m @ T(0.145, 0, -0.068), "armour")
        p.add(cyl(0.007, 0.007, 0.001, 6), m @ T(0.153, 0, -0.059), "steel", smooth=False)
    p.tube([(-0.12, 0, -0.055), (-0.16, 0, -0.055), (-0.20, 0.01, -0.068), (-0.27, 0.02, -0.069)], 0.007, "cable", n=8)


PIECES = [rim_colony, rim_guard, rim_concord, rim_city, rim_pirate, rim_remnant, rim_small, rim_square_colony, rim_square_concord,
          rim_square_city, rim_strip, collar_colony, collar_concord, cage, socket, holder, pod, pod_concord, flood, flood_concord,
          wall_plate, wall_plate_concord, street, batten, lantern, lantern_concord, beacon]


def build():
    M = Model("LampKit")
    for i, make in enumerate(PIECES):
        at = Vector((0.0, (i % 6) * 0.9 - 2.2 + (0.5 if make is batten else 0), 0.8 + (i // 6) * 1.0))
        p = M.part(make.__name__, pivot=at)
        make(p)
        bmesh.ops.transform(p.bm, matrix=Matrix.Translation(at), verts=p.bm.verts)
    M.palette = PAINTS
    M.info_mud, M.dirt, M.chips, M.lift, M.edge_reach = 0, 0.62, 0.02, 0, 0.0035
    M.muzzles, M.fx = [], {}
    return M
