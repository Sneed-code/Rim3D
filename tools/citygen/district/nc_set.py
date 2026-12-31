"""The tower centre's kit, drawn by Astra (project files vfermz/kit), as pieces of the district rules (docs/design/city-layers.md): measures every
model and writes its row into data/city/district_pieces.json: box, triangles by distance, slots, and the solid shape people walk round.

    python3 nc_set.py --kit FOLDER [--out KIT --pictures BORROWED/textures]        FOLDER/pieces/NC_*.glb

--out writes the models as the art step reads them (NAME_LOD0.glb; the game makes the coarser ones itself), --pictures the material sheets and the
adverts: lying ones, standing ones and the news strip each on a sheet of its own, which is why a screen's slot becomes NC_SCREENW, T or K.
"""
import argparse
import glob
import json
import math
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from calm_metals import SHEETS  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
BOOK = os.path.join(HERE, "../../../data/city/district_pieces.json")
SHARES = (1.0, 0.5, 0.2, 0.06)          # of its triangles, near to far


LYING = ("NC_Screen_Wide", "NC_Screen_Giant", "NC_Screen_Corner")


# Good pieces that no rule places yet: kept with the originals (project files vfermz/kit), left out of the game until one does.
SPARE = {"NC_BridgePort", "NC_DeckHatch", "NC_DeckLift", "NC_EdgeGlass_Round", "NC_EdgeTerrace", "NC_RoofSignFrame", "NC_Screen_Corner", "NC_StreetCables", "NC_StreetGate"}


FITTED = re.compile(r"NC_(WallBase|CorpBase|GlassLobby)_(Shop_|(\w+_)?[BC]$|Wash)")   # shops and halls with a face of their own: one wall finish wherever they stand
LATER = re.compile(r"NC_(SignBlade_(0[89]|1\d)|SignRoofline|WallClutter|StreetPile)")   # the second lot's lettering has a sheet of its own under the third's name


def slot_of(name, slot):
    if slot == "KD_IronWorn":  # one bin alone asks for it: no sheet of its own for that
        return "KD_CastIron"
    if slot == "NC_PRINT3" and LATER.match(name):
        return "NC_PRINT4"
    if slot in ("NC_SCREEN", "NC_HOLO"):
        return "NC_SCREENW" if name in LYING else "NC_SCREENK" if name == "NC_Screen_Ticker" else "NC_SCREENT"
    return slot


def write(path, name, out):
    """The same model with its slots' names as the game's material table has them."""
    raw = open(path, "rb").read()
    n = struct.unpack_from("<I", raw, 12)[0]
    g = json.loads(raw[20:20 + n])
    for m in g.get("materials", []):
        m["name"] = slot_of(name, m["name"])
    head = json.dumps(g, separators=(",", ":")).encode()
    head += b" " * (-len(head) % 4)
    rest = raw[20 + n:]
    with open(os.path.join(out, name + "_LOD0.glb"), "wb") as f:
        f.write(struct.pack("<4sIIII", b"glTF", 2, 20 + len(head) + len(rest), len(head), 0x4E4F534A) + head + rest)


def pictures(kit, out, used):
    """The sheets the slots of nc_materials.py name. Sizes are powers of two, so that the game can stream them."""
    from PIL import Image
    Image.MAX_IMAGE_PIXELS = None
    import shutil
    for f in sorted(glob.glob(os.path.join(kit, "textures", "T_KD*.jpg"))):
        kind = os.path.basename(f)[2:].rsplit("_", 1)[0].replace("KDC_", "KD_")
        if kind in used and not (kind[3:] in SHEETS and f.endswith(("KD_%s_BaseColor.jpg" % kind[3:], "KD_%s_ORM.jpg" % kind[3:]))):
            shutil.copy(f, out)
    for f in sorted(glob.glob(os.path.join(kit, "textures", "T_NC_Print*.png"))):
        Image.open(f).convert("RGB").save(os.path.join(out, os.path.basename(f)[:-4] + ".jpg"), quality=92)
    ads = [Image.open(os.path.join(kit, "textures", "ads", "ad_%02d.jpg" % k)).convert("RGB") for k in range(16)]
    for name, first, cols, wide, high in (("Lying", 0, 2, 1024, 512), ("Standing", 8, 4, 512, 1024)):
        sheet = Image.new("RGB", (2048, 2048))
        for k in range(8):
            sheet.paste(ads[first + k].resize((wide, high), Image.LANCZOS), (k % cols * wide, k // cols * high))
        sheet.save(os.path.join(out, "T_NC_Ads%s.jpg" % name), quality=92)
    strip = Image.new("RGB", (4096, 256))
    for k in range(2):
        strip.paste(Image.open(os.path.join(kit, "textures", "ads", "ticker_%d.png" % k)).convert("RGB").resize((4096, 128), Image.LANCZOS), (0, 128 * k))
    strip.save(os.path.join(out, "T_NC_AdsStrip.jpg"), quality=94)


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
    return points, tris, sorted({slot_of(os.path.basename(path)[:-4], m["name"]) for m in g.get("materials", [])})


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
    if name == "NC_DeckSlab_Hatch":  # the guard round it
        return [box(-0.9, -0.7, 0, 0.9, 0.7, 1.1)]
    if re.match("NC_Deck(Mend|Drain|Traces|Mat)", name):  # one walks over it
        return []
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
    if name == "NC_DeckGrove":
        return [post(max(x1, y1), 0, 1.3)]
    if name in ("NC_StreetPillar", "NC_Screen_Pillar"):
        return [post(max(x1, y1), 0, 2.5)]
    return [box(x0, y0, 0, x1, y1, min(top, 3.0))]


def main():
    ask = argparse.ArgumentParser()
    ask.add_argument("--kit", required=True)
    ask.add_argument("--out")
    ask.add_argument("--pictures")
    a = ask.parse_args()
    book = json.load(open(BOOK, encoding="utf-8"))
    rows = book["pieces"]
    for name in SPARE & set(rows):
        del rows[name]
    for path in sorted(glob.glob(os.path.join(a.kit, "pieces", "NC_*.glb"))):
        name = os.path.basename(path)[:-4]
        if name in SPARE:
            continue
        points, tris, slots = read(path)
        if a.out:
            write(path, name, a.out)
        rows[name] = {"box": [round(f(p[k] for p in points), 2) for f in (min, max) for k in range(3)], "tris": [max(12, int(tris * s)) for s in SHARES], "slots": slots, "nanite": True,
                      "solid": solids(name, points)}
        if FITTED.match(name):
            rows[name]["fitted"] = 10
        if name.startswith(("NC_DeckColumn", "NC_WallBase", "NC_GlassBase", "NC_WallCore", "NC_WallLobby", "NC_GlassLobby", "NC_StreetLamp")):
            # What stands about keeps clear of the part it could touch, not of the arms and canopies over it.
            low = rows[name]["box"][2]
            part = [p for p in points if p[2] < low + 2.4]
            rows[name]["foot"] = [round(f(p[k] for p in part), 2) for f in (min, max) for k in range(3)]
    with open(BOOK, "w", encoding="utf-8", newline="\n") as f:
        f.write(dump(book))
    if a.pictures:
        pictures(a.kit, a.pictures, {s for k, r in rows.items() if k.startswith("NC_") for s in r["slots"]})
    print(sum(k.startswith("NC_") for k in rows), "pieces")


def dump(book):
    """One piece to a line, as export_kit.py writes it."""
    head = {k: v for k, v in book.items() if k != "pieces"}
    rows = book["pieces"]
    return json.dumps(head)[:-1] + ', "pieces": {\n' + ",\n".join("%s: %s" % (json.dumps(k), json.dumps(rows[k], separators=(",", ":"))) for k in sorted(rows)) + "\n}}\n"


if __name__ == "__main__":
    main()
