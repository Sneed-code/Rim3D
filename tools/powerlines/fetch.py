#!/usr/bin/env python3
"""Power line kit: downloads the CC0 scans it is made of (Poly Haven, ambientCG).

    python3 tools/powerlines/fetch.py <source folder>

The robotics facility's scans (tools/robotics/fetch_scans.py), willow bark, and Poly Haven's "Modular Electricity Poles":
photographed and modelled fittings (insulators, cut-outs, transformer, clamps, step bolts) in 4K.
"""
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "robotics"))
import fetch_scans  # noqa: E402


def main():
    out = sys.argv[1]
    subprocess.run([sys.executable, fetch_scans.__file__, out], check=True)
    for name in ("bark_willow", "oak_wood_planks", "gravel_floor", "rough_concrete"):
        fetch_scans.poly(out, name)
    name = "modular_electricity_poles"
    g = fetch_scans.files(name)["gltf"]["4k"]["gltf"]
    root = os.path.realpath(f"{out}/parts/{name}")
    fetch_scans.save(f"{root}/{name}.gltf", g["url"])
    for rel, q in g["include"].items():
        path = os.path.realpath(os.path.join(root, rel))
        if path.startswith(root + os.sep):
            fetch_scans.save(path, q["url"])


if __name__ == "__main__":
    main()
