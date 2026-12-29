"""Takes the scanned man's own marks out of the shared pore picture (assets/people_skin/relief.png, docs/design/photoreal-people.md "Real pores"): the rims of his
nostrils and shut eyes, which stood beside ours as rings, his ears' outlines, and the single scars and folds that everybody in the game wore in the same place. What
is taken out is filled with pores from his own cheek. face_relief.py ends with this; on a picture that is already clean it changes next to nothing.

    python3 tools/makehuman/relief_clean.py            cleans assets/people_skin/relief.png in place"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
PICTURE = os.path.join(HERE, "..", "..", "assets", "people_skin", "relief.png")
SLOPE = 0.20 * 6.0      # face_relief.py: how steep the picture's normals are for its heights
# Middle and half size in texels of the 2048 picture (x down the face, y out from its middle), how strong the pores are there, and how soft its edge.
ZONES = [((1330, 95), (105, 135), 0.75, 0.25),       # the nostril and its wing
         ((1398, 30), (40, 60), 0.6, 0.4),           # under the nose
         ((1052, 262), (152, 118), 0.42, 0.18),      # the shut eye's lids and their seams
         ((935, 250), (60, 110), 0.42, 0.3), ((1020, 60), (95, 70), 0.6, 0.4),
         ((1668, 128), (62, 62), 0.45, 0.3),         # the corner of the mouth
         ((1075, 1050), (285, 165), 0.22, 0.12),     # the ear
         ((60, 60), (150, 150), 0.8, 0.3), ((897, 30), (22, 110), 0.8, 0.4), ((40, 215), (60, 60), 0.8, 0.4)]
CHEEK = (1080, 420, 1480, 780)      # x0, y0, x1, y1: clean pores to fill with
LIPS = ((1660, 0), (175, 118))      # creases stay


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def quilt(high, shape, seed=5, size=72):
    """More of the cheek: patches from random places, turned and mirrored, laid over each other so that no seam shows and none gets fainter."""
    rng = np.random.default_rng(seed)
    x0, y0, x1, y1 = CHEEK
    src = high[y0:y1, x0:x1]
    ramp = np.sin(np.pi * (np.arange(size) + 0.5) / size)
    w = np.outer(ramp, ramp)
    out, sum2 = np.zeros((shape[0] + size, shape[1] + size), "f4"), np.zeros((shape[0] + size, shape[1] + size), "f4")
    for y in range(0, shape[0], size // 2):
        for x in range(0, shape[1], size // 2):
            i, j = rng.integers(src.shape[0] - size), rng.integers(src.shape[1] - size)
            p = np.rot90(src[i:i + size, j:j + size], rng.integers(4))
            out[y:y + size, x:x + size] += (p if rng.random() < 0.5 else p[:, ::-1]) * w
            sum2[y:y + size, x:x + size] += w * w
    return (out / np.sqrt(np.maximum(sum2, 1e-6)))[:shape[0], :shape[1]]


def clean(picture):
    """picture: RGBA, 0 to 1 (red and green the normal, blue the height)."""
    import cv2
    high = picture[..., 2].astype("f4") - 0.5
    x, y = np.meshgrid(np.arange(high.shape[1], dtype="f4"), np.arange(high.shape[0], dtype="f4"))
    take, much = np.zeros_like(high), np.ones_like(high)
    for (cx, cy), (rx, ry), strong, soft in ZONES:
        m = step(1.0 + soft, 1.0 - soft * 0.2, np.sqrt(((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2))
        much += (strong - much) * m
        take = np.maximum(take, m)
    lips = step(1.25, 0.95, np.sqrt(((x - LIPS[0][0]) / LIPS[1][0]) ** 2 + ((y - LIPS[0][1]) / LIPS[1][1]) ** 2))
    # One man's scars and moles: whatever stands out of the pores round it as something wider than a pore.
    wide = cv2.GaussianBlur(high, (0, 0), 3.2)
    usual = np.sqrt(cv2.GaussianBlur(wide * wide, (0, 0), 45)) + 0.012
    scar = cv2.GaussianBlur(cv2.dilate((np.abs(wide) > 2.35 * usual).astype("f4"), np.ones((15, 15))), (0, 0), 4) * (1 - lips)
    # The chin's side and the jaw were stretched from a few texels into streaks.
    streak = 0.65 * step(1760, 1880, x) + 0.5 * step(1500, 1750, x) * step(260, 420, y) * (1 - step(1760, 1880, x))
    here = step(0.004, 0.02, np.sqrt(cv2.GaussianBlur(high * high, (0, 0), 30)))      # nothing where the sheet has nothing (the back of the head)
    take = np.maximum.reduce([take, np.clip(scar, 0, 1), streak * here * (1 - lips)])
    fresh = quilt(high, high.shape) * much * np.maximum(here, take > 0.99)
    gx, gy = -np.gradient(fresh, axis=1) * SLOPE, -np.gradient(fresh, axis=0) * SLOPE
    long = np.sqrt(gx ** 2 + gy ** 2 + 1)
    keep = np.sqrt(np.clip(1 - take, 0, 1))      # both at half strength where they meet would leave a faint band
    fill = np.sqrt(np.clip(take, 0, 1))
    out = picture.astype("f4").copy()
    out[..., 0] = 0.5 + (picture[..., 0] - 0.5) * keep + gx / long * 0.5 * fill
    out[..., 1] = 0.5 + (picture[..., 1] - 0.5) * keep + gy / long * 0.5 * fill
    out[..., 2] = 0.5 + high * keep + fresh * fill
    return np.clip(out, 0, 1), take


if __name__ == "__main__":
    import cv2
    path = sys.argv[1] if len(sys.argv) > 1 else PICTURE
    im = cv2.imread(path, cv2.IMREAD_UNCHANGED)[..., [2, 1, 0, 3]].astype("f4") / 255
    done, took = clean(im)
    cv2.imwrite(sys.argv[2] if len(sys.argv) > 2 else path, (done[..., [2, 1, 0, 3]] * 255 + 0.5).astype("u1"))
    print("relief_clean: %.1f %% of the picture filled afresh" % (took.mean() * 100))
