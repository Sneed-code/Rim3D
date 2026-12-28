#!/usr/bin/env python3
"""How much light the walls, floors and ground throw back, and the one rule for it (docs/design/clean-shade.md).

  python3 tools/reflectance.py                     check the lists (GitHub runs this; no pictures needed)
  python3 tools/reflectance.py --measure           download small copies of the pictures the lists name and write assets/reflectance.json

Shade is lit by light that bounces. A surface that gives back 1% of it makes the next one a hundred times darker, and the picture there is
grain. Real things lie between soot (0.02) and fresh snow (0.8): a surface of ours, as its material draws it, must be on average between
DARKEST and BRIGHTEST. Too dark a tint is put right in assets/stuff_textures.json by hand; a ground photo that is too dark is brightened as
it is downloaded (lift, called by tools/terrain_textures.py): by one factor for the whole picture, so its grain and contrast stay.
"""
import argparse
import io
import json
import sys
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MEANS = ROOT / "assets" / "reflectance.json"
STUFF = ROOT / "assets" / "stuff_textures.json"
TERRAIN = ROOT / "assets" / "terrain_textures.json"
DARKEST, BRIGHTEST = 0.03, 0.8
LUMA = (0.2126, 0.7152, 0.0722)
AGENT = {"User-Agent": "Rim3D-reflectance"}


def linear(v):
    """An sRGB value from 0 to 1 as light."""
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4


def key(info):
    return f"{info['source']}:{info['id']}"


def drawn(mean, info):
    """The average light a surface gives back as M_Surface draws it (SurfaceMaterialsCommandlet.cpp): saturation round the grey, then the tint."""
    grey = sum(m * w for m, w in zip(mean, LUMA))
    s = info.get("saturation", 1.0)
    return sum(w * (grey + (m - grey) * s) * t ** 2.2 for m, w, t in zip(mean, LUMA, info.get("tint", (1.0, 1.0, 1.0))))


def tinted_floors():
    """Surfaces whose picture is a grey for the stone's or cloth's own colour to go on (visual.tintByStuff): they may be bright."""
    out = set()
    for f in (ROOT / "data" / "defs" / "Terrain").glob("*.json"):
        for d in json.loads(f.read_text(encoding="utf-8")):
            v = d.get("visual") or {}
            if v.get("tintByStuff") and "floorSurface" in v:
                out.add(v["floorSurface"])
    return out


def gain_for(mean):
    """What a ground photo is multiplied with (light, not picture values): 1 unless it is too dark."""
    return max(1.0, DARKEST / max(sum(m * w for m, w in zip(mean, LUMA)), 1e-4))


def lift(picture, info):
    """Brightens a downloaded ground photo that is too dark, once. True if it did."""
    mean = json.loads(MEANS.read_text(encoding="utf-8")).get(key(info))
    stamp = picture.with_suffix(".lifted")
    if mean is None or gain_for(mean) <= 1.0 or stamp.exists() or not picture.exists():
        return False
    from PIL import Image
    gain = gain_for(mean)
    back = lambda v: 12.92 * v if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055
    table = [round(255 * min(back(linear(i / 255) * gain), 1.0)) for i in range(256)]
    with Image.open(picture) as image:
        new = image.convert("RGB").point(table * 3)
    new.save(picture, quality=95, subsampling=0)
    stamp.write_text(f"{gain:.3f}\n", encoding="utf-8")
    return True


def check():
    means = json.loads(MEANS.read_text(encoding="utf-8"))
    wrong = []
    bright_ok = tinted_floors()
    for name, info in json.loads(STUFF.read_text(encoding="utf-8"))["surfaces"].items():
        if info["source"] == "local":
            continue
        mean = means.get(key(info))
        if mean is None:
            wrong.append(f"{name}: {key(info)} was never measured: python3 tools/reflectance.py --measure")
            continue
        light = drawn(mean, info)
        if light < DARKEST:
            wrong.append(f"{name} gives back {light:.3f} of the light, less than {DARKEST}: raise its tint by {(DARKEST / light) ** (1 / 2.2):.2f}")
        elif light > BRIGHTEST and name not in bright_ok:
            wrong.append(f"{name} gives back {light:.3f} of the light, more than snow ({BRIGHTEST}), and loses its grain: lower its tint by {(BRIGHTEST / light) ** (1 / 2.2):.2f}")
    for name, info in json.loads(TERRAIN.read_text(encoding="utf-8"))["layers"].items():
        if info["source"] in ("local", "asset"):
            continue
        for one in (info, *(f if isinstance(f, dict) else {"source": info["source"], "id": f} for f in info.get("fallbacks", ()))):
            if key(one) not in means:
                wrong.append(f"ground {name}: {key(one)} was never measured: python3 tools/reflectance.py --measure")
    return wrong


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=120) as r:
        return r.read()


def picture_of(source, name):
    if source == "repo":
        return (ROOT / f"{name}_color.jpg").read_bytes()
    if source == "polyhaven":
        return get(json.loads(get(f"https://api.polyhaven.com/files/{name}"))["Diffuse"]["1k"]["jpg"]["url"])
    z = zipfile.ZipFile(io.BytesIO(get(f"https://ambientcg.com/get?file={name}_1K-JPG.zip")))
    return z.read(next(n for n in z.namelist() if n.endswith("_Color.jpg")))


def measure():
    from concurrent.futures import ThreadPoolExecutor
    from PIL import Image
    means = json.loads(MEANS.read_text(encoding="utf-8")) if MEANS.exists() else {}
    wanted = {}
    for f, part in ((STUFF, "surfaces"), (TERRAIN, "layers")):
        for info in json.loads(f.read_text(encoding="utf-8"))[part].values():
            for one in (info, *(f if isinstance(f, dict) else {"source": info["source"], "id": f} for f in info.get("fallbacks", ()))):
                if one["source"] not in ("local", "asset") and (key(one) not in means or one["source"] == "repo"):
                    wanted[key(one)] = one

    def mean_of(info):
        try:
            with Image.open(io.BytesIO(picture_of(info["source"], info["id"]))) as image:
                counts = image.convert("RGB").histogram()
        except Exception as e:  # a name that is gone: the check says so
            return f"{type(e).__name__}: {e}"
        return [round(sum(linear(i / 255) * n for i, n in enumerate(counts[c * 256:c * 256 + 256])) / sum(counts[:256]), 4) for c in range(3)]

    with ThreadPoolExecutor(8) as pool:
        for name, mean in zip(wanted, pool.map(mean_of, wanted.values())):
            if isinstance(mean, str):
                print(f"reflectance: {name}: {mean}")
            else:
                means[name] = mean
    MEANS.write_text("{\n" + ",\n".join(f' "{k}": {json.dumps(means[k])}' for k in sorted(means)) + "\n}\n", encoding="utf-8")
    print(f"reflectance: {len(means)} pictures in {MEANS.relative_to(ROOT)}, {len(wanted)} looked at now")


def main():
    ask = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ask.add_argument("--measure", action="store_true")
    if ask.parse_args().measure:
        measure()
    wrong = check()
    for w in wrong:
        print("reflectance:", w)
    print(f"reflectance: {len(wrong)} problem(s)")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
