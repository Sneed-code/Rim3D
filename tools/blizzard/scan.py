"""Packs the snow a blizzard leaves into assets/textures/snow_crust.png: colour over its own mean, halved, and height in the fourth channel:
  python3 tools/blizzard/scan.py <folder>   the folder: snow_02 from Poly Haven, snow_02_diff.jpg and snow_02_disp.jpg"""
import os, sys
import numpy as np
from PIL import Image
small = lambda k, mode: np.asarray(Image.open(f'{sys.argv[1]}/snow_02_{k}.jpg').convert(mode).resize((1024, 1024), Image.LANCZOS)).astype('f4') / 255
d, h = small('diff', 'RGB') ** 2.2, small('disp', 'L'); lo, hi = np.percentile(h, (.5, 99.5))
out = np.dstack([d / d.mean((0, 1)) / 2, (h - lo) / (hi - lo)])
Image.fromarray((np.clip(out, 0, 1) * 255 + .5).astype('u1'), 'RGBA').save(os.path.dirname(os.path.abspath(__file__)) + '/../../assets/textures/snow_crust.png', optimize=True)
