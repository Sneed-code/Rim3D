"""Hair, brows and lashes of a town child: thin tapered ribbons grown from the head by rule (docs/design/town-children.md)."""
import numpy as np
from mathutils import Vector


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


class Head:
    def __init__(self, skin_points, eyes, neck_z):
        head = skin_points[skin_points[:, 2] > neck_z]
        self.top = head[:, 2].max()
        self.eye_z = np.mean([e[:, 2].mean() for e in eyes])
        self.r = (self.top - self.eye_z)
        crown = head[head[:, 2] > self.eye_z]
        self.c = np.array([0.0, 0.5 * (crown[:, 1].min() + crown[:, 1].max()), self.eye_z + 0.12 * self.r])
        self.half = 0.5 * (crown[:, 1].max() - crown[:, 1].min())

    def scalp(self, p):
        """1 where hair grows, 0 where it doesn't, with a soft line between: high on the brow, down before the ears, low on the nape."""
        d = p - self.c
        around = np.arctan2(np.abs(d[..., 0]), -d[..., 1])  # 0 at the front, pi at the back
        line = np.interp(around, [0, 0.55, 0.95, 1.25, 1.55, 1.9, 2.4, np.pi], [0.62, 0.58, 0.36, -0.02, -0.12, -0.42, -0.78, -0.86])
        return np.clip((d[..., 2] / self.r - line) / 0.17 + 0.4, 0, 1)


def ribbons(paths, out, wide, tip=0.25):
    """Points, faces and uvs of tapered ribbons along `paths` (n, k, 3), lying flat against the directions `out` (n, k, 3)."""
    n, k, _ = paths.shape
    along = unit(np.gradient(paths, axis=1))
    side = unit(np.cross(along, out))
    share = np.linspace(0, 1, k)
    w = (0.5 * np.asarray(wide).reshape(-1, 1) * np.where(share < 0.15, 0.7 + 2 * share, 1 - (1 - tip) * ((share - 0.15) / 0.85) ** 1.6))[..., None]
    points = np.stack([paths - side * w, paths + side * w], 2).reshape(-1, 3)
    base = (np.arange(n)[:, None] * k + np.arange(k - 1)[None]).ravel() * 2
    faces = np.stack([base, base + 1, base + 3, base + 2], 1)
    return points, faces, share


def roots(points, faces, normals, head, count, rng, crown=0.0):
    """`crown`: how much thicker it stands on top, where long hair falls away from its parting."""
    tri = np.array([[f[0], f[i], f[i + 1]] for f in faces for i in range(1, len(f) - 1)])
    p = points[tri]
    area = 0.5 * np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1) * head.scalp(p.mean(1))
    area[p[:, :, 2].max(1) < head.c[2] - head.r] = 0
    area *= 1 + crown * np.clip((p.mean(1)[:, 2] - head.c[2]) / head.r - 0.55, 0, 0.4) / 0.4
    pick = rng.choice(len(tri), count, p=area / area.sum())
    a, b = rng.random(count), rng.random(count)
    flip = a + b > 1
    a[flip], b[flip] = 1 - a[flip], 1 - b[flip]
    q = p[pick]
    at = q[:, 0] + a[:, None] * (q[:, 1] - q[:, 0]) + b[:, None] * (q[:, 2] - q[:, 0])
    n = unit(normals[tri[pick]].mean(1))
    return at, n


def grow(at, n, head, skin, style, rng):
    """The paths of the hairs, their outward sides and widths."""
    count = len(at)
    k = 11
    crown = head.c + np.array([0.0, 0.45 * head.half, 0.86 * head.r])
    front = -(at[:, 1] - head.c[1]) / head.half
    high = (at[:, 2] - head.c[2]) / head.r
    jitter = rng.normal(0, 1, (count, 3))
    layer = rng.random(count)
    length = np.full(count, 0.05)
    room = 0.002 + 0.007 * layer
    curl = np.zeros(count)
    tie = head.c + np.array([0.0, head.half * 1.10, 0.38 * head.r])
    if style == "short":
        way = at - crown
        length = 0.040 + 0.018 * rng.random(count) + 0.015 * np.clip(high - 0.4, 0, 1)
        lift, fall = 0.22, 0.22
        way[:, 0] += 0.02 * np.clip(front, 0, 1)
    elif style == "curly":
        way = n + 0.5 * jitter
        length = 0.030 + 0.016 * rng.random(count) + 0.010 * np.clip(high, 0, 1)
        lift, fall, curl = 1.0, 0.0, np.full(count, 0.0055)
        room = 0.001 + 0.022 * layer * np.clip(high + 0.7, 0.25, 1)
    elif style == "bob":
        way = np.stack([np.sign(at[:, 0] - 0.012) * 0.9, 0.35 - 0.2 * front, -0.5 + 0 * front], 1)
        chin = head.c[2] - 1.32 * head.r
        length = np.clip(at[:, 2] - chin, 0.03, None) * 1.12
        fringe = (front > 0.45) & (high > 0.5) & (np.abs(at[:, 0]) < 0.045)
        way[fringe] = np.stack([at[fringe, 0] * 6, -np.ones(fringe.sum()), -0.5 * np.ones(fringe.sum())], 1)
        length[fringe] = np.clip(at[fringe, 2] - (head.eye_z + 0.024), 0.02, None) * 1.35
        lift, fall = 0.10, 0.75
    else:
        way = tie - at
        length = np.linalg.norm(tie - at, axis=1) * 1.12
        lift, fall = 0.02, 0.0
    way = unit(way) + 0.10 * jitter
    p, d = at.copy(), unit(way + lift * n)
    paths, outs = [p - n * 0.0006], [n]
    phase = rng.random(count) * 2 * np.pi
    # Short pieces first: a long one straight out of a round head would run under its skin and leave the parting bare.
    pieces = np.linspace(0.3, 1.4, k - 1)
    pieces /= pieces.sum()
    for i in range(1, k):
        if style == "ponytail":
            d = unit(d * 0.5 + unit(tie - p))
        else:
            d = unit(d + np.array([0, 0, -fall]) * (0.6 if style == "bob" else 0.4))
        p = p + d * (length * pieces[i - 1])[:, None]
        if curl.any():
            a = phase + i * 1.9
            u = unit(np.cross(n, [0.3, 0.2, 0.9]))
            p = p + (np.cos(a)[:, None] * u + np.sin(a)[:, None] * np.cross(n, u)) * curl[:, None]
        o = np.empty_like(p)
        for j in range(count):
            hit, normal, _, _ = skin.find_nearest(Vector(p[j]))
            side = (Vector(p[j]) - hit).dot(normal)
            need = room[j] * min(1.0, i / 3) + 0.0004
            if side < need:
                p[j] = np.array(hit) + np.array(normal) * need
            away = Vector(p[j]) - hit
            o[j] = normal if side < 0.002 else away.normalized()
        outs.append(unit(o))
        paths.append(p.copy())
    wide = rng.uniform(0.0026, 0.0052, count) * (0.8 if style in ("short", "curly") else 1.0)
    groups = [(np.stack(paths, 1), np.stack(outs, 1), wide)]
    if style == "ponytail":
        m, k2 = 420, 10
        a, q = rng.random(m) * 2 * np.pi, np.sqrt(rng.random(m)) * 0.011
        t = np.linspace(0, 1, k2)[None, :, None]
        start = tie + np.stack([np.cos(a) * q, 0 * a, np.sin(a) * q], 1)
        swell = 1 + 1.1 * np.sin(np.pi * np.clip(t * 0.9 + 0.05, 0, 1))
        long = 0.16 * (0.75 + 0.25 * rng.random(m))[:, None, None]
        spine = np.concatenate([0 * t, 0.055 * np.sin(t * 1.9), -(t ** 1.35)], 2) * [1, 1, 1] * np.concatenate([np.ones((m, 1, 1)), np.ones((m, 1, 1)), long], 2)
        tail = tie + (start - tie)[:, None] * swell + spine + [0, 0.004, 0.0]
        side = unit((start - tie)[:, None] * [1, 1, 0.3] + [0, 0.004, 0])
        groups.append((tail, np.repeat(side, k2, 1), rng.uniform(0.003, 0.006, m)))
        # The tie itself, a ring of cloth.
        s = np.linspace(0, 2 * np.pi, 17)
        for turn in range(3):
            ring = tie + np.stack([np.cos(s) * 0.0135, 0.003 * (turn - 1) + 0 * s, np.sin(s) * 0.0135], 1)
            groups.append((ring[None], unit(ring - tie)[None], np.array([0.0045])))
    return groups


def brows(eyes, skin, rng):
    paths, outs = [], []
    for e in eyes:
        c, r = 0.5 * (e.min(0) + e.max(0)), 0.5 * np.ptp(e[:, 0])
        s = np.sign(c[0])
        for _ in range(120):
            t = rng.random()
            x = c[0] + s * (-0.95 + 2.15 * t) * r
            z = c[2] + (1.50 + 0.26 * np.sin(np.pi * (0.8 * t + 0.1)) + rng.normal(0, 0.07) * (1.3 - t)) * r
            path, out = [], []
            for i in range(4):
                hit, normal, _, _ = skin.ray_cast(Vector((x + s * 0.0021 * i, c[1] - 0.06, z + 0.0012 * i * (1 - 1.6 * t))), Vector((0, 1, 0)))
                if hit is None:
                    break
                path.append(np.array(hit) + np.array(normal) * (0.0003 + 0.0003 * i))
                out.append(np.array(normal))
            if len(path) == 4:
                paths.append(path)
                outs.append(out)
    return np.array(paths), np.array(outs), np.full(len(paths), 0.0008)


def lashes(quads, eyes, rng):
    """Along MakeHuman's upper lash strips: from the lid's edge out to the strip's own edge. The lower ones are too fine to draw."""
    paths, outs = [], []
    centres = [0.5 * (e.min(0) + e.max(0)) for e in eyes]
    for q in quads:
        q = np.asarray(q)
        c = min(centres, key=lambda e: np.linalg.norm(q.mean(0) - e))
        if q[:, 2].mean() < c[2]:
            continue
        far = np.linalg.norm(q - c, axis=1)
        k = int(np.argmin([far[i] + far[(i + 1) % 4] for i in range(4)]))
        a, b, d, e = q[k], q[(k + 1) % 4], q[(k + 2) % 4], q[(k + 3) % 4]
        for t in (0.25, 0.75):
            root, end = a + (b - a) * t, e + (d - e) * t
            paths.append([root + (end - root) * s for s in (0, 0.5, 1)])
            outs.append([unit(np.array([0.0, -1.0, 0.4]))] * 3)
    return np.array(paths), np.array(outs), np.full(len(paths), 0.0006)
