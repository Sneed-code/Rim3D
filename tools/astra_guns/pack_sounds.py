"""Gather Astra's finished sound jobs into the one set install_sounds.py puts in the game (cloud side, no Unreal).

  python tools/astra_guns/pack_sounds.py <out: .../Weapon_Sounds_2> <job folder> [<job folder> ...]

A job folder holds one folder per sound, <Name>/<Name>_01.wav ... (48 kHz 16-bit mono). A later job's sound replaces an
earlier one's. Each is stored under the cue it plays as: the gun cue with "AG_" where data/defs/SoundCues has one, else
the plain name. Sounds no cue plays are listed and left out. Shared cues for guns without their own voice (the Concord
pistol, the mini-shotgun, the plain reload) are made from the finished guns, so no old recording is left on a gun.
"""
import json
import shutil
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile

ROOT = Path(__file__).resolve().parents[2]
RATE = 48000
PLAYS_AS = {"Shot_TechShotgun_Low": "AG_ShotTap_TechShotgun", "Flame_Burst": "Flame_Spray", "Flame_Start": "Scorcher_Ignite"}
ON_THEIR_WAY = {"ShieldBelt_Hit", "ShieldBelt_Down", "ShieldBelt_Up", "ShieldBelt_Hum"}  # their defs come with branch pw44lf
LEFT_OUT = {"Flame_Spray"}  # the four-second loop; the game plays its one-shot cuts (Flame_Burst)
SAME_AS = {"Shot_Pistol": "AG_Shot_Autopistol", "Shot_Rifle": "AG_Shot_AssaultRifle", "Shot_Shotgun": "AG_Shot_PumpShotgun",
           "Shot_Far_Pistol": "AG_ShotDistant_Autopistol", "Shot_Far_Rifle": "AG_ShotDistant_AssaultRifle",
           "Shot_Far_Shotgun": "AG_ShotDistant_PumpShotgun"}
RELOAD = [(0.0, "MagReleased"), (0.12, "MagFree"), (0.75, "MagSeated"), (1.15, "ActionForward")]  # seconds, assault rifle


def cues() -> set:
    return {c["defName"] for f in (ROOT / "data/defs/SoundCues").glob("*.json") for c in json.loads(f.read_text(encoding="utf-8"))}


def read(path: Path):
    rate, x = wavfile.read(path)
    if rate != RATE or x.dtype != np.int16 or x.ndim != 1 or len(x) == 0:
        sys.exit(f"{path}: must be 48 kHz 16-bit mono")
    return x


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    out, known, chosen, unused = Path(sys.argv[1]), cues(), {}, []
    for job in map(Path, sys.argv[2:]):
        for folder in sorted(p for p in job.iterdir() if p.is_dir()):
            wavs = sorted(folder.glob(f"{folder.name}_[0-9]*.wav"))
            if not wavs or folder.name in LEFT_OUT:
                continue
            name = PLAYS_AS.get(folder.name, folder.name)
            cue = f"AG_{name}" if f"AG_{name}" in known else name
            if cue in known or cue in ON_THEIR_WAY:
                chosen[cue] = wavs
            else:
                unused.append(folder.name)
    for cue, like in SAME_AS.items():
        chosen[cue] = chosen[like]
    shutil.rmtree(out, ignore_errors=True)
    for cue, wavs in sorted(chosen.items()):
        (out / cue).mkdir(parents=True)
        for i, wav in enumerate(wavs, start=1):
            read(wav)
            shutil.copy2(wav, out / cue / f"{cue}_{i:02}.wav")
    (out / "Gun_Reload").mkdir()
    for v in range(2):
        mix = np.zeros(int(1.7 * RATE), np.float32)
        for at, action in RELOAD:
            files = chosen[f"AG_AssaultRifle_{action}"]
            x = read(files[v % len(files)]).astype(np.float32)[: len(mix) - int(at * RATE)]
            mix[int(at * RATE):int(at * RATE) + len(x)] += x
        wavfile.write(out / "Gun_Reload" / f"Gun_Reload_{v + 1:02}.wav", RATE, np.clip(mix, -32767, 32767).astype(np.int16))
    (out / "DONE.txt").write_text(f"{len(chosen) + 1} cues\n")
    files = list(out.rglob("*.wav"))
    print(f"{len(chosen) + 1} cues, {len(files)} files, {sum(f.stat().st_size for f in files) / 1e6:.0f} MB; no cue plays: {', '.join(unused) or 'none'}")
    missing = sorted(c for c in known if c.startswith("AG_") and "MagDrop" not in c and c != "AG_Mag_Pouch" and c not in chosen)
    print("gun cues still on older files:", ", ".join(missing) or "none")
    return 0


if __name__ == "__main__":
    sys.exit(main())
