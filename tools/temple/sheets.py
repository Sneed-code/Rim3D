"""The great temple's tiling sheets, dyed from scanned stone (Poly Haven and ambientCG, CC0): python3 sheets.py <scans> <out> [sheet ...].

Every sheet keeps the scan's own bumps and gloss; only its colours are laid afresh between the colour of its veins and the colour of its stone.
"""
import os
import sys

import numpy as np
from PIL import Image

# sheet: (scan, colour of the dark parts, colour of the light parts, how much of the scan's own colour stays, contrast, roughness from, to)
SHEETS = {
    "GT_Pale": ("Marble021", (140, 120, 94), (222, 210, 186), .15, 1.3, .34, .62),
    "GT_Blocks": ("marble_01", (112, 90, 62), (224, 204, 168), .45, 1.2, .50, .80),
    "GT_Yellow": ("Marble020", (136, 82, 44), (212, 176, 118), .10, 1.4, .22, .48),
    "GT_Red": ("Marble012", (200, 160, 140), (112, 44, 34), .0, 1.7, .20, .46),
    "GT_Purple": ("Marble012", (86, 44, 66), (226, 210, 196), .10, 1.5, .22, .48),
    "GT_Green": ("Onyx015", (22, 48, 36), (142, 166, 134), .06, 1.4, .20, .46),
    "GT_Grey": ("Marble016", (92, 90, 90), (186, 178, 170), .0, 1.3, .30, .58),
    "GT_Dark": ("Marble006", (30, 30, 34), (150, 140, 128), .0, 1.4, .22, .50),
    "GT_Plaster": ("worn_rock_natural_01", (108, 98, 86), (196, 184, 164), .12, 1.4, .70, .95),
    "GT_PlasterDark": ("worn_rock_natural_01", (66, 70, 78), (134, 136, 140), .05, 1.4, .75, .97),
    "GT_Rough": ("worn_rock_natural_01", (122, 108, 88), (226, 214, 192), .10, 1.5, .70, .95),
    "GT_Bronze": ("Metal035", (62, 40, 20), (158, 106, 54), .2, 1.6, .26, .58),
    "GT_Gold": ("Metal048C", (120, 74, 26), (236, 184, 92), .45, 1.5, .18, .48),
    "GT_Dirt": ("Ground037", (38, 31, 24), (104, 90, 72), .15, 1.2, .85, 1.0),
    "GT_Moss": ("Ground037", (30, 34, 14), (112, 120, 58), .45, 1.2, .80, 1.0),
    "GT_Linen": ("Fabric030", (92, 80, 62), (196, 182, 152), .10, 1.2, .80, .98),
    "GT_Clay": ("worn_rock_natural_01", (104, 52, 30), (190, 120, 82), .10, 1.3, .62, .92),
    "GT_Bone": ("worn_rock_natural_01", (120, 98, 66), (222, 208, 176), .0, 1.2, .45, .80),
    "GT_White": ("Marble021", (150, 151, 147), (214, 215, 210), .0, .9, .26, .46),
    "GT_WhiteDust": ("Ground037", (128, 126, 120), (186, 184, 176), .0, .8, .88, 1.0),
    "GT_Graphite": ("worn_rock_natural_01", (34, 38, 42), (74, 79, 84), .0, 1.1, .16, .40),
    "GT_Root": ("worn_rock_natural_01", (44, 32, 22), (124, 98, 72), .0, 1.5, .75, .95),
}


def worn(d, r, n, seed=4):
    """Ages in a sealed room: hair-fine scratches every way, pinholes, single grains of dust. All of it sharp at half a metre."""
    from PIL import ImageDraw
    rng = np.random.default_rng(seed)
    h = d.shape[0]
    cut = Image.new("L", (h, h), 0)
    pen = ImageDraw.Draw(cut)
    for _ in range(1500):
        x, y, a, l = *rng.uniform(0, h, 2), rng.uniform(0, 6.3), rng.exponential(90) + 12
        bend, q = rng.uniform(-.15, .15), []
        for t in np.linspace(0, 1, 8):
            q.append((x + l * t * np.cos(a + bend * t), y + l * t * np.sin(a + bend * t)))
        for ox in (-h, 0, h):  # it runs on over the sheet's edge
            for oy in (-h, 0, h):
                pen.line([(u + ox, v + oy) for u, v in q], fill=int(rng.uniform(40, 190)), width=1)
    s = np.asarray(cut, np.float32) / 255
    pit = (rng.random((h, h)) > .9988).astype(np.float32)
    pit = np.maximum.reduce([pit, .7 * np.roll(pit, 1, 0), .7 * np.roll(pit, 1, 1)])
    grain = (rng.random((h, h)) > .985).astype(np.float32) * rng.uniform(.3, 1, (h, h)).astype(np.float32)
    d = d * (1 - .13 * s - .45 * pit - .10 * grain)[..., None]
    r = np.clip(r + .30 * s + .35 * grain + .3 * pit, 0, 1)
    deep = s * .5 + pit
    gy, gx = np.gradient(deep)
    n = n.copy()
    n[..., 0] += 70 * gx
    n[..., 1] -= 70 * gy
    return d, r, n


def made(scans, out, only=()):
    for name, (scan, dark, light, own, bite, r0, r1) in SHEETS.items():
        if only and name not in only:
            continue
        d = np.asarray(Image.open(f"{scans}/{scan}_d.jpg").convert("RGB"), np.float32)
        lum = d @ np.array([.3, .59, .11], np.float32)
        lo, hi = np.percentile(lum[::8, ::8], (1, 99))
        t = np.clip((lum - lo) / (hi - lo), 0, 1)
        m = np.median(t[::8, ::8])
        t = np.clip(m + (t - m) * bite, 0, 1)[..., None]
        c = (np.array(dark, np.float32) * (1 - t) + np.array(light, np.float32) * t) * (1 - own) + d * own
        r = np.asarray(Image.open(f"{scans}/{scan}_r.jpg").convert("L"), np.float32) / 255
        a, b = np.percentile(r[::8, ::8], (2, 98))
        r = r0 + (r1 - r0) * np.clip((r - a) / max(b - a, .02), 0, 1)
        if name == "GT_White":
            c, r, bump = worn(c, r, np.asarray(Image.open(f"{scans}/{scan}_n.jpg").convert("RGB"), np.float32))
        Image.fromarray(np.clip(c, 0, 255).astype(np.uint8)).save(f"{out}/{name}_d.jpg", quality=93)
        Image.fromarray((r * 255).astype(np.uint8)).save(f"{out}/{name}_r.jpg", quality=93)
        if name == "GT_White":
            Image.fromarray(np.clip(bump, 0, 255).astype(np.uint8)).save(f"{out}/{name}_n.jpg", quality=95)
            continue
        with open(f"{scans}/{scan}_n.jpg", "rb") as f, open(f"{out}/{name}_n.jpg", "wb") as g:
            g.write(f.read())
        print(name, os.path.getsize(f"{out}/{name}_d.jpg") // 1000, "KB")


if __name__ == "__main__":
    made(sys.argv[1], sys.argv[2], sys.argv[3:])
