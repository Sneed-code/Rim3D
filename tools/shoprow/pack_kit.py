#!/usr/bin/env python3
"""Packs the Shop Row kit's Astra outputs for the PC: every job's GLB re-written with its images moved out to one
shared textures/ folder (the jobs all embed the same SR_1 library maps, so a kit of six GLBs shrinks from about
2.5 GB to the textures once plus the geometry), plus each job's manifest, report and contact sheet.

    python3 -I tools/shoprow/pack_kit.py <jobs root> <out folder>

Out: <out>/<Job>.glb (images point at ../textures/<name>), <out>/textures/*.png, <out>/<Job>/{manifest.json,
REPORT.md,contact_sheet.jpg}. Plain Python 3, standard library only.
"""
import hashlib
import json
import shutil
import struct
import sys
from pathlib import Path


def readGlb(path):
    data = path.read_bytes()
    magic, version, length = struct.unpack_from("<III", data, 0)
    assert magic == 0x46546C67 and version == 2, f"{path} is not a glTF 2 binary"
    off = 12
    gltf, binary = None, b""
    while off < length:
        clen, ctype = struct.unpack_from("<II", data, off)
        chunk = data[off + 8:off + 8 + clen]
        if ctype == 0x4E4F534A:
            gltf = json.loads(chunk.decode("utf-8"))
        elif ctype == 0x004E4942:
            binary = chunk
        off += 8 + clen
    return gltf, binary


def writeGlb(path, gltf, binary):
    js = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    js += b" " * ((4 - len(js) % 4) % 4)
    binary += b"\0" * ((4 - len(binary) % 4) % 4)
    total = 12 + 8 + len(js) + (8 + len(binary) if binary else 0)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(js), 0x4E4F534A))
        f.write(js)
        if binary:
            f.write(struct.pack("<II", len(binary), 0x004E4942))
            f.write(binary)


def packJob(glb, outDir, texDir, seen):
    gltf, binary = readGlb(glb)
    views = gltf.get("bufferViews", [])
    imageViews = set()
    for i, img in enumerate(gltf.get("images", [])):
        if "bufferView" not in img:
            continue
        v = views[img["bufferView"]]
        raw = binary[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]
        ext = ".png" if img.get("mimeType", "image/png") == "image/png" else ".jpg"
        name = (img.get("name") or f"{glb.stem}_image{i}").replace("/", "_")
        digest = hashlib.sha1(raw).hexdigest()
        if digest in seen:
            fname = seen[digest]
        else:
            fname = name + ext
            if (texDir / fname).exists():  # same name, different picture: keep both
                fname = f"{name}_{digest[:8]}{ext}"
            (texDir / fname).write_bytes(raw)
            seen[digest] = fname
        imageViews.add(img.pop("bufferView"))
        img.pop("mimeType", None)
        img["uri"] = "textures/" + fname
    # Drop the image views and close the gaps they leave in the binary.
    remap, newViews, newBin = {}, [], bytearray()
    for i, v in enumerate(views):
        if i in imageViews:
            continue
        start = v.get("byteOffset", 0)
        chunk = binary[start:start + v["byteLength"]]
        newBin += b"\0" * ((4 - len(newBin) % 4) % 4)
        v = dict(v)
        v["byteOffset"] = len(newBin)
        newBin += chunk
        remap[i] = len(newViews)
        newViews.append(v)
    gltf["bufferViews"] = newViews
    for acc in gltf.get("accessors", []):
        if "bufferView" in acc:
            acc["bufferView"] = remap[acc["bufferView"]]
        sparse = acc.get("sparse")
        if sparse:
            sparse["indices"]["bufferView"] = remap[sparse["indices"]["bufferView"]]
            sparse["values"]["bufferView"] = remap[sparse["values"]["bufferView"]]
    for img in gltf.get("images", []):
        if "bufferView" in img:
            img["bufferView"] = remap[img["bufferView"]]
    if gltf.get("buffers"):
        gltf["buffers"][0]["byteLength"] = len(newBin)
    writeGlb(outDir / glb.name, gltf, bytes(newBin))


def main():
    root, out = Path(sys.argv[1]), Path(sys.argv[2])
    tex = out / "textures"
    tex.mkdir(parents=True, exist_ok=True)
    seen = {}
    for job in sorted(p for p in root.iterdir() if p.is_dir() and (p / "DONE.txt").exists() and list(p.glob("*.glb"))):
        for glb in sorted(job.glob("*.glb")):  # one kit file per job (SR_) or one per piece (UR_)
            packJob(glb, out, tex, seen)
        (out / job.name).mkdir(exist_ok=True)
        for f in ("manifest.json", "REPORT.md", "contact_sheet.jpg", "library_sheet.jpg", "refs.md", "critique.md"):
            if (job / f).exists():
                shutil.copy2(job / f, out / job.name / f)
        if (job / "scripts").is_dir():
            shutil.copytree(job / "scripts", out / job.name / "scripts", dirs_exist_ok=True,
                            ignore=shutil.ignore_patterns("__pycache__"))
        print(f"{job.name}: {len(list(job.glob('*.glb')))} GLBs packed", flush=True)
    size = sum(f.stat().st_size for f in tex.iterdir())
    print(f"textures: {len(list(tex.iterdir()))} files, {size / 1e6:.0f} MB", flush=True)


if __name__ == "__main__":
    main()
