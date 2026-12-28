#!/usr/bin/env python3
"""What a district asks of the graphics card, worked out without the game: triangles, pieces and draws at each setting.

    python3 cost.py --tool build/district --scene data/city/scenes/harbourside.json [--borrowed BORROWED/borrowed.json] [--eye X,Y,Z ...] [--top 8]

Counts what the game would draw all round an eye point (no culling behind the camera or behind walls, so it is an upper
limit): pieces inside their view distance, each at the detail level its size on the screen asks for. Nanite pieces cost less
than this in the game. Plants come from the plant library and are listed apart, by number only."""
import argparse
import collections
import json
import math
import os
import subprocess
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "../../../data/city")
SCREEN = (1.0, .45, .18, .06)
FOV = math.radians(62)


def rows(borrowed):
    """name: (triangles per level, number of materials, box)"""
    out = {}
    for path in [os.path.join(DATA, "district_pieces.json")] + ([borrowed] if borrowed else []):
        for k, p in json.load(open(path))["pieces"].items():
            out[k] = p["tris"], len(set(p["slots"])), p["box"]
    return out


def level(size, away):
    """Unreal's rule: the last level whose screen size is still above the sphere's share of the screen."""
    share = size / math.tan(FOV / 2) / max(away, .1)
    k = 0
    for i, s in enumerate(SCREEN):
        if share < s:
            k = i
    return k


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tool", required=True)
    ap.add_argument("--scene", required=True)
    ap.add_argument("--borrowed", help="borrowed.json beside the ready-made pieces (export_borrowed.py)")
    ap.add_argument("--eye", action="append", help="X,Y,Z in the layout's metres; the way into the square when left out")
    ap.add_argument("--reach", default="272", help="metres from the focus a player can stand: half the diagonal of the map")
    ap.add_argument("--top", type=int, default=8)
    a = ap.parse_args()
    known = rows(a.borrowed)
    for detail in ("low", "medium", "high", "ultra"):
        with tempfile.NamedTemporaryFile(suffix=".json") as f:
            subprocess.run([a.tool, "--scene", a.scene, "--districts", os.path.join(DATA, "districts.json"), "--detail", detail, "--reach", a.reach, "--out", f.name], check=True, stdout=subprocess.DEVNULL)
            d = json.load(open(f.name))
        c = next((q for q in d.get("commons", ()) if q["ringway"]), None)
        x, y = (c["x"], c["y"]) if c else json.load(open(a.scene))["focus"]
        for eye in a.eye or ["%f,%f,1.62" % (x, y)]:
            ex, ey, ez = (float(v) for v in eye.split(","))
            tris, drawn, full, plants = collections.Counter(), 0, 0, 0
            unknown = collections.Counter()
            draws = 0
            for key, list_ in d["pieces"].items():
                name, see = key.split("@")[0], d["see"][key]
                near = [p for p in list_ if not see or math.dist(p[:3], (ex, ey, ez)) < see]
                if name not in known:
                    unknown[name] += len(near)
                    plants += len(near)
                    continue
                t, slots, b = known[name]
                draws += slots * bool(near)
                for p in near:
                    size = .5 * math.hypot((b[3] - b[0]) * p[6], (b[4] - b[1]) * p[7], (b[5] - b[2]) * p[8])
                    tris[name] += t[level(size, math.dist(p[:3], (ex, ey, ez)))]
                    full += t[0]
                drawn += len(near)
            print("%-7s %6d of %6d pieces, %5.1f M triangles (%5.1f M without detail levels), %4d draws, %3d lamps, %d plants" %
                  (detail, drawn + plants, sum(len(v) for v in d["pieces"].values()), sum(tris.values()) / 1e6, full / 1e6, draws, d["lamps"], plants))
            print("        most:", ", ".join("%s %.2f M" % (k, v / 1e6) for k, v in tris.most_common(a.top)))
    if unknown:
        print("not in the kit lists (plant library):", ", ".join(sorted(unknown)))


if __name__ == "__main__":
    main()
