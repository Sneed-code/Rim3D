#!/usr/bin/env python3
"""Power line kit: its own texture sets, composed out of CC0 photo scans (docs/design/power-wires.md).

    python3 tools/powerlines/fetch.py <source folder>
    python3 tools/powerlines/textures.py <source folder> <out folder> [Name ...]

Helpers and most scans are the robotics facility's (tools/robotics). The rest of the kit's surfaces (concrete dust, rubber,
dark steel) are the building site kit's (BS_Textures).
"""
import os
import sys

import cv2
import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "robotics"))
from make_textures import OUT, SRC, ac, clouds, fit, mix, norm, normal_from, ph, rd, rgb, save, smooth, tone, want  # noqa: E402

PARTS = f"{SRC}/parts/modular_electricity_poles/textures/modular_electricity_poles"
PNG = [cv2.IMWRITE_PNG_COMPRESSION, 3]
# The scan of the pole's skin is cut into 18 strips of 1 m; those three hold its dark foot.
FOOT = {(0, 2), (1, 5), (2, 3)}


def strips(kind, grey=False):
    """The pole's skin as one sheet, u 3 m along the pole, v 0.9 m round it, wrapping both ways."""
    im = rd(f"{PARTS}_{kind}_4k.jpg", grey)
    im = im.astype(np.float32)
    ch = 1 if grey else 3
    out = np.zeros((1024, 4096, ch), np.float32)
    sum_ = np.zeros((1024, 4096, 1), np.float32)
    use = [(r, c) for r in range(3) for c in range(6) if (r, c) not in FOOT]
    w, h = 600, 1352                                 # inside a strip's edges, pixels
    turn = 0
    for row in range(2):
        for k in range(4):
            r, c = use[turn * 4 % len(use)]
            turn += 1
            t = im[r * 1365 + 6:r * 1365 + 6 + h, c * 612 + 6:c * 612 + 6 + w].reshape(h, w, ch)
            t = np.rot90(t)                          # the grain runs along u
            if k % 2:
                t = t[::-1]
            fy = np.clip(np.minimum(np.arange(w) + 1, w - np.arange(w)) / 60.0, 0, 1)[:, None, None]
            fx = np.clip(np.minimum(np.arange(h) + 1, h - np.arange(h)) / 260.0, 0, 1)[None, :, None]
            m = (fx * fy).astype(np.float32) + 1e-4
            ys = (np.arange(w) + row * 512 - 44) % 1024
            xs = (np.arange(h) + k * 1024 + row * 430) % 4096
            np.add.at(out, np.ix_(ys, xs), t * m)
            np.add.at(sum_, np.ix_(ys, xs), m)
    out /= sum_
    return out[:, :, 0] if grey else out


def pole():
    """Treated pole: brown gone grey on the weather side, drying cracks, black runs of creosote."""
    col, arm = strips("diff"), strips("arm")
    lum = col.mean(2)
    v = np.arange(1024, dtype=np.float32)[:, None] / 1024
    grey = smooth(0.5 + 0.5 * np.cos(2 * np.pi * (v - 0.2)) + 0.5 * (clouds(4096, 1024, 5, (4, 8, 16, 32)) - 0.5), 0.45, 0.95)
    col = mix(col * 1.18, tone(col, rgb(124, 116, 104), 1.15), grey * 0.65)
    crack = 1 - smooth(lum / max(1e-4, float(lum.mean())), 0.28, 0.62)
    run = smooth(clouds(4096, 1024, 9, (3, 6, 12), 14.0), 0.66, 0.92) * smooth(clouds(4096, 1024, 10, (6, 12)), 0.3, 0.7)
    col = mix(col, col * rgb(70, 62, 54) / rgb(140, 140, 140), run * 0.75)
    rough = np.clip(arm[:, :, 1] - 0.25 * run + 0.05 * grey, 0.3, 1)
    write("PL_Pole", col, strips("nor_gl"), rough, 0, turn=True, extra=-0.0016 * crack, W=3.0, H=0.9)


def log():
    """Peeled log: honey-coloured, silvered along one side, bark left in shreds and the marks of the draw knife."""
    c = strips("diff")
    v = np.arange(1024, dtype=np.float32)[:, None] / 1024
    c = np.roll(c, (260, 900), (0, 1))
    n = np.roll(strips("nor_gl"), (260, 900), (0, 1))
    side = smooth(0.5 + 0.5 * np.cos(2 * np.pi * (v - 0.6)) + 0.6 * (clouds(4096, 1024, 15, (4, 8, 16, 32)) - 0.5), 0.3, 0.9)
    col = mix(tone(c, rgb(128, 101, 73), 1.0), tone(c, rgb(128, 121, 109), 0.95), side * 0.85)
    knife = clouds(4096, 1024, 16, (24, 48), 0.25)
    col = col * (0.90 + 0.18 * knife)[..., None]
    bark = tone(fit(ph("bark_willow", "diff"), 4096, 1024, 1.0, 3.0, 0.9, rot=True), rgb(86, 66, 48), 1.2)
    left = smooth(clouds(4096, 1024, 17, (6, 12, 24, 48, 96), 1.4), 0.62, 0.70)
    col = mix(col, bark, left)
    bd = fit(ph("bark_willow", "disp"), 4096, 1024, 1.0, 3.0, 0.9, rot=True)
    write("PL_Log", col, n, np.clip(0.74 + 0.16 * left - 0.08 * knife, 0, 1), 0, turn=True,
          extra=0.0012 * knife + left * (0.002 + 0.004 * bd), W=3.0, H=0.9)


def write(name, col, nor, rough, metal, turn=False, extra=None, W=1.0, H=1.0):
    """A set whose bumps come from the scan's own normal map, with more height laid over it."""
    n = nor * 2 - 1
    if turn:                                         # the picture was turned a quarter: so are the bumps' directions
        n = np.dstack([-n[:, :, 1], n[:, :, 0], n[:, :, 2]])
    h, w = rough.shape
    if extra is not None:
        e = normal_from(extra, W / w, H / h)
        n = np.dstack([n[:, :, 0] + e[:, :, 0] / np.maximum(e[:, :, 2], .2), n[:, :, 1] + e[:, :, 1] / np.maximum(e[:, :, 2], .2), n[:, :, 2]])
    n /= np.maximum(1e-4, np.linalg.norm(n, axis=2, keepdims=True))
    u8 = lambda a: (np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)
    cv2.imwrite(f"{OUT}/T_{name}_BaseColor.png", u8(col)[:, :, ::-1], PNG)
    cv2.imwrite(f"{OUT}/T_{name}_Normal.png", u8(n * 0.5 + 0.5)[:, :, ::-1], PNG)
    cv2.imwrite(f"{OUT}/T_{name}_ORM.png", u8(np.dstack([np.ones_like(rough), rough, np.full_like(rough, metal)]))[:, :, ::-1], PNG)
    print(name, w, h, flush=True)


def parts():
    """The scanned fittings' own sheet (Poly Haven "Modular Electricity Poles", CC0), as it is."""
    for kind, to in (("diff", "BaseColor"), ("nor_gl", "Normal"), ("arm", "ORM")):
        cv2.imwrite(f"{OUT}/T_PL_Parts_{to}.png", cv2.imread(f"{PARTS}_pieces_{kind}_4k.jpg"), PNG)
    print("PL_Parts", flush=True)


def zinc():
    """Hot-dipped steel after some years outside: dull, spangled, with white bloom, and rust where water stands."""
    N, W = 2048, 2.0
    a = tone(fit(ac("Metal032", "Color"), N, N, 1.0, W, W), rgb(140, 143, 142), 1.5)
    b = tone(fit(ph("concrete_wall_006", "diff"), N, N, 1.0, W, W), rgb(168, 170, 166), 0.9)
    bloom = smooth(clouds(N, N, 31, (6, 12, 24, 48, 96)), 0.45, 0.85)
    col = mix(a, b, bloom * 0.45)
    rust = tone(fit(ph("rust_coarse_01", "diff"), N, N, 1.0, W, W), rgb(98, 64, 44), 1.0)
    speck = smooth(clouds(N, N, 32, (64, 128, 256, 512)), 0.66, 0.84) * smooth(clouds(N, N, 33, (6, 12, 24)), 0.45, 0.8)
    r = np.maximum(0.75 * speck, smooth(clouds(N, N, 34, (16, 32, 64, 128, 256)), 0.90, 0.99))
    halo = smooth(cv2.GaussianBlur(r, (0, 0), 14), 0.08, 0.6)
    col = mix(col, col * rgb(190, 150, 118) / rgb(200, 200, 200), halo * 0.5)
    col = mix(col, rust, r * 0.9)
    s = norm(fit(ac("SurfaceImperfections001", "Opacity"), N, N, 1.0, W, W))
    save("PL_Zinc", col, np.clip(0.42 + 0.14 * s + 0.16 * bloom + 0.3 * r, 0, 1), np.clip(0.92 - 0.35 * bloom - 0.85 * r, 0, 1),
         0.0005 * r + 0.00012 * s + 0.0002 * bloom, W, W, ao=np.ones((N, N), np.float32))


def concrete():
    """A footing cast in the ground: grey, pocked, green and earth-stained."""
    N, W = 2048, 2.0
    d = fit(ph("concrete_floor_worn_02", "disp"), N, N, 2.0, W, W)
    col = tone(fit(ph("concrete_floor_worn_02", "diff"), N, N, 2.0, W, W), rgb(148, 143, 132), 1.4)
    moss = smooth(1 - norm(fit(ph("worn_mossy_plasterwall", "diff"), N, N, 2.0, W, W).mean(2)), 0.5, 0.95) * smooth(clouds(N, N, 41), 0.3, 0.7)
    col = mix(col, np.broadcast_to(rgb(84, 86, 60), col.shape), moss * 0.6)
    soil = smooth(clouds(N, N, 42, (6, 12, 24, 48, 96)), 0.5, 0.9)
    col = mix(col, np.broadcast_to(rgb(122, 96, 72), col.shape), soil * 0.45)
    pts = np.zeros((N, N), np.float32)
    g = np.random.default_rng(4)
    pts[g.integers(0, N, 3500), g.integers(0, N, 3500)] = g.random(3500)
    pores = np.clip(cv2.GaussianBlur(pts, (0, 0), 1.8) * 16, 0, 1)
    save("PL_Concrete", col * (1 - 0.4 * pores)[..., None], np.clip(0.82 + 0.1 * d + 0.05 * moss, 0, 1), 0.0, 0.004 * d - 0.002 * pores, W, W)


def glaze():
    """Brown porcelain: a glossy glaze with crawl marks, dust baked on and rain washed through it."""
    N, W = 1024, 0.5
    c = clouds(N, N, 51, (4, 8, 16, 32, 64))
    im = norm(fit(ac("SurfaceImperfections003", "Opacity"), N, N, 0.5, W, W))
    sp = norm(fit(ac("SurfaceImperfections017", "Opacity"), N, N, 0.5, W, W))
    base = tone(fit(ac("Metal029", "Color"), N, N, 0.5, W, W), rgb(74, 38, 26), 0.9) * (0.75 + 0.6 * c)[..., None]
    dust = np.clip(0.55 * smooth(sp, 0.35, 0.9) + 0.35 * smooth(im, 0.4, 0.95), 0, 1) * smooth(clouds(N, N, 52), 0.2, 0.8)
    col = mix(base, np.broadcast_to(rgb(128, 112, 94), base.shape), dust * 0.55)
    save("PL_Glaze", col, np.clip(0.12 + 0.10 * im + 0.55 * dust, 0, 1), 0.0, 0.00012 * c + 0.00006 * dust, W, W, ao=np.ones((N, N), np.float32))


def wire():
    """Bare copper rope, u 12 cm along it, v once round: twelve strands laid in a twist, brown with green in the grooves."""
    w, h, W, H = 1024, 512, 0.12, 0.038
    u = np.arange(w, dtype=np.float32)[None, :] / w
    v = np.arange(h, dtype=np.float32)[:, None] / h
    s = (v * 12 + u * 6) % 1.0
    k = np.floor(v * 12 + u * 6).astype(int) % 12
    lay = np.sqrt(np.clip(1 - (2 * s - 1) ** 2, 0, 1))
    per = np.random.default_rng(6).uniform(0.82, 1.16, 12).astype(np.float32)[k]
    m = fit(ac("Metal009", "Color"), w, h, W, W, H)
    c = clouds(w, h, 61, (8, 16, 32, 64))
    col = tone(m, rgb(112, 74, 52), 1.6) * (per * (0.55 + 0.5 * lay))[..., None]
    patina = (1 - smooth(lay, 0.25, 0.8)) * 0.8 + smooth(c, 0.55, 0.85) * 0.6
    col = mix(col, tone(m, rgb(96, 118, 100), 1.2), np.clip(patina, 0, 1) * 0.6)
    save("PL_Wire", col, np.clip(0.42 + 0.35 * patina, 0, 1), np.clip(0.95 - 0.8 * patina, 0.1, 1), 0.0011 * lay + 0.00005 * c, W, H,
         ao=0.45 + 0.55 * smooth(lay, 0.1, 0.8))


def copper():
    """Copper rod and rope that has hung outside: brown, green where the rain sits, bright only where it was just bent."""
    N, W = 1024, 0.5
    m = fit(ac("Metal009", "Color"), N, N, 0.5, W, W)
    c = clouds(N, N, 81, (8, 16, 32, 64, 128))
    g = smooth(clouds(N, N, 82, (6, 12, 24, 48, 96)), 0.55, 0.85)
    col = mix(tone(m, rgb(120, 76, 50), 1.5) * (0.65 + 0.6 * c)[..., None], tone(m, rgb(98, 120, 102), 1.2), g * 0.75)
    s = norm(fit(ac("SurfaceImperfections001", "Opacity"), N, N, 0.5, W, W))
    save("PL_Copper", col, np.clip(0.34 + 0.2 * s + 0.35 * g, 0, 1), np.clip(0.95 - 0.8 * g, 0, 1), 0.0002 * s + 0.0002 * g, W, W, ao=np.ones((N, N), np.float32))


def soil():
    """Dug earth, trodden down again: clods, grit and bits of leaf."""
    N, W = 2048, 1.0
    mud = tone(fit(ph("brown_mud_leaves_01", "diff"), N, N, 1.0, W, W), rgb(92, 72, 54), 1.1)
    grit = tone(fit(ph("gravel_floor", "diff"), N, N, 0.5, W, W), rgb(112, 92, 72), 1.0)
    m = smooth(clouds(N, N, 71, (8, 16, 32, 64)), 0.45, 0.85)
    d = fit(ph("brown_mud_leaves_01", "disp"), N, N, 1.0, W, W)
    g = fit(ph("gravel_floor", "disp"), N, N, 0.5, W, W)
    c = clouds(N, N, 72, (4, 8, 16, 32))
    save("PL_Soil", mix(mud, grit, m) * (0.78 + 0.35 * c)[..., None], np.full((N, N), 0.93, np.float32), 0.0, 0.012 * d + 0.004 * g * m + 0.006 * c, W, W)


if __name__ == "__main__":
    for name_, make in {"PL_Pole": pole, "PL_Log": log, "PL_Parts": parts, "PL_Zinc": zinc, "PL_Concrete": concrete, "PL_Glaze": glaze,
                        "PL_Wire": wire, "PL_Soil": soil, "PL_Copper": copper}.items():
        if want(name_):
            make()
