#!/usr/bin/env python3
"""Remnant cluster kit: its shared texture sets, out of the same CC0 scans as the robotics kit (tools/robotics/fetch_scans.py).

    python3 tools/clusters/make_textures.py <source folder> <out folder> [Name ...]

RC_Shell and RC_ShellEdge are height-aligned: v 0..1 is z 0..SHELL_H metres. The foot is burnt black and brown by the fall, soot
licks up from it, and the paint above is a dirty off-white like the enemy machines', chipped through dark primer to steel. The rest tile.
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "robotics"))
import make_textures as K  # noqa: E402  (reads the same two arguments)

SHELL_H = 5.0


def shell(name, edge, seed=7):
    w, h, W, H = 2048, 3072, 3.0, SHELL_H
    v = K.height_axis(h)
    a = K.tone(K.fit(K.ph("blue_metal_plate", "diff"), w, h, 1.5, W, H, (.13, 0)), K.rgb(176, 173, 165), .9)
    b = K.tone(K.fit(K.ph("metal_plate_02", "diff"), w, h, 1.5, W, H, (.4, .2)), K.rgb(150, 145, 134), 1.0)
    big = K.clouds(w, h, seed, (3, 6, 12, 24, 48), 1.6)
    col = K.mix(a, b, K.smooth(big, .42, .72) * .7)
    col *= (.86 + .24 * K.clouds(w, h, seed + 1, (16, 32, 64, 128), 1.6))[..., None]
    rough = .46 + .2 * K.norm(K.fit(K.ac("SurfaceImperfections003", "Opacity"), w, h, 1.5, W, H)) \
        + .12 * K.norm(K.fit(K.ac("SurfaceImperfections015", "Opacity"), w, h, 1.5, W, H))
    height = .0005 * (K.fit(K.ph("metal_plate_02", "disp"), w, h, 1.5, W, H) - .5) + .00025 * (K.fit(K.ac("PaintedPlaster017", "Displacement"), w, h, .5, W, H) - .5)
    metal = np.full((h, w), .25, np.float32)
    # Worn through: flecks and scrapes on faces, nearly all of it on edges; a brown stain creeps out from them.
    chip = np.maximum(K.fit(K.ac("PaintedMetal004", "Opacity"), w, h, 1.0, W, H, (.3, .1)), .9 * K.fit(K.ac("PaintedMetal002", "Opacity"), w, h, 1.0, W, H, (.1, .4)))
    steel = K.tone(K.fit(K.ac("Metal029", "Color"), w, h, 1.0, W, H), K.rgb(142, 136, 126), 1.2)
    if edge:
        gone = K.smooth(.6 * K.clouds(w, h, seed + 2, (32, 64, 128, 256), 1.6) + .3 * chip, .30, .60)
    else:
        gone = K.smooth(chip, .4, .8) * K.smooth(K.clouds(w, h, seed + 3, (4, 8, 16, 32), 1.6), .50, .78) * .85
    halo = np.clip(K.blur(gone, 9) * 1.6 - gone, 0, 1)
    col = K.mix(col, np.broadcast_to(K.rgb(62, 58, 54), col.shape), halo * .75)   # the dark primer shows round every chip
    # Whole patches scoured down to that primer, as on the machines.
    bare = K.smooth(K.clouds(w, h, seed + 9, (6, 12, 24, 48, 96), 1.3), .60, .66) * (.55 if not edge else .85)
    col = K.mix(col, K.tone(K.fit(K.ph("blue_metal_plate", "diff"), w, h, 1.0, W, H, (.6, .3)), K.rgb(70, 70, 70), 1.0), bare)
    height += -.00025 * bare
    rust, rh = K.rust_layer(w, h, W, H)
    under = K.mix(steel, rust, K.smooth(K.clouds(w, h, seed + 4, (16, 32, 64, 128), 1.6), .5, .8) * .75)
    col = K.mix(col, under, gone)
    metal = K.mix(metal, .85, gone)
    rough = K.mix(rough, .5, gone)
    height += -.0003 * gone
    # Oil and water down the faces.
    run = K.fit(K.ac("Leaking008", "Opacity"), w, h, 1.5, W, H, (.2, 0)) * K.smooth(K.clouds(w, h, seed + 5, (4, 8), .6), .3, .75)
    col = K.mix(col, np.broadcast_to(K.rgb(52, 44, 36), col.shape), run * .62)
    rough = K.mix(rough, .34, run * .5)
    # The fall: heat tint (straw, brown, blue) above, matt char below, licking up in tongues.
    tongue = K.clouds(w, h, seed + 6, (6, 12, 24, 48), .35)
    z = v * H
    char = 1 - K.smooth(z - .55 * tongue, .02, .32)
    tint = np.exp(-((z - .55 * tongue - .34) / .16) ** 2)
    col = K.mix(col, col * K.rgb(196, 138, 88) * 1.15, tint * .45)
    burnt = K.tone(K.fit(K.ph("rust_coarse_01", "diff"), w, h, 1.0, W, H), K.rgb(38, 33, 30), 1.4)
    ash = K.smooth(K.clouds(w, h, seed + 8, (24, 48, 96, 192), 1.6), .55, .85)
    burnt = K.mix(burnt, np.broadcast_to(K.rgb(104, 98, 90), burnt.shape), ash * .4)
    col = K.mix(col, burnt, char * .92)
    rough = K.mix(rough, .92, char)
    metal = metal * (1 - .9 * char)
    height += .0011 * char * (rh - .5)
    scr = K.fit(K.ac("Scratches003", "Opacity"), w, h, 1.0, W, H, (.2, .3))
    col = np.clip(col + (.09 * scr * (1 - char))[..., None], 0, 1)
    K.save(name, col, rough, metal, height.astype(np.float32), W, H, ao=np.ones_like(rough), wrap_v=False)


def char():
    """The heat shield's tiles: crazed, glazed char with pale ash in the pits."""
    w = h = 1024
    a = K.tone(K.fit(K.ph("rust_coarse_01", "diff"), w, h, 1.0, 1.0, 1.0), K.rgb(44, 37, 33), 1.5)
    c = K.clouds(w, h, 41, (8, 16, 32, 64, 128))
    col = K.mix(a, np.broadcast_to(K.rgb(122, 114, 104), a.shape), K.smooth(c, .62, .95) * .55)
    glaze = K.smooth(K.clouds(w, h, 42, (4, 8, 16)), .55, .8)
    K.save("RC_Char", col, .92 - .42 * glaze, 0.0, .0016 * (K.fit(K.ph("rust_coarse_01", "disp"), w, h, 1.0, 1.0, 1.0) - .5), 1.0, 1.0)


JOBS = {
    "RC_Shell": lambda: shell("RC_Shell", False), "RC_ShellEdge": lambda: shell("RC_ShellEdge", True), "RC_Char": char,
    "RC_Iron": lambda: K.bare("RC_Iron", (66, 60, 54), "Metal029", 1.0, .44, .74, .75, "Scratches003", .45, size=1024, seed=21, keep=1.4),
    "RC_Steel": lambda: K.bare("RC_Steel", (150, 143, 132), "Metal009", .5, .26, .52, 1.0, "Scratches005", .5, size=1024, seed=22, keep=1.3),
    "RC_Hose": lambda: K.bare("RC_Hose", (30, 28, 27), "Rubber004", .5, .55, .85, 0.0, None, .3, size=1024, seed=23),
    "RC_Bronze": lambda: K.bare("RC_Bronze", (104, 78, 58), "Metal009", .5, .3, .6, 1.0, "Scratches003", .6, size=1024, seed=24, keep=1.3),
}
if __name__ == "__main__":
    for n, f in JOBS.items():
        if K.want(n):
            f()
