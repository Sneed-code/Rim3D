"""
Twig sprays for trees: whole leafy twigs laid out from scanned leaves, so a crown is thousands of leaves for a few triangles.
Pure image work: every leaf is a cut-out from atlas.py, turned, shortened as if tilted, and laid over the ones behind it.

  python3 -I tools/plants/sprays.py --atlas <atlas folder>
writes s_<name>_diff.png / _nor.jpg / _rough.jpg next to the leaf atlases and adds their outlines to pieces.json.
"""
import argparse
import json
import math
import random

import numpy as np
from PIL import Image, ImageFilter
from scipy.ndimage import uniform_filter

SIZE = 2048
# name: leaf pieces to draw from, layout and shape. 6 sprays per sheet, 3 x 2, stalk at the bottom of each cell.
SPRAYS = {
    "broad": dict(leaves=[("rbtpo", k) for k in (0, 1, 2, 3, 4, 5, 9)], kind="twig", leaf=0.34, twigs=5, per=9, tint=(1.45, 1.45, 1.25)),
    "broaddead": dict(leaves=[("rbtpo", k) for k in (6, 7, 8, 11, 12, 13, 15, 18)], kind="twig", leaf=0.31, twigs=5, per=5),
    "narrow": dict(leaves=[("rbtpo", k) for k in (1, 3, 9)], kind="twig", leaf=0.27, twigs=7, per=12, thin=0.72, tint=(1.5, 1.5, 1.2)),
    "kapok": dict(leaves=[("rbtpo", k) for k in (1, 3, 9)], kind="palm", leaf=0.20, hands=9, fingers=7, thin=0.72, tint=(1.55, 1.5, 1.2)),
    "cecropia": dict(leaves=[("rbtpo", k) for k in (0, 1, 2)], kind="hand", leaf=0.50, fingers=10, tint=(1.35, 1.35, 1.2)),
    "mangrove": dict(leaves=[("sklku", k) for k in (3, 5, 6, 10, 11, 12, 13, 14, 23, 24, 28, 29, 30, 4)], kind="whorl", leaf=0.21, twigs=8, per=8, tint=(1.45, 1.35, 1.0)),
    "laurel": dict(leaves=[("sklku", k) for k in (3, 6, 10, 12, 14, 18, 27, 30)], kind="twig", leaf=0.17, twigs=9, per=13, thin=0.8, tint=(1.6, 1.4, 1.0)),
    "fig": dict(leaves=[("sdsifidh2", k) for k in (0, 1, 2, 3)], kind="whorl", leaf=0.36, twigs=4, per=6, tint=(1.05, 1.0, 1.0)),
    "hibiscus": dict(leaves=[("wildaawp2", k) for k in range(4)], kind="twig", leaf=0.24, twigs=5, per=5, tint=(2.1, 2.1, 1.5)),
    "feather": dict(leaves=[("pjaj12", 0), ("pjaj12", 7), ("pjaj12", 13)], kind="twig", leaf=0.40, twigs=4, per=7, thin=0.85, tint=(0.95, 1.4, 0.6)),
    "bamboo": dict(leaves=[("sdxdccih2", 1), ("sdxdccih2", 2)], kind="twig", leaf=0.42, twigs=7, per=5, tint=(0.8, 1.05, 0.55)),
    "blossom": dict(leaves=[("pgfgz2", k) for k in range(16)], kind="twig", leaf=0.15, twigs=8, per=14, extra=("pjaj12", 7)),
}


class Sheets:
    def __init__(self, folder, db):
        self.folder, self.db, self.cache = folder, db, {}

    def cut(self, atlas, k):
        """One leaf upright, stalk at the bottom centre: RGBA, normal, roughness."""
        if (atlas, k) in self.cache:
            return self.cache[(atlas, k)]
        p = self.db[atlas]["pieces"][k]
        im = [Image.open(f"{self.folder}/{atlas}_{n}").convert(m) for n, m in (("diff.png", "RGBA"), ("nor.jpg", "RGB"), ("rough.jpg", "L"))]
        w = im[0].width
        joint = p.get("joint", 0)
        a, b, L = min(p["lo"]) - 0.004, max(p["hi"]) + 0.004, p["len"]
        half = max(-a, b)
        ww, hh = int(2 * half * w), int(L * w)
        base, ax, sd = np.array(p["base"]), np.array(p["axis"]), np.array(p["side"])
        # output pixel (x, y) -> atlas pixel
        o = base + ax * L - sd * half
        dx, dy = sd * (2 * half / ww), -ax * (L / hh)
        co = (dx[0] * w, dy[0] * w, o[0] * w, -dx[1] * w, -dy[1] * w, (1 - o[1]) * w)
        out = []
        for i, m in enumerate(im):
            c = m.transform((ww, hh), Image.AFFINE, co, Image.BICUBIC, fillcolor=(0, 0, 0, 0) if i == 0 else (128, 128, 255) if i == 1 else 128)
            out.append(c)
        # Neighbouring leaves that reach into the cut are masked off by the piece's own outline.
        t = (hh - 1 - np.arange(hh)) / hh * len(p["lo"])
        lo = np.interp(t, np.arange(len(p["lo"])) + 0.5, p["lo"]) - 0.003
        hi = np.interp(t, np.arange(len(p["hi"])) + 0.5, p["hi"]) + 0.003
        xs = (np.arange(ww) + 0.5) / ww * 2 * half - half
        keep = (xs[None] >= lo[:, None]) & (xs[None] <= hi[:, None])
        rgba = np.array(out[0])
        rgba[..., 3] = np.where(keep, rgba[..., 3], 0)
        # Normals into the leaf's own frame (x right, y up, DirectX green down).
        n = np.array(out[1], np.float32) / 127.5 - 1
        ny = -n[..., 1]
        th = math.atan2(-ax[0], ax[1])
        nx2, ny2 = n[..., 0] * math.cos(-th) - ny * math.sin(-th), n[..., 0] * math.sin(-th) + ny * math.cos(-th)
        self.cache[(atlas, k)] = (rgba, np.stack([nx2, ny2, np.abs(n[..., 2])], -1), np.array(out[2]), joint)
        return self.cache[(atlas, k)]


class Canvas:
    def __init__(self):
        self.rgb = np.zeros((SIZE, SIZE, 3), np.float32)
        self.a = np.zeros((SIZE, SIZE), np.float32)
        self.n = np.zeros((SIZE, SIZE, 3), np.float32)
        self.n[..., 2] = 1
        self.r = np.full((SIZE, SIZE), 128, np.float32)

    def shade(self, box, alpha):
        """Soft shadow the next leaf throws on the ones behind it."""
        x0, y0, x1, y1 = box
        s = np.array(Image.fromarray((alpha * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(9)), np.float32) / 255
        self.rgb[y0:y1, x0:x1] *= (1 - 0.42 * s)[..., None]

    def leaf(self, cut, x, y, ang, length, squash, thin, rnd, dim):
        """Lays a leaf with its stalk at (x, y), pointing ang radians clockwise from up."""
        rgba, nor, rough, joint = cut
        h0, w0 = rgba.shape[:2]
        L = length / (1 - joint)
        s = L * squash / h0
        sx = L / h0 * thin
        R = int(L * 1.25) + 4
        x0, y0 = int(x) - R, int(y) - R
        ca, sa = math.cos(ang), math.sin(ang)
        # canvas pixel -> leaf pixel: into the leaf's frame, then unscale. Leaf up = (sa, -ca) on the canvas.
        fx, fy = x - x0, y - y0
        co = (ca / sx, sa / sx, w0 / 2 - (ca * fx + sa * fy) / sx,
              -sa / s, ca / s, h0 * (1 - joint) - (-sa * fx + ca * fy) / s)
        warp = lambda im, fill: np.array(im.transform((2 * R, 2 * R), Image.AFFINE, co, Image.BICUBIC, fillcolor=fill), np.float32)
        c = warp(Image.fromarray(rgba), (0, 0, 0, 0))
        nn = warp(Image.fromarray(((nor * 0.5 + 0.5) * 255).clip(0, 255).astype(np.uint8)), (128, 128, 255)) / 127.5 - 1
        ro = warp(Image.fromarray(rough), 128)
        tilt = rnd.uniform(-0.35, 0.35)
        nx, ny = nn[..., 0] + tilt, nn[..., 1] + (1 - squash) * rnd.choice((-1, 1)) * 0.5
        nn = np.stack([nx * ca + ny * sa, -nx * sa + ny * ca, nn[..., 2]], -1)
        X0, Y0, X1, Y1 = max(0, x0), max(0, y0), min(SIZE, x0 + 2 * R), min(SIZE, y0 + 2 * R)
        cutb = (slice(Y0 - y0, Y1 - y0), slice(X0 - x0, X1 - x0))
        c, nn, ro = c[cutb], nn[cutb], ro[cutb]
        al = c[..., 3] / 255
        if not al.size:
            return
        self.shade((X0, Y0, X1, Y1), al)
        at = (slice(Y0, Y1), slice(X0, X1))
        k = al[..., None]
        self.rgb[at] = self.rgb[at] * (1 - k) + c[..., :3] * dim * k
        self.n[at] = self.n[at] * (1 - k) + nn * k
        self.r[at] = self.r[at] * (1 - al) + ro * al
        self.a[at] = np.maximum(self.a[at], al)

    def stick(self, pts, r0, r1, col=(96, 78, 52)):
        """A round twig along points."""
        for i in range(len(pts) - 1):
            (ax, ay), (bx, by) = pts[i], pts[i + 1]
            n = max(2, int(math.hypot(bx - ax, by - ay) / 1.5))
            for j in range(n):
                f = j / n
                t = (i + f) / (len(pts) - 1)
                r = r0 + (r1 - r0) * t
                cx, cy = ax + (bx - ax) * f, ay + (by - ay) * f
                X0, X1, Y0, Y1 = int(max(0, cx - r - 1)), int(min(SIZE, cx + r + 2)), int(max(0, cy - r - 1)), int(min(SIZE, cy + r + 2))
                yy, xx = np.mgrid[Y0:Y1, X0:X1]
                dx, dy = (xx - cx) / r, (yy - cy) / r
                inside = dx * dx + dy * dy < 1
                nz = np.sqrt(np.maximum(0, 1 - dx * dx - dy * dy))
                self.rgb[Y0:Y1, X0:X1][inside] = (np.array(col) * (0.55 + 0.5 * nz)[..., None])[inside]
                self.n[Y0:Y1, X0:X1][inside] = np.stack([dx, -dy, nz], -1)[inside]
                self.a[Y0:Y1, X0:X1][inside] = 1
                self.r[Y0:Y1, X0:X1][inside] = 190


def bent(rnd, x, y, ang, length, curve, n=8):
    pts = [(x, y)]
    for _ in range(n):
        ang += curve / n + rnd.uniform(-0.05, 0.05)
        x, y = x + math.sin(ang) * length / n, y - math.cos(ang) * length / n
        pts.append((x, y))
    return pts, ang


def spray(cv, sheets, s, rnd, x, y, H):
    """One spray in a cell H pixels tall; the stalk starts at (x, y)."""
    leaf = lambda: sheets.cut(*rnd.choice(s["leaves"]))
    thin, L = s.get("thin", 1.0), s["leaf"] * H
    todo = []  # (depth, function)
    put = lambda px, py, a, ln, lo=0.55: todo.append((rnd.random(), leaf(), px, py, a, ln * rnd.uniform(0.75, 1.1), rnd.uniform(lo, 1.0)))
    if s["kind"] == "hand":
        cx, cy = x, y - H * 0.42
        cv.stick([(x, y), (x + rnd.uniform(-8, 8), y - H * 0.2), (cx, cy)], 6, 5, (120, 104, 60))
        n = s["fingers"] + rnd.randrange(-1, 2)
        for i in range(n):
            a = (i + 0.5) / n * 2 * math.pi + rnd.uniform(-0.12, 0.12)
            put(cx, cy, a + math.pi, L * (0.74 + 0.22 * math.cos(a + math.pi)), 0.8)
    else:
        main, _ = bent(rnd, x, y, rnd.uniform(-0.1, 0.1), H * 0.62, rnd.uniform(-0.3, 0.3))
        cv.stick(main, 5.5, 3)
        m = s.get("twigs", s.get("hands", 6))
        for j in range(m):
            f = 0.12 + 0.88 * j / (m - 1)
            q = main[min(len(main) - 1, int(f * (len(main) - 1)))]
            side = (-1 if j % 2 else 1) if j < m - 1 else 0
            a0 = side * rnd.uniform(0.6, 1.1) * (1.15 - 0.5 * f)
            ln = H * (0.30 if side else 0.2) * (1.1 - 0.35 * f) * rnd.uniform(0.8, 1.15)
            tw, end = bent(rnd, *q, a0, ln, -side * 0.35)
            cv.stick(tw, 3.2, 1.8)
            if s["kind"] == "palm":
                for px, py, a in [(*tw[-1], end)] + ([(*tw[4], a0 + side * 0.9)] if side else []):
                    n = s["fingers"]
                    for i in range(n):
                        b = (i / (n - 1) - 0.5) * 3.7
                        put(px, py, a + b, L * (1 - 0.18 * abs(b) / 1.85), 0.7)
            else:
                per = s["per"]
                for i in range(per):
                    g = (i + 1) / per if s["kind"] == "twig" else 0.7 + 0.3 * i / per
                    px, py = tw[min(len(tw) - 1, int(g * (len(tw) - 1)))]
                    spread = (1 if i % 2 else -1) * rnd.uniform(0.5, 1.25) if s["kind"] == "twig" else (i / (per - 1) - 0.5) * 3.6
                    if i == per - 1:
                        spread = rnd.uniform(-0.2, 0.2)
                    put(px, py, a0 + (end - a0) * g + spread, L)
        if "extra" in s:
            for _ in range(9):
                q = main[rnd.randrange(1, 7)]
                todo.append((-1, sheets.cut(*s["extra"]), *q, rnd.uniform(-1.5, 1.5), H * 0.4, 0.8))
    todo.sort(key=lambda t: t[0])
    for i, (_, c, px, py, a, ln, sq) in enumerate(todo):
        cv.leaf(c, px, py, a, ln, sq, thin, rnd, 0.72 + 0.33 * i / len(todo))


def outline(alpha, x0, x1, y0, y1, foot, foot_y, n=24):
    """atlas.py's piece format for one cell, straight up from its stalk."""
    cell = alpha[y0:y1, x0:x1] > 0.3
    ys = np.where(cell.any(1))[0]
    top, bottom = ys.min(), ys.max() + 1
    L = bottom - top
    lo, hi = [], []
    for i in range(n):
        a, b = bottom - int((i + 1) * L / n), bottom - int(i * L / n)
        xs = np.where(cell[a:b].any(0))[0]
        lo.append(float((xs.min() + x0 - foot) / SIZE) if len(xs) else 0.0)
        hi.append(float((xs.max() + 1 + x0 - foot) / SIZE) if len(xs) else 0.0)
    return {"base": [foot / SIZE, 1 - (y0 + bottom) / SIZE], "axis": [0.0, 1.0], "side": [1.0, 0.0], "len": L / SIZE,
            "lo": lo, "hi": hi, "area": float(cell.mean()), "joint": max(0.0, (y0 + bottom - foot_y) / L)}


def bake(folder, db, name):
    s = SPRAYS[name]
    sheets, cv, rnd = Sheets(folder, db), Canvas(), random.Random(name)
    W, H = SIZE // 3, SIZE // 2
    pieces = []
    for i in range(6):
        cx, cy = i % 3 * W + W // 2, (i // 3 + 1) * H
        keep = [a.copy() for a in (cv.rgb, cv.a, cv.n, cv.r)]
        foot = cy - (3 if s["kind"] == "hand" else int(H * 0.07))
        spray(cv, sheets, s, rnd, cx, foot, H * (0.9 if s["kind"] == "hand" else 0.76))
        # Anything over the cell's edge is trimmed, so a neighbour never shows up on another card.
        m = np.ones((SIZE, SIZE), bool)
        m[i // 3 * H + 3:(i // 3 + 1) * H, i % 3 * W + 3:(i % 3 + 1) * W - 3] = False
        for now, old in zip((cv.rgb, cv.a, cv.n, cv.r), keep):
            now[m] = old[m]
        pieces.append(outline(cv.a, i % 3 * W, (i % 3 + 1) * W, i // 3 * H, (i // 3 + 1) * H, cx, foot))
    # Leaf colour bleeds out past the edges so nothing goes black in the distance.
    rgb, w = cv.rgb * cv.a[..., None], cv.a.copy()
    fill, fw = rgb.copy(), w.copy()
    for r in (4, 12, 40, 120):
        k = uniform_filter(w, 2 * r + 1)
        c = np.stack([uniform_filter(rgb[..., j], 2 * r + 1) for j in range(3)], -1)
        need = (fw < 0.02) & (k > 1e-4)
        fill[need] = c[need] / k[need][:, None]
        fw[need] = 1
    cv.rgb, fill = cv.rgb * s.get("tint", (1, 1, 1)), fill * s.get("tint", (1, 1, 1))
    col = np.where(cv.a[..., None] > 0.02, cv.rgb, fill).clip(0, 255)
    Image.fromarray(np.dstack([col, cv.a * 255]).astype(np.uint8)).save(f"{folder}/s_{name}_diff.png", compress_level=3)
    n = cv.n / np.maximum(np.linalg.norm(cv.n, axis=2, keepdims=True), 1e-4)
    n[..., 1] *= -1
    Image.fromarray(((n * 0.5 + 0.5) * 255).astype(np.uint8)).save(f"{folder}/s_{name}_nor.jpg", quality=92)
    Image.fromarray(cv.r.clip(0, 255).astype(np.uint8)).save(f"{folder}/s_{name}_rough.jpg", quality=90)
    return {"folder": "made from " + ", ".join(sorted({a for a, _ in s["leaves"]})), "gain": 1, "cut": 0.33, "pieces": pieces}


if __name__ == "__main__":
    from concurrent.futures import ProcessPoolExecutor
    ap = argparse.ArgumentParser()
    ap.add_argument("--atlas", required=True)
    ap.add_argument("--only", nargs="*")
    o = ap.parse_args()
    data = json.load(open(f"{o.atlas}/pieces.json"))
    names = o.only or list(SPRAYS)
    with ProcessPoolExecutor(4) as ex:
        for nm, res in zip(names, ex.map(bake, [o.atlas] * len(names), [data] * len(names), names)):
            data["s_" + nm] = res
    json.dump(data, open(f"{o.atlas}/pieces.json", "w"))
    print("sprays:", len(names))
