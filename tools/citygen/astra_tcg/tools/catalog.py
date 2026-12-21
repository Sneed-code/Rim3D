"""Extend the established TC_R catalogue only with commissioned Furnace equipment."""

from pathlib import Path
import json


def read(p):
    return json.loads(Path(p).read_text())


filename = "data/cities/modules.json"
kits = read("../TC_R/out/" + filename)
for f in [Path("pieces.json"), Path("../TC_11/pieces.json")]:
    if f.parent != Path(".") and not (f.parent / "DONE.txt").is_file():
        continue
    for m in read(f):
        file = f.parent / "pieces" / (m["name"] + ".glb")
        assert file.exists()
        kits[m["name"]] = dict(
            source=str(file),
            manifest=str(f),
            **{k: m[k] for k in ("bounds", "size", "tris", "parts", "sockets", "layout") if k in m}
        )
Path(filename).write_text(json.dumps(kits, indent=2) + "\n")
print(len(kits), "kits")
