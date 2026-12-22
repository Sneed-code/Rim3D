#!/usr/bin/env python3
"""Building site kit: its own texture sets, composed out of CC0 photo scans (docs/design/build-stages.md).

    python3 tools/buildsite/textures.py <source folder> <out folder> [Name ...]

Same sources and helpers as the robotics facility (tools/robotics/fetch_scans.py, make_textures.py), which also makes the
sets this kit shares with it (kit.SHARED).
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "robotics"))
from make_textures import ac, blur, clouds, fit, mix, norm, ph, rgb, save, smooth, tone, want  # noqa: E402

N = 2048


def timber():
    """Fresh sawn softwood: grain along u, saw marks across it, a trace of boot dirt and a few knots (new: age comes on top, by rules)."""
    W = H = 1.0
    col = tone(fit(ph("oak_wood_planks", "diff"), N, N, 1.0, W, H), rgb(186, 152, 108), 0.95)
    band = np.random.default_rng(7).uniform(0.86, 1.10, 16).astype(np.float32)
    col = col * band[(np.arange(N) // 128) % 16][:, None, None]
    grain = norm(fit(ph("oak_wood_planks", "rough"), N, N, 1.0, W, H))
    saw = 0.5 + 0.5 * np.sin(np.arange(N) / N * 2 * np.pi * 170 + 3 * clouds(N, N, 21, (4, 8), 2.0))
    col = col * (1 - 0.05 * saw)[..., None]
    dirt = smooth(clouds(N, N, 22, (6, 12, 24, 48, 96)), 0.55, 0.95)
    col = mix(col, tone(fit(ph("brown_mud_leaves_01", "diff"), N, N, 1.0, W, H), rgb(92, 74, 56), 0.6), dirt * 0.14)
    save("BS_Timber", col, 0.62 + 0.25 * grain + 0.08 * dirt, 0.0, 0.0004 * grain + 0.00015 * saw, W, H, ao=np.ones((N, N), np.float32))


def ply():
    """Formwork board that has been used before: film-brown ply, cement smeared and splashed over it."""
    W = H = 2.0
    col = tone(fit(ph("oak_wood_planks", "diff"), N, N, 2.0, W, H, rot=True), rgb(120, 86, 58), 0.8)
    cement = tone(fit(ph("dirty_concrete", "diff"), N, N, 2.0, W, H), rgb(160, 155, 146), 1.0)
    smear = smooth(clouds(N, N, 31, (4, 8, 16, 32, 64, 128), 0.5), 0.48, 0.80)
    splash = smooth(clouds(N, N, 32, (64, 128, 256)), 0.74, 0.86)
    m = np.clip(smear * 0.75 + splash, 0, 1)
    scr = fit(ac("Scratches003", "Opacity"), N, N, 1.0, W, H)
    col = np.clip(mix(col, cement, m) * (1 + 0.25 * scr[..., None]), 0, 1)
    save("BS_Ply", col, 0.48 + 0.38 * m, 0.0, 0.0008 * m, W, H, ao=np.ones((N, N), np.float32))


def tubes():
    """Scaffold tube: galvanised steel gone dull, rust in patches, cement drips."""
    W = H = 1.0
    col = tone(fit(ac("Metal032", "Color"), N, N, 1.0, W, H), rgb(140, 141, 138), 1.4)
    rust = tone(fit(ph("rust_coarse_01", "diff"), N, N, 1.0, W, H), rgb(108, 62, 38), 1.0)
    r = smooth(clouds(N, N, 41, (5, 10, 20, 40, 80, 160)), 0.60, 0.80)
    drips = smooth(clouds(N, N, 42, (32, 64, 128)), 0.80, 0.90)
    col = mix(mix(col, rust, r), rgb(168, 163, 154) * np.ones_like(col), drips * 0.8)
    save("BS_Tube", col, 0.42 + 0.40 * r + 0.3 * drips, np.clip(0.9 - 0.8 * r - 0.8 * drips, 0, 1), 0.0005 * r + 0.0008 * drips, W, H, ao=np.ones((N, N), np.float32))


def stone():
    """Cut stone: chisel-rough, dusty."""
    W = H = 1.0
    d = fit(ph("rough_concrete", "disp"), N, N, 1.0, W, H)
    c = clouds(N, N, 51, (4, 8, 16, 32, 64))
    col = tone(fit(ph("rough_concrete", "diff"), N, N, 1.0, W, H), rgb(150, 144, 134), 1.3) * (0.84 + 0.3 * c)[..., None]
    save("BS_Stone", np.clip(col, 0, 1), 0.80 + 0.14 * norm(d), 0.0, 0.006 * d + 0.002 * c, W, H)


def dust():
    """Sawdust and grit trodden into the ground."""
    W = H = 1.0
    grit = tone(fit(ph("gravel_floor", "diff"), N, N, 0.5, W, H), rgb(150, 124, 92), 1.0)
    mud = tone(fit(ph("brown_mud_leaves_01", "diff"), N, N, 1.0, W, H), rgb(104, 86, 66), 0.7)
    m = smooth(clouds(N, N, 61, (8, 16, 32, 64)), 0.25, 0.65)
    d = fit(ph("gravel_floor", "disp"), N, N, 0.5, W, H)
    save("BS_Dust", mix(mud, grit, m), np.full((N, N), 0.94, np.float32), 0.0, 0.003 * blur(d, 1.2), W, H)


if __name__ == "__main__":
    for name, make in {"BS_Timber": timber, "BS_Ply": ply, "BS_Tube": tubes, "BS_Stone": stone, "BS_Dust": dust}.items():
        if want(name):
            make()
