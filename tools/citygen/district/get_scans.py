#!/usr/bin/env python3
"""Downloads the photo scans the district's materials use from Poly Haven (CC0): diff.jpg, nor.jpg (green up), rough.jpg each.

    python3 get_scans.py --out DIR [--size 2k]

Which ones: every scan named in data/city/district_materials.json. What is there already is kept."""
import argparse
import concurrent.futures
import json
import os
import urllib.request

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..")
ALWAYS = ["concrete_wall_007", "concrete_wall_008", "hessian_230", "rough_linen", "rusty_painted_metal"]  # named by the art step itself
MAPS = {"Diffuse": "diff", "nor_gl": "nor", "Rough": "rough"}


def fetch(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "texture-fetch/1.0"}), timeout=120).read()


def wanted():
    table = json.load(open(os.path.join(ROOT, "data", "city", "district_materials.json")))
    names = set(ALWAYS)
    for finish in table.pop("finishes"):
        names.update(finish[:2])
    for row in table.values():
        names.update(row[k] for k in ("sid", "second", "fresh") if row.get(k))
    return sorted(names)


def one(name, out, size):
    folder = os.path.join(out, name)
    missing = [m for m, f in MAPS.items() if not os.path.exists(os.path.join(folder, f + ".jpg"))]
    if not missing:
        return "kept"
    files = json.loads(fetch("https://api.polyhaven.com/files/" + name))
    os.makedirs(folder, exist_ok=True)
    for m in missing:
        data = fetch(files[m][size]["jpg"]["url"])
        part = os.path.join(folder, MAPS[m] + ".part")
        with open(part, "wb") as f:
            f.write(data)
        os.replace(part, os.path.join(folder, MAPS[m] + ".jpg"))
    return "downloaded"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", required=True)
    ap.add_argument("--size", default="2k")
    a = ap.parse_args()
    names = wanted()
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        for name, what in zip(names, pool.map(lambda n: one(n, a.out, a.size), names)):
            print(name, what, flush=True)


if __name__ == "__main__":
    main()
