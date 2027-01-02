#!/usr/bin/env python3
"""Layers the sounds of the shadowbolt and of frost nova (docs/design/abilities.md): the bolt is wet, torn and heavy, with no spark or flame in it; the
nova is a palm slammed on frozen ground and ice that runs outwards from it. Made of the game's own finished recordings (ice, fire slowed until it is
only a roar, slime, a rift) and four CC0 recordings from freesound.org: cloth torn 719005 and 565970, boiling mud 415608, a dark rush of air 431976.

    python3 tools/make_shadow_sounds.py <folder with <id>.wav, mono, 44100 Hz, 16 bit> [only this cue]

The finished files are in Git (game/Content/Rim3D/Sounds/cues/Spell_Shadow*, Spell_Nova*), so this only runs again to change them. Needs numpy."""
import sys
from pathlib import Path

import numpy as np

import make_door_sounds as door
import make_spell_sounds as kit
from make_door_sounds import take
from make_spell_sounds import RATE, band, clock, cut, fade, full, lay, loop, save, snap, thump

rng = np.random.default_rng(311231)


def shape(seconds, *points):
    return np.interp(clock(seconds), *zip(*points))


def growl(seconds, note, rough=0.5):
    """Something low that is held and shudders."""
    t = clock(seconds)
    slow = np.interp(t, np.arange(0, seconds + 0.2, 0.1), rng.normal(size=len(np.arange(0, seconds + 0.2, 0.1))))
    f = note * (1 + 0.03 * slow)
    at = 2 * np.pi * np.cumsum(f) / RATE
    out = np.tanh(2.2 * np.sin(at) + 1.1 * np.sin(1.503 * at + 1) + 0.6 * np.sin(2.01 * at))
    return full(out * (1 - rough + rough * full(np.abs(band(rng.normal(size=len(t)), 3, 22)))))


def whispers(seconds, speed=1.0):
    """Breath through a throat that isn't there: air with two moving hollows in it."""
    t = clock(seconds)
    air = rng.normal(size=len(t))
    out = np.zeros(len(t))
    for low, high, rate in ((420, 760, 5.1), (1150, 1900, 6.7), (2500, 3600, 8.3)):
        out += full(band(air, low, high)) * (0.35 + 0.65 * np.abs(np.sin(2 * np.pi * rate * speed * t / 2 + rng.uniform(0, 6)))) * (0.7 if low > 2000 else 1.0)
    return full(out)


def boil(seconds, start, speed=0.7):
    return full(band(cut(415608, start, seconds, speed), 60, 3500))


def shadow_call():
    # Air and light drawn into a palm: it swells and stops short.
    for k in (1, 2, 3):
        s = 0.62
        pull = full(cut(431976, 1.5 + 1.2 * k, s, 0.9 + 0.08 * k)) * shape(s, (0, 0), (0.42, 1), (0.52, 0.8), (s, 0))
        low = growl(s, 47 + 2 * k) * shape(s, (0, 0), (0.45, 1), (s, 0.1))
        save("Spell_ShadowCall", k, fade(lay(s, (pull, 0.8, 0), (low, 0.55, 0), (whispers(s, 1.3) * shape(s, (0, 0), (0.45, 1), (s, 0)), 0.35, 0), (boil(s, 4.0 * k, 0.9), 0.35, 0)), 0.03, 0.08), 0.72)


def shadow_hold():
    s = 6.6
    for k in (1, 2):
        beat = 0.72 + 0.28 * np.sin(2 * np.pi * 2.3 * clock(s))
        save("Spell_ShadowHold", k, loop(lay(s, (growl(s, 43 + 3 * k, 0.6) * beat, 0.7, 0), (boil(s, 9.0 * k, 0.62), 0.8, 0), (whispers(s, 0.8), 0.22, 0), (take("Rift_Hold", k, 0.5, s, 1.4), 0.35, 0))), 0.6)


def shadow_throw():
    # Torn loose from the hand.
    for k in (1, 2, 3):
        s = 0.95
        rip = full(cut(565970, 0.12 + 0.02 * k, 0.55, 0.72 + 0.07 * k)) * shape(0.55, (0, 1), (0.2, 0.8), (0.55, 0))
        rush = full(cut(431976, 3.2 + 0.7 * k, s, 1.5)) * shape(s, (0, 0.2), (0.07, 1), (0.35, 0.4), (s, 0))
        save("Spell_ShadowThrow", k, fade(lay(s, (rip, 0.85, 0), (rush, 0.8, 0), (thump(120, 44, 0.05, 0.16, 0.7), 0.9, 0.0), (growl(s, 62) * np.exp(-clock(s) / 0.22), 0.35, 0)), 0.002, 0.3), 0.88, 1.4)


def shadow_fly():
    # Cloth in a gale and a low roar: it goes by the ear in a moment.
    s = 4.6
    for k in (1, 2):
        flap = full(np.abs(band(rng.normal(size=int(s * RATE)), 9, 30)))
        save("Spell_ShadowFly", k, loop(lay(s, (full(band(take("Spell_FireFly", k, 0.3, s, 0.55), 40, 2600)) * (0.5 + 0.5 * flap), 1.0, 0), (growl(s, 70 + 5 * k, 0.7), 0.4, 0), (full(band(cut(719005, 1.0 * k, s, 0.6), 200, 5000)) * flap, 0.4, 0), (whispers(s, 1.6), 0.25, 0))), 0.8)


def shadow_burst():
    # Sucked in for a blink, then it bursts: a wet, heavy blow, a roar with no fire in it, and mist that settles.
    for k in (1, 2, 3):
        s, at = 2.7, 0.045
        suck = full(cut(431976, 2.0 + k, 0.05, 1.8)) * np.linspace(0, 1, int(0.05 * RATE)) ** 2
        blow = thump(135 - 8 * k, 31, 0.055, 0.34, 1.4)
        roar = full(band(take("Spell_FireBurst", k, 0.0, s, 0.52 + 0.03 * k), 35, 1900)) * shape(s, (0, 1), (0.25, 0.75), (0.9, 0.25), (s, 0))
        tear = full(cut(719005, (2.1, 5.4, 8.3)[k - 1], 0.7, 0.62)) * shape(0.7, (0, 1), (0.25, 0.6), (0.7, 0))
        wet = take("Slime_Slap", k, 0.0, 0.7, 0.62) * shape(0.7, (0, 1), (0.4, 0.5), (0.7, 0))
        rags = [(full(cut(565970, 0.1 + 0.08 * i, 0.22, 0.9 + 0.12 * i)) * np.exp(-clock(0.22) / 0.07), 0.30 - 0.04 * i, at + 0.16 + 0.13 * i + 0.05 * rng.random()) for i in range(5)]
        mist = whispers(s, 0.6) * shape(s, (0, 0), (0.2, 0.7), (0.9, 0.4), (s, 0))
        save("Spell_ShadowBurst", k, fade(lay(s, (suck, 0.35, 0), (snap(0.08), 0.5, at), (blow, 1.0, at), (roar, 0.85, at), (tear, 0.55, at), (wet, 0.55, at + 0.01), (boil(1.6, 15 + 5 * k, 0.8) * shape(1.6, (0, 0.2), (0.3, 1), (1.6, 0)), 0.40, at + 0.1), (mist, 0.24, at), *rags), 0.001, 0.8), 0.97, 1.7)


def nova_call():
    # Cold drawn down out of the air into raised hands.
    for k in (1, 2, 3):
        s = 0.6
        up = shape(s, (0, 0), (0.45, 1), (s, 0.2))
        save("Spell_NovaCall", k, fade(lay(s, (take("Spell_ColdBreath", k, 0.0, s, 0.85), 0.9, 0), (door.wind(take("Amb_WindOpen", k, 3.0 * k, s, 2.0), 500, 7000) * up, 0.6, 0), (take("Spell_IceForm", k, 0.2, s, 1.7) * up, 0.5, 0), (door.glass(s, 830 + 40 * k) * up ** 2, 0.12, 0)), 0.02, 0.1), 0.7)


def nova_burst():
    # Palms on the ground, one hard crack, and the ice runs away from it to all sides: ticks that get thinner and farther.
    for k in (1, 2, 3):
        s = 2.9
        front = full(band(take("Spell_ColdBlast", k, 0.0, 1.5, 0.92 + 0.05 * k), 90, 12000)) * shape(1.5, (0, 1), (0.12, 0.8), (0.55, 0.35), (1.5, 0))
        crack = take("Spell_IceBreak", k, 0.0, 0.9, 0.8) * np.exp(-clock(0.9) / 0.22)
        run = []
        for i in range(34):
            when = 0.05 + 0.62 * (i / 33) ** 0.9 + 0.02 * rng.random()
            run.append((take("Spell_IceForm", int(rng.integers(0, 9)), 0.9 * rng.random(), 0.16, rng.uniform(0.9, 1.6)) * np.exp(-clock(0.16) / 0.05), 0.46 * (1 - 0.65 * i / 33), when))
        settle = [(take("Spell_IceCrack", i, 0.05 * i, 0.4, 1.15) * np.exp(-clock(0.4) / 0.12), 0.20 * rng.uniform(0.5, 1), 0.9 + 1.4 * rng.random()) for i in range(6)]
        ring = door.chord(2.4, ((1, 1240 + 35 * k), (0.5, 1865))) * np.exp(-clock(2.4) / 0.5)
        save("Spell_NovaBurst", k, fade(lay(s, (snap(0.06), 0.35, 0), (thump(120, 46, 0.04, 0.14, 0.7), 0.85, 0), (crack, 0.75, 0), (front, 0.85, 0.01), (ring, 0.07, 0.02), *run, *settle), 0.0008, 0.7), 0.96, 1.5)


if __name__ == "__main__":
    kit.SOURCE = Path(sys.argv[1])
    kit.rng = door.rng = rng
    for name, make in list(globals().items()):
        if name.startswith(("shadow_", "nova_")) and (len(sys.argv) < 3 or name in sys.argv[2:]):
            make()
