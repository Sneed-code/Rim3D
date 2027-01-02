"""The stalls of the other races and their loose goods, drawn by Astra (project files ro6qp7/race_stalls), as pieces of the district rules: one row
each in data/city/district_pieces.json, and who keeps a stall in data/city/districts.json ("keepers").

    python3 rs_set.py --kit FOLDER [--out KIT --pictures NEW/textures --sheets materials/textures]        FOLDER/pieces/RS_*.glb, pieces_stalls.json

--out writes the models as the art step reads them (NAME_LOD0.glb, one mesh; Nanite makes the coarser ones), --pictures the material sheets they need.
"""
import argparse
import glob
import json
import math
import os
import re
import shutil
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nc_set  # noqa: E402

# Every slot of a piece is a draw of its own and a set of pictures: what is hardly seen on these wears its nearest neighbour.
SAME = {"KD_IronWorn": "KD_CastIron", "KD_Blade": "KD_Steel", "KD_Brass": "KD_BrassDull", "KD_Rosewood": "KD_Teak", "KD_Walnut": "KD_Teak", "KD_OakFine": "KD_Teak", "KD_Coal": "KD_Basalt",
        "KD_HideDark": "KD_Leather", "KD_Felt": "KD_Velvet", "KD_Cloth": "KD_Linen", "KD_Silk": "KD_Velvet", "KD_ClayPale": "KD_PotteryPale", "KD_Pottery": "KD_Clay", "KD_Horn": "KD_Bone",
        "KD_Limestone": "KD_Sandstone", "KD_MarbleGreen": "KD_Basalt", "KD_MarbleBlack": "KD_Basalt", "KD_Granite": "KD_Basalt", "KD_GlassBlue": "KD_GlassTeal", "KD_GlassClear": "NC_CLEAR"}
# And a stall of more slots than this gives the smallest of them to the next of their kind, by area, while they are small.
MOST = 16
SMALL = 1.2         # square metres; what is larger keeps its own, one looks at it
NEXT = {"KD_Copper": "KD_BrassDull", "KD_Bronze": "KD_BrassDull", "KD_Silver": "KD_SteelBrushed", "KD_SteelBrushed": "KD_Steel", "KD_Steel": "KD_CastIron", "KD_Sandstone": "KD_PotteryPale", "KD_Bone": "KD_PotteryPale",
        "KD_Plaster": "KD_PotteryPale", "KD_Clay": "KD_PotteryPale", "KD_Porcelain": "KD_Glaze", "KD_Glaze": "KD_PotteryPale", "KD_Slate": "KD_Basalt", "KD_Soil": "KD_Basalt", "KD_Canvas": "KD_Linen", "KD_Hessian": "KD_Linen",
        "KD_SailCloth": "KD_Linen", "KD_Velvet": "KD_Linen", "KD_Timber": "KD_Driftwood", "KD_Bamboo": "KD_Driftwood", "KD_BlackOak": "KD_Teak", "KD_GlassGreen": "KD_GlassTeal", "KD_GlassSmoke": "KD_GlassTeal", "KD_Liquid": "KD_Glaze"}
# What gives back less than soot is a hole in the picture, whatever lies on it (clean-shade.md): the black oak's sheet goes in lighter by this, and dark
# paint on these dark sheets is lifted to LEAST. Their own light, as a share, after that:
LIGHTER = {"KD_BlackOak": 7.0}
LIGHT = {"KD_BlackOak": .042, "KD_Slate": .035, "KD_Basalt": .027, "KD_Soil": .028, "KD_Leather": .029, "KD_Clay": .098, "KD_Velvet": .249, "KD_Canvas": .181}
LEAST = .024
RACES = {"Orc": "Orcoid", "Drow": "Drow", "Cat": "CatStrain", "Lizard": "LizardKin"}
OPEN = [8, 1]           # the hours a stall is kept, into the night; the rest of the day its keeper walks about
WALK_UNDER = 2.6        # metres; what hangs higher is in nobody's way


def one_mesh(path, name, out):
    """The same model as a single mesh in place: the tills and doors are models of their own there, and the art step reads one. Parts of one slot are joined."""
    raw = open(path, "rb").read()
    n = struct.unpack_from("<I", raw, 12)[0]
    g = json.loads(raw[20:20 + n])
    data = raw[20 + n + 8:]
    groups = {}

    def read(i):
        a, wide = g["accessors"][i], {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[g["accessors"][i]["type"]]
        code = {5121: "B", 5123: "H", 5125: "I", 5126: "f"}[a["componentType"]]
        v = g["bufferViews"][a["bufferView"]]
        at, step = v.get("byteOffset", 0) + a.get("byteOffset", 0), v.get("byteStride", struct.calcsize("<" + code * wide))
        rows = [struct.unpack_from("<" + code * wide, data, at + step * k) for k in range(a["count"])]
        top = {"B": 255.0, "H": 65535.0}.get(code) if a.get("normalized") else None
        return [tuple(c / top for c in r) for r in rows] if top else rows

    for node in g["nodes"]:
        if "mesh" not in node:
            continue
        if node.get("rotation") or node.get("scale") or (node.get("children") and node.get("translation")):
            raise SystemExit("%s: a turned or scaled part; apply it first" % path)
        t = node.get("translation", (0, 0, 0))
        for p in g["meshes"][node["mesh"]]["primitives"]:
            slot = g["materials"][p["material"]]["name"]
            slot = nc_set.slot_of(name, SAME.get(slot, slot))
            pos, nor, uv, col, idx = groups.setdefault(slot, ([], [], [], [], []))
            first, at = len(pos), p["attributes"]
            pos += [(q[0] + t[0], q[1] + t[1], q[2] + t[2]) for q in read(at["POSITION"])]
            nor += read(at["NORMAL"])
            uv += read(at["TEXCOORD_0"])
            col += [(tuple(c) + (1.0,))[:4] for c in read(at["COLOR_0"])]
            idx += [first + i[0] for i in read(p["indices"])]
    def area(slot):
        pos, idx = groups[slot][0], groups[slot][4]
        whole = 0.0
        for k in range(0, len(idx), 3):
            a, b, c = (pos[i] for i in idx[k:k + 3])
            u, v = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
            whole += math.hypot(u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]) * .5
        return whole
    sizes = {s: area(s) for s in groups} if len(groups) > MOST else {}
    while len(groups) > MOST:
        small = min((s for s in groups if NEXT.get(s) in groups), key=sizes.get, default=None)
        if small is None or sizes[small] > SMALL:
            break
        into, part = groups[NEXT[small]], groups.pop(small)
        first = len(into[0])
        for k in range(4):
            into[k].extend(part[k])
        into[4].extend(first + i for i in part[4])
        sizes[NEXT[small]] += sizes[small]
        print("   ", name, small, "%.2f m2 wears" % sizes[small], NEXT[small])
    for slot, light in LIGHT.items():
        if slot in groups:
            col, idx = groups[slot][3], groups[slot][4]
            mean = sum(.2126 * col[i][0] + .7152 * col[i][1] + .0722 * col[i][2] for i in idx) / len(idx)
            up = max(1.0, LEAST / max(1e-4, light * mean))
            groups[slot][3][:] = [(min(1.0, c[0] * up), min(1.0, c[1] * up), min(1.0, c[2] * up), c[3]) for c in col]
    if out:
        blob, views, accs, prims = bytearray(), [], [], []

        def put(rows, code, kind, target, bounds=False):
            flat = [c for r in rows for c in (r if isinstance(r, tuple) else (r,))]
            views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": 4 * len(flat), "target": target})
            blob.extend(struct.pack("<%d%s" % (len(flat), code), *flat))
            a = {"bufferView": len(views) - 1, "componentType": 5126 if code == "f" else 5125, "count": len(rows), "type": kind}
            if bounds:
                a["min"], a["max"] = [[f(r[k] for r in rows) for k in range(3)] for f in (min, max)]
            accs.append(a)
            return len(accs) - 1
        for m, (pos, nor, uv, col, idx) in enumerate(groups.values()):
            prims.append({"attributes": {"POSITION": put(pos, "f", "VEC3", 34962, True), "NORMAL": put(nor, "f", "VEC3", 34962), "TEXCOORD_0": put(uv, "f", "VEC2", 34962),
                                         "COLOR_0": put(col, "f", "VEC4", 34962)}, "indices": put(idx, "I", "SCALAR", 34963), "material": m})
        head = json.dumps({"asset": {"version": "2.0", "generator": "rs_set.py"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": name, "mesh": 0}], "meshes": [{"name": name, "primitives": prims}],
                           "materials": [{"name": s} for s in groups], "accessors": accs, "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}, separators=(",", ":")).encode()
        head += b" " * (-len(head) % 4)
        with open(os.path.join(out, name + "_LOD0.glb"), "wb") as f:
            f.write(struct.pack("<4sIIII", b"glTF", 2, 28 + len(head) + len(blob), len(head), 0x4E4F534A) + head + struct.pack("<II", len(blob), 0x004E4942) + blob)
    points = [(q[0], -q[2], q[1]) for v in groups.values() for q in v[0]]
    return points, sum(len(v[4]) // 3 for v in groups.values()), sorted(groups)


def lighter(path, by, out):
    """A sheet that gives back `by` times the light, its grain as strong as it was."""
    from PIL import Image
    table = [min(255, round(255 * min(1.0, by * (v / 255) ** 2.2) ** (1 / 2.2))) for v in range(256)]
    Image.open(path).convert("RGB").point(table * 3).save(out, quality=92)


def hull(solid):
    """A box of pieces_stalls.json (middle, size, turn in radians) as its eight corners; turned ones about z only."""
    (x, y, z), (w, d, h), (rx, ry, rz) = solid
    if abs(rx) + abs(ry) > 1e-3:
        w, d, h = w * abs(math.cos(ry)) + h * abs(math.sin(ry)), d * abs(math.cos(rx)) + h * abs(math.sin(rx)), h * abs(math.cos(rx) * math.cos(ry)) + d * abs(math.sin(rx)) + w * abs(math.sin(ry))
    c, s = math.cos(rz), math.sin(rz)
    return [round(v, 2) for a in (-.5, .5) for b in (-.5, .5) for e in (-.5, .5) for v in (x + a * w * c - b * d * s, y + a * w * s + b * d * c, max(0.0, z + e * h))]


def main():
    ask = argparse.ArgumentParser()
    ask.add_argument("--kit", required=True)
    ask.add_argument("--out")
    ask.add_argument("--pictures")
    ask.add_argument("--sheets", help="the shared material set's pictures (project files materials/textures)")
    a = ask.parse_args()
    book = json.load(open(nc_set.BOOK, encoding="utf-8"))
    notes = json.load(open(os.path.join(a.kit, "pieces_stalls.json"), encoding="utf-8"))
    keepers, used = {}, set()
    for path in sorted(glob.glob(os.path.join(a.kit, "pieces", "RS_*.glb"))):
        name = os.path.basename(path)[:-4]
        points, tris, slots = one_mesh(path, name, a.out)
        used |= set(slots)
        note = notes[name]
        goods = name.startswith("RS_Goods_")
        book["pieces"][name] = {"box": [round(f(p[k] for p in points), 2) for f in (min, max) for k in range(3)], "tris": [max(12, int(tris * s)) for s in nc_set.SHARES], "slots": slots, "nanite": True,
                                "solid": [] if goods else [hull(s) for s in note["solids"] if s[0][2] - s[1][2] * .5 < WALK_UNDER]}
        race = RACES[re.sub("^RS_(Goods_)?", "", name).split("_")[0]]
        at = note.get("sockets", {})
        row = {"race": race}
        if not goods:
            row.update({"at": at["Keeper"][:2], "lamp": at["Lamp"], "hours": OPEN})
            if "Steam" in at:
                row["steam"] = at["Steam"]
        keepers[name] = row
        print(name, tris, len(slots), "slots")
    with open(nc_set.BOOK, "w", encoding="utf-8", newline="\n") as f:
        f.write(nc_set.dump(book))
    print("keepers for data/city/districts.json:")
    print(",\n".join("    %s: %s" % (json.dumps(k), json.dumps(v)) for k, v in keepers.items()))
    if a.pictures:
        os.makedirs(a.pictures, exist_ok=True)
        for s in sorted(used):
            for kind in ("BaseColor", "ORM", "Normal"):
                f = os.path.join(a.sheets, "T_%s_%s.jpg" % (s, kind))
                if s in LIGHTER and kind == "BaseColor" and os.path.exists(f):
                    lighter(f, LIGHTER[s], os.path.join(a.pictures, "T_KDC_%s_BaseColor.jpg" % s[3:]))
                elif s.startswith("KD_") and os.path.exists(f):
                    shutil.copy(f, a.pictures)


if __name__ == "__main__":
    main()
