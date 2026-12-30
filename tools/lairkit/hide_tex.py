"""Bakes the hive's hide: the wet, hardened spit the insects grow over their lair's walls, floors and ceilings
(docs/design/insect-lair.md "What the hive grows"). One square that repeats without a seam, 2.4 m across, strands running up it.
Its grain comes from two photo scans (willow bark and leather, CC0), its strands, sinews, veins and pores from rules.

blender -b -P tools/lairkit/hide_tex.py -- <out folder> <scan folder> [size=2048]
writes Hide_Color.png, Hide_Normal.png (OpenGL, y up), Hide_Data.png (R roughness, G height, B how thin and fleshy, A unused)"""
import os
import sys
import urllib.request

import bpy
import numpy as np

TILE = 2.4  # metres
SCANS = {"bark_willow_02": 3, "leather_red_02": 6}  # name: how often it repeats across the square


def picture(path, size):
    """A grey picture as rows from the top, 0..1, scaled to a square."""
    im = bpy.data.images.load(os.path.abspath(path))
    im.colorspace_settings.name = "Non-Color"
    im.scale(size, size)
    a = np.empty(size * size * im.channels, np.float32)
    im.pixels.foreach_get(a)
    a = a.reshape(size, size, im.channels)[::-1, :, 0].copy()
    bpy.data.images.remove(im)
    return a


def save(path, a):
    """Rows from the top, three channels 0..1, written as they are."""
    size = a.shape[0]
    im = bpy.data.images.new("out", size, size, alpha=False)
    im.colorspace_settings.name = "Non-Color"
    rgba = np.ones((size, size, 4), np.float32)
    rgba[..., :3] = np.clip(a, 0, 1)[::-1]
    im.pixels.foreach_set(rgba.ravel())
    im.filepath_raw, im.file_format = os.path.abspath(path), "PNG"
    im.save()
    bpy.data.images.remove(im)


def scan(folder, name, size):
    """A photo scan's heights, repeating across the square."""
    path = os.path.join(folder, name, "height.jpg")
    if not os.path.isfile(path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        ask = urllib.request.Request(f"https://dl.polyhaven.org/file/ph-assets/Textures/jpg/2k/{name}/{name}_disp_2k.jpg",
                                     headers={"User-Agent": "texture-fetch/1.0"})
        with urllib.request.urlopen(ask, timeout=120) as r, open(path, "wb") as f:
            f.write(r.read())
    many = SCANS[name]
    part = picture(path, -(-size // many))
    whole = np.tile(part, (many, many))
    # Where `size` doesn't divide evenly the rows run a little over: take them evenly from the whole, so it still repeats.
    at = (np.arange(size) * whole.shape[0] / size).astype(np.int32)
    return whole[at][:, at]


def ease(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Tile:
    def __init__(self, size):
        self.size = size
        self.v, self.u = (q.astype(np.float32) / size for q in np.mgrid[0:size, 0:size])

    def noise(self, across, along, seed, u=None, v=None):
        """Smooth noise 0..1 that repeats: `across` and `along` whole blobs to the square."""
        u = (self.u if u is None else u) * across
        v = (self.v if v is None else v) * along
        table = np.random.default_rng(seed).random((along, across), np.float32)
        iu, iv = np.floor(u).astype(np.int32), np.floor(v).astype(np.int32)
        fu, fv = u - iu, v - iv
        fu, fv = fu * fu * (3 - 2 * fu), fv * fv * (3 - 2 * fv)
        at = lambda a, b: table[(iv + b) % along, (iu + a) % across]
        return (at(0, 0) * (1 - fu) + at(1, 0) * fu) * (1 - fv) + (at(0, 1) * (1 - fu) + at(1, 1) * fu) * fv

    def fbm(self, across, along, seed, octaves=4, u=None, v=None):
        out, amp, total = 0.0, 1.0, 0.0
        for o in range(octaves):
            out = out + amp * self.noise(across << o, along << o, seed + o * 31, u, v)
            total += amp
            amp *= 0.5
        return out / total

    def blur(self, a, metres):
        """Round blur that wraps."""
        r = metres / TILE
        f = np.fft.rfftfreq(self.size, 1 / self.size)
        g = np.fft.fftfreq(self.size, 1 / self.size)
        w = np.exp(-2 * (np.pi * r) ** 2 * (f[None, :] ** 2 + g[:, None] ** 2))
        return np.fft.irfft2(np.fft.rfft2(a) * w, a.shape).astype(np.float32)


def bake(out, scans, size):
    t = Tile(size)
    bark = scan(scans, "bark_willow_02", size)
    skin = scan(scans, "leather_red_02", size)
    bark, skin = (q - t.blur(q, 0.10) for q in (bark, skin))
    bark, skin = bark / (bark.std() * 3), skin / (skin.std() * 3)
    # Everything is drawn on a bent square, so nothing runs straight.
    u = t.u + 0.050 * (t.fbm(3, 3, 1) - 0.5) * 2 + 0.012 * (t.fbm(11, 9, 2) - 0.5) * 2
    v = t.v + 0.040 * (t.fbm(3, 3, 3) - 0.5) * 2

    def strands(across, along, thin, seed, octaves=1):
        x = np.abs(2 * t.fbm(across, along, seed, octaves, u, v) - 1)
        return np.clip(1 - x / thin, 0, 1)
    round_ = lambda x: np.sqrt(np.clip(1 - (1 - x) ** 2, 0, 1))
    sinew = round_(strands(13, 3, 0.26, 10))          # finger-thick cords
    cord = round_(strands(22, 4, 0.26, 20))          # between them
    thread = strands(60, 8, 0.34, 30)                # fine spun lines
    web = np.maximum(strands(13, 11, 0.09, 40), 0.8 * strands(27, 23, 0.10, 45))  # veins, every way
    sag = t.fbm(10, 7, 50, 3, u, v)                  # the hide's own hollows
    pore_field = t.noise(64, 58, 60, u, v) * 0.75 + 0.25 * t.noise(130, 120, 61)
    pores = ease(0.80, 0.88, pore_field) * ease(0.45, 0.6, t.fbm(5, 5, 62, 2))
    thin = ease(0.46, 0.62, t.fbm(6, 4, 70, 3, u, v)) * (1 - 0.8 * sinew)  # stretched skin: fleshy, veined
    height = 0.95 * sinew + 0.42 * cord * (1 - 0.5 * thin) + 0.12 * thread + 0.55 * sag + 0.10 * web * thin
    height += 0.16 * bark * (1 - thin) + 0.05 * skin * (0.4 + 0.6 * thin) - 0.28 * pores
    height -= t.blur(height, 0.35)

    # Slopes in metres.
    deep = 0.030
    z = height * deep
    step = TILE / size
    dx = (np.roll(z, -1, 1) - np.roll(z, 1, 1)) / (2 * step)
    dy = (np.roll(z, 1, 0) - np.roll(z, -1, 0)) / (2 * step)  # rows run down, y up
    n = np.stack([-dx, -dy, np.ones_like(z)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)

    hollow = ease(0.0, 0.42, t.blur(height, 0.018) - height)
    top = ease(0.15, 0.95, height)
    c = lambda *q: np.array(q, np.float32)
    mix = lambda a, b, m: a + (b - a) * m[..., None]
    cloud = t.fbm(5, 5, 80, 5)
    base = mix(c(0.030, 0.021, 0.020), c(0.074, 0.040, 0.031), ease(0.38, 0.62, cloud))       # near black, brown and plum
    base = mix(base, c(0.052, 0.026, 0.040), ease(0.45, 0.65, t.fbm(4, 6, 85, 4)) * 0.7)
    base = mix(base, c(0.118, 0.041, 0.043), thin * 0.80)                                    # flesh showing through
    base = mix(base, c(0.112, 0.064, 0.044), top * (1 - thin) * 0.55)                        # amber along the cords
    base = mix(base, c(0.235, 0.165, 0.115), np.clip(thread * sinew, 0, 1) * 0.30)           # their worn tops
    base = mix(base, c(0.085, 0.014, 0.026), web * (0.25 + 0.75 * thin) * 0.75)              # dark blood in the veins
    base = mix(base, c(0.012, 0.009, 0.010), np.clip(hollow * 0.8 + pores, 0, 1))
    base *= (1 + 0.22 * bark + 0.10 * skin)[..., None]
    rough = 0.30 + 0.16 * ease(0.4, 0.65, t.fbm(9, 9, 90, 4)) - 0.10 * thin - 0.06 * sinew + 0.18 * hollow + 0.05 * skin
    os.makedirs(out, exist_ok=True)
    srgb = np.clip(base, 0, 1)
    srgb = np.where(srgb < 0.0031308, srgb * 12.92, 1.055 * np.power(np.maximum(srgb, 1e-6), 1 / 2.4) - 0.055)
    save(os.path.join(out, "Hide_Color.png"), srgb)
    save(os.path.join(out, "Hide_Normal.png"), n * 0.5 + 0.5)
    low, high = np.percentile(height, (0.5, 99.5))
    save(os.path.join(out, "Hide_Data.png"), np.stack([np.clip(rough, 0.14, 0.75), (height - low) / (high - low), thin], -1))
    print("HIDE", size, "height", round(float((high - low) * deep * 1000)), "mm", flush=True)


if __name__ == "__main__":
    ARGS = sys.argv[sys.argv.index("--") + 1:]
    args = [a for a in ARGS if "=" not in a]
    options = dict(a.split("=", 1) for a in ARGS if "=" in a)
    bake(args[0], args[1], int(options.get("size", 2048)))
