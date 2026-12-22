#!/usr/bin/env python3
"""Packs layout tiles and the highways module's output into one small scene file the game loads.

    python3 scene.py --tile C4.json [--tile ...] --highway hw.json --focus 2810,3610 --radius 215 --out data/city/scenes/harbourside.json

The scene keeps the layout tile's own format (ColonySim/CityDistrict.h reads it with readLayoutTile), only with what the
district rules use, and the highway in the highways module's format with only the pieces that are drawn."""
import argparse
import json

STREET = ("kind", "district", "width", "points")
PLOT = ("type", "x", "y", "w", "d", "yaw", "storeys", "access")
PIECE = ("meshId", "routeId", "index", "x", "y", "z", "yawDeg", "pitchDeg", "rollDeg", "lengthM", "widthM", "heightM", "scaleY", "scaleZ")


def short(v):
    if isinstance(v, float):
        v = round(v, 4)
        return int(v) if v == int(v) else v
    return [short(x) for x in v] if isinstance(v, list) else v


def pick(row, keys):
    return {k: short(row[k]) for k in keys if k in row}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tile", action="append", required=True)
    ap.add_argument("--highway", required=True)
    ap.add_argument("--focus", required=True)
    ap.add_argument("--radius", type=float, default=215)
    ap.add_argument("--seed", type=int, default=6650)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    out = {"focus": [float(v) for v in a.focus.split(",")], "radius": a.radius, "seed": a.seed, "streets": {}, "plots": {}, "terrain": {"water": []}}
    for path in a.tile:
        t = json.load(open(path))
        for k, s in t["streets"].items():
            out["streets"].setdefault(k, pick(s, STREET))
        for k, p in t["plots"].items():
            q = pick(p, PLOT)
            if isinstance(p.get("arcade"), dict):
                q["arcade"] = pick(p["arcade"], ("freeWidth",))
            out["plots"].setdefault(k, q)
        out["terrain"]["water"] += short(t.get("terrain", {}).get("water", []))
    out["pieces"] = [pick(p, PIECE) for p in json.load(open(a.highway))["pieces"]]
    with open(a.out, "w") as f:
        json.dump(out, f, separators=(",", ":"))


if __name__ == "__main__":
    main()
