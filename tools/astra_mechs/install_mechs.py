"""Install the 11 Astra-remade war machines (sneed 2026-12-15, PR 649): art step `astra-mechs`.

  python tools/astra_mechs/install_mechs.py <Rim3D_Codex folder>

For each machine Astra made in <codex>/_mechs/<Model>/:
  - the model goes where codex_prep.py reads it, <codex>/<Model>/<Model>.glb (with its Textures/ and manifest.json);
    the old model there is kept once as <codex>/<Model>/_pre_astra/ (copied, never deleted);
  - every sound the game plays (data/defs/SoundCues/MechsAstra.json) goes to
    game/Content/ThirdParty/Sounds/astra/<Model>_<Cue>/<n>.wav (16-bit PCM, read by SoundSubsystem at start).
The codex-models and animal-art steps then import the models.
"""
import json
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MODELS = ["Mech_Reaper", "Mech_Lancer", "Mech_Dragoon", "Mech_Centroid", "Mech_Militor", "Mech_Scorcher", "Mech_Termite",
          "Mech_Juggernaut", "Mech_Legionary", "Mech_Centurion", "Mech_Disruptor"]
SOUND_ROOT = ROOT / "game/Content/ThirdParty/Sounds/astra"


def same(a: Path, b: Path) -> bool:
    return b.exists() and a.stat().st_size == b.stat().st_size and int(a.stat().st_mtime) <= int(b.stat().st_mtime)


def copy(a: Path, b: Path) -> int:
    if same(a, b):
        return 0
    b.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(a, b)
    return 1


def main() -> int:
    codex = Path(sys.argv[1])
    wanted = {c["defName"] for c in json.loads((ROOT / "data/defs/SoundCues/MechsAstra.json").read_text(encoding="utf-8"))}
    failed = []
    for model in MODELS:
        src = codex / "_mechs" / model
        glb = src / f"{model}.glb"
        manifest = src / "manifest.json"
        if not glb.exists() or not manifest.exists():
            failed.append(model)
            print(f"ASTRAMECHS {model}: no {glb} or manifest")
            continue
        dst = codex / model
        old = dst / f"{model}.glb"
        backup = dst / "_pre_astra" / f"{model}.glb"
        if old.exists() and not backup.exists() and not same(glb, old):
            copy(old, backup)
            print(f"ASTRAMECHS {model}: old model kept as {backup}")
        changed = copy(glb, old) + copy(manifest, dst / "manifest.json")
        for tex in sorted((src / "Textures").glob("*")):
            if tex.is_file():
                changed += copy(tex, dst / "Textures" / tex.name)
        m = json.loads(manifest.read_text(encoding="utf-8"))
        cues = 0
        for cue, sound in m["sounds"].items():
            name = f"{model}_{cue}"
            if name not in wanted:
                continue
            cues += 1
            for i, rel in enumerate(sound.get("files", []), start=1):
                wav = src / rel
                if wav.exists():
                    changed += copy(wav, SOUND_ROOT / name / f"{i}.wav")
                else:
                    print(f"ASTRAMECHS {model}: missing {wav}")
        print(f"ASTRAMECHS {model}: {cues} cues, {changed} file(s) copied")
    if failed:
        print(f"ASTRAMECHS failed: {', '.join(failed)}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
