#!/usr/bin/env python3
"""Packs the district's models and scans for the trip to the PC, and unpacks and checks them there.

    python3 pack.py --kit KIT --borrowed BORROWED --scans SCANS --out PACK      in the cloud: PACK/part-000.bin ... and the list
    python3 pack.py --kit KIT --scans SCANS [--textures DIR] --add PACK         in the cloud: only what is new since the list was made
    python3 pack.py --check  --into Rim3D_Codex/CityDistrict                    is everything there, byte for byte?
    python3 pack.py --unpack PACK [ADDED ...] --into Rim3D_Codex/CityDistrict   on the PC; keeps files that are right already

The list of files with sizes and checksums is data/city/district_files.json (in Git; the files are not). Parts stay under
24 MB, the most one file may have on its way from the cloud."""
import argparse
import hashlib
import io
import json
import lzma
import os
import sys
import tarfile
from concurrent.futures import ProcessPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
LIST = os.path.join(HERE, "../../../data/city/district_files.json")
PART = 24_000_000
CHUNK = 60_000_000  # packed together, one chunk per processor


def digest(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def wanted(kit, borrowed, scans):
    """(name in the pack, path on disk) of every file the art step reads, and nothing else."""
    import get_scans
    out = []
    for name in json.load(open(os.path.join(HERE, "../../../data/city/district_pieces.json")))["pieces"]:
        out += [("kit/%s_LOD%d.glb" % (name, k), os.path.join(kit, "%s_LOD%d.glb" % (name, k))) for k in range(4)]
    table = os.path.join(borrowed, "borrowed.json")
    out.append(("borrowed/borrowed.json", table))
    for name in json.load(open(table))["pieces"]:
        out += [("borrowed/%s_LOD%d.glb" % (name, k), os.path.join(borrowed, "%s_LOD%d.glb" % (name, k))) for k in range(4)]
    pictures = os.path.join(borrowed, "textures")
    names = set(os.listdir(pictures))
    # The kit's own pictures (the Concord's emblem, project files bhmdtz/emblem) belong in the same folder: copy them there first, or this says what is missing.
    names |= {row[k] for row in json.load(open(os.path.join(HERE, "../../../data/city/district_materials.json"))).values()
              if isinstance(row, dict) and row.get("kind") == "picture_mat" for k in ("diff", "orm", "nor")}
    out += [("borrowed/textures/" + f, os.path.join(pictures, f)) for f in sorted(names)]
    for name in get_scans.wanted():
        out += [("scans/%s/%s.jpg" % (name, m), os.path.join(scans, name, m + ".jpg")) for m in ("diff", "nor", "rough")]
    return out


def squeeze(rows):
    raw = io.BytesIO()
    with tarfile.open(fileobj=raw, mode="w") as tar:
        for name, path in rows:
            info = tarfile.TarInfo(name)
            info.size = os.path.getsize(path)
            with open(path, "rb") as f:
                tar.addfile(info, f)
    return lzma.compress(raw.getvalue(), preset=2)


def pack(a):
    rows = wanted(a.kit, a.borrowed, a.scans)
    gone = [p for _, p in rows if not os.path.exists(p)]
    if gone:
        sys.exit("missing: " + ", ".join(gone[:10]))
    os.makedirs(a.out, exist_ok=True)
    listed = {name: [os.path.getsize(path), digest(path)] for name, path in rows}
    chunks, size = [[]], 0
    for row in rows:
        if size > CHUNK:
            chunks.append([])
            size = 0
        chunks[-1].append(row)
        size += listed[row[0]][0]
    parts, total = [], 0
    with ProcessPoolExecutor(a.jobs) as pool:
        for c, data in enumerate(pool.map(squeeze, chunks)):
            for k in range(0, len(data), PART):
                name = "part-%02d-%d.bin" % (c, k // PART)
                with open(os.path.join(a.out, name), "wb") as f:
                    f.write(data[k:k + PART])
                parts.append([name, len(data[k:k + PART]), hashlib.sha256(data[k:k + PART]).hexdigest()])
            total += len(data)
    with open(LIST, "w") as f:
        json.dump({"about": "Made by tools/citygen/district/pack.py; do not edit.", "parts": parts, "files": listed}, f, indent=0)
        f.write("\n")
    print("%d files, %.0f MB, packed into %d parts of %.0f MB together" % (len(rows), sum(v[0] for v in listed.values()) / 1e6, len(parts), total / 1e6))


def table():
    """The pictures the kit's own slots name."""
    rows = json.load(open(os.path.join(HERE, "../../../data/city/district_materials.json"))).values()
    return {row[k] for row in rows if isinstance(row, dict) and row.get("kind") == "picture_mat" for k in ("diff", "orm", "nor", "emissive") if row.get(k)}


def add(a):
    """One more pack beside the ones there are: the kit's pieces in KIT and the scans the list has not got."""
    import get_scans
    listed = json.load(open(LIST))
    rows = [("kit/" + f, os.path.join(a.kit, f)) for f in sorted(os.listdir(a.kit)) if f.endswith(".glb")]
    rows += [("scans/%s/%s.jpg" % (name, m), os.path.join(a.scans, name, m + ".jpg")) for name in get_scans.wanted() for m in ("diff", "nor", "rough")
             if "scans/%s/%s.jpg" % (name, m) not in listed["files"]]
    if a.textures:  # the pictures a new set of pieces brings with it
        rows += [("borrowed/textures/" + f, os.path.join(a.textures, f)) for f in sorted(os.listdir(a.textures)) if "borrowed/textures/" + f not in listed["files"] and f in table()]
    pieces = json.load(open(os.path.join(HERE, "../../../data/city/district_pieces.json")))["pieces"]
    gone = [p for _, p in rows if not os.path.exists(p)] + [n for n, _ in rows if n.startswith("kit/") and n[4:].rsplit("_LOD", 1)[0] not in pieces]
    if gone:
        sys.exit("missing, or not in the kit: " + ", ".join(gone[:10]))
    os.makedirs(a.add, exist_ok=True)
    chunk = 1 + max(int(name.split("-")[1]) for name, _, _ in listed["parts"])
    data = squeeze(rows)
    for k in range(0, len(data), PART):
        name = "part-%02d-%d.bin" % (chunk, k // PART)
        with open(os.path.join(a.add, name), "wb") as f:
            f.write(data[k:k + PART])
        listed["parts"].append([name, len(data[k:k + PART]), hashlib.sha256(data[k:k + PART]).hexdigest()])
    listed["files"].update({name: [os.path.getsize(path), digest(path)] for name, path in rows})
    with open(LIST, "w") as f:
        json.dump(listed, f, indent=0)
        f.write("\n")
    kit = {n[4:].rsplit("_LOD", 1)[0] for n in listed["files"] if n.startswith("kit/")}
    print("%d files, %.0f MB packed; pieces still in no pack: %s" % (len(rows), len(data) / 1e6, ", ".join(sorted(set(pieces) - kit)) or "none"))


def wrong(into, files):
    out = []
    for name, (size, sha) in files.items():
        path = os.path.join(into, name)
        if not os.path.exists(path) or os.path.getsize(path) != size or digest(path) != sha:
            out.append(name)
    return out


def unpack(a, listed):
    if not wrong(a.into, listed["files"]):
        return
    chunks, away = {}, set()
    for name, size, sha in listed["parts"]:
        path = next((p for p in (os.path.join(folder, name) for folder in a.unpack) if os.path.exists(p)), None)
        if path is None:  # an older pack, unpacked long ago: the check at the end names what is really missing
            away.add(name.split("-")[1])
        elif digest(path) != sha:
            sys.exit("part damaged, or of another pack: " + name)
        chunks.setdefault(name.split("-")[1], []).append(path)
    for paths in (v for k, v in chunks.items() if k not in away):
        data = b"".join(open(p, "rb").read() for p in paths)
        with tarfile.open(fileobj=io.BytesIO(lzma.decompress(data))) as tar:
            for info in tar:
                if info.name not in listed["files"] or not info.isfile():
                    sys.exit("not on the list: " + info.name)
                path = os.path.join(a.into, info.name)
                os.makedirs(os.path.dirname(path), exist_ok=True)
                with open(path + ".part", "wb") as f:
                    f.write(tar.extractfile(info).read())
                os.replace(path + ".part", path)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for k in ("kit", "borrowed", "scans", "out", "add", "into"):
        ap.add_argument("--" + k)
    ap.add_argument("--textures", help="with --add: the folder of pictures; those the kit names and no pack has go in too")
    ap.add_argument("--unpack", nargs="+")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--jobs", type=int, default=3)
    a = ap.parse_args()
    if a.out:
        return pack(a)
    if a.add:
        return add(a)
    listed = json.load(open(LIST))
    if a.unpack:
        unpack(a, listed)
    bad = wrong(a.into, listed["files"])
    print("%d of %d files right" % (len(listed["files"]) - len(bad), len(listed["files"])), *bad[:10], sep="\n  " if bad else "")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
