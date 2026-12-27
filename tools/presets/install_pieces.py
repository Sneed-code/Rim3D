#!/usr/bin/env python3
"""Puts the pre-made buildings' models, pictures and sounds where the game's art steps look: art step `preset-pieces`.

    python tools/presets/install_pieces.py <Rim3D_Codex folder>

From <codex>/_presets/<Batch>/ (Astra's batches, docs/design/preset-buildings.md):
  - pieces/<Piece>.glb goes to <codex>/<Piece>/<Piece>.glb, where codex_prep.py reads it (step codex-models);
  - shared_textures/ and textures/ T_<slot>_<kind>.png go to <codex>/FT_Textures/. Pictures of props are made at most 2K, the walls',
    roofs' and bases' stay as they are (the art guide's texture sizes), and safety colours are painted over (recolour.py: sneed wants
    no yellow, orange or hazard stripes on buildings);
  - FT_Sounds/cues/<Cue>/*.wav goes to game/Content/ThirdParty/Sounds/astra/<Cue>/, read by SoundSubsystem at start.
A file made from the same source by the same rules is left alone (FT_Textures/made_from.json), so nothing after this step runs for
nothing. What is missing is named and fails the step. The 47 pieces of buildings 19 to 21 may lie in _presets/FN_Pieces/ (pieces/,
textures/) or in <codex>/<Piece>/ already. Needs numpy and Pillow.
"""
import json
import os
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import finishes  # noqa: E402
import recolour  # noqa: E402
from PIL import Image  # noqa: E402

sys.path.insert(1, str(ROOT / "tools"))
from mend_doubles import mend  # noqa: E402

Image.MAX_IMAGE_PIXELS = None
BIG = {"FT_Shell", "FT_Base"}  # walls, roofs, floors and the plinth: seen over metres
RULES = 2                      # one more when what is done to a picture changes


def batches():
    """{batch: its piece names}, from tools/presets/pieces/*.json (one per batch)."""
    out = {}
    for f in sorted((HERE / "pieces").glob("*.json")):
        rows = json.loads(f.read_text(encoding="utf-8"))
        rows = rows.get("pieces", rows) if isinstance(rows, dict) else rows
        names = [r["name"] for r in rows] if isinstance(rows, list) else list(rows)
        out["FN_Pieces" if f.stem.startswith("buildings_") else f.stem] = names
    return out


def stamp(path):
    s = path.stat()
    return [s.st_size, int(s.st_mtime)]


def same(a, b):
    return b.exists() and b.stat().st_size == a.stat().st_size and int(a.stat().st_mtime) <= int(b.stat().st_mtime)


def copy(a, b):
    if same(a, b):
        return 0
    b.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(a, b)
    return 1


def picture(src, dst, limit):
    """One picture, smaller if it may be, its safety paint gone. Written beside and moved, so a stop leaves no half file."""
    part = dst.with_name(dst.stem + "_part.png")
    share = recolour.recolour_file(str(src), str(part)) if src.stem.endswith("_BaseColor") else 0.0
    im = Image.open(part if part.exists() else src)
    im.load()
    if src.stem == "T_FT_Glass_BaseColor":      # window glass: almost clear and colourless, a little dusty (it came as solid teal)
        grey = im.convert("L")
        im = Image.merge("RGBA", [grey.point(lambda v, k=k: min(255, round(v * k))) for k in (0.98, 1.02, 1.0)] + [grey.point(lambda v: round(40 + v * 0.22))])
        im.save(part)
    if max(im.size) > limit:
        scale = limit / max(im.size)
        # Channel by channel: Pillow wipes the colours wherever alpha is 0, and the ORM's alpha is only a paint mask.
        size = (round(im.width * scale), round(im.height * scale))
        mode = im.mode if im.mode in ("RGB", "RGBA", "L", "LA") else "RGBA" if "transparency" in im.info else "RGB"
        bands = [band.resize(size, Image.BOX) for band in im.convert(mode).split()]
        (Image.merge(mode, bands) if len(bands) > 1 else bands[0]).save(part)
    elif not part.exists():
        shutil.copyfile(src, part)
    im.close()
    os.replace(part, dst)
    return share


def main():
    codex = Path(sys.argv[1])
    src = codex / "_presets"
    missing, models, painted, made = [], 0, 0, 0
    pictures = {}
    for batch, names in batches().items():
        for n in names:
            glb = src / batch / "pieces" / f"{n}.glb"
            if glb.exists():
                there = codex / n / f"{n}.glb"
                if copy(glb, there):
                    mend(there)         # faces that lie in one another flicker
                    stamped = glb.stat()
                    os.utime(there, ns=(stamped.st_atime_ns, stamped.st_mtime_ns))      # or the next run would copy it again
                    models += 1
            elif not (codex / n / f"{n}.glb").exists():
                missing.append(f"{batch}/pieces/{n}.glb")
        for folder in ("shared_textures", "textures"):
            for p in sorted((src / batch / folder).glob("T_*.png")):
                if p.stem.rsplit("_", 1)[-1] in ("BaseColor", "Normal", "ORM", "Emissive"):
                    pictures.setdefault(p.name, (p, 4096 if batch in BIG else 2048))
    out = codex / "FT_Textures"
    out.mkdir(parents=True, exist_ok=True)
    book = out / "made_from.json"
    known = json.loads(book.read_text(encoding="utf-8")) if book.exists() else {}
    for name, (p, limit) in sorted(pictures.items()):
        key = [RULES, limit, *stamp(p)]
        if known.get(name) == key and (out / name).exists():
            continue
        painted += picture(p, out / name, limit) > 0
        made += 1
        known[name] = key
        book.write_text(json.dumps(known, indent=1), encoding="utf-8")
    if (codex / "FT_W_Rail" / "FT_W_Rail.glb").exists():
        models += copy(codex / "FT_W_Rail" / "FT_W_Rail.glb", codex / "FT_W_RailLow" / "FT_W_RailLow.glb")     # cut lower by codex_prep
    models += copy(HERE / "finishes.glb", codex / "FT_X_Board" / "FT_X_Board.glb")
    if (out / "T_FT_SteelSage_BaseColor.png").exists():
        made += finishes.main(str(out), str(src / "FT_X_Scans"))       # brick, boards, sheet...
    if not pictures:
        missing.append("shared_textures/T_*.png of every batch")
    sounds = 0
    for c in json.loads((ROOT / "data/defs/SoundCues/FrontierTropical.json").read_text(encoding="utf-8")):
        wavs = sorted((src / "FT_Sounds" / "cues" / c["defName"]).glob("*.wav"))
        if not wavs:
            missing.append(f"FT_Sounds/cues/{c['defName']}")
        for w in wavs:
            sounds += copy(w, ROOT / "game/Content/ThirdParty/Sounds/astra" / c["defName"] / w.name)
    print(f"PRESETPIECES {models} model(s), {made} picture(s) ({painted} repainted), {sounds} sound(s) put in place"
          + (", MISSING: " + ", ".join(missing[:40]) if missing else ""))
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
