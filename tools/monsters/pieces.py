"""Bodies made of hard pieces, for any monster that isn't flesh (docs/design/monster-making.md "Hard bodies"): broken crockery, dressed
stone, wood. Every piece is stiff and hangs on one bone, so nothing bends and the pieces themselves are what flies when it breaks.

It writes the same Shape.npz as sculpt.py, so body.py, moves.py and pack.py take it as it is. Metres, face to -Y, its left +X, z = 0 the floor."""
import math

import numpy as np
from scipy import ndimage
from scipy.spatial import Delaunay, Voronoi, cKDTree
from shapely.geometry import Point, Polygon, box
from shapely.ops import unary_union

from sculpt import V, bend, unit

PIECES = []               # (kind, points, faces, bones of each point (n,4), weights (n,4) by name, {mark: values}): each one stiff unless it has two bones
BONES = []
STONE = []                # the same for what gets its small shape baked into a picture: (points, triangles, bone, {mark: values})


def bone(name, parent, head, tail, r0, r1, soft=0.004):
    BONES.append((name, parent, V(head, float), V(tail, float), r0, r1, soft))


def put(kind, pts, faces, bone_, marks=None):
    """`bone_`: a name, or (a, b, share of b at each point) for a cord between two."""
    pts = V(pts, float)
    PIECES.append((kind, pts, faces, bone_, {k: np.broadcast_to(np.asarray(v, float), len(pts)) for k, v in (marks or {}).items()}))


def turn_to(way, up=(0, 0, 1)):
    """Columns x, y, z with z along `way` and y as near `up` as it goes."""
    z = unit(way)
    x = np.cross(up, z)
    x = unit(x) if np.linalg.norm(x) > 1e-3 else unit(np.cross((0.3, 0.9, 0.1), z))
    return np.stack([x, np.cross(z, x), z], 1)


# ------------------------------------------------------------------ broken crockery
def ragged(poly, rng, size, much):
    """The outline of a break: long shallow bites and small teeth, never a straight cut."""
    line = poly.exterior
    n = max(12, int(line.length / size))
    at = np.linspace(0, 1, n, endpoint=False)
    p = np.array([line.interpolate(t, normalized=True).coords[0] for t in at])
    d = np.roll(p, -1, 0) - np.roll(p, 1, 0)
    out = np.stack([d[:, 1], -d[:, 0]], 1) / np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
    wave = sum(a * np.sin(TAU * at * k + rng.uniform(0, 6.3)) for a, k in ((0.5, rng.integers(2, 4)), (0.35, rng.integers(5, 9)), (0.2, rng.integers(11, 17))))
    return Polygon(p + out * ((wave + rng.normal(0, 0.25, n)) * much)[:, None]).buffer(0)


TAU = 2 * math.pi


def largest(g):
    return g if g.geom_type == "Polygon" else max(g.geoms, key=lambda q: q.area)


def shard(poly, to, thick, bone_, fine=0.006, kind="china", make=0, centre=(0, 0), radius=0.1, whole=None):
    """A piece of pottery: `poly` in the flat of its glaze (metres), `to(x, y)` puts that on the pot's own curve (points n x 3). Both faces are
    glazed, the break between them is bare clay. Marks for the paint: px, py (place on the pot over its radius), edge, make, rim (its own old edge)."""
    poly = largest(poly)
    if poly.area < 2e-5:
        return
    n = max(8, int(poly.exterior.length / fine))
    ring = np.array([poly.exterior.interpolate(t, normalized=True).coords[0] for t in np.linspace(0, 1, n, endpoint=False)])
    x0, y0, x1, y1 = poly.bounds
    gx, gy = np.meshgrid(np.arange(x0, x1, fine * 1.7), np.arange(y0, y1, fine * 1.5))
    gx[1::2] += fine * 0.85
    inner = poly.buffer(-fine * 0.8)
    pts = [q for q in np.stack([gx.ravel(), gy.ravel()], 1) if not inner.is_empty and inner.contains(Point(q))]
    flat = np.concatenate([ring, V(pts).reshape(-1, 2)])
    tri = Delaunay(flat).simplices
    mid = flat[tri].mean(1)
    tri = tri[[poly.buffer(fine * 0.05).contains(Point(q)) for q in mid]]
    a, b, c = (flat[tri[:, i]] for i in range(3))
    turned_ = (b - a)[:, 0] * (c - a)[:, 1] - (b - a)[:, 1] * (c - a)[:, 0] < 0
    tri[turned_] = tri[turned_][:, ::-1]
    e = 1e-4
    P = to(flat)
    N = np.cross(to(flat + (e, 0)) - P, to(flat + (0, e)) - P)
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
    m = len(flat)
    top, low = P + N * thick / 2, P - N * thick / 2
    r = np.arange(n)
    # the glaze rolls over a little before the break: a step in, so light catches the edge
    faces = [tuple(t) for t in tri] + [tuple(t[::-1] + m) for t in tri] + [(2 * m + i, 2 * m + n + i, 2 * m + n + (i + 1) % n, 2 * m + (i + 1) % n) for i in r]
    pts = np.concatenate([top, low, top[:n], low[:n]])
    uv = (np.concatenate([flat, flat, flat[:n], flat[:n]]) - centre) / radius
    edge = np.r_[np.zeros(2 * m), np.ones(2 * n)]
    if whole is not None:                                       # where the pot's own rim is, the glaze goes round
        near = np.array([whole.exterior.distance(Point(q)) < fine * 0.5 for q in ring])
        edge[2 * m:] = np.r_[~near, ~near]
    back = np.r_[np.zeros(m), np.ones(m), np.zeros(n), np.ones(n)]
    put(kind, pts, faces, bone_, {"px": uv[:, 0], "py": uv[:, 1], "edge": edge, "make": make, "back": back})


def plate(at, face, up, radius, keep, bone_, rng, make=0, thick=0.0042, deep=0.16, fine=0.006):
    """A plate, or what is left of one: `keep` is the part of its round that is there, in shares of the radius. `face`: the way its glaze looks."""
    T = turn_to(face, up)
    whole = Point(0, 0).buffer(radius, 32)
    poly = keep
    if not isinstance(keep, Polygon):
        poly = Polygon([tuple(q) for q in keep])
    poly = Polygon(np.array(poly.exterior.coords) * radius)
    poly = largest(ragged(poly, rng, 0.004, 0.0022).intersection(whole))

    def to(p):
        r = np.hypot(p[:, 0], p[:, 1]) / radius
        h = deep * radius * (np.clip((r - 0.52) / 0.14, 0, 1) ** 2 * 0.45 + np.clip((r - 0.62) / 0.38, 0, 1) * 0.55)
        return V(at) + p[:, :1] * T[:, 0] + p[:, 1:2] * T[:, 1] + h[:, None] * T[:, 2]
    shard(poly, to, thick, bone_, fine, "china", make, (0, 0), radius, whole)


def pot(spot, long, count, bone_, rng, make=0, thick=0.0048, gap=0.0024, gone=(), gold=True, fine=0.007, wide=0.25, makes=None):
    """A pot, a bowl or a jar in pieces that somebody has put back with gold: `spot(u, a)` is its shape (u 0..1 along it, a round it), `long`
    metres along, `wide` metres round. `gone`: numbers of pieces that were never found."""
    W, H = wide, long
    cells = np.stack([rng.uniform(0, W, count), rng.uniform(0, H, count)], 1)
    for _ in range(3):                                          # even them out a little
        c3 = np.concatenate([cells + (k * W, 0) for k in (-1, 0, 1)])
        g = np.stack(np.meshgrid(np.linspace(0, W, 60, endpoint=False), np.linspace(0, H, 40)), -1).reshape(-1, 2)
        own = cKDTree(c3).query(g)[1]
        for i in range(count):
            hit = own == count + i
            if hit.any():
                cells[i] = cells[i] * 0.5 + g[hit].mean(0) * 0.5
    around = np.concatenate([cells + (k * W, m) if m is None else cells * (1, 1) + (k * W, 0) for k in (-1, 0, 1) for m in (0,)])
    mirror = np.concatenate([around, around * (1, -1), around * (1, -1) + (0, 2 * H)])
    vor = Voronoi(mirror)

    def to(p):
        return spot(np.clip(p[:, 1] / H, 0, 1), p[:, 0] / W * TAU)
    strip = box(-W, 0, 2 * W, H)
    seams = {}
    for i in range(count):
        region = vor.regions[vor.point_region[count + i]]
        poly = largest(Polygon(vor.vertices[region]).intersection(strip))
        if i not in gone:
            part = largest(ragged(poly.buffer(-gap / 2), rng, 0.005, 0.0011))
            shard(part, to, thick, bone_, fine, "china", make if makes is None else makes[i % len(makes)], (W / 2, H / 2), max(W, H) / 2, strip)
        for (a, b) in zip(region, region[1:] + region[:1]):
            if b >= 0 and a >= 0:
                seams.setdefault((min(a, b), max(a, b)), []).append(i)
    if gold:
        for (a, b), who in seams.items():
            p, q = vor.vertices[a], vor.vertices[b]
            mids = (p + q) / 2
            if not (0.002 < mids[1] < H - 0.002) or np.linalg.norm(p - q) < 0.004 or all(w in gone for w in who):
                continue
            line = np.stack([p + (q - p) * t for t in np.linspace(0, 1, max(3, int(np.linalg.norm(q - p) / 0.007)))])
            line[:, 1] = np.clip(line[:, 1], 0, H)
            line += rng.normal(0, 0.0004, line.shape)
            cord("gold", to(line), [0.0021 + 0.0009 * math.sin(3 * t + a) for t in range(len(line))], bone_, 5)


def cord(kind, line, rads, bone_, n=6, marks=None):
    """A line of something: a gold mend, a handle, a root. `bone_` may be (a, b): it stretches between two."""
    line = V(line, float)
    rads = np.broadcast_to(np.asarray(rads, float), len(line))
    d = np.gradient(line, axis=0)
    d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
    x = np.cross(d[0], (0.31, 0.2, 0.9))
    x = unit(x)
    pts = []
    for i, p in enumerate(line):
        x = unit(x - d[i] * (x @ d[i]))
        y = np.cross(d[i], x)
        pts += [p + (x * math.cos(g) + y * math.sin(g)) * rads[i] for g in [TAU * q / n for q in range(n)]]
    faces = [(j * n + q, j * n + (q + 1) % n, j * n + n + (q + 1) % n, j * n + n + q) for j in range(len(line) - 1) for q in range(n)]
    faces += [tuple(range(n))[::-1], tuple((len(line) - 1) * n + q for q in range(n))]
    t = np.repeat(np.linspace(0, 1, len(line)), n)
    if not isinstance(bone_, str):
        t2 = np.clip((t - 0.2) / 0.6, 0, 1)
        bone_ = (*bone_, t2 * t2 * (3 - 2 * t2))
    put(kind, pts, faces, bone_, {"px": np.tile(np.arange(n) / n, len(line)), "py": t, **(marks or {})})


def turned_piece(kind, a, b, prof, bone_, n=22, make=0, marks=None):
    """A spindle from a to b: `prof` lists (share of the way, radius)."""
    a, b = V(a, float), V(b, float)
    T = turn_to(b - a)
    L = np.linalg.norm(b - a)
    pts, px, py = [], [], []
    for t, r in prof:
        for q in range(n):
            g = TAU * q / n
            pts.append(a + T[:, 2] * L * t + (T[:, 0] * math.cos(g) + T[:, 1] * math.sin(g)) * r)
            px.append(math.cos(g) * 0.7 + t), py.append(math.sin(g) * 0.7)
    faces = [(j * n + q, j * n + (q + 1) % n, j * n + n + (q + 1) % n, j * n + n + q) for j in range(len(prof) - 1) for q in range(n)]
    faces += [tuple(range(n))[::-1][k:k + 1] + () for k in ()]
    put(kind, pts, faces, bone_, {"px": px, "py": py, "edge": 0, "make": make, "back": 0, **(marks or {})})


def splinter(base, way, side, long, wide, thick, bone_, rng, make=0, hook=0.0, kind="china"):
    """A long sharp piece of a broken pot: a claw, a tooth, the end of a tail."""
    way, side = unit(way), unit(np.asarray(side, float) - unit(way) * (np.asarray(side, float) @ unit(way)))
    up = np.cross(way, side)
    rows = 7
    pts, edge, px, py = [], [], [], []
    lean = rng.uniform(-0.25, 0.25)
    for layer in (1, -1):
        for j in range(rows):
            t = j / (rows - 1)
            w = wide * (1 - t) ** 0.8 * (1 + 0.12 * math.sin(9 * t + lean * 20)) + 0.0006
            c = V(base, float) + way * long * t + up * hook * long * t * t + side * lean * wide * t
            for s in (-1, 0, 1):
                pts.append(c + side * s * w + up * (layer * thick / 2 * (1 - 0.6 * t) + thick * 0.5 * (1 - s * s) * 0.6))
                edge.append(0), px.append(s * w / 0.05), py.append(t * long / 0.05)
    k = rows * 3
    faces = []
    for layer in (0, 1):
        for j in range(rows - 1):
            for s in range(2):
                i = layer * k + j * 3 + s
                f = (i, i + 1, i + 4, i + 3)
                faces.append(f if layer == 0 else f[::-1])
    out = [j * 3 for j in range(rows)] + [j * 3 + 2 for j in range(rows)][::-1]
    base_ = len(pts)
    for layer in (0, 1):
        for i in out:
            pts.append(pts[layer * k + i]), edge.append(1), px.append(0), py.append(0)
    n = len(out)
    faces += [(base_ + i, base_ + n + i, base_ + n + (i + 1) % n, base_ + (i + 1) % n) for i in range(n)]
    put(kind, pts, faces, bone_, {"px": px, "py": py, "edge": edge, "make": make, "back": 0})


# ------------------------------------------------------------------ stone: shaped as a field of its own, small enough to be fine
def noise3(shape, step, size, rng, octaves=3):
    """Smooth noise -1..1 over a grid, `size` metres to a lump."""
    out = np.zeros(shape, np.float32)
    amp = 1.0
    for _ in range(octaves):
        n = [max(4, int(s * step / size) + 4) for s in shape]
        g = rng.normal(0, 1, n).astype(np.float32)
        z = [np.linspace(1, m - 2.001, s) for m, s in zip(n, shape)]
        for ax in range(3):
            i = z[ax].astype(int)
            f = (z[ax] - i).astype(np.float32)
            f = f * f * (3 - 2 * f)
            f = f.reshape([-1 if k == ax else 1 for k in range(3)])
            g = np.take(g, i, ax) * (1 - f) + np.take(g, i + 1, ax) * f
        out += g * amp
        amp, size = amp * 0.5, size * 0.47
    return out / 1.75


def stone(bone_, centre, half, rng, turn=None, step=0.007, round_=0.03, rough=0.006, chips=6, shape=None, chip=0.10, marks=None):
    """One dressed block, weathered: its corners worn round, bites out of its edges, pits, and whatever `shape(p, d)` carves in it (p in the
    block's own metres, d its distance so far; gives the new distance, and may fill marks). Marks kept: hollow (where dirt sits), edge (where it is rubbed)."""
    half = V(half, float)
    pad = 0.05
    n = [int(2 * (h + pad) / step) + 1 for h in half]
    ax = [np.linspace(-h - pad, h + pad, m, dtype=np.float32) for h, m in zip(half, n)]
    p = np.stack(np.meshgrid(*ax, indexing="ij"), -1)
    q = np.abs(p) - (half - round_)
    d = np.linalg.norm(np.maximum(q, 0), axis=-1) + np.minimum(q.max(-1), 0) - round_
    if shape:
        d = shape(p, d)
    big = noise3(n, step, 0.30, rng, 4)
    d = d + big * rough
    for _ in range(chips):                                      # bites: a rough ball out of an edge
        s = rng.choice([-1, 1], 3) * half
        k = rng.integers(3)
        s[k] = rng.uniform(-1, 1) * half[k]
        r = chip * rng.uniform(0.4, 1.0)
        c = s + rng.normal(0, 0.25, 3) * r
        c += np.sign(s) * r * 0.45 * (np.arange(3) != k)
        near = np.linalg.norm(p - c, axis=-1) - r - big * r * 0.35
        d = np.maximum(d, -near)
    pit = noise3(n, step, 0.045, rng, 2)
    d = d + np.clip(pit - 0.55, 0, 1) * 0.012 + noise3(n, step, 0.02, rng, 2) * 0.0012
    from skimage.measure import marching_cubes
    f = ndimage.gaussian_filter(d.astype(np.float32), 0.6)
    wide = ndimage.gaussian_filter(f, 0.030 / step)
    P, F, _, _ = marching_cubes(f, 0.0, spacing=(step,) * 3)
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    _, lab = connected_components(coo_matrix((np.ones(len(F) * 2), (np.r_[F[:, 0], F[:, 1]], np.r_[F[:, 1], F[:, 2]])), shape=(len(P),) * 2), directed=False)
    keep = lab == np.bincount(lab).argmax()
    F = (np.cumsum(keep) - 1)[F[keep[F].all(1)]]
    P = P[keep]
    bent = ndimage.map_coordinates(wide, (P / step).T, order=1, mode="nearest")   # below 0: in a hollow; above: on an edge
    local = P - (half + pad)
    T = np.eye(3) if turn is None else turn
    m = {"hollow": np.clip(-bent / 0.010, 0, 1), "edge": np.clip(bent / 0.010, 0, 1), "tone": np.full(len(P), rng.uniform(0, 1))}
    for k, fn in (marks or {}).items():
        m[k] = np.clip(fn(local), 0, 1)
    STONE.append(((V(centre) + local @ T.T).astype(np.float32), F.astype(np.int32), bone_, {k: v.astype(np.float32) for k, v in m.items()}))


def packed(names):
    """What `put` was given, as the arrays body.py reads."""
    out = {}
    kinds = sorted({q[0] for q in PIECES})
    for k in kinds:
        own = [q for q in PIECES if q[0] == k]
        ps, fs, ns, I, W, n = [], [], [], [], [], 0
        for i, (_, p, faces, b, _) in enumerate(own):
            ps.append(p), ns.append(np.full(len(p), i))
            fs += [[x + n for x in face] + [-1] * (10 - len(face)) for face in faces if len(face) <= 10]
            ii, ww = np.zeros((len(p), 4), np.int32), np.zeros((len(p), 4), np.float32)
            if isinstance(b, str):
                ii[:, 0], ww[:, 0] = names.index(b), 1
            else:
                ii[:, 0], ii[:, 1], ww[:, 1] = names.index(b[0]), names.index(b[1]), b[2]
                ww[:, 0] = 1 - ww[:, 1]
            I.append(ii), W.append(ww)
            n += len(p)
        out.update({f"H_{k}_P": np.concatenate(ps).astype(np.float32), f"H_{k}_F": V(fs, np.int32), f"H_{k}_N": np.concatenate(ns), f"H_{k}_I": np.concatenate(I), f"H_{k}_W": np.concatenate(W),
                    f"H_{k}_B": np.concatenate(I)[:, 0]})
        for m in sorted({m for q in own for m in q[4]}):
            out[f"H_{k}_M_{m}"] = np.concatenate([q[4].get(m, np.zeros(len(q[1]))) for q in own]).astype(np.float32)
    return kinds, out


def add_to(path):
    """Puts the hard pieces on a body that sculpt.py has shaped and saved: leaves on a tree."""
    g = dict(np.load(path))
    kinds, more = packed([str(n) for n in g["names"]])
    assert not set(kinds) & {str(k) for k in g["kinds"]}
    g.update(more)
    g["kinds"] = np.array([str(k) for k in g["kinds"]] + kinds)
    np.savez_compressed(path, **g)
    print("AND", {k: int((more[f"H_{k}_F"][:, 0] >= 0).sum()) for k in kinds}, flush=True)


def save(path, legs, **more):
    done, left = {""}, list(BONES)
    order = []
    while left:
        now = [b for b in left if b[1] in done]
        assert now, [b[:2] for b in left]
        order.extend(now)
        done |= {b[0] for b in now}
        left = [b for b in left if b[0] not in done]
    names = [b[0] for b in order]
    out = {}
    if STONE:
        n, ps, fs, bs = 0, [], [], []
        for p, f, b, _ in STONE:
            ps.append(p), fs.append(f + n), bs.append(np.full(len(p), names.index(b)))
            n += len(p)
        marks = sorted({k for s in STONE for k in s[3]})
        out.update(P=np.concatenate(ps), F=np.concatenate(fs), B=np.concatenate(bs), marks=marks)
        out.update({f"M_{k}": np.concatenate([s[3].get(k, np.zeros(len(s[0]), np.float32)) for s in STONE]) for k in marks})
    else:
        out["marks"] = np.zeros(0, "U1")
    kinds, more_ = packed(names)
    out.update(more_)
    np.savez_compressed(path, kinds=kinds, names=names, parents=[names.index(b[1]) if b[1] else -1 for b in order], head=V([b[2] for b in order], np.float32), tail=V([b[3] for b in order], np.float32),
                        size=V([(b[4], b[5]) for b in order], np.float32), soft=V([b[6] for b in order], np.float32), legs=legs, **out, **more)
    print("PIECES", path, len(names), "bones,", len(STONE), "blocks", {k: (int((out[f"H_{k}_F"][:, 0] >= 0).sum()), int(out[f"H_{k}_N"].max()) + 1) for k in kinds}, "stone faces", len(out.get("F", [])), flush=True)
