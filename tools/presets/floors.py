#!/usr/bin/env python3
"""The pre-made buildings' floors as surfaces of the game (docs/design/preset-buildings.md "Floors").

  python3 tools/presets/floors.py <folder with T_FT_F_*_BaseColor/_Normal/_ORM pictures>

Writes assets/textures/floors/ft_f_<name>_color/_normal/_rough.jpg (1K) and their lines in assets/stuff_textures.json. A floor's
picture repeats over the whole building, so what the eye finds again (a crack, an oil stain, a tyre mark, the pad's rings, which
could never line up with the pad either) is filled from another part of the same picture. Normals come in OpenGL and go out in DirectX.
Needs numpy, scipy, Pillow.
"""
import json
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = "assets/textures/floors"
SIZE = 1024
TILE_M = {"BeaconPad": 3.0}          # its slabs are a metre; the others' pictures span 4 m (300 mm tiles, 40 mm grooves)
CLEAR = {"Yard", "Dock", "BeaconPad"}  # pictures with one-off marks
FLOORS = ["Concrete", "Tile", "Epoxy", "Timber", "Barn", "Straw", "Stage", "Deck", "Dock", "Yard", "BeaconPad"]


def load(folder, name, kind):
    for end in (".png", ".jpg"):
        path = os.path.join(folder, f"T_FT_F_{name}_{kind}{end}")
        if os.path.exists(path):
            im = Image.open(path).convert("RGB")
            return np.asarray(im if im.size == (SIZE, SIZE) else im.resize((SIZE, SIZE), Image.LANCZOS)).astype(np.float32)
    raise SystemExit(f"no picture T_FT_F_{name}_{kind} in {folder}")


def marks(color):
    """Where the picture has a one-off mark: much darker, greener or yellower than the concrete round it."""
    grey = color.mean(axis=2)
    sat = color.max(axis=2) - color.min(axis=2)
    wide = ndimage.gaussian_filter(grey, 60, mode="wrap")
    fine = ndimage.gaussian_filter(grey, 1.2, mode="wrap")
    hit = (fine < wide - 26) | (color[..., 1] > color[..., 0] + 4) | (ndimage.gaussian_filter(sat, 1.5, mode="wrap") > 62)
    hit = ndimage.binary_opening(hit, iterations=1)
    return ndimage.binary_dilation(hit, iterations=9)


def broad(a, mask):
    """The slow light and dark of the picture, worked out from what is clean only."""
    keep = (~mask).astype(np.float32)
    w = ndimage.gaussian_filter(keep, 22, mode="wrap") + 1e-3
    return np.dstack([ndimage.gaussian_filter(a[..., c] * keep, 22, mode="wrap") / w for c in range(3)])


def fill(layers, mask):
    """The marked places from the same picture moved over, where that is clean; soft edges, brightness matched."""
    left = mask.copy()
    slow = broad(layers[0], mask)
    out = [a.copy() for a in layers]
    for dy, dx in [(512, 0), (0, 512), (512, 512), (256, 256), (300, 700), (700, 300), (150, 480), (480, 150), (820, 610)]:
        if not left.any():
            break
        other = np.roll(mask, (dy, dx), (0, 1))
        use = left & ~other
        soft = np.clip(ndimage.gaussian_filter(ndimage.binary_dilation(use, iterations=6).astype(np.float32), 3, mode="wrap") * 1.6 - 0.3, 0, 1)
        soft = np.where(other, 0.0, soft)[..., None]
        for k, a in enumerate(layers):
            moved = np.roll(a, (dy, dx), (0, 1))
            if k == 0:
                moved = moved - np.roll(slow, (dy, dx), (0, 1)) + slow
            out[k] = out[k] * (1 - soft) + moved * soft
        left &= ~use
    return out


def main(folder):
    os.makedirs(os.path.join(ROOT, OUT), exist_ok=True)
    path = os.path.join(ROOT, "assets", "stuff_textures.json")
    lines = []
    for name in FLOORS:
        color, normal, orm = (load(folder, name, k) for k in ("BaseColor", "Normal", "ORM"))
        if orm[..., 1].max() < 8:  # a copy whose shine was lost with its alpha: matt, a little by the colour, till a good one is here
            print(name, "has no shine picture; made from its colour")
            grey = color.mean(axis=2)
            orm = np.dstack([orm[..., 0], np.clip(178.0 + (grey.mean() - grey) * 0.6, 90, 240), orm[..., 2]])
        if name in CLEAR:
            color, normal, orm = fill([color, normal, orm], marks(color))
        if name == "BeaconPad":  # the joints between its slabs, where the rings crossed them
            for k in range(3):
                at = (k * SIZE // 3 + np.arange(-1, 2)) % SIZE
                color[at] *= 0.55
                color[:, at] *= 0.55
        normal = normal.copy()
        normal[..., 1] = 255.0 - normal[..., 1]
        key = "ft_f_" + name.lower()
        for kind, a in (("color", color), ("normal", normal), ("rough", orm[..., 1])):
            Image.fromarray(np.clip(a + 0.5, 0, 255).astype(np.uint8)).save(os.path.join(ROOT, OUT, f"{key}_{kind}.jpg"), quality=88, subsampling=0)
        lines.append((key, {"source": "repo", "id": f"{OUT}/{key}", "tileMetres": TILE_M.get(name, 4.0), "tint": [1.0, 1.0, 1.0],
                             "saturation": 1.0, "roughness": 1.0, "metallic": 0.0,
                             "why": "a floor of the pre-made buildings (tools/presets/floors.py)"}))
    with open(path, encoding="utf-8") as f:
        text = f.read()
    kept = [s for s in text.rstrip().split("\n") if not s.strip().startswith('"ft_f_')]
    end = max(k for k, s in enumerate(kept) if s.strip() == "}")  # the end of "surfaces"
    if kept[-1].strip() == "}" and end == len(kept) - 1:
        end = max(k for k, s in enumerate(kept[:-1]) if s.strip() in ("}", "},"))
    kept[end - 1] = kept[end - 1].rstrip(",") + ","
    kept[end:end] = [f'    "{k}": {json.dumps(v)}' + ("," if n + 1 < len(lines) else "") for n, (k, v) in enumerate(lines)]
    json.loads("\n".join(kept))
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(kept) + "\n")


if __name__ == "__main__":
    main(sys.argv[1])
