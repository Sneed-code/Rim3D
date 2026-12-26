"""The lifelike version of any grown hairstyle (docs/design/photoreal-people.md "Hair that doesn't sit like a cap").

One rule for every style, nothing per style: grow_hair.py's styles are combed strand by strand, all of them close to the
skull, so from outside they are a smooth cap with a sharp edge. This takes the finished strands and does what a real head of
hair does to itself:

1. LIFT. Hair stands on the hair under it: the whole style rises off the skull, in soft patches, more on the crown.
2. LOCKS. Neighbouring strands draw together into locks of many sizes that end in points, with dark gaps between them. Big locks
   hold smaller ones. Each lock wanders and rises a little by itself, so the outline is never a smooth curve.
3. ENDS. Strands of a lock have different lengths.
4. STRAYS. A few strands leave their lock and stand off the surface.
5. HAIRLINE. Short fine hairs grow along the edge, and longer styles let a few loose strands fall at temple and cheek.

How much of each comes from the length of the style's own strands, so a crop stays a crop. Metres, Blender axes, the body
faces -Y. Only numpy (and Blender's BVH to measure the skin): the same code on the PC and in the cloud."""
import math

import numpy as np

# Everything the rule can be tuned with; lengths in metres.
RULE = {
    "long": 0.22,            # a strand this long gets the whole rule; shorter ones a share (short_share at 3 cm)
    "short_share": 0.45,
    "lift": 0.0058,          # how far the style rises off the skull at the crown
    "lock": 0.017,           # root spacing of the big locks
    "tuft": 0.0055,           # and of the small ones inside them
    "lock_pull": 0.80,       # how far a strand goes to the middle of its big lock at the tips
    "tuft_pull": 0.86,
    "wander": 0.0060,        # how far a lock strays from the combed way
    "rise": 0.0068,          # and how much higher than its neighbour it may lie
    "strand": 0.0009,        # each strand's own wander
    "ends": 0.16,            # the most a strand is shortened by
    "strays": 0.012,         # share of the strands that leave their lock
    "stray_out": 0.0085,
    "fine": 0.045,           # fine hairs along the edge, a share of the strands
    "fine_length": (0.008, 0.032),
    "wisps": 46,             # loose strands at temple and cheek, in little bunches
    "wisp_bunch": 6,
    "wisp_length": (0.07, 0.19),
    "skin": 0.0013,          # nothing comes nearer to the skin than this
}


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


class Skin:
    """Distance to the skin on a grid (negative inside), good to `band` metres."""

    def __init__(self, verts, find_nearest, low, cell=0.004, band=0.028):
        from mathutils import Vector
        v = verts[verts[:, 2] > low]
        v = v[np.abs(v[:, 0]) < 0.28]
        self.lo = v.min(0) - band - cell
        self.n = np.ceil((v.max(0) + band + cell - self.lo) / cell).astype(int) + 1
        self.cell = cell
        near = np.zeros(self.n, bool)
        at = ((v - self.lo) / cell).astype(int)
        near[at[:, 0], at[:, 1], at[:, 2]] = True
        for _ in range(int(math.ceil(band / cell))):     # grown by one cell at a time in every direction
            wide = near.copy()
            wide[1:] |= near[:-1]
            wide[:-1] |= near[1:]
            wide[:, 1:] |= near[:, :-1]
            wide[:, :-1] |= near[:, 1:]
            wide[:, :, 1:] |= near[:, :, :-1]
            wide[:, :, :-1] |= near[:, :, 1:]
            near = wide
        d = np.full(self.n, band, np.float32)
        for i, j, k in np.argwhere(near):
            q = Vector(self.lo + np.array((i, j, k)) * cell)
            hit, normal, _, dist = find_nearest(q)
            if hit is not None:
                d[i, j, k] = min(dist, band) if (q - hit).dot(normal) >= 0 else -min(dist, band)
        self.d = d

    def look(self, p):
        """(distance, direction out of the skin) at the points p (..., 3)."""
        q = np.clip((p - self.lo) / self.cell, 0.0, self.n - 1.001)
        i = q.astype(np.int32)
        f = (q - i).astype(np.float32)
        ny, nz = int(self.n[1] * self.n[2]), int(self.n[2])
        flat = i[..., 0] * ny + i[..., 1] * nz + i[..., 2]
        values = self.d.ravel()
        c = [[[values[flat + a * ny + b * nz + e] for e in (0, 1)] for b in (0, 1)] for a in (0, 1)]
        fx, fy, fz = f[..., 0], f[..., 1], f[..., 2]
        z = [[c[a][b][0] * (1 - fz) + c[a][b][1] * fz for b in (0, 1)] for a in (0, 1)]
        y = [z[a][0] * (1 - fy) + z[a][1] * fy for a in (0, 1)]
        gx = y[1] - y[0]
        gy = (z[0][1] - z[0][0]) * (1 - fx) + (z[1][1] - z[1][0]) * fx
        dz = [[c[a][b][1] - c[a][b][0] for b in (0, 1)] for a in (0, 1)]
        gz = (dz[0][0] * (1 - fy) + dz[0][1] * fy) * (1 - fx) + (dz[1][0] * (1 - fy) + dz[1][1] * fy) * fx
        return y[0] * (1 - fx) + y[1] * fx, unit(np.stack([gx, gy, gz], -1))

    def push(self, p, clear):
        d, out = self.look(p)
        return p + out * np.maximum(clear - d, 0.0)[..., None]


def field(rng, size, count=12):
    """A smooth random field with features about `size` across: points (..., 3) -> values about -1..1 (..., 3)."""
    k = unit(rng.normal(size=(3, count, 3))) * (2 * math.pi / size) * rng.uniform(0.6, 1.5, (3, count, 1))
    ph = rng.uniform(0, 2 * math.pi, (3, count))
    return lambda p: np.stack([np.sin(p @ k[a].T + ph[a]).sum(-1) for a in range(3)], -1) / math.sqrt(count / 2)


def bends(rng, n, m, knots):
    """n smooth random curves of m points with about `knots` bends each, (n, m, 3), size about 1."""
    ctrl = rng.normal(size=(n, knots + 3, 3)).astype(np.float32)
    x = np.linspace(0, knots - 0.001, m)
    i = x.astype(int)
    f = (x - i)[None, :, None].astype(np.float32)
    b = [(1 - f) ** 3 / 6, (3 * f ** 3 - 6 * f ** 2 + 4) / 6, (-3 * f ** 3 + 3 * f ** 2 + 3 * f + 1) / 6, f ** 3 / 6]
    return sum(b[j] * ctrl[:, i + j] for j in range(4)) * 1.5


def nearest(points, centres, chunk=3000):
    """Each point's nearest centre, and how far it is."""
    c = centres.astype(np.float32)
    c2 = (c * c).sum(1)
    index = np.empty(len(points), np.int32)
    dist = np.empty(len(points), np.float32)
    for a in range(0, len(points), chunk):
        p = points[a:a + chunk].astype(np.float32)
        d2 = (p * p).sum(1)[:, None] + c2[None] - 2 * p @ c.T
        j = d2.argmin(1)
        index[a:a + chunk] = j
        dist[a:a + chunk] = np.sqrt(np.maximum(d2[np.arange(len(p)), j], 0))
    return index, dist


def pick(rng, roots, spacing):
    """Strands about `spacing` apart, to be the middles of locks."""
    order = rng.permutation(len(roots))
    cells = np.floor(roots[order] / spacing).astype(np.int64)
    _, first = np.unique(cells @ np.array([1, 4099, 4099 * 4099]), return_index=True)
    return order[np.sort(first)]


def resample(strands, m):
    """Strands of any number of points as (n, m, 3), evenly along each, and their lengths."""
    out = np.empty((len(strands), m, 3))
    length = np.empty(len(strands))
    for i, p in enumerate(strands):
        s = np.r_[0.0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
        length[i] = s[-1]
        t = np.linspace(0, s[-1], m)
        k = np.clip(np.searchsorted(s, t, side="right") - 1, 0, len(p) - 2)
        f = ((t - s[k]) / np.maximum(s[k + 1] - s[k], 1e-9))[:, None]
        q = np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]])     # a round curve through the points: the grown waves
        a, b, c, d = q[k], q[k + 1], q[k + 2], q[k + 3]            # have so few of them that their bends are corners
        out[i] = 0.5 * (2 * b + (c - a) * f + (2 * a - 5 * b + 4 * c - d) * f * f + (3 * b - a - 3 * c + d) * f ** 3)
    return out, length


def ease(P, skin, clear, times=2):
    """Hair has no corners: every point goes part of the way to the middle of the two beside it, then off the skin again."""
    for _ in range(times):
        P[:, 1:-1] = 0.5 * P[:, 1:-1] + 0.25 * (P[:, :-2] + P[:, 2:])
    roots = P[:, 0].copy()
    P = skin.push(P, clear)
    P[:, 0] = roots
    return P


def loosen(pts, length, skin, skull, rng, rule=RULE, m=None):
    """pts (n, m, 3) evenly spaced along each strand, root first. Returns the lifelike strands and which of them are fine hairs
    (thinner), and which may guide the physics (the ones that belong to a lock)."""
    n, m, _ = pts.shape
    R = rule
    P = pts.astype(np.float64)
    roots = P[:, 0].copy()
    t = np.linspace(0, 1, m)[None]
    s = t * length[:, None]                       # how far along the strand, in metres
    typical = float(np.median(length))
    size = R["short_share"] + (1 - R["short_share"]) * float(smooth(0.03, R["long"], typical))
    mine = np.minimum(1.0, length / 0.05)[:, None]     # the shortest strands move least
    radius = float(np.median(np.linalg.norm(roots - skull, axis=1)))
    away = unit(roots - skull)

    # 1. Lift: stands on the hair under it. Nothing at the very root; all of it 2.5 cm on; hanging hair keeps only a part.
    d, out = skin.look(P)
    crown = smooth(-0.15, 0.75, away[:, 2])[:, None]
    patch = field(rng, 0.055)(roots)[:, :1]
    grow = smooth(0.0, 0.026, s)
    on_head = smooth(-1.25, -0.2, (P[..., 2] - skull[2]) / radius)
    lift = R["lift"] * size * mine * (0.45 + 0.55 * crown) * (1 + 0.35 * patch) * grow * (0.35 + 0.65 * on_head)
    P += out * lift[..., None]

    # 2. Locks: the big ones first, the small ones inside them.
    big = pick(rng, roots, R["lock"])
    lock, _ = nearest(roots + 0.0035 * field(rng, 0.03)(roots), roots[big])
    small = pick(rng, roots, R["tuft"])
    tuft, _ = nearest(roots, roots[small])
    way = unit(np.gradient(P, axis=1))
    # Strands whose neighbour goes another way (across a parting, at the crown) do not join its lock.
    middle = min(m - 1, m // 2)
    for lead, which, pull, begin in ((small, tuft, R["tuft_pull"], 0.035), (big, lock, R["lock_pull"], 0.140)):
        master = lead[which]
        gap = P[master] - P
        apart = np.linalg.norm(gap, axis=2)
        same = smooth(0.2, 0.75, np.einsum("ij,ij->i", P[:, middle] - P[:, 0], P[master, middle] - P[master, 0])
                      / np.maximum(np.linalg.norm(P[:, middle] - P[:, 0], axis=1) * np.linalg.norm(P[master, middle] - P[master, 0], axis=1), 1e-9))
        reach = smooth(0.060, 0.026, apart) * same[:, None]
        each = np.clip(rng.normal(1.0, 0.22, n), 0.4, 1.3)[:, None]
        P += gap * (np.clip(pull * size * each, 0, 0.9) * reach * smooth(0.002, min(begin, 0.6 * typical), s))[..., None]
    # Each lock's own way: off to the side and higher or lower than the one beside it.
    d, out = skin.look(P)
    side = unit(np.cross(way, out))
    knots = max(2, int(round(typical / 0.10)) + 1)
    go = smooth(0.002, 0.05, s) * size
    for groups, which, share in ((len(big), lock, 1.0), (len(small), tuft, 0.45)):
        own = bends(rng, groups, m, knots)[which]
        height = np.clip(rng.normal(0.35, 0.6, groups), -0.4, 1.7)[which][:, None]
        P += side * (own[..., 0] * R["wander"] * share * go)[..., None]
        P += out * ((height * 0.7 + 0.45 * own[..., 1]) * R["rise"] * share * go * on_head)[..., None]
    P += bends(rng, n, m, knots + 3) * (R["strand"] * smooth(0.002, 0.05, s) * size)[..., None]

    # 4. Strays: out of the lock and off the surface, most a little, a few a lot.
    stray = rng.random(n) < R["strays"]
    k = int(stray.sum())
    if k:
        far = (rng.random(k) ** 2.2 * 2.2)[:, None] * R["stray_out"] * size * smooth(0.0, 0.10, s[stray])
        P[stray] += (out[stray] * 0.8 + bends(rng, k, m, max(2, knots)) * 0.75) * far[..., None]

    P[:, 0] = roots
    P[:, 1:] = skin.push(P[:, 1:], R["skin"])
    P = ease(P, skin, R["skin"])
    # 3. Ends of different lengths: each strand is walked again, shorter.
    keep = 1 - R["ends"] * rng.random(n) ** 1.6 * mine[:, 0]
    x = t[0][None] * keep[:, None] * (m - 1)
    i = np.minimum(x.astype(int), m - 2)
    f = (x - i)[..., None]
    row = np.arange(n)[:, None]
    P = P[row, i] * (1 - f) + P[row, i + 1] * f

    parts, fine_flag, guide_ok = [P], [np.zeros(n, bool)], [~stray]
    edge = hairline(roots, away)
    # 5a. Fine hairs along the edge: short, soft, lying roughly the way the hair beside them goes, each its own way.
    count = int(n * R["fine"])
    where = np.where(edge > 0.5)[0]
    if len(where) and typical > 0.02:
        a = rng.choice(where, count)
        lo, hi = R["fine_length"]
        long = lo + (hi - lo) * rng.random(count) ** 1.8
        _, up = skin.look(roots[a])
        begin = roots[a] + rng.normal(0, 0.0022, (count, 3))
        # Out over the edge, by up to 6 mm: the line becomes a fringe of finer and finer hair.
        rim = unit(edge_way(roots, a, away))
        begin += rim * (rng.random(count) ** 1.7 * 0.0065)[:, None]
        begin = skin.push(begin, 0.0)
        dd, up = skin.look(begin)
        begin -= up * dd[:, None]
        go_way = unit(way[a, min(2, m - 1)] + rng.normal(0, 0.45, (count, 3)) + up * 0.35)
        q = np.empty((count, m, 3))
        q[:, 0] = begin
        turn = unit(rng.normal(size=(count, 3)))
        step = long[:, None] / (m - 1)
        for j in range(1, m):
            go_way = unit(go_way + turn * (1.1 / m) + np.array([0, 0, -0.5 / m]))
            q[:, j] = skin.push(q[:, j - 1] + go_way * step, 0.0005)
        parts.append(q)
        fine_flag.append(np.ones(count, bool))
        guide_ok.append(np.zeros(count, bool))
    # 5b. Loose strands at temple and cheek, for hair long enough to fall there.
    if typical > 0.10 and R["wisps"]:
        q = wisps(roots, away, edge, length, skin, skull, radius, rng, R, m)
        if len(q):
            parts.append(q)
            fine_flag.append(np.ones(len(q), bool))
            guide_ok.append(np.ones(len(q), bool))
    return np.concatenate(parts), np.concatenate(fine_flag), np.concatenate(guide_ok)


def hairline(roots, away, reach=0.009):
    """0 inside the hair, 1 at its edge: a root whose neighbours all lie to one side of it."""
    seeds = roots
    cell = reach
    key = np.floor(seeds / cell).astype(np.int64)
    table = {}
    code = key @ np.array([1, 4099, 4099 * 4099])
    order = np.argsort(code)
    values, start = np.unique(code[order], return_index=True)
    stop = np.r_[start[1:], len(order)]
    mean = np.array([seeds[order[a:b]].sum(0) for a, b in zip(start, stop)])
    count = (stop - start).astype(float)
    for v, c, q in zip(values, count, mean):
        table[int(v)] = (c, q)
    total = np.zeros((len(values), 3))
    number = np.zeros(len(values))
    base = key[order[start]]
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                near = (base + (dx, dy, dz)) @ np.array([1, 4099, 4099 * 4099])
                for i, v in enumerate(near):
                    hit = table.get(int(v))
                    if hit:
                        number[i] += hit[0]
                        total[i] += hit[1]
    centre = total / np.maximum(number, 1)[:, None]
    cell_of = np.searchsorted(values, code)
    gap = roots - centre[cell_of]
    gap -= away * np.einsum("ij,ij->i", gap, away)[:, None]
    hairline.way = gap
    return smooth(0.22, 0.55, np.linalg.norm(gap, axis=1) / reach)


def edge_way(roots, a, away):
    """The way out of the hair at strands a (from the last hairline())."""
    return hairline.way[a]


def wisps(roots, away, edge, length, skin, skull, radius, rng, R, m):
    # The front corners: in front of the ear, from the temple up to beside the parting.
    ahead = -away[:, 1]
    aside = np.abs(away[:, 0])
    where = np.where((edge > 0.3) & (ahead > 0.25) & (aside > 0.42) & (away[:, 2] > 0.0))[0]
    if len(where) < 20:
        return np.empty((0, m, 3))
    bunches = max(2, R["wisps"] // R["wisp_bunch"])
    first = rng.choice(where, bunches)
    first = np.concatenate([[where[np.argmin(np.linalg.norm(roots[where] - roots[f] * [-1, 1, 1], axis=1))], f] for f in first[:bunches // 2 + 1]]) if bunches > 1 else first
    out = []
    lo, hi = R["wisp_length"]
    for f in first[:bunches]:
        near = where[np.argsort(np.linalg.norm(roots[where] - roots[f], axis=1))[:40]]
        chosen = rng.choice(near, R["wisp_bunch"])
        sign = np.sign(roots[f, 0]) or 1.0
        long = min(rng.uniform(lo, hi), float(np.median(length)) * 0.9)
        curl = rng.normal(0, 1, 3)
        phase = rng.uniform(0, 2 * math.pi)
        for a in chosen:
            own = long * rng.uniform(0.55, 1.0)
            step = own / (m - 1)
            _, up = skin.look(roots[a][None])
            go = unit(up[0] * 0.9 + np.array([sign * 0.5, -0.35, 0.25]) + rng.normal(0, 0.12, 3))
            p = roots[a].copy()
            line = [p]
            for j in range(1, m):
                along = j * step
                sway = 0.16 * math.sin(phase + along * 2 * math.pi / 0.075) + 0.05 * curl[0]
                want = unit(np.array([sign * (0.10 + sway), -0.05 + 0.12 * math.cos(phase + along * 2 * math.pi / 0.09), -1.0]) + rng.normal(0, 0.03, 3))
                turn = 1 - math.exp(-step / 0.016)
                go = unit(go * (1 - turn) + want * turn)
                p = skin.push((p + go * step)[None], 0.0025 + 0.004 * min(1.0, along / 0.05))[0]
                line.append(p)
            out.append(line)
    return np.array(out)
