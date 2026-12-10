#!/usr/bin/env python3
"""Download the photographed surfaces the effects use (assets/fx_textures.json: Poly Haven, CC0) into
game/Content/ThirdParty/FxTextures/<name>_color.jpg. The BlastArt commandlet (art step blast-art) imports them.

  python tools/fx_textures.py     download what is missing
"""
import json, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIST = ROOT / "assets" / "fx_textures.json"
DEST = ROOT / "game" / "Content" / "ThirdParty" / "FxTextures"
AGENT = {"User-Agent": "Rim3D-fx-textures"}


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=120) as r:
        return r.read()


def main():
    textures = json.loads(LIST.read_text(encoding="utf-8"))["textures"]
    DEST.mkdir(parents=True, exist_ok=True)
    for name, info in textures.items():
        out = DEST / f"{name}_color.jpg"
        if info["source"] == "local":
            print(f"{name}: local file {'found' if out.exists() else 'MISSING'} at {out}")
            continue
        if out.exists():
            continue
        files = json.loads(get(f"https://api.polyhaven.com/files/{info['id']}"))
        out.write_bytes(get(files["Diffuse"]["2k"]["jpg"]["url"]))
        print("downloaded", name, info["id"])


if __name__ == "__main__":
    main()
