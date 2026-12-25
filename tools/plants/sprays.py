"""
Twig sprays for trees: whole leafy twigs laid out from scanned leaves, so a crown is thousands of leaves for a few triangles.
Pure image work: every leaf is a cut-out from atlas.py, turned, shortened as if tilted, and laid over the ones behind it.

  python3 -I tools/plants/sprays.py --atlas <atlas folder>
writes s_<name>_diff.png / _nor.jpg / _rough.jpg next to the leaf atlases and adds their outlines to pieces.json.
"""
import argparse
import json
import math
import os
import random

import numpy as np
from PIL import Image, ImageFilter
from scipy.ndimage import uniform_filter

SIZE = 4096
TOP = 0.86  # the sprays' share of the sheet; the strip under them holds single leaves (or leaf hands) for the twigs one can walk up to
SINGLES = 8
HEART = [("uchmfdyia", k) for k in (3, 6, 25, 27, 32, 35, 42, 51, 53, 54)]
BROAD = [("rbtpo", k) for k in (0, 1, 2, 3, 4, 5, 9)]
SLIM = [("rbrka", k) for k in (0, 1, 2, 3, 4)] + [("ud5fffgja", k) for k in (9, 22, 25)] + [("shdmr", k) for k in (5, 6, 7, 10)]
GLOSSY = [("rbtnz", k) for k in (0, 1, 2, 3, 4, 5, 7, 8)]
WAXY = [("sklku", k) for k in (3, 6, 10, 11, 23, 24, 28, 30)]
# leaves: the scanned pieces drawn from. span: metres from a spray's stalk to its top. leaf: a leaf's length in metres, as in nature.
# colour: the average the sheet is brought to, so leaves off different scans belong to one tree. 6 sprays, 3 x 2, stalk at the bottom.
SPRAYS = {
    "broad": dict(leaves=BROAD, kind="twig", span=1.25, leaf=0.17, twigs=9, per=11, colour=(74, 98, 40)),
    "broaddead": dict(leaves=[("rbtpo", k) for k in (6, 7, 8, 11, 12, 13, 15, 18)], kind="twig", span=1.25, leaf=0.16, twigs=8, per=6),
    "narrow": dict(leaves=SLIM, kind="twig", span=1.15, leaf=0.14, twigs=10, per=13, thin=0.8, colour=(68, 94, 36)),
    "kapok": dict(leaves=[("rbtpo", k) for k in (1, 3, 9)], kind="palm", span=1.25, leaf=0.13, hands=16, fingers=7, thin=0.62, colour=(82, 104, 42)),
    "cecropia": dict(leaves=[("rbtpo", k) for k in (0, 1, 2)], kind="hand", span=1.0, leaf=0.50, fingers=10, colour=(72, 95, 42)),
    "mangrove": dict(leaves=WAXY, kind="whorl", span=0.95, leaf=0.12, twigs=11, per=9, colour=(74, 98, 38)),
    "laurel": dict(leaves=GLOSSY, kind="twig", span=0.95, leaf=0.11, twigs=11, per=14, thin=0.85, colour=(58, 84, 34)),
    "hibiscus": dict(leaves=HEART, kind="twig", span=1.0, leaf=0.15, twigs=8, per=8, stalk=0.3, colour=(78, 104, 42)),
    "feather": dict(leaves=[("pjaj12", 0), ("pjaj12", 7), ("pjaj12", 13)], kind="twig", span=1.2, leaf=0.30, twigs=6, per=8, thin=0.8, colour=(80, 108, 42)),
}
# Made from scans this repository's machines no longer hold; their finished sheets stay in use.
KEPT = {"fig": (64, 86, 30), "bamboo": None, "blossom": None}  # older sheets, and the colour one of them is brought to


class Sheets:
    def __init__(self, folder, db, colour=None):
        self.folder, self.db, self.colour, self.cache = folder, db, colour, {}

    def matched(self, rgba):
        """The leaf's average brought to the species' colour. Scans have almost no blue, so that channel follows the green."""
        c = rgba[..., :3].astype(np.float32)
        mean = c[rgba[..., 3] > 128].mean(0)
        r, g, b = self.colour
        out = np.stack([c[..., 0] * r / mean[0], c[..., 1] * g / mean[1], c[..., 1] * b / mean[1] * 0.75 + c[..., 2] * 0.25 * b / max(mean[2], 8)], -1)
        return np.dstack([out.clip(0, 255).astype(np.uint8), rgba[..., 3]])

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
        if self.colour:
            rgba = self.matched(rgba)
        # Normals into the leaf's own frame (x right, y up, DirectX green down).
        n = np.array(out[1], np.float32) / 127.5 - 1
        ny = -n[..., 1]
        th = math.atan2(-ax[0], ax[1])
        nx2, ny2 = n[..., 0] * math.cos(-th) - ny * math.sin(-th), n[..., 0] * math.sin(-th) + ny * math.cos(-th)
        self.cache[(atlas, k)] = (rgba, np.stack([nx2, ny2, np.abs(n[..., 2])], -1), np.array(out[2]), joint)
        return self.cache[(atlas, k)]


class Canvas:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.rgb = np.zeros((h, w, 3), np.float32)
        self.a = np.zeros((h, w), np.float32)
        self.n = np.zeros((h, w, 3), np.float32)
        self.n[..., 2] = 1
        self.r = np.full((h, w), 128, np.float32)

    def shade(self, box, alpha):
        """Soft shadow the next leaf throws on the ones behind it."""
        x0, y0, x1, y1 = box
        s = np.array(Image.fromarray((alpha * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(SIZE / 230)), np.float32) / 255
        self.rgb[y0:y1, x0:x1] *= (1 - 0.36 * s)[..., None]

    def leaf(self, cut, x, y, ang, length, squash, thin, rnd, dim, tone=(1, 1, 1)):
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
        X0, Y0, X1, Y1 = max(0, x0), max(0, y0), min(self.w, x0 + 2 * R), min(self.h, y0 + 2 * R)
        if X1 <= X0 or Y1 <= Y0:
            return
        cutb = (slice(Y0 - y0, Y1 - y0), slice(X0 - x0, X1 - x0))
        c, nn, ro = c[cutb], nn[cutb], ro[cutb]
        al = c[..., 3] / 255
        self.shade((X0, Y0, X1, Y1), al)
        at = (slice(Y0, Y1), slice(X0, X1))
        k = al[..., None]
        self.rgb[at] = self.rgb[at] * (1 - k) + c[..., :3] * dim * np.array(tone, np.float32) * k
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
                X0, X1, Y0, Y1 = int(max(0, cx - r - 1)), int(min(self.w, cx + r + 2)), int(max(0, cy - r - 1)), int(min(self.h, cy + r + 2))
                if X1 <= X0 or Y1 <= Y0:
                    continue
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


def tone(rnd, young, sick=True):
    """No two leaves the same green: light new ones at the tips, a few yellowing, one in forty brown."""
    k = rnd.random() if sick else rnd.uniform(0.05, 1)
    c = (1.55, 1.2, 0.8) if k < 0.03 else (1.45, 0.85, 0.7) if k < 0.05 else (1.28, 1.24, 1.05) if young and k < 0.6 else (1, 1, 1)
    v, w = rnd.uniform(0.80, 1.16), rnd.uniform(-0.07, 0.07)
    return c[0] * v * (1 + w), c[1] * v, c[2] * v * (1 - w)


def spray(cv, sheets, s, rnd, x, y, H):
    """One spray in a cell H pixels tall; the stalk starts at (x, y)."""
    leaf = lambda: sheets.cut(*rnd.choice(s["leaves"]))
    px_m = H / s["span"]
    thin, L, k = s.get("thin", 1.0), s["leaf"] * px_m, H / 1340
    todo = []  # (depth, cut, x, y, angle, length, squash, tone)

    def put(px, py, a, ln, lo=0.55, young=False):
        st = s.get("stalk", 0.1) * ln * rnd.uniform(0.7, 1.3)
        qx, qy = px + math.sin(a) * st, py - math.cos(a) * st
        back = min(st, 0.07 * ln)  # the scanned stalk's own bend hides in the drawn one
        cv.stick([(px, py), (qx, qy)], 1.5 * k, 1.2 * k, (104, 112, 56))
        todo.append((rnd.random(), leaf(), qx - math.sin(a) * back, qy + math.cos(a) * back, a + rnd.uniform(-0.12, 0.12), ln * rnd.uniform(0.62, 1.12) * (0.8 if young else 1), rnd.uniform(lo, 1.0), tone(rnd, young)))
    if s["kind"] == "hand":
        cx, cy = x, y - H * 0.42
        cv.stick([(x, y), (x + rnd.uniform(-8, 8), y - H * 0.2), (cx, cy)], 9 * k, 7 * k, (120, 104, 60))
        n = s["fingers"] + rnd.randrange(-1, 2)
        for i in range(n):
            a = (i + 0.5) / n * 2 * math.pi + rnd.uniform(-0.12, 0.12)
            put(cx, cy, a + math.pi, L * (0.74 + 0.22 * math.cos(a + math.pi)), 0.8)
    else:
        main, _ = bent(rnd, x, y, rnd.uniform(-0.1, 0.1), H * 0.80, rnd.uniform(-0.35, 0.35), 16)
        cv.stick(main, 7 * k, 2.5 * k)
        m = s.get("twigs", s.get("hands", 6))
        for j in range(m):
            f = 0.10 + 0.90 * j / (m - 1)
            q = main[min(len(main) - 1, int(f * (len(main) - 1)))]
            side = (-1 if j % 2 else 1) if j < m - 1 else 0
            a0 = side * rnd.uniform(0.6, 1.15) * (1.2 - 0.5 * f)
            ln = H * (0.36 if side else 0.12) * (1.1 - 0.55 * f) * rnd.uniform(0.7, 1.15)
            tw, end = bent(rnd, *q, a0, ln, -side * 0.45)
            cv.stick(tw, 3.6 * k, 1.6 * k)
            if s["kind"] == "palm":
                for px, py, a in [(*tw[-1], end)] + ([(*tw[4], a0 + side * 0.9)] if side else []):
                    n = s["fingers"]
                    for i in range(n):
                        b = (i / (n - 1) - 0.5) * 3.7
                        put(px, py, a + b, L * (1 - 0.18 * abs(b) / 1.85), 0.7)
            else:
                per = s["per"]
                for i in range(per):
                    g = (i + 1) / per if s["kind"] == "twig" else rnd.choice((0.5, 1.0)) if i else 1.0
                    px, py = tw[min(len(tw) - 1, int(g * (len(tw) - 1)))]
                    spread = (1 if i % 2 else -1) * rnd.uniform(0.5, 1.25) if s["kind"] == "twig" else (i / (per - 1) - 0.5) * 3.8
                    if i == per - 1 and s["kind"] == "twig":
                        spread = rnd.uniform(-0.2, 0.2)
                    put(px, py, a0 + (end - a0) * g + spread, L, young=g > 0.85 and f > 0.45)
    todo.sort(key=lambda t: t[0])
    for i, (_, c, px, py, a, ln, sq, tn) in enumerate(todo):
        cv.leaf(c, px, py, a, ln, sq, thin, rnd, 0.66 + 0.40 * i / len(todo), tn)


def single(cv, sheets, s, rnd, x, y, H):
    """One leaf, or for hand-shaped leaves one hand, that fills its little cell."""
    if s["kind"] == "palm":
        n = s["fingers"]
        for i in sorted(range(n), key=lambda _: rnd.random()):
            b = (i / (n - 1) - 0.5) * 3.9
            cv.leaf(sheets.cut(*rnd.choice(s["leaves"])), x, y - H * 0.36, b, H * 0.60 * (1 - 0.2 * abs(b) / 1.95), 1.0, s.get("thin", 1), rnd, 1.0, tone(rnd, False, False))
        cv.stick([(x, y), (x, y - H * 0.36)], 4, 3, (112, 112, 60))
        return
    c = sheets.cut(*rnd.choice(s["leaves"]))
    ln = min(H * 0.97, 0.94 * (SIZE / SINGLES) / s.get("thin", 1) * c[0].shape[0] / c[0].shape[1])
    cv.leaf(c, x, y - 2, 0, ln, 1.0, s.get("thin", 1), rnd, 1.0, tone(rnd, rnd.random() < 0.25, False))


def outline(alpha, x0, x1, y0, y1, foot, foot_y, n=24):
    """atlas.py's piece format for one cell, straight up from its stalk."""
    SIZE = alpha.shape[0]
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
    sheets, cv, rnd = Sheets(folder, db, s.get("colour")), Canvas(SIZE, SIZE), random.Random(name)
    W, H, low = SIZE // 3, int(SIZE * TOP) // 2, SIZE // SINGLES
    cells = [(i % 3 * W, i // 3 * H, W, H, spray) for i in range(6)] + [(i * low, 2 * H, low, SIZE - 2 * H, single) for i in range(SINGLES)]
    pieces = []
    for x0, y0, w, h, draw in cells:
        # Every spray on its own little canvas with a clear edge, so a neighbour never shows up on another card.
        g = 5
        c = Canvas(w - 2 * g, h - g)
        lift = 4 if draw is single or s["kind"] == "hand" else int(h * 0.07)
        cx, foot = x0 + w // 2, y0 + h - lift
        draw(c, sheets, s, rnd, cx - x0 - g, foot - y0 - g, h * (0.95 if draw is single else 0.9 if s["kind"] == "hand" else 0.76))
        at = (slice(y0 + g, y0 + h), slice(x0 + g, x0 + w - g))
        cv.rgb[at], cv.a[at], cv.n[at], cv.r[at] = c.rgb, c.a, c.n, c.r
        pieces.append(outline(cv.a, x0, x0 + w, y0, y0 + h, cx, foot))
    # Leaf colour bleeds out past the edges so nothing goes black in the distance.
    q = SIZE // 4
    a4 = cv.a.reshape(q, 4, q, 4).mean((1, 3))
    rgb = (cv.rgb * cv.a[..., None]).reshape(q, 4, q, 4, 3).mean((1, 3))
    fill, done = rgb / np.maximum(a4, 1e-4)[..., None], a4 > 0.02
    for r in (2, 6, 20, 60):
        k = uniform_filter(a4, 2 * r + 1)
        c = np.stack([uniform_filter(rgb[..., j], 2 * r + 1) for j in range(3)], -1)
        need = ~done & (k > 1e-4)
        fill[need] = c[need] / k[need][:, None]
        done |= need
    fill = fill.repeat(4, 0).repeat(4, 1)
    col = np.where(cv.a[..., None] > 0.02, cv.rgb, fill).clip(0, 255)
    Image.fromarray(np.dstack([col, cv.a * 255]).astype(np.uint8)).save(f"{folder}/s_{name}_diff.png", compress_level=3)
    n = cv.n / np.maximum(np.linalg.norm(cv.n, axis=2, keepdims=True), 1e-4)
    n[..., 1] *= -1
    Image.fromarray(((n * 0.5 + 0.5) * 255).astype(np.uint8)).save(f"{folder}/s_{name}_nor.jpg", quality=92)
    Image.fromarray(cv.r.clip(0, 255).astype(np.uint8)).save(f"{folder}/s_{name}_rough.jpg", quality=90)
    return {"folder": "made from " + ", ".join(sorted({a for a, _ in s["leaves"]})), "gain": 1, "cut": 0.33, "pieces": pieces}


def kept(folder, name, colour):
    """A finished 2048 sheet of six whose leaf scans are gone: only its outlines are measured again."""
    path = f"{folder}/s_{name}_diff.png"
    im = np.array(Image.open(path).convert("RGBA"))
    if colour:
        im = Sheets(folder, {}, colour).matched(im)
        os.remove(path)  # may be a hard link into another library
        Image.fromarray(im).save(path, compress_level=1)
    a = im[..., 3].astype(np.float32) / 255
    S = a.shape[0]
    W, H = S // 3, S // 2
    cells = [(i % 3 * W, i // 3 * H) for i in range(6)]
    return {"folder": "finished", "gain": 1, "cut": 0.33, "pieces": [outline(a, x, x + W, y, y + H, x + W // 2, y + H - int(H * 0.07)) for x, y in cells]}


if __name__ == "__main__":
    from concurrent.futures import ProcessPoolExecutor
    ap = argparse.ArgumentParser()
    ap.add_argument("--atlas", required=True)
    ap.add_argument("--only", nargs="*")
    o = ap.parse_args()
    data = json.load(open(f"{o.atlas}/pieces.json"))
    names = o.only or list(SPRAYS)
    with ProcessPoolExecutor(3) as ex:
        for nm, res in zip(names, ex.map(bake, [o.atlas] * len(names), [data] * len(names), names)):
            data["s_" + nm] = res
    for nm, colour in KEPT.items():
        data["s_" + nm] = kept(o.atlas, nm, colour)
    json.dump(data, open(f"{o.atlas}/pieces.json", "w"))
    print("sprays:", len(names))
