#!/usr/bin/env python3
"""Layers the sounds of twisters and cyclones (docs/design/cyclone.md) from CC0 recordings of real storms (freesound.org, ids in RECORDINGS).

    python3 tools/make_cyclone_sounds.py <folder with <id>.wav, mono, 44100 Hz, 16 bit>

The finished files are in Git (game/Content/Rim3D/Sounds/cues/Cyclone_* and Spell_Twister*), so this only runs again to change them.
The cutting and layering is tools/make_spell_sounds.py's."""
import sys
from pathlib import Path

import numpy as np

import make_spell_sounds as spell

RECORDINGS = {
    673222: "inside an attic in a hurricane", 541461: "a hurricane in a town", 136433: "high wind", 591664: "strong wind through a warehouse",
    675701: "a blizzard", 875997: "a storm whistling", 540091: "a rocket's blast",
}


def swell(seconds, periods, deep):
    """Slow rises and falls that come round at the end of the loop."""
    t = spell.clock(seconds)
    return 1 - deep * sum(0.5 + 0.5 * np.sin(2 * np.pi * n * t / seconds + n * n) for n in periods) / len(periods)


def main():
    spell.SOURCE = Path(sys.argv[1])
    cut, band, full, fade, lay, loop, save, clock = spell.cut, spell.band, spell.full, spell.fade, spell.lay, spell.loop, spell.save, spell.clock
    # The roar: people say a goods train. Slowed wind for the weight, a throb as the wall goes round, wind over it.
    s = 12.6
    t = clock(s)
    low = full(band(cut(541461, 2.0, s, 0.45), 28, 260))
    train = full(band(cut(136433, 6.0, s, 0.62), 50, 700)) * (0.72 + 0.28 * np.sin(2 * np.pi * 1.6 * t))
    air = full(band(cut(675701, 3.0, s, 0.9), 350, 5000))
    save("Cyclone_Roar", 1, loop(lay(s, (low, 1.0, 0.0), (train, 0.9, 0.0), (air, 0.28, 0.0)) * swell(s, (3, 5), 0.25)), 0.85, 1.6)
    # Round the ears of whoever stands in it: gusts and a whistle that climbs with them.
    for take, (at, whistle) in enumerate(((4.0, 5.0), (22.0, 16.0)), 1):
        s = 10.6
        gusts = full(band(cut(673222, at, s), 90, 6500))
        howl = full(band(cut(875997, whistle, s, 0.95), 250, 3500))
        house = full(band(cut(591664, 1.0 + take, s), 120, 2500))
        save("Cyclone_Howl", take, loop(lay(s, (gusts, 0.9, 0.0), (howl, 0.6, 0.0), (house, 0.35, 0.0)) * swell(s, (2, 5), 0.35)), 0.75)
    # It comes down: the air is pulled up, a hard thud, the roar takes over (and Cyclone_Roar goes on from there).
    for take in (1, 2):
        s = 3.2
        t = clock(s)
        up = full(band(cut(136433, 10.0 + 9 * take, s, 1.3), 150, 4000)) * np.interp(t, (0, 0.55, 0.8, s), (0.05, 1.0, 0.45, 0.2))
        body = full(band(cut(540091, 0.05, s, 0.55), 25, 900)) * np.interp(t, (0, 0.5, 0.62, 1.6, s), (0, 0, 1, 0.4, 0))
        rush = full(band(cut(541461, 6.0 * take, s, 0.5), 30, 500)) * np.interp(t, (0, 0.6, 1.2, s), (0, 0.3, 1, 0.5))
        save("Cyclone_TouchDown", take, fade(lay(s, (up, 0.7, 0.0), (body, 0.9, 0.0), (spell.thump(62, 22, 0.10, 0.4, 1.6), 0.9, 0.55), (rush, 0.8, 0.0)), 0.02, 1.2), 0.95, 1.5)
    # In the hands of whoever calls it: a small wind that winds itself up.
    for take in (1, 2):
        s = 1.1
        t = clock(s)
        save("Spell_TwisterCall", take, fade(full(band(cut(875997, 3.0 + 4 * take, s, 1.25), 200, 5000)) * (0.2 + 0.8 * t / s), 0.05, 0.3), 0.6)
    s = 5.6
    t = clock(s)
    whirl = full(band(cut(675701, 9.0, s, 1.35), 250, 6000)) * (0.65 + 0.35 * np.sin(2 * np.pi * 20 / (s - 0.6) * t))
    save("Spell_TwisterHold", 1, loop(whirl), 0.55)


if __name__ == "__main__":
    main()
