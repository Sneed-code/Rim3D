"""Where a bake found nothing to look at (black in the paint though a face of the body uses it), the same patch from right beside it is laid in, in every picture alike.
  unbaked.py <folder with Body.npz and T_*.png> ... [--look]      once per look, before pack.py; --look only counts"""
import glob
import re
import sys

import cv2
import numpy as np


def used(body, hard, side):
    """What the body's faces cover of a picture, without the outermost pixel."""
    mask = np.zeros((side, side), np.uint8)
    uv = body["UV"][body["F"][(body["slot"] > 0) == hard]]
    uv = np.stack([uv[..., 0], 1 - uv[..., 1]], -1) * side - 0.5
    for t in np.round(uv * 16).astype(np.int32):
        cv2.fillConvexPoly(mask, t, 255, cv2.LINE_8, 4)
    return cv2.erode(mask, np.ones((3, 3), np.uint8)) > 0


def beside(good, box, top, left):
    """The nearest shift at which everything in `box` (a mask, its corner at `top`, `left`) lands on what was baked."""
    y, x = np.nonzero(box)
    y, x = y + top, x + left
    thin = max(1, len(y) // 400)
    y, x = y[::thin], x[::thin]
    reach = max(np.ptp(y), np.ptp(x)) + 2
    best = (0.0, None)
    for far in np.linspace(reach * 0.5, reach * 6, 23):
        for a in np.arange(0, 2 * np.pi, np.pi / 12):
            dy, dx = int(far * np.sin(a)), int(far * np.cos(a))
            v, u = y + dy, x + dx
            ok = (v >= 0) & (u >= 0) & (v < good.shape[0]) & (u < good.shape[1])
            hit = good[np.clip(v, 0, good.shape[0] - 1), np.clip(u, 0, good.shape[1] - 1)] & ok
            if hit.mean() > best[0] + 0.02:
                best = (hit.mean(), (dy, dx))
        if best[0] > 0.97:
            break
    return best[1]


def mend(folder, look=False):
    body = np.load(folder + "/Body.npz")
    for paint in sorted(glob.glob(folder + "/T_*_BaseColor.png")):
        base = cv2.imread(paint)
        on = used(body, "_Hard_" in paint, base.shape[0])
        hole = (base.max(2) <= 1) & on
        many, lots, stats, _ = cv2.connectedComponentsWithStats(hole.astype(np.uint8))
        found = [i for i in range(1, many) if stats[i, 4] > 40]
        print(re.sub(".*/T_", "", paint), f"{100 * hole.sum() / on.sum():.2f}% unbaked in {len(found)} places, the largest {np.sqrt(stats[1:, 4].max(initial=0)):.0f} pixels across", flush=True)
        if look or not found:
            continue
        good, work = on & ~cv2.dilate(hole.astype(np.uint8), np.ones((7, 7))).astype(bool), []
        for i in found:
            x, y, w, h, _ = stats[i]
            grow = 12
            y0, y1, x0, x1 = max(0, y - grow), min(len(on), y + h + grow), max(0, x - grow), min(len(on), x + w + grow)
            here = cv2.dilate((lots[y0:y1, x0:x1] == i).astype(np.uint8), np.ones((9, 9)))
            at = beside(good, here > 0, y0, x0)
            if at:
                soft = np.maximum(cv2.GaussianBlur(here.astype(np.float32), (0, 0), 2.5), cv2.dilate((lots[y0:y1, x0:x1] == i).astype(np.uint8), np.ones((5, 5))).astype(np.float32))
                work.append((y0, y1, x0, x1, at, soft))
        for file in glob.glob(paint.replace("BaseColor", "*")):
            pic = cv2.imread(file, cv2.IMREAD_UNCHANGED)
            by, was = len(on) // len(pic), pic.copy()
            for y0, y1, x0, x1, (dy, dx), soft in work:
                yy, xx = np.arange(y0 // by, y1 // by), np.arange(x0 // by, x1 // by)
                if not len(yy) or not len(xx):
                    continue
                new = was[np.clip(yy + dy // by, 0, len(pic) - 1)][:, np.clip(xx + dx // by, 0, len(pic) - 1)]
                k = cv2.resize(soft, (len(xx), len(yy)), interpolation=cv2.INTER_AREA)
                k = k[..., None] if pic.ndim == 3 else k
                part = pic[yy[0]:yy[-1] + 1, xx[0]:xx[-1] + 1]
                part[:] = np.round(part * (1 - k) + new * k)
            cv2.imwrite(file, pic, [cv2.IMWRITE_PNG_COMPRESSION, 1])


if __name__ == "__main__":
    for one in [a for a in sys.argv[1:] if a != "--look"]:
        print(one)
        mend(one, "--look" in sys.argv)
