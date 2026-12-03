"""Shades the simulated fire flipbooks from tools/fire_sim_preview.cpp the way M_BlastFire does (blast_preview.py's
shading), over a day sky and a night sky, as contact sheets and a frame strip, so the cloud can look at them.

    python3 tools/fire_sim_preview.py <dir with flame.rgba / fireball.rgba> <out_prefix>
"""
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(__file__))
from blast_preview import load, shade, tonemap  # noqa: E402


def main():
    folder, prefix = sys.argv[1], sys.argv[2]
    for name in ("flame", "fireball"):
        path = os.path.join(folder, name + ".rgba")
        if not os.path.exists(path):
            continue
        sheet = load(path)
        n = sheet.shape[0]
        day = np.ones((n, n, 3), np.float32) * np.array([0.45, 0.6, 0.8])
        night = np.ones((n, n, 3), np.float32) * np.array([0.01, 0.012, 0.02])
        soot = (0.06, 0.055, 0.05)
        both = np.concatenate([tonemap(shade(sheet, soot, 1.1, 0.25, 6.0, day)), tonemap(shade(sheet, soot, 0.02, 0.01, 6.0, night))], axis=1)
        Image.fromarray((both * 255).astype(np.uint8)).save(f"{prefix}_{name}_sheet.png")
        cell = n // 8
        frames = [0, 6, 14, 22, 30, 40, 50, 63]
        rows = []
        for bg in (day, night):
            strip = []
            for f in frames:
                y, x = (f // 8) * cell, (f % 8) * cell
                sun = 1.1 if bg is day else 0.02
                strip.append(tonemap(shade(sheet[y:y + cell, x:x + cell], soot, sun, 0.25 if bg is day else 0.01, 6.0, bg[:cell, :cell])))
            rows.append(np.concatenate(strip, axis=1))
        Image.fromarray((np.concatenate(rows, axis=0) * 255).astype(np.uint8)).save(f"{prefix}_{name}_strip.png")
        print("wrote", name)


if __name__ == "__main__":
    main()
