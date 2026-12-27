"""Gather Astra's finished world sound jobs into World_Sounds_4, the set install_sounds.py puts in the game (cloud side).

  python3 -I tools/astra_sounds/pack_world.py <out: .../World_Sounds_4> <job folder> [<job folder> ...]

A job folder holds one folder per cue, <Cue>/<Cue>_01.wav ... (48 kHz 16-bit mono). A later job's cue replaces an earlier
one's. One-shots lose the silence before their start (a click must come with the click); loops are copied untouched, so
their seams stay whole. Cues that data/defs/SoundCues doesn't have are listed and left out.
"""
import json
import shutil
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile

ROOT = Path(__file__).resolve().parents[2]
RATE = 48000
LATEST = 0.012  # seconds before a one-shot's start that are kept
START = 0.03    # of its peak: where a sound starts


def trimmed(x):
    """Starts at once and ends in silence: a tick cut off while it still sounds would click twice."""
    tail = int(min(0.012 * RATE, len(x) * 0.3))
    if np.abs(x[-tail:].astype(np.float32)).max() > np.abs(x.astype(np.float32)).max() * 0.02:
        x = x.astype(np.float32)
        x[-tail:] *= np.linspace(1.0, 0.0, tail)
        x = x.astype(np.int16)
    loud = np.abs(x.astype(np.float32))
    first = int(np.argmax(loud > loud.max() * START))
    cut = max(0, first - int(LATEST * RATE))
    if cut < int(0.015 * RATE):
        return x
    y = x[cut:].astype(np.float32)
    ramp = int(0.003 * RATE)
    y[:ramp] *= np.linspace(0.0, 1.0, ramp)
    return y.astype(np.int16)


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    out = Path(sys.argv[1])
    if out.name != "World_Sounds_4":
        sys.exit("the set's folder must be called World_Sounds_4: it is emptied first")
    cues = {c["defName"]: c for f in (ROOT / "data/defs/SoundCues").glob("*.json") for c in json.loads(f.read_text(encoding="utf-8"))}
    chosen, unused = {}, []
    for job in map(Path, sys.argv[2:]):
        for folder in sorted(p for p in job.iterdir() if p.is_dir()):
            wavs = sorted(folder.glob(f"{folder.name}_[0-9]*.wav"))
            if wavs and folder.name in cues:
                chosen[folder.name] = wavs
            elif wavs:
                unused.append(folder.name)
    shutil.rmtree(out, ignore_errors=True)
    late = 0
    for cue, wavs in sorted(chosen.items()):
        (out / cue).mkdir(parents=True)
        for i, wav in enumerate(wavs, start=1):
            rate, x = wavfile.read(wav)
            if rate != RATE or x.dtype != np.int16 or x.ndim != 1 or len(x) == 0:
                sys.exit(f"{wav}: must be 48 kHz 16-bit mono")
            y = x if cues[cue].get("loop") else trimmed(x)
            late += len(y) != len(x)
            wavfile.write(out / cue / f"{cue}_{i:02}.wav", RATE, y)
    (out / "DONE.txt").write_text(f"{len(chosen)} cues\n")
    files = list(out.rglob("*.wav"))
    print(f"{len(chosen)} cues, {len(files)} files, {sum(f.stat().st_size for f in files) / 1e6:.0f} MB, {late} started late and were cut")
    print("no cue plays:", ", ".join(unused) or "none")
    world = json.loads((ROOT / "data/defs/SoundCues/World.json").read_text(encoding="utf-8"))
    print("still without a recording:", ", ".join(c["defName"] for c in world if c["defName"] not in chosen) or "none")
    return 0


if __name__ == "__main__":
    sys.exit(main())
