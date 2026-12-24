"""Skins, eyes, horns and long hair for kind.py: a map painted from places in the round, eyeballs with a drawn iris, tapering tubes,
and thousands of thin locks on see-through strips. Arrays only; metres; the animal faces -Y."""
import math

import numba as nb
import numpy as np
from scipy.spatial import cKDTree

import kind_kit as K
from kind_kit import cloud, ease, hairs, unit

V3 = np.array


def welded(V, tol=5):
    _, first, inv = np.unique(np.round(V, tol), axis=0, return_index=True, return_inverse=True)
    return first, inv.ravel()


def normals(V, F, weld=True):
    inv = welded(V)[1] if weld else np.arange(len(V))
    g = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    n = np.zeros((inv.max() + 1, 3))
    for j in range(3):
        np.add.at(n, inv[F[:, j]], g)
    return unit(n)[inv]


def smooth(V, F, w, rounds=8, by=0.5):
    """Evens the skin where w (per point) is up, without tearing seams."""
    first, inv = welded(V)
    f = inv[F]
    n = len(first)
    from scipy.sparse import coo_matrix
    I = np.concatenate([f[:, 0], f[:, 1], f[:, 2], f[:, 1], f[:, 2], f[:, 0]])
    J = np.concatenate([f[:, 1], f[:, 2], f[:, 0], f[:, 0], f[:, 1], f[:, 2]])
    A = coo_matrix((np.ones(len(I)), (I, J)), (n, n)).tocsr()
    A.data[:] = 1
    d = np.maximum(np.asarray(A.sum(1)).ravel(), 1)
    U = V[first].astype(float)
    k = np.asarray(w, float)[first][:, None] * by
    for _ in range(rounds):
        U += k * (A @ U / d[:, None] - U)
    return U[inv]


def pieces(V, F):
    """Which connected piece each triangle is in, biggest first."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    inv = welded(V)[1]
    f = inv[F]
    n = inv.max() + 1
    A = coo_matrix((np.ones(2 * len(f)), (np.r_[f[:, 0], f[:, 1]], np.r_[f[:, 1], f[:, 2]])), (n, n))
    lab = connected_components(A, False)[1][f[:, 0]]
    o = np.argsort(-np.bincount(lab))
    back = np.empty(len(o), int)
    back[o] = np.arange(len(o))
    return back[lab]


def unwrap(V, F, focus=None):
    """Fresh map places for a mesh: (m,3,2). `focus` per triangle: how many times finer it is drawn (few different values)."""
    import xatlas
    focus = np.ones(len(F)) if focus is None else np.asarray(focus, float)
    at = xatlas.Atlas()
    inv = welded(V)[1]
    first = welded(V)[0]
    U, f, N = V[first], inv[F], normals(V, F)[first]
    kinds = np.unique(focus)
    for k in kinds:
        g = f[focus == k]
        own, h = np.unique(g, return_inverse=True)
        at.add_mesh((U[own] * k).astype(np.float32), h.reshape(-1, 3).astype(np.uint32), N[own].astype(np.float32))
    c = xatlas.ChartOptions()
    c.max_iterations = 2
    c.max_cost = 3.0
    p = xatlas.PackOptions()
    p.padding, p.resolution, p.bruteForce = 5, 2048, False
    at.generate(c, p)
    out = np.zeros((len(F), 3, 2), np.float32)
    for i, k in enumerate(kinds):
        _, idx, uv = at[i]
        out[focus == k] = uv[idx]
    return out


class Map:
    """A square map of a mesh with, for each texel in use, its place, outward direction and the map's scale."""

    def __init__(self, V, F, UV, N, size, W=None):
        self.size = size
        self.face, self.bary = K.on_map(UV.astype(np.float64), size)
        self.on = self.face >= 0
        f, b = self.face[self.on], self.bary[self.on]
        self.f, self.b = f, b
        self.p = np.einsum("nc,nck->nk", b, V[F[f]].astype(np.float32))
        self.n = unit(np.einsum("nc,nck->nk", b, N[F[f]].astype(np.float32))).astype(np.float32)
        # Metres to a step on the map across and up, for the bumps.
        e1, e2 = V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]]
        u1, u2 = (UV[:, 1] - UV[:, 0]) * size, (UV[:, 2] - UV[:, 0]) * size
        det = u1[:, 0] * u2[:, 1] - u1[:, 1] * u2[:, 0]
        det = np.where(np.abs(det) < 1e-9, 1e-9, det)
        du = (e1 * u2[:, 1:2] - e2 * u1[:, 1:2]) / det[:, None]
        dv = (e2 * u1[:, 0:1] - e1 * u2[:, 0:1]) / det[:, None]
        self.mu = np.maximum(np.linalg.norm(du, axis=1), 1e-7)[f].astype(np.float32)
        self.mv = np.maximum(np.linalg.norm(dv, axis=1), 1e-7)[f].astype(np.float32)
        self.V, self.F, self.W = V, F, W

    def of(self, values):
        """Values given per point, on the texels."""
        a = np.asarray(values, np.float32)
        a = a[:, None] if a.ndim == 1 else a
        r = np.einsum("nc,nck->nk", self.b, a[self.F[self.f]])
        return r[:, 0] if r.shape[1] == 1 else r

    def old(self, picture, UV):
        """A picture in the maker's own map places."""
        uv = np.einsum("nc,nck->nk", self.b, UV[self.f].astype(np.float32))
        return K.sample(picture.astype(np.float32), uv)

    def full(self, a, edges=12):
        a = a if a.ndim == 2 else a[:, None]
        o = np.zeros((self.size, self.size, a.shape[1]), np.float32)
        o[self.on] = a
        return K.grow_edges(o, self.face, edges)

    def bumps(self, h, base=None):
        """A normal map (0..1) from heights in metres, laid over an old one (0..1)."""
        H = np.zeros((self.size, self.size), np.float32)
        H[self.on] = h
        ok = self.on
        gx = np.where(ok & np.roll(ok, -1, 1), np.roll(H, -1, 1) - H, 0) + np.where(ok & np.roll(ok, 1, 1), H - np.roll(H, 1, 1), 0)
        gy = np.where(ok & np.roll(ok, -1, 0), np.roll(H, -1, 0) - H, 0) + np.where(ok & np.roll(ok, 1, 0), H - np.roll(H, 1, 0), 0)
        x = np.clip(-gx[ok] / 2 / self.mu, -3, 3)
        y = np.clip(-gy[ok] / 2 / self.mv, -3, 3)
        z = np.ones_like(x)
        if base is not None:
            b = base[:, :3] * 2 - 1
            bz = np.maximum(b[:, 2], 0.2)
            x, y = x + b[:, 0] / bz, y + b[:, 1] / bz
        n = unit(np.stack([x, y, z], 1)).astype(np.float32)
        return self.full(n * 0.5 + 0.5)

    def write(self, stem, colour, height, rough, base=None, jpg=True):
        from PIL import Image
        def go(path, a):
            Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)[::-1]).save(path, quality=93, subsampling=0)
        go(stem + "_Color.jpg", self.full(colour))
        go(stem + "_Normal.jpg", self.bumps(height, base))
        r = np.stack([np.ones_like(rough), rough, np.zeros_like(rough)], 1).astype(np.float32)
        go(stem + "_Rough.jpg", self.full(r))
        return {"colour": stem + "_Color.jpg", "normal": stem + "_Normal.jpg", "rough": stem + "_Rough.jpg"}


def flat(V, F, UV, N, W):
    """Corners with their own map places made into points of their own."""
    key = np.concatenate([F.reshape(-1, 1).astype(np.float64), np.round(UV.reshape(-1, 2), 6)], 1)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    v = F.reshape(-1)[first]
    return {"V": V[v], "N": N[v], "UV": UV.reshape(-1, 2)[first], "W": W[v], "F": inv.reshape(-1, 3)}


# ---- Eyes ----------------------------------------------------------------------------------------------------------------

def eyeball(centre, radius, look, up=(0, 0, 1), rings=14, spokes=28):
    """A ball with a slightly risen cornea, looking along `look`. The map is a disc with the pupil in the middle."""
    d = unit(look)
    r = unit(np.cross(up, d))
    u = np.cross(d, r)
    V, UV = [V3(centre, float) + d * radius * 1.10], [(0.5, 0.5)]
    for i in range(1, rings + 1):
        t = math.radians(135) * i / rings
        rise = 1 + 0.10 * float(ease(0.62, 0.0, math.sin(min(t, math.pi / 2))) if t < math.pi / 2 else 0)
        for k in range(spokes):
            a = 2 * math.pi * k / spokes
            q = d * math.cos(t) + (r * math.cos(a) + u * math.sin(a)) * math.sin(t)
            V.append(V3(centre) + q * radius * rise)
            s = min(0.495, 0.5 * math.sin(min(t, math.pi / 2)) if t < math.pi / 2 else 0.495)
            UV.append((0.5 + s * math.cos(a), 0.5 + s * math.sin(a)))
    F = [(0, 1 + k, 1 + (k + 1) % spokes) for k in range(spokes)]
    for i in range(rings - 1):
        a, b = 1 + i * spokes, 1 + (i + 1) * spokes
        for k in range(spokes):
            m = (k + 1) % spokes
            F += [(a + k, b + k, b + m), (a + k, b + m, a + m)]
    V, F, UV = V3(V), V3(F), V3(UV)
    return V, F, UV[F], unit(V - centre)


def iris(path, inner, outer, pupil=("round", 0.42), size=768, reach=0.62, white=(0.16, 0.12, 0.10), seed=3, rim=0.10, lid=0.55):
    """The eye's picture: fibres from the pupil out, a dark rim, the white (dark in most animals) and the lid's soft shadow on top.
    `reach`: how much of the disc the iris fills."""
    y, x = np.mgrid[0:size, 0:size].astype(np.float32)
    x, y = (x + 0.5) / size * 2 - 1, (y + 0.5) / size * 2 - 1
    r = np.hypot(x, y) / reach
    a = np.arctan2(y, x)
    kind, big = pupil
    if kind == "slot":  # a lying bar
        q = np.maximum(np.abs(x) / reach - (big * 1.35 - big * 0.5), 0)
        pd = np.hypot(q, y / reach) / (big * 0.5)
        pr = np.clip(pd, 0, 9)
        inside = ease(1.06, 0.94, pd)
        t = np.clip((r - big * 0.5) / (1 - big * 0.5), 0, 1)
    else:
        inside = ease(big * 1.04, big * 0.95, r)
        t = np.clip((r - big) / (1 - big), 0, 1)
    ring = np.stack([np.cos(a) * 9, np.sin(a) * 9, r * 1.1], -1).reshape(-1, 3)
    fib = cloud(ring.astype(np.float64) * V3([3.2, 3.2, 1.0]), 1.0, 3, seed).reshape(size, size)
    big_f = cloud(ring.astype(np.float64), 1.4, 2, seed + 9).reshape(size, size)
    crypt = cloud(np.stack([x.ravel() * 14, y.ravel() * 14, 0 * x.ravel()], 1).astype(np.float64), 1.0, 2, seed + 4).reshape(size, size)
    t2 = np.clip(t + 0.10 * fib + 0.07 * big_f, 0, 1)[..., None]
    c = V3(inner, np.float32) * (1 - t2) + V3(outer, np.float32) * t2
    c = c * (1 + 0.30 * fib + 0.16 * big_f - 0.14 * np.clip(crypt, 0, 1))[..., None]
    c *= (1 - 0.45 * K.bump(0.0, 0.10, t))[..., None]  # the pupil's frill
    c *= (1 - 0.88 * ease(1 - rim * 2.4, 1.0, r))[..., None]
    c = c * (1 - inside[..., None]) + V3([0.010, 0.010, 0.012]) * inside[..., None]
    w = ease(0.97, 1.05, r)[..., None]
    vein = np.clip(cloud(np.stack([x.ravel() * 5, y.ravel() * 5, 0 * x.ravel()], 1).astype(np.float64), 1.0, 4, seed + 7).reshape(size, size), -1, 1)
    c = c * (1 - w) + V3(white, np.float32) * (1 + 0.18 * vein[..., None]) * w
    c *= (1 - lid * ease(0.15, 0.95, y / reach + 0.25 * x * x))[..., None]
    from PIL import Image
    Image.fromarray((np.clip(c, 0, 1) ** (1 / 1.0) * 255).astype(np.uint8)[::-1]).save(path, quality=95, subsampling=0)
    return path


# ---- Tubes: horns, antlers, wattles, tails -------------------------------------------------------------------------------

def spline(P, n):
    """An even smooth line through places (k,c), n points of it."""
    P = V3(P, float)
    t = np.r_[0, np.cumsum(np.maximum(np.linalg.norm(np.diff(P[:, :3], axis=0), axis=1), 1e-9) ** 0.5)]
    from scipy.interpolate import PchipInterpolator, CubicSpline
    f = CubicSpline(t, P[:, :3], bc_type="natural")
    g = PchipInterpolator(t, P[:, 3:]) if P.shape[1] > 3 else None
    s = np.linspace(0, t[-1], n * 6)
    q = f(s)
    L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]
    u = np.interp(np.linspace(0, L[-1], n), L, s)
    out = f(u)
    return np.concatenate([out, g(u)], 1) if g is not None else out, L[-1]


def tube(P, n=32, spokes=16, flatness=None, tip=True, side=None):
    """A tapering tube through (x, y, z, radius[, radius across]) rows. Returns V, F, UV (m,3,2; along v 0..1), along (per point),
    round (per point, radians). `side`: a direction the second radius lies in."""
    Q, _ = spline(P, n)
    C, r1 = Q[:, :3], Q[:, 3]
    r2 = Q[:, 4] if Q.shape[1] > 4 else r1
    d = unit(np.gradient(C, axis=0))
    ref = V3(side, float) if side is not None else V3([0.0, 0, 1]) if abs(d[0, 2]) < 0.9 else V3([0, 1.0, 0])
    A = np.zeros_like(C)
    a = unit(ref - d[0] * (ref @ d[0]))
    for i in range(n):
        a = ref if side is not None else a
        a = unit(a - d[i] * (a @ d[i]))
        A[i] = a
    B = np.cross(d, A)
    V, along, rnd = [], [], []
    m = spokes + 1
    for i in range(n):
        for k in range(m):
            t = 2 * math.pi * k / spokes
            V.append(C[i] + B[i] * math.cos(t) * r1[i] + A[i] * math.sin(t) * r2[i])
            along.append(i / (n - 1))
            rnd.append(t)
    F = []
    for i in range(n - 1):
        for k in range(spokes):
            a, b = i * m + k, (i + 1) * m + k
            F += [(a, b + 1, a + 1), (a, b, b + 1)]
    if tip:
        V.append(C[-1] + d[-1] * r1[-1] * 0.8)
        along.append(1.0)
        rnd.append(0.0)
        e = len(V) - 1
        F += [((n - 1) * m + k + 1, (n - 1) * m + k, e) for k in range(spokes)]
    V, F, along, rnd = V3(V), V3(F), V3(along), V3(rnd)
    UV = np.stack([rnd / (2 * math.pi), along], 1)[F].astype(np.float32)
    if tip:
        k = F[:, 2] == len(V) - 1
        UV[k, 2, 0] = UV[k, :2, 0].mean(1)
    return V, F, UV, along, rnd


def joined(parts):
    """Several (V, F, UV, *per point) made one."""
    n, F = 0, []
    for p in parts:
        F.append(p[1] + n)
        n += len(p[0])
    return tuple([np.concatenate([p[0] for p in parts]), np.concatenate(F), np.concatenate([p[2] for p in parts])] +
                 [np.concatenate([p[i] for p in parts]) for i in range(3, len(parts[0]))])


# ---- Long hair -----------------------------------------------------------------------------------------------------------

@nb.njit(cache=True, fastmath=True)
def _lock(img, tone, along, x0, w, h, n, spread, tight, wave, thick, short, seed):
    """Draws n hairs into a cell: roots spread over the width, drawn towards each other at the tip."""
    np.random.seed(seed)
    cen = 0.5 + 0.06 * (np.random.random() - 0.5)
    for i in range(n):
        r = 0.5 + spread * (np.random.random() - 0.5)
        k = 0.5 + spread * tight * (np.random.random() - 0.5)
        end = 1.0 - short * np.random.random() ** 1.6
        start = 0.03 * np.random.random()
        ph, am = 6.28 * np.random.random(), wave * (0.4 + 0.6 * np.random.random())
        fr = 1.0 + 1.5 * np.random.random()
        t0 = 0.55 + 0.75 * np.random.random()
        th = thick * (0.6 + 0.8 * np.random.random())
        z = np.random.random()
        for y in range(int(start * h), int(end * h)):
            s = y / h
            q = s / end
            x = r + (k + cen - 0.5 - r) * q ** 1.3 + am * math.sin(ph + fr * 6.28 * s) * s
            hw = th * (1 - 0.75 * q ** 3) * 0.5
            px = x * w
            for c in range(int(px - hw - 1), int(px + hw + 2)):
                if 0 <= c < w:
                    cover = min(1.0, max(0.0, hw + 0.5 - abs(c + 0.5 - px)))
                    if cover > 0:
                        a0 = img[y, x0 + c]
                        if cover > 0.4 or cover > a0:
                            m = cover if a0 > 0 else 1.0
                            sh = t0 * (0.80 + 0.35 * (1 - abs(c + 0.5 - px) / (hw + 1)))
                            tone[y, x0 + c] = tone[y, x0 + c] * (1 - m) + sh * m
                            along[y, x0 + c] = s
                        img[y, x0 + c] = max(a0, cover)


def atlas(stem, rows, cols=8, cell=(256, 512), hair=70, thick=2.6, tight=0.35, wave=0.03, spread=0.86, short=0.45, seed=11):
    """The lock sheet: one row a colour. rows: (root colour, tip colour[, options]). Roots at the top of each cell."""
    from PIL import Image
    w, h = cell
    R = len(rows)
    out = np.zeros((h * R, w * cols, 4), np.float32)
    nrm = np.zeros((h * R, w * cols, 3), np.float32)
    for i, row in enumerate(rows):
        a = np.zeros((h, w * cols), np.float32)
        t = np.zeros_like(a)
        al = np.zeros_like(a)
        o = dict(hair=hair, thick=thick, tight=tight, wave=wave, spread=spread, short=short)
        if len(row) > 2:
            o.update(row[2])
        for c in range(cols):
            thin = 1.0 if c < cols - 2 else 0.35
            _lock(a, t, al, c * w, w, h, max(4, int(o["hair"] * thin)), o["spread"], o["tight"], o["wave"], o["thick"], o["short"], seed + i * 31 + c)
        s = np.arange(h, dtype=np.float32)[:, None] / h
        g = ease(0.0, 0.9, s)[..., None]
        base = V3(row[0], np.float32) * (1 - g) + V3(row[1], np.float32) * g
        shade = np.where(t > 0, t, 0.85)
        shade = shade * (0.62 + 0.38 * ease(0, 0.28, s))
        out[i * h:(i + 1) * h, :, :3] = base * shade[..., None]
        out[i * h:(i + 1) * h, :, 3] = a
        gx = (np.roll(t, -1, 1) - np.roll(t, 1, 1)) * 0.8
        nn = unit(np.stack([-gx, 0 * gx, np.ones_like(gx)], -1))
        nrm[i * h:(i + 1) * h] = nn * 0.5 + 0.5
    im = (np.clip(out, 0, 1) * 255).astype(np.uint8)
    Image.fromarray(im).save(stem + "_Color.png", compress_level=4)
    Image.fromarray((nrm * 255).astype(np.uint8)).save(stem + "_Normal.jpg", quality=92)
    return {"colour": stem + "_Color.png", "normal": stem + "_Normal.jpg", "cut": True, "gloss": 0.62, "rows": R, "cols": cols}


def roots(V, F, want, seed=5):
    """Places spread evenly over the skin. want: how many to a square metre, per triangle. Returns triangles, places in them."""
    rng = np.random.default_rng(seed)
    A = np.linalg.norm(np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]]), axis=1) / 2
    m = A * want
    n = rng.poisson(m * 3)
    f = np.repeat(np.arange(len(F)), n)
    a, b = rng.random(len(f)), rng.random(len(f))
    k = a + b > 1
    a[k], b[k] = 1 - a[k], 1 - b[k]
    B = np.stack([1 - a - b, a, b], 1)
    P = np.einsum("nc,nck->nk", B, V[F[f]])
    r = 0.62 / np.sqrt(np.maximum(want[f], 1e-6))
    o = rng.permutation(len(f))
    tree = cKDTree(P)
    gone = np.zeros(len(f), bool)
    keep = []
    for i in o:
        if gone[i]:
            continue
        keep.append(i)
        gone[tree.query_ball_point(P[i], r[i])] = True
    keep = V3(keep, int)
    return f[keep], B[keep]


def locks(V, F, N, W, f, B, way, length, width, row, sheet, lift=0.25, fall=0.5, gap=0.01, segs=4, seed=8, hold=0.6, curl=0.0, thin=0.0,
          skin_=None, taper=0.55):
    """Strips of hair from places on the skin. way (n,3): the direction it lies; length, width, row (n): per lock; lift: how far it
    stands off; fall: how much it hangs; gap: how high above the skin it lies (n or a number). `hold`: how much of the root's own bones
    the tip keeps. Returns a part."""
    rng = np.random.default_rng(seed)
    n = len(f)
    tri = F[f]
    p = np.einsum("nc,nck->nk", B, V[tri])
    nn = unit(np.einsum("nc,nck->nk", B, N[tri]))
    w0 = np.einsum("nc,nck->nk", B, W[tri])
    sv, sn, sw = (V, N, W) if skin_ is None else skin_
    tree = cKDTree(sv)
    one = lambda a: np.broadcast_to(np.asarray(a, float), (n,))
    lift, fall, gap, length, width, row = one(lift), one(fall), one(gap), one(length), one(width), one(row)
    d = unit(way - nn * np.sum(way * nn, 1)[:, None])
    d = unit(d + nn * lift[:, None])
    q = p - nn * 0.002
    side0 = unit(np.cross(d, nn))
    ph = rng.random(n) * 6.28
    Q, S, NN, WW = [q], [side0], [nn], [w0]
    for s in range(segs):
        k = (s + 1) / segs
        d = unit(d + V3([0, 0, -1.0]) * (fall / segs * 1.6)[:, None])
        if curl:
            d = unit(d + side0 * (curl * np.sin(ph + 5 * k))[:, None])
        q = q + d * (length / segs)[:, None]
        _, i = tree.query(q, workers=-1)
        off = np.sum((q - sv[i]) * sn[i], 1)
        need = gap * (0.35 + 0.65 * k)
        push = np.where(np.linalg.norm(q - sv[i], axis=1) < 0.35, np.maximum(need - off, 0), 0)
        q = q + sn[i] * push[:, None]
        d = unit(q - Q[-1])
        q = Q[-1] + d * (length / segs)[:, None]
        nx = unit(nn * 0.35 + sn[i])
        side = unit(np.cross(d, nx))
        flip = np.sum(side * S[-1], 1) < 0
        side[flip] *= -1
        Q.append(q)
        S.append(unit(side + S[-1]))
        NN.append(unit(nx - d * np.sum(nx * d, 1)[:, None] * 0.7))
        # A tip that comes to lie on another limb than the root's stays with its own, or it stretches between the two.
        a = ((1 - hold) * k * ease(0.05, 0.30, np.minimum(w0, sw[i]).sum(1)))[:, None]
        WW.append(w0 * (1 - a) + sw[i] * a)
    R, C = sheet["rows"], sheet["cols"]
    col = rng.integers(0, C - 2, n)
    loose = rng.random(n) < thin
    col[loose] = C - 1 - rng.integers(0, 2, loose.sum())
    mir = rng.random(n) < 0.5
    Vo, No, Uo, Wo = [], [], [], []
    m = 0.03
    for s in range(segs + 1):
        k = s / segs
        hw = (width / 2 * (1 - taper * 0.35 * k))[:, None]
        for e in (0, 1):
            Vo.append(Q[s] + S[s] * hw * (2 * e - 1))
            No.append(unit(NN[s] + S[s] * 0.35 * (2 * e - 1)))
            u = np.where(mir, 1 - e, e)
            Uo.append(np.stack([(col + m + (1 - 2 * m) * u) / C, 1 - (row + 0.01 + 0.98 * k) / R], 1))
            Wo.append(WW[s])
    k = 2 * (segs + 1)
    Vo, No, Uo, Wo = (np.stack(a, 1).reshape(n * k, -1) for a in (Vo, No, Uo, Wo))
    fa = []
    for s in range(segs):
        a = 2 * s
        fa += [(a, a + 1, a + 3), (a, a + 3, a + 2)]
    Fo = (np.arange(n)[:, None, None] * k + V3(fa)[None]).reshape(-1, 3)
    # Wound so that the outward side is the front.
    g = np.cross(Vo[Fo[:, 1]] - Vo[Fo[:, 0]], Vo[Fo[:, 2]] - Vo[Fo[:, 0]])
    bad = np.sum(g * No[Fo[:, 0]], 1) < 0
    Fo[bad] = Fo[bad][:, ::-1]
    return {"V": Vo, "N": No, "UV": Uo, "W": Wo, "F": Fo}


# ---- Feathers ------------------------------------------------------------------------------------------------------------

def plumes(stem, rows, cols=4, cell=(256, 768), seed=4):
    """A sheet of single feathers, one row a kind: (colour, edge colour, point 0 round .. 1 lance, bars per length, bar colour, gloss
    colour). Quill at the top of each cell; same places as `atlas`, so `locks` and `blade` can use it."""
    from PIL import Image
    w, h = cell
    R = len(rows)
    out = np.zeros((h * R, w * cols, 4), np.float32)
    nrm = np.zeros((h * R, w * cols, 3), np.float32)
    nrm[..., 2] = 1
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    s, u = (y + 0.5) / h, (x + 0.5) / w * 2 - 1
    for i, (col, edge, point, bars, bar, sheen) in enumerate(rows):
        for c in range(cols):
            k = seed + 13 * i + c
            q = np.stack([x.ravel() / w * 3, y.ravel() / h * 9, np.full(x.size, k * 3.1)], 1)
            soft = cloud(q, 1.0, 3, k).reshape(h, w)
            v = u - 0.05 * np.sin(s * 3 + k)
            a = np.abs(v)
            wide = 0.93 * np.clip(s / 0.10, 0, 1) ** 0.6 * np.clip((1 - s) / (0.12 + 0.75 * point), 0, 1) ** (0.5 + 0.3 * point)
            # Barbs run out and towards the tip; here and there two part.
            t = s * h / 5.2 - a * w / 2 / 6.5 * (1.0 + 0.2 * soft)
            barb = np.mod(t + 0.35 * soft, 1.0)
            gap = cloud(np.stack([(np.floor(t / 7)).ravel(), np.sign(v).ravel() * 3, np.full(x.size, k)], 1).astype(np.float64) * 1.7, 1.0, 1, k + 3).reshape(h, w)
            split = ((np.abs(np.mod(t / 7, 1) - 0.03) < 0.035) & (gap > 0.75) & (a > 0.45 * wide)) * 1.0
            fluff = ease(0.16, 0.03, s) * ease(0.1, 0.5, a)
            ragged = wide * (1 - 0.05 * np.abs(soft) - 0.10 * fluff * (barb > 0.5))
            alpha = np.clip((ragged - a) * w / 3, 0, 1) * (1 - split) * (1 - 0.8 * fluff * (barb > 0.55))
            shaft = np.clip(1.4 - a * w / 2 / (3.6 * (1 - 0.8 * s)), 0, 1)
            alpha = np.maximum(alpha, shaft * (s < 0.985))
            tone = 0.80 + 0.20 * np.abs(barb * 2 - 1) + 0.10 * soft
            e = ease(0.55, 0.98, a / np.maximum(wide, 1e-3))
            cc = V3(col, np.float32) * (1 - e[..., None]) + V3(edge, np.float32) * e[..., None]
            if bars:
                b = ease(0.42, 0.58, np.abs(np.mod(s * bars + 0.35 * a + 0.10 * soft, 1) - 0.5) * 2)[..., None]
                cc = cc * (1 - b) + V3(bar, np.float32) * b
            cc = cc + V3(sheen, np.float32) * (0.5 + 0.5 * np.sin(s * 5 + 2.4 * a + soft))[..., None] * (1 - e[..., None] * 0.6)
            cc = cc * tone[..., None] * (1 - 0.35 * shaft[..., None]) + V3([0.30, 0.24, 0.17]) * 0.35 * shaft[..., None] * float(np.mean(col) > 0.1)
            out[i * h:(i + 1) * h, c * w:(c + 1) * w, :3] = K.unlin(cc)
            out[i * h:(i + 1) * h, c * w:(c + 1) * w, 3] = alpha
            hgt = 1.6 * shaft + 0.55 * np.abs(barb * 2 - 1)
            gx, gy = np.gradient(hgt, axis=1), np.gradient(hgt, axis=0)
            nrm[i * h:(i + 1) * h, c * w:(c + 1) * w] = unit(np.stack([-gx, gy, np.ones_like(gx)], -1))
    Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8)).save(stem + "_Color.png", compress_level=4)
    Image.fromarray(((nrm * 0.5 + 0.5) * 255).astype(np.uint8)).save(stem + "_Normal.jpg", quality=92)
    return {"colour": stem + "_Color.png", "normal": stem + "_Normal.jpg", "cut": True, "gloss": 0.5, "rows": R, "cols": cols}


def blade(P, width, side, row, col, sheet, W, segs=12, cup=0.18):
    """One long feather along a line of places, its flat lying across `side`, slightly hollow."""
    Q, _ = spline(np.concatenate([V3(P, float), np.zeros((len(P), 1))], 1), segs + 1)
    Q = Q[:, :3]
    d = unit(np.gradient(Q, axis=0))
    S = unit(side - d * (d @ V3(side, float))[:, None])
    U = unit(np.cross(S, d))
    V, N, UV = [], [], []
    for i in range(segs + 1):
        for e in (-1, 0, 1):
            V.append(Q[i] + S[i] * e * width / 2 - U[i] * abs(e) * cup * width / 2)
            N.append(unit(U[i] + S[i] * e * 0.4))
            UV.append(((col + 0.5 + 0.49 * e) / sheet["cols"], 1 - (row + 0.005 + 0.99 * i / segs) / sheet["rows"]))
    F = []
    for i in range(segs):
        for k in (0, 1):
            a = 3 * i + k
            F += [(a, a + 1, a + 4), (a, a + 4, a + 3)]
    return {"V": V3(V), "N": V3(N), "UV": V3(UV), "F": V3(F), "W": np.tile(W, (len(V), 1))}


def merged(parts):
    n, F = 0, []
    for p in parts:
        F.append(p["F"] + n)
        n += len(p["V"])
    return dict({k: np.concatenate([p[k] for p in parts]) for k in ("V", "N", "UV", "W")}, F=np.concatenate(F))


def closed(V, F, most=4000):
    """Closes the holes of a welded mesh, each by its shortest bridges. Returns new triangles added to F."""
    e = np.concatenate([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]])
    n = len(V)
    key = e[:, 0].astype(np.int64) * n + e[:, 1]
    back = e[:, 1].astype(np.int64) * n + e[:, 0]
    rim = e[~np.isin(key, back)]
    nxt = {}
    for a, b in rim:
        nxt.setdefault(int(b), []).append(int(a))  # the other way round, for the patch
    out = []
    while nxt:
        a0 = next(iter(nxt))
        loop, a = [a0], a0
        while a in nxt:
            b = nxt[a].pop()
            if not nxt[a]:
                del nxt[a]
            if b in loop:
                i = loop.index(b)
                ring, loop = loop[i:], loop[:i + 1]
                if 3 <= len(ring) <= most:
                    P = [V[k] for k in ring]
                    while len(ring) > 3:
                        q = V3(P)
                        d = np.linalg.norm(np.roll(q, -1, 0) - np.roll(q, 1, 0), axis=1)
                        i = int(d.argmin())
                        out.append((ring[i - 1], ring[i], ring[(i + 1) % len(ring)]))
                        del ring[i], P[i]
                    out.append(tuple(ring))
                a = b
                if len(loop) == 1 and a not in nxt:
                    break
                continue
            loop.append(b)
            a = b
    return np.concatenate([F, V3(out, int).reshape(-1, 3)]) if out else F
