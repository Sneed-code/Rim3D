"""Downloads the free sign and graffiti fonts listed in tools/signs/fonts.json (docs/design/shop-fronts.md).

    python tools/signs/get_fonts.py [OUT_DIR]      (default: assets/raw/fonts, not in Git)

Skips files already there. All fonts are SIL OFL 1.1 or Apache 2.0 (free to ship in a game).
"""
import json
import os
import sys
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "assets", "raw", "fonts")
    os.makedirs(out, exist_ok=True)
    fonts = json.load(open(os.path.join(HERE, "fonts.json")))["fonts"]
    bad = 0
    for name, f in fonts.items():
        path = os.path.join(out, f["file"])
        if os.path.exists(path) and os.path.getsize(path) > 0:
            continue
        try:
            req = urllib.request.Request(f["url"], headers={"User-Agent": "rim3d-fonts"})
            with urllib.request.urlopen(req, timeout=60) as r, open(path + ".part", "wb") as w:
                w.write(r.read())
            os.replace(path + ".part", path)
        except OSError as e:
            bad += 1
            print(f"FAILED {name}: {e}")
    print(f"{len(fonts) - bad} of {len(fonts)} fonts in {out}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
