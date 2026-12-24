"""Lays what film.py --shots drew onto each shot's plate: python3 shots.py <folder> [seconds held at the end] -> <folder>/full/NNNN.jpg"""
import glob, os, sys
import numpy as np
from PIL import Image

D = sys.argv[1]; os.makedirs(D + "/full", exist_ok=True); plates = {}; n = 0
for f in sorted(glob.glob(D + "/[0-9]*_*_*_*.jpg")):
    k, shot, x, y = map(int, os.path.basename(f)[:-4].split("_"))
    if shot not in plates: plates[shot] = np.asarray(Image.open(f"{D}/plate{shot}.png").convert("RGB")).astype("f4")
    out = plates[shot].copy(); q = np.asarray(Image.open(f).convert("RGB")).astype("f4"); h, w = q.shape[:2]; h, w = min(h, out.shape[0] - y), min(w, out.shape[1] - x); q = q[:h, :w]
    # Soft edges, but not where the picture ends.
    ramp = lambda n, a, b: np.minimum(np.clip((np.arange(n) + 1) / 24, 0, 1) if a else np.ones(n), np.clip((n - np.arange(n)) / 24, 0, 1) if b else np.ones(n))
    m = (ramp(h, y > 0, y + h < out.shape[0])[:, None] * ramp(w, x > 0, x + w < out.shape[1])[None])[..., None]
    out[y:y + h, x:x + w] = out[y:y + h, x:x + w] * (1 - m) + q * m; Image.fromarray(np.uint8(out + .5)).save(f"{D}/full/{k:04d}.jpg", quality=95); n += 1
print(n, "frames")
