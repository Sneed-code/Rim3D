"""Shows real game pictures through the game's tone curves: takes Unreal's film curve off a screenshot, then lays each
of ours on exactly as the game does (shaper, then the 16-step table).

    python3 tools/look/preview.py out.jpg shot.png [shot.png ...] [--width 900] [--looks unreal,natural,film]

shot.png@dusk or shot.png@night lays look.json's grade for that hour on ours too.

A screenshot holds no more light than the screen showed: what was pure white or black stays so. The game does better.
"""
import argparse
import json

import numpy as np
from PIL import Image, ImageDraw, ImageFont

import make_curves as mc
import ue_film as ue

NAMES = {"unreal": "Unreal's look (now)", "natural": "Natural", "film": "Film-like"}
_back = {}


def scene(codes):
    """Screen colour back to scene light, through a fine table (the exact way back is slow)."""
    n = 49
    if "t" not in _back:
        g = np.linspace(0, 1, n)
        b, gr, r = np.meshgrid(g, g, g, indexing="ij")
        c = np.stack([r, gr, b], -1).reshape(-1, 3)
        _back["t"] = np.log2(np.clip(ue.unfilm(ue.to_linear(np.clip(c, 0.004, 0.985)), ue.ENGINE), 1e-5, 60)).reshape(n, n, n, 3)
    size, mc.SIZE = mc.SIZE, n
    out = 2 ** mc.lookup(_back["t"], codes)
    mc.SIZE = size
    return out


def grade(c, when):
    """look.json's dusk or night grade, as the engine lays it on before the curve."""
    if not when:
        return c
    g = json.loads((mc.ROOT / "data/look.json").read_text(encoding="utf-8"))["toneCurves"][when]
    y = (c @ ue.LUMA)[..., None]
    c = np.maximum(y + (c - y) * g["saturation"], 0)
    return 0.18 * (c / 0.18) ** g["contrast"] * np.array(g["gain"])


def show(img, look, when=None):
    if look == "unreal":
        return img
    codes = np.asarray(img, dtype=np.float32) / 255
    tab = mc.table(look)
    rows = [mc.through_game(tab, grade(scene(part), when)) for part in np.array_split(codes, 8)]
    return Image.fromarray((np.clip(np.concatenate(rows), 0, 1) * 255 + 0.5).astype(np.uint8))


def main():
    a = argparse.ArgumentParser()
    a.add_argument("out")
    a.add_argument("shots", nargs="+")
    a.add_argument("--width", type=int, default=900)
    a.add_argument("--looks", default="unreal,natural,film")
    o = a.parse_args()
    looks = o.looks.split(",")
    rows = []
    for shot in o.shots:
        path, _, when = shot.partition("@")
        img = Image.open(path).convert("RGB")
        img = img.resize((o.width, round(img.height * o.width / img.width)), Image.LANCZOS)
        rows.append([show(img, k, when) for k in looks])
    bar = o.width // 20
    sheet = Image.new("RGB", (o.width * len(looks), bar + sum(r[0].height for r in rows)), (16, 16, 16))
    d = ImageDraw.Draw(sheet)
    font = ImageFont.load_default(size=bar * 0.62)
    for i, k in enumerate(looks):
        d.text((i * o.width + bar // 3, bar // 8), NAMES[k], font=font, fill=(235, 235, 235))
    y = bar
    for r in rows:
        for i, img in enumerate(r):
            sheet.paste(img, (i * o.width, y))
        y += r[0].height
    sheet.save(o.out, quality=92)


if __name__ == "__main__":
    main()
