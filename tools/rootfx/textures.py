"""Packs the two scans of the entangling roots (colour, and height in the fourth channel) into assets/textures:
  python3 tools/rootfx/textures.py <folder>   the folder: chinese_cedar_bark and brown_mud_leaves_01 from Poly Haven, 2k jpg, <name>_diff.jpg and <name>_disp.jpg"""
import os, sys
import numpy as np
from PIL import Image
OUT = os.path.dirname(os.path.abspath(__file__)) + '/../../assets/textures/'
for name, to in (('chinese_cedar_bark', 'root_bark'), ('brown_mud_leaves_01', 'root_soil')):
    small = lambda k, mode: Image.open(f'{sys.argv[1]}/{name}_{k}.jpg').convert(mode).resize((1024, 1024), Image.LANCZOS)
    h = np.asarray(small('disp', 'L')).astype('f4'); lo, hi = np.percentile(h, (.5, 99.5)); d = small('diff', 'RGB')
    d.putalpha(Image.fromarray(np.clip((h - lo) / (hi - lo) * 255, 0, 255).astype('u1'))); d.save(f'{OUT}{to}.png')
