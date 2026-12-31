#!/usr/bin/env python3
"""Makes the sounds of telekinesis (docs/design/abilities.md) out of nothing: the ground straining and letting go, the pressure of
holding it, the shove, the hold breaking, and the weight under a heavy landing. Needs numpy. The same seed gives the same
files, which are in Git: game/Content/Rim3D/Sounds/cues/Mind_*/. The hold joins up with itself without a click."""
import wave
from pathlib import Path

import numpy as np

RATE = 44100
OUT = Path(__file__).resolve().parent.parent / "game" / "Content" / "Rim3D" / "Sounds" / "cues"
rng = np.random.default_rng(24122)


def clock(seconds):
    return np.arange(int(seconds * RATE)) / RATE


def noise(seconds, low, high, slope=0.5):
    """Noise between two pitches that joins up with itself."""
    n = int(seconds * RATE)
    f = np.fft.rfftfreq(n, 1 / RATE)
    gain = 1 / (1 + (low / np.maximum(f, 1e-3)) ** 6) / (1 + (f / high) ** 6) * np.maximum(f, 20.0) ** -slope
    out = np.fft.irfft(gain * np.exp(2j * np.pi * rng.random(len(f))), n)
    return out / np.abs(out).max()


def glide(seconds, start, end, bend):
    """A tone falling or rising from one pitch to another; `bend` seconds to get most of the way."""
    t = clock(seconds)
    pitch = end + (start - end) * np.exp(-t / bend)
    return np.sin(2 * np.pi * np.cumsum(pitch) / RATE)


def sweep(seconds, pitches, width=0.45):
    """Air rushing: noise in a band that moves through `pitches` (evenly spaced in time)."""
    t = clock(seconds)
    bands = np.geomspace(90, 7000, 22)
    where = np.log(np.interp(t / seconds, np.linspace(0, 1, len(pitches)), pitches))
    return sum(noise(seconds, b * 0.82, b * 1.22, 0.0) * np.exp(-((where - np.log(b)) / width) ** 2) for b in bands)


def body(source, tones):
    """The source heard through something that rings: (pitch, loudness, seconds to die away)."""
    out = np.zeros(len(source))
    for pitch, loud, die in tones:
        t = clock(min(die * 6, 0.6))
        ring = np.sin(2 * np.pi * pitch * t) * np.exp(-t / die)
        n = len(source) + len(ring)
        out += loud * np.fft.irfft(np.fft.rfft(source, n) * np.fft.rfft(ring, n), n)[: len(source)]
    return out


def grains(seconds, rate_from, rate_to):
    """Single small slips, more or fewer a second as it goes on, none like the last."""
    out = np.zeros(int(seconds * RATE))
    at = 0.0
    while at < seconds - 0.01:
        k = int(at * RATE)
        out[k:k + 3] += rng.uniform(0.25, 1.0) * rng.choice([-1, 1])
        at += rng.exponential(1.0 / np.interp(at, [0, seconds], [rate_from, rate_to])) + 0.0012
    return out


def fade(seconds, up, down):
    t = clock(seconds)
    return np.minimum(1, t / up) * np.minimum(1, (seconds - t) / down)


def full(sound):
    return sound / np.abs(sound).max()


def save(name, take, sound, peak):
    folder = OUT / name
    folder.mkdir(parents=True, exist_ok=True)
    with wave.open(str(folder / f"{take}.wav"), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes((np.tanh(full(sound) * 1.15) / np.tanh(1.15) * peak * 32767).astype("<i2").tobytes())


def hold():
    seconds = 8.0
    t = clock(seconds)
    turn = 2 * np.pi * t / seconds
    # Pressure more than a note: two low tones a hair apart that lean on each other, never at the same pace.
    lean = 0.7 + 0.18 * np.sin(5 * turn) + 0.12 * np.sin(13 * turn + 1.1)
    low = sum(a * np.sin(2 * np.pi * f * t + p) for f, a, p in ((41.0, 1.0, 0.0), (41.625, 0.8, 1.0), (61.5, 0.42, 2.0), (82.75, 0.24, 0.4), (123.375, 0.1, 1.7)))
    # Air dragged round and round it.
    swirl = noise(seconds, 160, 520) * (0.55 + 0.45 * np.sin(9 * turn)) + 0.55 * noise(seconds, 520, 1500) * (0.5 + 0.5 * np.sin(9 * turn + 2.2))
    air = noise(seconds, 2600, 6800, 0.2) * (0.5 + 0.5 * np.sin(4 * turn + 0.6)) ** 2
    out = 0.60 * full(low) * lean + 0.42 * swirl + 0.05 * air
    # Grit ticking on grit.
    for _ in range(46):
        k = rng.integers(0, len(t))
        tick = clock(0.02)
        tone = np.sin(2 * np.pi * rng.uniform(1500, 5200) * tick) * np.exp(-tick / rng.uniform(0.0012, 0.004))
        np.add.at(out, (k + np.arange(len(tick))) % len(t), tone * rng.uniform(0.02, 0.10))
    return out


def strain():
    # A light thing comes free after 0.27 seconds, the heaviest after 0.67 (Abilities.json): full by the first, gone by the last.
    seconds = 0.66
    t = clock(seconds)
    grow = np.minimum(1, t / 0.3) ** 1.4
    slip = body(grains(seconds, 34, 190), [(rng.uniform(150, 210), 1.0, 0.03), (rng.uniform(380, 520), 0.55, 0.016), (rng.uniform(900, 1300), 0.25, 0.008)])
    grit = body(grains(seconds, 60, 620), [(2300, 0.5, 0.002), (4100, 0.4, 0.0012)])
    press = glide(seconds, 30, 58, 0.5) * grow
    return (0.62 * full(slip) * (0.35 + 0.65 * grow) + 0.22 * full(grit) * grow + 0.5 * press) * fade(seconds, 0.03, 0.3)


def loose():
    """The last of the soil lets go: a short pop with roots and crumbs in it, then grit raining back."""
    seconds = 1.0
    t = clock(seconds)
    pop = np.sin(2 * np.pi * np.cumsum(48 + rng.uniform(70, 95) * np.exp(-t / 0.018)) / RATE) * np.exp(-t / 0.08)
    tear = body(grains(seconds, 900, 12) * np.exp(-t / 0.05), [(rng.uniform(170, 230), 1.0, 0.02), (rng.uniform(480, 620), 0.7, 0.01), (1500, 0.35, 0.004)])
    rain = body(grains(seconds, 10, 150) * np.exp(-((t - 0.38) / 0.17) ** 2), [(1900, 0.6, 0.003), (3700, 0.5, 0.0015), (640, 0.4, 0.006)])
    suck = sweep(seconds, [240, 700, 1100, 800, 500]) * np.exp(-t / 0.1)
    return (0.9 * pop + 0.6 * full(tear) + 0.2 * full(rain) + 0.25 * full(suck)) * fade(seconds, 0.002, 0.2)


def throw():
    seconds, pull = 1.2, 0.07
    t = clock(seconds)
    after = np.maximum(t - pull, 0)
    draw = sweep(seconds, [300, 900, 900, 900]) * np.where(t < pull, (t / pull) ** 2, np.exp(-after / 0.012))
    drop = np.sin(2 * np.pi * np.cumsum(np.where(t < pull, 0, 37 + rng.uniform(85, 110) * np.exp(-after / 0.035))) / RATE) * (t >= pull) * np.exp(-after / 0.17)
    slap = noise(seconds, 180, 2600) * (t >= pull) * np.exp(-after / 0.022)
    rush = sweep(seconds, [700, 1500, 900, 420, 260, 180]) * (t >= pull) * (1 - np.exp(-after / 0.02)) * np.exp(-after / 0.24)
    return (0.25 * full(draw) + 1.0 * drop + 0.5 * slap + 0.55 * full(rush)) * fade(seconds, 0.004, 0.25)


def broken():
    seconds = 0.9
    t = clock(seconds)
    sag = glide(seconds, rng.uniform(150, 180), 34, 0.11) * np.exp(-t / 0.2)
    air = sweep(seconds, [2400, 900, 400, 220]) * np.exp(-t / 0.16)
    snap = body(grains(seconds, 420, 6) * np.exp(-t / 0.12), [(760, 0.6, 0.006), (1900, 0.6, 0.003), (3600, 0.4, 0.0015)])
    return (0.8 * sag + 0.5 * full(air) + 0.45 * full(snap)) * fade(seconds, 0.002, 0.2)


def thud():
    seconds = 1.1
    t = clock(seconds)
    low = np.sin(2 * np.pi * np.cumsum(31 + rng.uniform(48, 66) * np.exp(-t / 0.03)) / RATE) * np.exp(-t / 0.19)
    earth = noise(seconds, 45, 260) * np.exp(-t / 0.09)
    rubble = body(grains(seconds, 260, 10) * np.exp(-t / 0.18), [(330, 0.6, 0.012), (780, 0.4, 0.006), (1700, 0.2, 0.003)])
    return (1.0 * low + 0.7 * earth + 0.14 * full(rubble)) * fade(seconds, 0.002, 0.3)


if __name__ == "__main__":
    save("Mind_Hold", 1, hold(), 0.55)
    for take in (1, 2, 3):
        save("Mind_Strain", take, strain(), 0.62)
        save("Mind_Throw", take, throw(), 0.90)
        save("Mind_Thud", take, thud(), 0.90)
    for take in (1, 2):
        save("Mind_Break", take, broken(), 0.70)
    for take in (1, 2, 3):
        save("Mind_Loose", take, loose(), 0.75)
