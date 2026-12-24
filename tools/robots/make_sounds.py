#!/usr/bin/env python3
"""The robots' and drones' sounds: real CC0 recordings from Freesound, layered with a little synthesis. 48 kHz mono.

    python3 tools/robots/make_sounds.py <recordings folder> <out folder>

Missing recordings are downloaded (free previews); needs numpy and ffmpeg. Writes <out>/<Cue>/claude_<n>.wav for every
cue in data/defs/SoundCues/Robots.json. Loops are cut so the end runs into the start.
"""
import json
import subprocess
import sys
import urllib.request
import wave
from pathlib import Path

import numpy as np

SR = 48000
ROOT = Path(__file__).resolve().parents[2]
# What each recording is: Freesound id -> uploader's id. All CC0 (public domain).
SOURCES = {
    849062: 1770836,   # tank tracks moving
    121531: 57789,     # tracked vehicle
    251661: 3719168,   # tyres on gravel
    846905: 5343877,   # electric motor running
    854466: 71257,     # racing drone in flight
    683300: 5287430,   # camera drone taking off
    854351: 71257,     # drone hitting a wall and falling
    457013: 7482766,   # aircraft propeller
    624420: 992150,    # deep slow propeller
    613162: 13589881,  # industrial fan
    721812: 12024110,  # electrical hum
    453445: 612689,    # transformer in a large room
    875419: 9839964,   # robot servo arm
    740245: 16085440,  # small servo
    640146: 10689518,  # small motor running down
    410364: 1196020, 337874: 4067257, 406562: 5923045, 351371: 4603244, 30932: 15696,  # metal hits, bullet pings
    703247: 13504080, 703248: 13504080, 530209: 6027544, 386798: 7236624, 178202: 985466,  # metal falling, debris
    471190: 9938764, 471192: 9938764,  # small metal parts dropping
    463857: 9673575,   # sheet metal tearing
    398274: 2351866, 556717: 5620304, 512471: 7372230,  # electric sparks
    348251: 4067257,   # power down
}


class Kit:
    def __init__(self, folder):
        self.folder = Path(folder)
        self.kept = {}

    def rec(self, n):
        """A recording as mono floats, peak 1, silence cut from its start."""
        if n not in self.kept:
            p = self.folder / f"{n}_{SOURCES[n]}.mp3"
            if not p.exists():
                self.folder.mkdir(parents=True, exist_ok=True)
                url = f"https://cdn.freesound.org/previews/{n // 1000}/{n}_{SOURCES[n]}-hq.mp3"
                with urllib.request.urlopen(url, timeout=60) as r:
                    p.write_bytes(r.read())
            raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(p), "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"],
                                 capture_output=True, check=True).stdout
            x = np.frombuffer(raw, np.float32).astype(float)
            x = band(x, 25, 0)
            x = x / np.abs(x).max()
            self.kept[n] = x[max(0, int(np.argmax(np.abs(x) > 0.05)) - 96):]
        return self.kept[n]

    def strike(self, n):
        """A recording from its loudest blow on."""
        x = self.rec(n)
        return x[max(0, int(np.argmax(np.abs(x))) - 48):]


def band(x, lo=0, hi=0):
    f = np.fft.rfftfreq(len(x), 1 / SR) + 1e-9
    h = np.ones(len(f))
    if lo:
        h /= np.sqrt(1 + (lo / f) ** 6)
    if hi:
        h /= np.sqrt(1 + (f / hi) ** 6)
    return np.fft.irfft(np.fft.rfft(x) * h, len(x))


def speed(x, k):
    """Played k times as fast (pitch and length together). k may be a curve: one value per output sample."""
    if np.isscalar(k):
        at = np.arange(int((len(x) - 2) / k)) * k
    else:
        at = np.cumsum(k)
        at = at[at < len(x) - 2]
    return np.interp(at, np.arange(len(x)), x)


def rms(x):
    return np.sqrt(np.mean(x * x)) + 1e-9


def level(x):
    return x / rms(x)


def loop(x, seconds, start=0.0, blend=0.5):
    """`seconds` of a steady recording whose end crossfades into its start."""
    n, b, i = int(seconds * SR), int(blend * SR), int(start * SR)
    x = x[i:i + n + b]
    if len(x) < n + b:   # too short: fold it over itself first
        parts, step = np.zeros(n + 2 * b + len(x)), len(x) - b
        w = np.sin(np.linspace(0, np.pi / 2, b))
        y = x.copy()
        y[:b] *= w
        y[-b:] *= w[::-1]
        for at in range(0, n + 2 * b, step):
            m = min(len(y), len(parts) - at)
            parts[at:at + m] += y[:m]
        x = parts[b:b + n + b]
    out = x[:n].copy()
    w = np.sin(np.linspace(0, np.pi / 2, b))
    out[:b] = x[:b] * w + x[n:n + b] * w[::-1]
    return out


def tones(n, parts, wob=0.0, wobHz=3):
    """Steady tones that repeat after n samples: every frequency is moved to a whole number of turns."""
    t = np.arange(n) / n
    s = np.zeros(n)
    for hz, a in parts:
        turns = round(hz * n / SR)
        s += a * np.sin(2 * np.pi * turns * t + wob * np.sin(2 * np.pi * round(wobHz * n / SR) * t) + turns)
    return s


def hiss(n, lo, hi, rng):
    """Noise that repeats after n samples."""
    f = np.fft.rfftfreq(n, 1 / SR) + 1e-9
    a = 1 / np.sqrt(1 + (lo / f) ** 4) / np.sqrt(1 + (f / hi) ** 4)
    return level(np.fft.irfft(a * np.exp(2j * np.pi * rng.random(len(f))), n))


def put(out, x, at, gain=1.0):
    i = int(at * SR)
    m = min(len(x), len(out) - i)
    if m > 0:
        out[i:i + m] += x[:m] * gain


def fall(n, seconds):
    return np.exp(-np.arange(n) / SR * 6.9 / seconds)


def fade(x, a=0.002, b=0.05):
    x = x.copy()
    i, j = int(a * SR) + 1, min(len(x), int(b * SR) + 1)
    x[:i] *= np.linspace(0, 1, i)
    x[-j:] *= np.linspace(1, 0, j) ** 2
    return x


def boom(seconds, hz, rng, crack=0.6):
    """A small explosion: a hard front, a low push that sinks in pitch, a torn-air body."""
    n = int(seconds * SR)
    t = np.arange(n) / SR
    push = np.sin(2 * np.pi * np.cumsum(hz * (0.45 + 1.5 * np.exp(-t * 16))) / SR) * fall(n, seconds * 0.55)
    body = band(rng.normal(size=n), 60, 900) * fall(n, seconds * 0.7)
    front = band(rng.normal(size=n), 700, 9000) * fall(n, 0.09)
    return push + 1.1 * body / np.abs(body).max() + crack * front / np.abs(front).max()


def bed(k, n, rng):
    """Loops, whole or as raw material for a machine going down."""
    s = n / SR
    if k == "TrackLoop":
        x = 1.0 * level(loop(band(k_.rec(849062), 90, 7000), s)) + 0.45 * level(loop(band(k_.rec(121531), 700, 9000), s, 1.0))
        slap = np.zeros(n)   # links dropping on the drive wheel, about eleven a second
        for i in range(round(11 * s)):
            hit = band(rng.normal(size=1400), 500, 4200) * fall(1400, 0.02)
            j = int((i + rng.uniform(-.07, .07)) / 11 * SR) % n
            m = min(1400, n - j)
            slap[j:j + m] += hit[:m] * rng.uniform(.5, 1)
        return x + 0.5 * level(slap) + 0.5 * level(loop(speed(k_.rec(846905), 1.6), s, 2, 1))
    if k == "WheelLoop":
        return level(loop(band(k_.rec(251661), 70, 6500), s, 2, 1)) + 0.55 * level(loop(speed(k_.rec(846905), 2.3), s, 1, 1)) \
            + 0.12 * level(tones(n, [(412, 1), (824, .5), (1236, .3)], 2.0, 1))
    if k == "RotorSmall":
        return level(loop(k_.rec(854466), s, 3, 1.0)) + 0.35 * level(loop(band(k_.rec(683300), 180, 9000), s, 4, 1.0))
    if k == "RotorHeavy":
        # Four big fans: a racing drone slowed to under half, real propellers for the weight, air for the wash.
        return level(loop(speed(k_.rec(854466), 0.42), s, 3, 1.5)) + 0.55 * level(loop(band(k_.rec(457013), 55, 1500), s, 4, 1.5)) \
            + 0.35 * level(loop(band(k_.rec(624420), 45, 400), s, 5, 1.5)) + 0.4 * level(loop(band(k_.rec(613162), 400, 9000), s, 3, 1.5))
    # LiftHum: no blades, so mains-like hum, two rings beating against each other, a little ionised air.
    beat = tones(n, [(104, 1), (105, .9), (208, .5), (210, .45), (312, .28), (416, .2), (520, .1)], 0.4, 1)
    whine = tones(n, [(1480, 1), (1483, .8), (2960, .25)], 1.5, 1)
    air = hiss(n, 1800, 9000, rng) * (0.75 + 0.25 * tones(n, [(3, 1)]))
    return level(beat) + 0.35 * level(loop(band(k_.rec(453445), 90, 3000), s, 3, 1)) + 0.07 * level(whine) + 0.09 * air \
        + 0.12 * level(loop(k_.rec(721812), s, 2, 1))


def servo(i, rng):
    a = speed(k_.rec(875419), (0.86, 1.0, 1.12)[i])
    n = int(0.55 * SR)
    out = np.zeros(n)
    put(out, fade(a[:n], 0.01, 0.12), 0, 1)
    put(out, fade(band(k_.rec(740245), 0, 5000)[:int(.35 * SR)], 0.02, 0.1), 0.05, 0.25)
    return fade(out, 0.005, 0.08)


def alert(i, rng):
    """Not a siren: a relay click, two short dry tones, the lens motor."""
    n = int(0.42 * SR)
    out = np.zeros(n)
    click = band(rng.normal(size=700), 1200, 7000) * fall(700, 0.008)
    put(out, click / np.abs(click).max(), 0, .5)
    for at, hz in ((0.03, 1180 - 90 * i), (0.13 + .02 * i, 1580 - 90 * i)):
        t = np.arange(int(0.07 * SR)) / SR
        beep = np.tanh(1.6 * np.sin(2 * np.pi * hz * t)) * .7 + .15 * np.sin(2 * np.pi * hz * 3.01 * t)
        put(out, fade(beep, 0.003, 0.02), at, .55)
    put(out, fade(speed(k_.rec(875419), 1.5), 0.01, 0.1), 0.16, .3)
    return band(out, 200, 6500)


def hit(i, rng):
    """A bullet on armour: the crack of the strike, the plate's ring, now and then a piece whining away."""
    a, b = ((410364, 351371), (337874, 351371), (406562, 410364), (410364, 30932), (337874, 410364))[i]
    n = int((0.45 if b != 30932 else 0.9) * SR)
    out = np.zeros(n)
    k = (1.0, 1.25, 1.1, .85, .9)[i]
    put(out, speed(k_.strike(a), k), 0, .9)
    put(out, speed(k_.strike(b), 1 / k), 0.002, .45)
    snap = band(rng.normal(size=2400), 900, 11000) * fall(2400, 0.018)
    put(out, snap / np.abs(snap).max(), 0, .8)
    t = np.arange(n) / SR
    f0 = 480 * k
    ring = sum(a * np.sin(2 * np.pi * f0 * m * t) * np.exp(-t * d) for m, a, d in ((1, .5, 26), (2.76, .4, 34), (5.4, .25, 50)))
    return fade(np.tanh(1.5 * (out + .5 * ring)), 0.0005, 0.12)


def spark(i, rng):
    n = int((0.35, 0.55, 0.8, 0.45)[i] * SR)
    out = np.zeros(n)
    src = (512471, 398274, 398274, 556717)[i]
    x = k_.rec(src)
    at = (0, 0.4, 1.7, 0)[i]
    put(out, x[int(at * SR):], 0, .8)
    gate = np.zeros(n)   # broken into short arcs
    j = 0
    while j < n:
        m = int(rng.uniform(.012, .07) * SR)
        gate[j:j + m] = rng.uniform(.5, 1)
        j += m + int(rng.uniform(.008, .06) * SR)
    gate = np.convolve(gate, np.ones(60) / 60, "same")
    t = np.arange(n) / SR
    buzz = np.tanh(4 * np.sin(2 * np.pi * 100 * t)) * band(rng.normal(size=n), 900, 9000)
    out = (out + .35 * buzz / np.abs(buzz).max()) * (.12 + gate)
    return fade(out, 0.0005, 0.1)


def partOff(i, rng):
    n = int(1.7 * SR)
    out = np.zeros(n)
    tear = k_.rec(463857)
    loud = int(np.argmax(np.convolve(np.abs(tear), np.ones(4800), "same")))
    put(out, fade(tear[max(0, loud - 3000):][:int(.35 * SR)], 0.001, 0.15), 0, .8)
    put(out, hit(i % 3, rng), 0, .9)
    put(out, k_.rec((703247, 703248, 530209)[i]), (.38, .42, .34)[i], (.8, .9, .35)[i])
    put(out, k_.rec((471192, 471190, 471192)[i]), (.75, .9, .8)[i], .35)
    return fade(out, 0.0005, 0.3)


def fail(big, i, rng):
    """The motors going: a bang, then the machine's own rotors sagging and surging, one blade out of true."""
    sec = (3.2, 3.6)[i] if big else (1.7, 2.0, 1.5)[i]
    n = int(sec * SR)
    t = np.arange(n) / SR
    raw = bed("RotorHeavy" if big else "RotorSmall", int(sec * 1.8 * SR), rng)
    sag = 1.12 - (.62 if big else .55) * (t / sec) ** 1.4
    sag = sag + (.05 if big else .09) * np.sin(2 * np.pi * (2.6 if big else 5.5) * t + i) * np.minimum(1, t * 3)
    x = speed(raw, sag)[:n]
    x = level(np.pad(x, (0, n - len(x))))
    beat = 1 + .55 * np.sign(np.sin(2 * np.pi * np.cumsum(sag * (13 if big else 26)) / SR)) * np.minimum(1, t * 2)
    x = x * np.convolve(beat, np.ones(200) / 200, "same") * np.clip(1.15 - .75 * t / sec, 0, 1)
    grind = band(rng.normal(size=n), 1300, 6000) * (np.sin(2 * np.pi * np.cumsum(sag * (13 if big else 26)) / SR) > .55)
    x = .2 * x + .05 * level(grind) * np.minimum(1, t * 2)
    put(x, boom(1.1 if big else .5, 62 if big else 120, rng, .9), 0, 1.0 if big else .75)
    put(x, spark(i, rng), .3, .4)
    put(x, spark(2, rng), .9, .3)
    return fade(np.tanh(1.2 * x), 0.0005, 0.35)


def crash(big, i, rng):
    n = int((4.2 if big else 2.2) * SR)
    out = np.zeros(n)
    if big:
        put(out, boom(3.2, 44, rng, .7), 0, 1.0)
        put(out, boom(1.6, 66, rng, .5), (.32, .45)[i], .55)      # the battery going up after the first blow
        put(out, speed(k_.rec(386798), .8), 0.02, .7)
        put(out, speed(k_.rec(703247), .62), 0.05, .9)
        put(out, speed(k_.rec(463857)[int(1.0 * SR):], .7), .3, .4)
        put(out, k_.rec(178202), .9 + .2 * i, .3)
        put(out, speed(k_.rec(703248), .8), 1.3 + .25 * i, .35)
    else:
        put(out, boom(.9, 85, rng, .8), 0, .75)
        fallen = k_.rec(854351)
        peak = int(np.argmax(np.abs(fallen)))
        put(out, fallen[max(0, peak - 200):], 0, .6)
        put(out, k_.rec((703248, 530209, 703247)[i]), .03, (.8, .4, .7)[i])
        put(out, k_.rec((471190, 471192, 471190)[i]), .55 + .12 * i, .35)
        put(out, spark(i, rng), .7, .25)
    return fade(np.tanh(1.3 * out), 0.0003, .6)


def save(folder, cue, i, x, looped):
    x = x - x.mean()
    if looped:       # steady sounds: even loudness, never near full scale
        x = np.tanh(level(x) * .17 / .8) * .8
    else:
        # Every take of a cue about as loud as the next: the loudest 80 ms is driven to one level, peaks rounded off.
        k = int(.08 * SR)
        top = np.sqrt(np.convolve(x * x, np.ones(k) / k, "same").max()) + 1e-9
        x = np.tanh(x / top * .34)
        x = x / np.abs(x).max() * .8
    d = folder / cue
    d.mkdir(parents=True, exist_ok=True)
    with wave.open(str(d / f"claude_{i + 1}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767).astype("<i2").tobytes())


def main():
    global k_
    k_ = Kit(sys.argv[1])
    out = Path(sys.argv[2])
    makers = {
        "Servo": (3, servo), "Alert": (2, alert), "Hit": (5, hit), "Spark": (4, spark), "PartOff": (3, partOff),
        "FailSmall": (3, lambda i, r: fail(False, i, r)), "FailHeavy": (2, lambda i, r: fail(True, i, r)),
        "CrashSmall": (3, lambda i, r: crash(False, i, r)), "CrashHeavy": (2, lambda i, r: crash(True, i, r)),
    }
    for c in json.loads((ROOT / "data/defs/SoundCues/Robots.json").read_text(encoding="utf-8")):
        name = c["defName"][6:]
        if c["loop"]:
            rng = np.random.default_rng(len(name))
            save(out, c["defName"], 0, bed(name, int((4 if "Loop" in name else 6) * SR), rng), True)
            continue
        takes, make = makers[name]
        for i in range(takes):
            save(out, c["defName"], i, make(i, np.random.default_rng(100 * len(name) + i)), False)
    print("ROBOTSOUNDS done")


if __name__ == "__main__":
    main()
