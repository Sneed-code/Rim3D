"""Shapes the big places are built from: bevelled plates, stacked plating, swept ribs, tube letters, the Concord's orbit star.

Everything draws into a kit.Mesh. A "face frame" (o, u, w) says where a flat drawing lies: point (a, b) of the drawing is
o + a*u + b*w and the plate grows along u x w, towards whoever looks at it.
"""
import json
import math
import os
import random

import venue_cloth
from kit import Mesh  # noqa: F401  (the place files take it from here)
from commons_kit import bevel_box
from landmarks import lathe  # noqa: F401

TAU = 2 * math.pi
X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)


def add(a, b, s=1.0):
    return tuple(p + q * s for p, q in zip(a, b))


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(a):
    n = math.sqrt(sum(q * q for q in a)) or 1
    return tuple(q / n for q in a)


def front(y, x=0.0, z=0.0):
    """Drawing on a wall that looks along -Y."""
    return (x, y, z), X, Z


def left(x, y=0.0, z=0.0):
    """On a wall that looks along -X; the drawing's first axis runs to -Y."""
    return (x, y, z), (0, -1, 0), Z


def right(x, y=0.0, z=0.0):
    return (x, y, z), Y, Z


def flat(z, x=0.0, y=0.0):
    """Lying on the ground, seen from above."""
    return (x, y, z), X, Y


def at(fr, a, b, d=0.0):
    o, u, w = fr
    return add(add(add(o, u, a), w, b), cross(u, w), d)


def rect(x0, x1, z0, z1, cut=0.0, corners="abcd"):
    """Oblong with corners cut at 45 degrees; a b c d are lower left, lower right, upper right, upper left."""
    out = []
    for k, (x, z, sx, sz) in enumerate(((x0, z0, 1, 1), (x1, z0, -1, 1), (x1, z1, -1, -1), (x0, z1, 1, -1))):
        c = cut if "abcd"[k] in corners else 0
        p = [(x, z + sz * c), (x + sx * c, z)] if c else [(x, z)]
        out += p if k % 2 == 0 else p[::-1]
    return out


def inset(pts, b):
    n = len(pts)
    out = []
    for i in range(n):
        a, p, c = pts[i - 1], pts[i], pts[(i + 1) % n]
        d1, d2 = unit((p[0] - a[0], p[1] - a[1])), unit((c[0] - p[0], c[1] - p[1]))
        n1, n2 = (-d1[1], d1[0]), (-d2[1], d2[0])
        k = max(.35, 1 + n1[0] * n2[0] + n1[1] * n2[1])
        out.append((p[0] + b * (n1[0] + n2[0]) / k, p[1] + b * (n1[1] + n2[1]) / k))
    return out


def slab(m, fr, pts, t, mat, b=.012, d=0.0, edge=None, col=(1, 1, 1), fan=False):
    """A plate t thick with a bevelled front edge; its back lies d in front of the drawing. pts run counter-clockwise. A shape
    that isn't convex is filled from its middle (fan)."""
    b = min(b, t * .8)
    n = len(pts)
    back = [at(fr, *p, d) for p in pts]
    mid = [at(fr, *p, d + t - b) for p in pts]
    top = [at(fr, *p, d + t) for p in inset(pts, b)]
    for i in range(n):
        j = (i + 1) % n
        m.face([back[i], back[j], mid[j], mid[i]], mat, col)
        m.face([mid[i], mid[j], top[j], top[i]], edge or mat, col)
    if fan:
        c = tuple(sum(p[k] for p in top) / n for k in range(3))
        for i in range(n):
            m.face([top[i], top[(i + 1) % n], c], mat, col)
    else:
        m.face(top, mat, col)


def stud(m, fr, a, b, d, r=.014, mat="VN_STEEL"):
    """A rivet: six-sided, a flat top smaller than its foot."""
    lo = [at(fr, a + r * math.cos(TAU * k / 6), b + r * math.sin(TAU * k / 6), d) for k in range(6)]
    hi = [at(fr, a + .62 * r * math.cos(TAU * k / 6), b + .62 * r * math.sin(TAU * k / 6), d + .55 * r) for k in range(6)]
    for k in range(6):
        m.face([lo[k], lo[(k + 1) % 6], hi[(k + 1) % 6], hi[k]], mat)
    m.face(hi, mat)


def studs(m, fr, x0, x1, z0, z1, d, step=.34, off=.05, **kw):
    """Rivets round a plate, off metres in from its edge."""
    nx, nz = max(1, round((x1 - x0 - 2 * off) / step)), max(1, round((z1 - z0 - 2 * off) / step))
    for i in range(nx + 1):
        x = x0 + off + (x1 - x0 - 2 * off) * i / nx
        stud(m, fr, x, z0 + off, d, **kw)
        stud(m, fr, x, z1 - off, d, **kw)
    for i in range(1, nz):
        z = z0 + off + (z1 - z0 - 2 * off) * i / nz
        stud(m, fr, x0 + off, z, d, **kw)
        stud(m, fr, x1 - off, z, d, **kw)


def plates(m, r, fr, x0, x1, z0, z1, mats, biggest=1.5, gap=.014, deep=(.02, .06), rivets=.35, keep=None):
    """Plating over a dark core: the area is split again and again into plates of different size and height, some with cut
    corners, some smaller with a hatch or slots on them. keep(x, z) false leaves the core bare there."""
    w, h = x1 - x0, z1 - z0
    if w > biggest or h > biggest * 1.5:
        s = r.uniform(.36, .64)
        if w * 1.4 > h:
            c = x0 + w * s
            a, b = (x0, c, z0, z1), (c, x1, z0, z1)
        else:
            c = z0 + h * s
            a, b = (x0, x1, z0, c), (x0, x1, c, z1)
        for q in (a, b):
            plates(m, r, fr, *q, mats, biggest, gap, deep, rivets, keep)
        return
    if keep and not keep((x0 + x1) / 2, (z0 + z1) / 2):
        return
    x0, x1, z0, z1 = x0 + gap / 2, x1 - gap / 2, z0 + gap / 2, z1 - gap / 2
    t = r.uniform(*deep)
    mat = r.choices([a for a, _ in mats], [b for _, b in mats])[0]
    if .3 < min(w, h) and w * h < 1.1 and r.random() < .055:  # the plate is off for repair: its frame, the wiring and a box behind it
        for q in (rect(x0, x1, z0, z0 + .03), rect(x0, x1, z1 - .03, z1), rect(x0, x0 + .03, z0, z1), rect(x1 - .03, x1, z0, z1)):
            slab(m, fr, q, .03, "VN_STEEL", .004)
        n = max(3, int(w / .085))
        for i in range(n):
            x, bend = x0 + .05 + (w - .1) * (i + .5) / n, r.uniform(-.05, .05)
            m.tube([at(fr, x, z0 + .02, .012), at(fr, x + bend, z0 + h * .4, .028), at(fr, x - bend * .5, z0 + h * .7, .016), at(fr, x, z1 - .02, .012)], r.choice((.008, .011, .016)), r.choice(("IRON", "VN_STEEL", "VN_DARKM")), 5)
        a, b = x0 + w * r.uniform(.2, .5), z0 + h * r.uniform(.2, .5)
        slab(m, fr, rect(a, a + w * .3, b, b + h * .22), .05, "VN_STEEL", .01)
        return
    cut = min(w, h) * .22 if r.random() < .3 and min(w, h) > .3 else 0
    slab(m, fr, rect(x0, x1, z0, z1, cut, r.choice(("a", "b", "c", "d", "ac", "bd", "cd"))), t, mat, .012)
    if min(w, h) > .42 and r.random() < rivets * 2 and not cut:
        studs(m, fr, x0, x1, z0, z1, t, r.uniform(.24, .4), .045, r=.012)
    k = r.random()
    if min(w, h) > .5 and k < .3:  # a hatch with a handle
        a, b = x0 + w * .22, z0 + h * .25
        slab(m, fr, rect(a, a + w * .5, b, b + h * .42, .05), .014, mat, .008, t)
        slab(m, fr, rect(a + w * .4, a + w * .46, b + h * .14, b + h * .28), .03, "VN_STEEL", .008, t + .014)
    elif min(w, h) > .45 and k < .48:  # vent slots
        for i in range(5):
            z = z0 + h * (.3 + .09 * i)
            slab(m, fr, rect(x0 + w * .25, x1 - w * .25, z, z + h * .045), .012, "DARK", .003, t)
    elif min(w, h) > .3 and k < .60:  # a patch riveted over an old hole
        a, b = x0 + w * r.uniform(.1, .4), z0 + h * r.uniform(.1, .4)
        c, e = a + w * r.uniform(.3, .45), b + h * r.uniform(.25, .45)
        slab(m, fr, rect(a, c, b, e, .03), .009, r.choice((mat, "VN_STEEL", "VN_GREY")), .004, t)
        studs(m, fr, a, c, b, e, t + .009, .14, .025, r=.007)
    elif min(w, h) > .4 and k < .68:  # a pressed groove round the middle
        for q in (rect(x0 + w * .15, x1 - w * .15, z0 + h * .15, z0 + h * .15 + .012), rect(x0 + w * .15, x1 - w * .15, z1 - h * .15, z1 - h * .15 + .012),
                  rect(x0 + w * .15, x0 + w * .15 + .012, z0 + h * .15, z1 - h * .15), rect(x1 - w * .15, x1 - w * .15 + .012, z0 + h * .15, z1 - h * .15)):
            slab(m, fr, q, .004, "DARK", .001, t)
    elif w > .5 and h > .4 and k < .75:  # the yard's own numbering
        text = r.choice(("C4", "07", "B2", "H9", "31", "K5"))
        tube_text(m, fr, text, x0 + w * .16, z0 + h * .62, min(.2, h * .2), "DARK", .009, t + .002, n=3)


def block(m, x0, x1, y0, y1, z0, z1, mat, b=.02):
    bevel_box(m, x0, x1, y0, y1, z0, z1, mat, min(b, .45 * min(x1 - x0, y1 - y0, z1 - z0)))


def prism(m, pts, z0, z1, mat, b=.02, base=None):
    """Upright block over a plan drawing (counter-clockwise from above)."""
    slab(m, flat(z0), pts, z1 - z0, mat, b)
    if base:
        m.face([(x, y, z0) for x, y in pts][::-1], base)


def sweep(m, path, size, mat, x=0.0, chamfer=.3, joints=0):
    """Beam along a path in the Y-Z plane; size gives (width, depth) at each point. Eight-sided."""
    rings = []
    for i, (y, z) in enumerate(path):
        a, c = path[max(0, i - 1)], path[min(len(path) - 1, i + 1)]
        ty, tz = unit((c[0] - a[0], c[1] - a[1]))
        w, h = size[i][0] / 2, size[i][1] / 2
        k = chamfer * min(w, h) * 2
        sec = [(-w + k, -h), (w - k, -h), (w, -h + k), (w, h - k), (w - k, h), (-w + k, h), (-w, h - k), (-w, -h + k)]
        rings.append([(x + p, y + tz * q * -1, z + ty * q) for p, q in sec])
    for a, b in zip(rings, rings[1:]):
        for k in range(8):
            q = (k + 1) % 8
            m.face([a[k], b[k], b[q], a[q]], mat)
    m.face(rings[0], mat)
    m.face(rings[-1][::-1], mat)
    return rings


STAR = [(0, 1.30), (-.15, .15), (-.66, 0), (-.15, -.15), (0, -1.55), (.15, -.15), (.66, 0), (.15, .15)]


_emblem = {}


def emblem(m, fr, x, z, R, d=0.0, kind="free"):
    """The Concord's emblem, tools/imperial/emblem.py's one drawing (imperial-style.md, "Emblems"); R: the ring's outer radius. The star reaches 1.3 R up
    and 1.55 R down. kind: "free" cut out, "medal" on an engraved disc 1.72 R wide, "cloth" woven. Its fine work is in the picture (emblem.json has the shape)."""
    if not _emblem:
        _emblem.update(json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "emblem.json"))))
    shape = _emblem["small" if kind == "free" and R < .3 else kind]
    v, b, k = shape["v"], len(m.v), m.mat({"free": "VN_EMBLEM", "medal": "VN_MEDAL", "cloth": "VN_EMBLEMCLOTH"}[kind])
    places = []
    for i in range(0, len(v), 3):
        m.v.append(at(fr, x + R * v[i], z + R * v[i + 1], d + R * max(0.0, v[i + 2])))
        places.append((v[i] / 3.6 + .5, v[i + 1] / 3.6 + .5))
    for f in shape["f"]:
        m.f.append(tuple(b + q for q in f))
        m.m.append(k)
        m.c.append((1, 1, 1))
        m.uv.append([places[q] for q in f])
        m.smooth.append(True)


_put_emblem = emblem  # cloth_panel has a switch of the same name


def star(m, fr, x, z, s, t=.03, mat="VN_GOLD", d=0.0, ring=True):
    """The emblem where a star of half height s fits. Too small to read it, a round gold boss stands there instead."""
    if s < .16:
        n = 10
        slab(m, fr, [(x + .62 * s * math.cos(TAU * k / n), z + .62 * s * math.sin(TAU * k / n)) for k in range(n)], t, mat, t * .5, d)
        return
    emblem(m, fr, x, z + .1 * s, .78 * s, d, "cloth" if mat == "VN_CRIMSON" else "free")


# Letters as signmakers bend them: tubes along strokes, on a grid 4 wide and 6 high.
TUBES = {"H": [[(0, 0), (0, 6)], [(4, 0), (4, 6)], [(0, 3), (4, 3)]], "A": [[(0, 0), (0, 4.5), (1.3, 6), (2.7, 6), (4, 4.5), (4, 0)], [(0, 2.4), (4, 2.4)]],
         "R": [[(0, 0), (0, 6), (3, 6), (4, 5.1), (4, 3.8), (3, 3), (0, 3)], [(2, 3), (4, 0)]],
         "B": [[(0, 0), (0, 6), (3, 6), (3.9, 5.2), (3.9, 3.9), (3, 3.1), (0, 3.1)], [(3, 3.1), (4, 2.2), (4, .9), (3, 0), (0, 0)]],
         "O": [[(1.1, 0), (0, 1.1), (0, 4.9), (1.1, 6), (2.9, 6), (4, 4.9), (4, 1.1), (2.9, 0), (1.1, 0)]],
         "U": [[(0, 6), (0, 1.1), (1.1, 0), (2.9, 0), (4, 1.1), (4, 6)]], "W": [[(0, 6), (.9, 0), (2, 3.6), (3.1, 0), (4, 6)]], "L": [[(0, 6), (0, 0), (4, 0)]],
         "I": [[(2, 0), (2, 6)]], "N": [[(0, 0), (0, 6), (4, 0), (4, 6)]], "T": [[(0, 6), (4, 6)], [(2, 0), (2, 6)]], "E": [[(4, 6), (0, 6), (0, 0), (4, 0)], [(0, 3), (3, 3)]],
         "S": [[(4, 5.2), (3, 6), (1, 6), (0, 5.1), (0, 3.9), (1, 3.1), (3, 2.9), (4, 2.1), (4, .9), (3, 0), (1, 0), (0, .8)]], "K": [[(0, 0), (0, 6)], [(4, 6), (0, 2.8)], [(1.3, 3.7), (4, 0)]],
         "D": [[(0, 0), (0, 6), (2.6, 6), (4, 4.6), (4, 1.4), (2.6, 0), (0, 0)]], "P": [[(0, 0), (0, 6), (3, 6), (4, 5.1), (4, 3.8), (3, 3), (0, 3)]],
         "G": [[(4, 5), (3, 6), (1.1, 6), (0, 4.9), (0, 1.1), (1.1, 0), (3, 0), (4, 1.1), (4, 2.8), (2.4, 2.8)]], "C": [[(4, 5), (3, 6), (1.1, 6), (0, 4.9), (0, 1.1), (1.1, 0), (3, 0), (4, 1)]],
         "0": [[(1.1, 0), (0, 1.1), (0, 4.9), (1.1, 6), (2.9, 6), (4, 4.9), (4, 1.1), (2.9, 0), (1.1, 0)]], "1": [[(1, 4.8), (2, 6), (2, 0)], [(1, 0), (3, 0)]],
         "2": [[(0, 5), (1, 6), (3, 6), (4, 5), (4, 4), (0, 0), (4, 0)]], "3": [[(0, 5.2), (1, 6), (3, 6), (4, 5), (4, 3.9), (3, 3), (1.4, 3)], [(3, 3), (4, 2.1), (4, 1), (3, 0), (1, 0), (0, .8)]],
         "5": [[(4, 6), (.4, 6), (0, 3.3), (1, 3.8), (3, 3.8), (4, 2.9), (4, 1), (3, 0), (1, 0), (0, .8)]], "9": [[(4, 3.9), (3, 2.9), (1, 2.9), (0, 3.9), (0, 5), (1, 6), (3, 6), (4, 5), (4, 3), (2.6, 0)]],
         "4": [[(3, 0), (3, 6), (0, 1.8), (4, 1.8)]], "7": [[(0, 6), (4, 6), (1.4, 0)]], ":": [[(2, 1.4), (2, 1.9)], [(2, 4.1), (2, 4.6)]], "-": [[(.8, 3), (3.2, 3)]]}


def tube_text(m, fr, text, x, z, h, mat, r=.03, d=.08, back=None, n=6):
    """Written from x to the right, z the foot of the letters; back also lays a wider dark trough behind every stroke."""
    s = h / 6
    for ch in text:
        for stroke in TUBES.get(ch, ()):
            pts = [(x + s * a, z + s * b) for a, b in stroke]
            m.tube([at(fr, a, b, d) for a, b in pts], r, mat, n)
            if back:
                for p, q in zip(pts, pts[1:]):
                    e = unit((q[0] - p[0], q[1] - p[1]))
                    k = (-e[1], e[0])
                    w = max(2.6 * r, .1 * h)
                    p2, q2 = add(p, e, -w), add(q, e, w)
                    slab(m, fr, [add(p2, k, -w), add(q2, k, -w), add(q2, k, w), add(p2, k, w)], d * .55, back, .012)
        x += s * (5.5 if ch != " " else 3.5)
    return x


def text_wide(text, h):
    return sum(h / 6 * (5.5 if ch != " " else 3.5) for ch in text) - 1.5 * h / 6


def next_room(m):
    """Number of the next room behind this piece's windows, 1 to 7: each has its own look, and one in four is softly lit (materials.lit_window)."""
    m.rooms = getattr(m, "rooms", 0) + 1
    return (m.rooms - 1) % 7 + 1


def pane(m, fr, x0, x1, z0, z1, d=0.0, mat="LITWIN", room=None):
    """Window glass with a room behind it; LITWIN wants metres from the middle and from the floor, and the room's number times eight added.
    Panes of one window share a room: pass its number."""
    c = (x0 + x1) / 2 - 8 * ((next_room(m) if room is None else room) if mat == "LITWIN" else 0)
    m.face([at(fr, x0, z0, d), at(fr, x1, z0, d), at(fr, x1, z1, d), at(fr, x0, z1, d)], mat, uv=[(x0 - c, .7), (x1 - c, .7), (x1 - c, .7 + z1 - z0), (x0 - c, .7 + z1 - z0)])


def lit_door(m, fr, x, w, h, d=0.0, frame="VN_BONE", leaf="VN_GREY", cut=.3, way=False):
    """Double door set in a deep casing with cut upper corners: three panes a leaf, kick plates, handles, a lamp slot above."""
    a, room = w / 2, next_room(m)
    path = [(-a, 0), (-a, h - cut), (-a + cut, h), (a - cut, h), (a, h - cut), (a, 0)]
    out = [(-a - .2, 0), (-a - .2, h - cut + .08), (-a + cut - .08, h + .2), (a - cut + .08, h + .2), (a + .2, h - cut + .08), (a + .2, 0)]
    for i in range(5):
        q = [path[i], out[i], out[i + 1], path[i + 1]]
        slab(m, fr, [(x + p, z) for p, z in q[::-1]], .2, frame, .035, d)
        slab(m, fr, [(x + p * .97, z * .985) for p, z in (path[i + 1], out[i + 1], out[i], path[i])][::1], .02, "VN_GOLD", .005, d + .2) if i in (1, 3) else None
    for s in (() if way else (-1, 1)):  # way: an open doorway, its leaves slid into the wall
        x0, x1 = sorted((x + s * .012, x + s * a))
        top = h - cut * 1.05
        slab(m, fr, rect(x0, x1, .03, top), .05, leaf, .012, d)
        pw = x1 - x0
        for k, (z0, z1) in enumerate(((.95, 1.5), (1.56, 2.1), (2.16, top - .1))):
            if z1 - z0 > .15:
                pane(m, fr, x0 + pw * .16, x1 - pw * .16, z0, z1, d + .054, room=room)
                for q in (rect(x0 + pw * .1, x0 + pw * .16, z0 - .03, z1 + .03), rect(x1 - pw * .16, x1 - pw * .1, z0 - .03, z1 + .03), rect(x0 + pw * .1, x1 - pw * .1, z0 - .05, z0), rect(x0 + pw * .1, x1 - pw * .1, z1, z1 + .05)):
                    slab(m, fr, q, .035, "VN_STEEL", .008, d + .05)
        slab(m, fr, rect(x0 + .05, x1 - .05, .08, .38), .014, "VN_STEEL", .004, d + .05)
        hx = x + s * .1
        m.tube([at(fr, hx, .85, d + .05), at(fr, hx, .85, d + .12), at(fr, hx, 1.25, d + .12), at(fr, hx, 1.25, d + .05)], .014, "RAILBRASS", 6)
    import venue_lamps
    venue_lamps.tube(m, fr, x - a + cut, x + a - cut, h + .065, d + .2, .05)


def bulkhead_lamp(m, fr, a, b, d, mat=None, s=1.0):
    """Oval ship's lamp in a cast guard."""
    import venue_lamps
    venue_lamps.bulkhead(m, fr, a, b, d, s)


def pipe_run(m, r, fr, x0, x1, z, d=.07, rad=.03, mat="PIPE", step=1.1):
    m.tube([at(fr, x0, z, d), at(fr, x1, z, d)], rad, mat, 7)
    n = max(1, int((x1 - x0) / step))
    for i in range(n):
        x = x0 + (x1 - x0) * (i + .5) / n
        slab(m, fr, rect(x - .025, x + .025, z - rad * 1.6, z + rad * 1.6), d + rad * 1.2, "VN_STEEL", .006)


def between(m, start, fn):
    """Moves everything added since `start` (a vertex count) with fn(x, y, z)."""
    m.v[start:] = [tuple(fn(*p)) for p in m.v[start:]]


def hull(m, pts, z0, z1):
    """One solid shape of the piece, by hand: a plan drawing (convex) from z0 to z1. A piece with any hull gets only these; hull(m, [], 0, 0)
    alone means nobody bumps into it. The measured shapes of the export would shut gates and passages."""
    if not hasattr(m, "hulls"):
        m.hulls = []
    if pts:
        m.hulls.append([round(c, 2) for z in (z0, z1) for x, y in pts for c in (x, y, z)])


def oblong_hull(m, x0, x1, y0, y1, z0, z1):
    hull(m, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], z0, z1)


def turn_about(deg, x=0.0, y=0.0):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return lambda px, py, pz: (x + c * (px - x) - s * (py - y), y + s * (px - x) + c * (py - y), pz)


def cloth_panel(m, fr, x0, x1, z0, z1, mat="VN_CRIMSON", emblem=True, d=.1, seed=1, col=(1, 1, 1)):
    """Cloth stretched between two metal rails, laced to them; its folds are a simulated sheet's (venue_cloth.py). Never a fringe."""
    w, h = x1 - x0, z1 - z0
    lie = lambda u, v: venue_cloth.fold("laced", u, v, seed % 2 == 0)

    def p(u, v):
        a, o, b = lie(u, v)
        return at(fr, x0 + w * u + a * w / 1.4, z0 + h * v + b * h / 3.2, d + .012 - o)
    first = len(m.c)
    m.grid(p, 36, 56, mat, col)
    venue_cloth.soil(m, first, 36, 56, "laced", seed, seed % 2 == 0)
    for e in (0, 1):  # turned hems with their seam
        m.tube([tuple(p(e, v / 28)) for v in range(29)], .007, mat, 5)
        m.tube([tuple(p(abs(e - .035), v / 28)) for v in range(29)], .0035, "ROPE", 3)
    for z in (z0 - .05, z1 + .05):
        m.tube([at(fr, x0 - .12, z, d), at(fr, x1 + .12, z, d)], .035, "VN_GOLD", 10)
        for x in (x0 - .12, x1 + .12):
            m.ball(*at(fr, x, z, d), .05, .05, .05, "VN_GOLD", 8, 6)
        for x in (x0 + .12, x1 - .12):  # brackets into the wall
            slab(m, fr, rect(x - .03, x + .03, z - .05, z + .05), d + .02, "VN_STEEL", .008)
        n = int(w / .16)
        for i in range(n):  # lacing
            x = x0 + w * (i + .5) / n
            e = z0 if z < z0 else z1
            m.tube([at(fr, x, e, d), at(fr, x + .02, z + (.04 if z < z0 else -.04), d + .035)], .006, "ROPE", 4)
    if emblem:
        s = min(w * .52, h * .22)
        k = len(m.v)
        cx, cz = (x0 + x1) / 2, (z0 + z1) / 2 + .16 * s
        _put_emblem(m, fr, cx, cz, .86 * s, d + .018, "cloth")
        o, ex, ez = fr
        out = (at(fr, 0, 0, 1)[0] - o[0], at(fr, 0, 0, 1)[1] - o[1], at(fr, 0, 0, 1)[2] - o[2])
        for i in range(k, len(m.v)):  # woven in: it lies in the same folds
            q = [m.v[i][c] - o[c] for c in range(3)]
            x, z = sum(q[c] * ex[c] for c in range(3)), sum(q[c] * ez[c] for c in range(3))
            f = -lie((x - x0) / w, (z - z0) / h)[1]
            m.v[i] = tuple(m.v[i][c] + out[c] * f for c in range(3))


def crate(m, r, x, y, z, w, d, h, mat="VN_GREY"):
    """Strong box with corner posts, ribs, latches."""
    block(m, x - w / 2 + .02, x + w / 2 - .02, y - d / 2 + .02, y + d / 2 - .02, z + .03, z + h - .02, mat, .015)
    for sx in (-1, 1):
        for sy in (-1, 1):
            cx, cy = x + sx * (w / 2 - .04), y + sy * (d / 2 - .04)
            block(m, cx - .04, cx + .04, cy - .04, cy + .04, z, z + h, "VN_DARKM", .012)
    for fr, ww in ((front(y - d / 2 + .02, x), w), (((x, y + d / 2 - .02, 0), (-1, 0, 0), Z), w), (left(x - w / 2 + .02, y), d), (right(x + w / 2 - .02, y), d)):
        for k in (-1, 0, 1):
            slab(m, fr, rect(k * ww * .27 - .025, k * ww * .27 + .025, z + .08, z + h - .1), .02, mat, .008)
        slab(m, fr, rect(-ww / 2 + .1, ww / 2 - .1, z + h * .72, z + h * .75), .008, "DARK", .002)
        for k in (-1, 1):
            slab(m, fr, rect(k * ww * .14 - .035, k * ww * .14 + .035, z + h * .66, z + h * .82, .012), .035, "VN_STEEL", .008)


def downpipe(m, fr, x, z0, z1, d=.0, mat="VN_STEEL"):
    """Rain pipe: hopper head under the ledge, clamps, a joint, a shoe that kicks out at the foot."""
    q = d + .1
    slab(m, fr, [(x - .06, z1 - .3), (x + .06, z1 - .3), (x + .13, z1 - .12), (x + .13, z1), (x - .13, z1), (x - .13, z1 - .12)], .2, mat, .015, d)
    m.tube([at(fr, x, z1 - .28, q), at(fr, x, z0 + .2, q), at(fr, x, z0 + .08, q + .06), at(fr, x, z0 + .03, q + .17)], .045, mat, 8)
    n = max(2, int((z1 - z0) / 1.3))
    for i in range(n):
        z = z0 + .35 + (z1 - z0 - .8) * i / (n - 1)
        slab(m, fr, rect(x - .085, x + .085, z - .02, z + .02), .16, "IRON", .005, d)


def conduits(m, r, fr, x0, x1, z, d=.0, n=3, drop=None):
    """A tray of thin pipes along a wall with brackets, a junction box, and one that drops to a lower height."""
    for i in range(n):
        q = (.012, .018, .024)[i % 3]
        m.tube([at(fr, x0, z + .06 * i, d + .05), at(fr, x1, z + .06 * i, d + .05)], q, ("IRON", "VN_STEEL")[i % 2], 6)
    k = max(1, int((x1 - x0) / .9))
    for i in range(k):
        x = x0 + (x1 - x0) * (i + .5) / k
        slab(m, fr, rect(x - .015, x + .015, z - .05, z + .06 * n), .075, "VN_STEEL", .004, d)
    x = x0 + (x1 - x0) * r.uniform(.25, .75)
    slab(m, fr, rect(x - .12, x + .12, z - .16, z + .12, .02), .11, "VN_GREY", .012, d)
    studs(m, fr, x - .12, x + .12, z - .16, z + .12, d + .11, .2, .025, r=.008)
    if drop is not None:
        m.tube([at(fr, x, z - .15, d + .05), at(fr, x, drop, d + .05)], .016, "IRON", 6)
        slab(m, fr, rect(x - .07, x + .07, drop - .18, drop), .09, "VN_STEEL", .01, d)


def camera(m, fr, x, z, d=.0, s=1):
    """Watch camera on an arm, looking down along the wall."""
    slab(m, fr, rect(x - .06, x + .06, z - .08, z + .08), .03, "VN_STEEL", .006, d)
    m.tube([at(fr, x, z, d + .02), at(fr, x, z + .04, d + .26), at(fr, x, z - .05, d + .3)], .016, "VN_STEEL", 6)
    a = (x + s * .22, z - .2, d + .5)
    m.tube([at(fr, x - s * .05, z - .06, d + .24), at(fr, *a)], .058, "VN_GREY", 8)
    m.tube([at(fr, x - s * .07, z - .015, d + .23), at(fr, a[0] + s * .04, a[1] + .045, a[2] + .04)], .045, "VN_WHITE", 6)
    m.tube([at(fr, *a), at(fr, a[0] + s * .02, a[1] - .012, a[2] + .02)], .034, "VN_NEONBLUE", 8)


def feed(m, fr, x0, x1, z0, z1, d, view, r=None):
    """A lamp screen with the arena's feed on it (VN_SCREEN, venue_broadcast.py; a video can take that slot's picture): the glass sunk in a
    bolted steel frame, corner plates, a rain hood, a service hatch and its cables. view: WIDE, TALL or CARD."""
    import venue_broadcast
    r = r or random.Random(5)
    m.face([at(fr, *q, d) for q in ((x0, z0), (x1, z0), (x1, z1), (x0, z1))], "VN_SCREEN", uv=[venue_broadcast.uv(view, u, v) for u, v in ((0, 0), (1, 0), (1, 1), (0, 1))])
    b = .11
    for q in ((x0 - b, x1 + b, z0 - b, z0), (x0 - b, x1 + b, z1, z1 + b), (x0 - b, x0, z0, z1), (x1, x1 + b, z0, z1)):
        slab(m, fr, rect(*q), .075, "VN_DARKM", .014, d - .02)
        long = q[1] - q[0] > q[3] - q[2]
        n = max(2, int(max(q[1] - q[0], q[3] - q[2]) / .42))
        for i in range(n):
            t = (i + .5) / n
            stud(m, fr, q[0] + (q[1] - q[0]) * (t if long else .5), q[2] + (q[3] - q[2]) * (.5 if long else t), d + .055, .017)
    for sx, x in ((-1, x0), (1, x1)):
        for sz, z in ((-1, z0), (1, z1)):  # gusset plates over the corners, one of them a later repair
            c = .26
            pts = [(x + sx * .13, z + sz * .13), (x - sx * c, z + sz * .13), (x - sx * c, z + sz * .02), (x - sx * .02, z - sz * c), (x + sx * .13, z - sz * c)]
            pts = pts if sx * sz < 0 else pts[::-1]
            slab(m, fr, pts, .02, "RUST" if (sx, sz) == (1, -1) else "VN_STEEL", .005, d + .055)
            for p, q in ((.07, .07), (-.18, .07), (.07, -.18)):
                stud(m, fr, x + sx * p, z + sz * q, d + .075, .016)
    slab(m, fr, rect(x0 - .16, x1 + .16, z1 + b, z1 + b + .03), .32, "VN_GREY", .008, d - .02)  # the hood
    for i in range(5):
        x = x0 + (x1 - x0) * i / 4
        slab(m, fr, rect(x - .012, x + .012, z1 + b - .07, z1 + b), .26, "VN_STEEL", .004, d)
    x = x0 + (x1 - x0) * .3
    slab(m, fr, rect(x, x + .42, z0 - b - .02, z0 - .02, .02), .03, "VN_GREY", .006, d + .055)
    m.tube([at(fr, x + .3, z0 - .07, d + .085), at(fr, x + .3, z0 - .07, d + .11), at(fr, x + .38, z0 - .07, d + .11), at(fr, x + .38, z0 - .07, d + .085)], .006, "VN_STEEL", 5)
    for k in range(3):
        a = x1 - .5 - .07 * k
        m.tube([at(fr, a, z0 - b, d + .02), at(fr, a + .02, z0 - b - .12 - .04 * k, d + .05), at(fr, a - .2 - .1 * k, z0 - b - .1, d - .02)], .013, "CABLE", 6)
