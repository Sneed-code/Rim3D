"""Paints the title screen's game name, CRASHLANDED, as assets/ui/icons/title_logo.png (docs/design/new-game.md
"Title"; sneed 2026-11-29: "make the title text better than plain text"). Brushed pale titanium capitals with a
bevelled top edge, a fracture through the word with the right part knocked down a little and its edges glowing like
hot metal, a soft dark shadow for reading over the ship. Drawn once in the cloud and kept in Git (a small PNG); run again
after changing it:

    python tools/title_logo.py <Orbitron[wght].ttf>        (needs Pillow and numpy)

The font is Orbitron (SIL Open Font License, google/fonts ofl/orbitron), only used here, not shipped.
"""
import os
import sys

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "assets", "ui", "icons", "title_logo.png")
WORD = "CRASHLANDED"
W, H = 5400, 720
SIZE = 430
TRACK = 0.16  # letter spacing, share of the size
RNG = np.random.default_rng(6650)
CRACK_X = W * 0.5


def letters_mask(font):
    mask = Image.new("L", (W, H), 0)
    draw = ImageDraw.Draw(mask)
    widths = [draw.textlength(c, font=font) for c in WORD]
    total = sum(widths) + TRACK * SIZE * (len(WORD) - 1)
    x = (W - total) / 2
    top = (H - SIZE) / 2 - SIZE * 0.08
    for c, w in zip(WORD, widths):
        draw.text((x, top), c, font=font, fill=255)
        x += w + TRACK * SIZE
    global CRACK_X
    x = (W - total) / 2
    for i, w in enumerate(widths):
        if i == 6:
            CRACK_X = x + w * 0.42
        x += w + TRACK * SIZE
    return mask


def crack_path():
    """A jagged line from the top to the bottom between the 5th and 6th letters, leaning right."""
    pts = []
    x = CRACK_X
    for i, y in enumerate(np.linspace(-10, H + 10, 15)):
        pts.append((x + RNG.uniform(-22, 22) + (y - H / 2) * 0.22, y))
    return pts


def main():
    font_path = sys.argv[1] if len(sys.argv) > 1 else "Orbitron[wght].ttf"
    font = ImageFont.truetype(font_path, SIZE)
    try:
        font.set_variation_by_axes([900])
    except Exception:
        pass
    mask = letters_mask(font)

    # The fracture: the right side moves down and right a little; a gap opens along the line.
    pts = crack_path()
    right = Image.new("L", (W, H), 0)
    ImageDraw.Draw(right).polygon(pts + [(W + 10, H + 10), (W + 10, -10)], fill=255)
    gap = Image.new("L", (W, H), 0)
    ImageDraw.Draw(gap).line(pts, fill=255, width=9)
    left_part = ImageChops.multiply(mask, ImageChops.invert(right))
    right_part = ImageChops.multiply(mask, right).transform((W, H), Image.AFFINE, (1, 0, -10, 0, 1, -14), Image.BICUBIC)
    word = ImageChops.lighter(left_part, right_part)
    word = ImageChops.multiply(word, ImageChops.invert(gap))
    a = np.asarray(word, dtype=np.float32) / 255.0

    # Brushed titanium: a cool vertical gradient, fine horizontal brushing, a bevel lit from above.
    y = np.linspace(0.0, 1.0, H, dtype=np.float32)[:, None]
    base = np.stack([0.93 - 0.40 * y, 0.95 - 0.38 * y, 0.98 - 0.34 * y], axis=-1) * np.ones((1, W, 1), np.float32)
    streak = RNG.normal(0.0, 1.0, (H, W // 8)).astype(np.float32)
    streak = np.asarray(Image.fromarray(((streak * 0.5 + 0.5).clip(0, 1) * 255).astype(np.uint8)).resize((W, H), Image.BICUBIC), np.float32) / 255.0
    base *= (0.94 + 0.10 * streak)[..., None]
    blur = np.asarray(word.filter(ImageFilter.GaussianBlur(5)), np.float32) / 255.0
    gy = np.zeros_like(blur)
    gy[1:-1] = blur[2:] - blur[:-2]
    bevel = np.clip(-gy * 6.0, -1.0, 1.0)  # top edges brighter, bottom edges darker
    base += bevel[..., None] * np.array([0.30, 0.30, 0.30], np.float32)
    # A horizon of light across the middle, as polished metal catches a window.
    band = np.exp(-((y - 0.47) / 0.05) ** 2)
    base += band[..., None] * 0.10

    # Hot edges along the fracture and a scorch fading out from it.
    crack = np.asarray(gap.filter(ImageFilter.GaussianBlur(14)), np.float32) / 255.0
    crack_near = np.asarray(gap.filter(ImageFilter.GaussianBlur(60)), np.float32) / 255.0
    scorch = np.clip(crack_near * 3.5, 0.0, 1.0)
    base *= (1.0 - 0.55 * scorch)[..., None]
    ember = np.array([1.0, 0.45, 0.12], np.float32)
    base += (np.clip(crack * 4.0, 0, 1) ** 1.5)[..., None] * ember * 1.1
    rgb = np.clip(base, 0.0, 1.0)

    # Outer glow from the hot crack (only near it) and a soft dark shadow under the word for reading over the ship.
    glow = np.clip(np.asarray(ImageChops.multiply(gap, mask.filter(ImageFilter.MaxFilter(15))).filter(ImageFilter.GaussianBlur(22)), np.float32) / 255.0 * 2.2, 0, 1)
    shadow = np.asarray(word.filter(ImageFilter.GaussianBlur(26)), np.float32) / 255.0
    shadow = np.roll(shadow, 10, axis=0) * 0.75

    out_a = np.clip(a + (1 - a) * np.maximum(shadow, glow * 0.9), 0, 1)
    under = (glow[..., None] * ember) / np.maximum(glow + shadow, 1e-4)[..., None] * glow[..., None]
    col = (rgb * a[..., None] + under * (1 - a[..., None])) / np.maximum(out_a, 1e-4)[..., None]
    img = np.dstack([np.clip(col, 0, 1) * 255.0, out_a * 255.0]).astype(np.uint8)

    # Trim to the drawn part plus a margin.
    ys, xs = np.nonzero(img[..., 3] > 2)
    m = 24
    img = img[max(ys.min() - m, 0):ys.max() + m, max(xs.min() - m, 0):xs.max() + m]
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    Image.fromarray(img, "RGBA").save(OUT, optimize=True)
    print("wrote", OUT, img.shape[1], "x", img.shape[0])


if __name__ == "__main__":
    main()
