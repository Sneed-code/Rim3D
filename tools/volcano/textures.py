#!/usr/bin/env python3
"""Packs assets/textures/lava_skin.png: what the crust of lava is made of, seen close (docs/design/volcano.md "The look").

    python3 tools/volcano/textures.py <folder>

The folder holds Lava005_1K-JPG_Displacement.jpg (ambientCG Lava005, CC0) and rock_face_03_diff.jpg and rock_face_03_disp.jpg (Poly Haven, 1k,
CC0). The result is in Git, so this only runs again to change it. Red: how high the ropes stand, spread evenly over 0..1 so that the
shader can say "so much of it is crack". Green: how light the rock's grain is. Blue: how high it stands.

    python3 tools/volcano/textures.py <folder> --rock

makes volcano_rock_0, _1 and _2.png instead (rough lava rock, obsidian, cinder: VolcanoRock.ush), from <id>_nor.jpg (DirectX normals),
<id>_disp.jpg and <id>_diff.jpg of Poly Haven's rocks_ground_08, dark_rock and rock_ground (1k, CC0) and ambientCG's Rock035 (CC0, its
colour: the flaws in the glass). Red and green: which way the surface leans. Blue: how high. Alpha: how light it is."""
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


def rock(at, out):
    """One layer of VolcanoRock.ush each: lean x, lean y, height, light."""
    for k, name in enumerate(("rocks_ground_08", "dark_rock", "rock_ground")):
        lean = np.asarray(Image.open(at / f"{name}_nor.jpg").convert("RGB").resize((SIZE, SIZE), Image.LANCZOS), np.float32)[..., :2] / 255
        light = even(grey(at / ("Rock035_1K-JPG_Color.jpg" if name == "dark_rock" else f"{name}_diff.jpg")))
        high = even(grey(at / f"{name}_disp.jpg"))
        # Rank evened, then pulled back to a bell: most of a rock is middling, few spots are the lightest.
        light, high = (0.5 + 0.5 * np.sign(a - 0.5) * np.abs(2 * a - 1) ** 1.5 for a in (light, high))
        file = out / f"volcano_rock_{k}.png"
        Image.fromarray((np.dstack([lean[..., 0], lean[..., 1], high, light]) * 255 + 0.5).astype(np.uint8), "RGBA").save(file)
        print(file, file.stat().st_size)


def main():
    at = Path(sys.argv[1])
    if "--rock" in sys.argv:
        rock(at, Path(__file__).resolve().parents[2] / "assets/textures")
        return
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
