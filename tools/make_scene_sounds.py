#!/usr/bin/env python3
"""Makes the sounds of the Ordo Historia scene (docs/design/scenes.md) out of nothing: a fan that catches once a turn, two
low notes, a hull cooling, a relay, a knee on a deck, a soft push of air. Needs numpy. The same seed gives the same files,
which are in Git: game/Content/Rim3D/Sounds/cues/Scene_*/1.wav. Loops join without a click."""
import wave
from pathlib import Path

import numpy as np

RATE = 44100
OUT = Path(__file__).resolve().parent.parent / "game" / "Content" / "Rim3D" / "Sounds" / "cues"
rng = np.random.default_rng(6650)


def noise(seconds, low, high, slope=0.0):
    """Noise between two pitches that joins up with itself (made round, by its spectrum)."""
    n = int(seconds * RATE)
    f = np.fft.rfftfreq(n, 1 / RATE)
    gain = 1 / (1 + (low / np.maximum(f, 1e-3)) ** 4) / (1 + (f / high) ** 4) * np.maximum(f, 20.0) ** -slope
    out = np.fft.irfft(gain * np.exp(2j * np.pi * rng.random(len(f))), n)
    return out / np.abs(out).max()


def ring(tones, seconds):
    """Struck metal: (pitch, loudness, seconds to die away) for each tone."""
    t = np.arange(int(seconds * RATE)) / RATE
    out = sum(a * np.sin(2 * np.pi * f * t + rng.random() * 6.28) * np.exp(-t / d) for f, a, d in tones)
    return out * np.minimum(1.0, t / 0.0008)


def add(into, sound, at, gain=1.0):
    """Lays a sound into a loop; what runs over the end comes round at the start."""
    index = (int(at * RATE) + np.arange(len(sound))) % len(into)
    np.add.at(into, index, sound * gain)


def save(name, sound, peak):
    sound = sound / np.abs(sound).max() * peak
    folder = OUT / name
    folder.mkdir(parents=True, exist_ok=True)
    with wave.open(str(folder / "1.wav"), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes((sound * 32767).astype("<i2").tobytes())


def fan():
    seconds, turns, blades = 6.0, 13, 5
    t = np.arange(int(seconds * RATE)) / RATE
    turn = t * turns / seconds
    chop = 0.62 + 0.38 * np.sin(2 * np.pi * turn * blades) ** 2
    out = 0.5 * noise(seconds, 120, 900, 0.5) * chop + 0.12 * noise(seconds, 900, 3200, 0.5) * chop
    out += 0.08 * np.sin(2 * np.pi * 100 * t) + 0.04 * np.sin(2 * np.pi * 200 * t + 1)
    for i in range(turns):  # one blade is bent: it catches the grille every time round, never quite the same
        late = rng.normal(0, 0.006)
        hard = rng.uniform(0.75, 1.15)
        tick = ring([(1870, 0.5, 0.011), (2930, 0.35, 0.008), (4410, 0.2, 0.005), (640, 0.5, 0.02)], 0.12)
        add(out, tick, i * seconds / turns + 0.05 + late, 0.62 * hard)
        add(out, ring([(1310, 0.4, 0.02), (520, 0.3, 0.03)], 0.15), i * seconds / turns + 0.085 + late, 0.16 * hard)
    return out


def notes():
    seconds = 8.0
    t = np.arange(int(seconds * RATE)) / RATE
    first = 0.5 + 0.5 * np.cos(2 * np.pi * t / seconds)
    first = first ** 0.8
    out = np.zeros_like(t)
    for pitch, level in ((55.0, first), (65.375, (1 - (0.5 + 0.5 * np.cos(2 * np.pi * t / seconds))) ** 0.8)):
        for k, a in ((1, 1.0), (2, 0.42), (3, 0.16), (4, 0.07), (5, 0.03)):
            out += level * a * (np.sin(2 * np.pi * pitch * k * t) + 0.6 * np.sin(2 * np.pi * (pitch * k + 0.375) * t))
    return out * (1 + 0.05 * noise(seconds, 1, 7))


def room():
    seconds = 16.0
    out = 0.35 * noise(seconds, 30, 160, 1.0) + 0.05 * noise(seconds, 1800, 6500, 0.4)  # air in the hull, jungle a long way off
    at = 0.4
    while at < seconds - 0.4:  # steel shrinking as it cools
        base = rng.uniform(700, 2600)
        tick = ring([(base, 0.6, 0.02), (base * 1.47, 0.4, 0.014), (base * 2.31, 0.2, 0.008), (base * 0.31, 0.35, 0.05)], 0.35)
        add(out, tick, at, rng.uniform(0.08, 0.42))
        at += rng.exponential(1.1) + 0.12
    add(out, ring([(92, 1.0, 0.5), (151, 0.5, 0.4), (233, 0.3, 0.25)], 2.2), 9.3, 0.35)  # and once, a whole plate
    return out


def relay():
    out = np.zeros(int(0.5 * RATE))
    add(out, ring([(2100, 0.6, 0.006), (3350, 0.5, 0.004), (780, 0.9, 0.014), (240, 0.8, 0.03)], 0.3), 0.01, 1.0)
    add(out, ring([(1750, 0.5, 0.006), (690, 0.7, 0.014)], 0.3), 0.034, 0.5)
    return out


def knee():
    out = np.zeros(int(1.6 * RATE))
    add(out, ring([(62, 1.0, 0.09), (118, 0.7, 0.12), (205, 0.35, 0.16), (411, 0.18, 0.1)], 1.2), 0.01, 1.0)
    scuff = noise(0.25, 300, 2600, 0.5) * np.exp(-np.arange(int(0.25 * RATE)) / RATE / 0.05)
    add(out, scuff, 0.012, 0.5)
    return out


def push():
    seconds = 3.0
    t = np.arange(int(seconds * RATE)) / RATE
    swell = np.minimum(1, t / 0.05) * np.exp(-t / 0.7)
    out = swell * (0.8 * np.sin(2 * np.pi * (34 * t + 9 * (1 - np.exp(-t * 3)))) + 0.55 * noise(seconds, 60, 420, 0.8))
    grit = noise(seconds, 2500, 9000, 0.2) * np.exp(-((t - 0.35) / 0.3) ** 2)
    return (out + 0.12 * grit) * np.clip((seconds - t) / 0.4, 0, 1)


if __name__ == "__main__":
    save("Scene_Fan", fan(), 0.7)
    save("Scene_Notes", notes(), 0.75)
    save("Scene_Room", room(), 0.6)
    save("Scene_Relay", relay(), 0.8)
    save("Scene_Knee", knee(), 0.85)
    save("Scene_Wave", push(), 0.85)
    print("six sounds in", OUT)
