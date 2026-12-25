"""Turns render.py's EXR into a picture: haze by distance, lamp glow, local contrast, a filmic curve, light grain.

    python3 -I grade.py in.exr out.jpg --mood night|dusk|day [--exp 1.0]
"""
import argparse

import numpy as np
import OpenEXR
from PIL import Image

MOODS = {
    "night": dict(exp=2.3, haze=(.012, .011, .012), dist=420, amount=.6, bloom=.10, white=(.94, 1.0, 1.12), lamps=.3),
    "dusk": dict(exp=1.6, haze=(.035, .058, .115), dist=2400, amount=.7, bloom=.07, white=(1, 1, 1.03), lamps=.06, crisp=.34, punch=.46, colour=1.08),
    "day": dict(exp=1.0, haze=(.5, .52, .54), dist=900, amount=.75, bloom=.05, white=(1, 1, 1), lamps=.1),
    "sun": dict(exp=1.0, haze=(.42, .5, .6), dist=2600, amount=.6, bloom=.04, white=(1, 1, 1), lamps=.0),
}


def blur(a, sigma):
    """Wide blur of an H x W x C float picture, done at quarter size."""
    q = 4
    h, w = a.shape[:2]
    k = int(sigma / q * 3) | 1
    t = np.exp(-.5 * (np.arange(-k, k + 1) / (sigma / q)) ** 2)
    t /= t.sum()
    out = []
    for c in range(a.shape[2]):
        x = np.asarray(Image.fromarray(a[..., c].astype(np.float32)).resize((w // q, h // q), Image.BOX))
        for axis in (0, 1):
            x = np.apply_along_axis(lambda v: np.convolve(np.pad(v, k, "edge"), t, "valid"), axis, x)
        out.append(np.asarray(Image.fromarray(x.astype(np.float32)).resize((w, h), Image.BICUBIC)))
    return np.stack(out, -1)


def blur_small(a):
    """3 x 3 box blur, for sharpening."""
    p = np.pad(a, ((1, 1), (1, 1), (0, 0)), "edge")
    return sum(p[i:i + a.shape[0], j:j + a.shape[1]] for i in range(3) for j in range(3)) / 9


def filmic(x):
    return (x * (2.51 * x + .03)) / (x * (2.43 * x + .59) + .14)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("exr")
    ap.add_argument("out")
    ap.add_argument("--mood", default="night", choices=sorted(MOODS))
    ap.add_argument("--exp", type=float, default=1.0)
    a = ap.parse_args()
    mood = MOODS[a.mood]
    parts = {p.name().split(".")[-1]: list(p.channels.values())[0].pixels for p in OpenEXR.File(a.exr).parts}
    im = np.nan_to_num(parts["Combined"][..., :3].astype(np.float32), nan=0, posinf=50)
    z = np.minimum(parts["Depth"], 5000)
    h, w = z.shape
    bright = np.minimum(im, 14)
    near, wide = blur(bright, w / 160), blur(bright, w / 28)
    f = np.where(z > 4000, .11, (1 - np.exp(-z / mood["dist"])) * mood["amount"])[..., None]
    im = im * (1 - f) + (np.array(mood["haze"]) + wide * mood["lamps"]) * f  # haze takes the colour of nearby light
    im = im * (1 - mood["bloom"]) + mood["bloom"] * (near * .55 + wide * .45)
    im = im * mood["exp"] * a.exp * np.array(mood["white"])
    detail = np.log(np.maximum(im.mean(-1, keepdims=True), 1e-4))
    im = im * np.exp(np.clip(detail - blur(detail, w / 45), -1.2, 1.2) * mood.get("crisp", .22))
    fine = im.mean(-1, keepdims=True)
    im = im * np.clip(1 + mood.get("crisp", .22) * 1.2 * (fine - blur_small(fine)) / np.maximum(fine, 1e-3), .6, 1.7)
    top = im.max(-1, keepdims=True)  # half per channel, half keeping the hue of bright lamps
    t = np.clip(filmic(im * .75) * .65 + im / np.maximum(top, 1e-6) * filmic(top * .75) * .35, 0, 1)
    s = np.where(t <= .0031308, t * 12.92, 1.055 * np.power(np.maximum(t, 1e-7), 1 / 2.4) - .055)
    k = mood.get("punch", 0)  # an S-curve: deeper shadows, firmer lights
    s = s * (1 - k) + k * (s * s * (3 - 2 * s))
    grey = s.mean(-1, keepdims=True)
    s = np.clip(grey + (s - grey) * mood.get("colour", 1), 0, 1)
    yy, xx = np.mgrid[0:h, 0:w]
    s = s * (1 - .56 * ((xx / w - .5) ** 2 + (yy / h - .5) ** 2))[..., None]
    s = s + np.random.default_rng(1).normal(0, .008, (h, w, 1))
    Image.fromarray((np.clip(s, 0, 1) * 255).astype(np.uint8)).save(a.out, quality=93)


main()
