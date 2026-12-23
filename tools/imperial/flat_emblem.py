"""The Concord's emblem as pictures without a ground: for shop and street signs, screens, papers and the faction icons.

python3 flat_emblem.py <folder for the pictures> [<icons folder>]

concord_emblem.png and concord_medal.png: gold, lit from the top left, 1024. concord_emblem_line.png: one colour (white) with its holes, for paint,
neon and stencils: tint it. With an icons folder also the three faction icons. All of it is drawn by emblem.py, so it always matches the carved one.
"""
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import emblem  # noqa: E402

N = 2048


def lit(kind):
    """The emblem in its own light, see-through around it."""
    h, m = emblem.draw(N, kind)
    p = np.asarray(emblem.shade(h, m, N).convert("RGB"))
    a = Image.fromarray(((h > -.5) * 255).astype("uint8"))
    near = emblem.nd.distance_transform_edt(np.asarray(a) == 0, return_distances=False, return_indices=True)
    return Image.fromarray(np.dstack([p[near[0], near[1]], np.asarray(a)])), h


def disc(r, rim, tint, seed, sides=0):
    """A plate for an icon: worn enamel or metal with a raised gold rim. Radii as shares of half the picture; sides 0 is round."""
    y, x = (np.mgrid[0:N, 0:N] + .5) / N * 2 - 1
    d = np.hypot(x, y)
    if sides:
        a = np.mod(np.arctan2(y, x) + np.pi / sides * (sides % 2 == 0), 2 * np.pi / sides) - np.pi / sides
        d = d * np.cos(a) / np.cos(np.pi / sides) * 1.03
    g = np.random.default_rng(seed)
    n = sum(np.asarray(Image.fromarray((g.random((k, k)) * 255).astype("uint8")).resize((N, N), Image.BICUBIC), np.float32) / 255 * w for k, w in ((9, .4), (40, .35), (300, .25)))
    glow = np.clip(1.15 - .55 * d - .25 * (x + y), .35, 1.4)
    c = np.array(tint, np.float32) * ((.55 + .9 * n) * glow)[..., None]
    t = np.clip((d - (r - rim)) / rim, 0, 1)
    slope = np.cos(np.pi * t)                                                           # the rim is a half round bar
    lightness = .62 + .42 * slope * (x + y) / np.maximum(np.hypot(x, y), .05) * .9
    gold = np.array((205, 158, 78), np.float32) * (np.clip(lightness, .2, 1.25) * (.8 + .4 * n))[..., None]
    c = np.where((d > r - rim)[..., None], gold, c)
    dark = np.clip(1 - np.abs(d - (r - rim)) / .02, 0, 1)
    c = c * (1 - .7 * dark)[..., None]
    a = np.clip((r - d) * N / 3, 0, 1) * 255
    return Image.fromarray(np.dstack([np.clip(c, 0, 255), a]).astype("uint8"))


def on_plate(plate, mark, share):
    k = round(N * share)
    m = mark.resize((k, k), Image.LANCZOS)
    at = ((N - k) // 2, (N - k) // 2 + round(.012 * N))
    s = Image.new("RGBA", (N, N))
    s.paste((0, 0, 0, 190), (at[0] + 14, at[1] + 18), m.getchannel("A"))
    out = Image.alpha_composite(plate, Image.composite(s.filter(ImageFilter.GaussianBlur(14)), Image.new("RGBA", (N, N)), plate.getchannel("A")))
    t = Image.new("RGBA", (N, N))
    t.paste(m, at)
    return Image.alpha_composite(out, t)


def small(im, n):
    """Down with see-through edges kept clean."""
    a = np.asarray(im).astype(np.float32)
    a[..., :3] *= a[..., 3:] / 255
    p = np.dstack([np.asarray(Image.fromarray(a[..., c]).resize((n, n), Image.LANCZOS)) for c in range(4)])
    p[..., :3] = np.where(p[..., 3:] > 1, p[..., :3] / np.maximum(p[..., 3:], 1) * 255, 0)
    return Image.fromarray(np.clip(p + .5, 0, 255).astype("uint8"))


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    free, h = lit("free")
    medal, _ = lit("medal")
    small(free, 1024).save(f"{out}/concord_emblem.png")
    small(medal, 1024).save(f"{out}/concord_medal.png")
    # one colour: the raised lines only, grooves left open, so it still reads as carved
    ink = h > -.5
    low = emblem.blur(np.where(ink, h, 0).astype(np.float32), 9) / np.maximum(emblem.blur(ink.astype(np.float32), 9), .05)
    line = ink & (h > low - .012)
    small(Image.fromarray(np.dstack([np.full((N, N, 3), 255, "uint8"), (line * 255).astype("uint8")])), 1024).save(f"{out}/concord_emblem_line.png")
    if len(sys.argv) > 2:
        w = round(N * .5 * 3.6 / (2 * 1.74) * 2)                                         # the medal's sheet has some room round it
        a = (w - N) // 2
        full = medal.resize((w, w), Image.LANCZOS).crop((a, a, a + N, a + N))
        for i, p in enumerate((full, on_plate(disc(.97, .075, (120, 18, 26), 3), free, .98), on_plate(disc(.97, .060, (52, 54, 62), 4, 8), free, .95)), 1):
            small(p, 256).save(f"{sys.argv[2]}/faction_concord_{i}.png")


if __name__ == "__main__":
    main()
