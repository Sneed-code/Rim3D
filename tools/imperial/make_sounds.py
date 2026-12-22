#!/usr/bin/env python3
"""The imperial ship's sounds, layered from CC0 recordings (freesound.org) and synthesis, 48 kHz mono.

    python3 tools/imperial/make_sounds.py <folder with the previews> [out folder]

SOURCES lists the recordings; --fetch downloads their previews into the folder first. All are CC0 on freesound.org.
"""
import os
import subprocess
import sys
import urllib.request
import wave

import numpy as np

SR = 48000
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SOURCES = {"howitzer": "486/486030_2524442", "boom": "853/853281_9129912", "artillery": "441/441373_6142149", "howshot": "161/161343_71257",
           "autocannon": "854/854186_71257", "motor": "325/325808_5606411", "thunder": "744/744722_10934718", "energy": "369/369516_2247456", "diesel": "850/850572_18454513"}


def load(folder, key, a=0.0, b=None, speed=1.0):
    f = os.path.join(folder, SOURCES[key].split("/")[1] + "-hq.mp3")
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", f, "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"], capture_output=True, check=True).stdout
    x = np.frombuffer(raw, np.float32).astype(float)
    x = x[int(a * SR):None if b is None else int(b * SR)]
    if speed != 1:
        x = np.interp(np.arange(0, len(x) - 1, speed), np.arange(len(x)), x)
    k = min(240, len(x) // 4)
    x[-k:] *= np.linspace(1, 0, k)
    return x / (np.abs(x).max() + 1e-9)


def filt(x, lo=0, hi=0, n=2):
    N = 2 ** int(np.ceil(np.log2(len(x) + SR // 4)))
    f = np.fft.rfftfreq(N, 1 / SR) + 1e-9
    H = np.ones(len(f))
    if lo:
        H *= 1 / np.sqrt(1 + (lo / f) ** (2 * n))
    if hi:
        H *= 1 / np.sqrt(1 + (f / hi) ** (2 * n))
    return np.fft.irfft(np.fft.rfft(x, N) * H, N)[:len(x)]


def noise(n, lo, hi, rng, tilt=0.0):
    """Seamless band noise."""
    f = np.fft.rfftfreq(n, 1 / SR)
    a = np.where((f > lo) & (f < hi), np.maximum(f, 1) ** tilt, 0)
    x = np.fft.irfft(a * np.exp(2j * np.pi * rng.random(len(f))), n)
    return x / np.abs(x).max()


def mix(sec, *parts):
    """parts: (signal, start second, gain)."""
    out = np.zeros(int(sec * SR))
    for x, at, g in parts:
        i = int(at * SR)
        m = min(len(x), len(out) - i)
        out[i:i + m] += x[:m] * g
    return out


def sub(sec, f0, f1, decay):
    t = np.arange(int(sec * SR)) / SR
    f = f1 + (f0 - f1) * np.exp(-t * 14)
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t * decay) * np.minimum(1, t / .002)


def clang(sec, f, rng, d=7.0):
    """Struck heavy steel: uneven partials that die at their own pace."""
    t = np.arange(int(sec * SR)) / SR
    s = sum(a * np.exp(-t * d * k ** .7) * np.sin(2 * np.pi * f * k * t + rng.random() * 6) for k, a in ((1, 1), (1.47, .7), (2.09, .8), (2.56, .5), (3.9, .4), (5.3, .3), (7.1, .2)))
    return (s + noise(len(t), 200, 6000, rng) * np.exp(-t * 70) * 1.8) / 3


def tail(x, rng, sec, lo, hi, wet):
    """Open air: a long soft roll after the shot."""
    m = int(sec * SR)
    ir = noise(m, lo, hi, rng, -.5) * np.exp(-np.arange(m) / SR * 4.6 / sec)
    n = len(x) + m
    w = np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(ir, n), n)
    out = np.concatenate([x, np.zeros(m)])
    return out + w * wet * np.abs(x).max() / (np.abs(w).max() + 1e-9)


def loop(x, fade=.35):
    """Crossfades the end into the start so it repeats without a seam."""
    k = int(fade * SR)
    a = np.sqrt(np.linspace(0, 1, k))
    y = x[:-k].copy()
    y[:k] = y[:k] * a + x[-k:] * a[::-1]
    return y


def save(out, cue, k, x, peak=.94, drive=1.4, fade=True):
    d = os.path.join(out, cue)
    os.makedirs(d, exist_ok=True)
    x = np.tanh(x / np.abs(x).max() * drive)
    if fade:
        m = min(len(x) // 4, SR // 5)
        x[-m:] *= np.linspace(1, 0, m) ** 1.5
    x = x / np.abs(x).max() * peak
    with wave.open(os.path.join(d, f"claude_{k}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767).astype("<i2").tobytes())
    e = np.sqrt((x ** 2).mean())
    print(f"{cue} {k}: {len(x) / SR:.2f} s, rms {20 * np.log10(e):.1f} dB")


def main():
    args = [a for a in sys.argv[1:] if a != "--fetch"]
    src = args[0]
    out = args[1] if len(args) > 1 else os.path.join(ROOT, "game/Content/Rim3D/Sounds/cues")
    if "--fetch" in sys.argv:
        os.makedirs(src, exist_ok=True)
        for v in SOURCES.values():
            f = os.path.join(src, v.split("/")[1] + "-hq.mp3")
            if not os.path.exists(f):
                r = urllib.request.Request(f"https://cdn.freesound.org/previews/{v}-hq.mp3", headers={"User-Agent": "asset-fetch"})
                with open(f, "wb") as h:
                    h.write(urllib.request.urlopen(r, timeout=60).read())
    rng = np.random.default_rng(182)
    # main guns: crack, body, a floor-shaking drop, then the shot rolling away over the city and the breech slamming
    for k, sp in enumerate((.80, .74, .86), 1):
        x = mix(1.6, (load(src, "howshot", 0, None, sp), 0, .8), (load(src, "artillery", 0, None, sp * .8), .0, 1.0), (load(src, "boom", 0, 1.6, sp * .8), .02, .8),
                (sub(1.4, 95 * sp, 27, 3.2), 0, 1.15), (filt(noise(int(.12 * SR), 900, 9000, rng) * np.exp(-np.arange(int(.12 * SR)) / SR * 45), 900), 0, .55))
        x = tail(x, rng, 3.4, 40, 700, .5)
        x = x + mix(len(x) / SR, (load(src, "thunder", 6.1, 8.7, .8), .35, .30), (clang(1.2, 118, rng), .85, .16), (clang(.8, 164, rng), 1.18, .10))
        save(out, "IS_Shot_Heavy", k, x, .97, 1.9)
    # rib, shoulder, broadside and keel guns: one hard round from the autocannon recording
    for k, (a, b) in enumerate(((0, .19), (.19, .5), (.49, .95)), 1):
        x = mix(.6, (load(src, "autocannon", a, b, .86), 0, 1), (sub(.4, 150, 48, 11), 0, .7), (load(src, "artillery", 0, .3, 1.15), 0, .45), (clang(.35, 410, rng, 16), .05, .10))
        save(out, "IS_Shot_Light", k, tail(x, rng, 1.1, 90, 1800, .28), .92, 1.6)
    # lances: a rising charge that snaps, then burnt air
    for k, f in enumerate((1.0, .92), 1):
        t = np.arange(int(.32 * SR)) / SR
        ch = np.sin(2 * np.pi * np.cumsum(180 * f + 1900 * f * (t / .32) ** 2.2) / SR) * (t / .32) ** 2 * (.7 + .3 * np.sin(2 * np.pi * 61 * t))
        x = mix(1.7, (ch, 0, .35), (load(src, "energy", .7, 2.0, 1.5 * f), .32, .65), (load(src, "howshot", 0, None, 1.25), .32, .8), (sub(1.0, 210 * f, 38, 5), .32, 1.0),
                (noise(int(.9 * SR), 2500, 9000, rng) * np.exp(-np.arange(int(.9 * SR)) / SR * 6), .34, .16))
        save(out, "IS_Shot_Lance", k, tail(x, rng, 2.0, 60, 1500, .35), .94, 1.6)
    # training a big turret: geared motor, rumbling ring, a grind that comes round; joins without a seam
    m = load(src, "motor")
    m = np.concatenate([loop(m, .3)] * 3)
    m = np.interp(np.arange(0, len(m) - 1, .55), np.arange(len(m)), m)[:int(6.35 * SR)]
    t = np.arange(len(m)) / SR
    d = filt(load(src, "diesel", 2, 2 + 6.35), 0, 260)[:len(m)]
    x = m * .7 + d * .6 + noise(len(m), 35, 120, rng) * .5 + noise(len(m), 700, 2600, rng) * .10 * (1 + np.sin(2 * np.pi * t * 2))
    save(out, "IS_Turret_Turn", 1, loop(x), .6, 1.1, False)
    # reload: hoist, tray, breech
    for k in (1, 2):
        x = mix(2.6, (m[:int(1.1 * SR)] * np.hanning(int(1.1 * SR)), 0, .45), (clang(1.2, 92 + 9 * k, rng), .95, .9), (noise(int(.5 * SR), 1500, 7000, rng) * np.exp(-np.arange(int(.5 * SR)) / SR * 9), 1.0, .22),
                (clang(1.0, 140 + 12 * k, rng), 1.55, .7), (clang(.8, 74, rng), 1.72, .9))
        save(out, "IS_Reload", k, tail(x, rng, .8, 80, 2500, .2), .8, 1.3)
    # the ship itself: a deep even drone with a slow beat, heard far below
    n = 12 * SR
    t = np.arange(n) / SR
    x = sum(a * np.sin(2 * np.pi * round(f * 12) / 12 * t + p) for f, a, p in ((31, .8, 0), (31.5, .7, 1), (46.5, .5, 2), (62, .35, 3), (93.25, .18, 1), (124.5, .1, 2)))
    x = x * .5 + noise(n, 25, 180, rng, -.6) * .9 + noise(n, 180, 900, rng, -1) * .22 * (1 + .4 * np.sin(2 * np.pi * t / 6))
    save(out, "IS_Engine_Loop", 1, x, .7, 1.0, False)


if __name__ == "__main__":
    main()
