#!/usr/bin/env python3
"""The close-up grain every model shares (docs/design/micro-surfaces.md): the layers of the texture array T_Micro, made from
the free (CC0) ambientCG scans named in assets/micro_surfaces.json. The WetLook commandlet turns them into the texture.

  python tools/micro_surfaces.py [--out <folder>] [--scans <folder>] [--png] [--force]

A layer has no colour of its own; it only leans what the model already has, 0.5 meaning "leave it":
  red, green  the slopes of the bumps (tangent space, green up)
  blue        rougher or glossier
  alpha       lighter or darker
Written only when missing or older than this file and the list. --png also writes one picture a layer, to look at.
"""
import argparse
import io
import json
import sys
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from wear_textures import need  # the module, installed first if the PC's Python lacks it

np = need("numpy", "numpy")
Image = need("PIL.Image", "pillow")

ROOT = Path(__file__).resolve().parent.parent
LIST = ROOT / "assets" / "micro_surfaces.json"
MAPS = ("Color", "NormalGL", "Roughness")


def fetch(name, scans):
    if all((scans / f"{name}_{k}.jpg").exists() for k in MAPS):
        return
    ask = urllib.request.Request(f"https://ambientcg.com/get?file={name}_1K-JPG.zip", headers={"User-Agent": "game-textures"})
    with urllib.request.urlopen(ask, timeout=300) as r:
        z = zipfile.ZipFile(io.BytesIO(r.read()))
    for member in z.namelist():
        for k in MAPS:
            if member.endswith(f"_{k}.jpg"):
                (scans / f"{name}_{k}.jpg").write_bytes(z.read(member))


def picture(scans, name, kind, size):
    im = Image.open(scans / f"{name}_{kind}.jpg").convert("RGB" if kind == "NormalGL" else "L")
    return np.asarray(im.resize((size, size), Image.LANCZOS), dtype=np.float32) / 255


def soft(a, r):
    """Blurred by r pixels, still tiling."""
    f = [np.exp(-2 * (np.pi * r * np.fft.fftfreq(n)) ** 2) for n in a.shape]
    return np.fft.ifft2(np.fft.fft2(a) * f[0][:, None] * f[1][None]).real.astype(np.float32)


def centred(a, depth):
    """About 0.5, with nearly all of it (2.5 spreads) inside depth: a scan's few stray specks don't decide its strength."""
    a = a - np.median(a)
    return 0.5 + np.clip(a / max(2.5 * a.std(), 1e-4), -1, 1) * 0.5 * depth


def layer(s, scans, size):
    if s["bumpFrom"] == "normal":
        n = picture(scans, s["bump"], "NormalGL", size)
        slope = n[..., :2] * 2 - 1
        # The larger waves of a scan show as a repeat; only its grain is wanted.
        slope = np.dstack([slope[..., i] - soft(slope[..., i], size / 24) for i in (0, 1)])
    else:
        h = soft(picture(scans, s["bump"], "Color", size), 0.7)
        h = np.pad(h - soft(h, size / 40), 1, mode="wrap")
        dy, dx = np.gradient(h)
        slope = np.dstack([-dx[1:-1, 1:-1], dy[1:-1, 1:-1]])
    slope *= s["slope"] / max(float(np.sqrt((slope ** 2).mean())), 1e-5)
    tone = picture(scans, s["tone"], "Color", size)
    # Big blotches out, for the same reason; the shader lays the layer over itself at a larger scale for those.
    tone = tone - 0.75 * soft(tone, size / 10)
    rough = picture(scans, s["tone"], "Roughness", size)
    rough = rough - 0.75 * soft(rough, size / 10)
    if rough.std() < 0.004:  # a scan with one gloss all over: dark hollows are rougher
        rough = -tone
    return np.dstack([np.clip(slope * 0.5 + 0.5, 0, 1), centred(rough, s["roughDepth"]), centred(tone, s["toneDepth"])])


def main():
    ask = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ask.add_argument("--out", type=Path, default=ROOT / "game" / "Content" / "ThirdParty" / "MicroSurfaces")
    ask.add_argument("--scans", type=Path, default=ROOT / "assets" / "raw" / "micro_surfaces")
    ask.add_argument("--png", action="store_true")
    ask.add_argument("--force", action="store_true")
    args = ask.parse_args()
    data = json.loads(LIST.read_text(encoding="utf-8"))
    size, surfaces = data["size"], data["surfaces"]
    out = args.out / "micro.bin"
    if out.exists() and not args.force and out.stat().st_mtime > max(LIST.stat().st_mtime, Path(__file__).stat().st_mtime):
        print("micro_surfaces: up to date")
        return 0
    args.out.mkdir(parents=True, exist_ok=True)
    args.scans.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(6) as pool:
        list(pool.map(lambda n: fetch(n, args.scans), sorted({s[k] for s in surfaces for k in ("bump", "tone")})))
    parts = []
    for s in surfaces:
        rgba = np.uint8(np.round(layer(s, args.scans, size) * 255))
        if args.png:
            Image.fromarray(rgba, "RGBA").save(args.out / f"micro_{s['name']}.png")
        parts.append(rgba[..., [2, 1, 0, 3]].tobytes())  # Unreal's BGRA
    part = out.with_suffix(".part")
    part.write_bytes(b"".join(parts))
    part.replace(out)
    print(f"micro_surfaces: wrote {len(surfaces)} layers of {size} to {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
