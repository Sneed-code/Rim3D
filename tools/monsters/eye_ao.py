"""The baked shadow map of a body whose eyes lie under a wet dome and whose mouth opens: the dome shades the whole eye black and the closed mouth
its own inside. Gives every eyeball its shade by how far round it one looks (clear in the middle, dark under the lids) and keeps a little light
everywhere else (docs/design/monster-making.md "Floating ones").

  python3 tools/monsters/eye_ao.py <who> <folder with Body.npz and T_*.png>"""
import sys

import numpy as np
from PIL import Image, ImageDraw

WHO, FOLDER = sys.argv[1:3]
LEAST = 0.2          # what is left of the light in the deepest fold: it is seen when it moves

z = np.load(f"{FOLDER}/Body.npz")
for tag, slot in (("Skin", 0), ("Hard", 1)):
    file = f"{FOLDER}/T_{WHO}_{tag}_AO.png"
    im = Image.open(file)
    if im.info.get("eyes") == "done":
        continue
    a = np.asarray(im.convert("L"), np.float32) / 255
    a = LEAST + (1 - LEAST) * a
    if slot == 1:
        faces = z["F"][z["slot"] == 1]
        shade = Image.new("L", im.size, 0)
        pen = ImageDraw.Draw(shade)
        for eye, at, look, size in zip(z["eyes"], z["eye_at"], z["eye_look"], z["eye_size"]):
            away = z["P"] - at
            mine = faces[(np.linalg.norm(away, axis=1)[faces] < 1.12 * size).all(1)]
            cos = (away @ look) / np.maximum(np.linalg.norm(away, axis=1) * np.linalg.norm(look), 1e-6)
            for f in mine:
                k = np.clip((np.degrees(np.arccos(np.clip(cos[f], -1, 1))).mean() - 35) / 45, 0, 1)
                uv = z["UV"][f] * (1, -1) + (0, 1)
                middle = uv.mean(0)
                uv = middle + (uv - middle) * (1 + 4 / im.size[0] / max(np.linalg.norm(uv - middle, axis=1).min(), 1e-4))    # a little over the edge
                pen.polygon([tuple(q) for q in uv * im.size[0]], fill=int(255 * (1 - 0.65 * k * k * (3 - 2 * k))))
            print(eye, len(mine), "faces")
        s = np.asarray(shade, np.float32) / 255
        a = np.where(s > 0, s, a)
    from PIL.PngImagePlugin import PngInfo
    note = PngInfo()
    note.add_text("eyes", "done")
    Image.fromarray((a * 255).round().astype(np.uint8)).convert("RGB").save(file, pnginfo=note)
