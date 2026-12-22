#!/usr/bin/env python3
"""Robotics facility kit: downloads the CC0 photo scans (and the preview scene's plants and sky) the kit is made from.

    python3 tools/robotics/fetch_scans.py <source folder>

Writes ph/<asset>/{diff,nor,rough,disp}.jpg (Poly Haven, 2K), acg/<Asset>/ (ambientCG, 2K), models/<name>/ and hdr/
(Poly Haven, only for scene.py's previews). Files already there are kept.
"""
import io
import json
import os
import sys
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor

PH = """blue_metal_plate concrete_floor_worn_001 concrete_floor_worn_02 concrete_wall_006 denmin_fabric_02 dirty_concrete
green_metal_rust metal_plate_02 painted_plaster_wall rosewood_veneer1 rust_coarse_01 rusty_metal_sheet weathered_planks
worn_mossy_plasterwall brown_mud_leaves_01 leafy_grass sparse_grass""".split()
ACG = """Leaking003 Leaking008 Metal009 Metal029 Metal032 PaintedMetal002 PaintedMetal004 PaintedMetal006 PaintedMetal011
PaintedPlaster017 Plastic010 Rubber004 Scratches003 Scratches005 SurfaceImperfections001 SurfaceImperfections003
SurfaceImperfections013 SurfaceImperfections015 SurfaceImperfections017""".split()
MODELS = """grass_medium_01 fern_02 island_tree_01 island_tree_02 calathea_orbifolia_01 shrub_02 anthurium_botany_01""".split()
SKY = "citrus_orchard_road_puresky"


def get(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "asset-fetch"}), timeout=120).read()


def save(path, url):
    if not os.path.exists(path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(get(url))


def files(name):
    return json.loads(get(f"https://api.polyhaven.com/files/{name}"))


def poly(out, name):
    maps = files(name)
    for key, short in (("Diffuse", "diff"), ("nor_gl", "nor"), ("Rough", "rough"), ("Displacement", "disp")):
        if key in maps:
            save(f"{out}/ph/{name}/{short}.jpg", maps[key]["2k"]["jpg"]["url"])


def ambient(out, name):
    d = f"{out}/acg/{name}"
    if os.path.isdir(d):
        return
    z = zipfile.ZipFile(io.BytesIO(get(f"https://ambientcg.com/get?file={name}_2K-JPG.zip")))
    os.makedirs(d)
    for n in z.namelist():
        if n.lower().endswith((".jpg", ".png")) and "NormalDX" not in n and "/" not in n:
            with open(os.path.join(d, os.path.basename(n)), "wb") as f:
                f.write(z.read(n))


def model(out, name):
    g = files(name)["gltf"]["1k"]["gltf"]
    root = os.path.realpath(f"{out}/models/{name}")
    save(f"{root}/{name}.gltf", g["url"])
    for rel, q in g["include"].items():
        path = os.path.realpath(os.path.join(root, rel))
        if path.startswith(root + os.sep):
            save(path, q["url"])


def main():
    out = sys.argv[1]
    jobs = [(poly, n) for n in PH] + [(ambient, n) for n in ACG] + [(model, n) for n in MODELS]
    with ThreadPoolExecutor(6) as ex:
        for (fn, name), done in [(j, ex.submit(j[0], out, j[1])) for j in jobs]:
            if done.exception():
                print("failed:", fn.__name__, name, done.exception())
    save(f"{out}/hdr/{SKY}.hdr", files(SKY)["hdri"]["2k"]["hdr"]["url"])


if __name__ == "__main__":
    main()
