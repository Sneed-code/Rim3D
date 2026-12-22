"""Robotics facility kit: the machines and furniture (docs/design/robotics-facility.md). Front (operator side) is -Y."""
import math

from mathutils import Vector

import atlas
from rflib import R, T
from shell import TAN, Z0, _yz, piece

RAD = math.radians


def feet(p, xs, ys, h=0.08, r=0.035):
    for x in xs:
        for y in ys:
            p.cyl((x, y, 0), (x, y, 0.018), r, "RF_Dark", 14)
            p.cyl((x, y, 0.018), (x, y, h), r * 0.35, "RF_Steel", 8, ch=0)


def panel(p, c, s, face, mat, gap=0.004, screws=True, t=0.006, r=0.005):
    """A screwed-on cover plate standing proud on a face: face 'x+', 'x-', 'y+', 'y-', 'z+'; s = (along, up)."""
    x, y, z = c
    a, u = s[0] / 2 - gap, s[1] / 2 - gap
    sg = 1 if face[1] == "+" else -1
    if face[0] == "y":
        p.box((x, y + sg * t / 2, z), (2 * a, t, 2 * u), mat, 0.002)
        q = [(x + i * (a - 0.02), y + sg * t, z + k * (u - 0.02)) for i in (-1, 1) for k in (-1, 1)]
        n = (0, sg, 0)
    elif face[0] == "x":
        p.box((x + sg * t / 2, y, z), (t, 2 * a, 2 * u), mat, 0.002)
        q = [(x + sg * t, y + i * (a - 0.02), z + k * (u - 0.02)) for i in (-1, 1) for k in (-1, 1)]
        n = (sg, 0, 0)
    else:
        p.box((x, y, z + t / 2), (2 * a, 2 * u, t), mat, 0.002)
        q = [(x + i * (a - 0.02), y + k * (u - 0.02), z + t) for i in (-1, 1) for k in (-1, 1)]
        n = (0, 0, 1)
    if screws and a > 0.03 and u > 0.03:
        p.bolts(q, n, r, "RF_Steel")


def slots(p, c, w, h, n, face="y-", mat="RF_Dark"):
    """A louvred vent: a dark recess and pressed blades."""
    x, y, z = c
    sg = 1 if face[1] == "+" else -1
    for i in range(n):
        zz = z - h / 2 + h * (i + 0.5) / n
        if face[0] == "y":
            p.box((x, y + sg * 0.004, zz), (w, 0.010, h / n * 0.45), mat, 0.0015, rot=(sg * -25, 0, 0))
        else:
            p.box((x + sg * 0.004, y, zz), (0.010, w, h / n * 0.45), mat, 0.0015, rot=(0, sg * 25, 0))


def face(c, s, f):
    """(point on the face from (along, up), width, height) of a box's face."""
    x, y, z = c
    sg = 1 if f[1] == "+" else -1
    if f[0] == "y":
        return (lambda a, u, o=0.0: (x + a, y + sg * (s[1] / 2 + o), z + u)), s[0], s[2]
    return (lambda a, u, o=0.0: (x + sg * (s[0] / 2 + o), y + a, z + u)), s[1], s[2]


def dress(p, c, s, f, mat, cols=1, rows=1, m=0.03, vent=(), door=(), label=None, gland=0, seam=True):
    """Clothes a bare box face as sheet-metal work: a dark seam line round it, cover plates screwed on in cols x rows, and on
    the named plates (counted from the lower left) a pressed vent, a door with hinges, latch and key, or a type plate; gland:
    cable glands low on the face with flex running down to the floor."""
    at, w, h = face(c, s, f)
    sg = 1 if f[1] == "+" else -1
    n = (0, sg, 0) if f[0] == "y" else (sg, 0, 0)
    cw, ch = (w - 2 * m) / cols, (h - 2 * m) / rows
    k = 0
    across = lambda a, u, o, wa, hu, t, q, b: p.box(at(a, u, o), (wa, t, hu) if f[0] == "y" else (t, wa, hu), q, b)
    if seam:
        across(0, 0, 0.0006, w - 2 * m + 0.010, h - 2 * m + 0.010, 0.003, "RF_Dark", 0)
    for j in range(rows):
        for i in range(cols):
            a, u = -w / 2 + m + (i + 0.5) * cw, -h / 2 + m + (j + 0.5) * ch
            panel(p, at(a, u), (cw, ch), f, mat, 0.003, k not in door, 0.007, 0.0055)
            if k in vent:
                vw, vh = cw * 0.68, min(ch * 0.6, 0.34)
                across(a, u, 0.0072, vw + 0.03, vh + 0.03, 0.003, "RF_Dark", 0)
                slots(p, at(a, u, 0.008), vw, vh, max(4, int(vh / 0.026)), f, "RF_Galv")
            if k in door:
                side = 1 if (i + j) % 2 else -1
                for v in (-0.36, 0, 0.36):                                       # hinge barrels
                    q = at(a - side * (cw / 2 - 0.004), u + v * ch, 0.011)
                    p.cyl((q[0], q[1], q[2] - 0.026), (q[0], q[1], q[2] + 0.026), 0.0075, "RF_Steel", 10, ch=0.001)
                across(a + side * (cw / 2 - 0.035), u, 0.012, 0.028, 0.10, 0.012, "RF_Dark", 0.003)
                across(a + side * (cw / 2 - 0.035), u + 0.012, 0.024, 0.014, 0.055, 0.014, "RF_Steel", 0.003)
                q = at(a + side * (cw / 2 - 0.035), u - 0.075, 0.006)
                p.cyl(q, tuple(v + e * 0.006 for v, e in zip(q, n)), 0.009, "RF_Steel", 14, ch=0.001)
            if label is not None and k == label[1]:
                rz = {"y-": 0, "y+": 180, "x+": 90, "x-": -90}[f]
                with p.at(T(*at(a, u + ch * 0.30, 0.0085)) @ R(0, 0, rz)):
                    p.sheet((0, 0, 0), (min(0.17, cw * 0.6), min(0.17, cw * 0.6) / 2), (0, 0), "RF_Labels", atlas.label(label[0]))
            k += 1
    for g in range(gland):
        a = -w / 2 + 0.09 + g * 0.055
        q = at(a, -h / 2 + 0.10, 0.004)
        e = tuple(v + o * 0.026 for v, o in zip(q, n))
        p.cyl(q, e, 0.014, "RF_Dark", 6, ch=0.002)
        e2 = tuple(v + o * 0.055 for v, o in zip(q, n))
        p.tube([e, e2, (e2[0], e2[1], max(0.012, q[2] - 0.16 - 0.02 * g))], 0.0075, "RF_Rubber", 8, bend=0.025)


def baseplate(p, x, y, z, w, d):
    """A bolted foot for a post, with a washer and nut at each corner."""
    p.box((x, y, z + 0.005), (w, d, 0.010), "RF_Dark", 0.002)
    for a in (-1, 1):
        for b in (-1, 1):
            q = (x + a * (w / 2 - 0.022), y + b * (d / 2 - 0.022))
            p.cyl((*q, z + 0.010), (*q, z + 0.0125), 0.014, "RF_Galv", 16, ch=0.0005)
            p.bolt((*q, z + 0.0125), (0, 0, 1), 0.009, "RF_Steel")


def caster(p, x, y, r=0.05):
    p.cyl((x - 0.016, y, r), (x + 0.016, y, r), r, "RF_Rubber", 18, ch=0.006)
    p.cyl((x - 0.018, y, r), (x + 0.018, y, r), r * 0.4, "RF_Steel", 12)
    for s in (-1, 1):
        p.box((x + s * 0.024, y, r * 1.45), (0.004, 0.045, r * 1.6), "RF_Galv", 0.001)
    p.box((x, y, r * 2.3), (0.056, 0.055, 0.006), "RF_Galv", 0.001)


def drag_chain(p, pts, w=0.05, h=0.035):
    """Cable carrier: links along a path."""
    P = [Vector(q) for q in pts]
    path = []
    Q = [P[0] * 2 - P[1]] + P + [P[-1] * 2 - P[-2]]
    for i in range(1, len(Q) - 2):
        for k in range(12):
            t = k / 12
            a, b, c, d = Q[i - 1:i + 3]
            path.append(0.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    path.append(P[-1])
    acc, last = 0.0, path[0]
    for q in path[1:]:
        acc += (q - last).length
        if acc >= 0.042:
            d = (q - last).normalized()
            m = d.to_track_quat("X", "Z").to_matrix().to_4x4()
            m.translation = q
            with p.at(m):
                p.box((0, 0, 0), (0.040, w, h), "RF_Plastic", 0.004)
                p.box((0, 0, h / 2), (0.014, w * 0.8, 0.006), "RF_Dark", 0.001)
            acc, last = 0.0, q


# ---------------------------------------------------------------- the machines being made
def motor(p, c, r=0.022, h=0.02):
    x, y, z = c
    p.cyl((x, y, z), (x, y, z + h * 0.35), r * 0.9, "RF_Dark", 18, ch=0.001)
    p.cyl((x, y, z + h * 0.40), (x, y, z + h), r, "RF_Graphite", 20, ch=0.003)
    p.cyl((x, y, z + h), (x, y, z + h + 0.012), r * 0.22, "RF_Steel", 8, ch=0.001)


def propeller(p, c, r, turn=0.0, mat="RF_Dark", blades=2):
    """Twisted, tapered blades."""
    x, y, z = c
    p.cyl((x, y, z - 0.004), (x, y, z + 0.006), r * 0.09, mat, 14, ch=0.001)
    for b in range(blades):
        with p.at(T(x, y, z) @ R(0, 0, turn + 360 / blades * b)):
            rs = []
            for i in range(9):
                t = i / 8
                rad = r * (0.06 + 0.94 * t)
                ch = r * (0.10 + 0.13 * math.sin(min(1, t * 1.35 + .1) * math.pi * 0.72)) * (1 - 0.55 * max(0, t - .7) / .3)
                tw = RAD(26 - 18 * t)
                th = 0.0032 * (1.3 - t)
                ring = []
                for u, w in ((-.45, 0), (-.2, 1), (.15, 1), (.55, 0.1), (.55, -0.1), (.15, -.5), (-.2, -.5)):
                    a, bb = u * ch, w * th
                    ring.append((rad, a * math.cos(tw) - bb * math.sin(tw), a * math.sin(tw) + bb * math.cos(tw)))
                rs.append(ring)
            p.rings(rs, mat)


def quad(p, name="", span=0.62, body="RF_Cream", gun=False, spin=False):
    """A small quad drone: moulded shell, tapered arms, motors, two-blade props, skids, camera ball. Origin under the skids."""
    s = span / 0.62
    with p.at(T()):
        prof = [(0.0, 0.42), (0.10, 0.80), (0.35, 1.0), (0.65, 1.0), (0.88, 0.72), (1.0, 0.35)]
        rs = []
        for t, k in prof:                                      # shell: rounded, longer than wide
            z = (0.115 + 0.085 * t) * s
            ring = []
            for i in range(20):
                a = 2 * math.pi * i / 20
                ca, sa = math.cos(a), math.sin(a)
                e = 0.55
                ring.append((0.078 * s * k * math.copysign(abs(ca) ** e, ca), 0.135 * s * k * math.copysign(abs(sa) ** e, sa), z))
            rs.append(ring)
        p.rings(rs, body)
        p.box((0, 0.01 * s, 0.203 * s), (0.072 * s, 0.13 * s, 0.012 * s), "RF_Graphite", 0.004)
        for i in range(5):
            p.box((0, (-0.035 + i * 0.02) * s, 0.2095 * s), (0.05 * s, 0.006 * s, 0.004), "RF_Dark", 0.001)
        p.box((0, 0.13 * s, 0.150 * s), (0.05 * s, 0.02 * s, 0.022 * s), "RF_Dark", 0.003)
        p.cyl((0.02 * s, 0.09 * s, 0.205 * s), (0.02 * s, 0.10 * s, 0.30 * s), 0.0035, "RF_Rubber", 6, ch=0)
        for k, (sx, sy) in enumerate(((1, -1), (1, 1), (-1, 1), (-1, -1))):
            ex, ey = sx * 0.22 * s, sy * 0.22 * s
            a, b = Vector((sx * 0.055 * s, sy * 0.075 * s, 0.158 * s)), Vector((ex, ey, 0.172 * s))
            p.cyl(a, b, 0.016 * s, "RF_Graphite", 10, r2=0.011 * s, ch=0.002)
            p.tube([a + Vector((0, 0, 0.017 * s)), (a + b) / 2 + Vector((0, 0, 0.017 * s)), b + Vector((0, 0, 0.012 * s))], 0.0025 * s, "RF_Rubber", 6)
            p.cyl((ex, ey, 0.150 * s), (ex, ey, 0.184 * s), 0.021 * s, body, 16, ch=0.003)
            motor(p, (ex, ey, 0.184 * s), 0.022 * s, 0.022 * s)
            if spin:
                p.part(f"Prop{k + 1}", (ex, ey, 0.214 * s))
            propeller(p, (ex, ey, 0.214 * s), 0.135 * s, 35 + 70 * k + p.rng.uniform(0, 30))
            if spin:
                p.body()
            p.sheet((ex * 1.0, ey + sy * 0.0212 * s, 0.163 * s), (0.008, 0.006), (0 if sy < 0 else 180, 0), "RF_LedGreen" if sy > 0 else "RF_Light", (0, 0, 1, 1))
        for sx in (-1, 1):                                      # skids
            x = sx * 0.10 * s
            p.tube([(sx * 0.05 * s, -0.06 * s, 0.125 * s), (x, -0.07 * s, 0.03 * s), (x, -0.13 * s, 0.006 * s)], 0.006 * s, "RF_Graphite", 8, bend=0.02 * s)
            p.tube([(sx * 0.05 * s, 0.06 * s, 0.125 * s), (x, 0.07 * s, 0.03 * s), (x, 0.13 * s, 0.006 * s)], 0.006 * s, "RF_Graphite", 8, bend=0.02 * s)
            p.tube([(x, -0.15 * s, 0.006 * s), (x, 0.15 * s, 0.006 * s)], 0.006 * s, "RF_Rubber", 8, bend=0)
        # camera ball on its yoke under the nose
        p.box((0, -0.095 * s, 0.112 * s), (0.05 * s, 0.03 * s, 0.012 * s), "RF_Dark", 0.003)
        for sx in (-1, 1):
            p.box((sx * 0.030 * s, -0.095 * s, 0.088 * s), (0.006 * s, 0.024 * s, 0.05 * s), "RF_Dark", 0.002)
        p.lathe([(0.004 * s, -0.026 * s), (0.017 * s, -0.020 * s), (0.026 * s, 0), (0.017 * s, 0.020 * s), (0.004 * s, 0.026 * s)], "RF_Graphite", 18, T(0, -0.095 * s, 0.08 * s))
        p.cyl((0, -0.115 * s, 0.08 * s), (0, -0.126 * s, 0.08 * s), 0.013 * s, "RF_Lens", 14, ch=0.002)
        p.cyl((0, -0.112 * s, 0.08 * s), (0, -0.1165 * s, 0.08 * s), 0.012 * s, "RF_Dark", 14, ch=0)
        if gun:
            p.box((0, 0.0, 0.098 * s), (0.04 * s, 0.10 * s, 0.03 * s), "RF_Dark", 0.004)
            p.cyl((0, -0.03 * s, 0.095 * s), (0, -0.20 * s, 0.095 * s), 0.006 * s, "RF_Dark", 10)


def track(p, x, L, r, w, y0=0.0):
    """One crawler track: link belt round a sprocket, an idler and road wheels."""
    half = L / 2 - r
    per = 4 * half + 2 * math.pi * r
    n = int(per / 0.062)
    for i in range(n):
        d = per * i / n
        if d < 2 * half:
            c, a = (y0 - half + d, 0.0), 0.0
        elif d < 2 * half + math.pi * r:
            t = (d - 2 * half) / r
            c, a = (y0 + half + r * math.sin(t), r - r * math.cos(t)), t
        elif d < 4 * half + math.pi * r:
            c, a = (y0 + half - (d - 2 * half - math.pi * r), 2 * r), math.pi
        else:
            t = (d - 4 * half - math.pi * r) / r
            c, a = (y0 - half - r * math.sin(t), r + r * math.cos(t)), math.pi + t
        with p.at(T(x, c[0], c[1] + 0.022) @ R(math.degrees(a), 0, 0)):
            p.box((0, 0, 0.0), (w, 0.056, 0.014), "RF_Dark", 0.002)
            p.box((0, 0, -0.012), (w * 0.94, 0.018, 0.018), "RF_Rubber", 0.003)
            p.box((0, 0, 0.014), (0.03, 0.03, 0.022), "RF_Dark", 0.003)
    zc = r + 0.022
    for yy, rr in ((y0 - half, r - 0.016), (y0 + half, r - 0.016)):
        for s in (-1, 1):
            p.cyl((x + s * 0.045 - 0.010, yy, zc), (x + s * 0.045 + 0.010, yy, zc), rr, "RF_Graphite", 26, ch=0.004)
        p.cyl((x - w * 0.48, yy, zc), (x + w * 0.48, yy, zc), rr * 0.34, "RF_Steel", 16)
        p.bolts([(x + math.copysign(0.057, x), yy + rr * 0.6 * math.cos(k * math.pi / 3), zc + rr * 0.6 * math.sin(k * math.pi / 3)) for k in range(6)], (math.copysign(1, x), 0, 0), 0.009, "RF_Steel")
    m = 4
    for i in range(m):
        yy = y0 - half + 2 * half * (i + 0.5) / m
        rw = r * 0.56
        for s in (-1, 1):
            p.cyl((x + s * 0.042 - 0.014, yy, rw + 0.034), (x + s * 0.042 + 0.014, yy, rw + 0.034), rw, "RF_Rubber", 22, ch=0.006)
            p.cyl((x + s * 0.042 - 0.016, yy, rw + 0.034), (x + s * 0.042 + 0.016, yy, rw + 0.034), rw * 0.7, "RF_Olive", 18, ch=0.003)
        p.cyl((x - 0.066, yy, rw + 0.034), (x + 0.066, yy, rw + 0.034), rw * 0.2, "RF_Steel", 10)


def chassis(p, stage=0):
    """Tracked robot, 1.0 wide x 1.5 long. stage 0: bare hull open for its insides; 1: finished with turret and gun."""
    for s in (-1, 1):
        track(p, s * 0.40, 1.46, 0.165, 0.19)
        p.box((s * 0.285, 0, 0.215), (0.035, 1.02, 0.13), "RF_Graphite", 0.006)
    # hull tub: sloped nose and tail
    prof = [(-0.66, 0.24), (-0.50, 0.13), (0.52, 0.13), (0.66, 0.26), (0.66, 0.40), (-0.52, 0.40)]
    if stage:
        p.prism([(-0.68, 0.25), (-0.50, 0.13), (0.52, 0.13), (0.68, 0.26), (0.66, 0.44), (0.50, 0.50), (-0.34, 0.50), (-0.62, 0.38)], 0.56, "RF_Olive", _yz(), ch=0.010)
        for s in (-1, 1):                                      # track guards
            p.prism([(-0.74, 0.40), (0.72, 0.40), (0.76, 0.36), (0.77, 0.37), (0.73, 0.415), (-0.74, 0.415)], 0.24, "RF_Olive", T(s * 0.40, 0, 0) @ _yz(), ch=0.002)
            for y in (-0.45, 0.0, 0.45):
                p.box((s * 0.40, y, 0.45), (0.17, 0.30, 0.07), "RF_Olive", 0.008)
                p.box((s * 0.40, y, 0.488), (0.04, 0.09, 0.008), "RF_Dark", 0.002)
        panel(p, (0, 0.28, 0.50), (0.40, 0.34), "z+", "RF_Olive")
        slots(p, (0, 0.672, 0.35), 0.38, 0.12, 6, "y+")
        for s in (-1, 1):
            p.cyl((s * 0.20, -0.60, 0.385), (s * 0.20, -0.655, 0.375), 0.038, "RF_Graphite", 16)
            p.cyl((s * 0.20, -0.652, 0.375), (s * 0.20, -0.662, 0.373), 0.030, "RF_Light", 16, ch=0.002)
        turret(p, (0, -0.06, 0.50))
        return
    # stage 0: side plates, cross members, batteries, motors, looms
    for s in (-1, 1):
        p.prism(prof, 0.012, "RF_Olive", T(s * 0.26, 0, 0) @ _yz(), ch=0.002)
        p.box((s * 0.24, 0, 0.395), (0.05, 1.14, 0.010), "RF_Olive", 0.002)
        p.bolts([(s * 0.24, y, 0.40) for y in (-0.48, -0.3, -0.1, 0.1, 0.3, 0.5)], (0, 0, 1), 0.008)
    p.box((0, 0, 0.14), (0.51, 1.02, 0.012), "RF_Olive", 0.002)
    for y in (-0.44, -0.06, 0.24, 0.56):
        p.box((0, y, 0.37), (0.51, 0.035, 0.05), "RF_Olive", 0.004)
    for i in range(3):
        p.box((-0.11, -0.36 + i * 0.105, 0.235), (0.20, 0.092, 0.17), "RF_Graphite", 0.008)
        for dx in (-0.05, 0.05):
            p.cyl((-0.11 + dx, -0.36 + i * 0.105, 0.32), (-0.11 + dx, -0.36 + i * 0.105, 0.336), 0.010, "RF_Copper", 10)
    p.box((-0.11, -0.255, 0.337), (0.022, 0.24, 0.006), "RF_Copper", 0.001)
    for s in (-1, 1):
        p.cyl((s * 0.04, 0.42, 0.24), (s * 0.235, 0.42, 0.24), 0.075, "RF_Cream", 24, ch=0.008)
        for k in range(5):
            p.cyl((s * (0.07 + k * 0.028), 0.42, 0.24), (s * (0.077 + k * 0.028), 0.42, 0.24), 0.081, "RF_Steel", 24, ch=0.001)
        p.tube([(s * 0.06, 0.40, 0.31), (s * 0.05, 0.25, 0.36), (0.12, 0.05, 0.34)], 0.008, "RF_Rubber", 8)
        p.tube([(s * 0.09, 0.40, 0.31), (s * 0.10, 0.22, 0.35), (0.15, 0.04, 0.33)], 0.006, "RF_Copper", 8)
    p.box((0.13, -0.02, 0.26), (0.17, 0.24, 0.09), "RF_Steel", 0.004)                              # controller with fins
    for k in range(9):
        p.box((0.13, -0.115 + k * 0.024, 0.318), (0.16, 0.005, 0.03), "RF_Steel", 0.0)
    p.sheet((0.13, -0.25, 0.245), (0.18, 0.12), (0, 80), "RF_Labels", atlas.label("pcb"))
    p.box((0.13, -0.25, 0.238), (0.19, 0.13, 0.006), "RF_Dark", 0.001)
    p.lathe([(0.17, 0.0), (0.175, 0.012), (0.175, 0.03), (0.165, 0.035), (0.13, 0.035), (0.13, 0.0)], "RF_Steel", 36, T(0, -0.06, 0.395))
    p.bolts([(0.152 * math.cos(k * math.pi / 6), -0.06 + 0.152 * math.sin(k * math.pi / 6), 0.43) for k in range(12)], (0, 0, 1), 0.007, "RF_Dark")


def turret(p, c):
    x, y, z = c
    with p.at(T(x, y, z)):
        p.lathe([(0.19, 0.0), (0.19, 0.03), (0.17, 0.04)], "RF_Dark", 32)
        p.prism([(-0.24, 0.05), (0.20, 0.05), (0.26, 0.13), (0.20, 0.27), (-0.08, 0.30), (-0.27, 0.16)], 0.30, "RF_Olive", _yz(), ch=0.010)
        for s in (-1, 1):
            panel(p, (s * 0.15, 0.02, 0.165), (0.24, 0.13), "x+" if s > 0 else "x-", "RF_Olive")
        p.box((0.21, -0.02, 0.17), (0.12, 0.26, 0.17), "RF_Olive", 0.008)                          # ammunition box
        p.box((0.21, -0.02, 0.262), (0.09, 0.05, 0.012), "RF_Dark", 0.002)
        p.box((-0.205, -0.08, 0.16), (0.10, 0.36, 0.12), "RF_Dark", 0.008)                          # the gun
        p.cyl((-0.205, -0.24, 0.165), (-0.205, -0.66, 0.165), 0.021, "RF_Dark", 16)
        for k in range(8):
            p.cyl((-0.205, -0.28 - k * 0.03, 0.165), (-0.205, -0.29 - k * 0.03, 0.165), 0.029, "RF_Dark", 16, ch=0.002)
        p.cyl((-0.205, -0.66, 0.165), (-0.205, -0.74, 0.165), 0.028, "RF_Dark", 16)
        p.box((0.02, 0.03, 0.300), (0.17, 0.15, 0.012), "RF_Olive", 0.004, rot=(-6, 0, 0))              # hatch, hinges, grab handle
        for x in (-0.03, 0.07):
            p.cyl((x - 0.018, 0.108, 0.305), (x + 0.018, 0.108, 0.305), 0.009, "RF_Dark", 10, ch=0.001)
        p.bolts([(x, -0.255 + 0.0, z) for x in (-0.11, -0.04, 0.04, 0.11) for z in (0.12,)] , (0, -1, 0.4), 0.007, "RF_Steel")
        p.bolts([(x * 0.12, 0.215, z) for x in (-1, 0, 1) for z in (0.09, 0.24)], (0, 1, 0), 0.007, "RF_Steel")
        for x in (0.165, 0.255):
            p.bolts([(x, -0.151, z) for z in (0.11, 0.23)], (0, -1, 0), 0.006, "RF_Steel")
        p.box((0.21, -0.155, 0.17), (0.05, 0.01, 0.05), "RF_Dark", 0.002)
        for q in (-0.1, 0.0):
            p.box((0.273, q, 0.17), (0.006, 0.06, 0.12), "RF_Olive", 0.002)
        p.box((0, 0.226, 0.16), (0.16, 0.02, 0.09), "RF_Dark", 0.003)
        slots(p, (0, 0.236, 0.16), 0.14, 0.08, 5, "y+", "RF_Galv")
        p.tube([(-0.12, 0.10, 0.29), (-0.12, 0.10, 0.325), (-0.12, -0.01, 0.325), (-0.12, -0.01, 0.30)], 0.006, "RF_Dark", 8, bend=0.015)
        p.cyl((0, 0.02, 0.29), (0, 0.02, 0.36), 0.045, "RF_Graphite", 20)                          # sight head
        p.box((0, 0.0, 0.42), (0.17, 0.15, 0.12), "RF_Olive", 0.014)
        p.cyl((-0.035, -0.074, 0.425), (-0.035, -0.088, 0.425), 0.034, "RF_Dark", 20)
        p.cyl((-0.035, -0.086, 0.425), (-0.035, -0.092, 0.425), 0.027, "RF_Lens", 20, ch=0.002)
        p.cyl((0.045, -0.074, 0.42), (0.045, -0.086, 0.42), 0.018, "RF_Dark", 16)
        p.tube([(0.1, 0.17, 0.27), (0.11, 0.19, 0.55), (0.12, 0.22, 0.82)], 0.005, "RF_Rubber", 6)


# ---------------------------------------------------------------- the robot arm
def arm(p, base, yaw, tag, q=(0, 20, 30, 0, 40, 0), tool="grip"):
    """Six-axis arm, 1.9 m reach: castings lofted to round joints, motors, a dress pack. q: rest pose in degrees.
    Parts <tag>_J1 .. _J6 each turn about their joint, one the child of the other."""
    x0, y0, z0 = base
    C, D = "RF_Cream", "RF_Graphite"
    with p.at(T(x0, y0, z0) @ R(0, 0, yaw)):
        p.box((0, 0, 0.015), (0.46, 0.46, 0.03), "RF_Dark", 0.004)
        p.bolts([(a, b, 0.03) for a in (-0.19, 0.19) for b in (-0.19, 0.19)], (0, 0, 1), 0.017, "RF_Steel")
        p.lathe([(0.19, 0.03), (0.20, 0.05), (0.175, 0.12), (0.165, 0.24), (0.175, 0.25), (0.175, 0.275)], D, 32)
        p.box((0, 0.19, 0.13), (0.17, 0.10, 0.16), D, 0.008)
        for k in range(3):
            p.cyl((-0.05 + k * 0.05, 0.24, 0.14), (-0.05 + k * 0.05, 0.275, 0.14), 0.016, "RF_Steel", 12)
        m = R(0, 0, q[0])
        with p.at(m):
            p.part(f"{tag}_J1", (0, 0, 0.275))
            p.lathe([(0.17, 0.275), (0.185, 0.285), (0.185, 0.36), (0.165, 0.385)], C, 32)
            for s in (-1, 1):                                    # the two cheeks of the shoulder
                p.prism([(-0.13, 0.35), (0.15, 0.35), (0.16, 0.46)] + [(0.05 + 0.115 * math.cos(RAD(a)), 0.56 + 0.115 * math.sin(RAD(a))) for a in range(-20, 201, 20)] + [(-0.12, 0.48)],
                        0.055, C, T(s * 0.125, 0, 0) @ _yz(), ch=0.008)
            p.cyl((0.155, -0.05 + 0.10, 0.56), (0.30, -0.05 + 0.10, 0.56), 0.075, D, 24, ch=0.010)      # J2 motor
            slots(p, (0.30, 0.05, 0.56), 0.08, 0.08, 5, "x+")
            p.cyl((-0.10, 0.10, 0.40), (-0.10, 0.10, 0.60), 0.05, D, 20, ch=0.006)
            j2 = (0, 0.05, 0.56)
            with p.at(T(*j2) @ R(q[1], 0, 0)):                    # upper arm leans to -Y as J2 grows
                p.part(f"{tag}_J2", (0, 0, 0), f"{tag}_J1")
                L2 = 0.78
                p.cyl((-0.095, 0, 0), (0.095, 0, 0), 0.105, C, 28, ch=0.008)
                rs = []
                for t in (0, .06, .2, .5, .8, .94, 1):
                    w = 0.150 - 0.035 * t
                    d = 0.095 - 0.022 * t + 0.02 * math.sin(math.pi * t)
                    rs.append([(w / 2 * a, d * b, 0.05 + (L2 - 0.10) * t) for a, b in ((-1, -.6), (-.7, -1), (.7, -1), (1, -.6), (1, .6), (.7, 1), (-.7, 1), (-1, .6))])
                p.rings(rs, C)
                panel(p, (0.068, 0, L2 * 0.5), (0.09, 0.42), "x+", D)
                panel(p, (-0.068, 0, L2 * 0.5), (0.09, 0.42), "x-", D)
                p.cyl((-0.085, 0, L2), (0.085, 0, L2), 0.088, C, 28, ch=0.008)
                p.cyl((0.085, 0, L2), (0.10, 0, L2), 0.066, D, 24)
                p.tube([(-0.105, 0.06, 0.02), (-0.125, 0.08, 0.25), (-0.12, 0.075, 0.55), (-0.125, 0.05, L2 + 0.02)], 0.017, "RF_Rubber", 10)
                for z in (0.22, 0.55):
                    p.box((-0.10, 0.075, z), (0.06, 0.045, 0.022), D, 0.003)
                with p.at(T(0, 0, L2) @ R(q[2], 0, 0)):
                    p.part(f"{tag}_J3", (0, 0, 0), f"{tag}_J2")
                    # Elbow casting; the forearm runs to -Y.
                    p.box((0, 0.045, 0.085), (0.165, 0.25, 0.19), C, 0.022)
                    p.cyl((-0.098, 0, 0), (0.098, 0, 0), 0.07, D, 24, ch=0.006)
                    p.cyl((0, 0.17, 0.09), (0, 0.29, 0.09), 0.058, D, 22, ch=0.010)
                    for a in (-0.045, 0.045):
                        p.cyl((a, 0.17, 0.15), (a, 0.235, 0.15), 0.030, D, 16, ch=0.005)
                    p.tube([(-0.125, 0.05, 0.02), (-0.15, 0.02, 0.10), (-0.10, -0.02, 0.21), (-0.04, -0.15, 0.20)], 0.017, "RF_Rubber", 10)
                    with p.at(T(0, -0.08, 0.09) @ R(0, q[3], 0)):
                        p.part(f"{tag}_J4", (0, 0, 0), f"{tag}_J3")
                        L4 = 0.62
                        rs = []
                        for t, r in ((0, .082), (.05, .086), (.18, .080), (.55, .062), (.82, .056), (.86, .060)):
                            rs.append([(r * math.cos(2 * math.pi * k / 24), -L4 * t, r * math.sin(2 * math.pi * k / 24)) for k in range(24)])
                        p.rings(rs, C)
                        panel(p, (0, -0.22, 0.066), (0.07, 0.20), "z+", D, screws=False)
                        for s in (-1, 1):
                            p.prism([(-L4 - 0.055, -0.045), (-L4 * 0.84, -0.052), (-L4 * 0.84, 0.052), (-L4 - 0.055, 0.045), (-L4 - 0.075, 0)][::-1], 0.022, C, T(s * 0.050, 0, 0) @ _yz(), ch=0.004)
                        p.tube([(-0.02, -0.02, 0.10), (-0.05, -0.25, 0.115), (-0.075, -0.45, 0.10), (-0.075, -L4 + 0.02, 0.07)], 0.014, "RF_Rubber", 10)
                        p.box((-0.045, -0.26, 0.10), (0.05, 0.03, 0.045), D, 0.003)
                        with p.at(T(0, -L4, 0) @ R(q[4], 0, 0)):
                            p.part(f"{tag}_J5", (0, 0, 0), f"{tag}_J4")
                            p.cyl((-0.038, 0, 0), (0.038, 0, 0), 0.050, D, 22, ch=0.005)
                            p.cyl((0, -0.03, 0), (0, -0.095, 0), 0.040, D, 22, ch=0.004)
                            with p.at(T(0, -0.095, 0) @ R(0, q[5], 0)):
                                p.part(f"{tag}_J6", (0, 0, 0), f"{tag}_J5")
                                p.cyl((0, 0, 0), (0, -0.018, 0), 0.044, "RF_Steel", 24)
                                p.cyl((0, -0.018, 0), (0, -0.055, 0), 0.052, "RF_Dark", 24)         # tool changer
                                if tool == "grip":
                                    p.box((0, -0.085, 0), (0.17, 0.06, 0.075), D, 0.008)
                                    p.box((0, -0.118, 0), (0.19, 0.012, 0.04), "RF_Steel", 0.002)
                                    for s in (-1, 1):
                                        p.box((s * 0.060, -0.145, 0), (0.030, 0.045, 0.050), "RF_Steel", 0.004)
                                        p.prism([(s * 0.050, -0.165), (s * 0.075, -0.165), (s * 0.060, -0.25), (s * 0.036, -0.25)], 0.034, "RF_Dark", R(-90, 0, 0), ch=0.003)
                                        p.box((s * 0.036, -0.226, 0), (0.007, 0.045, 0.036), "RF_Rubber", 0.002)
                                    p.cyl((0.065, -0.07, 0.045), (0.065, -0.115, 0.045), 0.016, "RF_Dark", 14)
                                else:                                                                    # welding torch
                                    p.box((0, -0.08, 0), (0.07, 0.05, 0.09), D, 0.006)
                                    p.tube([(0, -0.08, 0.0), (0, -0.20, 0.0), (0, -0.30, -0.08)], 0.018, "RF_Dark", 12, bend=0.06)
                                    p.cyl((0, -0.285, -0.067), (0, -0.335, -0.107), 0.021, "RF_Copper", 16, r2=0.013)
                                    p.cyl((0, -0.33, -0.103), (0, -0.348, -0.118), 0.004, "RF_Steel", 8, ch=0)
                                    p.tube([(0.02, -0.06, 0.05), (0.03, 0.02, 0.16), (-0.03, 0.16, 0.17)], 0.012, "RF_Rubber", 8)
                                    p.box((0.055, -0.11, 0.05), (0.05, 0.075, 0.045), "RF_Dark", 0.005)
    p.body()


@piece("RoboticsFacility", (5, 3), "bench")
def _(p):
    """The robot assembly cell: a low steel deck, a turntable holding a half-built chassis, a gripper arm and a welding
    arm, tool stand, controller cabinet, operator's desk at the front, mesh screen behind."""
    with p.structure():
        p.box((0, 0.10, 0.045), (4.84, 2.66, 0.09), "RF_Graphite", 0.010)
        for x in (-2.0, -1.0, 0, 1.0, 2.0):
            p.box((x, 0.10, 0.02), (0.06, 2.70, 0.04), "RF_Dark", 0.003)
    for i in range(5):                                              # chequer plates, screwed down
        for j in range(3):
            x, y = -1.93 + i * 0.965, -0.785 + j * 0.885
            if abs(x) < 0.9 and j == 1:
                continue
            p.box((x, y, 0.094), (0.950, 0.870, 0.008), "RF_Steel" if (i + j) % 4 else "RF_Dark", 0.002)
            for a in range(9):
                for b in range(8):
                    p.box((x - 0.42 + a * 0.105, y - 0.38 + b * 0.108, 0.0985), (0.036, 0.009, 0.0035), "RF_Steel" if (i + j) % 4 else "RF_Dark", 0, rot=(0, 0, 45 if (a + b) % 2 else -45))
    p.lathe([(0.93, 0.09), (0.93, 0.13), (0.90, 0.14)], "RF_Dark", 56, T(0, 0.10, 0))
    # turntable with T slots, fixture posts and the chassis
    p.part("Table", (0, 0.10, 0.14))
    p.lathe([(0.86, 0.14), (0.88, 0.15), (0.88, 0.20), (0.865, 0.215)], "RF_Steel", 56, T(0, 0.10, 0))
    for a in range(0, 180, 45):
        p.box((0, 0.10, 0.2155), (1.66, 0.022, 0.003), "RF_Dark", 0, rot=(0, 0, a))
    p.bolts([(0.82 * math.cos(k * math.pi / 8), 0.10 + 0.82 * math.sin(k * math.pi / 8), 0.215) for k in range(16)], (0, 0, 1), 0.012, "RF_Dark")
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * 0.20, 0.10 + sy * 0.40
            p.box((x, y, 0.225), (0.13, 0.13, 0.02), "RF_Dark", 0.003)
            p.cyl((x, y, 0.23), (x, y, 0.45), 0.032, "RF_Steel", 16)
            p.box((x, y, 0.462), (0.10, 0.12, 0.03), "RF_Dark", 0.004)
    with p.at(T(0, 0.10, 0.345)):
        chassis(p, 0)
    p.body()
    # arms on pedestals either side, facing the table (arm fronts are their -Y)
    for x in (-1.62, 1.62):
        p.box((x, 0.38, 0.23), (0.44, 0.44, 0.27), "RF_Graphite", 0.010)
        for s in (-1, 1):
            dress(p, (x, 0.38, 0.23), (0.44, 0.44, 0.27), "x+" if s > 0 else "x-", "RF_Graphite", 2, 1, 0.022, vent=(0,))
            dress(p, (x, 0.38, 0.23), (0.44, 0.44, 0.27), "y+" if s > 0 else "y-", "RF_Graphite", 1, 1, 0.022, label=("tag", 0) if s < 0 else None)
            p.box((x + s * 0.19, 0.38 + 0.19, 0.377), (0.07, 0.07, 0.024), "RF_Dark", 0.004)
        p.bolts([(x + a, 0.38 + b, 0.10) for a in (-0.25, 0.25) for b in (-0.15, 0.15)], (0, 0, 1), 0.016)
    arm(p, (-1.62, 0.38, 0.365), 90, "ArmL", (-12, 6, 26, 0, 52, 0), "grip")
    arm(p, (1.62, 0.38, 0.365), -90, "ArmR", (18, 14, 34, 0, 30, 0), "torch")
    drag_chain(p, [(-1.62, 0.70, 0.12), (-1.62, 1.05, 0.13), (-1.3, 1.22, 0.13), (-0.5, 1.25, 0.13)])
    drag_chain(p, [(1.62, 0.70, 0.12), (1.62, 1.05, 0.13), (1.5, 1.20, 0.13), (1.2, 1.25, 0.13)])
    # controller cabinet at the back right
    p.box((1.95, 1.17, 0.80), (0.72, 0.42, 1.40), "RF_Cream", 0.010)
    p.box((1.95, 1.17, 1.515), (0.78, 0.48, 0.03), "RF_Graphite", 0.005)
    panel(p, (1.77, 0.96, 0.82), (0.35, 1.30), "y-", "RF_Cream")
    panel(p, (2.13, 0.96, 0.82), (0.35, 1.30), "y-", "RF_Cream")
    slots(p, (1.77, 0.953, 0.36), 0.24, 0.26, 9)
    slots(p, (2.13, 0.953, 0.36), 0.24, 0.26, 9)
    dress(p, (1.95, 1.17, 0.80), (0.72, 0.42, 1.40), "x-", "RF_Cream", 1, 2, 0.03, vent=(1,), label=("plate2", 0), gland=4)
    dress(p, (1.95, 1.17, 0.80), (0.72, 0.42, 1.40), "x+", "RF_Cream", 1, 2, 0.03, vent=(0, 1))
    dress(p, (1.95, 1.17, 0.80), (0.72, 0.42, 1.40), "y+", "RF_Cream", 2, 2, 0.03, vent=(2, 3))
    p.box((1.95, 1.17, 1.545), (0.40, 0.26, 0.035), "RF_Galv", 0.006)                                       # roof fan and lifting eyes
    p.cyl((1.95, 1.17, 1.56), (1.95, 1.17, 1.575), 0.10, "RF_Dark", 28, ch=0.003)
    for x in (1.64, 2.26):
        for y in (0.99, 1.35):
            p.tube([(x - 0.018, y, 1.53), (x - 0.018, y, 1.565), (x + 0.018, y, 1.565), (x + 0.018, y, 1.53)], 0.006, "RF_Steel", 8, bend=0.016)
    for x in (1.915, 1.985):
        p.box((x, 0.945, 0.92), (0.018, 0.02, 0.15), "RF_Steel", 0.003)
    p.sheet((1.77, 0.9525, 1.32), (0.18, 0.09), (0, 0), "RF_Labels", atlas.label("plate"))
    for k in range(3):
        p.cyl((2.06 + k * 0.07, 0.954, 1.32), (2.06 + k * 0.07, 0.944, 1.32), 0.014, ("RF_LedGreen", "RF_Light", "RF_Graphite")[k], 12, ch=0.002)
    # tool stand at the back left: three spare hands in cradles
    with p.structure():
        for x in (-2.2, -1.2):
            p.box((x, 1.22, 0.62), (0.05, 0.05, 1.04), "RF_Graphite", 0.004)
            p.box((x, 1.12, 0.105), (0.08, 0.34, 0.012), "RF_Graphite", 0.002)
        p.box((-1.7, 1.22, 1.12), (1.05, 0.05, 0.05), "RF_Graphite", 0.004)
    for k, x in enumerate((-2.02, -1.70, -1.38)):
        p.box((x, 1.12, 1.10), (0.16, 0.16, 0.014), "RF_Steel", 0.003)
        p.cyl((x, 1.10, 1.107), (x, 1.10, 1.16), 0.05, "RF_Dark", 22)
        p.cyl((x, 1.10, 1.00), (x, 1.10, 1.10), 0.040, "RF_Graphite", 20)
        if k == 0:
            for a in range(3):
                t = a * 2.094
                p.tube([(x + 0.035 * math.cos(t), 1.10 + 0.035 * math.sin(t), 1.0), (x + 0.07 * math.cos(t), 1.10 + 0.07 * math.sin(t), 0.93), (x + 0.04 * math.cos(t), 1.10 + 0.04 * math.sin(t), 0.85)], 0.012, "RF_Steel", 8, bend=0.02)
        elif k == 1:
            p.cyl((x, 1.10, 0.84), (x, 1.10, 1.0), 0.028, "RF_Steel", 18)
            p.cyl((x, 1.10, 0.72), (x, 1.10, 0.84), 0.008, "RF_Dark", 10, r2=0.012)
        else:
            p.box((x, 1.10, 0.96), (0.20, 0.10, 0.07), "RF_Graphite", 0.006)
            for a in (-0.07, 0.07):
                p.lathe([(0.012, 0.0), (0.018, -0.02), (0.034, -0.05), (0.036, -0.055)][::-1], "RF_Rubber", 16, T(x + a, 1.10, 0.925))
    # mesh screen behind, 2.1 m
    screen(p, (-2.40, 1.37, 0.09), (2.40, 1.37, 0.09), 2.0, 4)
    # operator's desk: sloped console on a post, stop button, tablet arm, a light bar (white: working)
    with p.structure():
        p.box((1.05, -1.12, 0.012), (0.36, 0.30, 0.024), "RF_Graphite", 0.004)
        p.box((1.05, -1.10, 0.50), (0.15, 0.11, 0.96), "RF_Graphite", 0.006)
    for q in ("y-", "y+"):
        dress(p, (1.05, -1.10, 0.52), (0.15, 0.11, 0.86), q, "RF_Graphite", 1, 2, 0.014, vent=(0,), label=("tag", 1) if q == "y-" else None)
    baseplate(p, 1.05, -1.12, 0.024, 0.34, 0.28)
    p.tube([(1.14, -1.08, 0.94), (1.17, -1.08, 0.80), (1.165, -1.08, 0.30), (1.18, -1.04, 0.06), (1.18, -0.98, 0.035)], 0.010, "RF_Rubber", 8, bend=0.04)
    p.tube([(1.14, -1.11, 0.94), (1.158, -1.11, 0.78), (1.158, -1.11, 0.30), (1.16, -1.04, 0.05), (1.14, -0.98, 0.035)], 0.007, "RF_Dark", 8, bend=0.04)
    for z in (0.32, 0.55, 0.78):
        p.box((1.150, -1.095, z), (0.036, 0.05, 0.014), "RF_Galv", 0.002)
    p.box((1.05, -1.16, 1.03), (0.62, 0.36, 0.07), "RF_Cream", 0.010, rot=(18, 0, 0))
    p.box((1.05, -1.04, 1.32), (0.56, 0.05, 0.38), "RF_Graphite", 0.010, rot=(-10, 0, 0))
    p.sheet((1.05, -1.0705, 1.318), (0.51, 0.33), (0, 10), "RF_Screens", atlas.screen("arm"))
    p.box((0.90, -1.18, 1.073), (0.22, 0.13, 0.012), "RF_Dark", 0.003, rot=(18, 0, 0))
    for k in range(5):
        p.cyl((1.08 + (k % 3) * 0.055, -1.215 + (k // 3) * 0.07, 1.052 + (k // 3) * 0.023), (1.08 + (k % 3) * 0.055, -1.219 + (k // 3) * 0.07, 1.068 + (k // 3) * 0.023), 0.014, "RF_Dark" if k % 2 else "RF_Steel", 14, ch=0.003)
    p.cyl((1.28, -1.16, 1.06), (1.28, -1.17, 1.085), 0.018, "RF_Dark", 14)
    p.lathe([(0.018, 0), (0.032, 0.004), (0.032, 0.018), (0.022, 0.026)], "RF_StopRed", 18, T(1.28, -1.17, 1.083) @ R(18, 0, 0))
    for x in (-2.32, 2.32):                                         # light bars on two posts say when the arms move
        p.box((x, -1.12, 0.62), (0.06, 0.06, 1.06), "RF_Graphite", 0.005)
        baseplate(p, x, -1.12, 0.092, 0.15, 0.15)
        for q in ("y-", "y+"):
            dress(p, (x, -1.12, 0.62), (0.06, 0.06, 0.98), q, "RF_Graphite", 1, 3, 0.008)
        p.box((x, -1.155, 0.98), (0.045, 0.022, 0.09), "RF_Dark", 0.004)                                 # light-curtain eyes
        p.cyl((x, -1.164, 1.0), (x, -1.168, 1.0), 0.012, "RF_Lens", 14, ch=0)
        p.lathe([(0.030, 1.145), (0.034, 1.15), (0.034, 1.165), (0.028, 1.172)], "RF_Galv", 20, T(x, -1.12, 0))
        p.cyl((x, -1.12, 1.15), (x, -1.12, 1.30), 0.024, "RF_Light", 16)
        p.cyl((x, -1.12, 1.30), (x, -1.12, 1.325), 0.027, "RF_Graphite", 16)
    p.anims = {"Work": arm_clip()}
    p.solids = []
    p.hull(box8(0, 0.10, 0, 4.84, 2.66, 0.10))
    p.hull(box8(0, 0.10, 0.1, 1.76, 1.76, 1.0))
    for x in (-1.62, 1.62):
        p.hull(box8(x, 0.38, 0.1, 0.62, 0.70, 1.75))
    p.hull(box8(1.95, 1.17, 0.1, 0.78, 0.48, 1.43))
    p.hull(box8(-1.70, 1.15, 0.1, 1.05, 0.30, 1.08))
    p.hull(box8(0, 1.37, 0.09, 4.84, 0.06, 2.05))
    p.hull(box8(1.05, -1.12, 0, 0.62, 0.36, 1.5))
    for x in (-2.32, 2.32):
        p.hull(box8(x, -1.12, 0, 0.06, 0.06, 1.33))


def box8(x, y, z, sx, sy, sz):
    return [(x + a * sx / 2, y + b * sy / 2, z + c * sz) for c in (0, 1) for b in (-1, 1) for a in (-1, 1)]


def arm_clip():
    """12 s loop: (time, {part: degrees about its own joint axis, away from rest}). J1, J4 and J6 turn, J2/J3/J5 nod."""
    return {
        "Table": [(0, 0), (4.6, 0), (6.2, 90), (10.4, 90), (12, 0)],
        "ArmL_J1": [(0, 0), (1.2, 0), (2.6, 78), (3.4, 78), (4.6, 0), (6.4, 0), (7.4, -14), (9.2, 10), (12, 0)],
        "ArmL_J2": [(0, 0), (1.0, 10), (1.6, -8), (2.6, 14), (3.0, 22), (3.4, 8), (4.6, 0), (7.4, 9), (8.3, 4), (9.2, 10), (10.4, -6), (12, 0)],
        "ArmL_J3": [(0, 0), (1.0, 6), (1.6, -14), (2.6, 4), (3.0, 10), (3.4, -10), (4.6, -6), (7.4, 8), (8.3, 2), (9.2, 8), (10.4, -10), (12, 0)],
        "ArmL_J5": [(0, 0), (1.0, -14), (2.6, -12), (3.0, -30), (4.6, 6), (7.4, -14), (9.2, -16), (12, 0)],
        "ArmL_J6": [(0, 0), (1.2, 0), (2.4, 90), (3.4, 90), (4.6, 0), (12, 0)],
        "ArmR_J1": [(0, 0), (1.0, -10), (3.8, 14), (4.6, -30), (6.2, -30), (7.0, -12), (9.8, 12), (10.6, -26), (12, 0)],
        "ArmR_J2": [(0, 0), (1.0, 7), (3.8, 7), (4.6, -14), (6.2, -14), (7.0, 8), (9.8, 6), (10.6, -12), (12, 0)],
        "ArmR_J3": [(0, 0), (1.0, 6), (3.8, 6), (4.6, -12), (6.2, -12), (7.0, 5), (9.8, 7), (10.6, -10), (12, 0)],
        "ArmR_J5": [(0, 0), (1.0, -10), (3.8, -10), (4.6, 12), (6.2, 12), (7.0, -12), (9.8, -10), (12, 0)],
    }


AXES = {"Table": (0, 0, 1), "J1": (0, 0, 1), "J2": (1, 0, 0), "J3": (1, 0, 0), "J4": (0, 1, 0), "J5": (1, 0, 0), "J6": (0, 1, 0)}


def screen(p, a, b, h, bays):
    """Welded mesh screen between a and b in a sage frame."""
    a, b = Vector(a), Vector(b)
    d = b - a
    L = d.length
    yaw = math.degrees(math.atan2(d.y, d.x))
    with p.at(T(*a) @ R(0, 0, yaw)):
        w = L / bays
        with p.structure():
            for i in range(bays + 1):
                p.box((i * w, 0, h / 2), (0.05, 0.05, h), "RF_Sage", 0.004)
                p.box((i * w, 0, 0.006), (0.13, 0.12, 0.012), "RF_Sage", 0.002)
            for i in range(bays):
                for z in (0.14, h - 0.02):
                    p.box(((i + 0.5) * w, 0, z), (w - 0.05, 0.03, 0.03), "RF_Sage", 0.003)
        for i in range(bays):
            n = int((w - 0.05) / 0.045)
            for k in range(1, n):
                p.box((i * w + 0.025 + (w - 0.05) * k / n, 0, h / 2 + 0.06), (0.0035, 0.0035, h - 0.16), "RF_Dark", 0)
            m = int((h - 0.16) / 0.045)
            for k in range(1, m):
                p.box(((i + 0.5) * w, 0.003, 0.14 + (h - 0.16) * k / m), (w - 0.05, 0.0035, 0.0035), "RF_Dark", 0)


# ---------------------------------------------------------------- test stand, racks, machines
@piece("RF_P_TestStand", (3, 3), "prop")
def _(p):
    """Drone test cage: mesh on all sides, a thrust post with a gimbal holding a drone with its props turning."""
    with p.structure():
        p.box((0, 0, 0.03), (2.84, 2.84, 0.06), "RF_Graphite", 0.008)
    p.box((0, 0, 0.066), (2.66, 2.66, 0.014), "RF_Rubber", 0.004)
    h = 2.3
    c = 1.38
    screen(p, (-c, c, 0.06), (c, c, 0.06), h, 3)
    screen(p, (-c, -c, 0.06), (-c, c, 0.06), h, 3)
    screen(p, (c, c, 0.06), (c, -c, 0.06), h, 3)
    screen(p, (-c, -c, 0.06), (-0.46, -c, 0.06), h, 1)
    screen(p, (0.46, -c, 0.06), (c, -c, 0.06), h, 1)
    with p.at(T(-0.44, -c, 0) @ R(0, 0, -62)):                      # the gate stands open
        screen(p, (0, 0, 0.06), (0.86, 0, 0.06), h - 0.04, 1)
        p.box((0.80, -0.03, 1.10), (0.07, 0.03, 0.14), "RF_Dark", 0.004)
    with p.structure():
        for x in (-c, 0, c):
            p.box((x, 0, h + 0.05), (0.05, 2 * c, 0.05), "RF_Sage", 0.004)
        for y in (-c, 0, c):
            p.box((0, y, h + 0.05), (2 * c, 0.05, 0.05), "RF_Sage", 0.004)
    for k in range(-6, 7):
        p.box((k * 0.2, 0, h + 0.03), (0.004, 2 * c, 0.004), "RF_Dark", 0)
        p.box((0, k * 0.2, h + 0.034), (2 * c, 0.004, 0.004), "RF_Dark", 0)
    # post, load cell, gimbal
    p.lathe([(0.26, 0.07), (0.26, 0.09), (0.12, 0.11), (0.075, 0.16), (0.065, 0.55), (0.065, 0.95), (0.08, 0.96), (0.08, 1.02)], "RF_Graphite", 28)
    p.bolts([(0.22 * math.cos(k * math.pi / 3), 0.22 * math.sin(k * math.pi / 3), 0.09) for k in range(6)], (0, 0, 1), 0.014)
    p.cyl((0, 0, 1.02), (0, 0, 1.08), 0.05, "RF_Steel", 22)
    p.box((0, 0, 1.115), (0.12, 0.10, 0.07), "RF_Steel", 0.006)
    p.tube([(0.06, 0.02, 0.98), (0.14, 0.05, 0.7), (0.10, 0.10, 0.3), (0.4, 0.5, 0.085), (1.2, 1.2, 0.085)], 0.010, "RF_Rubber", 8)
    p.part("Drone", (0, 0, 1.15))
    with p.at(T(0, 0, 1.10)):
        quad(p, span=1.0, gun=False)
        p.box((0, 0, 0.12), (0.10, 0.10, 0.12), "RF_Steel", 0.006)
    p.body()
    # props as their own turning parts
    s = 1.0 / 0.62
    for k, (sx, sy) in enumerate(((1, -1), (1, 1), (-1, 1), (-1, -1))):
        q = (sx * 0.22 * s, sy * 0.22 * s, 1.10 + 0.222 * s)
        p.part(f"Prop{k + 1}", q, "Drone")
        propeller(p, q, 0.150 * s, 20 + 50 * k, "RF_Graphite", 2)
    p.body()
    # read-out on the front corner post
    p.box((1.02, -c - 0.05, 1.42), (0.42, 0.05, 0.30), "RF_Graphite", 0.008)
    p.sheet((1.02, -c - 0.0765, 1.42), (0.385, 0.255), (0, 0), "RF_Screens", atlas.screen("scope"))
    p.box((1.02, -c - 0.045, 1.16), (0.30, 0.04, 0.10), "RF_Cream", 0.005)
    for k in range(4):
        p.cyl((0.92 + k * 0.065, -c - 0.065, 1.16), (0.92 + k * 0.065, -c - 0.078, 1.16), 0.013, ("RF_LedGreen", "RF_Steel", "RF_Steel", "RF_StopRed")[k], 12, ch=0.002)
    p.light((0, 0, 2.2), 20, 0.4)
    p.anims = {"Run": {**{f"Prop{k + 1}": [(0, 0), (0.5, 360 * (2 if k % 2 else -2))] for k in range(4)},
                       }}
    p.hull(box8(0, 0, 0, 2.84, 2.84, 0.08))
    for x in (-c, c):
        p.hull(box8(x, 0, 0.06, 0.06, 2.84, 2.36))
    p.hull(box8(0, c, 0.06, 2.84, 0.06, 2.36))
    p.hull(box8(-0.92, -c, 0.06, 0.96, 0.06, 2.36))
    p.hull(box8(0.92, -c, 0.06, 0.96, 0.10, 2.36))
    p.hull(box8(0, 0, 0.06, 0.95, 0.95, 1.5))


def rack_frame(p, w, d, h, levels, mat="RF_Sage", shelf="RF_Galv", bottom=True):
    """Bolted uprights with holes read as dots, beams and shelf plates. levels: shelf heights."""
    with p.structure():
        for x in (-w / 2 + 0.03, w / 2 - 0.03):
            for y in (-d / 2 + 0.03, d / 2 - 0.03):
                p.box((x, y, h / 2), (0.055, 0.045, h), mat, 0.004)
                p.box((x, y, 0.004), (0.10, 0.09, 0.008), "RF_Dark", 0.001)
                for k in range(int(h / 0.10)):
                    p.box((x, math.copysign(abs(y) + 0.0232, y), 0.08 + k * 0.10), (0.012, 0.001, 0.026), "RF_Dark", 0)
            n = max(2, int(h / 0.7))
            for k in range(n):
                z0, z1 = h * (k + .08) / n, h * (k + .92) / n
                s = 1 if k % 2 else -1
                p.tube([(x, -s * (d / 2 - 0.05), z0), (x, s * (d / 2 - 0.05), z1)], 0.011, mat, 6, bend=0)
        for z in levels:
            for y in (-d / 2 + 0.02, d / 2 - 0.02):
                p.box((0, y, z - 0.045), (w - 0.10, 0.032, 0.085), mat, 0.004)
            p.box((0, 0, z), (w - 0.08, d - 0.05, 0.010), shelf, 0.002)


def tote(p, c, s, mat="RF_Plastic", fill=None):
    """Stacking bin with a rim, ribs and something in it."""
    x, y, z = c
    w, d, h = s
    t = 0.006
    for sx in (-1, 1):
        p.box((x + sx * (w / 2 - t / 2), y, z + h / 2), (t, d, h), mat, 0.002)
        p.box((x, y + sx * (d / 2 - t / 2), z + h / 2), (w, t, h), mat, 0.002)
        p.box((x + sx * (w / 2 + 0.004), y, z + h - 0.014), (0.010, d + 0.016, 0.022), mat, 0.003)
        p.box((x, y + sx * (d / 2 + 0.004), z + h - 0.014), (w + 0.016, 0.010, 0.022), mat, 0.003)
        for k in (-0.3, 0, 0.3):
            p.box((x + k * w, y + sx * (d / 2 + 0.002), z + h * 0.42), (0.010, 0.008, h * 0.7), mat, 0.002)
    p.box((x, y, z + 0.004), (w, d, 0.008), mat, 0.001)
    p.sheet((x, y - d / 2 - 0.0066, z + h * 0.45), (min(0.12, w * 0.4), min(0.06, h * 0.4)), (0, 0), "RF_Labels", atlas.label("bin"))
    r = p.rng
    zf = z + h * 0.55
    if fill == "motors":
        n = max(1, int((w - 0.03) / 0.075))
        m = max(1, int((d - 0.03) / 0.075))
        for i in range(n):
            for j in range(m):
                motor(p, (x - w / 2 + 0.05 + i * (w - 0.1) / max(1, n - 1), y - d / 2 + 0.05 + j * (d - 0.1) / max(1, m - 1), zf), 0.030, 0.045)
        p.box((x, y, zf - 0.004), (w - 0.014, d - 0.014, 0.008), "RF_Rubber", 0)
    elif fill == "bolts":
        p.box((x, y, zf - 0.02), (w - 0.014, d - 0.014, 0.01), "RF_Dark", 0)
        for _ in range(46):
            a, b = x + r.uniform(-.42, .42) * w, y + r.uniform(-.42, .42) * d
            v = Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-.3, .3))).normalized() * 0.022
            q = Vector((a, b, zf + r.uniform(-0.016, 0.004)))
            p.cyl(q - v, q + v, 0.005, "RF_Steel", 6, ch=0)
            p.cyl(q + v, q + v * 1.4, 0.010, "RF_Steel", 6, ch=0)
    elif fill == "boards":
        for k in range(int(d / 0.03) - 1):
            yy = y - d / 2 + 0.03 + k * 0.03
            p.box((x, yy, z + h * 0.62), (w - 0.05, 0.003, h * 0.95), "RF_Sage", 0)
            p.sheet((x, yy - 0.0018, z + h * 0.62), (w - 0.05, h * 0.95), (0, 0), "RF_Labels", atlas.label("pcb"))
    elif fill == "props":
        for k in range(5):
            propeller(p, (x + r.uniform(-.02, .02), y, zf + k * 0.012), min(w, d) * 0.46, r.uniform(0, 180), "RF_Dark")
    elif fill == "cable":
        for k in range(4):
            rr = min(w, d) * (0.40 - 0.05 * k)
            p.tube([(x + rr * math.cos(t * 0.6283), y + rr * math.sin(t * 0.6283), zf + 0.012 * k + 0.004 * math.sin(t * 2)) for t in range(11)], 0.009, "RF_Rubber", 8)


@piece("RF_P_DroneRack", (3, 1), "prop")
def _(p):
    """Charging rack: three tiers of three docks, seven of them holding finished quads."""
    w, d, h = 2.94, 0.90, 2.45
    rack_frame(p, w, d, h, (0.22, 0.95, 1.68), shelf="RF_Graphite")
    with p.structure():
        p.box((0, 0.42, 1.35), (w - 0.12, 0.012, 2.1), "RF_Graphite", 0.002)
        p.box((0, 0, h - 0.02), (w - 0.10, d - 0.06, 0.03), "RF_Sage", 0.004)
    for i in range(7):                                                    # the back is pressed sheets on ribs, riveted, with holes
        x = -1.35 + i * 0.45
        p.box((x, 0.409, 1.35), (0.045, 0.014, 2.08), "RF_Galv", 0.003)
        p.bolts([(x, 0.402, 0.42 + b * 0.155) for b in range(13)], (0, -1, 0), 0.006, "RF_Steel")
    for z0 in (0.50, 1.23, 1.96):
        for i in range(6):
            x = -1.125 + i * 0.45
            p.box((x, 0.411, z0 + 0.16), (0.36, 0.006, 0.20), "RF_Dark", 0.001)
            slots(p, (x, 0.408, z0 + 0.16), 0.34, 0.19, 7, "y-", "RF_Graphite")
    for k, z in enumerate((0.225, 0.955, 1.685)):                          # cable tray under the lamp, a lead down to every charger
        p.box((0, 0.385, z + 0.50), (w - 0.14, 0.05, 0.006), "RF_Galv", 0.001)
        p.box((0, 0.362, z + 0.512), (w - 0.14, 0.004, 0.03), "RF_Galv", 0.001)
        for q in range(3):
            p.tube([(-1.38, 0.374 + q * 0.010, z + 0.510), (-0.4, 0.376 + q * 0.010, z + 0.512), (1.38, 0.374 + q * 0.010, z + 0.510)], 0.0055, ("RF_Rubber", "RF_Dark", "RF_Copper")[q], 6, bend=0.05)
        for i in range(3):
            x = -0.94 + i * 0.94
            for q in (-0.05, 0.02, 0.10):
                p.tube([(x + q, 0.37, z + 0.51), (x + q * 1.3, 0.345, z + 0.40), (x + q, 0.345, z + 0.27)], 0.006, "RF_Rubber" if q else "RF_Copper", 6, bend=0.03)
            for b in (-0.12, 0.12):
                p.bolts([(x + b, 0.275, z + 0.085), (x + b, 0.275, z + 0.235)], (0, -1, 0), 0.006, "RF_Steel")
    full = {(0, 0), (0, 1), (0, 2), (1, 0), (1, 2), (2, 1), (2, 2)}
    for k, z in enumerate((0.225, 0.955, 1.685)):
        p.box((0, 0.30, z + 0.64), (w - 0.14, 0.05, 0.02), "RF_Cream", 0.003)
        p.box((0, 0.30, z + 0.627), (w - 0.18, 0.03, 0.008), "RF_Light", 0.002)
        p.light((0, 0.2, z + 0.60), 7, 1.8)
        for i in range(3):
            x = -0.94 + i * 0.94
            p.box((x, -0.02, z + 0.012), (0.52, 0.52, 0.018), "RF_Dark", 0.006)
            for s in (-1, 1):
                p.box((x + s * 0.13, -0.02, z + 0.034), (0.045, 0.42, 0.030), "RF_Rubber", 0.006)
            p.box((x, 0.34, z + 0.16), (0.30, 0.13, 0.22), "RF_Cream", 0.008)                          # charger behind each dock
            p.box((x + 0.05, 0.272, z + 0.18), (0.13, 0.008, 0.07), "RF_Dark", 0.002)
            p.sheet((x + 0.05, 0.2675, z + 0.18), (0.11, 0.055), (0, 0), "RF_Screens", atlas.screen("mini"))
            on = (k, i) in full
            p.cyl((x - 0.09, 0.275, z + 0.18), (x - 0.09, 0.266, z + 0.18), 0.010, "RF_LedGreen" if on else "RF_Graphite", 12, ch=0.002)
            p.sheet((x, -d / 2 - 0.0005 + 0.0035, z - 0.045), (0.15, 0.065), (0, 0), "RF_Labels", atlas.label("tag"))
            if on:
                p.tube([(x + 0.10, 0.27, z + 0.10), (x + 0.12, 0.20, z + 0.05), (x + 0.03, 0.17, z + 0.15), (x + 0.0, 0.14, z + 0.20)], 0.007, "RF_Rubber", 8)
                with p.at(T(x, -0.02, z + 0.049) @ R(0, 0, p.rng.uniform(-4, 4))):
                    quad(p, span=0.74, body=("RF_Cream", "RF_Olive", "RF_Graphite")[(k + i) % 3], gun=(k + i) % 2 == 0)
    p.hull(box8(0, 0, 0, w, d, h))


def shell_box(p, c, s, mat, trim=None):
    p.box(c, s, mat, 0.012)
    if trim:
        p.box((c[0], c[1], c[2] - s[2] / 2 + 0.05), (s[0] + 0.008, s[1] + 0.008, 0.10), trim, 0.004)


@piece("RF_P_Mill", (3, 2), "prop")
def _(p):
    """Enclosed milling centre: big window with the spindle cutting behind it, tool drum, control arm, chip conveyor."""
    B, D = "RF_Cream", "RF_Graphite"
    feet(p, (-1.25, -0.45, 0.45, 1.15), (-0.6, 0.7), 0.10, 0.05)
    with p.structure():
        p.box((-0.10, 0.05, 0.14), (2.60, 1.60, 0.10), D, 0.010)
    p.box((-0.10, 0.05, 0.47), (2.58, 1.58, 0.56), B, 0.014)
    p.box((-0.10, 0.80, 1.40), (2.58, 0.08, 1.32), B, 0.010)
    for x in (-1.35, 1.15):
        p.box((x, 0.05, 1.40), (0.08, 1.58, 1.32), B, 0.010)
    p.box((-0.10, 0.05, 2.08), (2.58, 1.58, 0.10), B, 0.014)
    # sheet-metal work: every side is covers, doors and vents
    for q, side in (("x+", 1), ("x-", -1)):
        dress(p, (-0.10, 0.05, 0.47), (2.58, 1.58, 0.56), q, B, 3, 1, 0.035, vent=(1,), door=(0, 2))
        dress(p, (-0.10, 0.05, 1.40), (2.58, 1.58, 1.32), q, B, 2, 2, 0.04, vent=(2,), door=(1,), label=("plate", 0))
    dress(p, (-0.10, 0.05, 0.47), (2.58, 1.58, 0.56), "y-", B, 5, 1, 0.035, vent=(4,), door=(1, 2), label=("plate", 0))
    dress(p, (-0.10, 0.05, 0.47), (2.58, 1.58, 0.56), "y+", B, 4, 1, 0.035, vent=(0, 3), gland=5)
    dress(p, (-0.10, 0.05, 1.40), (2.58, 1.58, 1.32), "y+", B, 4, 2, 0.04, vent=(5, 6), door=(1, 2))
    for x in (-1.2, -0.35, 0.35, 1.0):
        p.tube([(x - 0.03, 0.62, 2.13), (x - 0.03, 0.62, 2.18), (x + 0.03, 0.62, 2.18), (x + 0.03, 0.62, 2.13)], 0.009, "RF_Steel", 8, bend=0.02)
    # front: fixed panels, window frame with two sliding doors
    p.box((-1.12, -0.70, 1.40), (0.40, 0.06, 1.32), B, 0.010)
    p.box((0.96, -0.70, 1.40), (0.32, 0.06, 1.32), B, 0.010)
    p.box((-0.06, -0.70, 1.97), (1.74, 0.06, 0.16), D, 0.006)
    p.box((-0.06, -0.72, 0.79), (1.78, 0.09, 0.05), "RF_Steel", 0.006)
    for x, y in ((-0.49, -0.695), (0.375, -0.725)):
        for dx in (-0.40, 0.40):
            p.box((x + dx, y, 1.355), (0.075, 0.03, 1.07), D, 0.006)
        for z in (0.86, 1.85):
            p.box((x, y, z), (0.80, 0.03, 0.09), D, 0.006)
        p.box((x, y, 1.355), (0.74, 0.008, 0.92), "RF_Glass", 0)
        p.tube([(x + (0.36 if x < 0 else -0.36), y - 0.015, 1.18), (x + (0.36 if x < 0 else -0.36), y - 0.06, 1.18), (x + (0.36 if x < 0 else -0.36), y - 0.06, 1.55), (x + (0.36 if x < 0 else -0.36), y - 0.015, 1.55)], 0.011, "RF_Steel", 10, bend=0.02)
    p.box((-0.06, -0.62, 1.955), (1.5, 0.03, 0.03), "RF_Light", 0.004)
    p.light((-0.06, -0.45, 1.90), 14, 1.2)
    # inside: bed, vice with a housing being cut, column, tool drum
    p.box((-0.10, 0.05, 0.78), (1.90, 0.62, 0.09), "RF_Steel", 0.006)
    for k in range(4):
        p.box((-0.10, -0.15 + k * 0.13, 0.826), (1.88, 0.022, 0.004), "RF_Dark", 0)
    p.box((-0.10, 0.02, 0.88), (0.44, 0.24, 0.10), "RF_Dark", 0.008)
    p.box((-0.10, 0.02, 0.965), (0.30, 0.20, 0.085), "RF_Steel", 0.006)
    p.cyl((-0.17, 0.02, 1.005), (-0.17, 0.02, 1.013), 0.055, "RF_Dark", 20, ch=0)
    p.box((-0.10, 0.62, 1.40), (0.60, 0.30, 1.30), D, 0.012)
    p.cyl((0.62, 0.42, 1.62), (0.62, 0.66, 1.62), 0.27, D, 36, ch=0.012)
    for k in range(12):
        a = k * math.pi / 6
        p.cyl((0.62 + 0.215 * math.cos(a), 0.42, 1.62 + 0.215 * math.sin(a)), (0.62 + 0.215 * math.cos(a), 0.33, 1.62 + 0.215 * math.sin(a)), 0.026, "RF_Steel", 12, r2=0.012)
    p.part("Head", (-0.10, 0.20, 1.45))
    p.box((-0.10, 0.28, 1.52), (0.32, 0.42, 0.50), B, 0.016)
    p.cyl((-0.10, 0.06, 1.16), (-0.10, 0.06, 1.34), 0.085, "RF_Steel", 28, ch=0.008)
    p.cyl((-0.10, 0.06, 1.10), (-0.10, 0.06, 1.17), 0.045, "RF_Dark", 20)
    p.tube([(0.0, 0.05, 1.32), (0.03, 0.02, 1.22), (-0.03, 0.03, 1.08)], 0.006, "RF_Copper", 6)
    p.tube([(-0.2, 0.05, 1.32), (-0.23, 0.02, 1.22), (-0.16, 0.03, 1.08)], 0.006, "RF_Copper", 6)
    p.part("Spindle", (-0.10, 0.06, 1.05), "Head")
    p.cyl((-0.10, 0.06, 1.012), (-0.10, 0.06, 1.10), 0.014, "RF_Steel", 12)
    for k in range(4):
        p.box((-0.10 + 0.012 * math.cos(k * 1.571), 0.06 + 0.012 * math.sin(k * 1.571), 1.035), (0.008, 0.008, 0.05), "RF_Dark", 0.001, rot=(0, 0, 45 + 90 * k))
    p.body()
    # control panel on its arm at the right
    p.tube([(1.0, -0.72, 2.02), (1.18, -0.86, 2.02), (1.18, -0.86, 1.80)], 0.028, D, 12, bend=0.05)
    p.box((1.18, -0.86, 1.52), (0.50, 0.12, 0.60), B, 0.012, rot=(-6, 0, -14))
    with p.at(T(1.18, -0.86, 1.52) @ R(0, 0, -14) @ R(-6, 0, 0)):
        p.sheet((0, -0.062, 0.10), (0.42, 0.30), (0, 0), "RF_Screens", atlas.screen("cnc"))
        for i in range(8):
            for j in range(3):
                p.box((-0.17 + i * 0.043, -0.062, -0.11 - j * 0.042), (0.031, 0.010, 0.029), "RF_Plastic" if (i + j) % 5 else "RF_Steel", 0.003)
        p.cyl((0.20, -0.06, -0.20), (0.20, -0.085, -0.20), 0.022, "RF_StopRed", 16)
    # services: coolant tank, chip conveyor on the left, cabinet back, name plate
    panel(p, (-0.75, -0.74, 0.46), (1.10, 0.42), "y-", B)
    panel(p, (0.55, -0.74, 0.46), (1.10, 0.42), "y-", B)
    slots(p, (0.75, -0.748, 0.42), 0.5, 0.20, 7)
    p.sheet((-0.95, -0.7475, 0.55), (0.24, 0.12), (0, 0), "RF_Labels", atlas.label("plate"))
    p.prism([(-1.38, 0.24), (-1.30, 0.55), (-1.48, 0.95), (-1.48, 1.12), (-1.42, 1.12), (-1.36, 0.95)][::-1], 0.42, D, T(0, 0.25, 0), ch=0.006)
    p.box((-1.40, -0.35, 0.33), (0.10, 0.5, 0.36), D, 0.010)
    slots(p, (1.192, 0.1, 1.0), 0.6, 0.4, 10, "x+")
    p.tube([(0.9, 0.6, 2.12), (0.9, 0.6, 2.34), (0.9, 0.86, 2.34), (0.9, 0.86, 2.6)], 0.045, "RF_Galv", 14, bend=0.09)
    p.cyl((-0.9, 0.2, 2.13), (-0.9, 0.2, 2.30), 0.16, D, 28, ch=0.012)
    k2 = [(0, 0), (1.2, -0.05), (2.4, -0.05), (3.0, 0.03), (4.0, -0.05), (5.2, -0.05), (6, 0)]
    p.anims = {"Cut": {"Head:z": k2, "Head:x": [(0, 0), (1.2, -0.08), (2.4, 0.08), (3.0, 0.08), (4.0, 0.06), (5.2, -0.10), (6, 0)], "Spindle": [(0, 0), (6, 360 * 20)]}}
    p.hull(box8(-0.10, 0.05, 0, 2.62, 1.62, 2.13))
    p.hull(box8(1.18, -0.86, 1.2, 0.5, 0.16, 0.65))


@piece("RF_P_Printer", (2, 1), "prop")
def _(p):
    """Metal powder printer: chamber behind a dark window, glowing melt line, gantry moving."""
    B, D = "RF_Cream", "RF_Graphite"
    feet(p, (-0.8, 0.8), (-0.32, 0.34), 0.08)
    with p.structure():
        p.box((0, 0.02, 0.10), (1.86, 0.86, 0.06), D, 0.008)
    p.box((0, 0.02, 0.50), (1.84, 0.84, 0.74), B, 0.014)
    p.box((0.62, 0.02, 1.34), (0.60, 0.84, 0.94), B, 0.014)
    p.box((-0.30, 0.41, 1.34), (1.24, 0.06, 0.94), B, 0.008)
    p.box((-0.90, 0.02, 1.34), (0.05, 0.84, 0.94), B, 0.008)
    p.box((-0.30, 0.02, 1.83), (1.26, 0.84, 0.07), B, 0.012)
    p.box((-0.30, 0.0, 0.89), (1.16, 0.74, 0.03), "RF_Steel", 0.003)
    for q in ("x+", "x-"):
        dress(p, (0, 0.02, 0.50), (1.84, 0.84, 0.74), q, B, 2, 1, 0.03, vent=(1,), door=(0,), gland=3)
    dress(p, (0, 0.02, 0.50), (1.84, 0.84, 0.74), "y-", B, 4, 1, 0.03, vent=(3,), door=(0, 1, 2))
    dress(p, (0, 0.02, 0.50), (1.84, 0.84, 0.74), "y+", B, 3, 1, 0.03, vent=(0, 2))
    dress(p, (0.62, 0.02, 1.34), (0.60, 0.84, 0.94), "x+", B, 1, 2, 0.03, vent=(1,), label=("plate", 0))
    dress(p, (0.62, 0.02, 1.34), (0.60, 0.84, 0.94), "y+", B, 1, 2, 0.03, vent=(0,))
    for z in (0.93, 1.75):
        p.box((-0.30, -0.375, z), (1.20, 0.05, 0.10), D, 0.008)
    for x in (-0.85, 0.27):
        p.box((x, -0.375, 1.34), (0.10, 0.05, 0.74), D, 0.008)
    p.box((-0.29, -0.38, 1.34), (1.02, 0.008, 0.74), "RF_Glass", 0)
    p.box((-0.29, -0.33, 1.70), (0.9, 0.02, 0.02), "RF_Light", 0.003)
    p.light((-0.29, -0.2, 1.66), 7, 0.7)
    # powder bed and a leg casting growing out of it
    p.box((-0.30, 0.02, 0.92), (0.62, 0.52, 0.04), "RF_Dark", 0.003)
    p.lathe([(0.09, 0.94), (0.075, 0.99), (0.055, 1.05), (0.055, 1.10), (0.075, 1.135)], "RF_Steel", 24, T(-0.38, 0.02, 0))
    p.prism([(-0.30, 0.94), (-0.12, 0.94), (-0.16, 1.135), (-0.27, 1.135)], 0.16, "RF_Steel", T(0.02, 0.02, 0))
    for y in (-0.24, 0.28):
        p.cyl((-0.86, y, 1.42), (0.30, y, 1.42), 0.014, "RF_Steel", 12)
    p.part("Gantry", (-0.30, 0.02, 1.42))
    p.box((-0.30, 0.02, 1.42), (0.09, 0.60, 0.06), D, 0.006)
    p.box((-0.30, 0.02, 1.33), (0.13, 0.13, 0.20), B, 0.010)
    p.cyl((-0.30, 0.02, 1.17), (-0.30, 0.02, 1.24), 0.012, "RF_Copper", 14, r2=0.03)
    p.lathe([(0.004, 0), (0.008, 0.006), (0.004, 0.014)], "RF_Hot", 10, T(-0.30, 0.02, 1.142))
    p.body()
    p.sheet((0.62, -0.4055, 1.52), (0.27, 0.34), (0, 0), "RF_Screens", atlas.screen("printer"))
    p.box((0.62, -0.403, 1.52), (0.31, 0.012, 0.38), D, 0.004)
    p.cyl((0.45, -0.40, 1.22), (0.45, -0.425, 1.22), 0.022, "RF_StopRed", 16)
    for k in range(3):
        p.box((0.58 + k * 0.07, -0.408, 1.22), (0.045, 0.014, 0.03), "RF_Plastic", 0.003)
    panel(p, (-0.46, -0.40, 0.50), (0.88, 0.62), "y-", B)
    panel(p, (0.46, -0.40, 0.50), (0.88, 0.62), "y-", B)
    slots(p, (0.46, -0.408, 0.36), 0.55, 0.22, 8)
    p.sheet((-0.70, -0.4075, 0.70), (0.18, 0.09), (0, 0), "RF_Labels", atlas.label("plate"))
    for x in (0.45, 0.72):                                         # powder hoppers on top
        p.cyl((x, 0.12, 1.81), (x, 0.12, 1.86), 0.05, "RF_Steel", 16)
        p.lathe([(0.05, 1.86), (0.11, 1.95), (0.11, 2.16), (0.10, 2.18), (0.03, 2.19)], "RF_Steel", 24, T(x, 0.12, 0))
        p.cyl((x, 0.12, 2.19), (x, 0.12, 2.22), 0.03, D, 14)
    p.tube([(-0.5, 0.2, 1.86), (-0.5, 0.2, 2.1), (-0.5, 0.36, 2.25)], 0.05, "RF_Galv", 14, bend=0.09)
    p.anims = {"Print": {"Gantry:x": [(0, 0), (1.5, 0.12), (3, -0.16), (4.5, 0.08), (6, 0)]}}
    p.hull(box8(0, 0.02, 0, 1.88, 0.88, 1.88))


@piece("RF_P_PartsRack_A", (2, 1), "prop")
def _(p):
    parts_rack(p, (("motors", "motors", "bolts", "bolts"), ("boards", "props", "cable", "motors"), ("tracks",), ("drums",)))


@piece("RF_P_PartsRack_B", (2, 1), "prop")
def _(p):
    parts_rack(p, (("hulls",), ("bolts", "boards", "boards", "cable"), ("motors", "props", "bolts", "props"), ("tracks",)))


def parts_rack(p, rows):
    w, d, h = 1.94, 0.80, 2.30
    zs = (0.14, 0.72, 1.24, 1.76)
    rack_frame(p, w, d, h, zs)
    for z, row in zip(zs, rows):
        z += 0.006
        if row[0] == "tracks":
            for i in range(3):
                with p.at(T(-0.58 + i * 0.58, 0, z)):
                    track_belt(p, 0.40, 0.13)
        elif row[0] == "drums":
            for i in range(4):
                x = -0.68 + i * 0.45
                p.cyl((x, 0, z), (x, 0, z + 0.36), 0.16, ("RF_Olive", "RF_Galv", "RF_Graphite", "RF_Galv")[i], 28, ch=0.008)
                for zz in (0.10, 0.25):
                    p.cyl((x, 0, z + zz), (x, 0, z + zz + 0.014), 0.166, ("RF_Olive", "RF_Galv", "RF_Graphite", "RF_Galv")[i], 28, ch=0.005)
                p.cyl((x + 0.06, 0.05, z + 0.36), (x + 0.06, 0.05, z + 0.38), 0.026, "RF_Steel", 14)
        elif row[0] == "hulls":
            for i in range(2):
                x = -0.46 + i * 0.92
                with p.at(T(x, 0, z + 0.0) @ R(0, 0, 90) @ T(0, 0, -0.12)):
                    p.prism([(-0.36, 0.22), (-0.26, 0.13), (0.26, 0.13), (0.36, 0.22), (0.34, 0.36), (0.24, 0.40), (-0.18, 0.40), (-0.32, 0.33)], 0.42, "RF_Olive" if i else "RF_Galv", _yz(), ch=0.008)
                    p.lathe([(0.12, 0.40), (0.125, 0.42), (0.10, 0.42), (0.10, 0.40)], "RF_Steel", 28)
        else:
            n = len(row)
            for i, f in enumerate(row):
                ww = (w - 0.16) / n
                tote(p, (-w / 2 + 0.08 + ww * (i + 0.5), -0.04 + p.rng.uniform(-.02, .02), z), (ww - 0.035, 0.58, 0.26 + 0.05 * (i % 2)), ("RF_Plastic", "RF_Olive", "RF_Cream")[(i + int(z * 7)) % 3], f)
    p.hull(box8(0, 0, 0, w, d, h))


def track_belt(p, w, r):
    """A coiled spare track."""
    n = 40
    for i in range(n):
        a = i / n * 4.3 * math.pi
        rr = 0.075 + r * i / n
        with p.at(T(rr * math.cos(a), 0, 0.225 + rr * math.sin(a)) @ R(0, -math.degrees(a) + 90, 0)):
            p.box((0, 0, 0), (0.048, w, 0.013), "RF_Dark", 0.002)
            p.box((0, 0, 0.010), (0.016, w * 0.95, 0.012), "RF_Rubber", 0.002)


@piece("RF_P_ElecBench", (3, 1), "prop")
def _(p):
    """Electronics bench: teak top, rubber mat, scope, solder station, boards, a drone opened up, drawers, shelf, lamps."""
    w, d = 2.90, 0.82
    with p.structure():
        for x in (-1.38, 1.38):
            for y in (-0.34, 0.36):
                p.box((x, y, 0.42), (0.05, 0.05, 0.84), "RF_Sage", 0.004)
        for y in (-0.36, 0.38):
            p.box((0, y, 0.82), (w - 0.08, 0.03, 0.06), "RF_Sage", 0.003)
        for x in (-1.38, 0, 1.38):
            p.box((x, 0.40, 1.28), (0.045, 0.035, 0.84), "RF_Sage", 0.004)
        p.box((0, 0.36, 0.18), (2.7, 0.03, 0.04), "RF_Sage", 0.003)
    p.box((0, 0, 0.872), (w, d, 0.044), "RF_Teak", 0.006)
    p.box((-0.25, -0.10, 0.897), (1.5, 0.52, 0.005), "RF_Rubber", 0.002)
    for z, dd in ((1.38, 0.28), (1.68, 0.28)):
        p.box((0, 0.27, z), (w - 0.04, dd, 0.024), "RF_Teak", 0.004)
    p.box((0, 0.20, 1.355), (2.4, 0.05, 0.02), "RF_Light", 0.004)
    p.light((0, 0.12, 1.33), 14, 2.0)
    for x in (-1.08, 1.08):                                         # drawer units
        p.box((x, 0.02, 0.46), (0.46, 0.66, 0.70), "RF_Graphite", 0.006)
        for k in range(4):
            p.box((x, -0.316, 0.20 + k * 0.170), (0.43, 0.018, 0.158), "RF_Sage", 0.004)
            p.tube([(x - 0.08, -0.325, 0.215 + k * 0.17), (x - 0.08, -0.35, 0.215 + k * 0.17), (x + 0.08, -0.35, 0.215 + k * 0.17), (x + 0.08, -0.325, 0.215 + k * 0.17)], 0.005, "RF_Steel", 8, bend=0.01)
    # instruments on the lower shelf
    p.box((-0.95, 0.24, 1.505), (0.42, 0.24, 0.21), "RF_Cream", 0.008)
    p.sheet((-1.01, 0.1185, 1.51), (0.24, 0.15), (0, 0), "RF_Screens", atlas.screen("scope"))
    for k in range(6):
        p.cyl((-0.835 + (k % 2) * 0.05, 0.12, 1.45 + (k // 2) * 0.055), (-0.835 + (k % 2) * 0.05, 0.105, 1.45 + (k // 2) * 0.055), 0.013, "RF_Dark", 12, ch=0.002)
    p.box((-0.45, 0.24, 1.46), (0.34, 0.24, 0.12), "RF_Graphite", 0.006)
    p.sheet((-0.50, 0.1185, 1.47), (0.13, 0.065), (0, 0), "RF_Screens", atlas.screen("mini"))
    for k in range(3):
        p.cyl((-0.38 + k * 0.045, 0.12, 1.46), (-0.38 + k * 0.045, 0.10, 1.46), 0.011, ("RF_Copper", "RF_Dark", "RF_Steel")[k], 10, ch=0.001)
    for k in range(4):
        tote(p, (0.05 + k * 0.32, 0.25, 1.392), (0.28, 0.22, 0.15), ("RF_Olive", "RF_Plastic")[k % 2], ("bolts", "boards", "motors", "bolts")[k])
    for k in range(5):
        tote(p, (-1.15 + k * 0.52, 0.25, 1.692), (0.44, 0.24, 0.18), ("RF_Plastic", "RF_Cream", "RF_Olive")[k % 3], ("cable", "motors", "bolts", "boards", "cable")[k])
    # on the mat: solder station, a board in a vice, an opened quad, hand tools
    p.box((0.30, 0.10, 0.955), (0.16, 0.15, 0.11), "RF_Dark", 0.006)
    p.sheet((0.28, 0.0245, 0.965), (0.08, 0.04), (0, 0), "RF_Screens", atlas.screen("mini"))
    p.tube([(0.36, 0.03, 0.93), (0.45, -0.10, 0.91), (0.32, -0.25, 0.92), (0.20, -0.20, 0.95)], 0.006, "RF_Rubber", 8)
    p.cyl((0.20, -0.20, 0.95), (0.12, -0.17, 0.915), 0.010, "RF_Plastic", 10, r2=0.007)
    p.cyl((0.12, -0.17, 0.915), (0.075, -0.155, 0.90), 0.003, "RF_Copper", 8, ch=0)
    p.box((-0.02, -0.13, 0.905), (0.22, 0.17, 0.004), "RF_Sage", 0)
    p.sheet((-0.02, -0.13, 0.9075), (0.215, 0.165), (0, 90), "RF_Labels", atlas.label("pcb"))
    with p.at(T(-0.62, -0.08, 0.90) @ R(0, 0, 24)):
        quad(p, span=0.62, body="RF_Cream")
    for k in range(5):
        x = 0.62 + k * 0.055
        p.cyl((x, -0.30, 0.905), (x + 0.004, -0.20, 0.905), 0.009, "RF_Plastic", 10)
        p.cyl((x + 0.004, -0.20, 0.905), (x + 0.007, -0.10, 0.905), 0.0035, "RF_Steel", 8, ch=0)
    microscope(p, (1.05, -0.06, 0.894))
    # jointed lamp
    p.cyl((-1.25, 0.20, 0.894), (-1.25, 0.20, 0.914), 0.06, "RF_Graphite", 20)
    p.tube([(-1.25, 0.20, 0.914), (-1.27, 0.16, 1.18)], 0.007, "RF_Steel", 8, bend=0)
    p.tube([(-1.27, 0.16, 1.18), (-1.02, -0.06, 1.30)], 0.007, "RF_Steel", 8, bend=0)
    p.lathe([(0.02, 0.05), (0.03, 0.03), (0.07, -0.03), (0.066, -0.03), (0.028, 0.026), (0.01, 0.03)], "RF_Sage", 22, T(-1.0, -0.08, 1.285) @ R(20, 12, 0))
    p.lathe([(0.002, -0.028), (0.025, -0.02), (0.02, 0.01)], "RF_Light", 14, T(-1.0, -0.08, 1.285) @ R(20, 12, 0))
    p.light((-1.0, -0.10, 1.24), 5, 0.08)
    p.hull(box8(0, 0, 0, w, d, 0.90))
    p.hull(box8(0, 0.27, 1.35, w, 0.30, 0.55))


def microscope(p, c):
    with p.at(T(*c)):
        p.box((0, 0, 0.012), (0.20, 0.24, 0.024), "RF_Cream", 0.006)
        p.cyl((0, 0.09, 0.02), (0, 0.09, 0.36), 0.013, "RF_Steel", 14)
        p.box((0, 0.05, 0.27), (0.05, 0.12, 0.06), "RF_Cream", 0.008)
        p.cyl((0, -0.02, 0.17), (0, -0.02, 0.32), 0.032, "RF_Cream", 20, ch=0.006)
        p.cyl((0, -0.02, 0.13), (0, -0.02, 0.17), 0.022, "RF_Dark", 18)
        for s in (-1, 1):
            p.cyl((s * 0.028, -0.03, 0.31), (s * 0.032, -0.10, 0.38), 0.016, "RF_Dark", 14)
        p.box((0, -0.02, 0.028), (0.10, 0.08, 0.004), "RF_Sage", 0)


@piece("RF_P_Console", (3, 1), "prop")
def _(p):
    """Control desk: three monitors, keyboard, comms; looks out over the hall."""
    w, d = 2.86, 0.80
    for x in (-1.36, -0.46, 0.46, 1.36):
        with p.structure():
            p.box((x, 0.02, 0.36), (0.04, 0.70, 0.70), "RF_Sage", 0.004)
    p.box((0, 0.34, 0.42), (w - 0.10, 0.02, 0.58), "RF_Graphite", 0.003)
    p.box((0, 0, 0.735), (w, d, 0.04), "RF_Teak", 0.006)
    p.box((0, 0.26, 0.79), (w - 0.1, 0.20, 0.07), "RF_Graphite", 0.006)
    for x, yaw, s in ((-0.92, 16, "code"), (0, 0, "arm"), (0.92, -16, "drone")):
        with p.at(T(x, 0.14 + (0.0 if yaw else 0.06), 0) @ R(0, 0, yaw)):
            p.box((0, 0.06, 0.83), (0.22, 0.16, 0.016), "RF_Dark", 0.004)
            p.box((0, 0.09, 0.98), (0.05, 0.03, 0.32), "RF_Dark", 0.004)
            p.box((0, 0.04, 1.20), (0.80, 0.045, 0.50), "RF_Plastic", 0.010)
            p.box((0, 0.015, 1.20), (0.76, 0.006, 0.465), "RF_Dark", 0.002)
            p.sheet((0, 0.0115, 1.20), (0.745, 0.45), (0, 0), "RF_Screens", atlas.screen(s))
            p.light((0, -0.10, 1.2), 2.5, 0.5, (90, 0, 0), (.6, 1, .9))
    for x in (-0.55, 0.35):                                         # keyboards
        p.box((x, -0.16, 0.764), (0.44, 0.15, 0.018), "RF_Dark", 0.004)
        for i in range(14):
            for j in range(4):
                p.box((x - 0.195 + i * 0.030, -0.21 + j * 0.032, 0.776), (0.024, 0.026, 0.008), "RF_Plastic", 0.002)
    p.box((0.68, -0.16, 0.768), (0.06, 0.10, 0.026), "RF_Dark", 0.010)
    p.box((-1.12, -0.12, 0.78), (0.26, 0.22, 0.05), "RF_Cream", 0.006, rot=(8, 0, 0))               # joystick box
    p.cyl((-1.12, -0.12, 0.80), (-1.12, -0.13, 0.92), 0.011, "RF_Dark", 10)
    p.lathe([(0.012, -0.03), (0.019, 0), (0.017, 0.03), (0.005, 0.038)], "RF_Dark", 16, T(-1.12, -0.132, 0.93))
    p.cyl((1.18, -0.12, 0.755), (1.18, -0.12, 0.835), 0.040, "RF_Cream", 22, ch=0.004)               # mug
    p.cyl((1.18, -0.12, 0.83), (1.18, -0.12, 0.836), 0.034, "RF_Dark", 20, ch=0)
    p.tube([(1.215, -0.12, 0.815), (1.25, -0.12, 0.80), (1.245, -0.12, 0.775), (1.216, -0.12, 0.768)], 0.005, "RF_Cream", 8)
    for k in range(4):
        p.box((1.02, 0.02, 0.759 + k * 0.012), (0.21, 0.29, 0.010), ("RF_Cream", "RF_Olive", "RF_Cream", "RF_Sage")[k], 0.002, rot=(0, 0, 4 * k - 6))
    p.box((-1.1, 0.10, 0.36), (0.22, 0.46, 0.46), "RF_Graphite", 0.008)
    slots(p, (-1.1, -0.13, 0.36), 0.16, 0.3, 9)
    p.hull(box8(0, 0, 0, w, d, 0.76))
    p.hull(box8(0, 0.20, 0.76, w, 0.30, 0.70))


@piece("RF_P_Chair", (1, 1), "prop")
def _(p):
    for k in range(5):
        a = k * 72
        with p.at(R(0, 0, a)):
            p.prism([(0.03, 0.085), (0.29, 0.065), (0.29, 0.085), (0.03, 0.125)], 0.04, "RF_Graphite", ch=0.004)
            p.cyl((0.28, -0.012, 0.03), (0.28, 0.012, 0.03), 0.03, "RF_Rubber", 16, ch=0.004)
    p.cyl((0, 0, 0.08), (0, 0, 0.30), 0.028, "RF_Dark", 16)
    p.cyl((0, 0, 0.30), (0, 0, 0.42), 0.017, "RF_Steel", 14)
    p.box((0, 0, 0.425), (0.26, 0.24, 0.03), "RF_Dark", 0.006)

    def pad(c, s, m, bulge=0.018):                                    # upholstery: a soft pillow, not a box
        rs = []
        with p.at(T(*c) @ m):
            for t in (-1, -.92, -.7, -.35, 0, .35, .7, .92, 1):
                k = (1 - abs(t) ** 4) ** 0.25 if abs(t) < 1 else 0.55
                k = max(k, 0.55)
                ring = []
                for i in range(24):
                    a = 2 * math.pi * i / 24
                    ca, sa = math.cos(a), math.sin(a)
                    ring.append((s[0] / 2 * k * math.copysign(abs(ca) ** .45, ca), s[1] / 2 * t, (s[2] / 2 + bulge * (1 - t * t) * abs(sa)) * math.copysign(abs(sa) ** .6, sa)))
                rs.append(ring)
            p.rings(rs, "RF_Fabric", grain=(1, 0, 0))
    pad((0, -0.01, 0.485), (0.49, 0.47, 0.055), R(0, 0, 0))
    pad((0, 0.265, 0.82), (0.44, 0.50, 0.045), R(98, 0, 0))
    p.tube([(0, 0.10, 0.43), (0, 0.29, 0.44), (0, 0.315, 0.60), (0, 0.29, 0.78)], 0.018, "RF_Graphite", 10, bend=0.07)
    for s in (-1, 1):
        p.tube([(s * 0.12, 0.05, 0.44), (s * 0.28, 0.05, 0.44), (s * 0.28, 0.05, 0.66)], 0.012, "RF_Graphite", 8, bend=0.04)
        p.box((s * 0.28, 0.0, 0.675), (0.055, 0.26, 0.028), "RF_Plastic", 0.010)
    p.hull(box8(0, 0.03, 0, 0.56, 0.58, 0.52))
    p.hull(box8(0, 0.28, 0.52, 0.46, 0.10, 0.55))


@piece("RF_P_Server", (1, 1), "prop")
def _(p):
    w, d, h = 0.80, 0.86, 2.05
    with p.structure():
        for x in (-w / 2 + 0.03, w / 2 - 0.03):
            for y in (-d / 2 + 0.03, d / 2 - 0.03):
                p.box((x, y, h / 2 + 0.03), (0.06, 0.06, h - 0.06), "RF_Graphite", 0.005)
        p.box((0, 0, h - 0.02), (w, d, 0.05), "RF_Graphite", 0.008)
        p.box((0, 0, 0.07), (w, d, 0.08), "RF_Graphite", 0.008)
    feet(p, (-0.33, 0.33), (-0.36, 0.36), 0.05)
    for s in (-1, 1):
        p.box((s * (w / 2 - 0.012), 0, h / 2 + 0.03), (0.012, d - 0.12, h - 0.18), "RF_Graphite", 0.002)
    p.box((0, d / 2 - 0.012, h / 2 + 0.03), (w - 0.12, 0.012, h - 0.18), "RF_Graphite", 0.002)
    for q in ("x+", "x-"):
        dress(p, (0, 0, h / 2 + 0.03), (w - 0.012, d - 0.12, h - 0.18), q, "RF_Graphite", 2, 3, 0.02, vent=(0, 1, 4, 5), door=())
    dress(p, (0, 0, h / 2 + 0.03), (w - 0.12, d - 0.012, h - 0.18), "y+", "RF_Graphite", 1, 3, 0.02, vent=(0, 2), door=(1,), gland=4)
    for x in (-0.335, 0.335):                                      # rack rails with cage nuts, and the patch leads between units
        p.box((x, -d / 2 + 0.052, h / 2 + 0.03), (0.030, 0.012, h - 0.20), "RF_Galv", 0.001)
        p.bolts([(x, -d / 2 + 0.046, 0.17 + i * 0.0445) for i in range(40)], (0, -1, 0), 0.0045, "RF_Dark")
    for i in range(9):
        a, b = 0.30 + 0.17 * i, 0.30 + 0.17 * i + p.rng.choice((0.17, 0.26, 0.35))
        x = 0.292 + 0.012 * (i % 3)
        p.tube([(x - 0.03, -d / 2 + 0.045, a), (x, -d / 2 + 0.004 - 0.006 * (i % 4), a), (x, -d / 2 + 0.004 - 0.006 * (i % 4), min(b, 1.9)), (x - 0.03, -d / 2 + 0.045, min(b, 1.9))],
               0.0035, ("RF_Rubber", "RF_Copper", "RF_Plastic")[i % 3], 6, bend=0.018)
    p.sheet((0, -d / 2 - 0.0005, h - 0.02), (0.09, 0.045), (0, 0), "RF_Labels", atlas.label("tag"))
    z = 0.14
    k = 0
    while z < 1.90:
        u = (0.088, 0.133, 0.044, 0.088, 0.177, 0.044)[k % 6]
        u = min(u, 1.945 - z)
        if u < 0.04:
            break
        p.box((0, -d / 2 + 0.10, z + u / 2), (w - 0.14, 0.10, u - 0.005), "RF_Dark" if k % 3 else "RF_Galv", 0.003)
        for i in range(int(8 if u > .06 else 14)):
            x = -0.27 + i * (0.42 / (8 if u > .06 else 14))
            p.box((x, -d / 2 + 0.048, z + u / 2), (0.036 if u > .06 else 0.018, 0.006, u * 0.68), "RF_Plastic", 0.001)
        for i in range(3):
            c = p.rng.choice(("RF_LedGreen", "RF_LedGreen", "RF_Light", "RF_Graphite"))
            p.box((0.22 + i * 0.022, -d / 2 + 0.047, z + u / 2), (0.008, 0.006, 0.008), c, 0)
        z += u
        k += 1
    for i in range(5):
        x = -0.24 + i * 0.12
        p.tube([(x, 0.2, h), (x, 0.2, h + 0.22), (x + 0.05, 0.42, h + 0.40), (x + 0.05, 0.45, h + 0.75)], 0.011, "RF_Rubber" if i % 2 else "RF_Copper", 8)
    p.hull(box8(0, 0, 0, w, d, h))


@piece("RF_P_BatteryCab", (1, 1), "prop")
def _(p):
    """Drone battery charger: twelve pull-out packs behind a frame, a gauge screen."""
    w, d, h = 0.86, 0.62, 1.72
    p.box((0, 0.08, h / 2 + 0.03), (w, d, h - 0.06), "RF_Cream", 0.012)
    p.box((0, 0.08, 0.04), (w - 0.04, d - 0.04, 0.08), "RF_Graphite", 0.006)
    for q in ("x+", "x-"):
        dress(p, (0, 0.08, h / 2 + 0.03), (w, d, h - 0.06), q, "RF_Cream", 1, 3, 0.03, vent=(0, 2), door=(1,), gland=2)
    dress(p, (0, 0.08, h / 2 + 0.03), (w, d, h - 0.06), "y+", "RF_Cream", 2, 2, 0.03, vent=(2, 3))
    for i in range(3):
        for j in range(4):
            x, z = -0.27 + i * 0.27, 0.27 + j * 0.27
            p.box((x, -0.232, z), (0.245, 0.02, 0.245), "RF_Dark", 0.004)
            if (i, j) == (1, 2):
                continue
            p.box((x, -0.252, z), (0.215, 0.045, 0.215), "RF_Graphite", 0.012)
            p.tube([(x - 0.055, -0.27, z + 0.03), (x - 0.055, -0.305, z + 0.03), (x + 0.055, -0.305, z + 0.03), (x + 0.055, -0.27, z + 0.03)], 0.007, "RF_Rubber", 8, bend=0.012)
            for k in range(4):
                p.box((x - 0.045 + k * 0.03, -0.2755, z - 0.055), (0.018, 0.004, 0.008), "RF_LedGreen" if k < 1 + (i * 5 + j * 3) % 4 else "RF_Plastic", 0)
    p.box((0, -0.236, 1.45), (0.62, 0.016, 0.34), "RF_Graphite", 0.006)
    p.sheet((0, -0.2447, 1.45), (0.26, 0.30), (0, 0), "RF_Screens", atlas.screen("charge"))
    p.tube([(0.25, 0.30, h - 0.03), (0.25, 0.30, h + 0.35), (0.25, 0.40, h + 0.60), (0.25, 0.42, h + 0.95)], 0.022, "RF_Rubber", 10)
    p.hull(box8(0, 0.05, 0, w, d + 0.06, h))


@piece("RF_P_ToolCart", (1, 1), "prop")
def _(p):
    w, d = 0.80, 0.50
    for x in (-0.33, 0.33):
        for y in (-0.18, 0.18):
            caster(p, x, y, 0.055)
    p.box((0, 0, 0.50), (w, d, 0.72), "RF_Graphite", 0.010)
    for q in ("x+", "x-"):
        dress(p, (0, 0, 0.50), (w, d, 0.72), q, "RF_Graphite", 1, 2, 0.025, vent=(1,), label=("plate2", 0))
    dress(p, (0, 0, 0.50), (w, d, 0.72), "y+", "RF_Graphite", 2, 2, 0.025, vent=(2,), door=(0, 1))
    for k, (z, h) in enumerate(((0.23, .16), (0.40, .15), (0.545, .12), (0.665, .10), (0.775, .10))):
        p.box((0, -d / 2 - 0.004, z), (w - 0.05, 0.02, h - 0.012), "RF_Sage", 0.004)
        p.box((0, -d / 2 - 0.022, z + h / 2 - 0.028), (w - 0.12, 0.022, 0.016), "RF_Steel", 0.005)
    p.box((0, 0, 0.87), (w + 0.03, d + 0.03, 0.025), "RF_Rubber", 0.006)
    for s in (-1, 1):
        p.box((0, s * (d / 2 + 0.008), 0.90), (w + 0.03, 0.012, 0.05), "RF_Graphite", 0.003)
        p.box((s * (w / 2 + 0.008), 0, 0.90), (0.012, d, 0.05), "RF_Graphite", 0.003)
    p.tube([(w / 2, -0.17, 0.78), (w / 2 + 0.08, -0.17, 0.78), (w / 2 + 0.08, 0.17, 0.78), (w / 2, 0.17, 0.78)], 0.013, "RF_Steel", 10, bend=0.03)
    r = p.rng
    for k in range(7):                                             # spanners, a ratchet, a driver laid out on top
        x = -0.30 + k * 0.055
        L = 0.13 + 0.018 * k
        p.box((x, 0.02, 0.888), (0.012, L, 0.006), "RF_Steel", 0.002)
        for s in (-1, 1):
            p.cyl((x, 0.02 + s * L / 2, 0.885), (x, 0.02 + s * L / 2, 0.893), 0.013 + 0.001 * k, "RF_Steel", 6 if s > 0 else 14, ch=0.001)
    p.cyl((0.14, -0.12, 0.90), (0.31, -0.10, 0.90), 0.020, "RF_Dark", 14)
    p.cyl((0.31, -0.10, 0.90), (0.37, -0.093, 0.90), 0.007, "RF_Steel", 8)
    p.box((0.20, -0.06, 0.895), (0.045, 0.11, 0.035), "RF_Dark", 0.008)
    motor(p, (0.24, 0.12, 0.884), 0.05, 0.07)
    tote(p, (0.06, 0.13, 0.884), (0.18, 0.13, 0.07), "RF_Olive", "bolts")
    p.hull(box8(0, 0, 0, w + 0.03, d + 0.03, 0.92))


@piece("RF_P_Workbench", (3, 2), "prop")
def _(p):
    """Free-standing assembly bench: a big drone with its covers off on a mat, an overhead rail with lamp, air lines and
    hanging drivers, bins of parts, drawers under a thick worn top."""
    w, d = 2.80, 1.50
    with p.structure():
        for x in (-1.30, 0, 1.30):
            for y in (-0.64, 0.64):
                p.box((x, y, 0.42), (0.08, 0.08, 0.80), "RF_Sage", 0.005)
                p.box((x, y, 0.008), (0.14, 0.14, 0.016), "RF_Dark", 0.002)
        for y in (-0.64, 0.64):
            p.box((0, y, 0.78), (2.68, 0.06, 0.09), "RF_Sage", 0.004)
        for x in (-1.30, 0, 1.30):
            p.box((x, 0, 0.78), (0.06, 1.24, 0.09), "RF_Sage", 0.004)
            p.box((x, 0, 0.17), (0.05, 1.24, 0.05), "RF_Sage", 0.004)
        p.box((0, 0, 0.205), (2.66, 1.26, 0.02), "RF_Galv", 0.003)
        for x in (-1.32, 1.32):                                                     # overhead rail
            p.box((x, 0.60, 1.62), (0.06, 0.06, 1.46), "RF_Sage", 0.004)
            p.box((x, 0.28, 2.33), (0.06, 0.70, 0.06), "RF_Sage", 0.004)
            p.tube([(x, 0.60, 1.95), (x, 0.20, 2.31)], 0.014, "RF_Sage", 8, bend=0)
        p.box((0, -0.04, 2.33), (2.70, 0.07, 0.06), "RF_Sage", 0.004)
        p.box((0, 0.60, 2.33), (2.70, 0.05, 0.05), "RF_Sage", 0.004)
    for k in range(6):                                                              # planks
        p.box((0, -0.625 + k * 0.25, 0.862), (w, 0.246, 0.062), "RF_Teak", 0.006)
    for y in (-0.755, 0.755):
        p.box((0, y, 0.862), (w + 0.02, 0.010, 0.066), "RF_Steel", 0.002)
        p.bolts([(-1.3 + k * 0.325, y + math.copysign(0.005, y), 0.862) for k in range(9)], (0, math.copysign(1, y), 0), 0.007)
    p.box((-0.10, -0.08, 0.896), (1.50, 0.96, 0.006), "RF_Rubber", 0.002)
    # the drone: arms and rotors on, top cover beside it, its insides showing
    for x in (-0.22, 0.22):
        p.box((-0.10 + x, -0.05, 0.925), (0.07, 0.34, 0.055), "RF_Dark", 0.006)
    with p.at(T(-0.10, -0.05, 0.955) @ R(0, 0, 12)):
        quad(p, span=1.12, body="RF_Graphite", gun=True)
        for k in range(5):
            p.tube([(-0.12 + k * 0.05, -0.16, 0.30), (-0.10 + k * 0.055, -0.05, 0.36 + 0.012 * (k % 3)), (-0.11 + k * 0.05, 0.14, 0.30)], 0.006, ("RF_Copper", "RF_Rubber", "RF_Cream")[k % 3], 8, bend=0.05)
    p.box((0.86, -0.36, 0.935), (0.30, 0.22, 0.05), "RF_Cream", 0.022, rot=(0, 0, 24))
    propeller(p, (0.93, 0.02, 0.91), 0.19, 30, "RF_Dark", 2)
    propeller(p, (0.90, 0.05, 0.93), 0.19, 80, "RF_Dark", 2)
    for k in range(4):
        motor(p, (0.72 + 0.09 * k, 0.26, 0.893), 0.036, 0.05)
    for k in range(5):                                                              # bins along the back edge
        tote(p, (-1.16 + k * 0.27, 0.60, 0.893), (0.24, 0.22, 0.13), ("RF_Olive", "RF_Plastic", "RF_Cream")[k % 3], ("bolts", "motors", "cable")[k % 3])
    p.box((1.10, 0.44, 0.985), (0.34, 0.26, 0.18), "RF_Cream", 0.010)                 # bench supply with a read-out
    dress(p, (1.10, 0.44, 0.985), (0.34, 0.26, 0.18), "x+", "RF_Cream", 1, 1, 0.015, vent=(0,))
    p.sheet((1.04, 0.3085, 1.01), (0.15, 0.08), (0, 0), "RF_Screens", atlas.screen("mini"))
    for k in range(3):
        p.cyl((1.16 + 0.04 * k, 0.31, 1.01), (1.16 + 0.04 * k, 0.295, 1.01), 0.012, "RF_Dark", 14, ch=0.002)
    for k in range(6):                                                              # hand tools
        x, L = -1.28 + k * 0.05, 0.15 + 0.02 * k
        p.box((x, -0.42, 0.897), (0.013, L, 0.007), "RF_Steel", 0.002)
        for s in (-1, 1):
            p.cyl((x, -0.42 + s * L / 2, 0.894), (x, -0.42 + s * L / 2, 0.902), 0.014, "RF_Steel", 6 if s > 0 else 14, ch=0.001)
    p.box((-1.12, -0.02, 0.925), (0.25, 0.17, 0.056), "RF_Olive", 0.008)             # a drill case, a mug, a clipboard
    p.box((-1.12, -0.02, 0.9545), (0.242, 0.162, 0.006), "RF_Dark", 0)
    p.box((-1.12, -0.02, 0.975), (0.25, 0.17, 0.036), "RF_Olive", 0.008)
    for x in (-1.205, -1.12, -1.035):
        p.box((x, -0.02, 0.994), (0.022, 0.15, 0.006), "RF_Olive", 0.002)
    for x in (-1.20, -1.04):
        p.box((x, -0.108, 0.955), (0.026, 0.010, 0.036), "RF_Steel", 0.002)
    p.tube([(-1.165, -0.103, 0.935), (-1.165, -0.135, 0.935), (-1.075, -0.135, 0.935), (-1.075, -0.103, 0.935)], 0.007, "RF_Dark", 8, bend=0.015)
    p.sheet((-1.12, -0.1058, 0.9745), (0.06, 0.028), (0, 0), "RF_Labels", atlas.label("plate2"))
    p.lathe([(0.0, 0.893), (0.036, 0.893), (0.038, 0.98), (0.033, 0.98), (0.031, 0.90), (0.0, 0.90)], "RF_Cream", 20, T(0.52, -0.58, 0))
    p.box((0.95, -0.62, 0.897), (0.23, 0.17, 0.006), "RF_Teak", 0.001, rot=(0, 0, 100))
    p.box((0.95, -0.62, 0.9015), (0.20, 0.145, 0.003), "RF_Cream", 0, rot=(0, 0, 100))
    # lamp, balancers with drivers on coiled lines, an air line reel
    p.box((0, -0.04, 2.275), (1.70, 0.13, 0.05), "RF_Graphite", 0.006)
    p.box((0, -0.04, 2.247), (1.62, 0.09, 0.012), "RF_Light", 0.003)
    p.light((0, -0.04, 2.22), 38, 1.5)
    for x, z in ((-1.02, 1.50), (0.98, 1.42)):
        p.cyl((x - 0.03, -0.04, 2.22), (x + 0.03, -0.04, 2.22), 0.075, "RF_Graphite", 26, ch=0.008)
        p.cyl((x, -0.04, 2.15), (x, -0.04, z + 0.30), 0.003, "RF_Steel", 6, ch=0)
        p.cyl((x, -0.04, z + 0.06), (x, -0.04, z + 0.30), 0.024, "RF_Dark", 18, ch=0.004)
        p.cyl((x, -0.04, z), (x, -0.04, z + 0.06), 0.010, "RF_Steel", 10, r2=0.018)
        p.tube([(x + 0.02 + 0.035 * math.cos(t * 1.0472), 0.02 + 0.035 * math.sin(t * 1.0472), 2.2 - (1.92 - z) * t / 60) for t in range(61)], 0.005, "RF_Rubber", 6, bend=0)
    for x in (-0.86, -0.29, 0.29, 0.86):                                            # drawers and stores underneath
        if abs(x) > 0.5:
            p.box((x, -0.36, 0.60), (0.72, 0.52, 0.26), "RF_Sage", 0.008)
            for z in (0.665, 0.54):
                p.box((x, -0.624, z), (0.68, 0.014, 0.112), "RF_Sage", 0.004)
                p.box((x, -0.640, z + 0.02), (0.20, 0.020, 0.014), "RF_Steel", 0.004)
                p.sheet((x + 0.25, -0.6315, z + 0.015), (0.09, 0.045), (0, 0), "RF_Labels", atlas.label("tag"))
    for k in range(4):
        tote(p, (-0.98 + k * 0.65, 0.18, 0.217), (0.56, 0.44, 0.27), ("RF_Plastic", "RF_Olive", "RF_Graphite", "RF_Cream")[k], ("cable", "motors", "bolts", "cable")[k])
    p.hull(box8(0, 0, 0, w, d + 0.02, 0.90))
    for x in (-1.32, 1.32):
        p.hull(box8(x, 0.60, 0.9, 0.07, 0.07, 1.46))


@piece("RF_P_ToolWall", (2, 1), "prop")
def _(p):
    """Bench against the wall with a vice, a grinder and a board of tools above."""
    y = 0.44
    p.box((0, y, 1.62), (1.90, 0.02, 0.92), "RF_Sage", 0.004)
    for i in range(37):
        for j in range(17):
            p.box((-0.90 + i * 0.05, y - 0.0102, 1.22 + j * 0.05), (0.006, 0.001, 0.006), "RF_Dark", 0)
    yy = y - 0.03
    for k in range(9):                                              # spanners by size
        x, L = -0.86 + k * 0.075, 0.16 + 0.025 * k
        p.box((x, yy, 1.98 - L / 2), (0.014 + 0.001 * k, 0.007, L), "RF_Steel", 0.002)
        for z, seg in ((1.98, 6), (1.98 - L, 14)):
            p.cyl((x, yy - 0.005, z), (x, yy + 0.005, z), 0.015 + 0.0013 * k, "RF_Steel", seg, ch=0.001)
    for k in range(3):                                              # hammers
        x = -0.12 + k * 0.13
        p.cyl((x, yy, 1.66), (x, yy, 1.96), 0.012, "RF_Teak", 12)
        p.box((x, yy, 1.97), (0.10 + 0.012 * k, 0.034, 0.036), "RF_Dark", 0.006)
    for k in range(6):
        x = 0.34 + k * 0.06
        p.cyl((x, yy, 1.86), (x, yy, 1.96), 0.012, ("RF_Plastic", "RF_Olive")[k % 2], 12)
        p.cyl((x, yy, 1.70), (x, yy, 1.86), 0.004, "RF_Steel", 8, ch=0)
    for k in range(4):                                              # pliers
        x = -0.80 + k * 0.16
        for s in (-1, 1):
            p.tube([(x + s * 0.004, yy, 1.60), (x + s * 0.028, yy, 1.52), (x + s * 0.020, yy, 1.38)], 0.008, "RF_Olive" if k % 2 else "RF_Dark", 8)
        p.prism([(x - 0.016, 1.585), (x + 0.016, 1.585), (x + 0.007, 1.665), (x - 0.007, 1.665)], 0.012, "RF_Steel", T(0, yy, 0), ch=0.002)
    with p.at(T(0.14, yy, 1.48)):                                 # a hand saw and a coil of hose
        p.prism([(-0.16, -0.02), (0.12, -0.05), (0.12, 0.05), (-0.16, 0.02)], 0.003, "RF_Steel", ch=0.0005)
        p.box((0.17, 0, 0), (0.09, 0.022, 0.11), "RF_Teak", 0.012)
    for k in range(4):
        p.tube([(0.62 + 0.14 * math.cos(t * 0.5236), yy - 0.012 - k * 0.012, 1.46 + 0.14 * math.sin(t * 0.5236)) for t in range(13)], 0.009, "RF_Rubber", 8)
    with p.structure():
        for x in (-0.90, 0.90):
            for yb in (-0.30, 0.38):
                p.box((x, yb, 0.42), (0.06, 0.06, 0.84), "RF_Graphite", 0.005)
        for yb in (-0.30, 0.38):
            p.box((0, yb, 0.80), (1.80, 0.05, 0.07), "RF_Graphite", 0.004)
        p.box((0, 0.04, 0.22), (1.78, 0.66, 0.02), "RF_Galv", 0.003)
    p.box((0, 0.03, 0.87), (1.94, 0.82, 0.055), "RF_Teak", 0.008)
    p.box((0, -0.385, 0.87), (1.94, 0.012, 0.06), "RF_Dark", 0.003)
    # vice
    p.box((-0.62, -0.24, 0.92), (0.17, 0.20, 0.045), "RF_Dark", 0.008)
    p.box((-0.62, -0.20, 0.985), (0.12, 0.13, 0.10), "RF_Dark", 0.010)
    p.box((-0.62, -0.36, 0.985), (0.14, 0.05, 0.10), "RF_Dark", 0.010)
    p.box((-0.62, -0.27, 0.955), (0.06, 0.18, 0.045), "RF_Steel", 0.004)
    p.cyl((-0.62, -0.38, 0.965), (-0.62, -0.46, 0.965), 0.012, "RF_Steel", 12)
    p.cyl((-0.73, -0.45, 0.965), (-0.51, -0.45, 0.965), 0.006, "RF_Steel", 8)
    # a leg joint half assembled, grinder, boxes underneath
    p.cyl((-0.10, -0.02, 0.898), (-0.10, -0.02, 0.98), 0.075, "RF_Olive", 26, ch=0.008)
    p.cyl((-0.10, -0.02, 0.98), (-0.10, -0.02, 1.02), 0.045, "RF_Steel", 22)
    p.box((0.05, -0.04, 0.925), (0.22, 0.07, 0.05), "RF_Olive", 0.010, rot=(0, 0, 14))
    p.cyl((0.48, 0.10, 1.04), (0.72, 0.10, 1.04), 0.065, "RF_Graphite", 24, ch=0.010)
    p.box((0.60, 0.10, 0.94), (0.16, 0.18, 0.09), "RF_Graphite", 0.010)
    for x in (0.42, 0.78):
        p.cyl((x - 0.014, 0.10, 1.04), (x + 0.014, 0.10, 1.04), 0.085, "RF_Concrete", 28, ch=0.002)
        p.box((x, 0.14, 1.075), (0.05, 0.13, 0.13), "RF_Dark", 0.012)
    for k in range(3):
        tote(p, (-0.58 + k * 0.58, 0.02, 0.232), (0.50, 0.48, 0.26), ("RF_Olive", "RF_Plastic", "RF_Olive")[k], ("cable", "bolts", "motors")[k])
    p.hull(box8(0, 0.03, 0, 1.94, 0.82, 0.90))
    p.hull(box8(0, y - 0.02, 1.16, 1.90, 0.07, 0.92))


@piece("RF_P_RobotBay", (2, 2), "prop")
def _(p):
    """A tracked robot in for service on the charging pad: its turret hangs off the boom's chain hoist, over the open hull."""
    with p.structure():
        p.prism([(-0.95, 0.0), (0.92, 0.0), (0.92, 0.10), (-0.66, 0.10)], 1.70, "RF_Graphite", _yz(), ch=0.008)
    slope = math.degrees(math.atan2(0.10, 0.29))
    with p.at(T(0, -0.805, 0.0515) @ R(slope, 0, 0)):                         # tread bars and an edge strip on the ramp
        for a in range(17):
            for b in range(4):
                p.box((-0.80 + a * 0.10, -0.105 + b * 0.07, 0.002), (0.052, 0.012, 0.005), "RF_Steel", 0.001, rot=(0, 0, 40 if (a + b) % 2 else -40))
        p.bolts([(x, y, 0.001) for x in (-0.82, -0.42, 0, 0.42, 0.82) for y in (-0.12, 0.12)], (0, 0, 1), 0.010, "RF_Galv")
    for i in range(9):
        p.box((0, -0.50 + i * 0.16, 0.103), (1.60, 0.045, 0.008), "RF_Rubber", 0.002)
    with p.at(T(0, -0.02, 0.105)):
        chassis(p, 0)
    turret(p, (0, -0.06, 0.86))
    for x, y in ((-0.13, -0.15), (0.13, -0.15), (0, 0.17)):                    # slings to the hook, the hook's chain to the boom
        p.tube([(x, -0.06 + y, 1.12), (0, -0.06, 1.46)], 0.006, "RF_Steel", 6, bend=0)
    p.lathe([(0.0, 1.45), (0.026, 1.46), (0.026, 1.50), (0.0, 1.51)], "RF_Dark", 16, T(0, -0.06, 0))
    for k in range(14):
        p.box((0, -0.06, 1.515 + k * 0.024), (0.016 if k % 2 else 0.005, 0.005 if k % 2 else 0.016, 0.028), "RF_Steel", 0.002)
    p.box((0, -0.06, 1.90), (0.13, 0.16, 0.12), "RF_Graphite", 0.012)
    p.cyl((-0.10, -0.06, 1.90), (0.10, -0.06, 1.90), 0.042, "RF_Galv", 24, ch=0.004)
    p.box((0.72, 0.74, 0.62), (0.30, 0.26, 1.04), "RF_Cream", 0.012)
    dress(p, (0.72, 0.74, 0.62), (0.30, 0.26, 1.04), "x+", "RF_Cream", 1, 2, 0.02, vent=(1,), label=("plate2", 0))
    dress(p, (0.72, 0.74, 0.62), (0.30, 0.26, 1.04), "x-", "RF_Cream", 1, 2, 0.02, door=(1,), gland=2)
    p.bolts([(x, y, 0.105) for x in (-0.8, 0.8) for y in (-0.6, -0.2, 0.2, 0.6)], (0, 0, 1), 0.014, "RF_Galv")
    p.sheet((0.72, 0.6085, 0.96), (0.22, 0.24), (0, 0), "RF_Screens", atlas.screen("charge"))
    slots(p, (0.72, 0.61, 0.40), 0.2, 0.3, 8)
    p.tube([(0.72, 0.74, 1.12), (0.72, 0.74, 2.02), (0.0, 0.02, 2.02), (0.0, -0.14, 2.02)], 0.032, "RF_Sage", 14, bend=0.12)
    p.box((0, -0.06, 1.975), (0.05, 0.05, 0.06), "RF_Dark", 0.004)
    p.tube([(0.36, 0.40, 1.99), (0.20, 0.50, 1.5), (0.08, 0.60, 0.85), (0.05, 0.50, 0.615)], 0.016, "RF_Rubber", 10)
    p.cyl((0.05, 0.50, 0.60), (0.05, 0.50, 0.67), 0.030, "RF_Dark", 16)
    p.hull(box8(0, 0, 0, 1.70, 1.87, 0.10))
    p.hull(box8(0, -0.02, 0.1, 1.02, 1.50, 0.50))
    p.hull(box8(0, -0.06, 0.86, 0.50, 0.55, 0.30))
    p.hull(box8(0.72, 0.74, 0, 0.32, 0.28, 1.9))


@piece("RF_P_Pallet", (2, 1), "prop")
def _(p):
    """Steel stock on a pallet: sheets one side, tubes the other, banded."""
    for y in (-0.36, 0, 0.36):
        for x in (-0.72, 0, 0.72):
            p.box((x, y, 0.07), (0.14, 0.10, 0.085), "RF_Teak", 0.006)
        p.box((0, y, 0.018), (1.76, 0.10, 0.02), "RF_Teak", 0.004)
    for k in range(8):
        p.box((-0.80 + k * 0.229, 0, 0.123), (0.13, 0.88, 0.022), "RF_Teak", 0.004)
    for k in range(9):
        p.box((-0.44 + p.rng.uniform(-.006, .006), p.rng.uniform(-.008, .008), 0.137 + k * 0.012), (0.80, 0.80, 0.010), "RF_Galv" if k % 3 else "RF_Steel", 0.001)
    for i in range(5):
        for j in range(4):
            y, z = -0.27 + i * 0.068, 0.168 + j * 0.068
            for (dy, dz, sy, sz) in ((0, .029, .064, .005), (0, -.029, .064, .005), (.029, 0, .005, .054), (-.029, 0, .005, .054)):
                p.box((0.45 + 0.012 * ((i * 3 + j) % 4), y + dy, z + dz), (0.84, sy, sz), "RF_Galv", 0.001)
    for i in range(3):
        for j in range(3):
            p.tube([(0.03, 0.12 + i * 0.09, 0.178 + j * 0.088), (0.87, 0.12 + i * 0.09, 0.178 + j * 0.088)], 0.042, "RF_Steel", 14, bend=0)
    for x in (0.22, 0.68):
        for y in (-0.31, 0.36):
            p.box((x, y, 0.29), (0.025, 0.003, 0.31), "RF_Dark", 0)
        p.box((x, 0.025, 0.446), (0.025, 0.67, 0.003), "RF_Dark", 0)
    p.hull(box8(0, 0, 0, 1.78, 0.88, 0.44))


@piece("RF_P_Crates", (1, 1), "prop")
def _(p):
    for z, yaw, s in ((0.0, 3, (0.86, 0.62, 0.40)), (0.415, -5, (0.80, 0.56, 0.34))):
        with p.at(T(0, 0, z) @ R(0, 0, yaw)):
            w, d, h = s
            p.box((0, 0, h * 0.36), (w, d, h * 0.70), "RF_Olive", 0.018)
            p.box((0, 0, h * 0.86), (w + 0.012, d + 0.012, h * 0.27), "RF_Olive", 0.018)
            for x in (-w * .36, 0, w * .36):
                for sy in (-1, 1):
                    p.box((x, sy * (d / 2 + 0.002), h * 0.38), (0.05, 0.022, h * 0.62), "RF_Olive", 0.006)
            for x in (-w * .22, w * .22):
                p.box((x, -d / 2 - 0.012, h * 0.72), (0.06, 0.018, 0.085), "RF_Dark", 0.004)
            for sx in (-1, 1):
                p.tube([(sx * w / 2, -0.09, h * .5), (sx * (w / 2 + 0.03), -0.09, h * .44), (sx * (w / 2 + 0.03), 0.09, h * .44), (sx * w / 2, 0.09, h * .5)], 0.008, "RF_Dark", 8, bend=0.015)
                for sy in (-1, 1):
                    p.box((sx * (w / 2 - 0.02), sy * (d / 2 - 0.02), h * 0.5), (0.07, 0.07, h * 0.98), "RF_Dark", 0.012)
            p.sheet((0.0, -d / 2 - 0.0135, h * 0.42), (0.16, 0.08), (0, 0), "RF_Labels", atlas.label("bin"))
    p.hull(box8(0, 0, 0, 0.90, 0.68, 0.77))


@piece("RF_P_Board", (2, 1), "prop")
def _(p):
    """Whiteboard on wheels with design sketches."""
    with p.structure():
        for x in (-0.86, 0.86):
            p.box((x, 0, 1.02), (0.04, 0.04, 1.82), "RF_Graphite", 0.004)
            p.box((x, 0, 0.125), (0.05, 0.56, 0.04), "RF_Graphite", 0.005)
    for x in (-0.86, 0.86):
        for y in (-0.25, 0.25):
            caster(p, x, y, 0.042)
    p.box((0, 0, 1.36), (1.70, 0.03, 1.06), "RF_Galv", 0.006)
    p.sheet((0, -0.0165, 1.36), (1.62, 0.98), (0, 0), "RF_Labels", atlas.label("board"))
    p.box((0, -0.05, 0.835), (1.5, 0.07, 0.014), "RF_Galv", 0.003)
    for k in range(4):
        p.cyl((-0.3 + k * 0.15, -0.055, 0.851), (-0.19 + k * 0.15, -0.055, 0.851), 0.008, ("RF_Dark", "RF_Olive")[k % 2], 10)
    p.hull(box8(0, 0, 0, 1.78, 0.56, 0.16))
    p.hull(box8(0, 0, 0.16, 1.78, 0.06, 1.78))


# ---------------------------------------------------------------- outside
@piece("RF_P_RainTank", (2, 2), "prop")
def _(p):
    """Ribbed rain tank on a concrete base, lid, tap, inlet from the roof."""
    with p.structure():
        p.box((0, 0, 0.20), (1.86, 1.86, 0.40), "RF_Concrete", 0.015)
    prof = [(0.84, 0.40)]
    n = 16
    for i in range(n):
        z = 0.44 + i * 1.75 / n
        prof += [(0.840, z), (0.856, z + 0.030), (0.856, z + 0.055), (0.840, z + 0.085)]
    prof += [(0.85, 2.20), (0.80, 2.27), (0.45, 2.42), (0.27, 2.46), (0.27, 2.52), (0.24, 2.545)]
    p.lathe(prof, "RF_Sage", 48)
    p.tube([(0.2 * math.cos(t * .5236), 0.2 * math.sin(t * .5236), 2.55) for t in range(13)], 0.008, "RF_Dark", 6)
    p.cyl((0.0, -0.83, 0.55), (0.0, -0.93, 0.55), 0.024, "RF_Copper", 14)
    p.box((0, -0.935, 0.575), (0.022, 0.05, 0.05), "RF_Copper", 0.004)
    p.tube([(0.0, -0.93, 0.55), (0.0, -0.955, 0.55), (0, -0.955, 0.49)], 0.012, "RF_Copper", 10, bend=0.015)
    p.cyl((0.62, -0.62, 0.44), (0.62, -0.62, 2.15), 0.014, "RF_Frost", 10)
    for z in (0.46, 2.12):
        p.box((0.60, -0.60, z), (0.06, 0.06, 0.03), "RF_Dark", 0.004, rot=(0, 0, 45))
    p.hull([(0.9 * math.cos(k * math.pi / 5), 0.9 * math.sin(k * math.pi / 5), z) for k in range(10) for z in (0, 2.3)])


@piece("RF_P_AirUnit", (1, 1), "prop")
def _(p):
    p.box((0, 0, 0.05), (0.96, 0.62, 0.10), "RF_Concrete", 0.008)
    p.box((0, 0, 0.56), (0.90, 0.42, 0.84), "RF_Cream", 0.012)
    p.cyl((-0.12, -0.205, 0.58), (-0.12, -0.225, 0.58), 0.30, "RF_Graphite", 40, ch=0.006)
    for r in (0.07, 0.12, 0.17, 0.22, 0.27):
        p.tube([(-0.12 + r * math.cos(t * .3142), -0.245, 0.58 + r * math.sin(t * .3142)) for t in range(21)], 0.003, "RF_Dark", 5)
    for a in range(0, 180, 45):
        c, s = 0.28 * math.cos(RAD(a)), 0.28 * math.sin(RAD(a))
        p.tube([(-0.12 - c, -0.24, 0.58 - s), (-0.12 + c, -0.24, 0.58 + s)], 0.004, "RF_Dark", 6, bend=0)
    p.part("Fan", (-0.12, -0.23, 0.58))
    with p.at(T(-0.12, -0.23, 0.58) @ R(90, 0, 0)):
        propeller(p, (0, 0, 0), 0.26, 0, "RF_Plastic", 5)
    p.body()
    dress(p, (0.32, 0, 0.56), (0.24, 0.42, 0.82), "y-", "RF_Cream", 1, 2, 0.012, door=(0,), label=("plate", 1))
    dress(p, (0, 0, 0.56), (0.90, 0.42, 0.84), "x-", "RF_Cream", 1, 2, 0.03, vent=(0, 1))
    dress(p, (0, 0, 0.56), (0.90, 0.42, 0.84), "y+", "RF_Cream", 2, 1, 0.03, vent=(0, 1))
    slots(p, (0.452, 0, 0.56), 0.3, 0.6, 14, "x+")
    p.tube([(0.36, 0.15, 0.30), (0.52, 0.18, 0.30), (0.52, 0.40, 0.34)], 0.018, "RF_Rubber", 10, bend=0.04)
    p.tube([(0.36, 0.15, 0.22), (0.50, 0.18, 0.22), (0.50, 0.40, 0.26)], 0.012, "RF_Copper", 10, bend=0.04)
    p.anims = {"Run": {"Fan": [(0, 0), (0.5, 360 * 2)]}}
    p.hull(box8(0, 0, 0, 0.96, 0.62, 0.99))


# ---------------------------------------------------------------- on the roof (level 1)
def roof_z(y, dz=0.0):
    """Height over level 1 for things in rows 1 to 3 of the slope: y from the middle of row 2."""
    return Z0 + (2 + y) * TAN + dz


@piece("RF_P_Solar", (2, 3), "roofprop")
def _(p):
    with p.at(T(0, 0, roof_z(0, 0.075)) @ R(20, 0, 0)):
        for x in (-0.75, 0.75):
            p.box((x, 0, -0.035), (0.04, 2.7, 0.045), "RF_Galv", 0.002)
        for x in (-0.49, 0.49):
            for y in (-0.80, 0.80):
                p.box((x, y, 0.0), (0.95, 1.56, 0.012), "RF_Dark", 0.001)
                for s in (-1, 1):
                    p.box((x + s * 0.47, y, 0.004), (0.02, 1.57, 0.04), "RF_Galv", 0.003)
                    p.box((x, y + s * 0.775, 0.004), (0.95, 0.02, 0.04), "RF_Galv", 0.003)
                for i in range(6):
                    for j in range(10):
                        p.box((x - 0.375 + i * 0.150, y - 0.68 + j * 0.151, 0.0075), (0.143, 0.144, 0.003), "RF_Cell", 0)
    p.tube([(0.9, 1.3, roof_z(1.3, .05)), (0.95, 1.42, roof_z(1.42, .03)), (0.6, 1.46, roof_z(1.46, .03))], 0.012, "RF_Rubber", 8)


@piece("RF_P_Mast", (1, 1), "roofprop")
def _(p):
    """Radio mast with a dish on the slope: how the hall talks to its machines."""
    z = roof_z(0)
    p.box((0, 0, z + 0.06), (0.30, 0.30, 0.10), "RF_Galv", 0.006)
    p.cyl((0, 0, z + 0.1), (0, 0, z + 3.1), 0.032, "RF_Galv", 16, r2=0.022)
    for a in (30, 150, 270):
        p.tube([(0.5 * math.cos(RAD(a)), 0.4 * math.sin(RAD(a)), z + 0.4 * math.sin(RAD(a)) * 0.364 + 0.02), (0, 0, z + 1.9)], 0.004, "RF_Dark", 5, bend=0)
    for k, zz in enumerate((2.0, 2.5)):
        p.box((0, 0, z + zz), (0.62 - 0.12 * k, 0.025, 0.025), "RF_Galv", 0.002)
        for x in (-0.29 + 0.06 * k, 0.29 - 0.06 * k):
            p.cyl((x, 0, z + zz - 0.10), (x, 0, z + zz + 0.55), 0.011, "RF_Cream", 10)
    with p.at(T(0, -0.05, z + 1.30) @ R(62, 0, 20)):
        p.lathe([(0.02, 0.02), (0.18, 0.04), (0.32, 0.10), (0.40, 0.165), (0.405, 0.16), (0.32, 0.085), (0.18, 0.025), (0.02, 0.0)], "RF_Cream", 36)
        for a in range(3):
            p.tube([(0.36 * math.cos(a * 2.094), 0.36 * math.sin(a * 2.094), 0.13), (0, 0, 0.42)], 0.005, "RF_Galv", 6, bend=0)
        p.cyl((0, 0, 0.38), (0, 0, 0.47), 0.03, "RF_Graphite", 14)
    p.cyl((0, 0, z + 3.1), (0, 0, z + 3.16), 0.03, "RF_LedRed", 12)


@piece("RF_P_Turbine", (1, 1), "roofprop")
def _(p):
    """Whirlybird vent; the cowl turns with the wind."""
    z = roof_z(0)
    p.prism([(-0.26, roof_z(-0.26) - z - 0.01), (0.26, roof_z(0.26) - z - 0.01), (0.20, 0.20), (-0.20, 0.20)], 0.46, "RF_Galv", T(0, 0, z) @ _yz(), ch=0.004)
    p.cyl((0, 0, z + 0.18), (0, 0, z + 0.34), 0.16, "RF_Galv", 28)
    p.part("Cowl", (0, 0, z + 0.34))
    for k in range(20):
        a = k * 2 * math.pi / 20
        rs = []
        for i in range(8):
            t = i / 7
            r = 0.165 + 0.085 * math.sin(math.pi * (0.10 + 0.86 * t))
            zz = z + 0.35 + 0.30 * t
            a2 = a + 0.32
            rs.append([(r * math.cos(a), r * math.sin(a), zz), ((r - 0.035) * math.cos(a2), (r - 0.035) * math.sin(a2), zz),
                       ((r - 0.037) * math.cos(a2), (r - 0.037) * math.sin(a2), zz), ((r - 0.003) * math.cos(a), (r - 0.003) * math.sin(a), zz)])
        p.rings(rs, "RF_Galv")
    p.lathe([(0.19, z + 0.645), (0.19, z + 0.655), (0.10, z + 0.685), (0.02, z + 0.695)], "RF_Galv", 28)
    p.cyl((0, 0, z + 0.34), (0, 0, z + 0.36), 0.17, "RF_Galv", 28)
    p.body()
    p.anims = {"Turn": {"Cowl": [(0, 0), (3, 360)]}}


@piece("RF_P_Fan", (1, 1), "roofprop")
def _(p):
    """Ceiling fan on a long rod from the purlins (a cell of the slope's fourth row), slow in the tropical heat."""
    top = Z0 + 3.5 * TAN
    z = 0.52
    p.cyl((0, 0, z + 0.10), (0, 0, top), 0.014, "RF_Steel", 12, ch=0)
    p.lathe([(0.016, top - 0.12), (0.055, top - 0.06), (0.060, top - 0.01)], "RF_Sage", 20)
    p.lathe([(0.016, z + 0.17), (0.05, z + 0.13), (0.055, z + 0.10)], "RF_Sage", 20)
    p.part("Blades", (0, 0, z))
    p.lathe([(0.0, z - 0.075), (0.05, z - 0.07), (0.105, z - 0.04), (0.115, z + 0.02), (0.10, z + 0.075), (0.045, z + 0.10), (0.0, z + 0.10)], "RF_Graphite", 32)
    for k in range(3):
        with p.at(T(0, 0, z) @ R(0, 0, 120 * k)):
            p.box((0.17, 0, 0.0), (0.18, 0.05, 0.008), "RF_Steel", 0.002)
            p.bolts([(0.21 + i * 0.03, j, 0.004) for i in range(2) for j in (-0.013, 0.013)], (0, 0, 1), 0.006)
            p.box((0.52, 0, 0.006), (0.62, 0.135, 0.009), "RF_Teak", 0.003, rot=(11, 0, 0))
    p.body()
    p.anims = {"Turn": {"Blades": [(0, 0), (1.5, 360)]}}


@piece("RF_P_Crane", (1, 8), "roofprop")
def _(p):
    """Travelling beam across the hall under the open roof, hoist and hook; hangs from level 1, turned across the hall."""
    G = "RF_Sage"
    zb = 0.46
    for s in (-1, 1):                                               # runway rails and end trucks
        y = s * 3.86
        p.ibeam((-0.5, y, zb + 0.20), (0.5, y, zb + 0.20), 0.10, 0.16, G, 0.008, 0.010)
        p.box((0, y, zb + 0.065), (0.62, 0.16, 0.09), "RF_Graphite", 0.008)
        for x in (-0.22, 0.22):
            p.cyl((x, y - 0.075, zb + 0.115), (x, y - 0.045, zb + 0.115), 0.05, "RF_Steel", 18)
            p.cyl((x, y + 0.045, zb + 0.115), (x, y + 0.075, zb + 0.115), 0.05, "RF_Steel", 18)
    with p.structure():
        for x in (-0.16, 0.16):
            p.ibeam((x, -3.80, zb - 0.09), (x, 3.80, zb - 0.09), 0.11, 0.22, G, 0.009, 0.012)
    p.sheet((-0.218, 0.9, zb - 0.09), (0.40, 0.13), (-90, 0), "RF_Labels", atlas.label("plate2"))
    drag_chain(p, [(0.30, -3.5, zb - 0.02), (0.30, -2.0, zb - 0.02), (0.30, -0.9, zb - 0.02)], 0.06, 0.03)
    p.part("Hoist", (0, 0.4, zb))
    y = 0.4
    p.box((0, y, zb + 0.045), (0.46, 0.44, 0.03), "RF_Graphite", 0.004)
    for x in (-0.16, 0.16):
        for dy in (-0.16, 0.16):
            p.cyl((x - 0.02, y + dy, zb + 0.055), (x + 0.02, y + dy, zb + 0.055), 0.038, "RF_Steel", 16)
    p.cyl((0, y - 0.18, zb + 0.14), (0, y + 0.18, zb + 0.14), 0.085, "RF_Graphite", 26)
    p.box((0, y + 0.24, zb + 0.13), (0.20, 0.14, 0.18), "RF_Graphite", 0.008)
    p.cyl((0, y - 0.30, zb + 0.14), (0, y - 0.18, zb + 0.14), 0.07, "RF_Cream", 22, ch=0.008)
    for x in (-0.035, 0.035):
        p.tube([(x, y, zb + 0.10), (x, y, zb - 0.52)], 0.005, "RF_Dark", 6, bend=0)
    p.box((0, y, zb - 0.57), (0.13, 0.08, 0.14), "RF_Graphite", 0.012)
    p.tube([(0, y, zb - 0.64), (0, y, zb - 0.69), (0.045, y, zb - 0.735), (0.035, y, zb - 0.79), (-0.015, y, zb - 0.805), (-0.05, y, zb - 0.765)], 0.014, "RF_Steel", 10)
    p.body()
    p.anims = {"Travel": {"Hoist:y": [(0, 0), (3, 0), (7, -1.9), (10, -1.9), (15, 1.2), (17, 1.2), (20, 0)]}}
