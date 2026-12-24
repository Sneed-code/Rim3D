#!/usr/bin/env python3
"""Cuts and layers the sounds of Fireball and Thunderbolt, and of every lightning strike near by (docs/design/abilities.md), from CC0
recordings of real thunder, fire and electric arcs (freesound.org, ids in RECORDINGS).

    python3 tools/make_spell_sounds.py <folder with <id>.wav, mono, 44100 Hz, 16 bit>

The finished files are in Git (game/Content/Rim3D/Sounds/cues/Spell_* and Lightning_*), so this only runs again to change them.
Needs numpy. The loops join up with themselves without a click."""
import sys
import wave
from pathlib import Path

import numpy as np

RATE = 44100
OUT = Path(__file__).resolve().parent.parent / "game" / "Content" / "Rim3D" / "Sounds" / "cues"
RECORDINGS = {
    840628: "thunder, a strike close by", 347853: "thunder, a strike close by", 434359: "thunder, a strike close by",
    574412: "thunder, a strike close by", 534023: "thunder", 567945: "thunder", 581125: "thunder far off", 778374: "thunder far off",
    449013: "a climbing arc between two rods", 522690: "electric arcs and sparks", 210878: "a high voltage arc",
    186932: "a burst of fire", 431174: "a ball of fire going off", 186374: "a bonfire being lit", 260554: "a rush of fire",
    737321: "a bang close by, out of doors", 784163: "a bang close by, out of doors", 187767: "a cannon", 475780: "a blast in a quarry, stones coming down",
    260555: "a rush of fire", 260584: "a rush of fire", 387924: "a large fire", 33943: "fire in the wind",
}
rng = np.random.default_rng(81224)
SOURCE = Path(".")


def clock(seconds):
    return np.arange(int(seconds * RATE)) / RATE


def full(sound):
    return sound / max(np.abs(sound).max(), 1e-9)


def cut(which, start, seconds, speed=1.0):
    """A stretch of a recording; `speed` above 1 is shorter and higher."""
    with wave.open(str(SOURCE / f"{which}.wav"), "rb") as f:
        whole = np.frombuffer(f.readframes(f.getnframes()), "<i2") / 32768.0
    at = start * RATE + np.arange(int(seconds * RATE)) * speed
    return np.interp(at, np.arange(len(whole)), whole, right=0.0)


def band(sound, low=0.0, high=1e9):
    f = np.fft.rfftfreq(len(sound), 1 / RATE)
    gain = 1 / (1 + (low / np.maximum(f, 1e-3)) ** 4) / (1 + (f / high) ** 4)
    return np.fft.irfft(np.fft.rfft(sound) * gain, len(sound))


def fade(sound, up, down):
    t = np.arange(len(sound)) / RATE
    return sound * np.minimum(1, t / max(up, 1e-4)) * np.minimum(1, (len(sound) / RATE - t) / down)


def lay(seconds, *layers):
    """Layers of (sound, loudness, when it starts)."""
    out = np.zeros(int(seconds * RATE))
    for sound, loud, at in layers:
        k = int(at * RATE)
        n = min(len(sound), len(out) - k)
        out[k:k + n] += loud * sound[:n]
    return out


def thump(start, end, bend, die, seconds=1.2):
    t = clock(seconds)
    return np.sin(2 * np.pi * np.cumsum(end + (start - end) * np.exp(-t / bend)) / RATE) * np.exp(-t / die) * np.minimum(1, t / 0.002)


def snap(seconds=0.12):
    """The shock front itself, right beside you: one hard push and pull of the air, torn at the edges."""
    t = clock(seconds)
    push = np.where(t < 0.004, 1 - t / 0.002, 0.0)
    tear = band(rng.normal(size=len(t)), 900, 14000)
    return full(push + 0.55 * full(tear) * np.exp(-t / 0.011))


def loop(sound, join=0.6):
    """Joins the end back on to the start."""
    n = int(join * RATE)
    t = np.linspace(0, np.pi / 2, n)
    out = sound[:-n].copy()
    out[:n] = out[:n] * np.sin(t) + sound[-n:] * np.cos(t)
    return out


def save(name, take, sound, peak, drive=1.15):
    folder = OUT / name
    folder.mkdir(parents=True, exist_ok=True)
    with wave.open(str(folder / f"{take}.wav"), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes((np.tanh(full(sound) * drive) / np.tanh(drive) * peak * 32767).astype("<i2").tobytes())


def crackle(seconds, start, speed=1.0):
    """Arcs jumping: the recorded sparks with the hum taken out."""
    arcs = full(band(cut(210878, start, seconds, speed), 900))
    sparks = full(band(cut(522690, 3 + start * 2, seconds, speed), 1500))
    return full(arcs + 0.8 * sparks)


def fire():
    # It catches with a soft thud and draws breath. The swelling itself is Spell_FireHold growing louder with the ball, so that
    # a ball let go early never goes on swelling in the ear.
    for take, start in ((1, 4.0), (2, 9.0)):
        s = 0.8
        t = clock(s)
        light = full(cut(186374, 1.31, 0.6, 1.15 if take == 1 else 1.0))
        roar = full(band(cut(387924, start, s, 1.5), 60)) * np.minimum(1, t / 0.25)
        wind = full(cut(33943, 4.5 + take, s, 1.25)) * np.minimum(1, t / 0.4)
        save("Spell_FireCharge", take, fade(lay(s, (light, 0.8, 0.0), (roar, 0.5, 0.0), (wind, 0.3, 0.0)), 0.005, 0.45), 0.75)
    save("Spell_FireFull", 1, fade(lay(0.9, (full(cut(260554, 0.1, 0.9, 1.2)), 0.8, 0.0), (thump(95, 48, 0.05, 0.12, 0.6), 0.5, 0.0)), 0.01, 0.4), 0.6)
    hold = full(cut(387924, 3.0, 6.6, 1.1)) + 0.45 * full(cut(33943, 4.2, 6.6, 0.95))
    save("Spell_FireHold", 1, loop(hold), 0.6)
    fly = full(cut(33943, 4.4, 4.6, 1.3)) + 0.5 * full(cut(387924, 11, 4.6, 1.4))
    save("Spell_FireFly", 1, loop(fly), 0.7)
    for take, which in enumerate((260555, 260554, 260584), 1):
        rush = full(cut(which, 0.12, 1.5, 1.12))
        save("Spell_FireThrow", take, fade(lay(1.4, (rush, 1.0, 0.0), (thump(120, 50, 0.04, 0.09, 0.5), 0.4, 0.02), (full(cut(33943, 4.0 + take, 0.7, 1.5)) * np.exp(-clock(0.7) / 0.2), 0.4, 0.0)), 0.004, 0.5), 0.85)
    # It goes off: the crack of the front and a thump under it that is felt more than heard, then the fire's own roar rolling out
    # over the ground, an echo, and at last what it threw up coming down.
    for take, (bang, start, other, late, speed) in enumerate(((737321, 0.0, 187767, 0.13, 0.86), (784163, 0.0, 737321, 0.0, 0.92), (187767, 6.35, 784163, 0.0, 0.88)), 1):
        s = 4.2
        t = clock(s)
        crack = full(cut(bang, start, s, speed)) * np.exp(-t / 0.9)
        body = full(band(cut(other, late, s, 0.62), 0, 420)) * np.exp(-t / 0.7)
        ball = full(cut(186932, 1.25, s, 0.86 * speed + 0.1)) * np.minimum(1, t / 0.10) * np.exp(-np.maximum(0, t - 0.6) / 0.8)
        spread = full(cut(387924, 4.0 * take, s, 0.85)) * np.exp(-t / 1.2) * np.minimum(1, t / 0.2)
        rolls = full(band(cut(475780, 0.4 + 0.5 * take, s), 0, 300)) * np.exp(-t / 1.0)
        stones = full(band(cut(475780, 9.0 + 1.5 * take, s), 700)) * np.interp(t, (0, 0.6, 1.2, 4.2), (0, 0, 1, 0.2))
        save("Spell_FireBurst", take, fade(lay(s, (crack, 1.25, 0.0), (body, 0.8, 0.0), (thump(74 * speed, 24, 0.09, 0.42, 1.6), 1.25, 0.004), (ball, 0.7, 0.03), (spread, 0.3, 0.05), (rolls, 0.3, 0.12), (stones, 0.10, 0.0)), 0.0005, 1.2), 0.97, 1.6)
    for take in (1, 2):
        save("Spell_Fizzle", take, fade(full(cut(260584, 0.3, 0.8, 1.5 + 0.2 * take)) * np.exp(-clock(0.8) / 0.25) + 0.3 * crackle(0.8, 0.5 * take) * np.exp(-clock(0.8) / 0.12), 0.004, 0.3), 0.5)


def bolt():
    # The first sparks jump, closer and closer together; the loops on the hand and over the spot take over and grow.
    s = 0.9
    t = clock(s)
    for take in (1, 2):
        climb = full(cut(449013, 0.6 + 0.9 * take, s, 1.2))
        gate = np.interp(t, np.linspace(0, s, 40), rng.random(40) < np.linspace(0.35, 0.95, 40))
        save("Spell_BoltCall", take, fade(crackle(s, 0.3 * take, 1.1) * gate + 0.4 * climb * t / s, 0.01, 0.3), 0.7)
    save("Spell_BoltHold", 1, loop(crackle(4.6, 0.3, 0.95) + 0.3 * full(cut(449013, 1.0, 4.6)), 0.5), 0.55)
    save("Spell_BoltAir", 1, loop(full(band(cut(522690, 8.0, 6.6), 1200)) + 0.35 * full(band(cut(210878, 0.3, 6.6, 0.75), 200, 2500)), 0.6), 0.45)

    # The strike: the shock front, the tearing crack, then the roll coming back off the land. Lined up on their first hard edge.
    for take, (which, edge, second, second_edge) in enumerate(((840628, 0.66, 567945, 1.88), (347853, 1.03, 840628, 0.66), (574412, 2.5, 347853, 1.03), (434359, 3.1, 574412, 2.5)), 1):
        s = 6.0
        t = clock(s)
        first = full(cut(which, edge, s))
        roll = full(band(cut(second, second_edge, s, 0.85), 0, 900)) * np.minimum(1, t / 0.25)
        # The three to four strokes down the same channel, 50 to 90 thousandths of a second apart.
        strokes = [(snap(), 0.7 * 0.6 ** k, k * rng.uniform(0.05, 0.09)) for k in range(1, 4)]
        save("Lightning_Strike", take, fade(lay(s, (snap(), 1.0, 0.0), *strokes, (first, 1.0, 0.001), (thump(75, 27, 0.06, 0.35), 0.85, 0.0), (roll, 0.4, 0.0)), 0.0002, 2.5), 0.98, 2.2)
    # Far off only the roll is left.
    for take, (which, start) in enumerate(((581125, 4.2), (534023, 0.8), (567945, 1.8)), 1):
        save("Lightning_Far", take, fade(band(full(cut(which, start, 8.5, 0.9)), 25, 420 if take > 1 else 900), 0.12, 3.5), 0.8)
    # What it leaves in the ground: arcs running out and the soil spitting.
    for take in (1, 2, 3):
        s = 1.6
        t = clock(s)
        save("Lightning_Ground", take, fade(crackle(s, 0.9 * take, 0.9) * np.exp(-t / 0.35) + 0.25 * full(band(cut(387924, 2.0 * take, s, 1.6), 1500)) * np.exp(-t / 0.6), 0.002, 0.6), 0.7)


if __name__ == "__main__":
    SOURCE = Path(sys.argv[1])
    fire()
    bolt()
