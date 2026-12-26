"""Puts a reference picture above our render at the same size, to list what still differs.

    python3 -I side_by_side.py reference.png render.jpg out.jpg [--crop x0,y0,x1,y1]   (crop in 0..1 of both pictures)
"""
import argparse

from PIL import Image

ap = argparse.ArgumentParser()
ap.add_argument("reference")
ap.add_argument("render")
ap.add_argument("out")
ap.add_argument("--crop", default="0,0,1,1")
ap.add_argument("--width", type=int, default=1200)
a = ap.parse_args()
x0, y0, x1, y1 = (float(v) for v in a.crop.split(","))
parts = []
for path in (a.reference, a.render):
    im = Image.open(path).convert("RGB")
    w, h = im.size
    im = im.crop((int(x0 * w), int(y0 * h), int(x1 * w), int(y1 * h)))
    parts.append(im.resize((a.width, a.width * im.size[1] // im.size[0]), Image.LANCZOS))
sheet = Image.new("RGB", (a.width, sum(p.size[1] for p in parts) + 6))
sheet.paste(parts[0], (0, 0))
sheet.paste(parts[1], (0, parts[0].size[1] + 6))
sheet.save(a.out, quality=92)
