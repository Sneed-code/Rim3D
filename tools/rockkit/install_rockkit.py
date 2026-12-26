"""Install the terrain rock kits Astra made (2026-12-17): art step `rock-kit-install` (docs/design/terrain-rules.md).

  python tools/rockkit/install_rockkit.py <Rim3D_Codex folder>

Each kit is one GLB of many named pieces in <codex>/_backlog/<Job>/. It is copied to where codex_prep.py reads a model,
<codex>/<Model>/<Model>.glb; assets/rock_kit.json "prep" then cuts it into one game model per piece. A copy that is
already there and as new is left alone. Nothing is deleted.
"""
import shutil
import sys
from pathlib import Path

KITS = [("MountainCliffKit", "Cliff_Kit"), ("MountainCliffEdges", "Cliff_Edges"), ("WaterfallRocks", "Waterfall_Rocks")]


def main() -> int:
    if len(sys.argv) < 2:
        print("usage: python tools/rockkit/install_rockkit.py <Rim3D_Codex folder>")
        return 2
    codex = Path(sys.argv[1])
    failed = 0
    for job, model in KITS:
        src = codex / "_backlog" / job / f"{model}.glb"
        dst = codex / model / f"{model}.glb"
        if not src.exists():
            print(f"ROCKKIT {model}: missing {src}")
            failed += 1
            continue
        if dst.exists() and dst.stat().st_size == src.stat().st_size and int(dst.stat().st_mtime) >= int(src.stat().st_mtime):
            print(f"ROCKKIT {model}: up to date")
            continue
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        for extra in ("manifest.json", "REPORT.md"):
            if (src.parent / extra).exists():
                shutil.copy2(src.parent / extra, dst.parent / extra)
        print(f"ROCKKIT {model}: copied {src} -> {dst}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
