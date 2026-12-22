#!/usr/bin/env python3
"""The wear every furniture and machine model shares (docs/design/prop-surfaces.md): two texture sheets packed from free
(CC0) ambientCG scans, laid over each model's own textures by the materials of the GunArt commandlet (PropMaterials.cpp).

  python tools/prop_detail.py [<out folder>] [<folder the scans are kept in>]

  T_PropWear    red: scratches, green: finger marks and smears, blue: old grime, alpha: where paint chips and rust starts
  T_PropGrain   red, green: the slopes of small dents and scratches, blue: drips running down, alpha: rust and dust grain

1024 pixels each, tiling; they cover 1.1 m (wear) and 0.7 m (grain). Written only when missing or when this file is newer.
"""
import io
import sys
import urllib.request
import zipfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
SIZE = 1024
RAW = ROOT / "assets" / "raw" / "prop_detail" / "scans"


def scan(name, kind):
    f = RAW / f"{name}_{kind}.jpg"
    if not f.exists():
        RAW.mkdir(parents=True, exist_ok=True)
        ask = urllib.request.Request(f"https://ambientcg.com/get?file={name}_1K-JPG.zip", headers={"User-Agent": "game-textures"})
        with urllib.request.urlopen(ask, timeout=300) as r:
            z = zipfile.ZipFile(io.BytesIO(r.read()))
        for member in z.namelist():
            for k in ("Color", "Opacity", "Displacement", "Roughness", "NormalGL"):
                if member.endswith(f"_{k}.jpg"):
                    (RAW / f"{name}_{k}.jpg").write_bytes(z.read(member))
    im = Image.open(f)
    return np.asarray(im.convert("RGB" if kind == "NormalGL" else "L").resize((SIZE, SIZE), Image.LANCZOS), dtype=np.float32) / 255


def spread(a, lo=2, hi=99.5):
    """Stretched so that the darkest and the brightest of it are 0 and 1."""
    p, q = np.percentile(a, (lo, hi))
    return np.clip((a - p) / max(q - p, 1e-4), 0, 1)


def soft(a, r):
    """Blurred, still tiling."""
    pad = int(r * 3) + 1
    im = Image.fromarray(np.uint8(np.pad(a, pad, mode="wrap") * 255)).filter(ImageFilter.GaussianBlur(r))
    return np.asarray(im, dtype=np.float32)[pad:-pad, pad:-pad] / 255


def main():
    global RAW
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "assets" / "raw" / "prop_detail"
    if len(sys.argv) > 2:
        RAW = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    wear, grain = out / "T_PropWear.png", out / "T_PropGrain.png"
    mine = Path(__file__).stat().st_mtime
    if wear.exists() and grain.exists() and min(wear.stat().st_mtime, grain.stat().st_mtime) > mine:
        print("prop_detail: up to date")
        return 0
    # Long loose scratches, with a finer set turned a quarter round under them.
    scratches = np.maximum(spread(scan("Scratches002", "Opacity"), 60, 99.7), 0.75 * spread(np.rot90(scan("Scratches003", "Opacity")), 50, 99.8))
    hands = np.maximum(spread(scan("Fingerprints009", "Opacity")) * 0.85, spread(scan("Fingerprints006", "Opacity"), 50, 99.8))
    grime = 0.6 * spread(scan("SurfaceImperfections013", "Color")) + 0.4 * spread(1 - scan("PaintedMetal002", "Roughness"))
    chips = np.clip(0.6 * soft(spread(scan("PaintedMetal002", "Opacity"), 20, 99), 1.2) + 0.4 * spread(1 - scan("Rust003", "Roughness"), 1, 99), 0, 1)
    Image.fromarray(np.uint8(np.dstack([scratches, hands, spread(grime), spread(chips, 1, 99.5)]) * 255), "RGBA").save(wear)
    # The bumps: slopes of the painted metal's normal map, and the scratches cut into it.
    n = scan("PaintedMetal002", "NormalGL")[..., :2] * 2 - 1
    dy, dx = np.gradient(np.pad(soft(scratches, 0.7), 1, mode="wrap"))
    slope = np.dstack([n[..., 0] + dx[1:-1, 1:-1] * 0.9, n[..., 1] - dy[1:-1, 1:-1] * 0.9])
    drips = spread(scan("Leaking012B", "Roughness"), 1, 99)
    drips = np.abs(drips - np.median(drips))
    rust = 0.7 * spread(scan("Rust004", "Color")) + 0.3 * spread(scan("Rust003", "Displacement"))
    Image.fromarray(np.uint8(np.clip(np.dstack([slope[..., 0] * 0.5 + 0.5, slope[..., 1] * 0.5 + 0.5, spread(soft(drips, 0.8), 40, 99.5), rust]), 0, 1) * 255), "RGBA").save(grain)
    print(f"prop_detail: wrote {wear} and {grain}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
