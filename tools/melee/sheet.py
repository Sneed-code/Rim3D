"""Frames in one picture: python3 sheet.py OUT.jpg COLUMNS dir [dir ...]"""
import glob, sys
from PIL import Image, ImageDraw
out, cols = sys.argv[1], int(sys.argv[2]); im = []
for d in sys.argv[3:]:
    for f in sorted(glob.glob(d + "/*.jpg")): im.append((f, Image.open(f)))
w, h = im[0][1].size; S = Image.new("RGB", (w * cols, h * ((len(im) + cols - 1) // cols)))
for i, (f, p) in enumerate(im): ImageDraw.Draw(p).text((6, 4), "/".join(f.split("/")[-2:]), fill=(255, 255, 0)); S.paste(p, (i % cols * w, i // cols * h))
S.save(out, quality=88)
