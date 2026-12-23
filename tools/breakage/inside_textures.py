#!/usr/bin/env python3
"""The inside materials of broken things (docs/design/breakage.md): downloads the free (CC0) ambientCG textures listed
under "insides" in assets/breakage.json (wood grain and end grain, raw stone, torn steel, foam, cloth, circuit board...)
into game/Content/ThirdParty/BreakInside/<inside>_color/_normal/_rough.jpg. The BreakArt commandlet (-Materials) then
imports them and makes one MI_Inside_<inside> each.

  python tools/breakage/inside_textures.py     download what is missing or changed

1K is plenty: cracks are small and seen from the overseer camera. Each download leaves <inside>.source naming the
ambientCG id, so an inside whose id changes in the list is downloaded again. An inside whose pack has no normal or
roughness map gets a flat one from the commandlet.
"""
import io
import json
import sys
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
LIST = ROOT / "assets" / "breakage.json"
DEST = ROOT / "game" / "Content" / "ThirdParty" / "BreakInside"
AGENT = {"User-Agent": "Rim3D-break-inside"}
KINDS = (("_Color.jpg", "color", True), ("_NormalDX.jpg", "normal", False), ("_Roughness.jpg", "rough", False))


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=300) as r:
        return r.read()


def download(inside, tex_id):
    z = zipfile.ZipFile(io.BytesIO(get(f"https://ambientcg.com/get?file={tex_id}_1K-JPG.zip")))
    names = z.namelist()
    for suffix, kind, needed in KINDS:
        member = next((n for n in names if n.endswith(suffix)), None)
        if member is None:
            if needed:
                raise RuntimeError(f"{tex_id} has no {suffix}")
            continue
        (DEST / f"{inside}_{kind}.jpg").write_bytes(z.read(member))


def main():
    insides = json.loads(LIST.read_text(encoding="utf-8"))["insides"]
    DEST.mkdir(parents=True, exist_ok=True)
    failed = []
    got = 0
    for inside, info in insides.items():
        tex_id = info["ambientcg"]
        stamp = DEST / f"{inside}.source"
        if stamp.exists() and stamp.read_text(encoding="utf-8").strip() == f"ambientcg:{tex_id}" and (DEST / f"{inside}_color.jpg").exists():
            continue
        try:
            download(inside, tex_id)
        except Exception as e:  # keep going: one missing pack must not stop the rest
            failed.append(f"{inside} ({tex_id}): {e}")
            continue
        stamp.write_text(f"ambientcg:{tex_id}\n", encoding="utf-8")
        got += 1
        print(f"{inside}: {tex_id}")
    print(f"{got} inside textures downloaded, {len(insides) - got - len(failed)} already there, {len(failed)} failed")
    for line in failed:
        print("  FAILED " + line)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
