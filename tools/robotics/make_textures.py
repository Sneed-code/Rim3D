#!/usr/bin/env python3
"""Robotics facility kit: composes the shared texture sets (BaseColor, Normal OpenGL, ORM) out of CC0 photo scans.

    python3 tools/robotics/make_textures.py <source folder> <out folder> [Name ...]

Source folder: ph/<asset>/{diff,rough,disp,nor}.jpg (Poly Haven, 2K) and acg/<Asset>/ (ambientCG, 2K-JPG), fetched by
tools/robotics/fetch_scans.py. All CC0.

"Standing" sets (walls, painted steel) are height-aligned: v = 0..1 is z = 0..3 m (one storey), so rain streaks run
down from the top and mud splash and dust sit at the foot of every piece that uses them. u covers 4 m and wraps.
The roof set is aligned down the slope: v = 0 at the gutter, 1 at the ridge (7 m).
"""
import os
import sys

import cv2
import numpy as np

SRC, OUT = sys.argv[1], sys.argv[2]
ONLY = set(sys.argv[3:])
os.makedirs(OUT, exist_ok=True)
cv2.setNumThreads(4)


def rd(path, gray):
    im = cv2.imread(path, cv2.IMREAD_GRAYSCALE if gray else cv2.IMREAD_COLOR)
    if im is None:
        raise SystemExit("missing " + path)
    im = im.astype(np.float32) / 255.0
    return im if gray else im[:, :, ::-1]


def fit(im, w, h, mpp_src, W_m, H_m, off=(0.0, 0.0), rot=False, flip=False):
    """The scan (mpp_src metres across) tiled over a W_m x H_m canvas of w x h pixels, wrapping in u (whole repeats)."""
    if rot:
        im = np.rot90(im)
    if flip:
        im = im[:, ::-1]
    nu, nv = max(1, round(W_m / mpp_src)), max(1, round(H_m / mpp_src))
    tw, th = w // nu, h // nv
    t = cv2.resize(im.copy(), (tw, th), interpolation=cv2.INTER_AREA if im.shape[1] > tw else cv2.INTER_CUBIC)
    reps = (h // th + 1, w // tw + 1) + ((1,) if t.ndim == 3 else ())
    t = np.tile(t, reps)
    return np.roll(t, (int(off[1] * h), int(off[0] * w)), (0, 1))[:h, :w]


def ph(name, kind):
    return rd(f"{SRC}/ph/{name}/{kind}.jpg", kind in ("rough", "disp"))


def ac(name, kind, gray=None):
    g = kind not in ("Color", "NormalGL") if gray is None else gray
    return rd(f"{SRC}/acg/{name}/{name}_2K-JPG_{kind}.jpg", g)


def norm(a):
    lo, hi = np.percentile(a[::8, ::8], (1, 99))
    return np.clip((a - lo) / (hi - lo + 1e-6), 0, 1)


def smooth(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def blur(a, s):
    if s > 12:                                      # wide blurs on a small copy: same look, a fraction of the time
        k = max(2, int(s // 5))
        small = cv2.resize(a, (a.shape[1] // k, a.shape[0] // k), interpolation=cv2.INTER_AREA)
        pad = int(4 * s / k) + 2
        small = cv2.copyMakeBorder(small, pad, pad, pad, pad, cv2.BORDER_WRAP)
        small = cv2.GaussianBlur(small, (0, 0), s / k)[pad:-pad, pad:-pad]
        return cv2.resize(small, (a.shape[1], a.shape[0]), interpolation=cv2.INTER_LINEAR)
    return cv2.GaussianBlur(a, (0, 0), s)


def clouds(w, h, seed, octaves=(4, 8, 16, 32), aspect=1.0):
    r = np.random.default_rng(seed)
    out = np.zeros((h, w), np.float32)
    amp = 1.0
    for o in octaves:
        gy = max(2, int(o * aspect))
        g = r.random((gy, o)).astype(np.float32)
        g = np.pad(g, ((2, 2), (2, 2)), mode="wrap")
        k = cv2.resize(g, (w * (o + 4) // o, h * (gy + 4) // gy), interpolation=cv2.INTER_CUBIC)
        x0, y0 = w * 2 // o, h * 2 // gy
        out += amp * k[y0:y0 + h, x0:x0 + w]
        amp *= 0.55
    return norm(out)


def rgb(*c):
    return np.array(c, np.float32) / 255.0


def mix(a, b, m):
    m = m[..., None] if a.ndim == 3 or (hasattr(b, "ndim") and b.ndim == 3) else m
    return a + (b - a) * m


def tone(scan, target, keep=1.0):
    """The scan's own light and dark detail, moved to the target colour."""
    lum = scan.mean(2)
    lum = lum / max(1e-4, float(lum.mean()))
    return np.clip(target * (1 + (lum[..., None] - 1) * keep), 0, 1)


def normal_from(height_m, mpp_x, mpp_y, wrap_v=True):
    m = cv2.BORDER_WRAP if wrap_v else cv2.BORDER_REPLICATE
    p = cv2.copyMakeBorder(height_m, 1, 1, 1, 1, cv2.BORDER_REPLICATE)
    p[:, 0], p[:, -1] = p[:, -2], p[:, 1]
    if wrap_v:
        p[0], p[-1] = p[-2], p[1]
    gx = (p[1:-1, 2:] - p[1:-1, :-2]) / (2 * mpp_x)
    gy = (p[:-2, 1:-1] - p[2:, 1:-1]) / (2 * mpp_y)     # image rows run down, v runs up
    n = np.dstack([-gx, -gy, np.ones_like(gx)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return n


def save(name, col, rough, metal, height, W_m, H_m, ao=None, wrap_v=True):
    h, w = rough.shape
    nrm = normal_from(height, W_m / w, H_m / h, wrap_v)
    if np.isscalar(metal):
        metal = np.full_like(rough, metal)
    if ao is None:
        d = blur(height, 6) - height
        ao = 1 - np.clip(d / 0.004, 0, 0.6)
    p = [cv2.IMWRITE_PNG_COMPRESSION, 3]
    u8 = lambda a: (np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)
    cv2.imwrite(f"{OUT}/T_{name}_BaseColor.png", u8(col)[:, :, ::-1], p)
    cv2.imwrite(f"{OUT}/T_{name}_Normal.png", u8(nrm * 0.5 + 0.5)[:, :, ::-1], p)
    cv2.imwrite(f"{OUT}/T_{name}_ORM.png", u8(np.dstack([ao, np.clip(rough, 0.04, 1), metal]))[:, :, ::-1], p)
    print(name, w, h, flush=True)


def want(n):
    return not ONLY or n in ONLY


def height_axis(h):
    return np.linspace(1, 0, h, dtype=np.float32)[:, None]        # v: 1 at the top row


# ------------------------------------------------------------------ rendered, painted concrete block walls
def block_layout(w, h, W_m, H_m, bw=0.4, bh=0.2, joint=0.010, seed=1):
    """Running-bond blocks: (joint mask 0..1 soft, a random value per block)."""
    r = np.random.default_rng(seed)
    y = (np.arange(h, dtype=np.float32)[::-1] + 0.5) * H_m / h
    x = (np.arange(w, dtype=np.float32) + 0.5) * W_m / w
    row = np.floor(y / bh).astype(int)
    fy = y / bh - row
    n = round(W_m / bw)
    vals = r.random((int(H_m / bh) + 1, n)).astype(np.float32)
    shift = (row % 2) * 0.5
    cx = x[None, :] / bw + shift[:, None]
    ci = np.floor(cx).astype(int) % n
    fx = cx - np.floor(cx)
    dx = np.minimum(fx, 1 - fx) * bw
    dy = (np.minimum(fy, 1 - fy) * bh)[:, None]
    d = np.minimum(dx, dy)
    return 1 - smooth(d, joint * 0.25, joint * 0.8), vals[row[:, None], ci]


def wall_ext():
    w, h, W, H = 4096, 4096, 4.0, 3.0
    v = height_axis(h)
    joint, per = block_layout(w, h, W, H)
    wob = clouds(w, h, 3, (32, 64, 128))
    joint = np.clip(joint * (0.35 + 0.75 * wob), 0, 1)               # render half fills some joints
    pl = fit(ac("PaintedPlaster017", "Color"), w, h, 2.0, W, H)
    pls = fit(ac("PaintedPlaster017", "Displacement"), w, h, 2.0, W, H)
    col = tone(pl, rgb(205, 196, 176), 1.6)
    col *= (0.95 + 0.09 * per)[..., None]
    col *= (0.93 + 0.12 * clouds(w, h, 5))[..., None]
    raw = tone(fit(ph("concrete_floor_worn_02", "diff"), w, h, 2.0, W, H), rgb(150, 143, 130), 1.3)
    rough = 0.72 + 0.18 * fit(ac("PaintedPlaster017", "Roughness"), w, h, 2.0, W, H)
    height = 0.0022 * (pls - 0.5) - 0.0030 * joint + 0.0006 * per
    # Paint gone where the scan's mould patches are strongest, mostly low down and along joints.
    moss = fit(ph("worn_mossy_plasterwall", "diff"), w, h, 2.0, W, H, (0.13, 0.2))
    dark = 1 - norm(moss.mean(2))
    peel = smooth(dark + 0.35 * (1 - smooth(v, 0.0, 0.45)) + 0.18 * joint, 0.95, 1.08) * smooth(clouds(w, h, 11), 0.45, 0.7)
    col = mix(col, raw, peel * 0.85)
    height -= 0.0012 * peel
    rough = mix(rough, 0.92, peel)
    col = mix(col, col * rgb(150, 142, 126) / rgb(205, 196, 176), joint * 0.45)
    # Rain from the eaves: black-green streaks from the top, fading by mid wall; softer brown ones all the way.
    leak = fit(ac("Leaking003", "Opacity"), w, h // 2, 2.0, W, 1.5)
    streak = np.zeros((h, w), np.float32)
    streak[: h // 2] = leak
    streak *= smooth(clouds(w, h, 21, (4, 8), 0.5), 0.35, 0.8)
    col = mix(col, np.broadcast_to(rgb(92, 90, 70), col.shape), streak * 0.42)
    long = fit(ac("Leaking008", "Opacity"), w, h, 2.0, W, H, (0.31, 0))
    col = mix(col, np.broadcast_to(rgb(120, 104, 80), col.shape), long * 0.20 * smooth(clouds(w, h, 22, (4, 8), 0.3), 0.3, 0.8))
    # Red-brown mud splashed up from the ground, and green algae in the lowest courses.
    sp = norm(fit(ac("SurfaceImperfections017", "Opacity"), w, h, 1.0, W, H))
    foot = np.clip((1 - smooth(v, 0.0, 0.26)) * (0.55 + 0.9 * sp) + 0.5 * (1 - smooth(v, 0, 0.45)) * smooth(sp, 0.62, 0.8), 0, 1)
    col = mix(col, np.broadcast_to(rgb(128, 92, 66), col.shape), foot * 0.55)
    alg = (1 - smooth(v, 0.02, 0.2)) * smooth(clouds(w, h, 31, (8, 16, 32, 64)), 0.45, 0.8)
    col = mix(col, np.broadcast_to(rgb(86, 90, 58), col.shape), alg * 0.45)
    save("RF_WallExt", col, rough, 0.0, height, W, H, wrap_v=False)


def wall_int():
    w, h, W, H = 4096, 4096, 4.0, 3.0
    v = height_axis(h)
    joint, per = block_layout(w, h, W, H, seed=8)
    pl = fit(ph("painted_plaster_wall", "diff"), w, h, 2.0, W, H)
    pls = fit(ph("painted_plaster_wall", "disp"), w, h, 2.0, W, H)
    det = fit(ac("PaintedPlaster017", "Displacement"), w, h, 1.0, W, H)
    top = tone(pl, rgb(203, 196, 180), 1.2) * (0.965 + 0.05 * per)[..., None]
    sage = tone(pl, rgb(104, 118, 96), 1.4) * (0.95 + 0.07 * per)[..., None]
    y = v * H
    line = smooth(y + 0.004 * (clouds(w, h, 4, (64, 128)) - 0.5), 1.098, 1.102)
    col = mix(sage, top, np.broadcast_to(line, (h, w)))
    band = smooth(y, 1.100, 1.102) * (1 - smooth(y, 1.128, 1.130))
    col = mix(col, np.broadcast_to(rgb(70, 78, 66), col.shape), np.broadcast_to(band, (h, w)) * 0.9)
    height = 0.0016 * (pls - 0.5) + 0.0008 * (det - 0.5) - 0.0022 * joint
    rough = 0.62 - 0.14 * (1 - np.broadcast_to(line, (h, w))) + 0.12 * pls
    col = mix(col, col * 0.8, joint * 0.35)
    # Knocks and scuffs at hip height and below: paint off to grey block, dark rubber marks.
    chip = fit(ac("PaintedMetal004", "Opacity"), w, h, 1.0, W, H)
    chips = chip * (1 - smooth(v, 0.12, 0.42)) * smooth(clouds(w, h, 41), 0.42, 0.7)
    col = mix(col, np.broadcast_to(rgb(158, 152, 140), col.shape), chips * 0.8)
    height -= 0.0006 * chips
    scr = fit(ac("Scratches003", "Opacity"), w, h, 2.0, W, H) * (1 - smooth(v, 0.2, 0.5))
    col = mix(col, col * 0.55, scr * 0.5)
    grime = clouds(w, h, 43, (4, 8, 16, 32, 64))
    col *= (0.90 + 0.12 * grime)[..., None]
    drip = fit(ac("Leaking008", "Opacity"), w, h, 2.0, W, H, (0.1, 0))
    col = mix(col, np.broadcast_to(rgb(126, 112, 90), col.shape), drip * 0.10)
    foot = (1 - smooth(v, 0.0, 0.07)) * (0.5 + 0.6 * grime)
    col = mix(col, np.broadcast_to(rgb(84, 74, 62), col.shape), foot * 0.6)
    save("RF_WallInt", col, rough, 0.0, height, W, H, wrap_v=False)


# ------------------------------------------------------------------ concrete
def concrete():
    w = h = 4096
    W = H = 4.0
    a = tone(fit(ph("concrete_floor_worn_02", "diff"), w, h, 2.0, W, H), rgb(152, 146, 134), 1.1)
    b = tone(fit(ph("concrete_wall_006", "diff"), w, h, 2.0, W, H, (0.2, 0.3)), rgb(138, 131, 119), 1.3)
    m = smooth(clouds(w, h, 51), 0.35, 0.7)
    col = mix(a, b, m)
    disp = fit(ph("concrete_floor_worn_02", "disp"), w, h, 2.0, W, H)
    height = 0.003 * (disp - 0.5)
    rough = 0.80 + 0.14 * fit(ph("concrete_floor_worn_02", "rough"), w, h, 2.0, W, H) - 0.05 * m
    moss = 1 - norm(fit(ph("worn_mossy_plasterwall", "diff"), w, h, 2.0, W, H).mean(2))
    al = smooth(moss, 0.6, 0.95) * smooth(clouds(w, h, 52), 0.4, 0.75)
    col = mix(col, np.broadcast_to(rgb(84, 82, 62), col.shape), al * 0.5)
    red = smooth(clouds(w, h, 53, (4, 8, 16)), 0.55, 0.95)
    col = mix(col, np.broadcast_to(rgb(140, 104, 78), col.shape), red * 0.28)
    # pores
    r = np.random.default_rng(5)
    pts = np.zeros((h, w), np.float32)
    n = 9000
    pts[r.integers(0, h, n), r.integers(0, w, n)] = r.random(n)
    pores = np.clip(blur(pts, 1.6) * 14, 0, 1)
    height -= 0.0015 * pores
    col *= (1 - 0.35 * pores)[..., None]
    save("RF_Concrete", col, rough, 0.0, height, W, H)


def floor():
    """The hall's power-floated slab: darker, half polished, saw cuts every 4 m, tyre marks, oil, all scan-based."""
    w = h = 4096
    W = H = 4.0
    a = tone(fit(ph("concrete_floor_worn_001", "diff"), w, h, 2.0, W, H), rgb(138, 135, 128), 1.8)
    b = tone(fit(ph("dirty_concrete", "diff"), w, h, 2.0, W, H, (0.4, 0.1)), rgb(122, 116, 106), 0.9)
    m = clouds(w, h, 61)
    col = mix(a, b, smooth(m, 0.25, 0.8) * 0.75)
    sm = fit(ac("SurfaceImperfections003", "Opacity"), w, h, 2.0, W, H, rot=True)
    sp = fit(ac("SurfaceImperfections001", "Opacity"), w, h, 2.0, W, H)
    rough = 0.40 + 0.22 * norm(sm) + 0.16 * norm(sp) + 0.10 * m
    height = 0.0010 * (fit(ph("concrete_floor_worn_001", "disp"), w, h, 2.0, W, H) - 0.5)
    r = np.random.default_rng(6)
    oil = np.zeros((h, w), np.float32)
    for _ in range(26):
        x, y, rad = int(r.integers(200, w - 200)), int(r.integers(200, h - 200)), int(r.integers(12, 90))
        cv2.ellipse(oil, (x, y), (rad, int(rad * r.uniform(.6, 1))), float(r.uniform(0, 180)), 0, 360, float(r.uniform(.4, 1)), -1)
    oil = blur(oil, 14) * (0.4 + 0.8 * norm(sp))
    col = mix(col, np.broadcast_to(rgb(52, 47, 41), col.shape), np.clip(oil, 0, 1) * 0.55)
    rough = mix(rough, 0.28, np.clip(oil, 0, 1) * 0.6)
    ty = np.zeros((h, w), np.float32)
    for k in range(5):
        pts = np.array([[int(w * t), int(h * (0.12 + 0.19 * k + 0.05 * np.sin(2 * np.pi * (t + k * .3))))] for t in np.linspace(0, 1, 60)], np.int32)
        cv2.polylines(ty, [pts], False, 1.0, 95)
    tread = 0.5 + 0.5 * np.sign(np.sin(np.arange(w) * 2 * np.pi / 46))[None, :]
    ty = blur(ty * (0.45 + 0.55 * tread).astype(np.float32), 3) * smooth(clouds(w, h, 63, (8, 16, 32)), 0.4, 0.75)
    col = mix(col, np.broadcast_to(rgb(58, 55, 51), col.shape), ty * 0.33)
    cut = np.zeros((h, w), np.float32)
    cut[:5], cut[-5:], cut[:, :5], cut[:, -5:] = 1, 1, 1, 1
    height -= 0.003 * cut
    col *= (1 - 0.6 * cut)[..., None]
    save("RF_Floor", col, rough, 0.0, height, W, H)


# ------------------------------------------------------------------ paint on steel
RUST = None


def rust_layer(w, h, W, H):
    global RUST
    if RUST is None or RUST[0].shape[:2] != (h, w):
        a = tone(fit(ph("rust_coarse_01", "diff"), w, h, 1.0, W, H), rgb(112, 66, 42), 1.2)
        b = tone(fit(ph("metal_plate_02", "diff"), w, h, 1.0, W, H), rgb(88, 66, 54), 1.4)
        RUST = (mix(a, b, smooth(clouds(w, h, 71, (8, 16, 32, 64)), .3, .7)),
                fit(ph("rust_coarse_01", "disp"), w, h, 1.0, W, H))
    return RUST


def painted(name, base, amount, edge=False, standing=True, seed=0, gloss=0.42, metal_under=False, size=2048, W=3.0, detail="green_metal_rust"):
    """Paint on steel. edge: the set worn corners use (bevel faces): paint mostly rubbed through."""
    H = 3.0
    w = h = size
    v = height_axis(h)
    s = fit(ph(detail, "diff"), w, h, 1.5, W, H, (0.17 * seed, 0))
    col = tone(s, rgb(*base), 0.55)
    col *= (0.93 + 0.12 * clouds(w, h, 80 + seed))[..., None]
    rough = np.full((h, w), gloss, np.float32) + 0.20 * norm(fit(ac("SurfaceImperfections003", "Opacity"), w, h, 1.5, W, H, (0.2 * seed, 0))) \
        + 0.10 * norm(fit(ac("SurfaceImperfections015", "Opacity"), w, h, 1.5, W, H))
    orange = fit(ac("PaintedPlaster017", "Displacement"), w, h, 0.5, W, H)
    height = 0.00012 * (orange - 0.5)
    metal = np.zeros((h, w), np.float32)
    rcol, rh = rust_layer(w, h, W, H)
    chipmap = np.maximum(fit(ac("PaintedMetal004", "Opacity"), w, h, 1.0, W, H, (0.23 * seed, .1)),
                         0.9 * fit(ac("PaintedMetal002", "Opacity"), w, h, 1.0, W, H, (.4, 0.21 * seed)))
    big = fit(ac("PaintedMetal006", "Color"), w, h, 1.5, W, H, (0.31 * seed, 0))
    patch = smooth(big[:, :, 0] - big[:, :, 1], 0.05, 0.2)          # where that scan's paint is gone
    if edge:
        sc = norm(fit(ac("SurfaceImperfections013", "Opacity"), w, h, .75, W, H))
        gone = smooth(0.55 * clouds(w, h, 90 + seed, (32, 64, 128, 256)) + 0.35 * sc + 0.3 * chipmap, 0.50, 0.62)
    else:
        low = 1 - smooth(v, 0.0, 0.16) if standing else 0.0
        where = smooth(clouds(w, h, 95 + seed, (4, 8, 16)) + 0.45 * low, 0.62, 0.92)
        gone = np.clip(patch * where * amount * 1.3 + smooth(chipmap, .4, .8) * smooth(clouds(w, h, 96 + seed), .55, .8) * min(1, amount), 0, 1)
    if metal_under:                                      # clean machine: bright metal under the paint, no rust
        under = tone(fit(ac("Metal009", "Color"), w, h, 1.0, W, H), rgb(150, 148, 143), 1.0)
        metal = gone.copy()
        ur = 0.38
    else:
        under = rcol
        bare = smooth(clouds(w, h, 98 + seed, (32, 64, 128)), 0.55, 0.7) * gone * (0.8 if edge else 0.25)
        under = mix(under, np.broadcast_to(rgb(128, 122, 114), under.shape), bare)
        metal = bare * 0.9
        ur = 0.82
    halo = np.clip(blur(gone, 7) * 1.5 - gone, 0, 1)
    if not metal_under:
        col = mix(col, col * rgb(190, 140, 105) / rgb(200, 200, 200), halo * 0.6)
    col = mix(col, under, gone)
    rough = mix(rough, ur, gone)
    height += -0.00025 * gone + 0.0004 * gone * (0 if metal_under else 1) * (rh - 0.5)
    if standing:
        run = fit(ac("Leaking008", "Opacity"), w, h, 1.5, W, H, (0.27 * seed, 0)) * smooth(clouds(w, h, 99 + seed, (4, 8), .4), .35, .8)
        if amount > 0.3:
            col = mix(col, np.broadcast_to(rgb(98, 72, 50), col.shape), run * 0.28)
        dust = np.clip((1 - smooth(v, 0.0, 0.12)) * (0.5 + 0.7 * clouds(w, h, 101 + seed, (16, 32, 64, 128))), 0, 1)
        col = mix(col, np.broadcast_to(rgb(122, 104, 84), col.shape), dust * (0.55 if amount > .3 else 0.35))
        rough = mix(rough, 0.9, dust * 0.6)
    scr = fit(ac("Scratches003", "Opacity"), w, h, 1.0, W, H, (.1 * seed, .3))
    col = np.clip(col + (0.10 * scr * (1 - gone))[..., None], 0, 1)
    save(name, col, rough, metal, height, W, H, ao=np.ones_like(rough), wrap_v=False)


def bare(name, target, scan, mpp, rlo, rhi, metal, scr=None, grime=0.25, size=2048, W=2.0, seed=0, keep=1.0):
    h = w = size
    H = W
    col = tone(fit(ac(scan, "Color"), w, h, mpp, W, H), rgb(*target), keep)
    rs = norm(fit(ac(scan, "Roughness"), w, h, mpp, W, H)) * 0.4 + 0.6 * norm(fit(ac("SurfaceImperfections001", "Opacity"), w, h, 1.0, W, H))
    rough = rlo + (rhi - rlo) * rs
    c = clouds(w, h, 110 + seed, (16, 32, 64, 128, 256))
    col *= (1 - grime * 0.55 * smooth(c, 0.35, 1.0))[..., None]
    height = np.zeros((h, w), np.float32)
    try:
        height += 0.0003 * (fit(ac(scan, "Displacement"), w, h, mpp, W, H) - 0.5)
    except SystemExit:
        pass
    if scr:
        s = fit(ac(scr, "Opacity"), w, h, 1.0, W, H)
        rough += 0.12 * s
        col = np.clip(col * (1 + 0.15 * s[..., None]), 0, 1)
    save(name, col, rough, metal, height, W, H, ao=np.ones_like(rough))


def roof():
    """Weathered off-white corrugated sheet, aligned down the slope: v 0 gutter, 1 ridge, over 7 m; u 4 m."""
    w, h, W, H = 4096, 4096, 4.0, 7.0
    v = height_axis(h)
    s = fit(ph("rusty_metal_sheet", "diff"), w, h, 2.0, W, H)
    old = tone(s, rgb(168, 160, 146), 0.7)
    zinc = tone(fit(ac("Metal032", "Color"), w, h, 2.0, W, H), rgb(150, 150, 145), 1.4)
    worn = smooth(clouds(w, h, 121, (4, 8, 16, 32, 64), 1.7), 0.45, 0.85)
    col = mix(old, zinc, worn * 0.6)
    # Each sheet (0.8 m wide) weathered on its own; dark laps where sheets overlap.
    r = np.random.default_rng(12)
    x = np.arange(w) * W / w
    y = (v[:, 0]) * H
    sheet = (x // 0.8).astype(int) % 5
    run = np.clip((y // 2.34).astype(int), 0, 2)
    per = r.uniform(0.86, 1.08, (3, 5)).astype(np.float32)
    col *= per[run[:, None], sheet][..., None]
    lapd = y - run * 2.34
    lap = np.exp(-np.clip(lapd, 0, None) / 0.05) * (run > 0)
    sidelap = np.exp(-((x / 0.8) % 1.0) * 0.8 / 0.02)
    rcol, rh = rust_layer(w, h, W, H)
    p6 = fit(ac("PaintedMetal011", "Color"), w, h, 1.5, W, H)
    patch = smooth(p6[:, :, 0] - p6[:, :, 2], 0.12, 0.3)
    where = smooth(clouds(w, h, 122, (4, 8, 16, 32), 1.7) + 0.55 * lap[:, None].astype(np.float32) + 0.12 * sidelap[None, :].astype(np.float32), 0.70, 1.0)
    gone = np.clip(patch * where * 1.2, 0, 1).astype(np.float32)
    # Rust washes down the slope below every patch.
    k = 512
    g = cv2.resize(gone, (w // 4, k), interpolation=cv2.INTER_AREA)
    wash = np.zeros_like(g)
    acc = np.zeros(g.shape[1], np.float32)
    for i in range(k):
        acc = np.maximum(acc * 0.985, g[i])
        wash[i] = acc
    wash = cv2.resize(wash, (w, h)) * fit(norm(ac("Leaking008", "Opacity")), w, h, 1.0, W, H)
    col = mix(col, np.broadcast_to(rgb(146, 98, 62), col.shape), np.clip(wash, 0, 1) * 0.55)
    col = mix(col, rcol * 1.1, gone * 0.9)
    leak = fit(ac("Leaking008", "Opacity"), w, h, 2.0, W, H)
    col = mix(col, np.broadcast_to(rgb(88, 82, 70), col.shape), leak * 0.22)
    leaf = smooth(clouds(w, h, 125, (32, 64, 128, 256)) + 0.35 * (1 - smooth(v, 0.0, 0.12)), 0.86, 1.05)
    col = mix(col, np.broadcast_to(rgb(70, 64, 46), col.shape), leaf * 0.5)
    rough = np.clip(0.50 + 0.18 * norm(s.mean(2)) + 0.3 * gone + 0.1 * leak, 0, 1)
    metal = np.clip(0.55 * worn * (1 - gone), 0, 1)
    height = 0.0005 * gone * (rh - 0.5) - 0.0015 * (lapd < 0.006)[:, None] * (run > 0)[:, None]
    save("RF_Roof", col, rough, metal, height.astype(np.float32), W, H, ao=np.ones_like(rough), wrap_v=False)


def teak():
    """Oiled teak gone silver at the ends: grain along u."""
    w = h = 2048
    W = H = 1.0
    a = tone(fit(ph("rosewood_veneer1", "diff"), w, h, 1.0, W, H, rot=True), rgb(122, 86, 58), 0.45)
    b = tone(fit(ph("weathered_planks", "diff"), w, h, 1.0, W, H), rgb(128, 108, 88), 0.8)
    m = smooth(clouds(w, h, 131, (4, 8, 16, 32), 4.0), 0.45, 0.9)
    col = mix(a, b, m * 0.45)
    band = np.random.default_rng(3).uniform(0.85, 1.12, 16).astype(np.float32)
    col *= band[(np.arange(h) // 128) % 16][:, None, None]
    grain = norm(fit(ph("rosewood_veneer1", "rough"), w, h, 1.0, W, H, rot=True))
    save("RF_Teak", col, 0.55 + 0.25 * grain, 0.0, 0.0003 * grain, W, H, ao=np.ones((h, w), np.float32))


def mark():
    """Faded off-white road paint on the launch deck, worn back to concrete."""
    w = h = 2048
    W = H = 2.0
    c = tone(fit(ph("concrete_floor_worn_02", "diff"), w, h, 2.0, W, H), rgb(146, 139, 127), 1.0)
    p = tone(fit(ph("painted_plaster_wall", "diff"), w, h, 2.0, W, H), rgb(196, 192, 180), 1.5)
    sc = norm(fit(ac("SurfaceImperfections013", "Opacity"), w, h, 1.0, W, H))
    gone = smooth(clouds(w, h, 141, (16, 32, 64, 128, 256)) + 0.35 * sc, 0.52, 0.78)
    save("RF_Mark", mix(p, c, gone * 0.9), 0.62 + 0.25 * gone, 0.0, -0.0004 * gone, W, H, ao=np.ones((h, w), np.float32))


def fabric():
    """Dark grey-green woven seat cloth."""
    w = h = 1024
    c = tone(fit(ph("denmin_fabric_02", "diff"), w, h, 0.5, 0.5, 0.5), rgb(62, 66, 60), 1.1)
    d = fit(ph("denmin_fabric_02", "disp"), w, h, 0.5, 0.5, 0.5)
    save("RF_Fabric", c * (0.9 + 0.14 * clouds(w, h, 151))[..., None], np.full((h, w), 0.92, np.float32), 0.0, 0.0006 * d, 0.5, 0.5)


JOBS = {
    "RF_Fabric": fabric,
    "RF_WallExt": wall_ext, "RF_WallInt": wall_int, "RF_Concrete": concrete, "RF_Floor": floor, "RF_Roof": roof, "RF_Teak": teak,
    "RF_Sage": lambda: painted("RF_Sage", (98, 108, 76), 0.55, seed=1),
    "RF_SageEdge": lambda: painted("RF_SageEdge", (98, 108, 76), 1.0, edge=True, seed=1),
    "RF_Cream": lambda: painted("RF_Cream", (196, 190, 174), 0.16, seed=2, gloss=0.34, metal_under=True, detail="blue_metal_plate"),
    "RF_CreamEdge": lambda: painted("RF_CreamEdge", (196, 190, 174), 1.0, edge=True, seed=2, gloss=0.34, metal_under=True, detail="blue_metal_plate"),
    "RF_Graphite": lambda: painted("RF_Graphite", (62, 65, 64), 0.18, seed=3, gloss=0.40, metal_under=True, detail="blue_metal_plate"),
    "RF_GraphiteEdge": lambda: painted("RF_GraphiteEdge", (62, 65, 64), 1.0, edge=True, seed=3, gloss=0.40, metal_under=True, detail="blue_metal_plate"),
    "RF_Olive": lambda: painted("RF_Olive", (84, 88, 66), 0.30, seed=4, gloss=0.55),
    "RF_OliveEdge": lambda: painted("RF_OliveEdge", (84, 88, 66), 1.0, edge=True, seed=4, gloss=0.55),
    "RF_Galv": lambda: bare("RF_Galv", (158, 160, 158), "Metal032", 1.0, 0.34, 0.62, 0.92, "Scratches005", 0.30, seed=1, keep=1.5),
    "RF_Steel": lambda: bare("RF_Steel", (176, 174, 168), "Metal009", 0.5, 0.22, 0.46, 1.0, "Scratches003", 0.22, seed=2),
    "RF_Dark": lambda: bare("RF_Dark", (58, 57, 55), "Metal029", 1.0, 0.36, 0.62, 0.85, "Scratches003", 0.20, seed=3),
    "RF_Rubber": lambda: bare("RF_Rubber", (34, 33, 32), "Rubber004", 0.5, 0.62, 0.90, 0.0, None, 0.15, seed=4),
    "RF_Plastic": lambda: bare("RF_Plastic", (74, 76, 74), "Plastic010", 0.5, 0.42, 0.62, 0.0, "Scratches003", 0.15, seed=5),
    "RF_Mark": lambda: mark(),
    "RF_Copper": lambda: bare("RF_Copper", (176, 106, 72), "Metal009", 0.5, 0.25, 0.5, 1.0, None, 0.35, seed=6, size=1024),
}
if __name__ == "__main__":
    for n, f in JOBS.items():
        if want(n):
            f()
