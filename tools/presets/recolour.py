#!/usr/bin/env python3
"""No safety colours on buildings (sneed 2026-12): the pre-made buildings' orange, yellow and hazard-striped paint -> quiet paint.

    python3 tools/presets/recolour.py <folder with T_FT_*_BaseColor.png or .jpg> [<output folder>]

One rule for every sheet: bright, strongly coloured orange and yellow is safety paint. It keeps its scratches, streaks and
shading and gets another colour: solid paint a worn grey green, the light half of hazard stripes a dark grey next to the
black, lines and lettering on the ground and on signs an old white. What glows (the sheet's own Emissive map) keeps its
colour, and so do the sheets below that are really straw, wood, cloth or food. codex_prep.py runs it on the PC.
"""
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

Image.MAX_IMAGE_PIXELS = None
PAINT = (96, 104, 92)       # worn grey green, a shade off the kit's sage steel
DARK = (62, 64, 62)         # beside black: a stripe only seen up close
MARK = (188, 184, 170)      # old white
KEEP = {"F_Straw", "F_Timber", "F_Stage", "F_Deck", "Teak", "Shell_Hardwood", "Shell_Entry", "Shell_Jute", "Care_Oak",
        "Care_Teak", "Props_Living_Linen", "Props_Living_Lounge", "Props_Living_Cabinet", "Props_Work_Canvas",
        "Props_Work_Sawn", "Props_Work_Foundry", "Props_Social_HQ", "Props_Social_Club"}
PALE = {"Shell_Joinery", "Props_Work_Power", "Base_Shutter"}      # mustard and worn paint, paler than the rest
STRIPED = {"Base_Shutter"}  # all its paint is stripes
MARKS = {"F_BeaconPad", "Stencils"}
RED = {"Base_Signal"}       # a mast's red bands are safety paint too
MIN_SATURATION = 0.62


def sheet_of(path):
    return os.path.splitext(os.path.basename(path))[0].replace("T_FT_", "", 1).replace("_BaseColor", "")


def nearby(mask, radius):
    return np.asarray(Image.fromarray(mask.astype(np.uint8) * 255).filter(ImageFilter.BoxBlur(radius))).astype(np.float32)


def safety_mask(rgb, sheet):
    f = rgb.astype(np.float32) / 255.0
    high, low = f.max(2), f.min(2)
    span = high - low
    sat = np.where(high > 0, span / np.maximum(high, 1e-6), 0)
    r, g, b = f[..., 0], f[..., 1], f[..., 2]
    hue = np.where(high == r, 60 * (g - b) / np.maximum(span, 1e-6), 999.0)      # only colours with red on top matter
    if sheet in RED:
        loud = (sat > 0.6) & (np.abs(hue) < 20)
        maybe = (sat > 0.35) & (np.abs(hue) < 30)
    else:
        loud = (sat > (0.5 if sheet in PALE else 0.72)) & (high > 0.72) & (hue > 11) & (hue < 56)
        maybe = (sat > 0.45) & (high > 0.3) & (hue > 8) & (hue < 62)
    # Paint is loud nearly everywhere it lies; brass, rust and straw only here and there. So the neighbourhood decides,
    # and at the paint's dirty edges the pixel itself.
    radius = max(3, rgb.shape[0] // 64)
    share = nearby(loud & maybe, radius) / np.maximum(nearby(maybe, radius), 1.0)
    paint = maybe & ((share > 0.6) | ((share > 0.12) & (sat > 0.6) & (high > 0.35)))
    if sheet in PALE:
        return paint
    # Where dirt darkens it, it is still as strongly coloured: follow it down from the bright part (at a quarter size).
    q = 4
    strong = maybe & (sat > 0.7)
    small, room = paint[::q, ::q], strong[::q, ::q] | paint[::q, ::q]
    for _ in range(rgb.shape[0] // 40):
        small = grown(small, 1) & room
    follow = np.repeat(np.repeat(grown(small, 1), q, 0), q, 1)[:rgb.shape[0], :rgb.shape[1]]
    return paint | (follow & strong)


def grown(mask, by):
    """The mask and its edge pixels, so no thin orange outline stays."""
    out = mask.copy()
    for _ in range(by):
        m = out.copy()
        m[1:] |= out[:-1]
        m[:-1] |= out[1:]
        m[:, 1:] |= out[:, :-1]
        m[:, :-1] |= out[:, 1:]
        out = m
    return out


def recolour(rgb, sheet, glow=None):
    """-> (new picture, how much of it changed 0..1)"""
    if sheet in KEEP:
        return rgb, 0.0
    core = safety_mask(rgb, sheet)
    if glow is not None:
        core &= ~glow
    if core.mean() < 0.0005:
        return rgb, 0.0
    mask = grown(core, max(1, rgb.shape[0] // 700))
    if glow is not None:
        mask &= ~glow
    f = rgb.astype(np.float32)
    # An edge pixel between paint and what lies beside it only changes as far as it is coloured.
    high, low = f.max(2), f.min(2)
    share = np.clip((high - low) / np.maximum(high, 1) / MIN_SATURATION, 0, 1) * mask
    share[core] = 1.0
    # Hazard stripes: black close by in the same row (within a stripe's width) on most of the paint.
    n = rgb.shape[1] // 40
    black = (high < 70)
    near = np.zeros_like(mask)
    for shift in range(-n, n + 1, max(1, n // 6)):
        near |= np.roll(black, shift, axis=1)
    # Judge by tiles, so a striped band is told from a scratched one.
    t = max(8, rgb.shape[0] // 32)
    h, w = mask.shape[0] // t * t, mask.shape[1] // t * t
    tiles = lambda a: a[:h, :w].reshape(h // t, t, w // t, t).mean((1, 3))
    paint, dark, sided = tiles(core), tiles(black & ~core), tiles(core & near)
    striped = (paint > 0.12) & (dark > 0.12) & (sided > 0.6 * paint)
    stripes = np.zeros_like(mask)
    stripes[:h, :w] = np.kron(striped, np.ones((t, t), bool))
    target = np.empty_like(f)
    target[:] = MARK if sheet in MARKS else PAINT
    if sheet not in MARKS:
        target[stripes | (sheet in STRIPED)] = DARK
    # The paint's own light and dark, taken from its brightness against its usual brightness.
    tone = high / max(1.0, float(np.median(high[core])))
    new = np.clip(target * np.clip(tone, 0.3, 1.25)[..., None], 0, 255)
    out = f + (new - f) * share[..., None]
    return np.clip(out + 0.5, 0, 255).astype(np.uint8), float(core.mean())


def recolour_file(path, dest=None):
    """Recolours one BaseColor picture (in place unless `dest`); returns how much of it changed."""
    im = Image.open(path)
    alpha = im.getchannel("A") if im.mode in ("RGBA", "LA") else None
    glow = None
    for ext in (".png", ".jpg"):
        g = os.path.splitext(path)[0].replace("_BaseColor", "_Emissive") + ext
        if os.path.exists(g):
            glow = nearby(np.asarray(Image.open(g).convert("RGB").resize(im.size)).max(2) > 60, 3) > 128
    out, share = recolour(np.asarray(im.convert("RGB")), sheet_of(path), glow)
    if share or dest:
        done = Image.fromarray(out)
        if alpha is not None:
            done.putalpha(alpha)
        done.save(dest or path, **({"quality": 94} if path.endswith(".jpg") else {}))
    return share


def main():
    src = sys.argv[1]
    dst = sys.argv[2] if len(sys.argv) > 2 else src
    os.makedirs(dst, exist_ok=True)
    for f in sorted(os.listdir(src)):
        if f.startswith("T_FT_") and "_BaseColor." in f:
            share = recolour_file(os.path.join(src, f), os.path.join(dst, f))
            if share:
                print(f"{f}: {share:.1%} was safety paint")


if __name__ == "__main__":
    main()
