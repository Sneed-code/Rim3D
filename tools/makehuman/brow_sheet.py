"""Real eyebrow hairs for the creator's bodies (docs/design/photoreal-people.md).

MakeHuman's brows are 512 px drawings: close up they read as a smear of ink with a hard front edge. This draws them again
as single tapered hairs, four times sharper: upright and sparse at the nose, leaning over and crossing in the middle, thin
at the tail, a few strays off the edge, and no two sides alike. Where each brow lies on its card and how thick it is along
its length is in brow_lines.json (measured once from the CC0 cards with --measure).

    python tools/makehuman/brow_sheet.py [out folder]              the sheets, game/Saved/SkinRules by default
    python tools/makehuman/brow_sheet.py --measure Name=card.png   measures cards into brow_lines.json
"""
import json
import os
import subprocess
import sys

import numpy as np

try:
    import cv2
except ImportError:
    subprocess.check_call([sys.executable, "-m", "pip", "install", "--quiet", "opencv-contrib-python-headless"])
    import cv2

HERE = os.path.dirname(os.path.abspath(__file__))
LINES = os.path.join(HERE, "brow_lines.json")
OUT = os.path.join(HERE, "..", "..", "game", "Saved", "SkinRules")
SIZE = 2048
# How full each of a base's sheets is; the game picks one per person (LivingFace.cpp LivingFaceBrowSheets).
FULL = (0.62, 0.85, 1.12)
# A man's brows are thicker and straighter: (times as thick, how much of the arch is left).
BUILD = {"CreatorMale": (1.45, 0.6)}

SUPER = 2  # drawn this much bigger, then averaged down, so hairs thinner than a pixel stay soft


def brow_bands(alpha):
    """The rows of each brow in the picture (one or two), as (top, bottom)."""
    rows = (alpha > 0.25).sum(1) > 2
    edges = np.flatnonzero(np.diff(np.r_[0, rows.astype(int), 0]))
    bands = [(a, b) for a, b in zip(edges[::2], edges[1::2]) if alpha[a:b].sum() > 0.1 * alpha.sum()]
    # Two brows whose rows overlap stand side by side in rows, one arched into the other: cut at the thinnest row.
    if len(bands) == 1 and bands[0][1] - bands[0][0] > 0.3 * alpha.shape[1]:
        a, b = bands[0]
        third = (b - a) // 3
        cut = a + third + int(np.argmin(alpha[a + third:b - third].sum(1)))
        bands = [(a, cut), (cut, b)]
    return bands


def brow_line(alpha, band):
    """Along the brow, inner end first: x, middle y and half thickness, all as shares of the picture."""
    height, width = alpha.shape
    part = alpha[band[0]:band[1]]
    weight = part.sum(0)
    xs = np.flatnonzero(weight > 0.35)
    ys = np.arange(band[0], band[1])[:, None]
    middle = (part[:, xs] * ys).sum(0) / weight[xs]
    half = np.sqrt((part[:, xs] * (ys - middle) ** 2).sum(0) / weight[xs]) * 1.75
    smooth = max(3, len(xs) // 14) | 1
    kernel = np.hanning(smooth + 2)[1:-1]
    kernel /= kernel.sum()

    def ease(v):
        return np.convolve(np.pad(v, smooth // 2, mode="edge"), kernel, "valid")

    middle, half = ease(middle), ease(half)
    if half[: len(half) // 4].mean() < half[-(len(half) // 4):].mean():  # the thick end is by the nose
        xs, middle, half = xs[::-1], middle[::-1], half[::-1]
    return xs / width, middle / height, half / height


def shaped(line, thicker, arch):
    """The same brow thicker, with only that share of its arch over the straight line from end to end."""
    x, y, half = (np.asarray(v, float) for v in line)
    straight = np.interp(np.linspace(0, 1, len(y)), [0, 1], [y[0], y[-1]])
    return [x, straight + (y - straight) * arch, half * thicker]


def draw_brow(canvas, line, rng, full):
    size = canvas.shape[0]
    x, y, half = line
    n = len(x)
    outward = np.sign(x[-1] - x[0])
    length = abs(x[-1] - x[0])

    def at(t, values):
        return np.interp(t, np.linspace(0, 1, n), values)

    # (hairs, thickness, darkness): the down under them, the brow itself, a few strong ones on top
    for count, thick, dark in ((560, 0.62, 0.45), (520, 1.0, 0.85), (110, 1.25, 1.0)):
        for _ in range(int(count * full)):
            t = rng.beta(1.05, 1.25)
            if t < 0.10 and rng.random() < 0.55:  # the inner end is open, never a straight edge
                continue
            # The tail is narrow: as many hairs there as in the middle would lie on top of each other and read as a drawn line.
            if rng.random() > (at(t, half) / half.max()) ** 1.3:
                continue
            across = np.clip(rng.normal(0, 0.52), -1.25, 1.25)  # -1 lower edge, 1 upper edge
            root = np.array([at(t, x) + rng.normal(0, 0.004), at(t, y) - across * at(t, half) * 0.80])
            # Hairs of the lower half climb, those of the upper half come down to meet them; all lie flatter outwards.
            lean = np.radians(np.interp(t, [0, 0.12, 0.35, 0.75, 1], [82, 58, 30, 12, 2]))
            lean -= np.radians(np.interp(t, [0, 0.3, 1], [6, 26, 22])) * max(across, 0) + rng.normal(0, 0.12)
            slope = np.arctan2(at(min(t + 0.04, 1), y) - at(max(t - 0.04, 0), y), 0.08 * length)
            angle = lean - slope
            reach = length * rng.uniform(0.085, 0.15) * np.interp(t, [0, 0.15, 0.7, 1], [0.75, 1.0, 1.0, 0.65])
            bend = rng.normal(-0.35, 0.18)
            points = [root]
            steps = 9
            for s in range(steps):
                a = angle + bend * (s + 1) / steps
                points.append(points[-1] + reach / steps * np.array([outward * np.cos(a), -np.sin(a)]))
            shade = dark * rng.uniform(0.7, 1.0) * np.interp(t, [0, 0.6, 1], [1, 1, 0.45])
            tone = rng.uniform(0.55, 1.0)
            for s in range(steps):
                width = thick * size / 1024 * np.interp(s / steps, [0, 0.25, 1], [0.8, 1.0, 0.25])
                strength = shade * min(1.0, width) * np.interp(s / steps, [0, 0.1, 0.6, 1], [0.6, 1, 0.95, 0.45])
                p, q = (np.round(points[s + k] * size * 16).astype(int) for k in (0, 1))
                box = np.r_[np.minimum(p, q) // 16 - 4, np.maximum(p, q) // 16 + 5].clip(0, size)
                patch = canvas[box[1]:box[3], box[0]:box[2]]
                if not patch.size:
                    continue
                mark = np.zeros(patch.shape[:2], np.uint8)
                off = box[:2] * 16
                cv2.line(mark, tuple(int(v) for v in p - off), tuple(int(v) for v in q - off), 255, max(1, round(width)), cv2.LINE_AA, 4)
                a = mark.astype(np.float32) / 255 * strength
                patch[..., 0] = patch[..., 0] * (1 - a) + tone * a
                patch[..., 1] = 1 - (1 - patch[..., 1]) * (1 - a)


def brow_sheet(lines, seed, size=SIZE, full=1.0):
    """A new card as RGBA bytes: colour is only the hairs' light and dark (the game tints it), alpha the hairs."""
    rng = np.random.default_rng(seed)
    big = size * SUPER
    canvas = np.zeros((big, big, 2), np.float32)
    for line in lines:
        draw_brow(canvas, [np.asarray(v, float) for v in line], rng, full)
    small = cv2.resize(canvas, (size, size), interpolation=cv2.INTER_AREA)
    tone = np.where(small[..., 1] > 0.02, small[..., 0] / np.maximum(small[..., 1], 0.02), 0.6)
    # The game's hair material takes lightness * 3 as strand detail: up to 0.33 is its whole range. Kept as sRGB.
    grey = 1.055 * (np.clip(tone, 0.02, 1) * 0.30) ** (1 / 2.4) - 0.055
    return (np.dstack([grey, grey, grey, np.clip(small[..., 1], 0, 1)]) * 255 + 0.5).astype(np.uint8)


def measure(card):
    """Each brow of a card as 33 samples of x, middle y and half thickness, the inner end first."""
    picture = cv2.imread(card, cv2.IMREAD_UNCHANGED)
    if picture is None or picture.ndim != 3 or picture.shape[2] != 4:
        raise SystemExit(f"{card}: no picture with an alpha channel")
    alpha = picture[..., 3].astype(np.float32) / 255
    lines = []
    for band in brow_bands(alpha):
        line = brow_line(alpha, band)
        at = np.linspace(0, len(line[0]) - 1, 33)
        lines.append([[round(float(v), 5) for v in np.interp(at, np.arange(len(part)), part)] for part in line])
    return lines


def main():
    args = sys.argv[1:]
    if args and args[0] == "--measure":
        lines = {name: measure(card) for name, card in (a.split("=", 1) for a in args[1:])}
        with open(LINES, "w", encoding="utf-8", newline="\n") as f:
            json.dump(lines, f, separators=(",", ":"))
            f.write("\n")
        return
    out = args[0] if args else OUT
    os.makedirs(out, exist_ok=True)
    with open(LINES, encoding="utf-8") as f:
        bases = json.load(f)
    for b, (base, lines) in enumerate(sorted(bases.items())):
        lines = [shaped(line, *BUILD.get(base, (1.0, 1.0))) for line in lines]
        for i, full in enumerate(FULL):
            path = os.path.join(out, f"brow_{base}_{i}.png")
            if not cv2.imwrite(path, brow_sheet(lines, 100 * b + i + 1, full=full)):
                raise SystemExit(f"could not write {path}")
            print(path)


if __name__ == "__main__":
    main()
