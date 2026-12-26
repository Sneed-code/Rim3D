#!/usr/bin/env python3
"""Writes the names over a world map drawn by simrun, so a map can be looked at without the game.

  build/simrun --world map.png --home-world --world-scale 60
  python3 tools/world_map_picture.py map.png out.png [--crop x0 y0 x1 y1 (tiles)] [--width 2400] [--zoom 28] [--legend]

The lines, lands and markers are the game's own (ColonySim/WorldMapMarks.h); the names are laid out here by the rules the
world map screen uses: big places first, a name that finds no room is left out. Needs Pillow.
"""
import argparse
import json

from PIL import Image, ImageDraw, ImageFont

DEJAVU = "/usr/share/fonts/truetype/dejavu/DejaVu"
ROW = 0.8660254


def font(name, size):
    try:
        return ImageFont.truetype(f"{DEJAVU}{name}.ttf", int(size))
    except OSError:
        return ImageFont.load_default(int(size))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("map")
    ap.add_argument("out")
    ap.add_argument("--crop", type=float, nargs=4)
    ap.add_argument("--width", type=int, default=2400)
    ap.add_argument("--zoom", type=float, default=60, help="which names show: as in the game, a tile this many pixels wide")
    ap.add_argument("--legend", action="store_true")
    ap.add_argument("--title", default="")
    a = ap.parse_args()
    d = json.load(open(a.map + ".names.json", encoding="utf-8"))
    im = Image.open(a.map).convert("RGB")
    per = im.width / (d["width"] + 0.5)
    x0, y0, x1, y1 = a.crop or (0, 0, d["width"] + 0.5, im.height / per)
    im = im.crop(tuple(int(v * per) for v in (x0, y0, x1, y1)))
    scale = a.width / im.width
    im = im.resize((a.width, int(im.height * scale)), Image.LANCZOS)
    per *= scale
    draw = ImageDraw.Draw(im, "RGBA")
    unit = a.width / 2400
    taken = []

    def at(x, y):
        return (x - x0) * per, (y - y0) * per

    def free(b):
        if b[0] < 4 or b[1] < 4 or b[2] > im.width - 4 or b[3] > im.height - 4:
            return False
        return all(b[0] >= t[2] or b[2] <= t[0] or b[1] >= t[3] or b[3] <= t[1] for t in taken)

    rows = []
    if a.legend:
        f = font("Sans", 19 * unit)
        lands = sorted((c for c in d["factions"] if c[4] >= 12), key=lambda c: -c[4])
        rows = [(c[0][0].upper() + c[0][1:], tuple(c[1:4])) for c in lands]
        high = 27 * unit
        # (the lines' key first, then the lands)
        w, h = 330 * unit, (len(rows) + 9) * high + 34 * unit
        bx, by = 18 * unit, im.height - h - 18 * unit
        taken.append((bx, by, bx + w, by + h))
        draw.rounded_rectangle((bx, by, bx + w, by + h), 10 * unit, fill=(18, 20, 24, 222), outline=(200, 190, 160, 255), width=max(1, int(2 * unit)))
        y = by + 14 * unit
        for text, ink, width in (("Highway", (240, 168, 52), 9), ("Paved road", (236, 222, 178), 6), ("Stone road", (186, 160, 122), 4), ("Dirt road", (150, 112, 70), 3), ("Railway", None, 0)):
            m = y + high * 0.45
            if ink:
                draw.line((bx + 16 * unit, m, bx + 64 * unit, m), fill=(30, 22, 16, 255), width=int((width + 4) * unit))
                draw.line((bx + 16 * unit, m, bx + 64 * unit, m), fill=ink + (255,), width=max(1, int(width * unit)))
            else:
                draw.line((bx + 16 * unit, m, bx + 64 * unit, m), fill=(16, 16, 20, 255), width=int(8 * unit))
                for i in range(3):
                    draw.line((bx + (20 + 16 * i) * unit, m, bx + (28 + 16 * i) * unit, m), fill=(236, 232, 220, 255), width=int(4 * unit))
            draw.text((bx + 80 * unit, y), text, font=f, fill=(236, 232, 220, 255))
            y += high
        draw.ellipse((bx + 32 * unit, y + 3 * unit, bx + 48 * unit, y + 19 * unit), fill=(255, 222, 40, 255), outline=(20, 16, 4, 255), width=max(1, int(2 * unit)))
        draw.text((bx + 80 * unit, y), "Your start", font=f, fill=(255, 222, 40, 255))
        y += high * 1.4
        draw.text((bx + 16 * unit, y), "Whose land", font=font("Sans-Bold", 19 * unit), fill=(236, 232, 220, 255))
        y += high
        for text, ink in rows:
            draw.rectangle((bx + 20 * unit, y + 2 * unit, bx + 58 * unit, y + 20 * unit), fill=ink + (255,), outline=(240, 236, 226, 255))
            draw.text((bx + 80 * unit, y), text, font=f, fill=(236, 232, 220, 255))
            y += high
    if a.title:
        f = font("Serif-Bold", 40 * unit)
        w = draw.textlength(a.title, font=f)
        box = (18 * unit, 18 * unit, 18 * unit + w + 40 * unit, 84 * unit)
        taken.append(box)
        draw.rounded_rectangle(box, 10 * unit, fill=(18, 20, 24, 222), outline=(200, 190, 160, 255), width=max(1, int(2 * unit)))
        draw.text((38 * unit, 26 * unit), a.title, font=f, fill=(240, 232, 210, 255))
    for p in d["places"]:
        x, y = at(p[1], p[2])
        r = p[4] * per + 2
        taken.append((x - r, y - r, x + r, y + r))
    W = d["width"]
    s = d["start"]
    if s >= 0:
        sx, sy = at(s % W + (1.0 if s // W & 1 else 0.5), 0.5773503 + s // W * ROW)
        taken.append((sx - 0.3 * per, sy - 0.3 * per, sx + 0.3 * per, sy + 0.3 * per))

    def name(x, y, gap, text, f, ink, rim=(12, 10, 8, 255), width=3):
        b = draw.textbbox((0, 0), text, font=f)
        w, h = b[2] - b[0], b[3] - b[1]
        for px, py in ((x - w / 2, y + gap), (x - w / 2, y - gap - h), (x + gap, y - h / 2), (x - gap - w, y - h / 2), (x + gap * 0.7, y + gap * 0.5), (x + gap * 0.7, y - gap * 0.5 - h)):
            if free((px - 2, py - 1, px + w + 2, py + h + 1)):
                taken.append((px - 2, py - 1, px + w + 2, py + h + 1))
                draw.text((px - b[0], py - b[1]), text, font=f, fill=ink, stroke_width=max(1, int(width * unit)), stroke_fill=rim)
                return True
        return False

    look = {"City": ("Sans-Bold", 27), "Town": ("Sans-Bold", 20), "Village": ("Sans", 17), "Camp": ("Sans", 14)}
    if s >= 0:
        name(sx, sy, 0.3 * per + 5 * unit, "YOUR START", font("Sans-Bold", 21 * unit), (255, 226, 60, 255))
    placed = 0

    def places(kinds):
        nonlocal placed
        for p in d["places"]:
            if p[3] in kinds and p[5] <= a.zoom:
                x, y = at(p[1], p[2])
                if 0 < x < im.width and 0 < y < im.height:
                    kind, size = look[p[3]]
                    placed += name(x, y, p[4] * per + 4 * unit, p[0], font(kind, size * unit), (250, 244, 230, 255))

    places(("City", "Town"))
    for g in d["signs"]:
        x, y = at(g[1], g[2])
        f = font("Sans-Bold", (18 if g[3] == "Highway" else 14) * unit)
        w, h = draw.textlength(g[0], font=f) + 16 * unit, (28 if g[3] == "Highway" else 22) * unit
        for dx, dy in ((0, 0), (0, -h), (0, h), (w * 0.6, 0), (-w * 0.6, 0)):
            b = (x - w / 2 + dx, y - h / 2 + dy, x + w / 2 + dx, y + h / 2 + dy)
            if free(b):
                taken.append(b)
                draw.rounded_rectangle(b, 5 * unit, fill=(20, 92, 62, 240) if g[3] == "Highway" else (52, 56, 62, 225), outline=(240, 240, 230, 255), width=max(1, int(1.6 * unit)))
                draw.text((b[0] + 8 * unit, (b[1] + b[3]) / 2), g[0], font=f, fill=(248, 248, 240, 255), anchor="lm")
                break
    places(("Village",))
    for m in sorted(d["landmarks"], key=lambda m: -m[4]):
        x, y = at(m[1], m[2])
        wet = m[3] in ("Sea", "Lake")
        size = max(15, min(34, m[4] * 2.6)) * unit
        f = font("Serif-Bold" if m[3] != "Sea" else "Serif", size)
        text = m[0].upper() if m[4] >= 7 else m[0]
        gap = size * (0.22 if m[4] >= 7 else 0.04)
        w = sum(draw.textlength(c, font=f) + gap for c in text)
        for dy in (0, -size * 1.4, size * 1.4, -size * 2.8, size * 2.8):
            b = (x - w / 2, y + dy - size * 0.6, x + w / 2, y + dy + size * 0.6)
            if free(b):
                taken.append(b)
                cx = b[0]
                for c in text:
                    draw.text((cx, y + dy), c, font=f, fill=(186, 220, 240, 235) if wet else (246, 236, 208, 235), stroke_width=max(1, int(2 * unit)),
                              stroke_fill=(14, 30, 48, 190) if wet else (40, 28, 14, 200), anchor="lm")
                    cx += draw.textlength(c, font=f) + gap
                break
    places(("Camp",))
    im.save(a.out)
    print(f"{a.out}: {im.width} x {im.height}, {placed} places named")


if __name__ == "__main__":
    main()
