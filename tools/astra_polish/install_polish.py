"""Art step `astra-polish`: put Astra's final-quality redos (Rim3D_Codex/_polish/<Name>/, tools/astra_backlog/polish_jobs.py)
where the game's art steps read the model, once the redo is finished.

  python tools/astra_polish/install_polish.py <Rim3D_Codex folder> [Name ...]

A redo is finished when every part it was split into (BRIEF_P<k>.md) has its DONE_P<k>.txt (or a DONE.txt for an
unsplit job) and its <Name>.glb is there. Then <Name>.glb goes to <codex>/<Name>/<Name>.glb, where codex_prep.py reads
it (codex-models step, assets/codex_art.json "from": <Name>); the model there before is kept once as
<codex>/<Name>/_pre_polish/<Name>.glb (copied, never deleted). An unfinished redo is skipped and the old model stays.
Plain Python; the GLBs carry their textures, so only the GLB is copied.
"""
import re
import shutil
import sys
from pathlib import Path

# Redos whose pieces, names and sizes match what the game already uses (checked against each kit.json, 2026-12-21).
POLISH = ["WallKit_Granite", "WallKit_Limestone", "WallKit_Marble", "WallKit_Sandstone", "WallKit_Slate",
          "WallKit_WoodLog", "WallKit_WoodPlank", "WallKit_Steel"]


def same(a: Path, b: Path) -> bool:
    return b.exists() and a.stat().st_size == b.stat().st_size and int(a.stat().st_mtime) <= int(b.stat().st_mtime)


def finished(job: Path) -> bool:
    parts = sorted(int(m.group(1)) for p in job.glob("BRIEF_P*.md") if (m := re.match(r"BRIEF_P(\d+)\.md$", p.name)))
    if parts:
        return all((job / f"DONE_P{k}.txt").exists() for k in parts)
    return (job / "DONE.txt").exists()


def install(codex: Path, name: str) -> str:
    job = codex / "_polish" / name
    glb = job / f"{name}.glb"
    if not job.exists() or not finished(job) or not glb.exists():
        return "not finished, old model kept"
    dst = codex / name / f"{name}.glb"
    if same(glb, dst):
        return "up to date"
    backup = codex / name / "_pre_polish" / f"{name}.glb"
    if dst.exists() and not backup.exists():
        backup.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(dst, backup)
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(glb, dst)
    return f"installed (old model kept as {backup})"


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    codex = Path(sys.argv[1])
    for name in sys.argv[2:] or POLISH:
        print(f"ASTRAPOLISH {name}: {install(codex, name)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
