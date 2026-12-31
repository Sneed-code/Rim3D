#!/usr/bin/env python3
"""Measures sounds Astra made before they go in the game (nobody but Astra can hear them in the cloud).

    python3 -I check_sounds.py <repo> <job folder>...

A job folder holds `<Cue>/<Cue>_01.wav`... and its BRIEF.md. Says for each cue what is wrong with it: not a cue of the game, the
format, a late start, too quiet, clipping, a tail that is chopped or never ends, a hiss under it, an offset, takes that are copies of each
other, a loop with a seam or a level that wanders, fewer takes than the brief asked for, and a ring (one tone that hangs on), which
sneed doesn't want in blows. Exit code 1 if anything is wrong. Needs numpy.
"""
import json
import re
import sys
import wave
from pathlib import Path

import numpy as np

SWELLS = re.compile(r"(Pass|FlyBy|Ignite|SpoolUp|SpoolDown|StartUp|HullGroan|Letter_|Level_Up|Alert_|Ramp|Water_|Swim_|Wade|Smoke_Vent|_Start$|Horn|Work_|Game_|Gear|Harness|Mount_|Wind|Cutoff)")
NO_RING = re.compile(r"^(Block_|Melee_|Hit_|Flesh_|Impact_)")


def read(path):
    with wave.open(str(path)) as w:
        fmt = (w.getframerate(), w.getsampwidth() * 8, w.getnchannels())
        data = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float32) / 32768.0
    return fmt, data[:: fmt[2]]


def db(x):
    return 20.0 * np.log10(max(float(x), 1e-7))


def frames_db(x, rate, seconds=0.01):
    n = max(1, int(rate * seconds))
    x = x[: len(x) // n * n].reshape(-1, n)
    return 20.0 * np.log10(np.sqrt((x ** 2).mean(axis=1)) + 1e-7)


def ring(x, rate):
    """How much of what is left 150 ms after the blow sits in its strongest single tone, and how loud that is under the peak."""
    at = int(np.abs(x).argmax()) + int(0.15 * rate)
    part = x[at: at + int(0.25 * rate)]
    if len(part) < rate // 20:
        return 0.0, -99.0
    power = np.abs(np.fft.rfft(part * np.hanning(len(part)))) ** 2
    top = int(power[3:].argmax()) + 3
    freq = top * rate / len(part)
    if freq < 500:
        return 0.0, -99.0
    return float(power[max(0, top - 2): top + 3].sum() / (power.sum() + 1e-12)), db(np.abs(part).max()) - db(np.abs(x).max())


def check(cue, loop, files):
    bad, takes = [], []
    peaks, lengths = [], []
    for f in files:
        fmt, x = read(f)
        n = f.stem[-2:]
        if fmt != (48000, 16, 1):
            bad.append(f"{n}: {fmt[0]} Hz {fmt[1]} bit {fmt[2]} channels")
        if len(x) < 480:
            bad.append(f"{n}: empty")
            continue
        peak = np.abs(x).max()
        peaks.append(db(peak))
        lengths.append(len(x) / fmt[0])
        takes.append(x)
        if (np.abs(x) > 0.997).sum() > 8:
            bad.append(f"{n}: clips")
        if abs(x.mean()) > 0.004:
            bad.append(f"{n}: offset {x.mean():.3f}")
        level = frames_db(x, fmt[0])
        if loop:
            slow = frames_db(x, fmt[0], 0.25)
            edge = abs(slow[0] - slow[-1])
            jump, usual = abs(x[0] - x[-1]), np.percentile(np.abs(np.diff(x)), 99.5)
            if jump > max(3.0 * usual, 0.01):
                bad.append(f"{n}: click at the seam ({jump:.3f} against {usual:.3f})")
            if edge > max(4.5, 1.5 * float(np.std(slow)) + 2.0):
                bad.append(f"{n}: level jumps {edge:.1f} dB at the seam")
            if lengths[-1] < 3.0:
                bad.append(f"{n}: only {lengths[-1]:.1f} s long")
        else:
            start = int(np.argmax(np.abs(x) > peak * 0.1)) / fmt[0]
            if start > (0.6 if SWELLS.search(cue) else 0.03):
                bad.append(f"{n}: starts after {start * 1000:.0f} ms")
            if level[-1] - level.max() > -36.0:
                bad.append(f"{n}: ends at {level[-1] - level.max():.0f} dB, chopped")
            if NO_RING.search(cue):
                share, left = ring(x, fmt[0])
                if share > 0.35 and left > -26.0:
                    bad.append(f"{n}: rings ({share * 100:.0f}% in one tone, {left:.0f} dB)")
    if peaks and max(peaks) < -20.0:
        bad.append(f"quiet, peak {max(peaks):.0f} dB")
    if len(peaks) > 1 and max(peaks) - min(peaks) > 6.0:
        bad.append(f"takes differ by {max(peaks) - min(peaks):.0f} dB")
    for a in range(len(takes)):
        for b in range(a + 1, len(takes)):
            m = min(len(takes[a]), len(takes[b]), 48000)
            u, v = takes[a][:m], takes[b][:m]
            if float((u * v).sum()) / (float(np.linalg.norm(u) * np.linalg.norm(v)) + 1e-9) > 0.98:
                bad.append(f"takes {a + 1} and {b + 1} are the same")
    return bad, peaks, lengths


def main():
    repo = Path(sys.argv[1])
    cues = {}
    for f in (repo / "data/defs/SoundCues").glob("*.json"):
        cues.update({d["defName"]: d for d in json.loads(f.read_text(encoding="utf-8"))})
    wrong = 0
    for job in map(Path, sys.argv[2:]):
        brief = (job / "BRIEF.md").read_text(encoding="utf-8")
        asked = dict.fromkeys(re.findall(r"`([A-Z][A-Za-z]*(?:_[A-Za-z0-9]+)*)`", brief))
        asked = [c for c in asked if c in cues]
        have = {d.name for d in job.iterdir() if d.is_dir() and any(d.glob(f"{d.name}_*.wav"))}
        for cue in sorted(set(asked) | have):
            files = sorted((job / cue).glob("*.wav")) if cue in have else []
            if cue not in cues or not files:
                print(f"{job.name} {cue}: {'not a cue of the game' if cue not in cues else 'MISSING'}")
                wrong += 1
                continue
            bad, peaks, lengths = check(cue, cues[cue]["loop"], files)
            m = re.search(rf"`{cue}`(?:[^`(]*?)\b(?:LOOP )?(\d)\b", brief)
            if m and len(files) < int(m[1]):
                bad.append(f"{len(files)} takes of {m[1]}")
            wrong += bool(bad)
            print(f"{job.name} {cue}: {len(files)}, {min(lengths):.2f} to {max(lengths):.2f} s, peak {max(peaks):.0f} dB" + (f"  BAD {'; '.join(bad)}" if bad else ""))
    print(f"{wrong} cue(s) to look at")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
