#!/usr/bin/env python3
"""Remnant cluster kit: its shared texture sets, out of the same CC0 scans as the robotics kit (tools/robotics/fetch_scans.py).

    python3 tools/clusters/make_textures.py <source folder> <out folder> [Name ...]

RC_Shell and RC_ShellEdge are height-aligned: v 0..1 is z 0..SHELL_H metres. The foot is burnt black and brown by the fall, soot
licks up from it, and the paint above is off-white like the enemy machines': clean, with soft patches and fine grain of its own. WEAR
(0 to 1) is the layer on top: chips through dark primer to steel, scoured patches, runs of oil. It has to look good at 0. The rest tile.
"""
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "robotics"))
import make_textures as K  # noqa: E402  (reads the same two arguments)

SHELL_H = 5.0
WEAR = float(os.environ.get("WEAR", .35))


def shell(name, edge, seed=7):
    w, h, W, H = 2048, 3072, 3.0, SHELL_H
    v = K.height_axis(h)
    a = K.tone(K.fit(K.ph("blue_metal_plate", "diff"), w, h, 1.5, W, H, (.13, 0)), K.rgb(196, 192, 183), .9)
    b = K.tone(K.fit(K.ph("metal_plate_02", "diff"), w, h, 1.5, W, H, (.4, .2)), K.rgb(178, 173, 162), 1.0)
    big = K.clouds(w, h, seed, (3, 6, 12, 24, 48), 1.6)
    plaster = K.fit(K.ac("PaintedPlaster017", "Color"), w, h, .7, W, H, (.2, .6)).mean(-1)
    plaster = plaster / plaster.mean()
    col = K.mix(a, b, K.smooth(big, .42, .72) * .35)
    col = col.mean((0, 1)) + (col - col.mean((0, 1))) * (.45 + .4 * WEAR)     # the scans' own stains are wear too
    col = col * (plaster ** 1.4 * (.93 + .13 * K.clouds(w, h, seed + 1, (16, 32, 64, 128), 1.6)))[..., None]
    rough = .46 + .2 * K.norm(K.fit(K.ac("SurfaceImperfections003", "Opacity"), w, h, 1.5, W, H)) \
        + .12 * K.norm(K.fit(K.ac("SurfaceImperfections015", "Opacity"), w, h, 1.5, W, H))
    height = .0005 * (K.fit(K.ph("metal_plate_02", "disp"), w, h, 1.5, W, H) - .5) + .00025 * (K.fit(K.ac("PaintedPlaster017", "Displacement"), w, h, .5, W, H) - .5)
    metal = np.full((h, w), .25, np.float32)
    # Worn through: flecks and scrapes on faces, nearly all of it on edges; a brown stain creeps out from them.
    chip = np.maximum(K.fit(K.ac("PaintedMetal004", "Opacity"), w, h, 1.0, W, H, (.3, .1)), .9 * K.fit(K.ac("PaintedMetal002", "Opacity"), w, h, 1.0, W, H, (.1, .4)))
    steel = K.tone(K.fit(K.ac("Metal029", "Color"), w, h, 1.0, W, H), K.rgb(142, 136, 126), 1.2)
    if edge:
        gone = K.smooth(.6 * K.clouds(w, h, seed + 2, (32, 64, 128, 256), 1.6) + .3 * chip, .60 - .30 * WEAR, .90 - .42 * WEAR) * min(1, .4 + WEAR)
    else:
        gone = K.smooth(chip, .4, .8) * K.smooth(K.clouds(w, h, seed + 3, (4, 8, 16, 32), 1.6), .50, .78) * .85 * WEAR
    halo = np.clip(K.blur(gone, 9) * 1.6 - gone, 0, 1)
    col = K.mix(col, np.broadcast_to(K.rgb(62, 58, 54), col.shape), halo * .75)   # the dark primer shows round every chip
    # Whole patches scoured down to that primer, as on the machines.
    bare = K.smooth(K.clouds(w, h, seed + 9, (6, 12, 24, 48, 96), 1.3), .60, .66) * (.35 if not edge else .45) * WEAR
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
    col = K.mix(col, np.broadcast_to(K.rgb(52, 44, 36), col.shape), run * .80 * WEAR)
    rough = K.mix(rough, .34, run * .5 * WEAR)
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
    col = np.clip(col + (.09 * WEAR * scr * (1 - char))[..., None], 0, 1)
    K.save(name, col, rough, metal, height.astype(np.float32), W, H, ao=np.ones_like(rough), wrap_v=False)


def char():
    """The heat shield's tiles: crazed, glazed char with pale ash in the pits."""
    w = h = 1024
    a = K.tone(K.fit(K.ph("rust_coarse_01", "diff"), w, h, 1.0, 1.0, 1.0), K.rgb(44, 37, 33), 1.5)
    c = K.clouds(w, h, 41, (8, 16, 32, 64, 128))
    col = K.mix(a, np.broadcast_to(K.rgb(122, 114, 104), a.shape), K.smooth(c, .62, .95) * .55)
    glaze = K.smooth(K.clouds(w, h, 42, (4, 8, 16)), .55, .8)
    K.save("RC_Char", col, .92 - .42 * glaze, 0.0, .0016 * (K.fit(K.ph("rust_coarse_01", "disp"), w, h, 1.0, 1.0, 1.0) - .5), 1.0, 1.0)


def ember(name, hot, dull, seed):
    """Something burning under a crust: bright cracks between dark plates, never one even colour. Half a metre a tile, twice each way."""
    w = h = 512
    big, small = K.clouds(w, h, seed, (4, 8, 16, 32), 1.4), K.clouds(w, h, seed + 1, (16, 32, 64, 128), 1.2)
    vein = 1 - np.abs(2 * K.norm(.7 * big + .3 * small) - 1)
    heat = np.clip(.18 + 1.1 * K.smooth(vein, .45, .98) + .5 * K.smooth(K.clouds(w, h, seed + 2, (2, 4, 8), 1.2), .45, .8) - .35 * small, 0, 1)
    glow = K.mix(np.broadcast_to(np.array(dull, np.float32), (h, w, 3)), np.broadcast_to(np.array(hot, np.float32), (h, w, 3)), heat ** 1.5)
    crust = K.tone(K.fit(K.ph("rust_coarse_01", "diff"), w, h, .5, 1.0, 1.0), K.rgb(40, 30, 26), 1.3)
    K.save(name, K.mix(crust, np.clip(glow, 0, 1), heat * .8), .85 - .3 * heat, 0.0, (.003 * (1 - heat)).astype(np.float32), 1.0, 1.0)
    Image.fromarray(np.uint8(np.clip(glow, 0, 1) * 255)).save(os.path.join(K.OUT, f"T_{name}_Emissive.png"))


def lit(name, colour, seed):
    """A lit tube or slit: hot in a slow uneven stream, with fine threads in it, so it never reads as one flat colour."""
    w = h = 512
    stream = .55 * K.clouds(w, h, seed, (2, 4, 8), 1.0) + .45 * K.norm(K.clouds(w, h, seed + 1, (32, 64), .15))
    k = (.34 + .66 * K.smooth(stream, .25, .85))[..., None]
    glow = np.clip(np.array(colour, np.float32) * k + .10 * K.smooth(stream, .72, .95)[..., None], 0, 1)
    K.save(name, glow * .5 + .02, .35 + .2 * stream, 0.0, (.0008 * stream).astype(np.float32), 1.0, 1.0)
    Image.fromarray(np.uint8(glow * 255)).save(os.path.join(K.OUT, f"T_{name}_Emissive.png"))


JOBS = {
    "RC_Cold": lambda: lit("RC_Cold", (.98, .30, .19), 81), "RC_Pale": lambda: lit("RC_Pale", (.81, .90, .98), 91), "RC_Milk": lambda: lit("RC_Milk", (.58, .69, .68), 95),
    "RC_Ember": lambda: ember("RC_Ember", (1.0, .62, .26), (.34, .05, .012), 61), "RC_Cinder": lambda: ember("RC_Cinder", (.72, .16, .035), (.06, .010, .005), 71),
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
