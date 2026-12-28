"""Lays the game's natural tone curve (tools/look) on a rendered light picture: picture.py in.exr out.png [stops] [fire.f32]."""
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../look"))
import bpy  # noqa: E402
import make_curves as curves  # noqa: E402

i = bpy.data.images.load(sys.argv[1])
i.colorspace_settings.name = "Non-Color"
w, h = i.size
a = np.empty(w * h * 4, np.float32)
i.pixels.foreach_get(a)
a = a.reshape(h, w, 4)[::-1, :, :3] * 2 ** float(sys.argv[3] if len(sys.argv) > 3 else 0)
if len(sys.argv) > 4:  # the game's own fire over it
    f = np.fromfile(sys.argv[4], np.float32).reshape(h, w, 4)
    a = a * (1 - f[..., 3:]) + f[..., :3] * float(os.environ.get("FIRE", 1))
b = a[::4, ::4]  # a little glow round what is brighter than the screen
hot = np.maximum(b - 1.5, 0)
for r in (3, 9):
    k = np.exp(-np.linspace(-2, 2, 4 * r + 1) ** 2)
    k /= k.sum()
    g = np.apply_along_axis(lambda q: np.convolve(q, k, "same"), 0, hot)
    g = np.apply_along_axis(lambda q: np.convolve(q, k, "same"), 1, g)
    a = a + .035 * np.repeat(np.repeat(g, 4, 0), 4, 1)[:h, :w]
y = np.clip(curves.natural(a) if hasattr(curves, "natural") else a, 0, 1)
print("middle", float(np.median(y)), "white", float((y.min(-1) > .97).mean()), "black", float((y.max(-1) < .02).mean()))
y = np.where(y <= .0031308, y * 12.92, 1.055 * np.maximum(y, 1e-6) ** (1 / 2.4) - .055)
Image.fromarray((y * 255 + .5).astype(np.uint8)).save(sys.argv[2])
