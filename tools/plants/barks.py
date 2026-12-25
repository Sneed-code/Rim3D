#!/usr/bin/env python3
"""Bark for the plant library: free CC0 Poly Haven scans plus the Megascans kapok, banyan and buttress bark that
atlas.py already prepared. Each also gets a mossy twin (<id>m) with real scanned moss grown into its cracks and patches,
because no trunk in a rainforest is clean.

  python tools/plants/barks.py --out <work folder atlas.py wrote to> --cache <download folder>
"""
import argparse
import io
import os
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image, ImageFilter

SIZE = 2048
POLYHAVEN = ["bark_platanus", "fever_tree_bark", "bark_willow", "palm_bark", "palm_tree_bark", "japanese_camphor_bark",
             "bark_brown_02", "eucalyptus_bark", "tree_bark_03", "bark_bluegum", "chinese_hackberry_bark"]
SCANNED = ["thzleddu", "tfhjaeju", "wdbncfq"]
MOSSY = {"bark_platanus": 0.45, "japanese_camphor_bark": 0.55, "bark_brown_02": 0.6, "chinese_hackberry_bark": 0.55,
         "thzleddu": 0.35, "tfhjaeju": 0.5, "bark_willow": 0.4, "palm_bark": 0.55, "eucalyptus_bark": 0.4}
MOSS = "Moss002"  # ambientCG, CC0


def fetch(cache, name, kind):
    path = f"{cache}/{name}_{kind}_2k.jpg"
    if not os.path.exists(path):
        url = f"https://dl.polyhaven.org/file/ph-assets/Textures/jpg/2k/{name}/{name}_{kind}_2k.jpg"
        with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "Rim3D-tree-art"}), timeout=120) as r:
            data = r.read()
        with open(path, "wb") as f:
            f.write(data)
    return Image.open(path)


def moss_scan(cache):
    path = f"{cache}/{MOSS}.jpg"
    if not os.path.exists(path):
        url = f"https://ambientcg.com/get?file={MOSS}_2K-JPG.zip"
        with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "Rim3D-tree-art"}), timeout=180) as r:
            z = zipfile.ZipFile(io.BytesIO(r.read()))
        with open(path, "wb") as f:
            f.write(z.read(next(n for n in z.namelist() if n.endswith("_Color.jpg"))))
    return Image.open(path).convert("RGB").resize((SIZE, SIZE))


def tile_noise(rng, cells):
    """Smooth noise that tiles, 0..1, SIZE square."""
    g = rng.random((cells, cells)).astype(np.float32)
    im = Image.fromarray((np.pad(g, 2, mode="wrap") * 255).astype(np.uint8))
    s = SIZE // cells
    return np.asarray(im.resize(((cells + 4) * s,) * 2, Image.BICUBIC))[2 * s:2 * s + SIZE, 2 * s:2 * s + SIZE] / 255.0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--cache", required=True)
    a = ap.parse_args()
    os.makedirs(a.cache, exist_ok=True)

    def one(n):
        try:
            fetch(a.cache, n, "diff").convert("RGB").resize((SIZE, SIZE)).save(f"{a.out}/{n}_diff.png", compress_level=1)
            fetch(a.cache, n, "nor_dx").convert("RGB").resize((SIZE, SIZE)).save(f"{a.out}/{n}_nor.jpg", quality=93)
            fetch(a.cache, n, "rough").convert("L").resize((SIZE, SIZE)).save(f"{a.out}/{n}_rough.jpg", quality=90)
        except Exception as e:
            print(n, e)

    with ThreadPoolExecutor(6) as ex:
        list(ex.map(one, POLYHAVEN))
    moss = np.asarray(moss_scan(a.cache)).astype(np.float32)
    moss *= np.array([70, 78, 28], np.float32) / moss.mean((0, 1))  # deep forest green, whatever the scan's light was
    for k, (n, amount) in enumerate(MOSSY.items()):
        d = np.asarray(Image.open(f"{a.out}/{n}_diff.png").convert("RGB")).astype(np.float32)
        rng = np.random.default_rng(100 + k)
        broad = 0.6 * tile_noise(rng, 4) + 0.28 * tile_noise(rng, 16) + 0.12 * tile_noise(rng, 64)
        lum = d.mean(2)
        blur = np.asarray(Image.fromarray(lum.astype(np.uint8)).filter(ImageFilter.GaussianBlur(12))).astype(np.float32)
        crack = np.clip((blur - lum) / 40 + 0.5, 0, 1)  # dark cracks hold water, moss starts there
        f = np.clip((broad * 0.75 + crack * 0.35 - (0.80 - amount * 0.42)) * 5, 0, 1)[..., None]
        green = moss * (0.75 + 0.5 * tile_noise(rng, 32)[..., None])
        lichen = np.clip((tile_noise(rng, 24) * 0.7 + tile_noise(rng, 128) * 0.3 - 0.66) * 9, 0, 1)[..., None] * 0.55
        out = d * (1 - lichen) + np.array([150, 158, 138], np.float32) * (0.6 + 0.4 * lum[..., None] / 128) * lichen
        out = out * (1 - f * 0.9) + green * f * 0.9
        Image.fromarray(np.clip(out, 0, 255).astype(np.uint8)).save(f"{a.out}/{n}m_diff.png", compress_level=1)
        r = np.asarray(Image.open(f"{a.out}/{n}_rough.jpg").convert("L")).astype(np.float32)
        Image.fromarray(np.clip(r * (1 - f[..., 0]) + 235 * f[..., 0], 0, 255).astype(np.uint8)).save(f"{a.out}/{n}m_rough.jpg", quality=90)
        Image.open(f"{a.out}/{n}_nor.jpg").save(f"{a.out}/{n}m_nor.jpg", quality=93)
    print("barks:", len(POLYHAVEN) + len(SCANNED), "plus", len(MOSSY), "mossy")


if __name__ == "__main__":
    main()
