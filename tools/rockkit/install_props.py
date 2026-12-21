"""Install the terrain props (Poly Haven scans, converted in the cloud): art step `terrain-props-install`.

  python tools/rockkit/install_props.py <Rim3D_Codex folder>

Copies <codex>/_backlog/TerrainProps/<Name>/<Name>.glb to <codex>/<Name>/<Name>.glb for every model in
assets/terrain_props_art.json, where tools/codex_prep.py reads it. Up-to-date copies are left alone; nothing is deleted.
"""
import json
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent


def main() -> int:
    if len(sys.argv) < 2:
        print("usage: python tools/rockkit/install_props.py <Rim3D_Codex folder>")
        return 2
    codex = Path(sys.argv[1])
    names = json.loads((ROOT / "assets" / "terrain_props_art.json").read_text(encoding="utf-8"))["prep"]
    failed = copied = 0
    for name in names:
        src = codex / "_backlog" / "TerrainProps" / name / f"{name}.glb"
        dst = codex / name / f"{name}.glb"
        if not src.exists():
            print(f"PROPS {name}: missing {src}")
            failed += 1
            continue
        if dst.exists() and dst.stat().st_size == src.stat().st_size and int(dst.stat().st_mtime) >= int(src.stat().st_mtime):
            continue
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        copied += 1
    print(f"PROPS: {len(names)} listed, {copied} copied, {failed} missing")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
