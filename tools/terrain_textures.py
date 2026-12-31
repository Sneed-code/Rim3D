#!/usr/bin/env python3
"""A2 terrain textures: download the free (CC0) ground, sand, gravel and rock textures listed in
assets/terrain_textures.json (Poly Haven or ambientCG) into game/Content/ThirdParty/TerrainTextures/.
The TerrainMaterials commandlet then imports them and makes the terrain material (assets/manifest.json).

  python tools/terrain_textures.py     download what is missing

A layer with "source": "local" is never downloaded: put <layer>_color.jpg and <layer>_normal.jpg there yourself.
"""
import io, json, shutil, sys, urllib.request, zipfile
from pathlib import Path

import reflectance

ROOT = Path(__file__).resolve().parent.parent
LIST = ROOT / "assets" / "terrain_textures.json"
DEST = ROOT / "game" / "Content" / "ThirdParty" / "TerrainTextures"
AGENT = {"User-Agent": "Rim3D-terrain-textures"}


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=120) as r:
        return r.read()


def polyhaven(layer, tex_id, res="1k", height=False):
    files = json.loads(get(f"https://api.polyhaven.com/files/{tex_id}"))
    for kind, name in (("Diffuse", "color"), ("nor_dx", "normal")):
        (DEST / f"{layer}_{name}.jpg").write_bytes(get(files[kind][res]["jpg"]["url"]))
    if height:
        disp = files["Displacement"][res]
        fmt = "png" if "png" in disp else "jpg"
        (DEST / f"{layer}_height.{fmt}").write_bytes(get(disp[fmt]["url"]))


def ambientcg(layer, tex_id, res="1k", height=False):
    z = zipfile.ZipFile(io.BytesIO(get(f"https://ambientcg.com/get?file={tex_id}_{res.upper()}-JPG.zip")))
    wanted = [("_Color.jpg", "color", "jpg"), ("_NormalDX.jpg", "normal", "jpg")]
    if height:
        wanted.append(("_Displacement.jpg", "height", "jpg"))
    for suffix, name, ext in wanted:
        member = next(n for n in z.namelist() if n.endswith(suffix))
        (DEST / f"{layer}_{name}.{ext}").write_bytes(z.read(member))


def complete(layer, height):
    names = ["color", "normal"] + (["height"] if height else [])
    return all(any((DEST / f"{layer}_{n}.{ext}").exists() for ext in ("jpg", "png")) for n in names)


def lift(layer, info):
    """A photo too dark to throw any light on is brightened once (docs/design/clean-shade.md)."""
    if reflectance.lift(DEST / f"{layer}_color.jpg", info):
        print("brightened", layer)


def main():
    layers = json.loads(LIST.read_text(encoding="utf-8"))["layers"]
    DEST.mkdir(parents=True, exist_ok=True)
    for layer, info in layers.items():
        have = [p for ext in ("jpg", "png") for p in [DEST / f"{layer}_color.{ext}", DEST / f"{layer}_normal.{ext}"] if p.exists()]
        if info["source"] == "asset":
            print(f"{layer}: textures already in the project ({info['color']}); run tools/electric_dreams.ps1 if missing")
            continue
        if info["source"] == "local":
            print(f"{layer}: local files {'found' if len(have) >= 2 else 'MISSING'} in {DEST}")
            continue
        height = bool(info.get("height"))
        if complete(layer, height):
            lift(layer, info)
            continue
        # "ids" lists fallbacks tried in order (the first that downloads wins), as {"source", "id"} or plain ids.
        tries = [{"source": info["source"], "id": info["id"]}] + [t if isinstance(t, dict) else {"source": info["source"], "id": t} for t in info.get("fallbacks", [])]
        for t in tries:
            try:
                {"polyhaven": polyhaven, "ambientcg": ambientcg}[t["source"]](layer, t["id"], info.get("res", "1k"), height)
                print("downloaded", layer, t["source"], t["id"])
                (DEST / f"{layer}_color.lifted").unlink(missing_ok=True)
                lift(layer, t)
                break
            except Exception as error:  # a texture renamed or gone: try the next
                print(f"{layer}: {t['source']} {t['id']} failed ({error}), trying the next")
        else:
            print(f"{layer}: no texture downloaded", file=sys.stderr)
            if not info.get("optional"):
                sys.exit(1)


if __name__ == "__main__":
    main()
