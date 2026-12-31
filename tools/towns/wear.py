"""What the Party Line wears (docs/design/party-line.md): Apparel_LineSet on the head, Apparel_LinePack on an operator's back. In the
towns' sheets, so that a lineman looks like he came out of his own wall. The set's origin is the head bone's joint, the pack's the
middle of the back at the shoulder blades (1.35 m up); face to -Y, metres."""
import math
import random

from mathutils import Matrix, Vector

import detail as D
from kit import (RUBBED as BRASS, CLOTH, FADED, GREEN, GREY, HIDE, IRON, LEAD, LINEN, RED, ROPE, RUBBER, RUST, TAR, WAX, WHITE, WOOD, K, kit, rx, ry, rz)
from line import arms, horn, pot, receiver, swept, to, wax

TAU = 2 * math.pi
CM = 0.01
# How far the skin is from the head's own axis, cm: by height over the head bone and by angle from the nose, 0 to 90 degrees by tens
# (MakeHuman's grown-up base head, tools/mocap/pair/body.py). Noses and chins are smoothed over: this is what a mask lies on.
FACE = {-8.2: (9.6, 9.2, 8.0, 6.6, 5.6, 5.2, 5.0, 5.1, 5.4, 5.8), -7: (11.4, 10.8, 9.4, 7.9, 6.6, 5.7, 5.2, 5.2, 5.4, 5.8), -6: (12.0, 11.4, 10.2, 8.9, 7.6, 6.5, 5.8, 5.5, 5.5, 5.8),
        -4: (12.6, 12.0, 10.9, 9.7, 8.6, 7.7, 6.9, 6.2, 5.9, 6.0), -2: (13.3, 12.5, 11.2, 10.1, 9.1, 8.1, 7.4, 6.7, 6.3, 6.3), 0: (14.0, 12.4, 11.0, 10.4, 9.6, 8.6, 7.9, 7.4, 7.6, 8.0),
        1.4: (13.6, 11.6, 10.8, 10.5, 9.7, 8.8, 8.0, 7.6, 7.6, 7.8)}
CROWN = ((0, 9.6), (15, 9.5), (30, 9.8), (45, 10.6), (60, 11.5), (75, 12.1), (90, 12.3), (105, 12.1), (120, 11.5), (135, 10.6), (150, 9.8), (165, 9.5), (180, 9.6))


def skin(z, deg):
    """The face's distance from the axis, metres, at `z` cm and `deg` from the nose."""
    zs = sorted(FACE)
    z = max(zs[0], min(zs[-1], z))
    hi = next(i for i, q in enumerate(zs) if q >= z)
    lo = max(0, hi - 1)
    f = 0 if hi == lo else (z - zs[lo]) / (zs[hi] - zs[lo])

    def ring(row):
        a = min(89.99, abs(deg)) / 10
        i = int(a)
        return row[i] + (row[min(9, i + 1)] - row[i]) * (a - i)
    return (ring(FACE[zs[lo]]) * (1 - f) + ring(FACE[zs[hi]]) * f) * CM


def strap(k, pts, out, wide, thick, sheet, holes=0):
    """A flat strap along `pts`; `out(p)` points away from what it lies on."""
    pts = [Vector(p) for p in pts]
    n = len(pts) - 1
    ring = ((-1, 0), (-0.82, 1), (0.82, 1), (1, 0))

    def at(i, j):
        p = pts[j]
        d = (pts[min(n, j + 1)] - pts[max(0, j - 1)]).normalized()
        o = Vector(out(p))
        o = (o - d * o.dot(d)).normalized()
        side = d.cross(o)
        s, h = ring[i % 4]
        return p + side * s * wide / 2 + o * h * thick
    k.grid(at, 4, n, sheet, True)
    for i in range(holes):
        p = pts[int((i + 0.5) / holes * n)]
        k.disc(p + Vector(out(p)).normalized() * (thick + 0.0002), Vector(out(p)), 0.0028, 0.0012, BRASS, 8)


@kit
def Apparel_LineSet():
    k = K("Apparel_LineSet")
    r = random.Random(31)
    mid = Vector((0, 0.009, 0.03))

    # The band over the crown, and a sprung wire on it.
    def over(a, rise=0.0, y=0.0):
        i = min(len(CROWN) - 2, int(a / 15))
        rad = CROWN[i][1] + (CROWN[i + 1][1] - CROWN[i][1]) * (a / 15 - i)
        return mid + Vector((math.cos(math.radians(a)) * (rad * CM + rise), y, math.sin(math.radians(a)) * (rad * CM + rise)))
    strap(k, [over(a, 0.002) for a in range(4, 177, 6)], lambda p: p - mid, 0.026, 0.0035, HIDE, 9)
    for y in (-0.0085, 0.0085):
        k.tube([over(a, 0.0075, y) for a in range(2, 179, 6)], 0.0016, BRASS, 6)
    # Round the back of the head, buckled.
    back = []
    for i in range(17):
        a = math.radians(-90 + 180 * i / 16)
        back.append(Vector((math.sin(a) * 0.092, 0.014 + math.cos(a) * 0.094, 0.012)))
    strap(k, back, lambda p: Vector((p.x, p.y, 0)), 0.018, 0.003, HIDE)
    k.box((0.022, 0.104, 0.0), (0.045, 0.113, 0.024), BRASS, 0.002, rz(-14), (0.033, 0.108, 0.012))

    # The mask over nose and mouth: hide, sewn to a lead rim, a gauze box for the bad air.
    nu, nv = 44, 14

    def shell(i, j, off):
        deg = -82 + 164 * i / nu
        f = j / nv
        side = abs(deg) / 82
        low, high = -8.0 + 4.6 * side ** 1.6, 1.2 - 2.4 * side ** 1.2 + 0.9 * math.exp(-(deg / 11) ** 2)
        z = low + (high - low) * f
        puff = 0.006 + 0.006 * math.sin(math.pi * f) * (1 - side)
        rad = skin(z, deg) + puff + off + 0.0008 * math.sin(deg * 0.9 + f * 7)
        a = math.radians(deg)
        return Vector((math.sin(a) * rad, -math.cos(a) * rad, z * CM))
    k.grid(lambda i, j: shell(i, j, 0.0), nu, nv, HIDE)
    k.grid(lambda i, j: shell(nu - i, j, -0.0035), nu, nv, HIDE)
    rim = [shell(i, 0, 0.0) for i in range(nu + 1)] + [shell(nu, j, 0.0) for j in range(1, nv + 1)] + [shell(i, nv, 0.0) for i in range(nu - 1, -1, -1)] + [shell(0, j, 0.0) for j in range(nv - 1, -1, -1)]
    k.tube(rim, 0.0034, LEAD, 7)
    for i in range(0, len(rim) - 1, 3):  # its stitches
        p = rim[i]
        o = Vector((p.x, p.y, 0)).normalized()
        k.tube([p + o * 0.0036 + Vector((0, 0, 0.0045)), p + o * 0.0048, p + o * 0.0036 - Vector((0, 0, 0.0045))], 0.0009, LINEN, 4)
    k.tube([shell(nu // 2, j, 0.0016) for j in range(nv + 1)], 0.0018, HIDE, 6)  # the seam down the nose
    for s in (-1, 1):  # to the ear cups
        a, b = shell(0 if s < 0 else nu, 8, 0.0), Vector((s * 0.094, 0.006, 0.02))
        strap(k, [a.lerp(b, t / 6) + Vector((s * 0.004 * math.sin(math.pi * t / 6), 0, 0)) for t in range(7)], lambda p: Vector((p.x, 0, 0)), 0.014, 0.0028, HIDE)
    # The mouthpiece: what they say goes down the line, not to you.
    m = Vector((0, -0.127, -0.045))
    way = Vector((0, -1, -0.22)).normalized()
    k.turned(m, [(0.027, -0.004), (0.031, 0.002), (0.031, 0.012), (0.026, 0.016), (0.026, 0.024), (0.029, 0.027), (0.029, 0.031), (0.024, 0.033)], BRASS, 26, to(way))
    k.disc(m + way * 0.0338, way, 0.0225, 0.002, RUBBER, 24)
    for ring_, n in ((0.0, 1), (0.007, 6), (0.0135, 11), (0.019, 16)):
        for i in range(n):
            t = TAU * i / n
            k.disc(m + way * 0.0349 + to(way) @ Vector((math.cos(t) * ring_, math.sin(t) * ring_, 0)), way, 0.0017, 0.0012, BRASS, 6)
    for i in range(6):
        t = TAU * i / 6
        k.disc(m + way * 0.0135 + to(way) @ Vector((math.cos(t) * 0.0285, math.sin(t) * 0.0285, 0)), way, 0.0021, 0.003, GREY, 6)
    g = m + Vector((0.052, 0.034, -0.004))  # the gauze box, on the left cheek
    gw = Vector((0.72, -0.62, -0.12)).normalized()
    k.turned(g, [(0.019, -0.008), (0.024, 0.0), (0.024, 0.02), (0.021, 0.024), (0.012, 0.024)], LEAD, 22, to(gw))
    k.disc(g + gw * 0.0235, gw, 0.019, 0.003, LINEN, 18)
    for t in (0, math.pi / 2):
        d = to(gw) @ Vector((math.cos(t) * 0.02, math.sin(t) * 0.02, 0))
        k.tube([g + gw * 0.026 - d, g + gw * 0.027, g + gw * 0.026 + d], 0.0014, GREY, 5)

    # The right ear: a cup, a bent neck and the horn. It listens forward and up.
    e = Vector((-0.093, 0.008, 0.03))
    k.turned(e + Vector((0.008, 0, 0)), [(0.036, 0.0), (0.038, 0.006), (0.034, 0.014), (0.028, 0.017)], HIDE, 24, to((-1, 0, 0)))
    k.turned(e, [(0.029, 0.004), (0.030, 0.012), (0.020, 0.020), (0.013, 0.024)], BRASS, 24, to((-1, 0, 0)))
    for i in range(5):
        t = TAU * i / 5
        k.disc(e + Vector((-0.013, math.cos(t) * 0.0245, math.sin(t) * 0.0245)), (-1, 0, 0), 0.0022, 0.002, GREY, 6)
    neck = swept(e + Vector((-0.02, 0, 0)), e + Vector((-0.062, 0.012, -0.004)), e + Vector((-0.064, 0.0, 0.046)), 10)
    k.tube(neck, 0.0105, BRASS, 14)
    for q in (2, 7):
        d = (neck[q + 1] - neck[q]).normalized()
        k.disc(neck[q], d, 0.0135, 0.005, LEAD, 16)  # soldered more than once
    horn(k, neck[-1], (-0.42, -0.62, 0.72), 0.185, 0.082, 0.0105, BRASS, 40)
    k.tube(swept(neck[-1] + Vector((0, 0.004, 0.02)), e + Vector((-0.02, -0.03, 0.085)), over(150, 0.008), 6), 0.0024, GREY, 6)  # a stay to the band

    # The left ear: wax to the brim, pressed flat with a thumb and stamped with the number of the house that did it.
    w = Vector((0.092, 0.008, 0.03))
    k.turned(w - Vector((0.007, 0, 0)), [(0.034, 0.0), (0.037, 0.005), (0.037, 0.013), (0.034, 0.016), (0.030, 0.013)], LEAD, 24, to((1, 0, 0)))
    k.turned(w, [(0.031, 0.004), (0.029, 0.011), (0.020, 0.0135), (0.0165, 0.0105), (0.001, 0.0100)], WAX, 24, to((1, 0, 0)))
    for i in range(3):
        k.box((w.x + 0.009, w.y - 0.0085 + 0.006 * i, w.z - 0.007), (w.x + 0.0115, w.y - 0.0060 + 0.006 * i, w.z + 0.007), WAX, 0.0006)
    for i, (y, drop) in enumerate(((-0.017, 0.030), (0.001, 0.052), (0.015, 0.024))):  # what ran over
        k.tube([w + Vector((0.009, y, -0.024)), w + Vector((0.0105, y * 1.05, -0.034)), w + Vector((0.003 - 0.0002 * i, y * 1.1, -0.036 - drop * 0.6)), w + Vector((-0.004, y * 1.1, -0.036 - drop))], 0.0042 - 0.0006 * i, WAX, 8, True)
        k.lump(w + Vector((-0.003, y * 1.1, -0.037 - drop)), (0.005, 0.005, 0.0065), WAX, 0.1, i, 2)
    # The cord, from the horn's cup behind the neck to the mouthpiece.
    k.tube(swept(e + Vector((-0.006, 0.004, -0.03)), e + Vector((0.012, -0.03, -0.1)), m + Vector((-0.024, 0.012, -0.02)), 14), 0.0032, CLOTH, 7)
    k.done()


@kit
def Apparel_LinePack():
    """An operator's back: a pole of insulators on a frame, coiled cable, and two horns. Aim for this one."""
    k = K("Apparel_LinePack")
    r = random.Random(12)
    y = 0.045
    for x in (-0.13, 0.13):  # the frame, bent ash
        k.tube([(x, y + 0.02, -0.34), (x * 1.02, y, -0.12), (x, y + 0.004, 0.08), (x * 0.86, y + 0.035, 0.22)], 0.011, WOOD, 9, True)
    for z in (-0.3, -0.1, 0.08):
        k.tube([(-0.135, y + 0.006, z), (0, y + 0.022, z), (0.135, y + 0.006, z)], 0.009, WOOD, 8, True)
        for x in (-0.13, 0.13):
            k.tube([(x + 0.016 * math.cos(t), y + 0.006 + 0.016 * math.sin(t), z + 0.004 * math.sin(2 * t)) for t in [TAU * i / 14 for i in range(29)]], 0.0028, ROPE, 5)
    k.box((-0.15, y - 0.022, -0.26), (0.15, y - 0.006, -0.16), HIDE, 0.007)  # pads against the back
    k.box((-0.13, y - 0.022, 0.03), (0.13, y - 0.006, 0.10), HIDE, 0.007)
    # The battery: a tarred box with a lead lid, jars inside.
    k.box((-0.115, y + 0.02, -0.33), (0.115, y + 0.145, -0.12), TAR, 0.006)
    k.box((-0.121, y + 0.014, -0.125), (0.121, y + 0.151, -0.108), LEAD, 0.004)
    for z in (-0.29, -0.17):
        k.box((-0.118, y + 0.016, z), (0.118, y + 0.149, z + 0.014), GREY, 0.002)
        k.bolts([(x, y + 0.149, z + 0.007) for x in (-0.1, 0, 0.1)], (0, 1, 0), 0.0045)
    for x in (-0.07, 0.0, 0.07):
        k.turned((x, y + 0.085, -0.108), [(0.014, 0), (0.014, 0.008), (0.008, 0.012), (0.008, 0.024)], BRASS, 12)
    wax(k, (0.06, y + 0.15, -0.21), 0.02, 3)
    # The coil, slung on the box.
    for i in range(7):
        rad = 0.115 + 0.006 * math.sin(i * 2.2)
        k.tube([(math.cos(t) * rad, y + 0.158 + 0.011 * (i % 3), -0.03 + math.sin(t) * rad * 0.95 + 0.004 * math.sin(3 * t + i)) for t in [TAU * q / 22 for q in range(23)]], 0.0075, (LEAD, RUBBER, CLOTH, LEAD, FADED)[i % 5], 7)
    for t in (0.7, 2.4, 4.6):
        c = Vector((math.cos(t) * 0.115, y + 0.168, -0.03 + math.sin(t) * 0.11))
        d = Vector((-math.sin(t), 0, math.cos(t)))
        n1, n2 = Vector((0, 1, 0)), d.cross(Vector((0, 1, 0)))
        for q in range(3):
            k.tube([c + d * 0.006 * (q - 1) + n1 * 0.023 * math.cos(u) + n2 * 0.017 * math.sin(u) for u in [TAU * j / 12 for j in range(13)]], 0.0024, ROPE, 5)
    # The pole over the head, its arms and pots.
    k.pole((0, y + 0.03, -0.12), (0, y + 0.05, 0.72), 0.013, TAR, 10)
    for z, w in ((0.50, 0.34), (0.61, 0.26)):
        k.box((-w / 2, y + 0.032, z), (w / 2, y + 0.052, z + 0.022), WOOD, 0.003)
        for x in (-w / 2 + 0.02, -w / 4 + 0.005, w / 4 - 0.005, w / 2 - 0.02):
            pot(k, (x, y + 0.042, z + 0.03), (0, 0, 1), 0.42, GREEN if abs(x) > 0.1 else WHITE)
        for i, x in enumerate((-w / 2 + 0.02, w / 2 - 0.02)):
            k.tube(swept((x, y + 0.05, z + 0.045), (x * 0.9, y + 0.12, z - 0.2), (x * 0.35, y + 0.09, -0.1), 12), 0.0028, (CLOTH, RUBBER)[i], 6)
    for s in (-1, 1):
        k.tube(swept((s * 0.06, y + 0.06, 0.0), (s * 0.17, y + 0.09, 0.06), (s * 0.17, y + 0.06, 0.24), 10), 0.010, BRASS, 12)
        horn(k, (s * 0.17, y + 0.06, 0.235), (s * 0.55, 0.25 if s < 0 else -0.05, 0.8), 0.21, 0.088, 0.010, BRASS, 34)
    receiver(k, (-0.15, y + 0.10, -0.16), rx(176), (-0.12, y + 0.10, -0.05), 0.9)
    k.done()
