#!/usr/bin/env python3
"""The shared texture sheets of the dirt and litter in places to explore (docs/design/explore-sites.md "Dressing").

  python tools/site_pieces/atlas.py <out folder> [<folder the scans are kept in>]

Also SX_OldWood and SX_OldLinen, tiling, for the old furniture (furniture.py). Writes T_SX_Stains_* (4096: dirt along walls, puddles, stains, cracks, leaks, to lie flat on a surface, see-through) and
T_SX_Litter_* (2048: broken tile, plaster, concrete, papers, leaves, cable, for the small solid pieces), each with
BaseColor (opacity in alpha), Normal (OpenGL) and ORM. Everything comes from free (CC0) ambientCG and Poly Haven scans,
downloaded once; the shapes are laid out by rules, always the same. tools/site_pieces/build.py makes the models that use them.
"""
import io
import json
import sys
import urllib.request
import zipfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
from places import LITTER, STAINS  # noqa: E402

AGENT = {"User-Agent": "game-textures"}
RNG = np.random.default_rng(80)
N = 1024  # one place on the stains sheet
RAW = Path("scans")

def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=180) as r:
        return r.read()


def acg(scan, kind, size=N):
    f = RAW / f"{scan}_{kind}.jpg"
    if not f.exists():
        z = zipfile.ZipFile(io.BytesIO(get(f"https://ambientcg.com/get?file={scan}_1K-JPG.zip")))
        for name in z.namelist():
            for k in ("Color", "Opacity", "Displacement", "Roughness"):
                if name.endswith(f"_{k}.jpg"):
                    (RAW / f"{scan}_{k}.jpg").write_bytes(z.read(name))
    im = Image.open(f)
    return np.asarray(im.convert("RGB" if kind == "Color" else "L").resize((size, size), Image.LANCZOS), dtype=np.float32) / 255


def ph(scan, kind, size=N):
    f = RAW / f"{scan}_{kind}.jpg"
    if not f.exists():
        files = json.loads(get(f"https://api.polyhaven.com/files/{scan}"))
        f.write_bytes(get(files[kind]["1k" if kind != "Diffuse" else "2k"]["jpg"]["url"]))
    im = Image.open(f)
    return np.asarray(im.convert("RGB" if kind == "Diffuse" else "L").resize((size, size), Image.LANCZOS), dtype=np.float32) / 255


def blur(a, r):
    im = Image.fromarray(a.astype(np.float32), "F")
    return np.asarray(im.filter(ImageFilter.GaussianBlur(r)) if r < 2 else im.resize((max(4, int(a.shape[1] / r * 2)), max(4, int(a.shape[0] / r * 2))), Image.BOX).resize((a.shape[1], a.shape[0]), Image.BICUBIC), dtype=np.float32)


def noise(size, cells, octaves=5, gain=0.55):
    """0 to 1, `cells` bumps across."""
    out = np.zeros((size, size), np.float32)
    amp, total = 1.0, 0.0
    for o in range(octaves):
        n = min(size, int(cells * 2 ** o) + 3)
        g = Image.fromarray(RNG.random((n, n)).astype(np.float32), "F").resize((size, size), Image.BICUBIC)
        out += amp * np.asarray(g)
        total += amp
        amp *= gain
    out /= total
    lo, hi = np.percentile(out, (1, 99))
    return np.clip((out - lo) / (hi - lo), 0, 1)


def step(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def stretch(a, low=1, high=99.5):
    lo, hi = np.percentile(a, (low, high))
    return np.clip((a - lo) / max(hi - lo, 1e-4), 0, 1)


def grade(col, colour, amount=0.6, gain=1.0):
    """The scan's own grain, pulled to a colour."""
    luma = col.mean(axis=2, keepdims=True)
    return np.clip((col * (1 - amount) + luma / max(1e-3, float(luma.mean())) * np.array(colour, np.float32) * amount) * gain, 0, 1)


def normal_of(height, strength):
    gy, gx = np.gradient(height)
    n = np.dstack([-gx * strength, gy * strength, np.ones_like(height)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return n * 0.5 + 0.5


def grid():
    v, u = np.mgrid[0:N, 0:N].astype(np.float32) / (N - 1)
    return u, v  # v runs down the picture: 0 is the piece's back edge


class Sheet:
    def __init__(self, size):
        self.rgba = np.zeros((size, size, 4), np.float32)
        self.normal = np.full((size, size, 3), (0.5, 0.5, 1.0), np.float32)
        self.orm = np.zeros((size, size, 3), np.float32)
        self.orm[..., 0] = 1

    def put(self, x, y, colour, alpha, height, rough, bump, metal=0.0):
        h, w = alpha.shape
        at = (slice(y, y + h), slice(x, x + w))
        self.rgba[at][..., :3] = colour
        self.rgba[at][..., 3] = alpha
        self.normal[at] = normal_of(height, bump)
        self.orm[at][..., 0] = 1
        self.orm[at][..., 1] = rough
        self.orm[at][..., 2] = metal

    def save(self, out, name):
        for part, a in (("BaseColor", self.rgba), ("Normal", self.normal), ("ORM", self.orm)):
            Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).save(out / f"T_{name}_{part}.png")


def stains(out):
    s = Sheet(4 * N)
    u, v = grid()
    dust = ph("brown_mud_leaves_01", "Diffuse")
    soil = acg("Ground054", "Color")
    grit = stretch(ph("concrete_wall_008", "Displacement"))
    blotch = [stretch(acg(f"SurfaceImperfections{i}", "Opacity")) for i in ("014", "001", "008", "012")]
    ends = step(u, 0, 0.13) * step(1 - u, 0, 0.13)

    def dirt(amount, seed_colour):
        g = grade(soil * (0.55 + 0.65 * noise(N, 60, 3)[..., None]), seed_colour, 0.55)
        leafy = step(noise(N, 9), 0.55, 0.75)[..., None] * 0.6
        return g * (1 - leafy) + grade(dust, seed_colour, 0.35, 0.8) * leafy

    for i, key in enumerate(("EdgeDirt_A", "EdgeDirt_B", "EdgeDirt_C", "EdgeDirt_D")):
        cx, cy, half = STAINS[key]
        reach = 0.42 + 0.22 * noise(N, 4)
        fall = 1 - v * 2 / (reach * 2)  # the strip is half as deep as it is wide
        a = np.clip(fall, 0, 1) ** 0.8 * 0.95 + (noise(N, 30, 5, 0.7) - 0.5) * 0.7 * (fall > -0.35)
        a = step(a + (blotch[i % 4] - 0.4) * 0.35, 0.2, 0.75) * ends * step(0.5 - v, 0, 0.08)
        h = a * 0.5 + grit * a * 0.5
        col = dirt(1, ((0.17, 0.125, 0.08), (0.13, 0.11, 0.085), (0.2, 0.15, 0.095), (0.12, 0.115, 0.08))[i])
        y0 = cy * N + (N // 2 if half == "bottom" else 0)
        k = N // 2
        s.put(cx * N, y0, col[:k], (a * 0.93)[:k], h[:k], (0.86 + 0.1 * grit)[:k], 9)
    for i, key in enumerate(("CornerDirt_A", "CornerDirt_B")):
        cx, cy, _ = STAINS[key]
        d = np.minimum(np.hypot(1 - u, v), 0.35 + np.minimum(1 - u, v) * 1.7)  # deepest in the corner, tongues along both walls
        a = 1 - d / (0.72 + 0.2 * noise(N, 3)) + (noise(N, 26, 5, 0.7) - 0.5) * 0.7
        a = step(a, 0.15, 0.7) * step(1 - np.maximum(1 - u, v), 0, 0.1)
        s.put(cx * N, cy * N, dirt(1, ((0.16, 0.12, 0.075), (0.12, 0.105, 0.075))[i]), a * 0.96, a * 0.6 + grit * a * 0.5, 0.88 + 0.1 * grit, 9)
    r = np.hypot(u - 0.5, v - 0.5) * 2
    for i, key in enumerate(("Puddle_A", "Puddle_B", "Puddle_C")):
        cx, cy, _ = STAINS[key]
        f = 0.72 - r * 0.85 + (noise(N, 3.2, 4, 0.45) - 0.5) * 0.85 - step(r, 0.7, 1.0) * 0.6
        water = step(f, 0.12, 0.15)
        damp = step(f, -0.06, 0.12)
        silt = step(noise(N, 12), 0.45, 0.8) * step(f, 0.1, 0.35)
        wet = np.array(((0.035, 0.035, 0.028), (0.045, 0.038, 0.026), (0.03, 0.04, 0.03))[i], np.float32)
        ring = np.exp(-((f - 0.09) / 0.03) ** 2)
        col = wet * (1 + silt[..., None] * 1.4) + ring[..., None] * np.array((0.12, 0.09, 0.055), np.float32)
        a = np.maximum(water * (0.5 + 0.28 * silt), damp * 0.4) + ring * 0.35
        rough = 0.72 * (1 - water) + water * (0.03 + 0.05 * silt)
        s.put(cx * N, cy * N, col, a * step(1 - r, 0.0, 0.06), step(f, 0.1, 0.16) * 0.06, rough, 14)
    for i, key in enumerate(("Stain_A", "Stain_B", "Stain_C", "Stain_D")):
        cx, cy, _ = STAINS[key]
        f = 0.8 - r + (noise(N, 4, 6, 0.62) - 0.5) * 1.1
        a = step(f, 0.05, 0.55) * (0.25 + 0.75 * blotch[i]) * step(1 - r, 0.0, 0.2)
        rim = np.exp(-((f - 0.12) / 0.05) ** 2) * step(1 - r, 0.0, 0.2)
        colour = ((0.09, 0.045, 0.018), (0.018, 0.016, 0.014), (0.05, 0.06, 0.028), (0.075, 0.06, 0.04))[i]
        col = grade(soil, colour, 0.92, 0.9 + 0.5 * noise(N, 20)[..., None])
        s.put(cx * N, cy * N, col, np.clip(a * 0.8 + rim * (0.4, 0.15, 0.3, 0.45)[i], 0, 0.9), a * 0.15, np.full((N, N), (0.8, 0.28, 0.5, 0.75)[i], np.float32) + 0.12 * blotch[2], 5)
    for i, (key, scan) in enumerate((("Crack_A", "cracked_concrete"), ("Crack_B", "cracked_concrete_02"))):
        cx, cy, _ = STAINS[key]
        d = ph(scan, "Displacement")
        deep = stretch(blur(d, 24) - d, 50, 99.7)
        lines = step(deep, 0.28, 0.6) if i == 0 else step(deep, 0.12, 0.42)
        keep = step(0.85 - r + (noise(N, 4) - 0.5) * 0.7, 0.05, 0.3)
        a = np.clip(lines * 0.95 + step(blur(lines, 14), 0.1, 0.8) * 0.22, 0, 1) * keep
        s.put(cx * N, cy * N, grade(soil, (0.05, 0.043, 0.035), 0.9), a, -lines * keep * 0.6, np.full((N, N), 0.92, np.float32), 16)
    for i, (key, scan) in enumerate((("Leak_A", "Leaking001"), ("Leak_B", "Leaking003"), ("Leak_C", "Leaking004"))):
        cx, cy, _ = STAINS[key]
        m = stretch(acg(scan, "Opacity"))
        a = m * step(u, 0, 0.3) * step(1 - u, 0, 0.3) * step(v, 0.0, 0.06) * step(0.45 + 0.55 * noise(N, 5), 0.3, 0.8)
        colour = ((0.11, 0.055, 0.02), (0.05, 0.05, 0.035), (0.075, 0.055, 0.035))[i]
        s.put(cx * N, cy * N, grade(soil, colour, 0.85), a * 0.5, a * 0.1, 0.55 + 0.3 * (1 - m), 4)
    s.save(out, "SX_Stains")


def paper(kind):
    """A sheet that has lain on a wet floor for years: print, creases, a stain. No readable words."""
    size = 1024
    im = Image.new("RGB", (size, size), (222, 214, 192))
    d = ImageDraw.Draw(im)
    ink = (52, 54, 62)
    r = np.random.default_rng({"form": 1, "chart": 2, "notes": 3, "list": 4}[kind])

    def words(x, y, w, h=7, colour=ink, fill=0.95):
        end = x + w * fill
        while x < end - 8:
            n = int(r.integers(10, 58))
            x1 = min(end, x + n)
            for cx in np.arange(x, x1 - 3, 7):  # letters: small uneven marks
                top = y - (3 if r.random() < 0.25 else 0)
                d.rectangle((cx, top, cx + 4, y + h), outline=colour)
                if r.random() < 0.5:
                    d.line((cx, y + h // 2, cx + 4, y + h // 2), fill=colour)
            x = x1 + 9

    if kind == "form":
        d.rectangle((70, 60, 954, 130), fill=(196, 188, 168), outline=ink)
        words(90, 88, 500, 14)
        for i in range(13):
            y = 160 + i * 62
            d.rectangle((70, y, 954, y + 62), outline=ink)
            d.line((330, y, 330, y + 62), fill=ink)
            words(84, y + 26, 220)
            if r.random() < 0.8:
                words(350, y + 24, int(r.integers(150, 560)), 9, (38, 48, 96))
    elif kind == "chart":
        words(80, 70, 560, 12)
        for i in range(17):
            d.line((90 + i * 52, 140, 90 + i * 52, 660), fill=(176, 172, 154))
        for i in range(11):
            d.line((90, 140 + i * 52, 922, 140 + i * 52), fill=(176, 172, 154))
        for colour in (ink, (120, 42, 36)):
            y, pts = r.uniform(250, 520), []
            for x in range(90, 923, 13):
                y = float(np.clip(y + r.normal(0, 17), 160, 640))
                pts.append((x, y))
            d.line(pts, fill=colour, width=4)
        for i in range(9):
            words(90, 710 + i * 28, 840, 7, fill=r.uniform(0.6, 1))
    else:
        if kind == "notes":
            for i in range(30):
                d.line((60, 90 + i * 31, 964, 90 + i * 31), fill=(168, 178, 190))
        for i in range(29 if kind == "notes" else 34):
            if r.random() < 0.88:
                words(90 if kind == "notes" else 80, (72 if kind == "notes" else 60) + i * (31 if kind == "notes" else 27), 850, 9 if kind == "notes" else 6,
                      (40, 46, 88) if kind == "notes" else ink, r.uniform(0.45, 1))
    a = np.asarray(im.resize((512, 512), Image.LANCZOS), np.float32) / 255
    stain = noise(512, 3, 5)
    wet = step(stain, 0.62, 0.74) * (0.55 + 0.45 * noise(512, 9))
    rim = np.exp(-((stain - 0.67) / 0.02) ** 2)
    a = a * (1 - 0.3 * wet[..., None] * np.array((0.6, 0.9, 1.4), np.float32)) * (1 - rim[..., None] * 0.35 * np.array((0.6, 0.9, 1.3), np.float32))
    a *= (0.72 + 0.28 * noise(512, 40, 4))[..., None]
    crease = noise(512, 7, 4)
    return np.clip(a, 0, 1), crease


def litter(out):
    k = 512
    s = Sheet(4 * k)
    white = np.ones((k, k), np.float32)

    def place(key, col, height, rough, bump, alpha=1.0, metal=0.0):
        x, y = LITTER[key]
        s.put(x * k, y * k, col, white * alpha, height, np.broadcast_to(np.asarray(rough, np.float32), (k, k)), bump, metal)

    tile, tile_h, tile_r = ph("worn_tile_floor", "Diffuse", 2048), ph("worn_tile_floor", "Displacement", 2048), ph("worn_tile_floor", "Rough", 2048)
    for key, (x, y) in (("tile", (30, 30)), ("tile2", (1050, 1050))):
        at = (slice(y, y + 440), slice(x, x + 440))
        big = lambda a: np.asarray(Image.fromarray((a * 255).astype(np.uint8)).resize((k, k), Image.LANCZOS), np.float32) / 255
        place(key, np.clip(big(tile[at]) * 1.7, 0, 1), big(tile_h[at]), big(tile_r[at]), 10)
    conc, conc_h = ph("concrete_wall_008", "Diffuse", k), ph("concrete_wall_008", "Displacement", k)
    place("concrete", conc * 0.8, conc_h, 0.92, 14)
    place("tileback", grade(conc, (0.42, 0.3, 0.2), 0.6), conc_h, 0.95, 14)
    place("plaster", grade(conc, (0.5, 0.47, 0.4), 0.75), noise(k, 50, 4), 0.95, 10)
    paint = ph("peeling_painted_wall", "Diffuse", 1024)[200:200 + k, 200:200 + k]
    place("paint", grade(paint, (0.36, 0.42, 0.34), 0.88), ph("peeling_painted_wall", "Displacement", 1024)[200:200 + k, 200:200 + k], 0.8, 10)
    for key in ("form", "chart", "notes", "list"):
        col, crease = paper(key)
        place(key, col, crease, 0.85, 22)
    u, v = np.meshgrid(np.linspace(0, 1, k, dtype=np.float32), np.linspace(-1, 1, k, dtype=np.float32))
    for key, base, edge in (("leaf", (0.2, 0.1, 0.035), (0.09, 0.045, 0.02)), ("leaf2", (0.33, 0.21, 0.05), (0.16, 0.08, 0.025)), ("leaf3", (0.115, 0.13, 0.03), (0.13, 0.08, 0.025))):
        rib = np.exp(-(v / 0.025) ** 2)
        veins = np.exp(-(((u * 9 - np.abs(v) * 3.2) % 1 - 0.5) / 0.07) ** 2) * (1 - np.abs(v)) ** 0.4
        mix = step(noise(k, 6, 6) * 0.7 + np.abs(v) * 0.5, 0.35, 0.85)[..., None]
        col = (np.array(base) ** 0.7 * (1 - mix) + np.array(edge) ** 0.7 * mix) * (0.7 + 0.6 * noise(k, 60, 3))[..., None]
        col = col * (1 + 0.5 * rib + 0.22 * veins)[..., None] * (1 - 0.8 * step(noise(k, 22, 3), 0.8, 0.86))[..., None]
        place(key, col.astype(np.float32), rib * 0.8 + veins * 0.4, 0.62, 12)
    scuff = noise(k, 40, 4)
    place("cable", (np.array((0.035, 0.035, 0.037), np.float32) * (0.7 + 0.9 * scuff)[..., None]) + step(scuff, 0.8, 1)[..., None] * 0.07, scuff, 0.5 + 0.35 * scuff, 3)
    place("steel", ph("rusty_metal_02", "Diffuse", k), ph("rusty_metal_02", "Displacement", k), 0.6, 8, metal=0.6)
    place("glass", np.full((k, k, 3), (0.42, 0.55, 0.5), np.float32), noise(k, 4, 2), 0.06, 1, alpha=0.4)
    s.save(out, "SX_Litter")


def tiling(size, cells, octaves=4, long=1.0):
    """Noise that meets itself at the edges, 0 to 1; `long`: how many times longer than wide its bumps are (up the picture)."""
    out = np.zeros((size, size), np.float32)
    amp = 1.0
    for o in range(octaves):
        across = min(size, int(cells * 2 ** o))
        up = max(2, int(across / long))
        g = np.pad(RNG.random((up, across)).astype(np.float32), 3, mode="wrap")
        big = Image.fromarray(g, "F").resize((size + 2 * round(3 * size / across), size + 2 * round(3 * size / up)), Image.BICUBIC)
        x, y = round(3 * size / across), round(3 * size / up)
        out += amp * np.asarray(big)[y:y + size, x:x + size]
        amp *= 0.55
    return stretch(out, 1, 99)


def boards(out):
    """SX_OldWood: grey weathered wood with the old varnish still on it in patches. SX_OldLinen: a mattress years in the damp."""
    k = 2048
    wood = ph("rough_wood", "Diffuse", k)
    deep = ph("rough_wood", "Displacement", k)
    rough = ph("rough_wood", "Rough", k)
    fibre = stretch(deep - blur(deep, 24))
    left = step(0.5 * tiling(k, 5, 6, 3.5) + 0.35 * fibre + 0.15 * tiling(k, 60, 3, 8.0), 0.47, 0.55)[..., None] * 0.85
    grain = (wood / wood.mean()) ** 1.25
    varnish = np.array((0.17, 0.095, 0.052), np.float32) * grain
    grey = grade(wood, (0.3, 0.26, 0.21), 0.55, 0.9)
    s = Sheet(k)
    dark = (1 - 0.45 * step(tiling(k, 3, 5, 2.0), 0.55, 1.0))[..., None]
    s.put(0, 0, np.clip((grey * (1 - left) + varnish * left) * dark, 0, 1), np.ones((k, k), np.float32), deep + left[..., 0] * 0.02, np.clip(rough * (1 - 0.35 * left[..., 0]) + 0.05, 0, 1), 26)
    s.save(out, "SX_OldWood")
    k = 1024
    weave = ph("rough_linen", "Displacement", k)
    luma = stretch(ph("rough_linen", "Diffuse", k).mean(axis=2))
    a, c = tiling(k, 3, 5), tiling(k, 4, 5)
    damp = step(a, 0.45, 0.75)
    ring = np.exp(-((a - 0.5) / 0.035) ** 2) + 0.7 * np.exp(-((c - 0.62) / 0.03) ** 2)
    mould = step(tiling(k, 90, 3), 0.55, 0.8) * step(c, 0.45, 0.95)
    col = np.array((0.5, 0.45, 0.35), np.float32) * (0.8 + 0.3 * luma)[..., None]
    col *= 1 - damp[..., None] * np.array((0.12, 0.2, 0.3), np.float32)
    col *= 1 - np.clip(ring, 0, 1)[..., None] * np.array((0.22, 0.34, 0.46), np.float32)
    col = col * (1 - 0.35 * mould)[..., None]
    s = Sheet(k)
    s.put(0, 0, np.clip(col, 0, 1), np.ones((k, k), np.float32), weave * 0.6 + a * 0.5, np.full((k, k), 0.93, np.float32), 6)
    s.save(out, "SX_OldLinen")


if __name__ == "__main__":
    dest = Path(sys.argv[1])
    dest.mkdir(parents=True, exist_ok=True)
    RAW = Path(sys.argv[2]) if len(sys.argv) > 2 else dest / "scans"
    RAW.mkdir(parents=True, exist_ok=True)
    stains(dest)
    litter(dest)
    boards(dest)
    print("sheets in", dest)
