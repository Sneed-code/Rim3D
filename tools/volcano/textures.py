#!/usr/bin/env python3
"""Packs assets/textures/lava_skin.png: what the crust of lava is made of, seen close (docs/design/volcano.md "The look").

    python3 tools/volcano/textures.py <folder>

The folder holds Lava005_1K-JPG_Displacement.jpg (ambientCG Lava005, CC0) and rock_face_03_diff.jpg and rock_face_03_disp.jpg (Poly Haven, 1k,
CC0). The result is in Git, so this only runs again to change it. Red: how high the ropes stand, spread evenly over 0..1 so that the
shader can say "so much of it is crack". Green: how light the rock's grain is. Blue: how high it stands."""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

SIZE = 1024


def grey(path):
    return np.asarray(Image.open(path).convert("L").resize((SIZE, SIZE), Image.LANCZOS), np.float32)


def even(a):
    """Every value as its rank, 0..1."""
    return a.ravel().argsort(kind="stable").argsort(kind="stable").reshape(a.shape) / a.size


def main():
    at = Path(sys.argv[1])
    ropes = even(grey(at / "Lava005_1K-JPG_Displacement.jpg"))
    light = grey(at / "rock_face_03_diff.jpg")
    light = np.clip(0.5 + (light - light.mean()) / (5.0 * light.std()), 0, 1)
    high = grey(at / "rock_face_03_disp.jpg")
    high = np.clip(0.5 + (high - high.mean()) / (5.0 * high.std()), 0, 1)
    out = Path(__file__).resolve().parents[2] / "assets/textures/lava_skin.png"
    out.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray((np.dstack([ropes, light, high]) * 255 + 0.5).astype(np.uint8)).save(out)
    print(out, out.stat().st_size)


if __name__ == "__main__":
    main()
