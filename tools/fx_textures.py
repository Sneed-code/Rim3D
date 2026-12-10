#!/usr/bin/env python3
"""Download the real photographs and fire/smoke renders the effects use (assets/fx_textures.json; Poly Haven and Unity
Labs, both CC0): textures into game/Content/ThirdParty/FxTextures/<name>_color.jpg, flipbook sheets into
game/Content/ThirdParty/FxFlipbooks/<saveAs>. The BlastArt commandlet (art step blast-art) imports them.

  python tools/fx_textures.py     download what is missing
"""
import io, json, urllib.request, zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIST = ROOT / "assets" / "fx_textures.json"
DEST = ROOT / "game" / "Content" / "ThirdParty" / "FxTextures"
BOOKS = ROOT / "game" / "Content" / "ThirdParty" / "FxFlipbooks"
UNITY = "https://unity3d.com/files/labs/downloads/vfx/assets01/"
AGENT = {"User-Agent": "Rim3D-fx-textures"}


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=300) as r:
        return r.read()


def main():
    spec = json.loads(LIST.read_text(encoding="utf-8"))
    DEST.mkdir(parents=True, exist_ok=True)
    for name, info in spec["textures"].items():
        out = DEST / f"{name}_color.jpg"
        if info["source"] == "local":
            print(f"{name}: local file {'found' if out.exists() else 'MISSING'} at {out}")
            continue
        if out.exists():
            continue
        files = json.loads(get(f"https://api.polyhaven.com/files/{info['id']}"))
        out.write_bytes(get(files["Diffuse"]["2k"]["jpg"]["url"]))
        print("downloaded", name, info["id"])
    BOOKS.mkdir(parents=True, exist_ok=True)
    for name, info in spec.get("flipbooks", {}).items():
        out = BOOKS / info["saveAs"]
        if info["source"] == "local":
            print(f"{name}: local file {'found' if out.exists() else 'MISSING'} at {out}")
            continue
        if out.exists():
            continue
        with zipfile.ZipFile(io.BytesIO(get(UNITY + info["zip"]))) as z:
            member = next((m for m in z.namelist() if Path(m).name == info["member"]), None)
            if member is None:
                print(f"{name}: {info['member']} not in {info['zip']} ({', '.join(z.namelist())})")
                continue
            out.write_bytes(z.read(member))
        print("downloaded", name, info["saveAs"])


if __name__ == "__main__":
    main()
