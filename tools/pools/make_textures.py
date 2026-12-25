#!/usr/bin/env python3
"""Swimming pools: composes their shared texture sets (BaseColor, Normal OpenGL, ORM) out of CC0 photo scans.

    python3 tools/pools/make_textures.py <source folder> <out folder> [Name ...]

Every sheet is 2 x 2 m at 1,024 pixels a metre and repeats both ways. PL_Tile: 10 cm hand-pressed glazed tiles for walls and
floor. PL_Mosaic: 5 cm deep green-blue glass mosaic for the waterline and the lane line. PL_Coping: honed travertine for the
edge. PL_Steel: drawn stainless tube. PL_Rubber: feet and treads. Clean by nature (docs/design/art-playbook.md): lime and
dirt have their own places, the grout and the waterline.
"""
import importlib.util
import os
import sys

import cv2
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
SRC, OUT, NAMES = sys.argv[1], sys.argv[2], set(sys.argv[3:])
sys.argv = [sys.argv[0], SRC, OUT]
spec = importlib.util.spec_from_file_location("rf_tex", os.path.join(HERE, "..", "robotics", "make_textures.py"))
K = importlib.util.module_from_spec(spec)
spec.loader.exec_module(K)
fit, ph, ac, tone, rgb, mix, norm, smooth, clouds, blur, save = (getattr(K, n) for n in "fit ph ac tone rgb mix norm smooth clouds blur save".split())
N, M = 2048, 2.0


def grid(size, joint, seed, wobble=0.0006, tilt=1.0):
    """Tiles of `size` metres: how far inside its tile each point is (metres), the tile's own numbers, and where in it."""
    r = np.random.default_rng(seed)
    n = round(M / size)
    p = (np.arange(N, dtype=np.float32) + 0.5) * M / N
    x, y = np.meshgrid(p, p)
    wx = (clouds(N, N, seed + 1, (8, 16, 32)) - .5) * wobble * 2
    wy = (clouds(N, N, seed + 2, (8, 16, 32)) - .5) * wobble * 2
    ix, iy = np.floor(x / size).astype(int) % n, np.floor(y / size).astype(int) % n
    # Each tile a hair off its place and size, as laid by hand.
    ox, oy = ((r.random((2, n, n)).astype(np.float32) - .5) * joint * .5)
    fx = x + wx - (np.floor(x / size) + .5) * size - ox[iy, ix]
    fy = y + wy - (np.floor(y / size) + .5) * size - oy[iy, ix]
    half, round_ = size / 2 - joint / 2, size * .045
    dx, dy = np.maximum(np.abs(fx) - half + round_, 0), np.maximum(np.abs(fy) - half + round_, 0)
    inside = round_ - np.hypot(dx, dy) + np.minimum(half - round_ - np.maximum(np.abs(fx), np.abs(fy)), 0) * 0
    edge = np.minimum(inside, half - np.maximum(np.abs(fx), np.abs(fy)))
    own = r.random((8, n, n)).astype(np.float32)
    return edge, own[:, iy, ix], fx / size, fy / size


def tiles(name, size, joint, seed, shades, spread, gloss, chip_share, bow):
    edge, own, fx, fy = grid(size, joint, seed)
    on = smooth(edge, 0.0, 0.0011)
    glaze = norm(fit(ac("Porcelain001", "Roughness"), N, N, 1.0, M, M))
    wear = norm(fit(ac("SurfaceImperfections003", "Opacity"), N, N, 1.0, M, M))
    slow = clouds(N, N, seed + 9, (3, 6, 12, 24))
    fine = clouds(N, N, seed + 10, (64, 128, 256))
    # Which shade a tile was fired in, and how the glaze pooled in it: paler at the rim where it ran thin.
    pick = own[0] * (len(shades) - 1)
    lo = np.floor(pick).astype(int)
    S = np.array(shades, np.float32) / 255.0
    col = S[lo] + (S[np.minimum(lo + 1, len(shades) - 1)] - S[lo]) * (pick - lo)[..., None]
    col = col * (1 + (own[1] - .5) * spread)[..., None]
    thin = 1 - smooth(edge, 0.0008, size * .09)
    pool = smooth(clouds(N, N, seed + 11, (16, 32, 64)), .35, .8)
    col = np.clip(col * (0.95 + .10 * pool - .03 * fine)[..., None] + thin[..., None] * .07, 0, 1)
    # Specks of iron burnt through the glaze.
    r = np.random.default_rng(seed + 12)
    speck = cv2.GaussianBlur((r.random((N, N)) > .99985).astype(np.float32), (0, 0), 1.3) * 9
    col = mix(col, np.broadcast_to(rgb(86, 74, 60), col.shape), np.clip(speck, 0, 1) * .6)
    # A few corners chipped to the clay.
    corner = np.abs(fx) + np.abs(fy)
    chip = (own[2] < chip_share) * smooth(corner + .10 * (clouds(N, N, seed + 13, (64, 128)) - .5), .86, .88) * on
    clay = tone(fit(ac("Travertine009", "Color"), N, N, 1.0, M, M), rgb(196, 176, 150), 1.4)
    col = mix(col, clay, chip)
    # The grout: scanned cement, sandy, darker in places where it stays wet longest.
    grout = tone(fit(ph("concrete_wall_006", "diff"), N, N, 1.0, M, M), rgb(176, 174, 164), 1.6)
    grout = grout * (0.80 + .28 * slow)[..., None]
    col = mix(grout, col, on)
    lime = smooth(wear * .7 + slow * .5, .78, 1.05) * on
    col = mix(col, np.broadcast_to(rgb(226, 230, 224), col.shape), lime * .10)
    rough = gloss + .05 * glaze + .06 * fine + .16 * lime + .42 * chip
    rough = 0.80 * (1 - on) + rough * on
    # Heights in metres: bowed faces, each tile tipped a little, the glaze's orange peel, joints 1.5 mm deep.
    dome = (1 - np.clip(fx ** 2 + fy ** 2, 0, .5) * 2) * bow
    tip = ((own[3] - .5) * fx + (own[4] - .5) * fy) * .0016
    height = on * (.0015 + dome + tip + .00005 * fine + .00012 * pool) + (1 - on) * .0003 * fit(ph("concrete_wall_006", "disp"), N, N, 1.0, M, M) - .0009 * chip
    save(name, col, rough, 0.0, height, M, M, ao=0.55 + .45 * smooth(edge, -.0015, .002))


def coping():
    """Honed travertine: the scan's own bands and holes, softly worn, a grain one's feet can hold."""
    a = fit(ac("Travertine009", "Color"), N, N, 1.0, M, M)
    b = fit(ac("Travertine013", "Color"), N, N, 1.0, M, M, off=(.31, .17))
    c = smooth(clouds(N, N, 71, (2, 4, 8, 16)), .35, .7)
    col = mix(tone(a, rgb(206, 192, 168), 1.35), tone(b, rgb(196, 184, 164), 1.25), c)
    hole = smooth(norm(fit(ac("Travertine009", "Displacement"), N, N, 1.0, M, M)), .25, .55)  # its open pores
    fine = clouds(N, N, 72, (128, 256, 512))
    col = col * (1 - .22 * hole + .07 * (fine - .5))[..., None]
    rough = .50 + .14 * fine + .22 * hole + .08 * c
    height = -.0011 * hole + .00022 * fine + .0004 * norm(fit(ac("Travertine009", "Displacement"), N, N, 1.0, M, M))
    save("PL_Coping", np.clip(col, 0, 1), rough, 0.0, height, M, M, ao=1 - .45 * hole)


def steel():
    """Stainless tube: drawn lines along it, hand polish, water spots."""
    a = tone(fit(ac("Metal009", "Color"), N, N, 1.0, M, M), rgb(196, 198, 200), .9)
    line = norm(fit(ac("Metal009", "Roughness"), N, N, .5, M, M))
    spot = norm(fit(ac("SurfaceImperfections001", "Opacity"), N, N, 1.0, M, M))
    scr = norm(fit(ac("Scratches003", "Opacity"), N, N, 1.0, M, M)) if os.path.exists(f"{SRC}/acg/Scratches003/Scratches003_2K-JPG_Opacity.jpg") else line
    c = clouds(N, N, 81, (4, 8, 16, 32))
    col = np.clip(a * (0.93 + .08 * line + .06 * c - .10 * spot)[..., None], 0, 1)
    rough = .15 + .09 * line + .16 * spot + .08 * scr + .06 * c
    save("PL_Steel", col, rough, 1.0, .00004 * line + .00003 * scr, M, M, ao=np.ones((N, N), np.float32))


def rubber():
    a = tone(fit(ac("Rubber004", "Color"), N, N, 1.0, M, M), rgb(52, 55, 58), 1.2)
    fine = clouds(N, N, 91, (64, 128, 256))
    save("PL_Rubber", np.clip(a * (.9 + .2 * fine)[..., None], 0, 1), .62 + .2 * fine, 0.0, .0003 * norm(fit(ac("Rubber004", "Displacement"), N, N, 1.0, M, M)), M, M)


SETS = {
    "PL_Tile": lambda: tiles("PL_Tile", .10, .004, 11, [(206, 226, 222), (188, 216, 214), (216, 232, 226), (172, 206, 206)], .10, .10, .02, .0005),
    "PL_Mosaic": lambda: tiles("PL_Mosaic", .05, .0035, 31, [(28, 92, 108), (18, 72, 92), (42, 116, 124), (24, 60, 84), (70, 142, 142)], .30, .07, .01, .0003),
    "PL_Coping": coping, "PL_Steel": steel, "PL_Rubber": rubber,
}
if __name__ == "__main__":
    for n, fn in SETS.items():
        if not NAMES or n in NAMES:
            fn()
