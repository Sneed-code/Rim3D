#!/usr/bin/env python3
"""Makes the sounds of the focus talent (docs/design/talents.md, "Focus") out of nothing: the world sinking away, your own heart, the
world coming back. Needs numpy. The same seed gives the same files, which are in Git: game/Content/Rim3D/Sounds/cues/Focus_*/."""
import numpy as np

import make_mind_sounds as mind
from make_mind_sounds import clock, fade, full, glide, noise, save, sweep


def heart(strong):
    """Two thuds through flesh and bone, the second lighter; nothing sharp in it."""
    seconds = 0.62
    t = clock(seconds)
    out = np.zeros(len(t))
    for at, loud, low in ((0.0, 1.0, 44.0), (0.21, 0.62, 52.0)):
        s = np.maximum(t - at, 0.0)
        on = (t >= at) * (1 - np.exp(-s / 0.006))
        out += loud * on * np.sin(2 * np.pi * np.cumsum(low + 34 * np.exp(-s / 0.022)) / mind.RATE) * np.exp(-s / 0.075)
        out += loud * 0.16 * on * noise(seconds, 60, 190) * np.exp(-s / 0.045)  # the blood after it
    return strong * out * fade(seconds, 0.002, 0.15)


def sink():
    seconds = 1.1
    t = clock(seconds)
    air = sweep(seconds, [3800, 1700, 700, 300, 160, 110]) * np.minimum(1, t / 0.03) * np.exp(-t / 0.34)
    fall = glide(seconds, 165, 38, 0.16) * np.minimum(1, t / 0.02) * np.exp(-t / 0.42)
    breath = noise(seconds, 700, 2600) * np.exp(-((t - 0.10) / 0.07) ** 2)
    beat = np.zeros(len(t))
    h = heart(1.0)
    k = int(0.36 * mind.RATE)
    beat[k:k + len(h)] = h[: len(beat) - k]
    return (0.55 * full(air) + 0.7 * fall + 0.14 * breath + 0.5 * full(beat)) * fade(seconds, 0.004, 0.25)


def back():
    seconds = 0.6
    t = clock(seconds)
    air = sweep(seconds, [150, 320, 900, 2400, 4200]) * (t / 0.34) ** 1.6 * np.where(t < 0.34, 1.0, np.exp(-(t - 0.34) / 0.05))
    rise = np.sin(2 * np.pi * np.cumsum(np.interp(t, [0, 0.34, seconds], [40, 130, 150])) / mind.RATE) * np.minimum(1, t / 0.1) * np.where(t < 0.34, 1.0, np.exp(-(t - 0.34) / 0.05))
    return (0.6 * full(air) + 0.45 * rise) * fade(seconds, 0.02, 0.12)


if __name__ == "__main__":
    mind.rng = np.random.default_rng(26122)
    save("Focus_In", 1, sink(), 0.80)
    for take, strong in ((1, 1.0), (2, 0.94), (3, 0.9)):
        save("Focus_Beat", take, heart(strong), 0.75)
    save("Focus_Out", 1, back(), 0.60)
