"""Everyday clothes made by rules (docs/design/casual-clothes.md): their two pictures, colour and bumps. numpy, scipy and OpenCV, no Blender.

    python3 tools/clothes/paint.py [names...] [--out assets/raw/clothes] [--scans <folder>] [--jobs 2]

Each garment is laid on its sheet at real size (shape.py says which spot of the sheet is which spot of the garment), covered with
a photographed fabric at that fabric's own size (Poly Haven and ambientCG, CC0, fetched once), then sewn: hems with their
rows of stitches, seams that pucker, waistbands, pockets, belt loops, buttons. New clothes are clean; what makes them real is the
cloth, the sewing and soft creases. Wear, dirt and tears come from the game.

The clothes of PunkTop, PunkSkirt and PunkVest keep their own colours: their items have no stuff, so the game doesn't dye them.
The game dyes every other garment by the picture's light and dark (M_MH_Garment), so a pattern has to be told apart by brightness.
"""
import argparse
import os
import sys
import urllib.request
import zipfile

import cv2
import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cuts  # noqa: E402
import shape  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
SIZE, WORK = 2048, 3072
MM = .001

# name: (where from, one tile in metres, how strong its bumps are, turned a quarter)
SCANS = {
    "denim": ("ph:denim_fabric_04", .27), "twill": ("ph:denim_fabric_05", .27), "jersey": ("ph:cotton_jersey", .264), "satin": ("ph:crepe_satin", .265),
    "crepe": ("ph:crepe_georgette", .263), "waffle": ("ph:waffle_pique_cotton", .279), "linen": ("acg:Fabric036", .25), "sport": ("ph:knitted_fleece", .26),
}
# scan, dye (sRGB 0..255), weave: how much the scan's own light and dark shows, bumps (m from its lowest to its highest thread), creases (m), roughness
CLOTH = {
    "denim": ("denim", (92, 116, 146), 1.0, .00045, .0011),
    "twill": ("twill", (176, 160, 134), 1.2, .00035, .0011),
    "jersey": ("jersey", (186, 184, 178), 1.3, .00022, .0010),
    "satin": ("satin", (176, 150, 152), .8, .00010, .0013),
    "sport": ("sport", (96, 104, 118), .8, .00016, .0004),
    "crepe": ("crepe", (120, 146, 132), 1.0, .00020, .0011),
    "print": ("linen", (150, 160, 178), .7, .00022, .0012),
    "rib": ("jersey", (162, 146, 128), 1.0, .00018, .0005),
    "tour": ("jersey", (38, 37, 39), 1.3, .00022, .0012),
    "tartan": ("twill", (150, 24, 26), 1.0, .00035, .0008),
    "battle": ("denim", (66, 72, 86), 1.1, .00045, .0012),
    "waffle": ("waffle", (196, 188, 172), 1.1, .00060, .0008),
}


def fetch(scans, name):
    """A scan's colour and height, 1024 px square, read once from its site."""
    src = SCANS[name][0]
    kind, what = src.split(":")
    os.makedirs(scans, exist_ok=True)
    got = {}
    for key, ph, acg in (("color", "diff", "Color"), ("height", "disp", "Displacement")):
        path = os.path.join(scans, "%s_%s.jpg" % (what, key))
        if not os.path.exists(path):
            if kind == "ph":
                url = "https://dl.polyhaven.org/file/ph-assets/Textures/jpg/1k/%s/%s_%s_1k.jpg" % (what, what, ph)
                with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})) as r, open(path, "wb") as f:
                    f.write(r.read())
            else:
                pack = os.path.join(scans, what + ".zip")
                if not os.path.exists(pack):
                    url = "https://ambientcg.com/get?file=%s_1K-JPG.zip" % what
                    with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})) as r, open(pack, "wb") as f:
                        f.write(r.read())
                with zipfile.ZipFile(pack) as z, open(path, "wb") as f:
                    f.write(z.read("%s_1K-JPG_%s.jpg" % (what, acg)))
        got[key] = cv2.resize(cv2.imread(path, cv2.IMREAD_GRAYSCALE), (1024, 1024), interpolation=cv2.INTER_AREA).astype(np.float32) / 255
    return got["color"], got["height"]


def noise(shape_, cell, seed, stretch=(1, 1)):
    """Soft noise, about -1..1; cell: its size in pixels, stretch: longer along x or y."""
    r = np.random.default_rng(seed)
    h, w = shape_
    n = r.standard_normal((max(int(h / cell / stretch[1]), 2) + 3, max(int(w / cell / stretch[0]), 2) + 3)).astype(np.float32)
    return cv2.resize(n, (w, h), interpolation=cv2.INTER_CUBIC) * .8


def blur(a, px):
    """A wide blur, done small."""
    k = max(int(px / 3), 1)
    if k == 1:
        return cv2.GaussianBlur(a, (0, 0), px)
    small = cv2.resize(a, None, fx=1 / k, fy=1 / k, interpolation=cv2.INTER_AREA)
    return cv2.resize(cv2.GaussianBlur(small, (0, 0), px / k), (a.shape[1], a.shape[0]), interpolation=cv2.INTER_LINEAR)


class Sheet:
    """The garment laid flat. Rows run up (v), like the picture's coordinates; the picture is turned over when it is written."""

    def __init__(self, name, scans):
        self.name, self.cut = name, cuts.CUTS[name]
        self.sex = self.cut["sex"]
        _, X, J = shape.plain(self.sex)
        self.J = J
        tri = plain_skin(self.sex)
        g = shape.build(tri[0], tri[1], J, tri[2], tri[3], name, notes=True)
        self.side = float(g["side"])
        self.px = WORK / self.side                    # pixels a metre
        self.seed = sum(map(ord, name))
        self.boxes = []                               # (part, piece, u at the box's left, v at its foot, corner in px)
        f = {k: np.zeros((WORK, WORK), np.float32) for k in ("edge", "x", "y", "z", "u", "v", "along", "fall")}
        self.part, self.piece = np.full((WORK, WORK), -1, np.int8), np.zeros((WORK, WORK), np.int8)
        tc = g["uv"] * WORK
        for i, (part, start) in enumerate(g["parts"]):
            n, spec = len(part["p"]), self.cut["parts"][i]
            at = tc[start:start + n]
            zero = np.zeros(n)
            if spec["kind"] == "cut":
                q, ids = shape.unrolled(part, J, spec), part["piece"]
                val = dict(edge=part["in"], x=part["Y"][:, 0], y=part["Y"][:, 1], z=part["Y"][:, 2], u=q[:, 0], v=q[:, 1], along=np.where(part["arm"] > .5, part["along"], -1), fall=zero)
            elif spec["kind"] == "skirt":
                q, ids = np.stack([part["turn"] / (2 * np.pi) * part["width"], spec["top"] - part["down"]], 1), np.zeros(n, int)
                val = dict(edge=np.minimum(part["down"], part["long"] - part["down"]), x=np.sin(part["turn"]), y=-np.cos(part["turn"]), z=q[:, 1], u=q[:, 0], v=q[:, 1], along=zero, fall=part["fall"])
            else:
                q, ids = np.stack([part["u"] * part["wide"] * 1.3, part["v"]], 1), np.zeros(n, int)
                val = dict(edge=part["wide"] * np.minimum(part["u"], 1 - part["u"]), x=zero, y=zero, z=zero, u=q[:, 0], v=q[:, 1], along=zero, fall=zero)
            for k in np.unique(ids):
                j = np.nonzero(ids == k)[0]
                off = at[j] / self.px - q[j]
                self.boxes.append((i, int(k), np.median(off, 0), q[j].min(0), q[j].max(0)))
            stack = np.stack([val[k] for k in f], 1).astype(np.float32)
            for t in part["f"]:
                self.fill(at[t], stack[t], f, i, int(ids[t[0]]))
        self.f = f
        inside = self.part >= 0
        # Outside the pieces: the nearest spot's own values, so no edge shows when the picture is seen small.
        self.inside = inside
        near = ndimage.distance_transform_edt(~inside, return_distances=False, return_indices=True)
        for k in f:
            f[k] = f[k][near[0], near[1]]
        self.part, self.piece = self.part[near[0], near[1]], self.piece[near[0], near[1]]
        rim = inside & ~cv2.erode(inside.astype(np.uint8), np.ones((3, 3), np.uint8)).astype(bool)
        # (where a sleeve is set in is drawn as one line round the arm, see top_edges: the skin's triangles end raggedly there)
        sewn = rim & (f["edge"] > .006) & (np.abs(f["along"] - .035) > .004)
        # How far each spot is from the cloth's edge, measured on the body and not on the sheet, so bands and hems run evenly beside it.
        place = np.stack([f["x"], f["y"], f["z"]], 2)
        for i, spec in enumerate(self.cut["parts"]):
            edge = rim & (f["edge"] <= .006) & (self.part == i)
            if spec["kind"] == "cut" and edge.any():
                small = place[2::4, 2::4]
                far = cKDTree(place[edge][::3]).query(small.reshape(-1, 3), distance_upper_bound=.08)[0].reshape(small.shape[:2])
                far = cv2.resize(np.minimum(far, .08).astype(np.float32), (WORK, WORK), interpolation=cv2.INTER_LINEAR)
                f["edge"] = np.where(self.part == i, far, f["edge"]).astype(np.float32)
        self.seam = (cv2.distanceTransform((~sewn).astype(np.uint8), cv2.DIST_L2, 5) / self.px) if sewn.any() else np.full_like(f["u"], 9)
        self.H = np.zeros((WORK, WORK), np.float32)   # metres
        self.tone = np.ones((WORK, WORK), np.float32)
        self.scans = scans
        cloth = CLOTH[self.cut["cloth"]]
        self.dye = np.array(cloth[1], np.float32) / 255
        self.metal = np.zeros((WORK, WORK), np.float32)

    @staticmethod
    def fill(p, val, f, part, piece):
        lo = np.maximum(np.floor(p.min(0)).astype(int), 0)
        hi = np.minimum(np.ceil(p.max(0)).astype(int) + 1, WORK)
        if (hi <= lo).any():
            return
        (x0, y0), (x1, y1), (x2, y2) = p
        d = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(d) < 1e-9:
            return
        xs, ys = np.meshgrid(np.arange(lo[0], hi[0]) + .5, np.arange(lo[1], hi[1]) + .5)
        a = ((y1 - y2) * (xs - x2) + (x2 - x1) * (ys - y2)) / d
        b = ((y2 - y0) * (xs - x2) + (x0 - x2) * (ys - y2)) / d
        c = 1 - a - b
        on = (a >= -.02) & (b >= -.02) & (c >= -.02)
        if not on.any():
            return
        w = np.stack([a[on], b[on], c[on]], 1) @ val
        s = slice(lo[1], hi[1]), slice(lo[0], hi[0])
        for i, k in enumerate(f):
            f[k][s][on] = w[:, i]
        Sheet.now.part[s][on] = part
        Sheet.now.piece[s][on] = piece

    # ---- where things go: metres on a piece, u across and v up ----
    def at(self, part, piece, pts):
        for i, k, off, _, _ in self.boxes:
            if (i, k) == (part, piece):
                return (np.asarray(pts, float) + off) * self.px
        raise KeyError((part, piece))

    def on(self, part, pieces=None):
        m = self.part == part
        return m if pieces is None else m & np.isin(self.piece, pieces)

    def rows(self, seed=0):
        r = np.random.default_rng(self.seed + seed)
        return r

    # ---- sewing ----
    def stitches(self, line, long_=2.6 * MM, gap=1.0 * MM, thick=.75 * MM, tone=1.16, high=.32 * MM):
        """A row of stitches along a line (pixels)."""
        line = np.asarray(line, float)
        d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))]
        if d[-1] < 3:
            return
        n = int(d[-1] / self.px / (long_ + gap))
        if n < 1:
            return
        a = np.arange(n) * (long_ + gap) * self.px
        p = np.stack([np.interp(a, d, line[:, k]) for k in (0, 1)], 1)
        q = np.stack([np.interp(a + long_ * self.px, d, line[:, k]) for k in (0, 1)], 1)
        lo = np.maximum(np.floor(np.minimum(p, q).min(0)).astype(int) - 12, 0)
        hi = np.minimum(np.ceil(np.maximum(p, q).max(0)).astype(int) + 12, WORK)
        if (hi - lo < 2).any():
            return
        m = np.zeros((hi[1] - lo[1], hi[0] - lo[0]), np.uint8)
        w = max(int(round(thick * self.px)), 1)
        for s, e in zip(p, q):
            cv2.line(m, tuple(int(v) for v in (s - lo) * 16), tuple(int(v) for v in (e - lo) * 16), 255, w, cv2.LINE_AA, 4)
        m = m.astype(np.float32) / 255
        s = slice(lo[1], hi[1]), slice(lo[0], hi[0])
        pull = cv2.GaussianBlur(m, (0, 0), max(1.3 * MM * self.px, 1))
        m = m * np.float32(min(1.0, thick * self.px))
        self.H[s] += m * high - pull * high * 1.1
        self.tone[s] *= (1 - .14 * pull) * (1 + (tone - 1) * m + .10 * m)

    def level(self, field, value, where):
        """The lines where a field has a value, as pixel lines (only inside `where`)."""
        img = (field > value).astype(np.uint8)
        found, _ = cv2.findContours(img, cv2.RETR_LIST, cv2.CHAIN_APPROX_NONE)
        for c in found:
            c = c[:, 0].astype(float)
            if len(c) < 8:
                continue
            ok = where[c[:, 1].astype(int), c[:, 0].astype(int)] & (np.abs(field[c[:, 1].astype(int), c[:, 0].astype(int)] - value) < 2.5 / self.px)
            if ok.all():
                runs = [np.r_[np.arange(len(c)), 0]]
            else:
                start = int(np.argmin(ok))
                order = np.r_[np.arange(start, len(c)), np.arange(start)]
                runs = [g for g in np.split(order, np.nonzero(~ok[order])[0]) if len(g) > 8]
                runs = [g[1:] for g in runs]
            for g in runs:
                line = c[g]
                k = min(9, len(line) // 2 * 2 - 1)
                pad = np.pad(line, ((k // 2, k // 2), (0, 0)), "edge")
                yield np.stack([np.convolve(pad[:, j], np.ones(k) / k, "valid") for j in (0, 1)], 1) + .5

    def hem(self, where, deep, rows=(1.5,), high=.55 * MM, tone=1.12, thread=.75 * MM, ribbed=0.0):
        """Cloth turned over and sewn: thicker up to `deep` from the edge, stitched so many mm inside that line."""
        e = self.f["edge"]
        step = np.clip((deep - e) * self.px * .5 + .5, 0, 1)
        soft = cv2.GaussianBlur(np.where(where, step, 0).astype(np.float32), (0, 0), max(.5 * MM * self.px, .7))
        self.H += soft * high
        line = np.exp(-((e - deep) / (1.0 * MM)) ** 2) * where
        self.tone *= 1 - .20 * line
        # The very edge is folded: it catches the light.
        self.tone *= 1 + .05 * np.exp(-(e / (1.6 * MM)) ** 2) * where
        self.H -= np.where(where, np.exp(-(e / (1.2 * MM))), 0).astype(np.float32) * high * .9
        if ribbed:
            a = self.arc(where)
            r = np.sin(a * 2 * np.pi / ribbed)
            on = where & (e < deep)
            self.H += np.where(on, r * .22 * MM, 0).astype(np.float32)
            self.tone *= np.where(on, 1 + .05 * r, 1).astype(np.float32)
        for r in rows:
            for c in self.level(e, deep - r * MM, where):
                self.stitches(c, tone=tone, thick=thread)
        self.pucker(e - deep, where)

    def arc(self, where):
        """Metres round an edge, near enough for the ribs of a band: by the direction the edge runs in."""
        e = cv2.GaussianBlur(self.f["edge"], (0, 0), 6)
        gx, gy = cv2.Sobel(e, cv2.CV_32F, 1, 0), cv2.Sobel(e, cv2.CV_32F, 0, 1)
        return np.where(np.abs(gy) >= np.abs(gx), self.f["u"], self.f["v"])

    def pucker(self, d, where, high=.30 * MM):
        """Cloth drawn in a little by a row of stitches: short soft ripples across it."""
        if not hasattr(self, "_rip"):
            c = 7 * MM * self.px
            self._rip = noise((WORK, WORK), c, self.seed + 5), noise((WORK, WORK), c * .7, self.seed + 6)
        self.H += np.where(where, self._rip[0] * np.exp(-(d / (6 * MM)) ** 2) * high, 0).astype(np.float32)

    def seams(self, where, tone=1.1, rows=(), flat=False):
        """Where two pieces meet: a groove, puckers and, if topstitched, rows beside it."""
        s = self.seam
        self.H -= np.where(where, np.exp(-(s / (.9 * MM)) ** 2) * (.25 if flat else .6) * MM, 0).astype(np.float32)
        self.H += np.where(where, np.exp(-((s - 2.6 * MM) / (2.2 * MM)) ** 2) * .25 * MM, 0).astype(np.float32)
        self.tone *= np.where(where, 1 - .28 * np.exp(-(s / (.8 * MM)) ** 2), 1).astype(np.float32)
        self.pucker(s, where)
        for r in rows:
            for c in self.level(s, r * MM, where & (self.f["edge"] > .004)):
                self.stitches(c, tone=tone)

    def path(self, part, piece, pts, closed=False, step=1.2 * MM):
        """A line through points (metres on the piece), rounded, as pixels."""
        p = np.asarray(pts, float)
        if len(p) > 2:
            n = len(p)
            q = []
            for i in range(n if closed else n - 1):
                a, b, c, d = (p[(i + k) % n] if closed else p[min(max(i + k, 0), n - 1)] for k in (-1, 0, 1, 2))
                t = np.linspace(0, 1, 14, endpoint=False)[:, None]
                q.append(.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3))
            p = np.concatenate(q + [p[:1] if closed else p[-1:]])
        d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
        t = np.linspace(0, d[-1], max(int(d[-1] / step), 2))
        return self.at(part, piece, np.stack([np.interp(t, d, p[:, k]) for k in (0, 1)], 1))

    def seam_line(self, line, rows=(), side=1, tone=1.1, deep=.5 * MM, lap=0.0):
        """A sewn or cut line drawn on a piece: a groove, cloth `lap` thicker on one side, rows of stitches so many mm to that side."""
        m = np.zeros((WORK, WORK), np.uint8)
        cv2.polylines(m, [np.round(line * 16).astype(np.int32)], False, 255, max(int(1.0 * MM * self.px), 1), cv2.LINE_AA, 4)
        m = cv2.GaussianBlur(m.astype(np.float32) / 255, (0, 0), max(.35 * MM * self.px, .5))
        self.H -= m * deep
        self.tone *= 1 - .32 * m
        n = np.gradient(line, axis=0)
        n = np.stack([-n[:, 1], n[:, 0]], 1) / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-6) * side
        if lap:
            poly = np.concatenate([line, (line + n * 14 * MM * self.px)[::-1]])
            a = np.zeros((WORK, WORK), np.uint8)
            cv2.fillPoly(a, [np.round(poly).astype(np.int32)], 255)
            far = np.zeros((WORK, WORK), np.uint8)
            cv2.polylines(far, [np.round(line).astype(np.int32)], False, 255, 1)
            d = cv2.distanceTransform(255 - far, cv2.DIST_L2, 3) / self.px
            self.H += np.where(a > 0, np.clip(1 - d / (13 * MM), 0, 1) ** .7 * lap, 0).astype(np.float32)
        for r in rows:
            self.stitches(line + n * r * MM * self.px, tone=tone)

    def patch(self, part, piece, pts, high=.7 * MM, rows=(1.6,), tone=1.12, shade=1.0):
        """A piece of cloth sewn on: pocket, loop, tab."""
        line = self.at(part, piece, np.concatenate([np.asarray(pts, float), [pts[0]]]))
        m = np.zeros((WORK, WORK), np.uint8)
        cv2.fillPoly(m, [np.round(line * 16).astype(np.int32)], 255, cv2.LINE_AA, 4)
        m = m.astype(np.float32) / 255
        soft = cv2.GaussianBlur(m, (0, 0), max(.5 * MM * self.px, .7))
        self.H += soft * high
        round_ = cv2.GaussianBlur(m, (0, 0), 1.6 * MM * self.px)
        self.tone *= 1 - .45 * round_ * (1 - m)
        self.tone *= 1 + (shade - 1) * m
        d = cv2.distanceTransform((m > .5).astype(np.uint8), cv2.DIST_L2, 5) / self.px
        for r in rows:
            for c in self.level(d, r * MM, d > .3 * MM):
                self.stitches(c, tone=tone)

    def button(self, part, piece, at, wide=11 * MM, metal=False, hole=True):
        c = self.at(part, piece, [at])[0]
        r = wide / 2 * self.px
        k = int(r * 2.2) + 2
        x0, y0 = int(c[0]) - k, int(c[1]) - k
        s = slice(y0, y0 + 2 * k), slice(x0, x0 + 2 * k)
        ys, xs = np.mgrid[y0:y0 + 2 * k, x0:x0 + 2 * k] + .5
        d = np.hypot(xs - c[0], ys - c[1]) / r
        disc = np.clip((1 - d) * r + .5, 0, 1)
        rim = np.exp(-((d - .82) / .10) ** 2)
        if hole and not metal:                          # the buttonhole behind it
            hx = np.clip((1.45 - np.abs(xs - c[0]) / r) * r, 0, 1) * np.clip((.13 - np.abs(ys - c[1]) / r) * r + .5, 0, 1)
            self.tone[s] *= 1 - .35 * hx
        shadow = np.clip(1.35 - d, 0, 1) * (1 - disc)
        self.tone[s] *= 1 - .5 * shadow
        self.H[s] = self.H[s] * (1 - disc) + disc * (np.median(self.H[s]) + 1.5 * MM + .5 * MM * rim - .5 * MM * np.clip(1 - d / .55, 0, 1))
        t = 1.0 + .10 * rim
        if metal:
            t = .95 + .35 * rim - .25 * np.exp(-((d - .62) / .06) ** 2)
        else:
            for a in range(4):
                h = np.hypot(xs - c[0] - r * .24 * (1 if a % 2 else -1), ys - c[1] - r * .24 * (1 if a < 2 else -1)) / r
                t = t * (1 - .75 * np.exp(-(h / .11) ** 2))
        self.tone[s] = self.tone[s] * (1 - disc) + disc * t * (.95 if metal else 1.25)
        self.metal[s] = np.maximum(self.metal[s], disc)

    # ---- the cloth itself ----
    def weave(self, part_cloth):
        """Lays the scan at its own size, straight on every piece; bumps in metres and light and dark about 1."""
        scan, _, show, high, _ = CLOTH[part_cloth]
        color, height = fetch(self.scans, scan)
        tile = SCANS[scan][1]
        n = color.shape[0]
        color = color / np.maximum(blur(np.tile(color, (3, 3)), 90)[n:2 * n, n:2 * n], .02)
        height = height - blur(np.tile(height, (3, 3)), 60)[n:2 * n, n:2 * n]
        height = height / max(float(np.percentile(height, 98) - np.percentile(height, 2)), .01)
        # A thread thinner than a pixel is blurred away first, or it would make moire.
        fine = max(n / (tile * self.px), 1.0)
        if fine > 1.05:
            color, height = (cv2.GaussianBlur(np.tile(a, (3, 3)), (0, 0), .42 * fine)[n:2 * n, n:2 * n] for a in (color, height))
        mu = ((self.f["u"] + self.piece * .083 + self.part * .131) / tile * n).astype(np.float32) % n
        mv = (-(self.f["v"] + self.piece * .057) / tile * n).astype(np.float32) % n
        c = cv2.remap(color, mu, mv, cv2.INTER_LINEAR, borderMode=cv2.BORDER_WRAP)
        h = cv2.remap(height, mu, mv, cv2.INTER_LINEAR, borderMode=cv2.BORDER_WRAP)
        return h * high, 1 + (c - 1) * show

    def creases(self, high, seed=0):
        """Cloth that has been worn and hung: long soft bends, more of them where it is held or bent."""
        c = self.px
        a = noise((WORK, WORK), .030 * c, self.seed + seed + 1, (2.2, 1)) + .5 * noise((WORK, WORK), .013 * c, self.seed + seed + 2, (2.6, 1))
        warp = noise((WORK, WORK), .05 * c, self.seed + seed + 3) * .010 * c
        ys, xs = np.mgrid[0:WORK, 0:WORK].astype(np.float32)
        a = cv2.remap(a.astype(np.float32), xs + warp, ys + warp * .6, cv2.INTER_LINEAR, borderMode=cv2.BORDER_REFLECT)
        # Never a thin ridge: cloth of any thickness bends round, over a finger's width.
        where = np.clip(.5 + .5 * noise((WORK, WORK), .09 * c, self.seed + seed + 4), 0, 1)
        return blur(np.tanh(a) * where, .0035 * c) * 1.1 * high

    def finish(self, out):
        cloth = self.cut["cloth"]
        h, t = self.weave(cloth)
        lining = np.zeros((WORK, WORK), bool)
        for i, spec in enumerate(self.cut["parts"]):
            lining |= (self.part == i) & bool(spec.get("lining"))
        if lining.any():
            h2, t2 = self.weave("jersey")
            h, t = np.where(lining, h2, h), np.where(lining, t2 * .80, t)
        keep = 1 - self.metal
        bend = self.creases(CLOTH[cloth][4])
        H = self.H + (h * keep + bend * keep).astype(np.float32)
        T = self.tone * (1 + (t - 1) * keep)
        # Shade in the folds and between threads; a soft unevenness of dye and light.
        low = blur(self.H + bend, 2.6 * MM * self.px)
        T *= np.clip(1 + (self.H + bend - low) / MM * .22, .55, 1.25)
        T *= 1 + .035 * noise((WORK, WORK), .045 * self.px, self.seed + 11) + .022 * noise((WORK, WORK), .010 * self.px, self.seed + 12)
        c = self.dye[None, None] ** 2.2 * np.clip(T, .12, 2.2)[..., None]
        if hasattr(self, "plain"):                      # clothes that are never dyed: paint and steel have a colour of their own
            m = np.maximum(self.plain, self.metal)[..., None]
            c = c * (1 - m) + m * np.array([.40, .385, .35], np.float32) * np.clip(T, .05, 2.2)[..., None]
        if cloth == "denim":                            # the white threads across: worn seams and high spots are paler, not only lighter
            pale = np.clip((T - 1) * .9, 0, .5)[..., None]
            c = c * (1 - pale) + pale * np.array([.62, .68, .74]) * T[..., None]
        c = np.clip(c, 0, 1) ** (1 / 2.2)
        gx = cv2.Sobel(H, cv2.CV_32F, 1, 0, ksize=3, scale=1 / 8) * self.px
        gy = cv2.Sobel(H, cv2.CV_32F, 0, 1, ksize=3, scale=1 / 8) * self.px
        gx, gy = (np.clip(g * 1.25, -1.6, 1.6) for g in (gx, gy))
        n = np.stack([-gx, -gy, np.ones_like(gx)], 2)   # rows run up here, so this is the OpenGL way round
        n = cv2.resize(n, (SIZE, SIZE), interpolation=cv2.INTER_AREA)
        n /= np.linalg.norm(n, axis=2, keepdims=True)
        c = cv2.resize(c.astype(np.float32), (SIZE, SIZE), interpolation=cv2.INTER_AREA)
        os.makedirs(out, exist_ok=True)
        cv2.imwrite(os.path.join(out, self.name + "_BaseColor.jpg"), np.round(c[::-1, :, ::-1] * 255).astype(np.uint8), [cv2.IMWRITE_JPEG_QUALITY, 93])
        cv2.imwrite(os.path.join(out, self.name + "_Normal.png"), np.round((n[::-1, :, ::-1] * .5 + .5) * 255).astype(np.uint8))


_skin = {}


def plain_skin(sex):
    """The plain body as shape.build wants it, from the points the garments are cut on: the points and the triangles between them."""
    if sex not in _skin:
        import json
        with open(os.path.join(HERE, "plain_%s.json" % sex), encoding="utf-8") as f:
            d = json.load(f)
        a = np.array(d["points"], float)
        _skin[sex] = a[:, 2:5] / 1000, np.array(d["tris"]), np.array(d["arms"], bool), a[:, :2] / shape.KEY
    return _skin[sex]


# ---- the garments' own sewing ------------------------------------------------------------------------------------------------
def front_and_back(s, i):
    return s.on(i, [0]), s.on(i, [1])


def top_edges(s, i, hem, neck=(.013, (1.6,)), arm=None, foot=(.020, (1.5, 7.5)), sleeve=(.018, (1.5, 7.5)), rib=2.2 * MM):
    """A top's edges: neck band, hem, and sleeves' hems or bound armholes."""
    on = s.on(i)
    z, x, along = s.f["z"], np.abs(s.f["x"]), s.f["along"]
    sh = s.J["upperarm_l"]
    low = on & (z < hem + .045) & (along < 0)
    slv = on & (along > .035)
    side = on & ~low & ~slv & (x > sh[0] * .62 if arm else np.zeros_like(on)) & (z < sh[2] + .075)
    round_ = on & ~low & ~slv & ~side
    s.hem(round_, neck[0], neck[1], ribbed=rib, high=.8 * MM)
    if arm:
        s.hem(side, arm[0], arm[1], ribbed=rib if rib else 0)
    s.hem(low, foot[0], foot[1])
    if slv.any():
        s.hem(slv, sleeve[0], sleeve[1])
        # The seam that sets the sleeve in runs over the shoulder's end.
        d = np.where(s.piece >= 2, np.abs(-s.f["v"] - .042), 9)
        s.H -= np.where(on, np.exp(-(d / (1.0 * MM)) ** 2) * .5 * MM, 0).astype(np.float32)
        s.tone *= np.where(on, 1 - .20 * np.exp(-(d / (1.0 * MM)) ** 2), 1).astype(np.float32)


def jeans(s, i, waist, band, hem, cr, skirt=None, chino=False):
    """Waistband with loops and a button, fly, pockets, yoke. u and v in metres on the front and the back piece."""
    T = 1.30 if not chino else 1.06
    fr, bk = 0, (1 if skirt is None else 0)
    half = skirt / 2 if skirt else 0
    w = .165 if s.sex == "f" else .185
    on = s.on(i)
    v = s.f["v"]
    top = waist - band
    s.hem(on & (s.f["edge"] < .06) & (v > waist - .06), band, (1.8,), tone=T, high=.9 * MM)
    for c in s.level(s.f["edge"], 2.0 * MM, on & (v > waist - .03)):
        s.stitches(c, tone=T)
    s.hem(on & (v < hem + .05), .018 if not chino else .026, (1.6, 7.0) if not chino else (1.6,), tone=T)
    # The fly: a lapped edge down the middle, two curved rows beside it.
    foot = cr + (.050 if not skirt else -.02)
    s.seam_line(s.path(i, fr, [(0, top), (0, foot)]), side=1, lap=.5 * MM, deep=.7 * MM)
    for r in ((.030, .024) if not chino else (.028,)):
        s.stitches(s.path(i, fr, [(r, top), (r, foot + .045), (r * .8, foot + .020), (0.002, foot + .004)]), tone=T)
    if skirt:
        s.seam_line(s.path(i, fr, [(0, foot), (0, hem)]), rows=(1.8,), tone=T)
    s.button(i, fr, (-.004, waist - band / 2), 15 * MM, metal=not chino)
    for k in (1, -1):
        # Front pockets: scooped (jeans) or slanted (chinos).
        side_u = w if not skirt else skirt * .25
        if chino:
            pts = [(k * (side_u - .035), top), (k * (side_u - .012), top - .085), (k * (side_u + .004), top - .165)]
        else:
            pts = [(k * (side_u - .075), top), (k * (side_u - .070), top - .030), (k * (side_u - .040), top - .058), (k * (side_u - .002), top - .068)]
        s.seam_line(s.path(i, fr, pts), rows=(1.8, 7.0), side=k, tone=T, lap=.6 * MM, deep=.8 * MM)
        if not chino:                                   # rivets, and the small pocket inside the right one
            for at in (pts[0], pts[-1]):
                s.button(i, fr, (at[0] + k * -.006 if at is pts[0] else at[0] - k * .010, at[1] - (.008 if at is pts[0] else -.008)), 7 * MM, metal=True, hole=False)
        # The back: yoke and pockets.
        def B(u, z, _k=k):                              # on a skirt's sheet the middle of the back is its two outer ends
            return (u, z) if not skirt else (_k * half - u, z)
        mid = .0
        if not chino:
            s.seam_line(s.path(i, bk, [B(k * mid, top - .062), B(k * .07, top - .048), B(k * (side_u + (.0 if skirt else .01)), top - .030)]), rows=(1.8, 7.0), side=-k if not skirt else k, tone=T)
            a, b = .038, .122
            hi, lo = top - .082, top - .205
            if skirt:
                hi, lo = top - .075, top - .180
            pocket = [B(k * a, hi - .004), B(k * b, hi), B(k * (b - .006), lo + .022), B(k * (a + b) / 2, lo), B(k * (a + .004), lo + .018)]
            s.patch(i, bk, pocket, rows=(1.8, 7.5), tone=T, shade=1.03)
            m = (a + b) / 2                            # the sewn bow on it
            for d in (0, .006):
                s.stitches(s.path(i, bk, [B(k * (a + .006), hi - .045 - d), B(k * (m - .012), hi - .062 - d), B(k * m, hi - .050 - d), B(k * (m + .012), hi - .062 - d), B(k * (b - .008), hi - .043 - d)]), tone=T)
        else:
            a, b = .045, .150
            s.patch(i, bk, [B(k * a, top - .078), B(k * b, top - .074), B(k * b, top - .088), B(k * a, top - .092)], rows=(), high=.6 * MM)
            s.seam_line(s.path(i, bk, [B(k * a, top - .085), B(k * b, top - .081)]), deep=.9 * MM)
            s.button(i, bk, B(k * (a + b) / 2, top - .102), 11 * MM)
            s.seam_line(s.path(i, bk, [B(k * .085, top), B(k * .088, top - .070)]))
    if not skirt:
        s.seam_line(s.path(i, bk, [(0, top), (0, cr + .06)]), rows=(1.8, 6.5) if not chino else (), tone=T)
    loops = [(fr, .070), (fr, -.070), (bk, 0.0), (bk, .125), (bk, -.125)] if not skirt else [(fr, .075), (fr, -.075), (fr, skirt * .27), (fr, -skirt * .27), (fr, half - .012), (fr, -half + .012)]
    for piece, u in loops:
        s.patch(i, piece, [(u - .0055, waist - .001), (u + .0055, waist - .001), (u + .0055, top - .006), (u - .0055, top - .006)], high=1.1 * MM, rows=(1.6,), tone=T)
    s.seams(on, rows=(1.8,) if not chino else (), tone=T)


def lining(s, i):
    on = s.on(i)
    s.hem(on, .010, (1.5,), tone=1.05)
    s.seams(on)


def fade(s, i, waist, hem):
    """Washed denim is paler on the thighs and the seat and along what stands out."""
    on = s.on(i)
    u, v = s.f["u"], s.f["v"]
    k = 0
    for m in (1, -1):
        k = k + np.exp(-(((u - m * .085) / .055) ** 2 + ((v - (waist - .22)) / .12) ** 2))
    k = k * (1 + .35 * noise((WORK, WORK), .02 * s.px, s.seed + 31, (1, 2.4)))
    s.tone *= np.where(on, 1 + .22 * np.clip(k, 0, 1.2), 1).astype(np.float32)
    # Whiskers: fine pale bends from the hip towards the middle.
    r = s.rows(3)
    for m in (1, -1):
        for _ in range(6):
            z = waist - .11 - r.uniform(0, .13)
            a = np.zeros((WORK, WORK), np.uint8)
            pts = s.path(i, 0, [(m * (.135 + r.uniform(-.01, .01)), z + .018), (m * .095, z + .004), (m * (.045 + r.uniform(-.015, .015)), z - .004)])
            cv2.polylines(a, [np.round(pts).astype(np.int32)], False, 255, max(int(5 * MM * s.px), 1), cv2.LINE_AA)
            a = blur(a.astype(np.float32) / 255, 4.5 * MM * s.px)
            s.tone *= 1 + .08 * r.uniform(.4, 1.2) * a
            s.H += a * .5 * MM


def flowers(s, where, count=2600, light=1.75, dark=.62):
    """A small print scattered evenly: five-petalled flowers and leaves, told apart by light and dark."""
    r = s.rows(7)
    t = np.ones((WORK, WORK), np.float32)
    placed = []
    grid = {}
    for _ in range(count * 6):
        p = r.uniform(0, WORK, 2)
        size = r.choice([.0045, .0065, .0095], p=[.45, .35, .20]) * s.px
        cell = (int(p[0] // (.03 * s.px)), int(p[1] // (.03 * s.px)))
        if any(np.hypot(*(p - q)) < (size + z) * 1.45 for a in (-1, 0, 1) for b in (-1, 0, 1) for q, z in grid.get((cell[0] + a, cell[1] + b), ())):
            continue
        grid.setdefault(cell, []).append((p, size))
        placed.append((p, size))
        if len(placed) >= count:
            break
    pale, deep = np.zeros((WORK, WORK), np.uint8), np.zeros((WORK, WORK), np.uint8)
    for p, size in placed:
        turn = r.uniform(0, 2 * np.pi)
        if size < .005 * s.px:                          # a leaf pair
            for k in (0, 2.3):
                c = p + size * .7 * np.array([np.cos(turn + k), np.sin(turn + k)])
                cv2.ellipse(deep, tuple(int(v * 16) for v in c), (int(size * 11), int(size * 4.6)), np.degrees(turn + k), 0, 360, 255, -1, cv2.LINE_AA, 4)
            continue
        for k in range(5):
            a = turn + k * 2 * np.pi / 5
            c = p + size * .52 * np.array([np.cos(a), np.sin(a)])
            cv2.ellipse(pale, tuple(int(v * 16) for v in c), (int(size * 7.6), int(size * 5.4)), np.degrees(a), 0, 360, int(r.integers(190, 256)), -1, cv2.LINE_AA, 4)
        cv2.circle(deep, tuple(int(v * 16) for v in p), int(size * 2.6), 255, -1, cv2.LINE_AA, 4)
    t = t * (1 + (light - 1) * pale.astype(np.float32) / 255)
    d = deep.astype(np.float32) / 255
    t = t * (1 - d) + d * dark
    s.tone *= np.where(where, t, 1).astype(np.float32)


def gathers(s, where, d, high=1.0 * MM, deep=.030, cell=.0065):
    """Fullness drawn into a seam: small upright folds that die out below it."""
    u = s.f["u"]
    r = np.random.default_rng(s.seed + 21)
    row = np.convolve(r.standard_normal(4000), np.ones(3) / 3, "same")
    f = np.interp(u / cell + 2000 + s.f["v"] * 8, np.arange(4000), row)
    s.H += np.where(where, f * np.exp(-np.maximum(d, 0) / deep) * high, 0).astype(np.float32)


def sew(s):
    n, J = s.name, s.J
    if n == "SportsBra":
        on = s.on(0)
        top_edges(s, 0, 1.043, neck=(.008, (1.2, 5.6)), arm=(.008, (1.2, 5.6)), foot=(.030, (1.5, 4.5)), rib=1.6 * MM)
        band = on & (s.f["z"] < 1.043 + .030)
        s.H += np.where(band, np.sin(s.f["v"] * 2 * np.pi / (2.4 * MM)) * .16 * MM, 0).astype(np.float32)
        s.tone *= np.where(band, .80, 1).astype(np.float32)
        for k in (1, -1):                               # the panels that shape it
            s.seam_line(s.path(0, 0, [(k * .150, 1.150), (k * .108, 1.125), (k * .090, 1.095), (k * .088, 1.070)]), rows=(1.6, -1.6), deep=.35 * MM)
        s.seams(on, rows=(1.8,), flat=True)
    elif n in ("CropTee", "MuscleTee", "Henley"):
        hem = {"CropTee": 1.005, "MuscleTee": .930, "Henley": .925}[n]
        top_edges(s, 0, hem, neck=(.015, (-2.0,)), arm=(.009, (1.4,)) if n == "MuscleTee" else None, sleeve=(.018, (1.5, 7.5)) if n != "Henley" else (.024, (-1.6,)))
        s.seams(s.on(0))
        if n == "Henley":
            sh = J["upperarm_l"][2]
            up, lo = sh + .036, sh - .115
            s.patch(0, 0, [(-.015, up), (.015, up), (.015, lo), (-.015, lo)], high=.8 * MM, rows=(1.6,))
            for q in (.012, .044, .076):
                s.button(0, 0, (0, sh + .010 - q), 10 * MM)
            cuff = s.on(0) & (s.f["along"] > .165 - .024)
            s.H += np.where(cuff, np.sin(s.f["u"] * 2 * np.pi / (2.6 * MM)) * .3 * MM, 0).astype(np.float32)
    elif n == "Camisole":
        on = s.on(0)
        z = s.f["z"]
        s.hem(on & (z > .95), .006, (1.2,), tone=1.05)
        s.hem(on & (z <= .95), .010, (1.4,), tone=1.05)
        s.seams(on)
        s.hem(s.on(1), .0028, (), high=.5 * MM)
    elif n in ("SkirtDenim", "SkirtPleated"):
        spec = s.cut["parts"][0]
        width = next(b for b in s.boxes if b[0] == 0)
        width = float(width[4][0] - width[3][0])
        on = s.on(0)
        if n == "SkirtDenim":
            jeans(s, 0, spec["top"], spec["band"], spec["hem"], .715, skirt=width)
            fade(s, 0, spec["top"], spec["hem"])
            for k in (1, -1):
                s.seam_line(s.path(0, 0, [(k * width / 4, spec["top"] - spec["band"]), (k * width / 4, spec["hem"])]), rows=(1.8,), tone=1.3)
        else:
            s.hem(on & (s.f["v"] > spec["top"] - .07), spec["band"], (1.6,), high=.9 * MM)
            s.hem(on & (s.f["v"] < spec["hem"] + .05), .022, (1.6,))
            ph = (s.f["u"] / width * spec["pleats"]) % 1.0
            below = on & (s.f["v"] < spec["top"] - spec["band"])
            for at, deep in ((0.0, .30), (.74, .22)):
                d = np.abs((ph - at + .5) % 1 - .5) * width / spec["pleats"]
                s.tone *= np.where(below, 1 - deep * np.exp(-(d / (2.2 * MM)) ** 2) * (1 if at else 1.1), 1).astype(np.float32)
                s.H += np.where(below, np.exp(-(d / (1.3 * MM)) ** 2) * (.5 if at else -.6) * MM, 0).astype(np.float32)
            for k in range(spec["pleats"]):             # each pleat held by a few stitches at the top
                u = ((k + .74) / spec["pleats"] - .5) * width
                s.stitches(s.path(0, 0, [(u, spec["top"] - spec["band"] - .002), (u, spec["top"] - spec["band"] - .030)]))
            s.seam_line(s.path(0, 0, [(width / 4, spec["top"]), (width / 4, spec["top"] - .16)]), rows=(5.0, -5.0), deep=.9 * MM)
            s.button(0, 0, (width / 4 - .012, spec["top"] - spec["band"] / 2), 12 * MM)
        lining(s, 1)
    elif n == "ShortsDenim":
        jeans(s, 0, .955, .036, .592, .715)
        fade(s, 0, .955, .592)
    elif n == "ShortsChino":
        jeans(s, 0, 1.040, .036, .560, .791, chino=True)
    elif n == "Leggings":
        on = s.on(0)
        z = s.f["z"]
        s.hem(on & (z > .85), .062, (1.4, 4.4), high=.7 * MM)
        s.hem(on & (z < .30), .016, (1.4, 4.4))
        s.seams(on, rows=(2.0, 4.6), flat=True)
        s.seam_line(s.path(0, 1, [(0, .912), (0, .76)]), rows=(2.0, -2.0), deep=.35 * MM)
        for k in (1, -1):                               # a long panel down the outside of each leg, a pocket in it
            s.seam_line(s.path(0, 0, [(k * .178, .905), (k * .196, .74), (k * .205, .52), (k * .175, .30), (k * .155, .14)]), rows=(1.8, -1.8), deep=.35 * MM)
    elif n == "SunDress":
        z = s.f["z"]
        flowers(s, s.on(0) | s.on(1) | s.on(2))
        on = s.on(0)
        s.hem(on & (z > 1.03), .009, (1.4,), tone=1.04)
        for k in (1, -1):
            s.seam_line(s.path(0, 0, [(k * .088, 1.150), (k * .086, 1.10), (k * .070, 1.04), (k * .062, .985)]), deep=.45 * MM)
        s.seams(on)
        s.hem(s.on(1), .0035, (), high=.5 * MM)
        skirt_edges(s, 2, .016)
        lining(s, 3)
        for q in range(5):
            s.button(0, 0, (0, 1.115 - q * .027), 9 * MM)
    elif n == "WrapDress":
        on = s.on(0)
        top_edges(s, 0, .985, neck=(.012, (1.4,)), rib=0, sleeve=(.016, (1.5,)), foot=(.004, ()))
        s.seams(on)
        s.seam_line(s.path(0, 0, [(-.004, 1.128), (.050, 1.065), (.100, .985)]), rows=(1.6,), side=-1, lap=.9 * MM, deep=1.0 * MM)
        r = s.rows(9)
        for k in range(9):                              # folds drawn towards the tie
            y = 1.08 - k * .011
            a = s.path(0, 0, [(-.10 + r.uniform(-.02, .02), y + .03), (0, y + .004), (.085, .992 + k * .0015)])
            m = np.zeros((WORK, WORK), np.uint8)
            cv2.polylines(m, [np.round(a).astype(np.int32)], False, 255, max(int(2.5 * MM * s.px), 1), cv2.LINE_AA)
            m = blur(m.astype(np.float32) / 255, 2.2 * MM * s.px)
            s.H += m * .8 * MM
        skirt_edges(s, 1, .016)
        s.seam_line(s.path(1, 0, [(.085, .970), (.100, .80), (.125, .60), (.170, .412)]), rows=(1.6, 7.0), side=-1, lap=1.0 * MM, deep=1.1 * MM)
        lining(s, 2)
    elif n == "KnitDress":
        top_edges(s, 0, .985, neck=(.012, (-1.4,)), arm=(.010, (-1.4,)), rib=0, foot=(.003, ()))
        s.seams(s.on(0))
        skirt_edges(s, 1, .024, belt=False)
        lining(s, 2)
        rib = np.sin(s.f["u"] * 2 * np.pi / (5.2 * MM))
        on = s.on(0) | s.on(1)
        s.H += np.where(on, np.sign(rib) * np.abs(rib) ** .6 * .42 * MM, 0).astype(np.float32)
        s.tone *= np.where(on, 1 + .13 * rib, 1).astype(np.float32)


    elif n.startswith("Punk"):
        punk(s)


def spot(s, part, piece, pts):
    """A filled shape (metres on a piece) as 0..1 on the sheet."""
    m = np.zeros((WORK, WORK), np.uint8)
    cv2.fillPoly(m, [np.round(s.at(part, piece, pts) * 16).astype(np.int32)], 255, cv2.LINE_AA, 4)
    return m.astype(np.float32) / 255


def brushed(s, mask, tone, high=.10 * MM, worn=.35, seed=0):
    """Paint on cloth: it lies on the threads, thin in places and cracked where the cloth bends."""
    thin = noise((WORK, WORK), .012 * s.px, s.seed + 31 + seed) + .8 * noise((WORK, WORK), .0022 * s.px, s.seed + 32 + seed)
    m = mask * np.clip(1.25 - worn * np.clip(thin + .6, 0, 3), 0, 1)
    s.tone = (s.tone * (1 - m) + tone * m).astype(np.float32)
    s.plain = np.maximum(s.plain, m).astype(np.float32)
    s.H += (m * high).astype(np.float32)


def emblem(s, part, piece, mid, size, tone, seed=0):
    """The band's sign, ours: a planet broken in two with a bolt through it, and its rays."""
    x, y = mid
    turn = np.linspace(0, 2 * np.pi, 72)
    disc = spot(s, part, piece, np.stack([x + np.cos(turn) * size * .62, y + np.sin(turn) * size * .62], 1))
    bolt = np.array([(.16, 1.0), (-.26, .06), (-.02, .10), (-.20, -1.0), (.28, .12), (.04, .08)]) * size + [x, y]
    grown = np.array([(.24, 1.1), (-.40, -.02), (-.14, .00), (-.32, -1.1), (.42, .20), (.17, .18)]) * size + [x, y]
    ring = np.zeros_like(disc)
    for k in range(18):
        a = k * np.pi / 9 + .09
        far = .98 if k % 2 else .84
        ring = np.maximum(ring, spot(s, part, piece, [(x + np.cos(a + w) * size * r, y + np.sin(a + w) * size * r) for w, r in ((-.055, .70), (.055, .70), (.015, far), (-.015, far))]))
    craters = np.zeros_like(disc)
    for cx, cy, r in ((-.33, .24, .11), (.34, -.20, .14), (-.28, -.24, .07), (.28, .34, .06)):
        craters = np.maximum(craters, spot(s, part, piece, np.stack([x + (cx + np.cos(turn) * r) * size, y + (cy + np.sin(turn) * r) * size], 1)))
    m = np.maximum(np.maximum(disc * (1 - craters), ring) * (1 - spot(s, part, piece, grown)), spot(s, part, piece, bolt))
    brushed(s, m, tone, seed=seed)


def lettering(s, part, piece, mid, text, high, tone, tilt=0.0, seed=0):
    """Words by hand with a broad brush."""
    font, k = cv2.FONT_HERSHEY_DUPLEX, 8
    (w, h), low = cv2.getTextSize(text, font, 4, k + 10)
    pad = 60
    img = np.zeros((h + low + 2 * pad, w + 2 * pad), np.uint8)
    cv2.putText(img, text, (pad, pad + h), font, 4, 255, k + 10, cv2.LINE_AA)
    size = high / h * s.px
    c = s.at(part, piece, [mid])[0]
    a, b = np.cos(tilt) * size, np.sin(tilt) * size
    M = np.array([[a, b, 0], [b, -a, 0]])     # rows run up on the sheet
    M[:, 2] = c - M[:, :2] @ np.array([img.shape[1] / 2, img.shape[0] / 2])
    m = cv2.warpAffine(img, M, (WORK, WORK), flags=cv2.INTER_AREA).astype(np.float32) / 255
    brushed(s, m, tone, seed=seed)


def stud(s, part, piece, at, wide=8 * MM, points=4):
    """A steel stud pressed through the cloth: a little pyramid (or a cone) with a bright and a dark side."""
    c = s.at(part, piece, [at])[0]
    r = wide / 2 * s.px
    k = int(r * 2) + 2
    x0, y0 = int(c[0]) - k, int(c[1]) - k
    q = slice(y0, y0 + 2 * k), slice(x0, x0 + 2 * k)
    ys, xs = (np.mgrid[y0:y0 + 2 * k, x0:x0 + 2 * k] + .5)
    dx, dy = (xs - c[0]) / r, (ys - c[1]) / r
    d = np.maximum(np.abs(dx), np.abs(dy)) if points == 4 else np.hypot(dx, dy)
    disc = np.clip((1 - d) * r + .5, 0, 1)
    s.tone[q] *= 1 - .55 * np.clip(1.4 - d, 0, 1) * (1 - disc)
    s.H[q] = s.H[q] * (1 - disc) + disc * (np.median(s.H[q]) + .4 * MM + np.clip(1 - d, 0, .85) * 2.6 * MM)
    s.tone[q] = s.tone[q] * (1 - disc) + disc * (1.55 + .25 * dy - .15 * dx)
    s.metal[q] = np.maximum(s.metal[q], disc)


def pin(s, part, piece, a, b):
    """A safety pin from a to b: two wires, a coil at one end and a cap at the other."""
    a, b = np.array(a, float), np.array(b, float)
    way = (b - a) / np.linalg.norm(b - a)
    off = np.array([-way[1], way[0]]) * 2.2 * MM
    m = np.zeros((WORK, WORK), np.uint8)
    wire = max(int(.9 * MM * s.px), 1)
    for p, q in ((a + off, b + off), (a - off, b - off)):
        cv2.line(m, *(tuple(np.round(v * 16).astype(int).tolist()) for v in s.at(part, piece, [p, q])), 255, wire, cv2.LINE_AA, 4)
    cv2.circle(m, tuple(np.round(s.at(part, piece, [a])[0] * 16).astype(int).tolist()), int(2.4 * MM * s.px * 16), 255, wire, cv2.LINE_AA, 4)
    cap = s.at(part, piece, [b + off * 1.4 - way * 4 * MM, b + off * 1.4 + way * 3 * MM, b - off * 1.4 + way * 3 * MM, b - off * 1.4 - way * 4 * MM])
    cv2.fillPoly(m, [np.round(cap * 16).astype(np.int32)], 255, cv2.LINE_AA, 4)
    m = m.astype(np.float32) / 255
    under_ = cv2.GaussianBlur(m, (0, 0), 1.2 * MM * s.px)
    s.tone = (s.tone * (1 - .5 * under_) * (1 - m) + 1.75 * m).astype(np.float32)
    s.H += cv2.GaussianBlur(m, (0, 0), .4 * MM * s.px) * 1.0 * MM
    s.metal = np.maximum(s.metal, m)


def frayed(s, where, long_=7 * MM, tone=1.5):
    """An edge torn and never sewn: pale threads hang loose along it."""
    e = s.f["edge"]
    strand = noise((WORK, WORK), .0011 * s.px, s.seed + 41) + .6 * noise((WORK, WORK), .004 * s.px, s.seed + 42)
    m = np.where(where, np.clip(1 - e / (long_ * np.clip(.7 + .45 * strand, .15, 1.6)), 0, 1), 0)
    s.tone = (s.tone * (1 + (tone - 1) * np.clip(m * (1 + .5 * strand), 0, 1))).astype(np.float32)
    s.H += (m * strand * .22 * MM).astype(np.float32)


def punk(s):
    n, J = s.name, s.J
    sh = J["upperarm_l"][2]
    s.plain = np.zeros((WORK, WORK), np.float32)
    if n == "PunkTop":
        on = s.on(0)
        frayed(s, on, 5 * MM, 1.3)
        s.seams(on)
        emblem(s, 0, 0, (0, 1.098), .078, 1.95)
        lettering(s, 0, 0, (0, 1.000 + .012), "COLD SLEEPERS", .0115, 1.95, seed=2)
        for k, (x, z) in enumerate(((-.112, 1.045), (.100, 1.150))):   # two tears, each held by its pins
            line = s.path(0, 0, [(x - .016, z + .024), (x + .002, z + .002), (x + .014, z - .026)])
            s.seam_line(line, deep=1.0 * MM)
            for t in (.014, -.004, -.020)[:3 - k]:
                pin(s, 0, 0, (x - .012 - t * .3, z + t - .002), (x + .014 - t * .3, z + t + .003))
        for q in range(4):
            lettering(s, 0, 1, (0, 1.155 - q * .027), ("KYRENE", "THALASSA", "BASK", "NO RETURNS")[q], .0125, 1.75, seed=5 + q)
    elif n == "PunkSkirt":
        spec = s.cut["parts"][0]
        width = next(b for b in s.boxes if b[0] == 0)
        width = float(width[4][0] - width[3][0])
        on = s.on(0)
        u, v = s.f["u"], s.f["v"]
        set_ = width / 11 / 1.0                         # the check runs on round the waist without a break
        def bands(a):
            a = (a / set_) % 1.0
            wide = np.clip((.17 - np.abs(a - .5)) * set_ * s.px + .5, 0, 1) - np.clip((.035 - np.abs(a - .5)) * set_ * s.px + .5, 0, 1)
            thin = np.clip((.014 - np.abs(a - .06)) * set_ * s.px + .5, 0, 1)
            pale = np.clip((.010 - np.abs(a - .94)) * set_ * s.px + .5, 0, 1)
            return wide, thin, pale
        t = np.full_like(s.tone, 1.0)
        rib = .5 + .5 * np.sin((u + v) * 2 * np.pi / (1.6 * MM))  # twill: across and down lie over each other by turns
        for (wide, thin, pale), over in ((bands(u), rib), (bands(v), 1 - rib)):
            over = .55 + .45 * over
            t = t * (1 - .72 * wide * over) * (1 - .55 * thin * over)
            t = t + pale * over * (1.9 - t)
            s.plain = np.where(on, np.maximum(s.plain, pale * over), s.plain).astype(np.float32)
        s.tone = np.where(on, s.tone * t, s.tone).astype(np.float32)
        s.hem(on & (v > spec["top"] - .07), spec["band"], (1.6,), high=.9 * MM)
        s.hem(on & (v < spec["hem"] + .05), .022, (1.6,))
        belt = on & (v > spec["top"] - spec["band"])
        s.tone = np.where(belt, .075, s.tone).astype(np.float32)    # the band is black
        s.plain = np.where(belt, 1, s.plain).astype(np.float32)
        ph = (u / width * spec["pleats"]) % 1.0
        below = on & (v < spec["top"] - spec["band"])
        for at, deep in ((0.0, .30), (.74, .22)):
            d = np.abs((ph - at + .5) % 1 - .5) * width / spec["pleats"]
            s.tone *= np.where(below, 1 - deep * np.exp(-(d / (2.2 * MM)) ** 2), 1).astype(np.float32)
            s.H += np.where(below, np.exp(-(d / (1.3 * MM)) ** 2) * (.5 if at else -.6) * MM, 0).astype(np.float32)
        for k in range(int(width / .0165)):
            for row in (.012, .028):
                stud(s, 0, 0, ((k + .5) * .0165 - width / 2, spec["top"] - row), 8.5 * MM)
        s.seam_line(s.path(0, 0, [(width / 4, spec["top"] - spec["band"]), (width / 4, spec["top"] - .16)]), rows=(5.0, -5.0), deep=.9 * MM)
        lining(s, 1)
    else:
        on = s.on(0)
        z, x = s.f["z"], np.abs(s.f["x"])
        front = on & (s.f["y"] < J["upperarm_l"][1])
        arm = on & (x > J["upperarm_l"][0] * .62) & (z > .99) & (z < sh + .060)
        placket = front & (x < .075) & (z > .97) & (z < sh + .02)
        low = on & ~arm & ~placket & (z < .965 + .050)
        neck_ = on & ~arm & ~placket & ~low
        s.hem(low, .034, (1.6, 31.0), high=.9 * MM, tone=1.35)
        s.hem(placket, .026, (1.6, 23.0), high=.9 * MM, tone=1.35)
        s.hem(neck_, .016, (1.6,), high=1.1 * MM, tone=1.35)
        frayed(s, arm, 11 * MM, 1.9)
        s.seams(on, rows=(1.8, 7.0), tone=1.35)
        for k in (1, -1):                               # yoke, pocket and its flap, a seam down to the hem
            s.seam_line(s.path(0, 0, [(k * .060, 1.178), (k * .100, 1.172), (k * .145, 1.165)]), rows=(1.8, 6.5), tone=1.35, side=-k)
            s.seam_line(s.path(0, 0, [(k * .118, 1.085), (k * .108, 1.00)]), rows=(1.8, -1.8), tone=1.35)
            s.patch(0, 0, [(k * .082, 1.150), (k * .132, 1.150), (k * .132, 1.098), (k * .107, 1.086), (k * .082, 1.098)], rows=(1.6, 5.5), tone=1.35)
            s.patch(0, 0, [(k * .079, 1.158), (k * .135, 1.158), (k * .135, 1.138), (k * .107, 1.128), (k * .079, 1.138)], rows=(1.6,), tone=1.35, shade=.96)
            s.button(0, 0, (k * .107, 1.136), 12 * MM, metal=True)
        for q in range(5):
            s.button(0, 0, (np.interp(1.165 - q * .043, (.965, 1.20), (.062, .046)) + .014, 1.165 - q * .043), 14 * MM, metal=True)
        for k in (1, -1):                               # studs on the shoulders, in rows
            for row in range(3):
                for c in range(4):
                    stud(s, 0, 0, (k * (.092 + c * .0135), sh + .012 + row * .0135 - c * .002), 9 * MM, points=4 if row != 1 else 1)
        s.patch(0, 1, [(-.092, 1.160), (.092, 1.160), (.080, 1.005), (-.080, 1.005)], high=.5 * MM, rows=(), shade=.50)
        edge = s.path(0, 1, [(-.092, 1.160), (.092, 1.160)]), s.path(0, 1, [(.092, 1.160), (.080, 1.005)]), s.path(0, 1, [(.080, 1.005), (-.080, 1.005)]), s.path(0, 1, [(-.080, 1.005), (-.092, 1.160)])
        for line in edge:                               # sewn on by hand with thick thread
            s.stitches(line, long_=6 * MM, gap=4 * MM, thick=1.3 * MM, tone=2.1)
        emblem(s, 0, 1, (0, 1.090), .060, 1.95)
        lettering(s, 0, 1, (0, 1.018), "FUCK THE CROWN", .0120, 1.9, seed=3)
        lettering(s, 0, 0, (-.105, 1.050), "NO GODS", .0100, 1.7, tilt=.16, seed=8)
        s.patch(0, 0, [(.086, 1.070), (.128, 1.066), (.126, 1.030), (.084, 1.034)], high=.5 * MM, rows=(1.2,), tone=1.9, shade=1.45)
        lettering(s, 0, 0, (.106, 1.050), "213", .0130, 1.8, tilt=-.08, seed=9)
        pin(s, 0, 0, (.090, 1.060), (.116, 1.072))


def skirt_edges(s, i, deep, belt=True):
    spec = s.cut["parts"][i]
    on = s.on(i)
    v = s.f["v"]
    down = spec["top"] - v
    low = on & (v < spec["hem"] + .05)
    s.hem(low, deep, (1.6,), tone=1.05)
    band = spec["band"]
    if belt:
        s.H += np.where(on & (down < band), .8 * MM, 0).astype(np.float32)
        for at in (0.002, band - .002):
            for c in s.level(-down, -at, on & (down < .06)):
                s.stitches(c, tone=1.05)
        s.tone *= np.where(on, 1 - .28 * np.exp(-((down - band) / (1.3 * MM)) ** 2), 1).astype(np.float32)
        gathers(s, on & (down > band), down - band)
    width = next(b for b in s.boxes if b[0] == i)
    width = float(width[4][0] - width[3][0])
    for k in (1, -1):
        s.seam_line(s.path(i, 0, [(k * width / 4, spec["top"] - band), (k * width / 4, spec["hem"])]))


def make(job):
    name, out, scans = job
    s = Sheet.__new__(Sheet)
    Sheet.now = s
    s.__init__(name, scans)
    sew(s)
    s.finish(out)
    print("painted", name, "%.2f m on the sheet" % s.side, flush=True)


def main():
    a = argparse.ArgumentParser()
    a.add_argument("names", nargs="*")
    a.add_argument("--out", default=os.path.join(ROOT, "assets", "raw", "clothes"))
    a.add_argument("--scans", default=os.path.join(ROOT, "assets", "raw", "clothes", "scans"))
    a.add_argument("--jobs", type=int, default=2)
    a = a.parse_args()
    names = a.names or list(cuts.CUTS)
    for n in {CLOTH[cuts.CUTS[n]["cloth"]][0] for n in names} | {"jersey"}:
        fetch(a.scans, n)
    jobs = [(n, a.out, a.scans) for n in names]
    if a.jobs > 1 and len(jobs) > 1:
        import multiprocessing
        with multiprocessing.Pool(a.jobs) as pool:
            pool.map(make, jobs, chunksize=1)
    else:
        for j in jobs:
            make(j)


if __name__ == "__main__":
    main()
