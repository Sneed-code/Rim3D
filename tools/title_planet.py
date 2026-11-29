"""The title screen's planet from real satellite pictures (sneed 2026-11-29: "the planet on the title screen should be
ultra realistic, detailed, not this low detail thing"). Replaces the painted planet maps that tools/title_art.py makes
(same files, same layout, read by TitleStage.cpp) with ones made from NASA's public-domain Earth imagery, turned into
a world that is not Earth: the map is mirrored east to west, so every coast, desert and forest is real but no continent
is one you know.

    python tools/title_planet.py            (system Python; installs Pillow if it is missing; needs internet once)

Sources (public domain, credit "NASA Earth Observatory", downloaded once into game/Saved/TitleArt/src/, about 520 MB):
    Blue Marble Next Generation, December, with topography and sea-floor shading, 21600 x 10800 (surface colour)
    GEBCO 2008 topography, 21600 x 10800 (land heights, for the relief along the terminator)
    Blue Marble clouds, 43200 x 21600 in two halves (the 8192 map if those can't be had)
    Black Marble 2016, 13500 x 6750 (city lights on the night side)
Writes into game/Saved/TitleArt/ (not in Git):
    planet_color.r3tx    16384 x 8192 BC1, the surface with the clouds over it (twice the old 8K's detail)
    planet_normal.r3tx   8192 x 4096 BGRA, relief
    planet_rough.r3tx    4096 x 2048 BGRA, roughness (smooth sea for the sun's glint)
    planet_lights.r3tx   8192 x 4096 BC1, city lights
"""
import os
import subprocess
import sys
import time
import urllib.request


def _need(module, package):
    """Imports module, installing package for this Python (--user) the first time."""
    try:
        return __import__(module)
    except ImportError:
        subprocess.check_call([sys.executable, "-m", "pip", "install", "--user", "--quiet", package])
        import site
        sys.path.append(site.getusersitepackages())
        return __import__(module)


np = _need("numpy", "numpy")
_need("PIL", "pillow")
from PIL import Image  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import title_art as ta  # noqa: E402  (the .r3tx writer, BC1 encoder and mip helpers)
Image.MAX_IMAGE_PIXELS = None

SRC = os.path.join(ta.OUT, "src")
# NASA moved its imagery to assets.science.nasa.gov in 2026 (the old eoimages host no longer answers); the full size
# Blue Marble clouds survive only as the Internet Archive's copies of the old links. Name -> URL.
BMNG = "https://assets.science.nasa.gov/content/dam/science/esd/eo/images/bmng/"
OLD_CLOUDS = "https://web.archive.org/web/20231230035022id_/https://eoimages.gsfc.nasa.gov/images/imagerecords/57000/57747/"
SOURCES = {
    "colour": ("world.topo.bathy.200412.3x21600x10800.jpg", BMNG + "bmng-topography-bathymetry/december/world.topo.bathy.200412.3x21600x10800.jpg"),
    "height": ("gebco_08_rev_elev_21600x10800.jpg", BMNG + "topography/gebco_08_rev_elev_21600x10800.jpg"),
    # The clouds at 43200 x 21600 in two halves (west: longitude -180..0, east: 0..180), about 420 MB, slow; the
    # 8192 one if they can't be had.
    "cloudsW": ("cloud.W.2001210.21600x21600.png", "https://web.archive.org/web/20231230035016id_/https://eoimages.gsfc.nasa.gov/images/imagerecords/57000/57747/cloud.W.2001210.21600x21600.png"),
    "cloudsE": ("cloud.E.2001210.21600x21600.png", OLD_CLOUDS + "cloud.E.2001210.21600x21600.png"),
    "clouds": ("cloud_combined_8192.tif", "https://web.archive.org/web/20231230035002id_/https://eoimages.gsfc.nasa.gov/images/imagerecords/57000/57747/cloud_combined_8192.tif"),
    "lights": ("BlackMarble_2016_3km.jpg", "https://assets.science.nasa.gov/content/dam/science/esd/eo/images/imagerecords/144000/144898/BlackMarble_2016_3km.jpg"),
}
COLOUR_W, COLOUR_H = 16384, 8192
HALF_W, HALF_H = 8192, 4096
ROUGH_W, ROUGH_H = 4096, 2048


def fetch(kind):
    name, url = SOURCES[kind]
    path = os.path.join(SRC, name)
    if os.path.exists(path) and os.path.getsize(path) > 100000:
        return path
    os.makedirs(SRC, exist_ok=True)
    print("downloading", url, flush=True)
    req = urllib.request.Request(url, headers={"User-Agent": "Rim3D-title-planet"})
    with urllib.request.urlopen(req, timeout=600) as r, open(path + ".part", "wb") as f:
        while True:
            chunk = r.read(1 << 20)
            if not chunk:
                break
            f.write(chunk)
    os.replace(path + ".part", path)
    return path


def load(kind, size, mode):
    """The source picture mirrored east to west and resized to size (w, h), as a numpy array."""
    img = Image.open(fetch(kind))
    img.load()
    img = img.convert(mode).transpose(Image.FLIP_LEFT_RIGHT)
    if img.size != size:
        img = img.resize(size, Image.LANCZOS)
    return np.asarray(img)


def mend_seam(cover, col, reach=900):
    """The two cloud halves were shot apart and don't meet (PC round 1: a hard line where cover jumps by about 20 of 255
    at the join). Each row's step across the join at column col (0: the wrap) is shared out over reach columns either
    side, smoothed down the rows, so the cover meets without a line."""
    h, w = cover.shape
    left = cover[:, (col - 6) % w:(col - 6) % w + 6].mean(axis=1) if col >= 6 else cover[:, w - 6:].mean(axis=1)
    right = cover[:, col:col + 6].mean(axis=1)
    step = right - left
    kernel = np.ones(65, np.float32) / 65.0
    step = np.convolve(np.pad(step, 32, mode="edge"), kernel, mode="valid")
    ramp = np.clip(1.0 - np.arange(reach, dtype=np.float32) / reach, 0.0, 1.0) ** 1.5  # 1 at the join, 0 at reach
    left_cols = (col - 1 - np.arange(reach)) % w
    right_cols = (col + np.arange(reach)) % w
    cover[:, left_cols] += step[:, None] * 0.5 * ramp[None, :]
    cover[:, right_cols] -= step[:, None] * 0.5 * ramp[None, :]
    return cover


def load_clouds(size):
    """The cloud cover (grey), mirrored and resized: the two 21600 halves joined when they can be had, else the 8K map."""
    w, h = size
    try:
        halves = []
        for kind in ("cloudsW", "cloudsE"):
            img = Image.open(fetch(kind))
            img.load()
            halves.append(img.convert("L").resize((w // 2, h), Image.LANCZOS))
            del img
        cover = np.concatenate([np.asarray(halves[0], np.float32), np.asarray(halves[1], np.float32)], axis=1)
        del halves
        cover = mend_seam(mend_seam(cover, w // 2), 0)
        return np.clip(cover[:, ::-1] + 0.5, 0, 255).astype(np.uint8)
    except Exception as e:  # the archive is slow and may refuse: the 8K map does
        print("full size clouds not available (%s); the 8K map" % e, flush=True)
        return load("clouds", size, "L")


def main():
    t0 = time.time()
    os.makedirs(ta.OUT, exist_ok=True)
    colour = load("colour", (COLOUR_W, COLOUR_H), "RGB")
    clouds = load_clouds((COLOUR_W, COLOUR_H))
    print("loaded", round(time.time() - t0), "s", flush=True)

    # Water: no land height and blue in the colour map (the sea floor's shading is blue, low green land is not); kept at
    # half size for the roughness and lights.
    height = load("height", (HALF_W, HALF_H), "L").astype(np.float32) / 255.0
    half = np.asarray(Image.fromarray(colour).resize((HALF_W, HALF_H), Image.BILINEAR)).astype(np.int16)
    water_half = ((height < 2.5 / 255.0) & (half[..., 2] > half[..., 0] + 8)).astype(np.float32)
    del half

    # The surface and the clouds over it, in strips (memory): cover from the cloud map, a soft white a touch warm,
    # thin cloud letting the ground through. The ground a little brighter and richer than the raw mosaic (it is shot
    # through haze and reads dull under the game's sun).
    out = np.empty_like(colour)
    for y0 in range(0, COLOUR_H, 512):
        c = ta.srgb_to_linear(colour[y0:y0 + 512])
        c = np.clip(c * 1.12, 0.0, 1.0)
        grey = c.mean(axis=2, keepdims=True)
        c = np.clip(grey + (c - grey) * 1.10, 0.0, 1.0)
        cover = (clouds[y0:y0 + 512].astype(np.float32) / 255.0)
        cover = np.clip((cover - 0.06) / 0.94, 0.0, 1.0) ** 1.15
        white = np.array([0.80, 0.81, 0.83], np.float32)
        c = c * (1.0 - cover[..., None]) + white * cover[..., None]
        out[y0:y0 + 512] = ta.to_srgb8(c)
    del colour
    ta.write_r3tx(os.path.join(ta.OUT, "planet_color.r3tx"), ta.FORMAT_BC1, ta.colour_levels(out))
    Image.fromarray(out[::16, ::16]).save(os.path.join(ta.OUT, "planet_preview.png"))
    del out
    cover_half = np.asarray(Image.fromarray(clouds).resize((HALF_W, HALF_H), Image.BILINEAR)).astype(np.float32) / 255.0
    del clouds
    print("colour done", round(time.time() - t0), "s", flush=True)

    # Relief from the land heights (the sea is flat), as title_art's planet: x east, y north.
    ta.Planet.write_normals(height, cover_half)
    del height

    # Roughness: smooth sea, rough land, rougher cloud (title_art's rule, ice left out: the caps are cloud-white anyway).
    rough_src = np.asarray(Image.fromarray((water_half * 255).astype(np.uint8)).resize((ROUGH_W * 2, ROUGH_H * 2), Image.BILINEAR)).astype(np.float32) / 255.0
    cover_r = np.asarray(Image.fromarray((cover_half * 255).astype(np.uint8)).resize((ROUGH_W * 2, ROUGH_H * 2), Image.BILINEAR)).astype(np.float32) / 255.0
    ta.Planet.write_roughness(rough_src, cover_r, np.zeros_like(rough_src))

    # City lights: Black Marble's night picture without the faint glow of the ground, warm, dimmed under cloud.
    night = ta.srgb_to_linear(load("lights", (HALF_W, HALF_H), "L"))
    lights = np.clip((night - 0.02) / 0.98, 0.0, 1.0) * (1.0 - water_half)
    lights *= 1.0 - 0.8 * ta.smooth(0.2, 0.9, cover_half)
    warm = np.array([1.0, 0.62, 0.28], np.float32)
    ta.write_r3tx(os.path.join(ta.OUT, "planet_lights.r3tx"), ta.FORMAT_BC1, ta.colour_levels(ta.to_srgb8(lights[..., None] * warm)))
    print("planet from satellite pictures done", round(time.time() - t0), "s", flush=True)


if __name__ == "__main__":
    main()
