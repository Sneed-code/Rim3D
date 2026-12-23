"""Puts the worker machines (docs/design/worker-mechs.md) where the game's art steps look: art step `worker-mechs`.

    python tools/worker_mechs/install.py <Rim3D_Codex folder>

From <codex>/_claude_workers/ (made in the cloud, copied to the PC once):
  - <Model>/<Model>.glb goes to <codex>/<Model>/, where codex_prep.py reads it (step codex-models);
  - Mech_Tunneler/Mech_Tunneler.glb (the breacher in its whitish paint, repaint.py) replaces <codex>/Mech_Tunneler/;
  - Sounds/<Cue>/<n>.wav goes to game/Content/ThirdParty/Sounds/astra/<Cue>/, read by SoundSubsystem at start;
The step then runs tunneler_mine.py, which adds the breacher's mining clip. What is missing is named and fails the step.
"""
import json
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MODELS = ["Machine_Hauler", "Machine_Builder", "Machine_Farmhand", "Machine_Sweeper"]


def copy(a: Path, b: Path) -> int:
    if b.exists() and b.stat().st_size == a.stat().st_size and int(a.stat().st_mtime) <= int(b.stat().st_mtime):
        return 0
    b.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(a, b)
    return 1


def main() -> int:
    codex = Path(sys.argv[1])
    src = codex / "_claude_workers"
    missing, changed = [], 0
    for m in MODELS:
        for f in (f"{m}.glb", "manifest.json"):
            if (src / m / f).exists():
                changed += copy(src / m / f, codex / m / f)
            else:
                missing.append(f"{m}/{f}")
    breacher = src / "Mech_Tunneler/Mech_Tunneler.glb"
    if breacher.exists():
        changed += copy(breacher, codex / "Mech_Tunneler/Mech_Tunneler.glb")
    else:  # the older paint still works, so this does not fail the step
        print("WORKERMECHS no Mech_Tunneler/Mech_Tunneler.glb: the breacher keeps its old yellow paint")
    for c in json.loads((ROOT / "data/defs/SoundCues/WorkerMechs.json").read_text(encoding="utf-8")):
        wavs = sorted((src / "Sounds" / c["defName"]).glob("*.wav"))
        if not wavs:
            missing.append(f"Sounds/{c['defName']}")
        for w in wavs:
            changed += copy(w, ROOT / "game/Content/ThirdParty/Sounds/astra" / c["defName"] / w.name)
    print(f"WORKERMECHS {changed} file(s) copied" + (", MISSING: " + ", ".join(missing) if missing else ""))
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
