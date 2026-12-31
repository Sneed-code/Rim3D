#!/usr/bin/env python3
"""Finds plain surfaces: model parts with a flat colour, no bumps, one gloss, or too few pixels (docs/design/micro-surfaces.md).

  python3 tools/check_surfaces.py                       the lists and the materials' code only (GitHub runs this)
  python3 tools/check_surfaces.py <glb or folder>...    also every model there; exit 1 if one is too plain
      --all          print every model, not only the worst       --json <file>   write the figures
      --parts        print each model's plainest parts           --worst 30      how many to print

Run it on a new model before it is handed in. The game lays a shared close-up grain on every model, so a small part may be
plain in its own pictures (a bolt, a pipe). What the grain can't save, and what fails here:
  big      more than a third of the model has neither tone, bumps nor gloss at the size of a hand (about 25 cm): it needs panels,
           seams, a second scan or wear painted in, not a finer texture;
  nomap    a slot with no colour picture or no bump map;
  blurred  most of the model has under 100 pixels a metre: its own paint is mush from two metres away;
  unlaid, stretched, clay, stamped   what no surface can save, see tools/materials/shape_check.py.

  python3 tools/check_surfaces.py --sheets <folder>...  the material sheets (T_KD_<name>_BaseColor/Normal/ORM) of both games:
           real marks instead of soft clouds, no two from one scan, no mark that repeats, metal that shines (docs/design/materials.md)
"""
import argparse
import fnmatch
import functools
import io
import json
import re
import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent / "materials"))
LIST = ROOT / "assets" / "micro_surfaces.json"
EDITOR = ROOT / "game" / "Source" / "Rim3DEditor"
BLOCK = 16           # pixels; local variation is measured over blocks of this many
PLAIN_TONE = 1.6     # of 255: under this the eye sees one colour
PLAIN_BUMP = 0.012   # slope
PLAIN_GLOSS = 0.02
HAND = 0.25          # metres
FINGER = 0.02
BIG_SHARE, BIG_AREA, FEW_PIXELS, BLURRED_SHARE = 0.34, 0.05, 100.0, 0.5   # BIG_AREA in square metres: litter may be plain
GLASS = re.compile(r"glass|frost|glazing|liquid|lens|screen|emissi|glow|lamp", re.I)
FLOATS = {5121: "u1", 5123: "<u2", 5125: "<u4", 5126: "<f4", 5120: "i1", 5122: "<i2"}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def read_glb(path):
    data = path.read_bytes()
    n = struct.unpack("<I", data[12:16])[0]
    return json.loads(data[20:20 + n]), memoryview(data)[28 + n:]


def accessor(np, doc, blob, i):
    a = doc["accessors"][i]
    v = doc["bufferViews"][a["bufferView"]]
    kind, w = np.dtype(FLOATS[a["componentType"]]), WIDTH[a["type"]]
    at, step = v.get("byteOffset", 0) + a.get("byteOffset", 0), v.get("byteStride", 0) or kind.itemsize * w
    raw = np.frombuffer(blob, np.uint8, count=step * (a["count"] - 1) + kind.itemsize * w, offset=at)
    if step == kind.itemsize * w:
        out = raw.view(kind).reshape(a["count"], w)
    else:
        rows = np.lib.stride_tricks.as_strided(raw, (a["count"], kind.itemsize * w), (step, 1))
        out = rows.copy().view(kind).reshape(a["count"], w)
    if a.get("normalized"):
        out = out / np.iinfo(kind).max
    return out


def matrices(np, doc):
    """Each mesh node's place in the world."""
    def own(n):
        if "matrix" in n:
            return np.array(n["matrix"], float).reshape(4, 4).T
        x, y, z, w = n.get("rotation", (0, 0, 0, 1))
        r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                      [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                      [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        m = np.eye(4)
        m[:3, :3] = r * np.array(n.get("scale", (1, 1, 1)))
        m[:3, 3] = n.get("translation", (0, 0, 0))
        return m
    nodes, out = doc.get("nodes", []), []
    children = {c for n in nodes for c in n.get("children", ())}
    stack = [(i, np.eye(4)) for i in range(len(nodes)) if i not in children]
    while stack:
        i, up = stack.pop()
        m = up @ own(nodes[i])
        if "mesh" in nodes[i]:
            out.append((nodes[i]["mesh"], m))
        stack += [(c, m) for c in nodes[i].get("children", ())]
    return out


def variation(np, a):
    """How much each block of the picture varies, on the picture and on three smaller copies (4, 16, 64 times)."""
    levels = []
    for _ in range(4):
        h, w = a.shape[0] // BLOCK, a.shape[1] // BLOCK
        if min(h, w) < 1:
            break
        b = a[:h * BLOCK, :w * BLOCK].reshape(h, BLOCK, w, BLOCK, -1)
        levels.append(np.sqrt(b.var(axis=(1, 3)).sum(-1)))
        h, w = a.shape[0] // 4, a.shape[1] // 4
        a = a[:h * 4, :w * 4].reshape(h, 4, w, 4, -1).mean(axis=(1, 3))
    return levels


def parts_of(np, points, tris):
    """A number for each triangle: which loose part of the mesh it belongs to."""
    _, same = np.unique(np.round(points, 5), axis=0, return_inverse=True)
    t = same.reshape(-1)[tris]
    label = np.arange(t.max() + 1)
    while True:
        low = label[t].min(axis=1)
        before = label.copy()
        for k in range(3):
            np.minimum.at(label, t[:, k], low)
        label = label[label]
        if (label == before).all():
            return np.unique(label[t[:, 0]], return_inverse=True)[1]


def carried(files):
    """Kits share tiling sheets by slot name, held by one of their models or a folder of T_<slot>_BaseColor.png beside them."""
    out = {}
    folders = {f.parent.parent for f in files if f.parent.name == f.stem} | {f.parent for f in files}
    for f in sorted(set(files) | {g for d in folders for g in d.glob("*/*.glb")}):
        try:
            with open(f, "rb") as h:
                size = struct.unpack("<I", h.read(20)[12:16])[0]
                doc = json.loads(h.read(size))
        except (OSError, ValueError, struct.error):
            continue
        for i, m in enumerate(doc.get("materials", ())):
            if "baseColorTexture" in m.get("pbrMetallicRoughness", {}) and "name" in m:
                out.setdefault(m["name"], (f, i))
    for d in folders:
        for f in d.glob("*_Textures/T_*_BaseColor.png"):
            out.setdefault(f.name[2:-len("_BaseColor.png")], (f, -1))
    for d in folders | {f.parent.parent for f in files}:  # the shared material set: slot KD_<name>, sheets in textures/ beside or above the models
        for f in sorted((d / "textures").glob("T_KD_*_BaseColor.jpg")):
            out.setdefault(f.name[2:-len("_BaseColor.jpg")], (f, -1))
    return out


def variations(doc, blob, folder, mat, beside=None):
    """A material's (picture size, variation of tone, bumps and gloss; None where it has no such picture)."""
    import numpy as np
    from PIL import Image
    Image.MAX_IMAGE_PIXELS = None

    def picture(ref):
        if ref is None:
            return None
        tex = doc["textures"][ref["index"]]
        source = tex.get("source", next((e.get("source") for e in tex.get("extensions", {}).values()), None))
        img = doc["images"][source]
        if "bufferView" not in img:
            f = folder / img["uri"]
            return Image.open(f) if f.exists() else None
        v = doc["bufferViews"][img["bufferView"]]
        at = v.get("byteOffset", 0)
        return Image.open(io.BytesIO(bytes(blob[at:at + v["byteLength"]])))

    if beside:
        files = [beside.with_name(beside.name.replace("BaseColor", w)) for w in ("BaseColor", "Normal", "ORM")]
        base, bump, rough = (Image.open(f) if f.exists() else None for f in files)
    else:
        pbr = mat.get("pbrMetallicRoughness", {})
        base, bump, rough = (picture(r) for r in (pbr.get("baseColorTexture"), mat.get("normalTexture"), pbr.get("metallicRoughnessTexture")))
    size = (base or bump or rough).size if (base or bump or rough) else (1, 1)
    maps = []
    for im, take in ((base, lambda i: np.asarray(i.convert("L"), np.float32)[..., None]),
                     (bump, lambda i: np.asarray(i.convert("RGB"), np.float32)[..., :2] / 127.5 - 1),
                     (rough, lambda i: np.asarray(i.convert("RGB"), np.float32)[..., 1:2] / 255)):
        maps.append(variation(np, take(im)) if im else None)
    return size, maps


@functools.lru_cache(maxsize=64)
def borrowed(path, at):
    if at < 0:
        return variations(None, None, None, None, path)
    doc, blob = read_glb(path)
    return variations(doc, blob, path.parent, doc["materials"][at])


def measure(path, sheets=None):
    import numpy as np
    import shape_check
    doc, blob = read_glb(path)
    faces, shape = {}, []
    for mesh, m in matrices(np, doc):
        for prim in doc["meshes"][mesh]["primitives"]:
            if prim.get("mode", 4) != 4:
                continue
            p = accessor(np, doc, blob, prim["attributes"]["POSITION"]) @ m[:3, :3].T + m[:3, 3]
            uv = accessor(np, doc, blob, prim["attributes"]["TEXCOORD_0"]) if "TEXCOORD_0" in prim["attributes"] else None
            idx = accessor(np, doc, blob, prim["indices"]).reshape(-1, 3).astype(np.int64) if "indices" in prim else np.arange(len(p) // 3 * 3).reshape(-1, 3)
            slot = doc["materials"][prim["material"]] if "material" in prim else {}
            if not (slot.get("alphaMode") == "BLEND" or GLASS.search(slot.get("name", "")) or any(slot.get("emissiveFactor", (0,)))):
                shape.append((slot.get("name", "(none)"), p, uv, idx))
            if uv is not None:
                faces.setdefault(prim.get("material", -1), []).append((p, uv, idx))
    out = {"name": path.stem, "area": 0.0, "plain": 0.0, "plainSmall": 0.0, "blurred": 0.0, "nomap": [], "parts": [], "ppm": 0.0}
    for number, prims in faces.items():
        mat = doc["materials"][number] if number >= 0 else {"name": "(none)"}
        if mat.get("alphaMode") == "BLEND" or GLASS.search(mat.get("name", "")) or any(mat.get("emissiveFactor", (0,))) and "emissiveTexture" not in mat:
            continue  # glass and lamps
        if "baseColorTexture" not in mat.get("pbrMetallicRoughness", {}) and mat.get("name") in (sheets or {}):
            size, maps = borrowed(*sheets[mat["name"]])
        else:
            size, maps = variations(doc, blob, path.parent, mat)
        slot_area = 0.0
        for p, uv, idx in prims:
            a, b, c = p[idx[:, 0]], p[idx[:, 1]], p[idx[:, 2]]
            area = np.linalg.norm(np.cross(b - a, c - a), axis=1) / 2
            u, v, w = uv[idx[:, 0]], uv[idx[:, 1]], uv[idx[:, 2]]
            flat = np.abs((v[:, 0] - u[:, 0]) * (w[:, 1] - u[:, 1]) - (v[:, 1] - u[:, 1]) * (w[:, 0] - u[:, 0])) / 2 * size[0] * size[1]
            part = parts_of(np, p, idx)
            count = part.max() + 1
            big = np.bincount(part, area, count)
            ppm = np.sqrt(np.bincount(part, flat, count) / np.maximum(big, 1e-12))
            mid = (u + v + w) / 3 % 1.0
            found = []
            for reach in (HAND, FINGER):
                level = np.clip(np.round(np.log(np.maximum(reach * ppm / BLOCK, 1e-6)) / np.log(4)), 0, 3).astype(int)[part]
                values = []
                for levels in maps:
                    value = np.zeros(len(part), np.float32)
                    for l in range(len(levels or ())):
                        g, on = levels[l], level == l
                        value[on] = g[(mid[on, 1] * g.shape[0]).astype(int) % g.shape[0], (mid[on, 0] * g.shape[1]).astype(int) % g.shape[1]]
                    values.append(np.bincount(part, value * area, count) / np.maximum(big, 1e-12))
                found.append(values)
            tone, slope, gloss = found[0]
            bare = (tone < PLAIN_TONE) & (slope < PLAIN_BUMP) & (gloss < PLAIN_GLOSS)
            fine = (found[1][0] < PLAIN_TONE) & (found[1][1] < PLAIN_BUMP) & (found[1][2] < PLAIN_GLOSS)
            out["area"] += float(area.sum())
            slot_area += float(area.sum())
            out["plain"] += float(big[bare].sum())
            out["plainSmall"] += float(big[fine].sum())
            out["blurred"] += float(big[ppm < FEW_PIXELS].sum())
            out["ppm"] += float((ppm * big).sum())
            for i in np.argsort(-big * (bare | fine))[:4]:
                if (bare[i] or fine[i]) and big[i] > 1e-6:
                    at = p[idx[part == i]].reshape(-1, 3)
                    out["parts"].append({"slot": mat.get("name", "?"), "m2": round(float(big[i]), 4), "at": [round(float(x), 2) for x in at.mean(0)],
                                         "tone": round(float(tone[i]), 2), "bump": round(float(slope[i]), 4), "gloss": round(float(gloss[i]), 4), "ppm": round(float(ppm[i]))})
        if slot_area > 0.0 and (maps[0] is None or maps[1] is None):
            out["nomap"].append([mat.get("name", "?"), round(slot_area, 4), "colour" if maps[0] is None else "bumps"])
    whole = max(out["area"], 1e-9)
    for k in ("plain", "plainSmall", "blurred"):
        out[k] = round(out[k] / whole, 3)
    out["ppm"] = round(out["ppm"] / whole)
    out["area"] = round(out["area"], 3)
    missing = sum(a for _, a, _ in out["nomap"]) / whole
    out["fails"] = [w for w, bad in (("big", out["plain"] > BIG_SHARE and out["plain"] * whole > BIG_AREA), ("nomap", missing > 0.05), ("blurred", out["blurred"] > BLURRED_SHARE)) if bad]
    out["shape"] = shape_check.faults(shape)
    out["fails"] += sorted(out["shape"])
    # The worst first: how much of it is plain, larger things a little sooner.
    out["score"] = round((out["plain"] + 0.4 * out["plainSmall"] + 0.5 * missing + 0.3 * out["blurred"]) * whole ** 0.25, 3)
    out["parts"] = sorted(out["parts"], key=lambda q: -q["m2"])[:6]
    return out


def safe(path, sheets):
    try:
        return measure(path, sheets)
    except Exception as e:  # one broken file must not hide the rest
        return {"name": path.stem, "error": f"{type(e).__name__}: {e}"}


def check_code():
    """The lists agree with each other and with the materials the game's art steps make."""
    data = json.loads(LIST.read_text(encoding="utf-8"))
    names = [s["name"] for s in data["surfaces"]]
    wrong = [f"rule {r['match'][0]}: no grain called {r[k]}" for r in data["rules"] for k in ("body", "bare") if r.get(k, names[0]) not in names]
    if len(set(names)) != len(names):
        wrong.append("two grains have the same name")
    wrong += [f"{r['match'][0]} is left out, or old, without saying why" for r in data["left"] + data["age"] if len(r.get("why", "")) < 10]
    # Wear is rare and has a cause (docs/design/condition.md): near zero by default, and a place's mix is mostly well kept unless it is poor or a ruin.
    kept = json.loads((LIST.parent / "condition.json").read_text(encoding="utf-8"))
    for place, mix in kept["mix"].items():
        if len(mix) != 4 or sum(mix) != 100:
            wrong.append(f"condition.json: {place} needs four numbers that add up to 100")
        elif place in ("street", "palace", "temple", "market", "indoor", "clinic") and (mix[0] < 55 or mix[2] + mix[3] > 12):
            wrong.append(f"condition.json: too much is worn in {place}")
    wrong += [f"{r['match'][0]}: no place called {r['place']} in condition.json" for r in data["age"] if r.get("place", "street") not in kept["mix"]]
    wrong += [f"{r['match'][0]}: wear or dirt over 0.35 on every copy; name a place instead, then some copies are worn" for r in data["age"] if max(r.get("wear", 0), r.get("dirt", 0)) > 0.35]
    props = (EDITOR / "PropMaterials.h").read_text(encoding="utf-8")
    for name, most in (("WearAmount", 0.1), ("DirtAmount", 0.1), ("OldRust", 0.3)):
        if float(re.search(rf'TEXT\("{name}"\), ([\d.]+)f', props)[1]) > most:
            wrong.append(f"PropMaterials.h: {name} starts over {most}; new things are clean")
    shader = (EDITOR / "MicroSurfaceShader.hlsl").read_text(encoding="utf-8")
    wrong += [f"the shader wants a grain called {n.lower()}" for n in sorted(set(re.findall(r"\bMICRO_([A-Z]+)\b", shader)) - {"NORMAL", "SCAN"}) if n.lower() not in names]
    # People's materials never pass through the general rule (WetLook leaves that folder alone): each must be named.
    people = set(re.findall(r'TEXT\("(M_MH_\w+)"\)', (EDITOR / "MakeHumanArtCommandlet.cpp").read_text(encoding="utf-8")))
    named = set(data["wornOnly"]) | set(data["people"])
    wrong += [f"{m} (MakeHumanArtCommandlet.cpp) is neither in wornOnly nor in people of assets/micro_surfaces.json" for m in sorted(people - named)]
    # Every place outside those folders gets the grain by itself; a new folder kept from WetLook has to say so in the list.
    wet = (EDITOR / "WetLookCommandlet.cpp").read_text(encoding="utf-8")
    skipped = re.findall(r'TEXT\("(/\w+/?)"\)', wet[wet.index("WetLookSkipFolders[]"):wet.index("};", wet.index("WetLookSkipFolders[]"))])
    for folder in skipped:
        sample = "/Game/Rim3D/Generated" + folder.rstrip("/") + "/M_X"
        if folder not in ("/MakeHuman", "/Animations/") and not any(fnmatch.fnmatchcase(sample, w) for r in data["left"] for w in r["match"]):
            wrong.append(f"WetLook skips {folder} but assets/micro_surfaces.json doesn't say why it needs no grain")
    return wrong


def main():
    ask = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ask.add_argument("models", nargs="*", type=Path)
    ask.add_argument("--all", action="store_true")
    ask.add_argument("--parts", action="store_true")
    ask.add_argument("--worst", type=int, default=30)
    ask.add_argument("--jobs", type=int, default=3)
    ask.add_argument("--json", type=Path)
    ask.add_argument("--sheets", nargs="+", metavar="FOLDER", help="check material sheets instead of models")
    args = ask.parse_args()
    if args.sheets:
        import sheet_check
        found = sheet_check.check(args.sheets, args.jobs, show=args.all)
        bad = {k: w for k, w in found.items() if w}
        for k, w in sorted(bad.items()):
            print(f"check_surfaces: sheet {k}: {'; '.join(w)}")
        print(f"check_surfaces: {len(found)} sheets, {len(bad)} fail")
        return 1 if bad or not found else 0
    wrong = check_code() if LIST.exists() else []  # the city game has the tool but not this game's lists
    for w in wrong:
        print("check_surfaces:", w)
    files = sorted({f for m in args.models for f in (m.rglob("*.glb") if m.is_dir() else [m]) if not re.search(r"_LOD\d", f.stem)})
    sheets = carried(files)
    with ProcessPoolExecutor(args.jobs) as pool:
        rows = list(pool.map(safe, files, [sheets] * len(files), chunksize=4)) if files else []
    broken = [r for r in rows if "error" in r]
    rows = sorted((r for r in rows if "error" not in r), key=lambda r: -r["score"])
    for r in rows if args.all else rows[:args.worst]:
        print(f"{r['score']:6.2f} {r['name'][:38]:38} {r['area']:8.2f} m2  plain {r['plain']:4.0%}  close-up {r['plainSmall']:4.0%}  {r['ppm']:5d} px/m  {' '.join(r['fails'])}")
        for k, w in r["shape"].items():
            print(f"         {k}: {w}")
        for q in r["parts"] if args.parts else ():
            print(f"         {q['slot'][:30]:30} {q['m2']:8.4f} m2 at {q['at']} tone {q['tone']} bump {q['bump']} gloss {q['gloss']} {q['ppm']} px/m")
    for r in broken:
        print(f"check_surfaces: {r['name']}: {r['error']}")
    if args.json:
        args.json.write_text(json.dumps(rows, indent=1))
    known = {k["model"]: k["why"] for k in (json.loads(LIST.read_text(encoding="utf-8"))["known"] if LIST.exists() else ())}
    for r in rows:
        why = next((w for name, w in known.items() if fnmatch.fnmatchcase(r["name"], name)), None)
        if r["fails"] and why:
            print(f"check_surfaces: {r['name']} is plain, known: {why}")
    failed = [r for r in rows if r["fails"] and not any(fnmatch.fnmatchcase(r["name"], name) for name in known)]
    if files:
        print(f"check_surfaces: {len(rows)} models, {len(failed)} fail, {len(broken)} could not be read")
    if not wrong and not files:
        print("check_surfaces: lists and materials agree")
    return 1 if wrong or failed or broken else 0


if __name__ == "__main__":
    sys.exit(main())
