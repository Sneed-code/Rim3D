#!/usr/bin/env python3
"""Layers the sounds of the volcano and of lava (docs/design/volcano.md) from CC0 recordings (freesound.org, ids in RECORDINGS), most of
them of real volcanoes.

    python3 tools/make_volcano_sounds.py <folder with <id>.wav, mono, 44100 Hz, 16 bit>

The finished files are in Git (game/Content/Rim3D/Sounds/cues/Volcano_* and Lava_*), so this only runs again to change them.
The cutting and layering is tools/make_spell_sounds.py's."""
import sys
from pathlib import Path

import numpy as np

import make_spell_sounds as spell

RECORDINGS = {
    176589: "Mount Yasur, Vanuatu, a small eruption", 710561: "Mount Yasur, bursts from the crater's rim", 217657: "the earth rumbling",
    222521: "soil and stone cracking", 675740: "a volcano's explosion with debris", 879283: "a distant explosion", 524312: "a rock breaking",
    456806: "hot mud bubbling", 883450: "a slow thick flow", 870180: "water poured on embers", 160691: "a kettle coming to the boil",
}


def swell(seconds, periods, deep):
    """Slow rises and falls that come round at the end of the loop."""
    t = spell.clock(seconds)
    return 1 - deep * sum(0.5 + 0.5 * np.sin(2 * np.pi * n * t / seconds + n * n) for n in periods) / len(periods)


def main():
    spell.SOURCE = Path(sys.argv[1])
    cut, band, full, fade, lay, loop, save, clock, thump = spell.cut, spell.band, spell.full, spell.fade, spell.lay, spell.loop, spell.save, spell.clock, spell.thump
    # Felt more than heard: the ground, long before anything is to be seen.
    s = 13.6
    ground = full(band(cut(217657, 2.0, s, 0.8), 22, 150))
    deep = full(band(cut(176589, 60.0, s, 0.5), 25, 220))
    save("Volcano_Rumble", 1, loop(lay(s, (ground, 1.0, 0.0), (deep, 0.6, 0.0)) * swell(s, (2, 3, 5), 0.45), 1.6), 0.8, 1.4)
    # The crater at work: a jet of gas and melt, with bursts in it.
    for take, at in enumerate((31.0, 68.0), 1):
        s = 14.6
        jet = full(band(cut(176589, at, s, 0.85), 45, 6000))
        weight = full(band(cut(176589, at + 14, s, 0.45), 28, 260))
        bursts = full(band(cut(710561, 10.0, s, 0.9 + 0.1 * take), 40, 2500))
        save("Volcano_Roar", take, loop(lay(s, (jet, 0.8, 0.0), (weight, 0.9, 0.0), (bursts, 0.45, 0.0)) * swell(s, (3, 4, 7), 0.35), 1.6), 0.85, 1.6)
    # It blows: a hit in the chest, the mountain's own burst, stones coming down for a long while.
    for take in (1, 2):
        s = 8.5
        t = clock(s)
        burst = full(band(cut(710561, 11.8 + 2.4 * (take - 1), s, 0.72), 25, 5000)) * np.interp(t, (0, 0.05, 2.5, s), (0, 1, 0.6, 0.0))
        body = full(band(cut(879283, 0.0, s, 0.62), 20, 900))
        stones = full(band(cut(675740, 1.0 + 7 * (take - 1), s, 0.9), 90, 6000)) * np.interp(t, (0, 0.6, 1.8, s), (0, 0.1, 1, 0.1))
        save("Volcano_Blast", take, fade(lay(s, (thump(58, 20, 0.14, 0.7, 2.4), 1.0, 0.02), (body, 1.0, 0.0), (burst, 0.85, 0.0), (stones, 0.35, 0.0)), 0.001, 3.0), 0.97, 1.9)
    # A glowing rock as big as a chair comes down.
    for take, at in enumerate((0.0, 3.0, 8.0), 1):
        s = 2.4
        hit = full(band(cut(524312, 0.0, s, 0.62 + 0.08 * take), 50, 7000))
        soil = full(band(cut(222521, at, s, 0.9), 60, 5000)) * np.exp(-clock(s) / 0.5)
        sizzle = full(band(cut(870180, 0.3 + take, s), 1500, 12000)) * np.interp(clock(s), (0, 0.15, 0.5, s), (0, 0.2, 0.6, 0.0))
        save("Volcano_Bomb", take, fade(lay(s, (thump(78, 30, 0.05, 0.22), 1.0, 0.0), (hit, 0.8, 0.0), (soil, 0.5, 0.0), (sizzle, 0.14, 0.0)), 0.001, 0.9), 0.9, 1.5)
    # The ground splits open.
    for take in (1, 2):
        s = 5.0
        t = clock(s)
        tear = full(band(cut(222521, 0.5 * take, s, 0.72 + 0.1 * take), 40, 8000))
        under = full(band(cut(217657, 8.0 * take, s, 0.8), 22, 180)) * np.interp(t, (0, 0.8, 3, s), (0.2, 1, 0.8, 0))
        gas = full(band(cut(176589, 33.0 + 9 * take, s), 300, 7000)) * np.interp(t, (0, 1.4, 2.6, s), (0, 0.1, 1, 0.3))
        save("Volcano_Crack", take, fade(lay(s, (tear, 1.0, 0.0), (under, 0.9, 0.0), (gas, 0.4, 0.0)), 0.005, 1.4), 0.92, 1.5)
    # Beside a flow: it crawls, blisters and tinkles like glass where the crust breaks.
    for take in (1, 2):
        s = 11.6
        crawl = full(band(cut(883450, 1.0 + 5 * take, s, 0.8), 40, 1800))
        gulps = full(band(cut(456806, 0.0, s, 0.6 + 0.2 * take), 60, 2500))
        glass = full(band(cut(222521, 0.0, s, 1.7), 2500, 12000))
        gas = full(band(cut(176589, 45.0 + 12 * take, s, 1.2), 500, 6000))
        save("Lava_Flow", take, loop(lay(s, (crawl, 0.8, 0.0), (gulps, 0.55, 0.0), (glass, 0.10, 0.0), (gas, 0.16, 0.0)) * swell(s, (2, 5), 0.25), 1.0), 0.7)
    # It meets water.
    for take in (1, 2):
        s = 4.6
        t = clock(s)
        hiss = full(band(cut(870180, 0.0 + 1.5 * (take - 1), s, 0.8), 700, 14000)) * np.interp(t, (0, 0.05, 1.5, s), (0, 1, 0.7, 0))
        boil = full(band(cut(160691, 2.0 + 20 * take, s, 0.8), 80, 5000)) * np.interp(t, (0, 0.5, 3, s), (0.2, 1, 0.8, 0))
        save("Lava_Steam", take, fade(lay(s, (hiss, 1.0, 0.0), (boil, 0.55, 0.0)), 0.01, 1.6), 0.7)


if __name__ == "__main__":
    main()
