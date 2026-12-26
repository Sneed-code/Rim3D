"""Puts the finished imperial models where the game's import steps read them (art step concord-pack).

python tools/imperial/install_pack.py <pack folder>             checks the pack and lays it out under assets/raw
python tools/imperial/install_pack.py <pack folder> --sums      writes the pack's SHA256SUMS.txt (cloud, after a model changes)

The pack: micro/ (close-up sheets of make_micro.py), models/<piece>/ (the painted models: one GLB with its paint, the damaged paint beside it, parts.json) and
suits/<name>/ (the same suits on the game's skeleton, tools/imperial/rig.py). Out of it come
  assets/raw/suits/<name>/           <name>.fbx, _LOD1, _LOD2 and T_<name>_*.png, for the SuitArt commandlet; the IS_Micro_*.png beside them
  assets/raw/concord/<def>/          <def>.glb and its damaged and burnt paint, for tools/codex_prep.py
"""
import hashlib
import json
import os
import shutil
import struct
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SUMS = "SHA256SUMS.txt"


def sha(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def files(pack):
    for top in ("micro", "models", "suits"):
        for d, dirs, names in os.walk(os.path.join(pack, top)):
            dirs.sort()
            for n in sorted(names):
                yield os.path.relpath(os.path.join(d, n), pack).replace(os.sep, "/")


def write_sums(pack):
    lines = [f"{sha(os.path.join(pack, f))}  {f}" for f in files(pack)]
    with open(os.path.join(pack, SUMS), "w", encoding="ascii", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"CONCORDPACK {len(lines)} sums written")


def check_sums(pack):
    bad = []
    with open(os.path.join(pack, SUMS), encoding="ascii") as f:
        lines = [s.split("  ", 1) for s in f.read().splitlines() if s]
    for want, name in lines:
        p = os.path.join(pack, name)
        if not os.path.exists(p) or sha(p) != want:
            bad.append(name)
    if bad:
        raise SystemExit(f"CONCORDPACK: {len(bad)} of {len(lines)} files are missing or damaged, copy them again: {', '.join(bad[:8])}")
    print(f"CONCORDPACK {len(lines)} files are whole")


def pictures(glb, folder):
    """Writes every picture inside a GLB to folder as <its name>.png."""
    with open(glb, "rb") as f:
        f.seek(12)
        n = struct.unpack("<I4s", f.read(8))[0]
        j = json.loads(f.read(n))
        f.read(8)
        base = f.tell()
        for i in j["images"]:
            v = j["bufferViews"][i["bufferView"]]
            f.seek(base + v.get("byteOffset", 0))
            data = f.read(v["byteLength"])
            if i["mimeType"] != "image/png":
                raise SystemExit(f"CONCORDPACK: {glb}: {i['name']} is not a PNG")
            with open(os.path.join(folder, i["name"] + ".png"), "wb") as o:
                o.write(data)


def fresh(folder):
    if os.path.isdir(folder):
        shutil.rmtree(folder)
    os.makedirs(folder)
    return folder


def whole_glb(folder):
    return [os.path.join(folder, n) for n in os.listdir(folder) if n.endswith(".glb") and "_LOD" not in n][0]


def extra_paint(src, to):
    for n in sorted(os.listdir(src)):
        if n.startswith("T_") and n.endswith(("_Damaged.png", "_Burnt.png")):
            shutil.copyfile(os.path.join(src, n), os.path.join(to, n))


def install(pack):
    made = 0
    for name in sorted(os.listdir(os.path.join(pack, "suits"))):
        src = os.path.join(pack, "suits", name)
        with open(os.path.join(src, "suit.json"), encoding="utf-8") as f:
            piece = os.path.join(pack, "models", json.load(f)["piece"])
        to = fresh(os.path.join(ROOT, "assets", "raw", "suits", name))
        for n in os.listdir(src):
            shutil.copyfile(os.path.join(src, n), os.path.join(to, n))
        pictures(whole_glb(piece), to)
        extra_paint(piece, to)
        made += 1
    for n in sorted(os.listdir(os.path.join(pack, "micro"))):                           # the close-up sheets all suits share (make_micro.py)
        shutil.copyfile(os.path.join(pack, "micro", n), os.path.join(ROOT, "assets", "raw", "suits", n))
    with open(os.path.join(ROOT, "assets", "concord_art.json"), encoding="utf-8") as f:
        table = json.load(f)["from"]
    for name, piece in table.items():
        src = os.path.join(pack, "models", piece)
        to = fresh(os.path.join(ROOT, "assets", "raw", "concord", name))
        shutil.copyfile(whole_glb(src), os.path.join(to, name + ".glb"))
        extra_paint(src, to)
        made += 1
    print(f"CONCORDPACK {made} models laid out")


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    pack = sys.argv[1]
    if "--sums" in sys.argv:
        write_sums(pack)
    else:
        check_sums(pack)
        install(pack)


if __name__ == "__main__":
    main()
