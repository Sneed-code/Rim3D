"""Puts a part rendered with render.py --border into an older full picture of the same view, before grading.

    python3 paste.py whole.exr part.exr x0,y0,x1,y1 out.exr        (the same border as in render.py)

Saves most of a long render when only one corner changed. Take the border wide enough for shadows and reflections."""
import sys

import numpy as np
import OpenEXR

whole, part, border, out = sys.argv[1:]
x0, y0 = (float(v) for v in border.split(",")[:2])
a, b = OpenEXR.File(whole), OpenEXR.File(part)
new = {p.name(): p for p in b.parts}
for p in a.parts:
    for name, channel in p.channels.items():
        big, small = channel.pixels, new[p.name()].channels[name].pixels
        h, w = small.shape[:2]
        left, top = round(x0 * big.shape[1]), round(y0 * big.shape[0])
        h, w = min(h, big.shape[0] - top), min(w, big.shape[1] - left)
        # A soft edge of 24 pixels, except along the picture's own border.
        yy, xx = np.mgrid[0:h, 0:w]
        far = np.full((h, w), 24.0)
        for d, inside in ((xx, left > 0), (yy, top > 0), (w - 1 - xx, left + w < big.shape[1]), (h - 1 - yy, top + h < big.shape[0])):
            if inside:
                far = np.minimum(far, d)
        k = (far / 24).astype(big.dtype)
        k = k[..., None] if big.ndim == 3 else k
        if "Depth" in p.name():
            k = (k > .5).astype(big.dtype)
        room = big[top:top + h, left:left + w]
        room[...] = room * (1 - k) + small[:h, :w] * k
a.write(out)
