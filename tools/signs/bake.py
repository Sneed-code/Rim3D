"""Bakes shop sign faces and street paint (graffiti, posters, notices, stickers, paint-overs) into textures.

    python tools/signs/bake.py dressing.json OUT_DIR [--fonts DIR]

`dressing.json` is what `simrun --shopfronts` writes (docs/design/shop-fronts.md). For every sign it writes
`sign_<frontage>_<n>_c.png` (RGBA colour) and, for lit kinds, `sign_<frontage>_<n>_e.png` (what glows, greyscale);
paper lanterns get one texture per letter (`..._g<i>_c.png`). For every paint item it writes
`paint_<frontage>_<n>.png` (RGBA decal, transparent round the paint). It writes `bake.json` listing them all.

The same rules can bake the game's sign atlases later (Unreal side); for now tools/signs/preview.py uses them for
textured Cycles street renders. Needs Pillow and numpy. Deterministic: every random choice is seeded from the
item's own seed.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONT_DIR = os.environ.get("RIM3D_FONTS", os.path.join(HERE, "..", "..", "assets", "raw", "fonts"))
FONT_FILES = json.load(open(os.path.join(HERE, "fonts.json")))["fonts"]
_font_cache = {}

SIGN_PX_PER_M = 220
PAINT_PX_PER_M = 240
MAX_PX = 1400


def hex_rgb(h, default=(128, 128, 128)):
    if not h or not h.startswith("#") or len(h) != 7:
        return default
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


def font(name, size):
    size = max(6, int(size))
    key = (name, size)
    if key not in _font_cache:
        entry = FONT_FILES.get(name) or FONT_FILES["BebasNeue"]
        _font_cache[key] = ImageFont.truetype(os.path.join(FONT_DIR, entry["file"]), size)
    return _font_cache[key]


def noise(w, h, scale, rng, octaves=3):
    """Smooth value noise in 0..1, w x h, features about `scale` pixels."""
    out = np.zeros((h, w), np.float32)
    amp, total = 1.0, 0.0
    for o in range(octaves):
        s = max(1.0, scale / (2 ** o))
        gw, gh = max(2, int(w / s) + 2), max(2, int(h / s) + 2)
        grid = Image.fromarray((rng.random((gh, gw)) * 255).astype(np.uint8))
        out += amp * np.asarray(grid.resize((w, h), Image.BICUBIC), np.float32) / 255.0
        total += amp
        amp *= 0.5
    return np.clip(out / total, 0, 1)


def text_mask(lines, font_name, w, h, vertical=False, margin=0.1, line_gap=0.15, stroke=0, align_rng=None):
    """White text on black, as large as fits the box. Returns an L image."""
    img = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(img)
    lines = [l for l in lines if l] or [" "]
    if vertical:
        letters = [c for c in lines[0] if c != " "][:12] or ["?"]
        n = len(letters)
        cell = (h * (1 - 2 * margin)) / n
        size = int(min(cell * 0.95, w * (1 - 2 * margin) * 1.1))
        for _ in range(30):
            f = font(font_name, size)
            widest = max(d.textbbox((0, 0), c, font=f, stroke_width=stroke)[2] for c in letters)
            if widest <= w * (1 - 2 * margin) or size < 8:
                break
            size = int(size * 0.92)
        f = font(font_name, size)
        top = h * margin + cell * 0.5
        for i, c in enumerate(letters):
            d.text((w / 2, top + i * cell), c, font=f, fill=255, anchor="mm", stroke_width=stroke, stroke_fill=255)
        return img
    # Horizontal: first line big, the rest at 55%.
    weights = [1.0] + [0.55] * (len(lines) - 1)
    total = sum(weights) + line_gap * (len(lines) - 1)
    avail_h = h * (1 - 2 * margin)
    avail_w = w * (1 - 2 * margin)
    unit = avail_h / total
    sizes = []
    for line, wt in zip(lines, weights):
        size = int(unit * wt * 1.25)
        for _ in range(40):
            f = font(font_name, size)
            bb = d.textbbox((0, 0), line, font=f, stroke_width=stroke)
            if (bb[2] - bb[0] <= avail_w and bb[3] - bb[1] <= unit * wt * 1.05) or size < 7:
                break
            size = int(size * 0.92)
        sizes.append(size)
    # Keep secondary lines smaller than the first.
    for i in range(1, len(sizes)):
        sizes[i] = min(sizes[i], int(sizes[0] * 0.7))
    heights = [unit * wt for wt in weights]
    y = h * margin + (avail_h - (sum(heights) + unit * line_gap * (len(lines) - 1))) / 2
    for line, size, lh in zip(lines, sizes, heights):
        f = font(font_name, size)
        d.text((w / 2, y + lh / 2), line, font=f, fill=255, anchor="mm", stroke_width=stroke, stroke_fill=255)
        y += lh + unit * line_gap
    return img


def rgba_from(mask, rgb, alpha=1.0):
    a = (np.asarray(mask, np.float32) * alpha).clip(0, 255).astype(np.uint8)
    arr = np.zeros(a.shape + (4,), np.uint8)
    arr[..., 0], arr[..., 1], arr[..., 2] = rgb
    arr[..., 3] = a
    return Image.fromarray(arr, "RGBA")


def over(dst, src):
    return Image.alpha_composite(dst, src)


def grime(img, wear, rng, rust=False):
    """Darkens and stains a sign face by its wear: dirt from the top, rust bleeding from the edges, faded colour."""
    w, h = img.size
    arr = np.asarray(img.convert("RGBA"), np.float32)
    n = noise(w, h, max(w, h) / 6, rng)
    fine = noise(w, h, 6, rng, 2)
    yy = np.linspace(0, 1, h, dtype=np.float32)[:, None]
    dirt = (wear * (0.25 + 0.45 * n) * (1.0 - 0.6 * yy) + wear * 0.25 * fine).clip(0, 0.85)
    rgb = arr[..., :3]
    grey = rgb.mean(axis=2, keepdims=True)
    rgb = rgb * (1 - 0.35 * wear) + grey * (0.35 * wear)  # sun fade
    rgb = rgb * (1 - dirt[..., None]) + np.array([52, 44, 36], np.float32) * dirt[..., None]
    if rust and wear > 0.35:
        edge = np.minimum.reduce([np.arange(w)[None, :] + 0 * yy, (w - 1 - np.arange(w))[None, :] + 0 * yy,
                                  np.arange(h)[:, None] + 0 * np.arange(w)[None, :],
                                  (h - 1 - np.arange(h))[:, None] + 0 * np.arange(w)[None, :]]).astype(np.float32)
        streak = noise(w, h, 12, rng, 2) * np.exp(-edge / (6 + 30 * wear))
        rr = (streak * (wear - 0.3) * 2.2).clip(0, 0.9)[..., None]
        rgb = rgb * (1 - rr) + np.array([120, 58, 26], np.float32) * rr
    # Peeling: small chips down to primer.
    if wear > 0.55:
        chips = (noise(w, h, 9, rng, 2) > 1.0 - (wear - 0.55) * 0.5)[..., None]
        rgb = np.where(chips, np.array([170, 160, 146], np.float32), rgb)
    arr[..., :3] = rgb
    return Image.fromarray(arr.clip(0, 255).astype(np.uint8), "RGBA")


def bake_sign(sign, fid, idx, out_dir, out_list):
    rng = np.random.default_rng(sign["seed"])
    style, light = sign["style"], sign["light"]
    w = max(16, min(MAX_PX, int(sign["w"] * SIGN_PX_PER_M)))
    h = max(16, min(MAX_PX, int(sign["h"] * SIGN_PX_PER_M)))
    fg, bg = hex_rgb(sign["fg"], (240, 240, 240)), hex_rgb(sign["bg"], None) if sign["bg"] else None
    lines, fname, wear = sign["lines"], sign["font"], sign["wear"]
    vertical = sign.get("vertical", False)
    base = f"sign_{fid}_{idx}"
    entry = {"frontage": fid, "index": idx, "style": style}

    if style == "PaperLanterns":
        letters = [c for c in (lines[0] if lines else "") if c != " "][:10]
        files = []
        lw, lh = 256, 320
        for gi, c in enumerate(letters):
            paper = np.full((lh, lw, 4), 255, np.uint8)
            col = np.array(hex_rgb(sign["bg"], (200, 40, 30)), np.float32)
            ribs = (np.sin(np.linspace(0, 18 * math.pi, lh))[:, None] * 0.5 + 0.5) * 0.12
            n = noise(lw, lh, 30, rng)[..., None]
            paper[..., :3] = (col * (0.82 + 0.18 * n) * (1 - ribs[..., None])).clip(0, 255)
            img = Image.fromarray(paper, "RGBA")
            m = text_mask([c], fname, lw, lh, margin=0.22)
            img = over(img, rgba_from(m, fg))
            img = grime(img, wear * 0.6, rng)
            p = f"{base}_g{gi}_c.png"
            img.save(os.path.join(out_dir, p))
            files.append(p)
        entry["glyphs"] = files
        out_list.append(entry)
        return

    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    emis = None
    bgk = sign["background"]
    if style == "BrassPlaque":
        g = np.linspace(0.75, 1.1, w)[None, :] * (0.9 + 0.2 * noise(w, h, 40, rng))
        arr = np.zeros((h, w, 4), np.float32)
        arr[..., :3] = np.array([176, 141, 87], np.float32)[None, None] * g[..., None]
        arr[..., 3] = 255
        img = Image.fromarray(arr.clip(0, 255).astype(np.uint8), "RGBA")
        d = ImageDraw.Draw(img)
        b = max(3, int(min(w, h) * 0.04))
        d.rectangle([b, b, w - b, h - b], outline=(96, 70, 34, 255), width=max(2, b // 2))
        m = text_mask(lines, fname, w, h, margin=0.16)
        img = over(img, rgba_from(m, (40, 30, 18)))
        img = grime(img, wear * 0.5, rng)
    elif bg is not None and bgk != "none":
        arr = np.zeros((h, w, 4), np.uint8)
        arr[..., :3] = bg
        arr[..., 3] = 255
        if bgk == "cloth":
            weave = (np.sin(np.arange(w) * 1.7)[None, :] * np.sin(np.arange(h) * 1.7)[:, None]) * 10
            arr[..., :3] = (arr[..., :3].astype(np.float32) + weave[..., None]).clip(0, 255).astype(np.uint8)
        elif bgk == "scrap":
            grain = noise(w, h, 3, rng, 2)[..., None] * 40 - 20 + (noise(w, h, 80, rng)[..., None] * 30 - 15)
            arr[..., :3] = (arr[..., :3].astype(np.float32) + grain).clip(0, 255).astype(np.uint8)
        elif bgk == "chalk":
            smear = noise(w, h, 25, rng)[..., None] * 30
            arr[..., :3] = (arr[..., :3].astype(np.float32) + smear).clip(0, 255).astype(np.uint8)
        img = Image.fromarray(arr, "RGBA")
        d = ImageDraw.Draw(img)
        trim = hex_rgb(sign["fg"])
        if bgk in ("palette",) and style not in ("LedTicker",):
            b = max(3, int(min(w, h) * 0.05))
            d.rectangle([b, b, w - 1 - b, h - 1 - b], outline=trim + (255,), width=max(2, b // 2))
        if style == "LedTicker":
            # Dot matrix: text drawn at dot resolution, each dot a round LED.
            rows = 14
            pitch = max(3, h // rows)
            cols = w // pitch
            small = text_mask(lines[:1], fname, cols, rows, margin=0.08)
            sm = np.asarray(small) > 90
            dots = Image.new("L", (w, h), 0)
            dd = ImageDraw.Draw(dots)
            for yy in range(rows):
                for xx in range(cols):
                    if sm[yy, xx]:
                        cx, cy = xx * pitch + pitch / 2, yy * pitch + pitch / 2
                        dd.ellipse([cx - pitch * 0.36, cy - pitch * 0.36, cx + pitch * 0.36, cy + pitch * 0.36], fill=255)
            img = over(img, rgba_from(dots, fg))
            emis = dots
        else:
            if bgk == "chalk":
                m = text_mask(lines, fname, w, h, margin=0.12, line_gap=0.3)
                rough = noise(w, h, 2, rng, 1)
                m = Image.fromarray((np.asarray(m, np.float32) * (0.6 + 0.4 * rough)).astype(np.uint8))
            else:
                m = text_mask(lines, fname, w, h, vertical=vertical, margin=0.12 if not vertical else 0.08)
            # Painted signs get a drop shadow / outline in the trim colour now and then.
            if bgk == "palette" and (sign["seed"] % 3 == 0):
                sh = ImageChops.offset(m, max(1, w // 160), max(1, h // 50))
                img = over(img, rgba_from(sh, (0, 0, 0), 0.45))
            img = over(img, rgba_from(m, fg))
            if style == "BulbMarquee":
                bulbs = Image.new("L", (w, h), 0)
                bd = ImageDraw.Draw(bulbs)
                step = max(10, int(h * 0.14))
                r = step * 0.28
                pts = [(x, step * 0.5) for x in np.arange(step * 0.5, w, step)] + \
                      [(x, h - step * 0.5) for x in np.arange(step * 0.5, w, step)] + \
                      [(step * 0.5, y) for y in np.arange(step * 1.5, h - step, step)] + \
                      [(w - step * 0.5, y) for y in np.arange(step * 1.5, h - step, step)]
                dead = set(rng.choice(len(pts), size=min(len(pts), sign["deadLetters"] * 4), replace=False)) if pts else set()
                for i, (x, y) in enumerate(pts):
                    if i not in dead:
                        bd.ellipse([x - r, y - r, x + r, y + r], fill=255)
                img = over(img, rgba_from(bulbs, (255, 226, 160)))
                emis = bulbs
            elif light == "backlit":
                # The whole acrylic face glows; letters brighter; a failing tube leaves a dark band.
                e = np.full((h, w), 120, np.float32) + np.asarray(m, np.float32) * 0.53
                if sign["flicker"] > 0.6:
                    band = int(rng.integers(0, max(1, h - h // 4)))
                    e[band:band + h // 5, :] *= 0.25
                emis = Image.fromarray(e.clip(0, 255).astype(np.uint8))
            elif light == "spot":
                emis = None
        img = grime(img, wear, rng, rust=bgk in ("palette", "paint") and style in ("BladeEnamel", "FasciaPanel", "PaintedWall", "FadedFascia"))
        if bgk == "paint":
            # Painted straight on the wall: let the wall show through worn paint.
            a = np.asarray(img, np.float32)
            n = noise(w, h, 14, rng)
            a[..., 3] *= (n > wear * 0.55).astype(np.float32) * (1 - 0.35 * wear)
            img = Image.fromarray(a.clip(0, 255).astype(np.uint8), "RGBA")
    else:
        # Letters only: neon tubes, raised letters, window vinyl, awning print.
        stroke = 0
        m = text_mask(lines, fname, w, h, vertical=vertical, margin=0.1, stroke=stroke)
        if light == "neon":
            core = m.filter(ImageFilter.MinFilter(3)) if min(w, h) > 60 else m
            glow = m.filter(ImageFilter.GaussianBlur(max(2, h // 18)))
            img = over(img, rgba_from(glow, fg, 0.55))
            img = over(img, rgba_from(m, fg))
            hot = tuple(int(c * 0.35 + 255 * 0.65) for c in fg)
            img = over(img, rgba_from(core, hot))
            e = np.maximum(np.asarray(m, np.float32), np.asarray(glow, np.float32) * 0.6)
            if sign["deadLetters"]:
                # A dead stretch of tube: dark across a slice of the word.
                cols = np.where(np.asarray(m).max(axis=0) > 0)[0]
                if len(cols):
                    a = int(rng.choice(cols))
                    span = max(6, w // 10)
                    e[:, a:a + span] = 0
                    arr = np.asarray(img).copy()
                    arr[:, a:a + span, :3] = (arr[:, a:a + span, :3] * 0.3).astype(np.uint8)
                    img = Image.fromarray(arr, "RGBA")
            emis = Image.fromarray(e.clip(0, 255).astype(np.uint8))
        elif light == "halo":
            sh = m.filter(ImageFilter.GaussianBlur(max(2, h // 25)))
            img = over(img, rgba_from(sh, (0, 0, 0), 0.5))
            img = over(img, rgba_from(m, fg))
            emis = Image.fromarray((np.asarray(m, np.float32) * 0.7).astype(np.uint8))
        else:
            img = over(img, rgba_from(m, fg))
            img = grime(img, wear * 0.7, rng)
            a = np.asarray(img, np.float32)
            n = noise(w, h, 10, rng)
            a[..., 3] *= (n > wear * 0.4).astype(np.float32)
            img = Image.fromarray(a.clip(0, 255).astype(np.uint8), "RGBA")
    img.save(os.path.join(out_dir, base + "_c.png"))
    entry["colour"] = base + "_c.png"
    if emis is not None and light not in ("none", "spot"):
        emis.save(os.path.join(out_dir, base + "_e.png"))
        entry["emission"] = base + "_e.png"
    out_list.append(entry)


# --- street paint ---------------------------------------------------------------------------------------------------


def spray(mask, rng, softness):
    """Spray-can edge: a soft overspray halo and speckle round a hard core."""
    w, h = mask.size
    blur = np.asarray(mask.filter(ImageFilter.GaussianBlur(softness)), np.float32)
    speck = (rng.random((h, w)) < 0.35).astype(np.float32)
    core = np.asarray(mask, np.float32)
    return Image.fromarray(np.maximum(core, blur * 0.35 * speck).clip(0, 255).astype(np.uint8))


def drips(mask, rng, count, max_len, width):
    """Paint runs from the bottom edge of the paint."""
    w, h = mask.size
    a = np.asarray(mask) > 128
    out = mask.copy()
    d = ImageDraw.Draw(out)
    cols = np.where(a.any(axis=0))[0]
    if not len(cols):
        return out
    for _ in range(count):
        x = int(rng.choice(cols))
        ys = np.where(a[:, x])[0]
        y0 = int(ys.max())
        length = int(rng.uniform(0.2, 1.0) * max_len)
        y1 = min(h - 2, y0 + length)
        d.line([(x, y0), (x, y1)], fill=255, width=width)
        d.ellipse([x - width * 0.7, y1 - width * 0.7, x + width * 0.7, y1 + width * 0.7], fill=255)
    return out


def age_paint(img, age, rng, flat=False):
    w, h = img.size
    a = np.asarray(img, np.float32)
    if age > 0:
        n = noise(w, h, 8 if not flat else 20, rng, 2)
        erosion = (n > age * 0.55).astype(np.float32) if not flat else 1.0
        a[..., 3] *= erosion * (1 - 0.6 * age)
        grey = a[..., :3].mean(axis=2, keepdims=True)
        a[..., :3] = a[..., :3] * (1 - 0.35 * age) + grey * 0.35 * age
    return Image.fromarray(a.clip(0, 255).astype(np.uint8), "RGBA")


def paper_sheet(w, h, colour, rng, torn):
    arr = np.zeros((h, w, 4), np.float32)
    n = noise(w, h, 40, rng)
    arr[..., :3] = np.array(colour, np.float32) * (0.9 + 0.1 * n[..., None])
    edge = noise(w, h, 6, rng, 2)
    x = np.arange(w)[None, :]
    y = np.arange(h)[:, None]
    dist = np.minimum.reduce([x + 0 * y, w - 1 - x + 0 * y, y + 0 * x, h - 1 - y + 0 * x]).astype(np.float32)
    alpha = (dist > edge * (2 + torn * 16)).astype(np.float32)
    if torn > 0.55:
        # A torn-off corner or strip on older sheets.
        holes = noise(w, h, max(w, h) / 2, rng) > 1.0 - (torn - 0.55) * 0.5
        alpha *= ~holes
    arr[..., 3] = alpha * 255
    return Image.fromarray(arr.clip(0, 255).astype(np.uint8), "RGBA")


def bake_paint(p, fid, idx, out_dir, out_list):
    rng = np.random.default_rng(p["seed"])
    w = max(12, min(MAX_PX, int(p["w"] * PAINT_PX_PER_M)))
    h = max(12, min(MAX_PX, int(p["h"] * PAINT_PX_PER_M)))
    kind, cols, fname = p["kind"], [hex_rgb(c) for c in p["colours"]] or [(20, 20, 20)], p["font"]
    text = p["text"] or ""
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    if kind in ("Tag", "Scratch"):
        m = text_mask([text], fname, w, h, margin=0.06, stroke=max(0, h // 60) if kind == "Tag" else 0)
        if p["drips"]:
            m = drips(m, rng, int(rng.integers(2, 6)), h * 0.5, max(1, h // 45))
        if kind == "Tag":
            m = spray(m, rng, max(1.5, h / 40))
            img = over(img, rgba_from(m, cols[0]))
        else:
            thin = m.filter(ImageFilter.FIND_EDGES)
            img = over(img, rgba_from(thin, cols[0], 0.8))
    elif kind == "ThrowUp":
        sw = max(2, h // 12)
        outline = text_mask([text], fname, w, h, margin=0.1, stroke=sw)
        fill = text_mask([text], fname, w, h, margin=0.1)
        shadow = ImageChops.offset(outline, sw, sw)
        img = over(img, rgba_from(spray(shadow, rng, 2), (15, 15, 15), 0.6))
        img = over(img, rgba_from(spray(outline, rng, 2), cols[2] if len(cols) > 2 else (15, 15, 15)))
        img = over(img, rgba_from(fill, cols[0]))
        # Shine: a lighter band across the top of the letters.
        band = Image.new("L", (w, h), 0)
        ImageDraw.Draw(band).rectangle([0, int(h * 0.22), w, int(h * 0.36)], fill=200)
        img = over(img, rgba_from(ImageChops.multiply(fill, band), cols[1] if len(cols) > 1 else (255, 255, 255), 0.7))
        if p["drips"]:
            d = drips(fill, rng, 4, h * 0.35, max(2, h // 40))
            img = over(img, rgba_from(ImageChops.subtract(d, fill), cols[0]))
    elif kind == "Piece":
        # Background splash, a 3-D block shadow, outline, two-colour fill with fades and highlights.
        bgm = Image.new("L", (w, h), 0)
        bd = ImageDraw.Draw(bgm)
        for _ in range(14):
            cx, cy, r = rng.uniform(0, w), rng.uniform(h * 0.2, h * 0.8), rng.uniform(h * 0.15, h * 0.45)
            bd.ellipse([cx - r * 1.6, cy - r, cx + r * 1.6, cy + r], fill=255)
        bgm = bgm.filter(ImageFilter.GaussianBlur(h / 30))
        img = over(img, rgba_from(spray(bgm, rng, 4), cols[1], 0.85))
        sw = max(3, h // 16)
        fill = text_mask([text], fname, w, h, margin=0.12)
        outline = text_mask([text], fname, w, h, margin=0.12, stroke=sw)
        for k in range(1, 9):
            img = over(img, rgba_from(ImageChops.offset(outline, k * sw // 2, k * sw // 3), (25, 22, 30)))
        img = over(img, rgba_from(outline, cols[4] if len(cols) > 4 else (240, 240, 240)))
        inner = text_mask([text], fname, w, h, margin=0.12, stroke=max(1, sw // 3))
        img = over(img, rgba_from(inner, cols[3] if len(cols) > 3 else (20, 20, 20)))
        grad = np.linspace(0, 1, h, dtype=np.float32)[:, None] + 0.15 * noise(w, h, h / 3, rng)
        c0, c1 = np.array(cols[0], np.float32), np.array(cols[2], np.float32)
        arr = np.zeros((h, w, 4), np.float32)
        arr[..., :3] = c0 * (1 - grad[..., None].clip(0, 1)) + c1 * grad[..., None].clip(0, 1)
        arr[..., 3] = np.asarray(fill, np.float32)
        img = over(img, Image.fromarray(arr.clip(0, 255).astype(np.uint8), "RGBA"))
        hl = Image.new("L", (w, h), 0)
        hd = ImageDraw.Draw(hl)
        for _ in range(int(len(text) * 2)):
            x, y = rng.uniform(0, w), rng.uniform(h * 0.15, h * 0.5)
            hd.line([(x, y), (x + h * 0.05, y - h * 0.05)], fill=255, width=max(2, h // 60))
        img = over(img, rgba_from(ImageChops.multiply(hl, fill), (255, 255, 255), 0.9))
    elif kind in ("Stencil", "Slogan"):
        lines = [text]
        if kind == "Stencil" and len(text) > 10 and " " in text:
            words = text.split(" ")
            half = len(words) // 2
            lines = [" ".join(words[:half]), " ".join(words[half:])]
        m = text_mask(lines, fname, w, h, margin=0.08)
        if kind == "Slogan":
            rough = noise(w, h, 3, rng, 1)
            m = Image.fromarray((np.asarray(m, np.float32) * (rough > 0.25)).astype(np.uint8))
            if p["drips"]:
                m = drips(m, rng, int(rng.integers(5, 12)), h * 0.9, max(2, h // 30))
            m = spray(m, rng, 1.5)
        else:
            m = spray(m, rng, max(2, h / 30))
        img = over(img, rgba_from(m, cols[0]))
    elif kind == "CrewMark":
        m = Image.new("L", (w, h), 0)
        d = ImageDraw.Draw(m)
        lw = max(3, w // 18)
        cx, cy, r = w / 2, h * 0.6, min(w, h) * 0.32
        d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=255, width=lw)
        # A small ship climbing out of the circle, two strokes of exhaust under it.
        top = cy - r - h * 0.05
        pts = [(cx - r * 0.45, top - h * 0.03), (cx, top - h * 0.22), (cx + r * 0.45, top - h * 0.03), (cx, top - h * 0.08), (cx - r * 0.45, top - h * 0.03)]
        d.line(pts, fill=255, width=lw, joint="curve")
        for side in (-1, 1):
            d.line([(cx + side * r * 0.16, top - h * 0.03), (cx + side * r * 0.16, top + h * 0.02)], fill=255, width=max(2, lw // 2))
        f = font(fname, int(r * 1.2))
        d.text((cx, cy), text or "X", font=f, fill=255, anchor="mm")
        m = spray(drips(m, rng, 2, h * 0.25, max(1, lw // 2)), rng, 2)
        img = over(img, rgba_from(m, cols[0]))
    elif kind in ("PasteUp", "Notice"):
        layers = max(1, int(p.get("layers", 1)))
        for li in range(layers):
            last = li == layers - 1
            torn = 0.1 + (0.7 if not last else 0.2) * rng.random() + p["age"] * 0.25
            sw_, sh_ = int(w * rng.uniform(0.75, 1.0)), int(h * rng.uniform(0.75, 1.0))
            ox, oy = int(rng.uniform(0, w - sw_ + 1)), int(rng.uniform(0, h - sh_ + 1))
            colour = cols[0] if last else hex_rgb(["#F1E9D2", "#F6D64A", "#E9573F", "#5DA9E9", "#F2F2F2"][int(rng.integers(0, 5))])
            sheet = paper_sheet(sw_, sh_, colour, rng, torn)
            sd = ImageDraw.Draw(sheet)
            parts = (p["text"] if last else "SALE|{}|".format(int(rng.integers(1, 99)))).split("|")
            ink = cols[1] if len(cols) > 1 else (20, 20, 20)
            if kind == "Notice":
                b = max(3, sw_ // 30)
                sd.rectangle([b * 2, b * 2, sw_ - b * 2, sh_ - b * 2], outline=ink + (255,), width=b)
                r = sw_ * 0.09
                sd.ellipse([sw_ / 2 - r, sh_ * 0.16 - r, sw_ / 2 + r, sh_ * 0.16 + r], outline=ink + (255,), width=b)
                tm = text_mask(parts, fname, sw_, int(sh_ * 0.62), margin=0.12)
                layer = Image.new("RGBA", (sw_, sh_), (0, 0, 0, 0))
                layer.paste(rgba_from(tm, ink), (0, int(sh_ * 0.28)))
                sheet = Image.composite(over(sheet, layer), sheet, sheet.getchannel("A"))
                if rng.random() < 0.5:
                    stamp = Image.new("L", (sw_, sh_), 0)
                    sdd = ImageDraw.Draw(stamp)
                    sdd.ellipse([sw_ * 0.6, sh_ * 0.7, sw_ * 0.9, sh_ * 0.9], outline=200, width=max(2, b))
                    sheet = Image.composite(over(sheet, rgba_from(stamp, cols[2] if len(cols) > 2 else (140, 30, 30))), sheet, sheet.getchannel("A"))
            else:
                tm = text_mask(parts, fname, sw_, sh_, margin=0.1, line_gap=0.3)
                if rng.random() < 0.4:
                    # A block of colour behind the headline.
                    blk = Image.new("L", (sw_, sh_), 0)
                    ImageDraw.Draw(blk).rectangle([0, int(sh_ * 0.08), sw_, int(sh_ * 0.42)], fill=255)
                    sheet = Image.composite(over(sheet, rgba_from(blk, cols[2] if len(cols) > 2 else (200, 40, 40))), sheet, sheet.getchannel("A"))
                sheet = Image.composite(over(sheet, rgba_from(tm, ink)), sheet, sheet.getchannel("A"))
            layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
            layer.paste(sheet, (ox, oy), sheet)
            img = over(img, layer)
        img = grime(img, 0.3 + p["age"] * 0.5, rng)
    elif kind == "Stickers":
        n = max(3, int(p.get("layers", 6)))
        spray_cols = ["#111111", "#F4F4F0", "#D7261E", "#1D5FD1", "#F2C21B", "#22A04B", "#E83E8C", "#19B5C8"]
        for _ in range(n):
            sw_ = int(rng.uniform(0.12, 0.3) * w)
            sh_ = int(sw_ * rng.uniform(0.35, 1.0))
            st = Image.new("RGBA", (sw_ + 4, sh_ + 4), (0, 0, 0, 0))
            sd = ImageDraw.Draw(st)
            c = hex_rgb(spray_cols[int(rng.integers(0, len(spray_cols)))])
            if rng.random() < 0.3:
                sd.ellipse([2, 2, sw_, sh_], fill=c + (255,))
            else:
                sd.rectangle([2, 2, sw_, sh_], fill=c + (255,))
            tc = (255, 255, 255) if sum(c) < 400 else (15, 15, 15)
            tm = text_mask([p["text"] if rng.random() < 0.6 else "".join(chr(65 + int(rng.integers(0, 26))) for _ in range(4))],
                           fname, sw_ + 4, sh_ + 4, margin=0.15)
            st = Image.composite(over(st, rgba_from(tm, tc)), st, st.getchannel("A"))
            st = st.rotate(rng.uniform(-25, 25), expand=True, resample=Image.BICUBIC)
            if rng.random() < 0.35:  # half peeled
                a = np.asarray(st).copy()
                a[: a.shape[0] // 2, :, 3] = (a[: a.shape[0] // 2, :, 3] * 0.2).astype(np.uint8)
                st = Image.fromarray(a, "RGBA")
            x, y = int(rng.uniform(0, max(1, w - st.width))), int(rng.uniform(0, max(1, h - st.height)))
            layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
            layer.paste(st, (x, y), st)
            img = over(img, layer)
    elif kind == "Buff":
        arr = np.zeros((h, w, 4), np.float32)
        n = noise(w, h, 5, rng, 2)
        rows = (np.sin(np.arange(h) / max(2, h / 18) * math.pi)[:, None] * 0.5 + 0.5) * 0.06
        arr[..., :3] = np.array(cols[0], np.float32) * (0.92 + 0.08 * noise(w, h, 30, rng)[..., None] - rows[..., None])
        x = np.arange(w)[None, :]
        y = np.arange(h)[:, None]
        dist = np.minimum.reduce([x + 0 * y, w - 1 - x + 0 * y, y + 0 * x, h - 1 - y + 0 * x]).astype(np.float32)
        arr[..., 3] = ((dist > n * (w * 0.06)).astype(np.float32) * 0.96) * 255
        img = Image.fromarray(arr.clip(0, 255).astype(np.uint8), "RGBA")
    img = age_paint(img, p["age"], rng, flat=kind in ("Buff", "PasteUp", "Notice", "Stickers"))
    name = f"paint_{fid}_{idx}.png"
    img.save(os.path.join(out_dir, name))
    out_list.append({"frontage": fid, "index": idx, "kind": kind, "file": name})


def safe(fid):
    return "".join(c if c.isalnum() else "_" for c in fid)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if "--fonts" in sys.argv:
        global FONT_DIR
        FONT_DIR = sys.argv[sys.argv.index("--fonts") + 1]
        args = [a for a in args if a != FONT_DIR]
    src, out_dir = args[0], args[1]
    os.makedirs(out_dir, exist_ok=True)
    data = json.load(open(src))
    signs, paints = [], []
    for f in data["frontages"]:
        fid = safe(f["id"])
        for i, s in enumerate(f["signs"]):
            bake_sign(s, fid, i, out_dir, signs)
        for i, p in enumerate(f["paint"]):
            bake_paint(p, fid, i, out_dir, paints)
    json.dump({"signs": signs, "paint": paints}, open(os.path.join(out_dir, "bake.json"), "w"), indent=1)
    print(f"baked {len(signs)} signs, {len(paints)} paint decals into {out_dir}")


if __name__ == "__main__":
    main()
