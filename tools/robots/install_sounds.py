"""Copy the robots' finished sounds into the game (art step `robot-models`).

    python tools/robots/install_sounds.py <Rim3D_Codex>/_claude_robots

They are made in the cloud by make_sounds.py from free recordings; the game reads
game/Content/Rim3D/Sounds/cues/<Cue>/*.wav at start (SoundSubsystem).
"""
import json
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    src = Path(sys.argv[1]) / "Sounds"
    dest = ROOT / "game/Content/Rim3D/Sounds/cues"
    missing = []
    for c in json.loads((ROOT / "data/defs/SoundCues/Robots.json").read_text(encoding="utf-8")):
        cue = c["defName"]
        wavs = sorted((src / cue).glob("*.wav"))
        if not wavs:
            missing.append(cue)
            continue
        (dest / cue).mkdir(parents=True, exist_ok=True)
        for w in wavs:
            shutil.copyfile(w, dest / cue / w.name)
    print("ROBOTSOUNDS installed" + (", MISSING: " + ", ".join(missing) if missing else ""))
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
