"""The tower centre's kit, drawn by Astra (project files vfermz/kit), as pieces of the district rules (docs/design/city-layers.md): measures every
model and writes its row into data/city/district_pieces.json: box, triangles by distance, slots, and the solid shape people walk round.

    python3 nc_set.py --kit FOLDER        FOLDER/pieces/NC_*.glb
"""
import argparse
import glob
import json
import math
import os
import re
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
BOOK = os.path.join(HERE, "../../../data/city/district_pieces.json")
SHARES = (1.0, 0.5, 0.2, 0.06)          # of its triangles, near to far


def read(path):
    """Points (metres, Z up) and triangles of a model without bringing in a modelling program, and its slots."""
    raw = open(path, "rb").read()
    n = struct.unpack_from("<I", raw, 12)[0]
    g = json.loads(raw[20:20 + n])
    data = raw[20 + n + 8:]
    points, tris = [], 0

    def accessor(i, code, wide):
        a = g["accessors"][i]
        v = g["bufferViews"][a["bufferView"]]
        at = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        step = v.get("byteStride", struct.calcsize("<" + code * wide))
        return [struct.unpack_from("<" + code * wide, data, at + step * k) for k in range(a["count"])]

    for node in g["nodes"]:
        if "mesh" not in node:
            continue
        t, s = node.get("translation", (0, 0, 0)), node.get("scale", (1, 1, 1))
        for p in g["meshes"][node["mesh"]]["primitives"]:
            points += [(q[0] * s[0] + t[0], -(q[2] * s[2] + t[2]), q[1] * s[1] + t[1]) for q in accessor(p["attributes"]["POSITION"], "f", 3)]
            tris += g["accessors"][p["indices"]]["count"] // 3
    return points, tris, sorted({m["name"] for m in g.get("materials", [])})


def box(x0, y0, z0, x1, y1, z1):
    return [round(v, 2) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1) for v in (x, y, z)]


def post(r, z0, z1):
    return [round(v, 2) for k in range(8) for z in (z0, z1) for v in (r * math.cos(math.pi * k / 4), r * math.sin(math.pi * k / 4), z)]


def solids(name, points):
    """What of it is in the way of somebody on foot. Heights count from the piece's own zero."""
    if name in ("NC_DeckStair", "NC_DeckEscalator"):  # its cheeks; the steps are the map's (Map::layStair)
        return [box(x - 0.1, -7.5, -9, x + 0.1, 7.5, 1.0) for x in ((-1.4, 1.4) if name.endswith("Stair") else (-1.4, 0.0, 1.4))]
    if name.startswith("NC_DeckColumn"):
        return [post(0.92, -9, -1.5)]
    if name == "NC_DeckSlab_Tree":
        return [post(1.62, 0, 0.9)]
    if name == "NC_DeckEdge":
        return [box(-3, -0.35, 0, 3, -0.12, 1.1)]
    if name == "NC_DeckEdge_Planter":
        return [box(-3, -0.5, 0, 3, 1.1, 0.98)]
    if name == "NC_DeckPavilion":  # two legs and two benches: one goes in between them
        return []
    if re.match("NC_(DeckSlab|DeckEdge_Corner|Bridge|Roof|Sign|EdgeOverhang|EdgeBand|EdgeLine|EdgeTerrace)", name):
        return []
    if re.match("NC_(StreetDuct|StreetCables|Screen_(Wide|Tall|Corner|Blade|Ticker|Giant))", name):
        return []
    if name == "NC_StreetGate":
        return [box(x - 0.3, -0.4, 0, x + 0.3, 0.4, 3.0) for x in (-2.2, 2.2)]
    if name == "NC_StreetLamp":
        return [post(0.28, 0, 3.0)]
    low = [p for p in points if p[2] < 2.1]
    if not low:
        return []
    x0, x1 = min(p[0] for p in low), max(p[0] for p in low)
    y0, y1 = min(p[1] for p in low), max(p[1] for p in low)
    if re.match("NC_(Wall|Glass)", name):
        y1 = max(y1, 0.3)
    top = max(p[2] for p in points)
    if name in ("NC_StreetPillar", "NC_Screen_Pillar"):
        return [post(max(x1, y1), 0, 2.5)]
    return [box(x0, y0, 0, x1, y1, min(top, 3.0))]


def main():
    ask = argparse.ArgumentParser()
    ask.add_argument("--kit", required=True)
    a = ask.parse_args()
    book = json.load(open(BOOK, encoding="utf-8"))
    rows = book["pieces"]
    for path in sorted(glob.glob(os.path.join(a.kit, "pieces", "NC_*.glb"))):
        name = os.path.basename(path)[:-4]
        points, tris, slots = read(path)
        rows[name] = {"box": [round(f(p[k] for p in points), 2) for f in (min, max) for k in range(3)], "tris": [max(12, int(tris * s)) for s in SHARES], "slots": slots, "nanite": not {"NC_CLEAR", "NC_HOLO", "NC_WATER"} & set(slots),
                      "solid": solids(name, points)}
    with open(BOOK, "w", encoding="utf-8", newline="\n") as f:
        f.write(dump(book))
    print(sum(k.startswith("NC_") for k in rows), "pieces")


def dump(book):
    """One piece to a line, as export_kit.py writes it."""
    head = {k: v for k, v in book.items() if k != "pieces"}
    rows = book["pieces"]
    return json.dumps(head)[:-1] + ', "pieces": {\n' + ",\n".join("%s: %s" % (json.dumps(k), json.dumps(rows[k], separators=(",", ":"))) for k in sorted(rows)) + "\n}}\n"


if __name__ == "__main__":
    main()
