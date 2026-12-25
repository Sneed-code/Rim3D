"""Shared arrays-only tools for kind.py: reading extracted models, drawing triangles onto maps, quick pictures, noise in
the round, hair drawn out along the way it lies. Metres; the animal faces -Y, its left is +X, up is +Z."""
import json
import math
import os

import numba as nb
import numpy as np
from PIL import Image

V3 = np.array


def ease(a, b, x):
    t = np.clip((np.asarray(x, dtype=np.float32) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def bump(c, w, x):
    """1 at c, 0 beyond w from it."""
    return 1 - ease(0, w, np.abs(np.asarray(x, np.float32) - c))


def unit(v):
    v = np.asarray(v, np.float64)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def read(path):
    """An extracted model: a dict of arrays, and its maps as 0..1 floats, rows from the bottom up."""
    z = np.load(path, allow_pickle=False)
    m = {k: z[k] for k in z.files}
    m["mats"] = json.loads(str(m["mats"]))
    m["bones"] = [str(b) for b in m["bones"]]
    m["dir"] = os.path.dirname(path)
    return m


def image(path):
    a = np.asarray(Image.open(path).convert("RGBA"), np.float32) / 255
    return a[::-1].copy()


def save(path, a):
    """0..1 floats, rows from the bottom up."""
    a = (np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)[::-1]
    Image.fromarray(a).save(path, compress_level=3)


@nb.njit(parallel=False, cache=True, fastmath=True)
def _raster(P, size_w, size_h, zbuf, face, bary, use_z, alpha_ok):
    n = P.shape[0]
    for f in range(n):
        x0, y0, z0 = P[f, 0]
        x1, y1, z1 = P[f, 1]
        x2, y2, z2 = P[f, 2]
        det = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        if abs(det) < 1e-12:
            continue
        lx, hx = max(0, int(min(x0, x1, x2))), min(size_w - 1, int(max(x0, x1, x2)) + 1)
        ly, hy = max(0, int(min(y0, y1, y2))), min(size_h - 1, int(max(y0, y1, y2)) + 1)
        for y in range(ly, hy + 1):
            for x in range(lx, hx + 1):
                px, py = x + 0.5, y + 0.5
                b1 = ((px - x0) * (y2 - y0) - (x2 - x0) * (py - y0)) / det
                b2 = ((x1 - x0) * (py - y0) - (px - x0) * (y1 - y0)) / det
                b0 = 1 - b1 - b2
                if b0 < -1e-6 or b1 < -1e-6 or b2 < -1e-6:
                    continue
                if use_z:
                    z = b0 * z0 + b1 * z1 + b2 * z2
                    if z >= zbuf[y, x] or not alpha_ok(f, b0, b1, b2):
                        continue
                    zbuf[y, x] = z
                face[y, x] = f
                bary[y, x, 0], bary[y, x, 1], bary[y, x, 2] = b0, b1, b2


@nb.njit(cache=True)
def _yes(f, a, b, c):
    return True


@nb.njit(cache=True, fastmath=True)
def _view(P, W, UV, TI, tex, tw, th, cut, face, bary, zbuf, wd, hg):
    """Perspective-right z buffer with see-through cards."""
    for f in range(P.shape[0]):
        x0, y0, x1, y1, x2, y2 = P[f, 0, 0], P[f, 0, 1], P[f, 1, 0], P[f, 1, 1], P[f, 2, 0], P[f, 2, 1]
        det = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        if abs(det) < 1e-9 or min(W[f, 0], W[f, 1], W[f, 2]) <= 0:
            continue
        lx, hx = max(0, int(min(x0, x1, x2))), min(wd - 1, int(max(x0, x1, x2)) + 1)
        ly, hy = max(0, int(min(y0, y1, y2))), min(hg - 1, int(max(y0, y1, y2)) + 1)
        t = TI[f]
        for y in range(ly, hy + 1):
            for x in range(lx, hx + 1):
                px, py = x + 0.5, y + 0.5
                b1 = ((px - x0) * (y2 - y0) - (x2 - x0) * (py - y0)) / det
                b2 = ((x1 - x0) * (py - y0) - (px - x0) * (y1 - y0)) / det
                b0 = 1 - b1 - b2
                if b0 < -1e-5 or b1 < -1e-5 or b2 < -1e-5:
                    continue
                q0, q1, q2 = b0 / W[f, 0], b1 / W[f, 1], b2 / W[f, 2]
                s = q0 + q1 + q2
                z = 1 / s
                if z >= zbuf[y, x]:
                    continue
                q0, q1, q2 = q0 / s, q1 / s, q2 / s
                if cut[t]:
                    u = q0 * UV[f, 0, 0] + q1 * UV[f, 1, 0] + q2 * UV[f, 2, 0]
                    v = q0 * UV[f, 0, 1] + q1 * UV[f, 1, 1] + q2 * UV[f, 2, 1]
                    iu = int((u - math.floor(u)) * tw[t]) % tw[t]
                    iv = int((v - math.floor(v)) * th[t]) % th[t]
                    if tex[t][iv, iu, 3] < 0.33:
                        continue
                zbuf[y, x] = z
                face[y, x] = f
                bary[y, x, 0], bary[y, x, 1], bary[y, x, 2] = q0, q1, q2


def on_map(UV, size):
    """For each texel: the triangle on it (-1: none) and where in it."""
    face = np.full((size, size), -1, np.int32)
    bary = np.zeros((size, size, 3), np.float32)
    P = np.zeros((len(UV), 3, 3))
    P[..., :2] = UV * size
    _raster(P, size, size, np.zeros((1, 1)), face, bary, False, _yes)
    return face, bary


def carry(face, bary, corners):
    """Values at the corners of each triangle (m,3,k), on the map."""
    out = np.zeros(face.shape + (corners.shape[2],), np.float32)
    k = face >= 0
    out[k] = np.einsum("nc,nck->nk", bary[k], corners[face[k]].astype(np.float32))
    return out


@nb.njit(parallel=True, cache=True, fastmath=True)
def sample(tex, uv):
    """Smoothly read map values at places (n,2)."""
    h, w, c = tex.shape
    out = np.empty((uv.shape[0], c), np.float32)
    for i in nb.prange(uv.shape[0]):
        x = (uv[i, 0] - math.floor(uv[i, 0])) * w - 0.5
        y = (uv[i, 1] - math.floor(uv[i, 1])) * h - 0.5
        x0, y0 = math.floor(x), math.floor(y)
        fx, fy = x - x0, y - y0
        a, b = int(x0) % w, (int(x0) + 1) % w
        d, e = int(y0) % h, (int(y0) + 1) % h
        for k in range(c):
            out[i, k] = (tex[d, a, k] * (1 - fx) + tex[d, b, k] * fx) * (1 - fy) + (tex[e, a, k] * (1 - fx) + tex[e, b, k] * fx) * fy
    return out


def grow_edges(a, face, rounds=12):
    """The colour of each island runs out past its rim, so that no seam shows from far off."""
    known = face >= 0
    a = a.copy()
    for _ in range(rounds):
        total = np.zeros_like(a)
        n = np.zeros(a.shape[:2], np.float32)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            k = np.roll(known, (dy, dx), (0, 1))
            total += np.roll(a, (dy, dx), (0, 1)) * k[..., None]
            n += k
        new = ~known & (n > 0)
        a[new] = total[new] / n[new][:, None]
        known = known | new
    a[~known] = a[known].mean(0)
    return a


# ---- Noise and hair in the round -----------------------------------------------------------------------------------------

@nb.njit(cache=True, fastmath=True, inline="always")
def _hash(x, y, z, s):
    n = (x * 73856093) ^ (y * 19349663) ^ (z * 83492791) ^ (s * 2654435)
    n = (n ^ (n >> 13)) * 1274126177
    n = n ^ (n >> 16)
    return (n & 0xFFFF) / 65535.0


@nb.njit(cache=True, fastmath=True, inline="always")
def _soft(x, y, z, s):
    ix, iy, iz = int(math.floor(x)), int(math.floor(y)), int(math.floor(z))
    fx, fy, fz = x - ix, y - iy, z - iz
    fx, fy, fz = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy), fz * fz * (3 - 2 * fz)
    t = 0.0
    for a in range(2):
        wa = fx if a else 1 - fx
        for b in range(2):
            wb = fy if b else 1 - fy
            for c in range(2):
                t += wa * wb * (fz if c else 1 - fz) * _hash(ix + a, iy + b, iz + c, s)
    return t


@nb.njit(parallel=True, cache=True, fastmath=True)
def cloud(p, size, octaves, seed):
    """Soft noise, about -1..1, `size` metres across, at places (n,3)."""
    out = np.empty(p.shape[0], np.float32)
    for i in nb.prange(p.shape[0]):
        f, a, t, w = 1.0 / size, 1.0, 0.0, 0.0
        for o in range(octaves):
            t += a * (_soft(p[i, 0] * f + 31.7 * o, p[i, 1] * f, p[i, 2] * f, seed + o) * 2 - 1)
            w += a * a
            a *= 0.55
            f *= 2.03
        out[i] = 1.9 * t / math.sqrt(w)
    return out


@nb.njit(parallel=True, cache=True, fastmath=True)
def hairs(p, n, way, thick, long_, steps, seed):
    """Short hair at places p of a skin with outward n: noise of `thick` metres drawn out `long_` metres (per place) along `way`,
    which lies in the skin. Seamless, as it is made in the round. Returns the hair, and the tone of the lock it is in."""
    m = p.shape[0]
    out = np.empty((m, 2), np.float32)
    for i in nb.prange(m):
        wx, wy, wz = way[i, 0], way[i, 1], way[i, 2]
        L = long_[i]
        t = 0.0
        t2 = 0.0
        w = 0.0
        for k in range(steps):
            s = (k + 0.5) / steps
            q = (s - 0.35) * L
            g = 1 - abs(s - 0.35)
            x, y, z = p[i, 0] + wx * q, p[i, 1] + wy * q, p[i, 2] + wz * q
            t += g * _soft(x / thick[i], y / thick[i], z / thick[i], seed)
            b = thick[i] * 4.5
            t2 += g * _soft(x / b, y / b, z / b, seed + 5)
            w += g
        out[i, 0] = t / w
        out[i, 1] = t2 / w
    return out


def even(a):
    return (a - a.mean()) / max(1e-6, a.std())


@nb.njit(parallel=True, cache=True, fastmath=True)
def cells(p, size, seed):
    """Scales in the round, `size` metres (per place) across: how near to the middle of its scale a place is, how near to the seam
    (0 in the seam, about 1 in the middle), and a number for each scale."""
    out = np.empty((p.shape[0], 3), np.float32)
    for i in nb.prange(p.shape[0]):
        x, y, z = p[i, 0] / size[i], p[i, 1] / size[i], p[i, 2] / size[i]
        ix, iy, iz = int(math.floor(x)), int(math.floor(y)), int(math.floor(z))
        a, b, who = 9.0, 9.0, 0.0
        for u in range(ix - 1, ix + 2):
            for v in range(iy - 1, iy + 2):
                for w in range(iz - 1, iz + 2):
                    dx = u + 0.15 + 0.7 * _hash(u, v, w, seed) - x
                    dy = v + 0.15 + 0.7 * _hash(u, v, w, seed + 1) - y
                    dz = w + 0.15 + 0.7 * _hash(u, v, w, seed + 2) - z
                    d = math.sqrt(dx * dx + dy * dy + dz * dz)
                    if d < a:
                        b = a
                        a = d
                        who = _hash(u, v, w, seed + 3)
                    elif d < b:
                        b = d
        out[i, 0], out[i, 1], out[i, 2] = a, b - a, who
    return out


# ---- Quick pictures ------------------------------------------------------------------------------------------------------

def picture(V, F, UV, TI, tex, cut, way=(1, -0.2, 0.1), size=(700, 520), span=None, centre=None, grid=0.0, N=None, light=(0.5, -0.5, 0.9), fill=0.55, bg=(0.80, 0.83, 0.88)):
    """A quick shaded picture, seen from `way`. `span` metres across; `grid` metres between lines, with numbers in the corner."""
    wd, hg = size
    d = unit(way)
    right = unit(np.cross((0, 0, 1), d))
    up = np.cross(d, right)
    c = (V.min(0) + V.max(0)) / 2 if centre is None else V3(centre, float)
    if span is None:
        s = V @ right
        h = V @ up
        span = max(np.ptp(s), np.ptp(h) * wd / hg) * 1.08
    far = span * 4
    q = V - c
    depth = far - q @ d
    k = wd / span * far
    X = wd / 2 + (q @ right) * k / depth
    Y = hg / 2 + (q @ up) * k / depth
    P = np.stack([X[F], Y[F]], 2)
    face = np.full((hg, wd), -1, np.int32)
    bary = np.zeros((hg, wd, 3), np.float32)
    z = np.full((hg, wd), 1e9)
    tl = nb.typed.List([t.astype(np.float32) for t in tex])
    _view(P, depth[F], UV.astype(np.float64), TI.astype(np.int64), tl, np.array([t.shape[1] for t in tex]), np.array([t.shape[0] for t in tex]), np.array(cut), face, bary, z, wd, hg)
    out = np.ones((hg, wd, 3), np.float32) * V3(bg, np.float32)
    m = face >= 0
    fm, bm = face[m], bary[m]
    uv = np.einsum("nc,nck->nk", bm, UV[fm]).astype(np.float32)
    col = np.zeros((len(fm), 3), np.float32)
    for t in range(len(tex)):
        a = TI[fm] == t
        if a.any():
            col[a] = sample(tex[t][..., :3].astype(np.float32), uv[a]) ** 2.2
    if N is None:
        g = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
        vn = np.zeros_like(V)
        for j in range(3):
            np.add.at(vn, F[:, j], g)
        N = unit(vn)[F]
    nn = unit(np.einsum("nc,nck->nk", bm, N[fm]))
    nn = np.where((nn @ d)[:, None] < 0, -nn, nn)
    lit = np.clip(nn @ unit(light), 0, 1) * 1.05 + fill * (0.62 + 0.38 * nn[:, 2])
    out[m] = np.clip(col * lit[:, None], 0, 1) ** (1 / 2.2)
    im = Image.fromarray((out[::-1] * 255).astype(np.uint8))
    if grid:
        from PIL import ImageDraw
        dr = ImageDraw.Draw(im)
        for i in range(-60, 61):
            for ax in (0, 1):
                v = i * grid
                if ax == 0:
                    a = wd / 2 + (v - c @ right) * wd / span
                    if 0 < a < wd:
                        dr.line([(a, 0), (a, hg)], fill=(255, 60, 60) if i % 5 == 0 else (190, 190, 190), width=1)
                        dr.text((a + 1, 0), "%.3g" % v, fill=(200, 0, 0))
                else:
                    a = hg / 2 - (v - c @ up) * wd / span
                    if 0 < a < hg:
                        dr.line([(0, a), (wd, a)], fill=(255, 60, 60) if i % 5 == 0 else (190, 190, 190), width=1)
                        dr.text((0, a), "%.3g" % v, fill=(200, 0, 0))
    return im


def show(m, **kw):
    tex = [image(os.path.join(m["dir"], x["colour"])) if x["colour"] else np.ones((4, 4, 4), np.float32) * V3(x["flat"] or [1, 1, 1, 1], np.float32) for x in m["mats"]]
    return picture(m["V"], m["F"], m["UV"], m["M"], tex, [x["cut"] for x in m["mats"]], **kw)


def unlin(c):
    """Colours as light (as they are mixed) to colours as stored."""
    return np.clip(c, 0, 1) ** (1 / 2.2)
