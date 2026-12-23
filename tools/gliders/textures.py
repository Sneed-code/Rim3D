"""The pictures for the gliders and parachutes (docs/design/gliders.md section 7), painted straight in the cloth's own
measurements, so no baking: every sail is a flat sheet in metres, and its panels, seams, stitches, patches, hems and creases lie where
they are sewn. Cloth and wood start from CC0 scans (Poly Haven rough_linen, stretch_poplin, fabric_leather_02; ambientCG Rope001,
Metal009, Fabric004, Bamboo001A), whose folder is given.

    python3 tools/gliders/textures.py <scans folder> <out folder> [name...]

Writes T_<slot>_BaseColor.png, T_<slot>_Normal.png (OpenGL) and T_<slot>_ORM.png for the slots of model.py.
"""
import os
import sys

import numpy as np
from PIL import Image

F = np.float32
SCANS = {
    "linen": ("rough_linen_Diffuse.jpg", "rough_linen_Displacement.jpg", 0.42),
    "poplin": ("stretch_poplin_Diffuse.jpg", "stretch_poplin_Displacement.jpg", 0.30),
    "leather": ("fabric_leather_02_Diffuse.jpg", "fabric_leather_02_Displacement.jpg", 0.50),
    "rope": ("Rope001/Rope001_2K-JPG_Color.jpg", "Rope001/Rope001_2K-JPG_Displacement.jpg", 0.08),
    "alu": ("Metal009/Metal009_2K-JPG_Color.jpg", "Metal009/Metal009_2K-JPG_Displacement.jpg", 0.30),
    "carbon": ("Fabric004/Fabric004_2K-JPG_Color.jpg", "Fabric004/Fabric004_2K-JPG_Displacement.jpg", 0.05),
    "bamboo": ("Bamboo001A/Bamboo001A_2K-JPG_Color.jpg", "Bamboo001A/Bamboo001A_2K-JPG_Displacement.jpg", 0.60),
}


def lin(c):
    c = np.asarray(c, F)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4).astype(F)


def srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


def hexc(h):
    return lin([int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)])


def step(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Sheet:
    """A flat piece in metres: x along its width, y along its height (0 at the picture's top)."""

    def __init__(self, scans, wide, high, w, h, seed):
        self.scans, self.w, self.h = scans, w, h
        self.px = w / wide  # pixels a metre
        self.x = np.tile((np.arange(w, dtype=F) + 0.5) / self.px, (h, 1))
        self.y = np.tile(((np.arange(h, dtype=F) + 0.5) * high / h)[:, None], (1, w))
        self.rng = np.random.default_rng(seed)
        self.col = np.ones((h, w, 3), F)
        self.high = np.zeros((h, w), F)     # metres
        self.rough = np.full((h, w), 0.8, F)
        self.metal = np.zeros((h, w), F)
        self.occ = np.ones((h, w), F)

    def scan(self, name, x=None, y=None, turn=False, metres=None):
        """The scan's tone (1 on average, three channels) and height (-1 to 1) laid at its real size."""
        file, bump, size = SCANS[name]
        size = metres or size
        x = self.x if x is None else x
        y = self.y if y is None else y
        if turn:
            x, y = y, x
        out = []
        for f in (file, bump):
            img = Image.open(os.path.join(self.scans, f)).convert("RGB" if f == file else "L")
            n = max(64, min(img.width, int(round(size * self.px / 64)) * 64 or 64))
            a = np.asarray(img.resize((n, n), Image.LANCZOS), F) / 255
            i = np.mod((x / size * n), n).astype(np.int32) % n
            j = np.mod((y / size * n), n).astype(np.int32) % n
            out.append(a[j, i])
        tone = lin(out[0])
        tone = tone / np.maximum(tone.mean((0, 1)), 1e-4)
        if name in ("linen", "poplin"):  # the scan's own dye goes, its threads stay
            tone = tone.mean(2, keepdims=True).repeat(3, 2)
        b = out[1]
        b = (b - b.mean()) / max(1e-3, 2.2 * b.std())
        return tone.astype(F), np.clip(b, -1.5, 1.5).astype(F)

    def cloud(self, metres, seed=0):
        """Soft noise, 0 to 1, with lumps of about that size."""
        rng = np.random.default_rng(self.rng.integers(1 << 30) + seed)
        nx = max(3, int(self.w / self.px / metres) + 3)
        ny = max(3, int(self.h / self.px / metres) + 3)
        a = rng.random((ny, nx)).astype(F)
        a = np.asarray(Image.fromarray(a).resize((self.w, self.h), Image.BICUBIC), F)
        return np.clip(a, 0, 1)

    def dye(self, mask, colour, tone, tint=1.0):
        c = colour * (1 + (tone - 1) * tint)
        self.col += (c - self.col) * mask[..., None]

    def shade(self, k):
        self.col *= k[..., None]

    def seam(self, d, along, wide=0.012, lift=0.0009, thread=None, gap=0.0065, rows=(0.3, -0.3)):
        """A flat sewn seam where d (metres, signed) is nought; `along` runs down it. Two rows of real stitches."""
        band = 1 - step(np.abs(d), wide * 0.42, wide * 0.5)
        self.high += band * lift
        edge = np.exp(-((np.abs(d) - wide * 0.55) / 0.0016) ** 2)
        self.occ *= 1 - 0.35 * edge
        self.shade(1 - 0.10 * edge)
        pull = np.exp(-(d / (wide * 1.7)) ** 2)  # the cloth puckers beside it
        self.high += 0.00045 * pull * np.sin(along * 2 * np.pi / 0.021 + 3 * np.sin(along * 17)) * (1 - 0.6 * band)
        for row in rows:
            self.stitch(d - row * wide, along, thread, gap)

    def stitch(self, d, along, thread, gap=0.0065, thick=0.0011):
        s = np.abs(np.mod(along / gap, 1.0) - 0.5) * 2
        on = (1 - step(np.abs(d), thick * 0.35, thick * 0.8)) * (1 - step(s, 0.62, 0.78))
        hole = np.exp(-(d / thick) ** 2) * step(s, 0.8, 0.95)
        self.high += on * 0.0007 - hole * 0.0005
        self.occ *= 1 - 0.4 * hole
        if thread is not None:
            self.col += (thread - self.col) * (on * 0.9)[..., None]

    def patch(self, x0, y0, wide, high, turn, colour, scan="linen", thread=None, lift=0.0011, frayed=True):
        c, s = np.cos(turn), np.sin(turn)
        u = (self.x - x0) * c + (self.y - y0) * s
        v = -(self.x - x0) * s + (self.y - y0) * c
        ragged = 0.009 * (self.cloud(0.02) - 0.5) + 0.004 * (self.cloud(0.005) - 0.5) + 0.02 * (self.cloud(0.12) - 0.5) if frayed else 0
        d = np.maximum(np.abs(u) - wide / 2, np.abs(v) - high / 2) + ragged
        near = np.abs(u) < wide, np.abs(v) < high
        if not (near[0] & near[1]).any():
            return
        m = 1 - step(d, -0.0006, 0.0006)
        tone, bump = self.scan(scan, u + 7.3, v + 3.1)
        self.dye(m, colour, tone)
        self.high = self.high * (1 - 0.6 * m) + m * (lift + 0.00025 * bump)
        rim = np.exp(-(d / 0.003) ** 2)
        self.occ *= 1 - 0.4 * rim * (1 - m)
        inner = np.abs(d + 0.008)
        run = np.where(np.abs(u) / wide > np.abs(v) / high, v, u)
        s2 = np.abs(np.mod(run / 0.011, 1.0) - 0.5) * 2
        on = (1 - step(inner, 0.0007, 0.0014)) * (1 - step(s2, 0.5, 0.7)) * m
        self.high += on * 0.0011
        if thread is not None:
            self.col += (thread - self.col) * (on * 0.95)[..., None]

    def save(self, out, slot, strength=1.0):
        gy, gx = np.gradient(self.high * strength * self.px)
        n = np.dstack([-gx, gy, np.ones_like(gx)])
        n /= np.linalg.norm(n, axis=2, keepdims=True)
        # The dark of the creases, from the height itself.
        small = Image.fromarray(self.high).resize((self.w // 8, self.h // 8), Image.BOX)
        soft = np.asarray(small.resize((self.w, self.h), Image.BICUBIC), F) - self.high
        occ = np.clip(self.occ * (1 - np.clip(soft * self.px * 0.10, 0, 0.45)), 0, 1)
        Image.fromarray((srgb(self.col) * 255 + 0.5).astype(np.uint8)).save(f"{out}/T_{slot}_BaseColor.png")
        Image.fromarray(((n * 0.5 + 0.5) * 255 + 0.5).astype(np.uint8)).save(f"{out}/T_{slot}_Normal.png")
        orm = np.dstack([occ, np.clip(self.rough, 0.04, 1), np.clip(self.metal, 0, 1)])
        Image.fromarray((orm * 255 + 0.5).astype(np.uint8)).save(f"{out}/T_{slot}_ORM.png")
        print(slot, self.col.shape, flush=True)


THREAD_PALE = hexc("d8ccb0")
THREAD_DARK = hexc("3a2f28")


def folds(s, every_x, every_y, deep=0.0011):
    """It lives folded in a bag: soft creases where it was folded."""
    for every, a, b in ((every_x, s.x, s.y), (every_y, s.y, s.x)):
        d = np.mod(a + every * 0.31 + 0.012 * np.sin(b * 2.3), every) - every / 2
        side = np.where(np.mod(np.floor((a + every * 0.31) / every), 2) > 0, 1.0, -1.0)
        k = np.exp(-(d / 0.006) ** 2) * (0.55 + 0.45 * s.cloud(0.5))
        s.high += side * deep * k
        s.shade(1 + 0.05 * k * side)


def crumple(s, amount, size=0.12):
    """Small sharp creases, as thin cloth has that was stuffed in a bag."""
    a = 0
    for k, m in ((1.0, size), (0.55, size * 0.45), (0.3, size * 0.2)):
        c = s.cloud(m)
        a = a + k * (1 - np.abs(2 * c - 1)) ** 3 * m
    s.high += a * amount


def cloth_sail(scans, out):
    """The cloth glider's sail: 3.9 m by 1.9 m of hand-woven strips from the first harvest, dyed with what grows, mended."""
    s = Sheet(scans, 3.9, 1.95, 4096, 2048, 5)
    tone, bump = s.scan("linen")
    flax, rust, blue = hexc("b9a27c"), hexc("9a5530"), hexc("4d6170")
    s.dye(np.ones_like(s.x), flax, tone, 1.6)
    s.high += bump * 0.00022
    strip = 0.39
    n = np.floor(s.x / strip).astype(int)
    for i in range(10):
        m = (n == i).astype(F)
        t, b = s.scan("linen", s.x + 0.137 * i, s.y + 0.211 * i, turn=False)
        base = {2: rust, 7: rust, 4: blue, 5: blue}.get(i, flax)
        k = 1 + s.rng.uniform(-0.13, 0.13)
        fade = 1 + 0.18 * (s.cloud(0.6) - 0.5) + 0.10 * (s.cloud(0.12) - 0.5)
        s.dye(m, base * k, t, 1.5)
        s.col *= (1 + (fade - 1) * m)[..., None]
        # the dye took unevenly: bands across the strip
        if base is not flax:
            s.shade(1 + m * 0.20 * (s.cloud(0.25) - 0.55))
    for i in range(1, 10):
        s.seam(s.x - i * strip + 0.003 * np.sin(s.y * 5 + i), s.y, 0.016, 0.0011, THREAD_PALE if i in (3, 8, 5) else THREAD_DARK, 0.009)
    # the sleeve for the front poles and the hem behind, both turned over a cord
    s.seam(s.y - 0.085, s.x, 0.014, 0.0012, THREAD_DARK, 0.010)
    s.high += 0.0035 * np.exp(-((s.y - 0.045) / 0.028) ** 2)
    s.seam(s.y - 1.905, s.x, 0.012, 0.0010, THREAD_DARK, 0.010)
    s.high += 0.0030 * np.exp(-((s.y - 1.928) / 0.010) ** 2)
    leather = hexc("5c3a20")
    for x in (0.10, 1.95, 3.80):
        s.patch(x, 0.06, 0.24, 0.17, 0, leather, "leather", THREAD_PALE, 0.0018, False)
    s.patch(1.95, 1.84, 0.22, 0.20, 0, leather, "leather", THREAD_PALE, 0.0018, False)
    s.patch(0.86, 1.22, 0.24, 0.19, 0.12, hexc("7d7a52"), "linen", THREAD_PALE)
    s.patch(2.93, 0.66, 0.17, 0.26, -0.2, hexc("a98657"), "linen", THREAD_DARK)
    s.patch(3.33, 1.43, 0.15, 0.13, 0.35, rust * 0.8, "linen", THREAD_PALE)
    s.patch(1.42, 0.52, 0.12, 0.14, -0.1, hexc("8c7c66"), "linen", THREAD_DARK)
    # a darn: a small tear drawn together with a zigzag
    t = s.y - 1.05
    d = s.x - 2.42 - 0.02 * np.sin(t * 9)
    inside = (np.abs(t) < 0.12).astype(F)
    s.high -= 0.0012 * inside * np.exp(-(d / 0.002) ** 2)
    z = np.abs(np.mod(t / 0.018, 1) - 0.5) * 2
    s.stitch((d - (z - 0.5) * 0.026) * 0.55, t * 0 + 0.25, THREAD_PALE, 1.0, 0.0012)
    folds(s, 0.55, 0.47)
    crumple(s, 0.007)
    # weather with a cause: rain runs back to the hem and dries there; hands and earth soil the middle behind
    damp = step(s.y, 1.45, 1.93) * step(s.cloud(0.22), 0.42, 0.75)
    ring = np.exp(-((s.cloud(0.35) - 0.5) / 0.03) ** 2) * step(s.y, 1.2, 1.8)
    s.shade(1 - 0.20 * damp - 0.14 * ring)
    soil = np.exp(-((s.x - 1.95) / 0.30) ** 2) * step(s.y, 1.0, 1.8) * s.cloud(0.10)
    s.col += (hexc("4a3a28") - s.col) * (0.35 * soil)[..., None]
    s.rough[:] = 0.88 - 0.06 * s.cloud(0.3) + 0.04 * np.clip(bump, -1, 1)
    s.save(out, "GL_ClothSail")


def ripstop(s, x, y, cell=0.0065):
    a = np.abs(np.mod(x / cell, 1) - 0.5) * 2
    b = np.abs(np.mod(y / cell, 1) - 0.5) * 2
    return np.maximum(step(a, 0.78, 0.92), step(b, 0.78, 0.92))


def nylon(s, colours, panel, name):
    """Thin coated cloth: a fine weave, a raised grid of stronger threads, a soft shine that differs from panel to panel."""
    tone, bump = s.scan("poplin")
    grey = tone.mean(2, keepdims=True).repeat(3, 2)
    lo = panel.min()
    for i in range(lo, panel.max() + 1):
        m = (panel == i).astype(F)
        c = colours[(i - lo) % len(colours)] * (1 + s.rng.uniform(-0.05, 0.05))
        s.dye(m, c, grey, 2.0)
        s.rough += m * s.rng.uniform(-0.05, 0.05)
    grid = ripstop(s, s.x, s.y)
    s.high += bump * 0.00006 + grid * 0.00016
    s.shade(1 + 0.10 * grid - 0.03)
    s.shade(1 + 0.12 * (s.cloud(0.8) - 0.5) + 0.06 * (s.cloud(0.15) - 0.5))
    s.rough += 0.10 * (s.cloud(0.4) - 0.5) - 0.05 * grid


def delta_sail(scans, out):
    """The delta glider's sail: 6.6 m by 2.4 m of tight sailcloth in long panels from the nose, a dark front edge, batten pockets."""
    s = Sheet(scans, 6.6, 2.475, 4096, 1536, 11)
    s.rough[:] = 0.46
    mid = 3.3
    ax = np.abs(s.x - mid)
    # panels run out from the nose, as sails are cut
    fan = s.y + 0.16 * ax
    panel = np.clip(np.floor(fan / 0.42), 0, 6).astype(int)
    pale, ash, ochre, char = hexc("c9c4b6"), hexc("b4b0a4"), hexc("b0671f"), hexc("2b2d2f")
    nylon(s, [char, pale, ochre, ash, pale, ash, pale], panel, "delta")
    for i in range(1, 7):
        s.seam(fan - i * 0.42, s.x, 0.014, 0.0006, THREAD_PALE if i == 1 else hexc("8a8578"), 0.005)
    # batten pockets: long low ridges from front to back, closed with a strap
    for k in range(-5, 6):
        x = mid + k * 0.56
        d = s.x - x
        tube = np.clip(1 - (d / 0.016) ** 2, 0, 1) ** 0.5 * step(s.y, 0.12, 0.16)
        s.high += tube * 0.0045
        for e in (-0.021, 0.021):
            s.stitch(d - e, s.y, hexc("8a8578"), 0.005)
        strap = ((np.abs(d) < 0.019) & (np.abs(s.y - 2.36) < 0.05)).astype(F)
        s.col += (char - s.col) * strap[..., None]
        s.high += strap * 0.0012
    s.seam(s.y - 0.11, s.x, 0.016, 0.0009, hexc("8a8578"), 0.005)
    s.seam(s.y - 2.43, s.x, 0.012, 0.0008, hexc("8a8578"), 0.005)
    for x in (0.12, mid, 6.48):
        s.patch(x, 0.09, 0.34, 0.2, 0, char * 1.3, "poplin", hexc("8a8578"), 0.0009, False)
        s.patch(x, 2.33, 0.26, 0.2, 0, char * 1.3, "poplin", hexc("8a8578"), 0.0009, False)
    # a mended tear and a second patch, in sail tape
    s.patch(5.1, 1.35, 0.30, 0.05, 0.3, hexc("d2cdbf"), "poplin", None, 0.0004, False)
    s.patch(1.72, 1.74, 0.16, 0.16, 0.05, hexc("8d897d"), "poplin", hexc("4a473f"), 0.0008, False)
    folds(s, 0.62, 0.60, 0.0007)
    crumple(s, 0.0022, 0.2)
    rub = step(s.cloud(0.12), 0.62, 0.8) * np.exp(-((s.y - 0.05) / 0.07) ** 2)  # the front edge is dragged over rock
    s.col += (hexc("8b8a86") - s.col) * (0.5 * rub)[..., None]
    s.rough += 0.2 * rub
    run = step(s.y, 1.2, 2.4) * step(s.cloud(0.07), 0.6, 0.9) * step(s.cloud(0.5), 0.45, 0.8)
    s.shade(1 - 0.12 * run)
    s.save(out, "GL_DeltaSail")


def wing_canopy(scans, out):
    """The wing canopy: a strip 8 m along and 5 m round each rib (top 0 to 0.5 of the height, front edge there, then the belly)."""
    s = Sheet(scans, 8.0, 5.0, 4096, 2560, 23)
    s.rough[:] = 0.5
    cells = 24
    cell = 8.0 / cells
    k = np.floor(s.x / cell).astype(int)
    red, pale, dark = hexc("8e2f20"), hexc("cfc6b2"), hexc("33302f")
    side = np.minimum(k, cells - 1 - k)
    kind = np.where(side < 3, 2, np.where((side >= 7) & (side < 9), 1, 0))
    kind = np.where((s.y > 2.7), np.where(side < 3, 2, 1), kind)       # the belly is pale
    kind = np.where((s.y > 2.25) & (s.y < 2.7), 2, kind)               # a stiff dark front
    nylon(s, [red, pale, dark], kind.astype(int), "canopy")
    s.shade(1 + 0.07 * (np.sin(k * 12.9898) * 43758.5453 % 1 - 0.5))
    for i in range(1, cells):
        d = s.x - i * cell
        s.seam(d, s.y, 0.010, 0.0006, hexc("7c7468"), 0.004, rows=(0.0,))
        # the cloth puckers from every rib
        s.high += 0.0013 * np.exp(-(np.abs(d) / 0.055)) * np.sin(s.y * 2 * np.pi / 0.075 + 5 * np.sin(s.y * 3.1 + i) + i)
    for y in (0.62, 1.30, 2.25, 2.70, 3.55, 4.25):
        s.seam(s.y - y, s.x, 0.010, 0.0005, hexc("7c7468"), 0.004, rows=(0.0,))
    for i in range(1, cells):  # where the lines are sewn on
        for y in (2.9, 3.55, 4.25, 4.85):
            m = np.exp(-(((s.x - i * cell) / 0.022) ** 4 + ((s.y - y) / 0.030) ** 4))
            s.col += (dark - s.col) * (0.8 * m)[..., None]
            s.high += 0.0009 * m
    s.patch(5.35, 1.02, 0.16, 0.12, 0.1, hexc("a34431"), "poplin", None, 0.0004, False)
    s.patch(2.2, 3.1, 0.2, 0.09, -0.3, hexc("b9b1a0"), "poplin", None, 0.0004, False)
    folds(s, 0.66, 0.5, 0.0008)
    crumple(s, 0.0042, 0.10)
    low = step(s.y, 4.4, 5.0) * step(s.cloud(0.2), 0.45, 0.8)  # the back edge lies on the ground after every landing
    s.col += (hexc("6d5b43") - s.col) * (0.28 * low)[..., None]
    s.save(out, "GL_WingCanopy")


def round_canopy(scans, out):
    """The round parachute, flat from above: 28 gores, a vent, four rings of panels, sage and sand as an army sews them."""
    s = Sheet(scans, 6.9, 6.9, 4096, 4096, 31)
    s.rough[:] = 0.55
    cx = s.x - 3.45
    cy = s.y - 3.45
    r = np.hypot(cx, cy)
    a = np.arctan2(cy, cx) / (2 * np.pi) * 28
    gore = np.floor(np.mod(a, 28)).astype(int)
    ring = np.floor(np.maximum(0, r - 0.25) / 0.78).astype(int)
    sage, drab, sand = hexc("5d6348"), hexc("6f7050"), hexc("988c69")
    kind = np.where(np.mod(gore, 7) == 3, 2, np.mod(gore + ring, 2))
    nylon(s, [sage, drab, sand], kind, "round")
    s.shade(1 + 0.10 * (np.abs(np.sin((gore * 7 + ring) * 12.9898) * 43758.5453) % 1 - 0.5))
    off = (np.mod(a, 1) - 0.5)
    d = (0.5 - np.abs(off)) * np.sign(off) * 2 * np.pi * np.maximum(r, 0.05) / 28
    s.seam(d, r, 0.014, 0.0009, hexc("3a3d2c"), 0.006)
    s.high += 0.0016 * np.exp(-np.abs(d) / 0.05) * np.sin(r * 2 * np.pi / 0.085 + gore * 1.7 + 4 * np.sin(r * 3 + gore))
    for i in range(1, 5):
        s.seam(r - 0.25 - i * 0.78, a * 0.22 * np.maximum(r, 0.1), 0.012, 0.0007, hexc("3a3d2c"), 0.006)
    s.high += 0.004 * np.exp(-((r - 3.385) / 0.012) ** 2)  # the skirt's tape
    tape = np.exp(-((r - 3.385) / 0.022) ** 6) + np.exp(-((r - 0.26) / 0.022) ** 6)
    s.col += (hexc("a39a78") - s.col) * (0.85 * np.clip(tape, 0, 1))[..., None]
    folds(s, 0.9, 0.9, 0.0008)
    crumple(s, 0.0045, 0.11)
    dirt = step(r, 2.7, 3.4) * step(s.cloud(0.25), 0.5, 0.85)
    s.col += (hexc("5e4c36") - s.col) * (0.25 * dirt)[..., None]
    s.save(out, "GL_RoundCanopy")


def small(scans, out):
    """What the frames, ropes and packs are made of: tiling, at their real size."""
    # 0.5 m of honey-brown pole, along y; 0.125 m round
    s = Sheet(scans, 0.25, 0.5, 1024, 2048, 41)
    tone, bump = s.scan("bamboo", s.x * 1.0, s.y, metres=0.5)
    grey = tone.mean(2, keepdims=True)
    warm = 0.55 * grey + 0.45 * tone * np.array([1.0, 0.98, 1.1], F)
    s.dye(np.ones_like(s.x), hexc("9c7443"), warm, 1.5)
    grain = np.asarray(Image.fromarray(s.rng.random((8, 300)).astype(F)).resize((s.w, s.h), Image.BICUBIC), F)
    s.shade(0.82 + 0.36 * grain)
    s.high += bump * 0.0005 + grain * 0.00025
    s.col += (hexc("4a3017") - s.col) * (0.45 * step(s.cloud(0.05), 0.6, 0.95))[..., None]
    s.rough[:] = 0.55 + 0.22 * grain
    s.save(out, "GL_Pole")
    s = Sheet(scans, 0.08, 0.08, 1024, 1024, 43)
    tone, bump = s.scan("rope")
    s.dye(np.ones_like(s.x), hexc("a48a5c"), tone, 1.2)
    s.high += bump * 0.0012
    s.shade(1 + 0.25 * (s.cloud(0.03) - 0.5))
    s.rough[:] = 0.92
    s.save(out, "GL_Rope")
    # drawn tube, dull anodised, scratched along
    s = Sheet(scans, 0.3, 0.3, 1024, 1024, 47)
    tone, bump = s.scan("alu", turn=True)
    s.dye(np.ones_like(s.x), hexc("8d9094"), tone, 1.8)
    s.shade(1 + 0.18 * (s.cloud(0.08) - 0.5))
    s.high += bump * 0.00007
    scratch = step(np.asarray(Image.fromarray(s.rng.random((7, 512)).astype(F)).resize((s.w, s.h), Image.BICUBIC), F), 0.86, 0.95)
    s.shade(1 + 0.35 * scratch)
    s.high -= scratch * 0.00012
    s.rough[:] = 0.36 + 0.16 * s.cloud(0.05) - 0.1 * scratch
    s.metal[:] = 0.95
    s.save(out, "GL_Tube")
    # carbon composite under clear resin
    s = Sheet(scans, 0.2, 0.2, 1024, 1024, 53)
    tone, bump = s.scan("carbon")
    s.dye(np.ones_like(s.x), hexc("26282b"), tone, 1.3)
    s.high += bump * 0.00006
    s.rough[:] = 0.30 + 0.18 * s.cloud(0.04)
    s.col += (hexc("6a6b6c") - s.col) * (0.18 * step(s.cloud(0.006), 0.8, 0.97))[..., None]
    s.save(out, "GL_Carbon")
    # webbing 48 mm wide across the picture, woven ribs, a row of stitches either side
    s = Sheet(scans, 0.048, 0.192, 512, 2048, 59)
    rib = np.sin(s.y * 2 * np.pi / 0.0021 + (np.mod(np.floor(s.x / 0.0016), 2)) * np.pi)
    s.dye(np.ones_like(s.x), hexc("4b4a3c"), 1 + 0.35 * rib[..., None].repeat(3, 2), 1.0)
    s.high += rib * 0.00022 + 0.0008 * (1 - step(np.abs(s.x - 0.024), 0.019, 0.023))
    for x in (0.006, 0.042):
        s.stitch(s.x - x, s.y, hexc("9b9372"), 0.004, 0.0009)
    s.shade(1 + 0.2 * (s.cloud(0.02) - 0.5))
    s.rough[:] = 0.85
    s.save(out, "GL_Web", 0.8)
    # pack cloth: heavy canvas in olive, with folds
    s = Sheet(scans, 0.8, 0.8, 2048, 2048, 61)
    tone, bump = s.scan("linen", metres=0.21)
    s.dye(np.ones_like(s.x), hexc("5b5a43"), tone.mean(2, keepdims=True).repeat(3, 2), 1.7)
    s.high += bump * 0.0003
    crumple(s, 0.010, 0.09)
    s.shade(1 + 0.22 * (s.cloud(0.12) - 0.5) + 0.12 * (s.cloud(0.03) - 0.5))
    s.col += (hexc("8a7a59") - s.col) * (0.35 * step(s.cloud(0.06), 0.62, 0.95))[..., None]
    for y in (0.2, 0.6):
        s.seam(s.y - y, s.x, 0.014, 0.0009, hexc("9b9372"), 0.006)
    s.rough[:] = 0.88
    s.save(out, "GL_Pack")
    # leather grip binding, wound round
    s = Sheet(scans, 0.25, 0.25, 1024, 1024, 67)
    tone, bump = s.scan("leather", metres=0.4)
    s.dye(np.ones_like(s.x), hexc("5c3a20"), tone, 1.2)
    w = np.mod(s.y / 0.025 + s.x * 4, 1)
    s.high += bump * 0.0004 + 0.0022 * np.clip(1 - np.abs(w - 0.5) * 2.1, 0, 1) ** 0.5
    s.occ *= 1 - 0.5 * np.exp(-(np.minimum(w, 1 - w) / 0.05) ** 2)
    s.shade(1 - 0.35 * np.exp(-(np.minimum(w, 1 - w) / 0.05) ** 2) + 0.2 * (s.cloud(0.04) - 0.5))
    s.rough[:] = 0.62
    s.save(out, "GL_Leather")


ALL = {"cloth": cloth_sail, "delta": delta_sail, "canopy": wing_canopy, "round": round_canopy, "small": small}

if __name__ == "__main__":
    os.makedirs(sys.argv[2], exist_ok=True)
    for name in sys.argv[3:] or list(ALL):
        ALL[name](sys.argv[1], sys.argv[2])
