"""Lifelike long hair (docs/design/hair-physics.md "Lifelike long hair"): the generator behind the styles in
lifelike_styles.json, grown by grow_lifelike.py. Metres, Blender axes, the body faces -Y.

The older styles comb every strand by itself and pull it a little towards a neighbour. Here the hair is built the way a head
of hair is built:

1. GUIDES. About two thousand locks are combed from the parting over the skull, each strand lifted by the hair that is
   rooted under it (a strand rooted at the parting has crossed fifteen centimetres of other roots by the ear, so it lies on top;
   one rooted at the ear lies on the skin), and then left to hang under real gravity until they rest on neck, shoulders and back.
2. STRANDS. Each drawn strand is blended from the guides round its root. At the root it belongs to all of them, so the crown is
   one smooth sheet; towards the tips it belongs to one only, so the sheet opens into locks. Locks are thick in the middle and
   end in a point, because the strands in them have different lengths.
3. DISORDER, each kind with its own cause: waves a whole lock shares, a slow wander of every strand, strays that cross to the
   next lock, flyaways that stand off the surface, and short fine hairs along the hairline.

Only numpy and Blender's own BVH: it runs in Blender on the PC and as a module in the cloud."""
import math

import numpy as np

DOWN = np.array([0.0, 0.0, -1.0])


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


class SkinField:
    """Distance to the skin on a grid (negative inside), read between the grid's points: millions of lookups a second."""

    def __init__(self, body, low, cell=0.005, band=0.05):
        from mathutils import Vector
        v = body.verts
        lo = np.array([-0.27, v[v[:, 2] > low][:, 1].min() - 0.03, low])
        hi = np.array([0.27, v[v[:, 2] > low][:, 1].max() + 0.05, body.top + 0.05])
        n = np.ceil((hi - lo) / cell).astype(int) + 1
        self.lo, self.cell, self.n = lo, cell, n
        # Coarse first: the fine grid is only measured near the skin.
        d = np.full(n, band, np.float32)
        near = np.zeros(n, bool)
        for p in v[(v[:, 2] > low - band) & (np.abs(v[:, 0]) < 0.32)]:
            a = np.maximum(((p - band * 0.6 - lo) / cell).astype(int), 0)
            b = np.maximum(((p + band * 0.6 - lo) / cell).astype(int) + 1, 0)
            near[a[0]:b[0], a[1]:b[1], a[2]:b[2]] = True
        find = body.bvh.find_nearest
        for i, j, k in np.argwhere(near):
            q = Vector(lo + np.array((i, j, k)) * cell)
            at, nrm, _, dist = find(q)
            d[i, j, k] = dist if (q - at).dot(nrm) >= 0 else -dist
        # Deep inside, where nothing was measured, counts as inside.
        for i in range(n[0]):
            for j in range(n[1]):
                col = d[i, j]
                inside = False
                for k in range(n[2]):
                    if near[i, j, k]:
                        inside = col[k] < 0
                    elif inside:
                        col[k] = -band
        self.d = d

    def pad_ears(self, body):
        """A copy in which the ears are rounded over: hair that is combed past an ear lies across it, and a lock caught behind
        its rim would leave a notch in the hair."""
        v = body.verts
        half = body.skull_r
        ear = v[(np.abs(v[:, 2] - body.skull[2]) < half * 0.7) & (np.abs(v[:, 1] - body.skull[1]) < half * 0.7)]
        tip = ear[np.argmax(np.abs(ear[:, 0] - body.skull[0]))]
        out = abs(tip[0] - body.skull[0]) + 0.002
        ax = [self.lo[i] + np.arange(self.n[i]) * self.cell for i in range(3)]
        X, Y, Z = np.meshgrid(*ax, indexing="ij")
        r = np.array([out, half * 0.72, half * 0.80])
        q = np.stack([X - body.skull[0], Y - tip[1], Z - tip[2]], -1)
        k0 = np.linalg.norm(q / r, axis=-1)
        k1 = np.linalg.norm(q / r ** 2, axis=-1)
        pad = k0 * (k0 - 1) / np.maximum(k1, 1e-6)
        new = object.__new__(SkinField)
        new.lo, new.cell, new.n = self.lo, self.cell, self.n
        # Run together softly: a hard rim over the ear would be a ledge that throws the hair off sideways.
        t = np.clip(0.5 + 0.5 * (pad - self.d) / 0.03, 0, 1)
        new.d = (pad * (1 - t) + self.d * t - 0.03 * t * (1 - t)).astype(np.float32)
        return new

    def look(self, p, gradient=False):
        q = (p - self.lo) / self.cell
        q = np.clip(q, 0.0, self.n - 1.001)
        i = q.astype(np.int32)
        f = (q - i).astype(np.float32)
        ny, nz = self.n[1] * self.n[2], self.n[2]
        flat = i[..., 0] * ny + i[..., 1] * nz + i[..., 2]
        D = self.d.ravel()
        c = [[[D[flat + a * ny + b * nz + e] for e in (0, 1)] for b in (0, 1)] for a in (0, 1)]
        fx, fy, fz = f[..., 0], f[..., 1], f[..., 2]
        z = [[c[a][b][0] * (1 - fz) + c[a][b][1] * fz for b in (0, 1)] for a in (0, 1)]
        y = [z[a][0] * (1 - fy) + z[a][1] * fy for a in (0, 1)]
        out = y[0] * (1 - fx) + y[1] * fx
        if not gradient:
            return out
        gx = y[1] - y[0]
        gy = (z[0][1] - z[0][0]) * (1 - fx) + (z[1][1] - z[1][0]) * fx
        dz = [[c[a][b][1] - c[a][b][0] for b in (0, 1)] for a in (0, 1)]
        gz = (dz[0][0] * (1 - fy) + dz[0][1] * fy) * (1 - fx) + (dz[1][0] * (1 - fy) + dz[1][1] * fy) * fx
        return out, unit(np.stack([gx, gy, gz], -1))

    def push(self, p, clear):
        """p moved out to at least `clear` off the skin."""
        d, g = self.look(p, True)
        return p + g * np.maximum(clear - d, 0.0)[..., None]


def waves(rng, count, size):
    """A smooth random field: `count` plane waves about `size` across; returns f(points) -> (.., 3)."""
    k = unit(rng.normal(size=(3, count, 3))) * (2 * math.pi / size) * rng.uniform(0.6, 1.5, (3, count, 1))
    ph = rng.uniform(0, 2 * math.pi, (3, count))
    return lambda p: np.stack([np.sin(p @ k[a].T + ph[a]).sum(-1) for a in range(3)], -1) / math.sqrt(count / 2)


def scatter(body, S, frame, hairline, count, rng, edge=(0.0, 1.0), part=0.0):
    """Roots inside the hairline, whose edge thins out over about a centimetre and wanders, as a real one does. `edge` picks
    which part of that border (0 the outermost hair, 1 where it is full) the roots come from."""
    v, t = body.verts, body.tris
    a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
    mid = (a + b + c) / 3
    az, el, r = frame(body, mid)
    ok = (el > hairline(az) - 9) & (r < body.skull_r * 1.35) & (mid[:, 2] > body.head[2] - 0.02)
    cross = np.cross(b - a, c - a)
    area = np.where(ok, np.linalg.norm(cross, axis=1), 0)
    field = waves(rng, 14, 0.022)
    roots, normals, fulls = [], [], []
    have = 0
    while have < count:
        m = count * 2
        pick = rng.choice(len(t), m, p=area / area.sum())
        u, w = rng.random((2, m, 1))
        flip = (u + w) > 1
        u, w = np.where(flip, 1 - u, u), np.where(flip, 1 - w, w)
        p = a[pick] + (b[pick] - a[pick]) * u + (c[pick] - a[pick]) * w
        az, el, r = frame(body, p)
        full = np.clip((el - hairline(az) + 2.0 + 1.6 * field(p)[:, 0]) / S["hairline_soft"], 0, 1)
        ear = (np.abs(p[:, 0] - body.skull[0]) > body.skull_r * 0.90) & (el < 20) & (np.abs(az) < 112)
        if edge == (0.0, 1.0):
            keep = rng.random(m) < full ** 1.5
        else:
            keep = (full > edge[0]) & (full < edge[1])
        # The parting is a seam, not a road: hair stands closer there, or the scalp shows as a stripe.
        if part:
            keep &= rng.random(m) < (1 + part * np.exp(-(part_line(body, S, p) / 0.007) ** 2)) / (1 + part)
        keep &= ~ear
        roots.append(p[keep])
        nn = unit(cross[pick][keep])
        nn *= np.sign(np.einsum("ij,ij->i", nn, p[keep] - body.skull))[:, None]
        normals.append(nn)
        fulls.append(full[keep])
        have += int(keep.sum())
    return np.concatenate(roots)[:count], np.concatenate(normals)[:count], np.concatenate(fulls)[:count]


def part_line(body, S, p):
    """How far to one side of the parting a point is (m, + is the body's left): set off the middle, and never straight."""
    y = p[..., 1] - body.skull[1]
    return p[..., 0] - body.skull[0] - S["part_offset"] * smooth(0.09, -0.05, y) - 0.0018 * np.sin(y * 210) - 0.0012 * np.sin(y * 470 + 1)


def comb_guides(body, S, field, frame, roots, normals, rng, segs, h):
    """The locks combed over the skull and down. Returns points (n, segs+1, 3) and how far off the skin each point lies."""
    n = len(roots)
    az, _, _ = frame(body, roots)
    turn_ = np.abs(az)
    x = part_line(body, S, roots)
    side = np.where(np.sign(x) == 0, 1, np.sign(x))
    front = smooth(105, 35, turn_)
    # Which locks fall in front of the shoulder: those from in front of the ear, more on one side than on the other. Whole
    # neighbourhoods go together, so the choice is a smooth field over the scalp, not a coin for each lock.
    share = np.where(side > 0, S["front_left"], S["front_right"])
    drift = waves(rng, 10, 0.09)
    ahead = turn_ + 10 * drift(roots)[:, 0] < 150 * share
    # Where each lock passes the shoulder line, in order round the head so that locks do not cross.
    order = np.where(ahead, np.clip(turn_ / (150 * share), 0, 1), np.clip((180 - turn_) / 90, 0, 1))
    neck_y = body.neck[1]
    aim = np.stack([side * np.where(ahead, 0.046 + 0.066 * order, 0.105 * order ** 1.15 - 0.004),
                    neck_y + np.where(ahead, -0.125 + 0.03 * order, 0.085 - 0.02 * order)], -1)
    aim += rng.normal(0, 0.008, (n, 2)) * np.array([1.0, 0.5])
    shoulder = body.skull[2] - 0.215
    lift = S["lift"] * (0.85 + 0.3 * rng.random(n))
    P = np.zeros((n, segs + 1, 3))
    C = np.zeros((n, segs + 1))
    P[:, 0] = roots
    d = unit(normals * S["rise"] + np.stack([side * 0.6 * front, np.full(n, 0.5), np.full(n, -0.1)], -1))
    p = roots.copy()
    for k in range(1, segs + 1):
        s = k * h
        _, g = field.look(p, True)
        up = (p - body.skull)[:, 2] / body.skull_r
        below = smooth(0.1, -0.9, up)       # 0 on the crown, 1 at the jaw and under it
        # Away from the parting over the top, back past the temple, then down.
        crown = smooth(0.045, -0.015, p[:, 1] - body.skull[1])  # the parting ends at the crown; behind it all hair goes back
        want = np.stack([side * (1.25 * smooth(-0.1, 0.8, up)) * (0.12 + 0.88 * crown), 0.30 + 0.75 * front * smooth(1.0, 0.2, up) * (1 - below),
                         -0.35 - 1.1 * (1 - np.clip(up, 0, 1))], -1)
        want += 0.16 * drift(p)
        want = unit(want - g * np.einsum("ij,ij->i", want, g)[:, None] * (1 - below)[:, None])
        # Under the jaw every lock heads for its own place at the shoulder, and below that hangs straight.
        fall = np.zeros((n, 3))
        fall[:, 2] = -1
        left = np.maximum(p[:, 2] - shoulder, 0.03)
        fall[:, :2] = np.where((p[:, 2] > shoulder)[:, None], np.clip((aim - p[:, :2]) / left[:, None], -1.2, 1.2), 0)
        want = unit(want * (1 - below)[:, None] + unit(fall) * below[:, None])
        turn = 1 - math.exp(-h / S["turn"])
        d = unit(d * (1 - turn) + want * turn)
        # Hair that has passed the widest part of the head falls; it does not fly on over the ear.
        away = np.sign(p[:, 0] - body.skull[0])
        d[:, 0] = away * np.minimum(away * d[:, 0], 0.12 + 0.88 * smooth(0.0, 0.65, up))
        d[:, 2] = np.minimum(d[:, 2], smooth(0.2, 0.7, up) - 0.25 * smooth(0.5, 0.2, up))
        d = unit(d)
        clear = S["skin"] + np.minimum(s * S["layer_rate"], lift)
        q = field.push(p + d * h, clear)
        q = field.push(p + unit(q - p) * h, clear)
        d = unit(q - p)
        p = q
        P[:, k] = p
        C[:, k] = clear
    return P, C, side, ahead


def settle(P, C, field, S, body, ahead, group, rounds=170):
    """Left to hang until it rests: gravity, the combed shape near the scalp, a mild wish to be straight further down, and the
    locks beside it, which it cannot leave on its own. No inertia at all, only the way to the resting shape: a chain
    solved from the top down with inertia whips itself into a tangle."""
    n, m, _ = P.shape
    L = np.linalg.norm(np.diff(P, axis=1), axis=2)
    s = np.arange(m) / (m - 1)
    comb = 0.55 * np.exp(-s * 9)
    stiff = 0.012
    idx, dist = near_guides(P[:, 0], P[:, 0], 7)
    w = np.exp(-(dist / 0.012) ** 2) * (group[idx] == group[:, None])
    w[:, 0] = 0
    w /= np.maximum(w.sum(1, keepdims=True), 1e-6)
    q = P.copy()
    for i in range(rounds):
        fall = 0.0022 if i < rounds * 0.7 else 0.0008
        q[..., 2] -= fall
        dq, gq = field.look(q, True)
        shelf = (dq < C + 0.001) & (gq[..., 2] > 0.25) & (q[..., 2] < body.skull[2] - 0.12)
        q[..., 1] += shelf * np.where(ahead, -1, 1)[:, None] * 0.6 * fall
        q += (P - q) * comb[None, :, None]
        # Its place among its neighbours: their mean way from their roots, so the sheet stays a sheet.
        move = q - P
        mean = np.zeros_like(q)
        for j in range(1, 7):
            mean += w[:, j, None, None] * move[idx[:, j]]
        q += 0.22 * (mean - move) * (w.sum(1) > 0)[:, None, None]
        q[:, 0] = P[:, 0]
        for k in range(1, m):
            e = q[:, k] - q[:, k - 1]
            if k > 2:
                e = unit(e) * (1 - stiff) + stiff * unit(q[:, k - 1] - q[:, k - 2])
            q[:, k] = q[:, k - 1] + unit(e) * L[:, k - 1:k]
        q = field.push(q, C)
        q[:, 0] = P[:, 0]
    return q


def shape_guides(P, C, S, body, field, group, rng, h):
    """The waves whole locks share, on the settled guides: neighbours nearly agree, so it reads as one head of hair."""
    n, m, _ = P.shape
    s = np.arange(m) * h
    # Big locks: every seven or eight guides draw together towards one of them, and wave as one.
    heads = spread(P[:, 0], S["locks"], rng)
    idx, dist = near_guides(P[:, 0], P[heads, 0], 5)
    parent = heads[idx[np.arange(n), np.argmin(dist + (group[heads][idx] != group[:, None]) * 1.0, axis=1)]]
    pull = S["lock_pull"] * smooth(0.10, 0.36, s) * (1 - 0.35 * smooth(0.45, 0.68, s))
    apart = np.linalg.norm(P[parent] - P, axis=2)
    pull = pull[None] * smooth(0.075, 0.035, apart)      # (never across the split at the shoulder)
    P = P + (P[parent] - P) * pull[..., None]
    T = unit(np.gradient(P, axis=1))
    out = unit(np.stack([P[:, :, 0], P[:, :, 1] - body.skull[1], np.zeros((n, m))], -1))
    side = unit(np.cross(T, out))
    f = waves(rng, 8, 0.10)(P[parent, 0])
    phase = 1.9 * f[:, :1] + rng.normal(0, 0.10, (n, 1)) + rng.normal(0, 0.45, n)[parent][:, None]
    period = S["wave_period"] * (1 + 0.05 * f[:, 1:2])
    amp = S["wave"] * (1 + 0.35 * f[:, 2:3]) * smooth(0.10, 0.34, s)[None]
    a = 2 * math.pi * s[None] / period + phase
    W = P + side * (np.sin(a) * amp)[..., None] + out * (0.55 * np.cos(a) * amp)[..., None]
    return field.push(W, np.maximum(C * 0.8, 0.0015))


def near_guides(roots, groots, k=4, chunk=4000):
    idx = np.empty((len(roots), k), np.int32)
    dist = np.empty((len(roots), k), np.float32)
    g = groots.astype(np.float32)
    g2 = (g * g).sum(1)
    for a in range(0, len(roots), chunk):
        r = roots[a:a + chunk].astype(np.float32)
        d2 = (r * r).sum(1)[:, None] + g2[None] - 2 * r @ g.T
        j = np.argpartition(d2, k, axis=1)[:, :k]
        dd = np.take_along_axis(d2, j, 1)
        o = np.argsort(dd, axis=1)
        idx[a:a + chunk] = np.take_along_axis(j, o, 1)
        dist[a:a + chunk] = np.sqrt(np.maximum(np.take_along_axis(dd, o, 1), 0))
    return idx, dist


def noise1(rng, n, m, knots):
    """n smooth random curves of m points with about `knots` bends each, (n, m, 3), size about 1."""
    K = rng.normal(size=(n, knots + 3, 3)).astype(np.float32)
    x = np.linspace(0, knots - 0.001, m)
    i = x.astype(int)
    f = (x - i)[None, :, None].astype(np.float32)
    b = [(1 - f) ** 3 / 6, (3 * f ** 3 - 6 * f ** 2 + 4) / 6, (-3 * f ** 3 + 3 * f ** 2 + 3 * f + 1) / 6, f ** 3 / 6]
    return sum(b[j] * K[:, i + j] for j in range(4)) * 1.5


def dress(S, G, astray, side_of, root_side, roots, normals, full, rng, h, field=None):
    """The drawn strands from the guides G (n, m, 3). Returns points, last point of each, and the binding a film or a game
    needs to move them with the guides: guide ids, weights per point, and each strand's own offset from the blend."""
    n, m = len(roots), G.shape[1]
    s = np.arange(m) * h
    at = G[:, 0].copy()
    at[astray] = 1e3        # nobody follows a lock that hangs over the face
    idx, dist = near_guides(roots, at, 6)
    # Never blend across the parting.
    own = np.where(np.abs(root_side) > S["part_cross"] * np.abs(rng.normal(size=n)), np.sign(root_side), -np.sign(root_side))
    wrong = (np.where(side_of[idx] >= 2, 1, -1) != own[:, None]) & (side_of[idx] != 1)
    order = np.argsort(dist + wrong * 0.05, axis=1)     # (a strand by the parting may fall to either side)
    idx, dist = np.take_along_axis(idx, order, 1), np.take_along_axis(dist, order, 1)
    # (1 is the hair behind the crown, which has no sides. A lock going in front of the shoulder and one going behind it
    # still blend while they lie together; `far` below parts them where they part.)
    sides = np.where(side_of == 1, 0, np.where(side_of >= 2, 1, -1))
    alien = sides[idx] * sides[idx[:, :1]] < 0
    sigma = S["blend_root"] * np.exp(-s / S["blend_fall"]) + 0.0012
    d2 = np.maximum(dist ** 2 - dist[:, :1] ** 2, 0)[:, :, None]
    w = np.exp(-d2 / (2 * sigma[None, None] ** 2)).astype(np.float32)
    w[alien] = 0
    blend = np.zeros((n, m, 3), np.float32)
    first = G[idx[:, 0]].astype(np.float32)
    for j in range(6):
        gj = first if j == 0 else G[idx[:, j]].astype(np.float32)
        far = np.linalg.norm(gj - first, axis=2)
        w[:, j] *= smooth(0.045, 0.02, far)
        # (each guide is carried to the strand's own root, so blending does not bunch the roots)
    w /= w.sum(1, keepdims=True)
    root_g = np.einsum("ij,ijk->ik", w[:, :, 0], G[idx, 0])
    for j in range(6):
        blend += w[:, j, :, None] * (G[idx[:, j]].astype(np.float32))
    # Its place in the lock: spread at the root, drawn in along the length, opening a little again at the ends.
    x = s[None] / 1.0
    tight = S["clump"] * (0.75 + 0.5 * rng.random((n, 1)))
    keep = 1 - np.clip(tight, 0, 0.95) * smooth(0.015, 0.20, x)
    keep = keep * (1 + 0.5 * smooth(0.30, 0.50, x))
    base_off = (roots - root_g)[:, None].astype(np.float32) * keep[..., None].astype(np.float32)
    P = blend + base_off
    # A lock has body: strands sit round its middle, not in a flat ribbon.
    T = unit(np.gradient(first, axis=1))
    ref = np.array([0.31, 0.9, 0.29], np.float32)
    A = unit(np.cross(T, ref))
    B = np.cross(T, A)
    ang, rad = rng.uniform(0, 2 * math.pi, (n, 1)), np.sqrt(rng.random((n, 1)))
    thick = S["lock_radius"] * smooth(0.02, 0.18, x) * (1 - 0.45 * smooth(0.25, 0.52, x))
    twist = ang + 2 * math.pi * x / 0.42 * np.where(rng.random((len(G), 1))[idx[:, 0]] < 0.5, 1, -1)
    P += (A * (np.cos(twist) * rad * thick)[..., None] + B * (np.sin(twist) * rad * thick)[..., None]).astype(np.float32)
    # Disorder. Every strand wanders slowly; a few stray; a few fly.
    grow = smooth(0.01, 0.25, x)[..., None].astype(np.float32)
    P += noise1(rng, n, m, 7) * grow * S["wander"]
    P += noise1(rng, n, m, 24) * grow * S["crimp"]
    kind = rng.random(n)
    stray = kind < S["strays"]
    fly = (kind >= S["strays"]) & (kind < S["strays"] + S["flyaways"])
    P[stray] += noise1(rng, int(stray.sum()), m, 4) * grow * S["stray_size"]
    k = int(fly.sum())
    away = unit(G[idx[fly, 0]] * np.array([1, 1, 0]) - np.array([0, 0.0, 0]))  # out from the body's middle
    off = np.abs(noise1(rng, k, m, 3)[..., :1]) * away + 0.6 * noise1(rng, k, m, 4)
    P[fly] += (off * smooth(0.0, 0.22, x)[..., None] * S["fly_size"] * rng.uniform(0.35, 1.3, (k, 1, 1))).astype(np.float32)
    P[:, 0] = roots
    return P, idx, w, stray, fly


def lengths(S, body, G, idx, roots, normals, frame, fly, full, rng, h):
    """Where each strand ends: a layered cut (shorter round the face, a soft U behind) and, within a lock, strands of
    different lengths, so locks taper to a point instead of ending like a brush."""
    m = G.shape[1]
    az, el, _ = frame(body, G[:, 0])
    face = smooth(95, 20, np.abs(az))
    ends = body.bottom + S["to"] * body.height + S["face_layer"] * face * body.height + rng.normal(0, S["lock_length"], len(G))
    ends += 0.05 * np.clip(np.abs(G[:, -1, 0]) / 0.16, 0, 1.3) ** 2
    lock_end = np.argmax(G[:, :, 2] < ends[:, None], axis=1)
    lock_end = np.where(lock_end == 0, m - 1, lock_end)
    e = lock_end[idx[:, 0]] * (1 - S["taper"] * rng.random(len(roots)) ** S["taper_power"])
    e = np.where(fly, e * rng.uniform(0.25, 1.0, len(roots)), e)
    e = np.where(full < 0.5, e * rng.uniform(0.35, 1.0, len(roots)), e)  # the hairline's own hair is newer and shorter
    return np.clip(e.astype(int), 6, m - 1)


def baby_hairs(body, S, field, frame, hairline, rng, count, G):
    """Short fine hairs along the hairline, lying the way the hair behind them is combed but never quite with it."""
    r, nrm, _ = scatter(body, S, frame, hairline, count, rng, edge=(0.02, 0.75))
    m = 14
    idx, _ = near_guides(r, G[:, 0], 1)
    along = unit(G[idx[:, 0], 5] - G[idx[:, 0], 0])
    az, _, _ = frame(body, r)
    L = rng.uniform(0.008, 0.034, count) * np.where(np.abs(az) > 45, 1.25, 1.0)
    d = unit(along + 0.40 * nrm + 0.38 * rng.normal(size=(count, 3)))
    curl = rng.normal(size=(count, 3)) * 0.30 + along * 0.18 + DOWN * 0.13
    P = np.zeros((count, m, 3))
    P[:, 0] = r
    for k in range(1, m):
        d = unit(d + curl * (3.0 / m))
        P[:, k] = field.push(P[:, k - 1] + d * (L / (m - 1))[:, None], 0.0004)
    return P


def thinner(style, share, rng):
    """The same hair for further away: `share` of the strands, each wider, so that it covers as much."""
    n = len(style["points"])
    keep = np.sort(rng.permutation(n)[:max(1, int(n * share))])
    out = dict(style, **{k: style[k][keep] for k in ("points", "end", "width", "idx", "weights", "fly", "stray")})
    out["width"] = out["width"] * math.sqrt(n / len(keep))
    out["baby"], out["baby_width"] = style["baby"][:int(len(style["baby"]) * share)], style["baby_width"][:int(len(style["baby"]) * share)]
    return out


def grow(body, S, frame, hairline, rng, count_scale=1.0, log=print):
    """The whole style: a dict of points (n, m, 3), end (last point), width (n,) in metres at the root, guides and bindings."""
    n = int(S["count"] * count_scale)
    h = S["segment"]
    segs = int(S["reach"] / h)
    field = SkinField(body, body.bottom + 0.52 * body.height)
    log("lifelike: skin field", field.d.shape)
    # Guides spread evenly: of many candidates, keep those furthest apart.
    cand, cn, cf = scatter(body, S, frame, hairline, S["guides"] * 6, rng)
    keep = spread(cand, S["guides"], rng)
    roots, normals = cand[keep], cn[keep]
    padded = field.pad_ears(body)
    P, C, side, ahead = comb_guides(body, S, padded, frame, roots, normals, rng, segs, h)
    log("lifelike: combed", P.shape)
    side_of = np.where(ahead, np.where(side > 0, 3, 0), np.where(roots[:, 1] - body.skull[1] > 0.02, 1, np.where(side > 0, 2, -1)))
    R = settle(P, C, padded, S, body, ahead, side_of)
    rel = (R - body.skull) / body.skull_r
    astray = ((rel[..., 2] < -0.05) & (rel[..., 2] > -1.1) & (rel[..., 1] < -0.50) & (np.abs(rel[..., 0]) < 0.90)).any(1)
    log("lifelike: %d of %d locks hang over the face and are left out" % (astray.sum(), len(astray)))
    G = shape_guides(R, C, S, body, padded, side_of, rng, h)
    log("lifelike: settled; moved on average %.1f mm" % (np.linalg.norm(R - P, axis=2).mean() * 1000))
    r, nrm, full = scatter(body, S, frame, hairline, n, rng, part=S["part_fill"])
    pts, idx, w, stray, fly = dress(S, G, astray, side_of, part_line(body, S, r), r, nrm, full, rng, h)
    end = lengths(S, body, G, idx, r, nrm, frame, fly, full, rng, h)
    # Out of the skin, each strand at least a hair's breadth and its share of the layer under it.
    pts = field.push(pts, np.minimum(np.arange(segs + 1) * h * 0.05, 0.0016) + 0.0002)
    pts[:, 0] = r
    width = S["width"] * rng.uniform(0.75, 1.2, n) * (0.55 + 0.45 * full) * np.where(fly, 0.8, 1)
    baby = baby_hairs(body, S, field, frame, hairline, rng, int(S["baby"] * count_scale), G)
    log("lifelike: %d strands, %d strays, %d flyaways, %d fine hairs at the hairline" % (n, stray.sum(), fly.sum(), len(baby)))
    return dict(points=pts, end=end, width=width, hanging=R, baby=baby, baby_width=S["width"] * rng.uniform(0.40, 0.65, len(baby)), guides=G,
                guide_clear=C, idx=idx, weights=w, field=field, fly=fly, stray=stray, seg=h)


def spread(p, count, rng):
    """`count` of the points p, far apart from each other (farthest first)."""
    d = np.full(len(p), 1e9)
    out = np.empty(count, int)
    i = int(rng.integers(len(p)))
    for k in range(count):
        out[k] = i
        d = np.minimum(d, ((p - p[i]) ** 2).sum(1))
        i = int(np.argmax(d))
    return out
