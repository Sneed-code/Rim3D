#!/usr/bin/env python3
"""Scanned moss, rust, mud, leaks, grime and scratches for the wear on bases (docs/design/base-wear.md): downloads the
free (CC0) ambientCG scans in assets/wear_textures.json and packs them into three stacks of square BGRA layers in
game/Content/ThirdParty/WearTextures/ (wear_layers.bin colour + height, wear_masks.bin four masks a layer, wear_bumps.bin surface detail, wear.json their
sizes). The WetLook commandlet imports them as texture arrays.

  python tools/wear_textures.py [folder]     [folder] other than the project's, for previews
"""
import importlib
import io
import json
import subprocess
import sys
import urllib.request
import zipfile
from pathlib import Path


def need(module, package):
    """The module, installed first if the PC's Python lacks it (as tools/title_planet.py does)."""
    try:
        return importlib.import_module(module)
    except ImportError:
        hidden = getattr(subprocess, "CREATE_NO_WINDOW", 0)
        subprocess.run([sys.executable, "-m", "pip", "install", "--quiet", package], check=True, creationflags=hidden)
        importlib.invalidate_caches()
        return importlib.import_module(module)


np = need("numpy", "numpy")
Image = need("PIL.Image", "pillow")

ROOT = Path(__file__).resolve().parent.parent
LIST = ROOT / "assets" / "wear_textures.json"
DEST = ROOT / "game" / "Content" / "ThirdParty" / "WearTextures"
AGENT = {"User-Agent": "Rim3D-wear-textures"}
KINDS = ("Color", "Opacity", "Displacement", "NormalDX", "Roughness")


def fetch(scan, raw):
    """The scan's maps in raw/, downloaded once."""
    done = raw / f"{scan}.v2"
    if done.exists():
        return
    url = f"https://ambientcg.com/get?file={scan}_1K-JPG.zip"
    with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=180) as r:
        z = zipfile.ZipFile(io.BytesIO(r.read()))
    for kind in KINDS:
        for name in z.namelist():
            if name.endswith(f"_{kind}.jpg"):
                (raw / f"{scan}_{kind}.jpg").write_bytes(z.read(name))
    done.write_text("ok")


def grey(raw, scan, kind, size):
    img = Image.open(raw / f"{scan}_{kind}.jpg").convert("L").resize((size, size), Image.LANCZOS)
    return np.asarray(img, dtype=np.uint8)


def stretch(a, low=1.0, high=99.5):
    """The scan's own black and white at 0 and 255: some are very faint."""
    lo, hi = np.percentile(a, (low, high))
    table = np.clip((np.arange(256) - lo) * 255.0 / max(hi - lo, 1.0), 0, 255).astype(np.uint8)
    return table[a]


def mask(raw, text, size):
    name, _, rest = text.lstrip("-").partition(":")
    kind, _, how = rest.partition(":")
    a = grey(raw, name, kind, size)
    if text.startswith("-"):
        a = 255 - a
    if how == "mirror":
        a = a[:, ::-1]
    return stretch(a)


def layer(raw, scan, size):
    colour = np.asarray(Image.open(raw / f"{scan}_Color.jpg").convert("RGB").resize((size, size), Image.LANCZOS), dtype=np.uint8)
    return np.dstack([colour[..., ::-1], stretch(grey(raw, scan, "Displacement", size), 0.5, 99.5)])


def level(a, spread):
    """A map as differences from its own middle: grey 128, about `spread` of the range either way."""
    a = a.astype(np.float32)
    a = (a - a.mean()) / max(float(a.std()), 1.0)
    return np.clip(128.0 + a * spread * 127.0, 0, 255).astype(np.uint8)


def bump(raw, scan, size):
    normal = np.asarray(Image.open(raw / f"{scan}_NormalDX.jpg").convert("RGB").resize((size, size), Image.LANCZOS), dtype=np.uint8)
    dull = grey(raw, scan, "Roughness", size)
    dark = grey(raw, scan, "Color", size)
    return np.dstack([level(dull, 0.33), level(normal[..., 1], 0.3), level(normal[..., 0], 0.3), level(dark, 0.33)])


def main():
    spec = json.loads(LIST.read_text(encoding="utf-8"))
    dest = Path(sys.argv[1]) if len(sys.argv) > 1 else DEST
    raw = dest / "raw"
    raw.mkdir(parents=True, exist_ok=True)
    size = int(spec["size"])
    scans = sorted(set(spec["layers"]) | set(spec["bumps"]) | {m.lstrip("-").split(":")[0] for four in spec["masks"] for m in four})
    for scan in scans:
        fetch(scan, raw)
    with open(dest / "wear_layers.bin", "wb") as f:
        for scan in spec["layers"]:
            f.write(layer(raw, scan, size).tobytes())
    with open(dest / "wear_masks.bin", "wb") as f:
        for four in spec["masks"]:
            r, g, b, a = (mask(raw, m, size) for m in four)
            f.write(np.dstack([b, g, r, a]).tobytes())
    with open(dest / "wear_bumps.bin", "wb") as f:
        for scan in spec["bumps"]:
            f.write(bump(raw, scan, size).tobytes())
    (dest / "wear.json").write_text(json.dumps({"size": size, "layers": len(spec["layers"]), "masks": len(spec["masks"]), "bumps": len(spec["bumps"])}))
    print(f"wear textures: {len(scans)} scans, {len(spec['layers'])} colour layers, {4 * len(spec['masks'])} masks, {len(spec['bumps'])} bump layers in {dest}")


if __name__ == "__main__":
    main()
