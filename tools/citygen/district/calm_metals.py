"""Metal sheets without cloud-like blotches for the tower centre: T_KD_<Name> to T_KDC_<Name> in a folder of sheets. Spread over a tower, dark
clouds a hand wide read as camouflage. Grain, scratches and the changing shine stay; the clouds go out of the colour, and half out of the shine.

    python3 tools/citygen/district/calm_metals.py FOLDER          (numpy, Pillow)
"""
import sys

import numpy as np
from PIL import Image

# name: how much of the clouds stays, a tint over the whole (bronze here is old and brown, not a new coin)
SHEETS = {"Aluminium": (.06, (1, 1, 1)), "Titanium": (.06, (1, 1, 1)), "Bronze": (.08, (.5, .56, .72)), "SteelBrushed": (.06, (1, 1, 1)),
          "Galvanised": (.1, (.92, .93, .95)), "PlateDark": (.1, (1, 1, 1)), "BlackStone": (.25, (1, 1, 1))}

SOFT = 9.0   # pixels: what is larger is a cloud


def calm(a, w, h, stay):
    """a without what is larger than some 30 pixels, and with equal strength of grain all over."""
    fy, fx = np.fft.fftfreq(h)[:, None], np.fft.rfftfreq(w)[None]
    soft = np.exp(-2 * (np.pi * SOFT) ** 2 * (fx ** 2 + fy ** 2))

    def low(v):  # the sheet repeats, and so does this blur
        return np.stack([np.fft.irfft2(np.fft.rfft2(v[:, :, k]) * soft, (h, w)) for k in range(v.shape[2])], 2)
    mean = low(a)
    rest = a - mean
    size = np.sqrt(np.maximum(low((rest ** 2).mean(2, keepdims=True)), .5))
    even = rest * np.clip(np.median(size) / size, .4, 1.6)
    return np.median(a.reshape(-1, a.shape[2]), 0) * (1 - stay) + mean * stay + even


if __name__ == "__main__":
    folder = sys.argv[1]
    for name, (stay, tint) in SHEETS.items():
        for part in ("BaseColor", "ORM"):
            im = Image.open("%s/T_KD_%s_%s.jpg" % (folder, name, part)).convert("RGB")
            a = np.asarray(im, np.float32)
            if part == "BaseColor":
                out = calm(a, *im.size, stay) * np.array(tint, np.float32)
            else:
                out = a.copy()
                out[:, :, 1:2] = calm(a[:, :, 1:2], *im.size, .5)
                out[:, :, 2] = np.maximum(out[:, :, 2], np.percentile(a[:, :, 2], 60))
            Image.fromarray(np.clip(out, 0, 255).astype(np.uint8)).save("%s/T_KDC_%s_%s.jpg" % (folder, name, part), quality=94)
