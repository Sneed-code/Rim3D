#!/usr/bin/env python3
"""The wooden shingles' surface (docs/design/roof-shell.md): a 2K sheet, 1.6 m across, eight rows of 0.2 m, laid from
patches of scanned boards (Poly Haven, CC0). Every shingle is a patch of its own with its own tone, tilt and split edges.
No dirt or moss in it: the game ages roofs by itself.

  python3 tools/roofs/shingle_sheet.py <folder with <scan>_diff.jpg files> assets/textures/roofs [scan ...]

Writes roof_shingles_color.jpg, _normal.jpg (DirectX) and _rough.jpg. Rows repeat from row to row in the picture's height, so
the game can pick any row for any course.
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

SIZE = 2048
ROWS = 8
CEDAR = (128.0, 98.0, 70.0)


def patch(rng, scans, w, h):
    """A piece of board without a joint across it, its grain running down."""
    best, best_score = None, 1e9
    for _ in range(24):
        s = scans[rng.integers(len(scans))]
        y, x = rng.integers(0, s.shape[0] - h), rng.integers(0, s.shape[1] - w)
        p = s[y:y + h, x:x + w].astype(np.float32)
        columns = p.mean(axis=(0, 2))
        rows = p.mean(axis=(1, 2))
        score = (np.median(columns) - columns.min()) + (np.median(rows) - rows.min()) + 0.4 * abs(p.mean() - 105.0)
        if score < best_score:
            best, best_score = p, score
    return best


def main():
    src, dst = Path(sys.argv[1]), Path(sys.argv[2])
    names = sys.argv[3:] or ["boards", "w58", "bp"]
    scans = []
    for name in names:
        image = np.asarray(Image.open(src / f"{name}_diff.jpg").convert("RGB"))
        # Grain must run down the slope: turn a scan whose joints run across.
        grey = image.mean(axis=2)
        if grey.mean(axis=1).std() > grey.mean(axis=0).std():
            image = np.rot90(image)
        scans.append(image)
    rng = np.random.default_rng(7)
    color = np.zeros((SIZE, SIZE, 3), np.float32)
    height = np.zeros((SIZE, SIZE), np.float32)
    rough = np.zeros((SIZE, SIZE), np.float32)
    row_px = SIZE // ROWS
    for row in range(ROWS):
        x = int(rng.integers(0, 180))
        start = x
        while x < start + SIZE:
            w = int(rng.integers(105, 235))
            if start + SIZE - x - w < 105:
                w = start + SIZE - x
            p = patch(rng, scans, w, row_px)
            grey = p.mean(axis=2)
            tone = rng.uniform(0.82, 1.16)
            warm = rng.uniform(-0.05, 0.05)
            # Split from the same timber: the scans' own colours are drawn most of the way to one cedar tone.
            mean = p.mean(axis=(0, 1))
            piece = p * (0.3 + 0.7 * np.array(CEDAR, np.float32) / mean) * tone * np.array([1.0 + warm, 1.0, 1.0 - warm], np.float32)
            u = np.arange(w, dtype=np.float32)
            v = np.arange(row_px, dtype=np.float32)
            wobble = np.convolve(np.cumsum(rng.normal(0, 0.3, row_px + 14)), np.ones(15) / 15.0, "valid")
            wobble -= np.linspace(wobble[0], wobble[-1], row_px)
            gap = np.minimum(u[None, :] - 0.8 - wobble[:, None], w - 1.8 - u[None, :] + wobble[:, None])
            edge = np.clip(gap / 3.5, 0.0, 1.0)
            # The lower edge is sawn a little uneven; the row above throws its shade on the top.
            cut = 5.0 + 3.0 * np.interp(u, np.linspace(0, w, 7), rng.uniform(-1, 1, 7))
            foot = np.clip((row_px - cut[None, :] - v[:, None]) / 5.0, 0.0, 1.0)
            keep = edge * foot
            shade = 0.72 + 0.28 * np.clip(v[:, None] / 26.0, 0.0, 1.0)
            piece *= (0.24 + 0.76 * keep)[..., None] * shade[..., None]
            tilt = rng.uniform(-0.016, 0.016) * (u - w / 2)[None, :]
            cup = rng.uniform(-1.2, 1.2) * (2.0 * u / w - 1.0)[None, :] ** 2
            tall = keep * 5.0 + tilt + cup + (grey - grey.mean()) * 0.035 + v[:, None] * 0.012
            columns = np.arange(x, x + w) % SIZE
            top = row * row_px
            color[top:top + row_px, columns] = piece
            height[top:top + row_px, columns] = tall
            rough[top:top + row_px, columns] = np.clip(0.84 + (110.0 - grey) * 0.0011 + rng.uniform(-0.04, 0.04), 0.6, 0.98)
            x += w
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.5
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * 0.5
    normal = np.dstack([-dx, -dy, np.ones_like(dx)])  # DirectX: green points down the picture
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    dst.mkdir(parents=True, exist_ok=True)
    out = {"color": np.clip(color, 0, 255), "normal": normal * 127.5 + 127.5, "rough": rough * 255.0}
    for kind, data in out.items():
        Image.fromarray(data.astype(np.uint8)).save(dst / f"roof_shingles_{kind}.jpg", quality=90)


if __name__ == "__main__":
    main()
