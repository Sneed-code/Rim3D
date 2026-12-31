#!/usr/bin/env python3
"""Layers the sounds of the dimensional door (docs/design/abilities.md) from the game's own finished recordings of wind, water, glass and ice and from
bowed glass worked out here: a door is a thin pane of air, so everything rings and breathes and nothing booms.

    python3 tools/make_door_sounds.py [only this cue]

The finished files are in Git (game/Content/Rim3D/Sounds/cues/Spell_Door*), so this only runs again to change them. Needs numpy."""
import sys
import wave
from pathlib import Path

import numpy as np

import make_spell_sounds as kit
from make_spell_sounds import OUT, RATE, band, clock, fade, full, lay, loop, save, snap, thump

rng = np.random.default_rng(301230)


def take(cue, which, start, seconds, speed=1.0):
    """A stretch of one of our own finished sounds, gone round as often as it takes."""
    files = sorted((OUT / cue).glob("*.wav"))
    with wave.open(str(files[which % len(files)]), "rb") as f:
        whole = np.frombuffer(f.readframes(f.getnframes()), "<i2").reshape(-1, f.getnchannels()).mean(1) / 32768.0
        rate = f.getframerate()
    at = (start * rate + np.arange(int(seconds * RATE)) * speed * rate / RATE) % (len(whole) - 1)
    return full(np.interp(at, np.arange(len(whole)), whole))


def wind(sound, low, high):
    """That part of a recording with its hiss brought up: the wind was recorded far off, here it goes by the ear."""
    f = np.fft.rfftfreq(len(sound), 1 / RATE)
    near = np.fft.irfft(np.fft.rfft(sound) * (np.maximum(f, 20) / low) ** 0.9, len(sound))
    return full(band(near, low, high))


def glass(seconds, note, rub=1.0, drift=0.004):
    """A wine glass rubbed with a wet finger: its overtones aren't whole ones, two lie close and beat, and the finger sticks and slips."""
    t = clock(seconds)
    slow = np.interp(t, np.arange(0, seconds + 0.5, 0.25), rng.normal(size=len(np.arange(0, seconds + 0.5, 0.25))))
    out = np.zeros(len(t))
    for over, loud in ((1.0, 1.0), (2.32, 0.42), (4.25, 0.20), (6.63, 0.09), (9.38, 0.04)):
        for split in (-0.0013, 0.0011):
            f = note * over * (1 + split * over + drift * slow)
            out += loud * np.sin(2 * np.pi * np.cumsum(f) / RATE + rng.uniform(0, 6.28))
    breath = band(rng.normal(size=len(t)), note * 0.8, note * 3)
    stick = 0.75 + 0.25 * full(band(rng.normal(size=len(t)), 5, 30))
    return full(full(out) * stick + 0.16 * rub * full(breath))


def chord(seconds, notes, **more):
    return full(sum(k * glass(seconds, n, **more) for k, n in notes))


def swept(sound, start, end, seconds):
    """The same sound with its pitch drawn from one place to another."""
    t = np.linspace(0, 1, int(seconds * RATE))
    at = np.cumsum(start * (end / start) ** t)
    return np.interp(at % (len(sound) - 1), np.arange(len(sound)), sound)


def call():
    # Drawn between two hands: one glass begins to sing, another a fifth up, the air is pulled in.
    for k in (1, 2, 3):
        s = 1.3
        t = clock(s)
        up = np.interp(t, (0, 0.9, 1.15, s), (0, 1, 0.8, 0))
        sing = swept(chord(3.0, ((1, 311 * (1 + 0.02 * k)), (0.6, 466))), 0.70, 1.12, s) * up
        air = wind(take("Amb_WindOpen", k, 2.0 * k, s, 1.7), 300, 5000) * up ** 2
        ice = take("Spell_IceForm", k, 0.1, 0.8, 1.5)
        save("Spell_DoorCall", k, fade(lay(s, (sing, 0.75, 0), (air, 0.7, 0), (ice, 0.22, 0.25)), 0.03, 0.2), 0.7)


def gather():
    s = 9.0
    t = clock(s)
    sing = chord(s, ((1, 311), (0.55, 466.5), (0.3, 207.5)))
    air = wind(take("Amb_WindOpen", 0, 1.0, s, 1.35), 200, 3500) * (0.8 + 0.2 * np.sin(2 * np.pi * t / 4.5))
    save("Spell_DoorGather", 1, loop(lay(s, (sing, 0.55, 0), (air, 0.6, 0)), 1.2), 0.5)


def opens():
    # A pinhole whistles, the air parts within 0.4 s, and what is left rings: a great pane that has just been set.
    for k in (1, 2, 3):
        s = 2.6
        pin = swept(glass(2.0, 1650 + 90 * k, rub=2.5), 1.6, 0.34, 0.40) * np.interp(clock(0.40), (0, 0.03, 0.30, 0.40), (0, 0.8, 1, 0))
        part = wind(take("Spell_ColdBlast", k, 0.0, 1.4, 1.15), 120, 9000) * np.interp(clock(1.4), (0, 0.10, 0.38, 0.62, 1.4), (0, 0.35, 1, 0.35, 0))
        tear = take("Spell_IceCrack", k, 0.0, 0.7, 1.6)
        ring = chord(2.1, ((1, 207), (0.7, 311), (0.4, 622)), rub=0.5) * np.exp(-clock(2.1) / 0.55) * np.minimum(1, clock(2.1) / 0.01)
        save("Spell_DoorOpen", k, fade(lay(s, (pin, 0.5, 0), (part, 1.0, 0), (tear, 0.30, 0.04), (snap(), 0.55, 0.39), (thump(95, 44, 0.05, 0.22), 0.75, 0.39), (ring, 0.62, 0.40)), 0.004, 0.6), 0.95, 1.35)


def hold():
    # The two sides breathe through it: wind that belongs to somewhere else, over a pane that never quite stops ringing.
    for k in (1, 2):
        s = 13.0
        t = clock(s)
        low = chord(s, ((1, 103.6), (0.7, 155.6), (0.25, 311)), rub=0.4) * (0.75 + 0.25 * np.sin(2 * np.pi * t / 5.9 + k))
        air = wind(take("Amb_WindOpen", k, 6.0 * k, s, 0.8), 90, 1800)
        far = wind(take("Amb_WindTrees", k, 3.0, s, 1.0), 400, 5000) * (0.5 + 0.5 * np.sin(2 * np.pi * t / 4.1 + 2 * k)) ** 2
        save("Spell_DoorHold", k, loop(lay(s, (low, 0.6, 0), (air, 0.7, 0), (far, 0.35, 0)), 1.5), 0.55)


def passes():
    # The surface gives and closes behind you, like a face through still water without the wet.
    for k in (1, 2, 3, 4):
        s = 0.9
        t = clock(s)
        give = swept(wind(take("Amb_WindOpen", k, 1.3 * k, 3.0, 1.0), 150, 4500), 0.8, 2.1 + 0.15 * k, s) * np.interp(t, (0, 0.10, 0.22, s), (0, 1, 0.45, 0))
        dip = thump(150 + 12 * k, 62, 0.05, 0.10, 0.6)
        ring = glass(s, 415 * (1 + 0.03 * k), rub=0.6) * np.exp(-t / 0.18) * np.minimum(1, t / 0.02)
        save("Spell_DoorPass", k, fade(lay(s, (give, 0.9, 0), (dip, 0.7, 0.05), (ring, 0.35, 0.07)), 0.004, 0.25), 0.8, 1.25)


def shut():
    # It draws together in 0.35 s, whistling up to a point, and the air claps shut over it.
    for k in (1, 2, 3):
        s = 1.7
        pull = wind(take("Spell_ColdBlast", k, 0.0, 0.7, 1.2), 200, 8000)[::-1] * np.interp(clock(0.7), (0, 0.36, 0.40, 0.7), (0.15, 1, 0, 0))
        pin = swept(glass(2.0, 520 + 30 * k, rub=2.0), 0.7, 3.2, 0.36) * np.interp(clock(0.36), (0, 0.3, 0.36), (0.2, 1, 0))
        ring = chord(1.2, ((1, 1244 + 40 * k), (0.4, 1865)), rub=0.2) * np.exp(-clock(1.2) / 0.22)
        chips = take("Glass_BulletCrack", k, 0.0, 0.6, 1.3)
        save("Spell_DoorShut", k, fade(lay(s, (pull, 0.8, 0), (pin, 0.5, 0), (snap(), 0.9, 0.35), (thump(130, 58, 0.03, 0.10, 0.6), 0.8, 0.35), (ring, 0.28, 0.36), (chips, 0.16, 0.36)), 0.004, 0.4), 0.92, 1.35)


if __name__ == "__main__":
    kit.rng = rng
    for name, make in (("call", call), ("gather", gather), ("open", opens), ("hold", hold), ("pass", passes), ("shut", shut)):
        if len(sys.argv) < 2 or name in sys.argv[1:]:
            make()
