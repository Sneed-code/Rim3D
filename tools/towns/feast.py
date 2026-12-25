"""What stands round a feast, wedding or holiday (docs/design/gatherings.md): the bunting poles, the pod plate people throw
bolts at on Dent Day, and Bucket Day's buckets. Drawn by UFeastDressSubsystem; the bunting itself is PR_Line_Flags_*."""
import math

from mathutils import Matrix, Vector, noise

import detail as D
from kit import BOX, CLOTH, FADED, GREY, IRON, LOG, RED, ROPE, RUST, TARP, WOOD, ZINC, K, kit, rx, ry, rz

TAU = 2 * math.pi


@kit
def TW_Feast_Pole():
    """A peeled sapling 3 m high, wedged with stones, strips of cloth wound round it. The bunting ties on at 2.9 m."""
    k = K("TW_Feast_Pole")
    k.pole((0, 0, -0.25), (0.015, 0.01, 3.06), 0.048, LOG, 12, 0.018, 0.68)
    for i, (z, t) in enumerate(((0.62, 40), (1.05, 190), (1.73, 300), (2.31, 95))):  # where the branches were
        a = math.radians(t)
        r = 0.046 - 0.005 * z
        k.pole((math.cos(a) * r * 0.5, math.sin(a) * r * 0.5, z), (math.cos(a) * (r + 0.03), math.sin(a) * (r + 0.03), z + 0.035), 0.013 - 0.002 * i, LOG, 8)
    for i in range(7):
        t = TAU * i / 7 + 0.2 * (i % 3)
        D.stone(k, (math.cos(t) * 0.12, math.sin(t) * 0.12, 0.02), 0.055 + 0.018 * (i % 3), 20 + i)
    for i in range(5):
        t = TAU * i / 5 + 0.4
        k.lump((math.cos(t) * 0.1, math.sin(t) * 0.09, 0.0), (0.11, 0.1, 0.035), "TN_Mud", 0.4, i, 2)
    k.tie((0.012, 0.008, 2.9), (0, 0, 1), 0.036, 6)
    k.tie((0.013, 0.008, 2.74), (0, 0, 1), 0.037, 3)
    # A strip of cloth wound up the pole, its end loose.
    for sheet, z0, z1, turns, start in ((RED, 0.95, 2.62, 4.5, 0.0), (FADED, 1.02, 2.68, 4.5, math.pi)):
        def at(i, j, z0=z0, z1=z1, turns=turns, start=start):
            v = i / 72
            t = start + v * turns * TAU
            z = z0 + (z1 - z0) * v + (j / 3 - 0.5) * 0.085
            r = 0.0535 - 0.0056 * z + 0.004 * noise.noise(Vector((i * 0.35, j * 0.9, z0))) + (0.004 if j in (0, 3) else 0.0015)
            c = math.sin(math.pi * min(1.0, max(0.0, z / 3.0))) * 0.018
            return Vector((math.cos(t) * r + c * 0.4, math.sin(t) * r + c * 0.4, z))
        k.grid(at, 72, 3, sheet)
        k.tie((0.012, 0.01, z0 + 0.01), (0, 0, 1), 0.052, 2)
    # The peg a lantern hangs on, to the middle of the floor: under the bunting, over everybody's head, clear of the cloth.
    k.pole((0.012, -0.03, 2.4), (0.012, 0.33, 2.53), 0.017, LOG, 9, 0.008, 0.8)
    k.pole((0.012, 0.03, 2.18), (0.012, 0.2, 2.475), 0.012, LOG, 8, 0.004, 0.85)
    k.tie((0.012, 0.012, 2.415), (0, 0, 1), 0.05, 4)
    k.tie((0.012, 0.3, 2.52), (0, 1, 0.36), 0.0145, 3)
    D.rag(k, 0.03, 0.12, 2.2, 2.72, -0.03, RED, 4, 2, 0.05, 0)
    D.rag(k, -0.11, -0.03, 2.3, 2.74, 0.02, FADED, 9, 2, 0.05, 0)
    k.done()


@kit
def TW_Feast_Lantern():
    """A jar lamp off a crashed pod in a cage of wire, hanging by its hook: the hook's bend is at the origin, 0.3 m out and 2.535 m up on the pole."""
    k = K("TW_Feast_Lantern")
    k.tube([(0, 0.018, -0.012), (0, 0.016, 0.006), (0, 0, 0.014), (0, -0.016, 0.004), (0, -0.012, -0.02), (0, 0, -0.045)], 0.0045, GREY, 7)
    k.turned((0, 0, -0.34), [(0.02, -0.03), (0.045, 0), (0.05, 0.03)], GREY, 12)
    k.turned((0, 0, -0.34), [(0.05, 0.225), (0.092, 0.234), (0.056, 0.27), (0.02, 0.292), (0.012, 0.3)], GREY, 12)
    for i in range(8):
        t = TAU * i / 8
        k.tube([(math.cos(t) * 0.05, math.sin(t) * 0.05, -0.31), (math.cos(t) * 0.07, math.sin(t) * 0.07, -0.21), (math.cos(t) * 0.066, math.sin(t) * 0.066, -0.11)], 0.004, GREY, 5)
    for z, rad in ((-0.255, 0.063), (-0.17, 0.071)):
        k.tube([(math.cos(TAU * i / 24) * rad, math.sin(TAU * i / 24) * rad, z) for i in range(25)], 0.0032, GREY, 5)
    k.turned((0, 0, -0.34), [(0.042, 0.03), (0.055, 0.1), (0.055, 0.17), (0.046, 0.225)], "TN_Glass", 14)
    k.lump((0, 0, -0.225), (0.05, 0.05, 0.03), "TN_Warm_Glow", 0, 0, 1)
    k.done()


def dent(x, z, hits):
    y = 0.0
    for hx, hz, r, d in hits:
        q = math.hypot(x - hx, z - hz) / r
        y += d * math.exp(-q * q * 2.2) - d * 0.22 * math.exp(-((q - 1.25) ** 2) * 9)
    return y


@kit
def TW_Feast_Plate():
    """A curved hull plate off a landing pod, propped up on two crossed poles and dented all over. Its face is to -Y."""
    k = K("TW_Feast_Plate")
    r = k.r
    hits = [(r.gauss(0.05, 0.3), r.gauss(1.12, 0.27), r.uniform(0.03, 0.085), r.uniform(0.012, 0.04)) for _ in range(44)]
    lean = rx(-9)

    def face(i, j, back=0.0):
        x, z = (i / 84 - 0.5) * 1.24, 0.42 + j / 90 * 1.36
        corner = max(0.0, abs(x) - 0.5) + max(0.0, abs(z - 1.1) - 0.58)
        y = -0.16 * (1 - (x / 0.62) ** 2) + dent(x, z, hits) + 0.35 * corner * corner + back
        return lean @ Vector((x, y, z - 0.42)) + Vector((0, 0.02, 0.42))

    def paint(i, j):  # heat shield below, hull paint above
        x, z = (i / 84 - 0.5) * 1.24, 0.42 + j / 90 * 1.36
        return RUST if z < 0.62 + 0.05 * noise.noise(Vector((x * 4, z * 3, 2))) else BOX if x > 0.32 + 0.02 * noise.noise(Vector((z * 5, 1, 1))) else ZINC
    k.grid(face, 84, 90, paint)
    k.grid(lambda i, j: face(84 - i, j, 0.012), 84, 90, IRON)
    for x in (-0.575, 0.575):  # the frame it was riveted to
        for n in range(11):
            z = 0.5 + n * 0.12
            p = lean @ Vector((x, -0.16 * (1 - (x / 0.62) ** 2) - 0.004, z - 0.42)) + Vector((0, 0.02, 0.42))
            k.disc(p, (0, 1, 0.1), 0.014, 0.012, GREY, 9)
    for i in range(3):  # ribs behind
        z = 0.62 + 0.46 * i
        k.tube([lean @ Vector((x, -0.16 * (1 - (x / 0.62) ** 2) + 0.035, z - 0.42)) + Vector((0, 0.02, 0.42)) for x in (-0.55, -0.3, 0.0, 0.3, 0.55)], 0.018, IRON, 7)
    k.pole((-0.62, 0.02, -0.1), (0.18, 0.42, 1.55), 0.036, LOG, 10, 0.012, 0.8)
    k.pole((0.62, 0.02, -0.1), (-0.18, 0.42, 1.55), 0.038, LOG, 10, -0.012, 0.8)
    k.pole((0.0, 0.95, -0.1), (0.0, 0.33, 1.36), 0.034, LOG, 10, 0.02, 0.85)
    k.pole((-0.7, 0.0, 0.4), (0.7, 0.015, 0.41), 0.032, LOG, 10, 0.01)
    for x in (-0.44, 0.44):
        k.tie((x, 0.05, 0.4), (1, 0, 0), 0.036, 4)
    k.tie((0.0, 0.33, 1.31), (0.2, 0.1, 1), 0.075, 6)
    for i in range(16):  # bolts that missed or bounced
        x, y = r.gauss(0, 0.5), r.uniform(-1.3, 0.35)
        a = r.uniform(0, 180)
        d = rz(a) @ Vector((0.028, 0, 0))
        k.disc((x, y, 0.012), d, 0.008, 0.055, GREY if i % 3 else RUST, 8)
        k.disc(Vector((x, y, 0.012)) + d, d, 0.015, 0.012, GREY if i % 3 else RUST, 6)
    k.done()


def bucket(k, at, turn, sheet, water=None, s=1.0):
    """A riveted bucket with rolled edges and a wire handle. `water`: how high it stands, 0 to 1."""
    o = Vector(at)

    def ring(rad, z, seg=28):
        return [o + turn @ Vector((math.cos(TAU * i / seg) * rad * s, math.sin(TAU * i / seg) * rad * s, z * s)) for i in range(seg + 1)]
    prof = [(0.095, 0.0), (0.1, 0.012), (0.104, 0.05), (0.1155, 0.12), (0.118, 0.126), (0.1155, 0.132), (0.128, 0.215), (0.134, 0.268), (0.139, 0.275)]
    inner = [(0.133, 0.272), (0.128, 0.262), (0.112, 0.12), (0.1, 0.03), (0.09, 0.012)]
    k.grid(lambda i, j: ring(*prof[j])[i], 28, len(prof) - 1, sheet, True)
    k.grid(lambda i, j: ring(*inner[j])[i], 28, len(inner) - 1, sheet, True)
    k.disc(o + turn @ Vector((0, 0, 0.012 * s)), turn @ Vector((0, 0, 1)), 0.096 * s, 0.006, sheet, 28)
    k.tube(ring(0.139, 0.274), 0.006 * s, sheet, 6)
    k.tube(ring(0.098, 0.006), 0.005 * s, sheet, 6)
    for i in range(6):  # the seam's rivets
        z = 0.03 + i * 0.044
        rad = 0.099 + 0.13 * z
        k.disc(o + turn @ Vector((rad * s, 0.0, z * s)), turn @ Vector((1, 0, 0)), 0.006 * s, 0.007 * s, GREY, 7)
    for q in (-1, 1):
        k.disc(o + turn @ Vector((0, q * 0.136 * s, 0.245 * s)), turn @ Vector((0, 1, 0)), 0.018 * s, 0.01 * s, GREY, 10)
    a = math.radians(62)
    pts = [Vector((math.sin(a) * math.sin(t) * 0.145, math.cos(t) * 0.143, 0.245 + math.cos(a) * math.sin(t) * 0.145)) for t in [math.pi * i / 14 for i in range(15)]]
    k.tube([o + turn @ (p * s) for p in pts], 0.0042 * s, GREY, 6)
    if water is not None:
        rad = (0.1 + 0.125 * water * 0.27) * 0.97
        k.disc(o + turn @ Vector((0, 0, 0.27 * water * s)), turn @ Vector((0, 0, 1)), rad * s, 0.002, "TN_Glass", 28)


@kit
def TW_Feast_Buckets():
    """Two full buckets, one kicked over, a dipper and a wet shirt."""
    k = K("TW_Feast_Buckets")
    bucket(k, (-0.17, 0.05, 0), rz(20), ZINC, 0.86)
    bucket(k, (0.16, 0.12, 0), rz(150), RUST, 0.7, 0.93)
    bucket(k, (0.12, -0.27, 0.126), rz(35) @ ry(84), ZINC, None, 0.95)
    k.turned((-0.42, -0.12, 0.0), [(0.035, 0.004), (0.045, 0.012), (0.05, 0.06), (0.046, 0.062), (0.04, 0.014)], GREY, 16, None)
    k.tube([(-0.37, -0.12, 0.05), (-0.29, -0.15, 0.06), (-0.17, -0.2, 0.012)], 0.006, GREY, 6)
    for f, (dx, dy) in enumerate(((0, 0), (0.05, 0.03))):
        k.grid(lambda i, j, f=f: Vector((-0.12 + dx + (i / 48 - 0.5) * 0.34, -0.42 + dy + (j / 36 - 0.5) * 0.26,
                                         0.02 + 0.02 * f + 0.045 * abs(noise.noise(Vector((i * 0.1, j * 0.113, 5 + f * 3)))) + 0.012 * math.sin(i * 0.3 + j * 0.13)
                                         - 0.03 * max(0.0, (max(abs(i / 48 - 0.5), abs(j / 36 - 0.5)) - 0.38) / 0.12))), 48, 36, CLOTH if f == 0 else TARP)
    k.done()
