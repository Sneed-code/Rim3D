#!/usr/bin/env python3
"""Astra's piece lists of one group of buildings as one file for make_preset.py, with the materials that are see-through.

    python3 tools/presets/collect_pieces.py BRIEFS_DIR tools/presets/pieces/buildings_22_23.json "note"

BRIEFS_DIR holds pieces_<job>.json and pieces/<Piece>.glb. A piece named in several lists counts from the newest one (outside.py's, then the FIX job's).
"""
import glob
import json
import os
import struct
import sys


def see_through(path):
    with open(path, "rb") as f:
        head = f.read(20)
        doc = json.loads(f.read(struct.unpack("<I", head[12:16])[0]))
    return sorted({m["name"] for m in doc.get("materials", []) if m.get("alphaMode") == "BLEND"})


def main():
    src, out, note = sys.argv[1:4]
    pieces = {}
    for path in sorted(glob.glob(os.path.join(src, "pieces_*.json")), key=lambda p: (p.endswith("FIX.json") + 2 * p.endswith("OUTSIDE.json"), p)):
        with open(path) as f:
            doc = json.load(f)
        entries = doc if isinstance(doc, list) else doc.get("pieces", [])
        for e in entries.values() if isinstance(entries, dict) else entries:
            glb = os.path.join(src, "pieces", e["name"] + ".glb")
            if not os.path.exists(glb):
                sys.exit("no model: " + glb)
            clear = see_through(glb)
            keep = ("name", "size", "parts", "sockets", "frame", "chunks", "bounds", "tris", "materials")
            pieces[e["name"]] = {**{k: e[k] for k in keep if k in e}, **({"seeThrough": clear} if clear else {})}
    with open(out, "w") as f:
        f.write(json.dumps({"note": note, "pieces": pieces}, indent=1) + "\n")
    print(len(pieces), "pieces,", sum(1 for e in pieces.values() if "seeThrough" in e), "with something see-through")


if __name__ == "__main__":
    main()
