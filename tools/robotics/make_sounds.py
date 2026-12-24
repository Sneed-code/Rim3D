#!/usr/bin/env python3
"""Robotics facility: its own three sounds, made from nothing (no samples), 48 kHz mono.

    python3 tools/robotics/make_sounds.py [out folder]      default game/Content/Rim3D/Sounds/cues

RF_Cell_Work (one of three): two robot arms: geared servo whines that follow a move, a clamp, bursts of welding crackle.
RF_Mill_Loop: a closed milling machine cutting: spindle hum, cutter chatter behind sheet metal, coolant.
RF_Printer_Loop: a metal printer: fans, a stepping gantry, a faint laser buzz. The loops join without a seam.
"""
import os
import sys
import wave

import numpy as np

SR = 48000
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def band(n, lo, hi, rng, tilt=0.0):
    """Noise between lo and hi Hz; made in the frequency domain, so it repeats after n samples without a seam."""
    f = np.fft.rfftfreq(n, 1 / SR)
    a = np.where((f > lo) & (f < hi), np.maximum(f, 1.0) ** tilt, 0.0)
    a *= 1 / (1 + np.exp(-(f - lo) / (0.08 * lo + 1))) / (1 + np.exp((f - hi) / (0.08 * hi)))
    x = np.fft.irfft(a * np.exp(2j * np.pi * rng.random(len(f))), n)
    return x / np.abs(x).max()


def servo(n, at, dur, f0, f1, rng):
    """A geared motor: speed runs up, holds and runs down; tooth mesh and its harmonics with a little wobble."""
    t = np.arange(int(dur * SR)) / SR
    v = np.clip(np.minimum(t / 0.18, (dur - t) / 0.24), 0, 1)
    v = v * v * (3 - 2 * v)
    f = f0 + (f1 - f0) * v + 5 * np.sin(2 * np.pi * 7.3 * t)
    ph = 2 * np.pi * np.cumsum(f) / SR
    s = sum(a * np.sin(ph * k + rng.random() * 6) for k, a in ((1, .5), (2.01, .32), (3, .14), (5.02, .09), (0.5, .22)))
    s += 0.25 * band(len(t), 1500, 5200, rng) * (0.6 + 0.4 * np.sin(ph * 0.25))
    out = np.zeros(n)
    i = int(at * SR)
    m = min(len(t), n - i)
    out[i:i + m] = (s * v ** 0.7)[:m]
    return out


def clank(n, at, rng, f=420, gain=1.0):
    t = np.arange(int(0.5 * SR)) / SR
    s = sum(a * np.exp(-t * d) * np.sin(2 * np.pi * f * k * t) for k, a, d in ((1, 1, 22), (2.71, .7, 30), (4.9, .5, 44), (7.3, .3, 60)))
    s += band(len(t), 300, 7000, rng) * np.exp(-t * 90) * 1.6
    out = np.zeros(n)
    i = int(at * SR)
    m = min(len(t), n - i)
    out[i:i + m] = s[:m] * gain
    return out


def weld(n, at, dur, rng):
    m = int(dur * SR)
    t = np.arange(m) / SR
    env = np.clip(np.minimum(t / 0.01, (dur - t) / 0.05), 0, 1)
    hum = np.sign(np.sin(2 * np.pi * 100 * t)) * 0.12
    pops = np.zeros(m)
    for i in np.flatnonzero(rng.random(m) < 260 / SR):
        k = min(int(rng.uniform(0.0006, 0.004) * SR), m - i)
        pops[i:i + k] += rng.normal(size=k) * np.exp(-np.arange(k) / (0.25 * k + 1)) * rng.uniform(.2, 1)
    s = (band(m, 900, 11000, rng, -0.4) * 0.35 * (0.6 + 0.4 * np.abs(np.sin(2 * np.pi * 100 * t))) + hum + pops * 0.6) * env
    out = np.zeros(n)
    i = int(at * SR)
    k = min(m, n - i)
    out[i:i + k] = s[:k]
    return out


def room(x, rng):
    """A short steel-hall tail."""
    m = int(0.9 * SR)
    ir = rng.normal(size=m) * np.exp(-np.arange(m) / SR * 6.5)
    n = len(x) + m
    wet = np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(ir, n), n)[:len(x)]
    return x + 0.16 * wet / (np.abs(wet).max() + 1e-9) * np.abs(x).max()


def save(out, cue, k, x, peak):
    d = os.path.join(out, cue)
    os.makedirs(d, exist_ok=True)
    x = np.tanh(x / np.abs(x).max() * 1.15)
    x = x / np.abs(x).max() * peak
    with wave.open(os.path.join(d, f"claude_{k}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767).astype("<i2").tobytes())
    print(cue, k, f"{len(x) / SR:.1f} s, rms {20 * np.log10(np.sqrt(np.mean(x ** 2))):.1f} dB")


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "game", "Content", "Rim3D", "Sounds", "cues")
    for k in range(1, 4):
        rng = np.random.default_rng(40 + k)
        n = int(3.4 * SR)
        x = np.zeros(n)
        t = 0.05
        for q in range(4):
            dur = rng.uniform(0.45, 0.95)
            f = rng.uniform(230, 420)
            x += servo(n, t, dur, f * 0.35, f * rng.uniform(0.95, 1.5), rng) * rng.uniform(.35, .6)
            t += dur * rng.uniform(0.75, 1.05)
        x += clank(n, 0.95 + 0.2 * k, rng, 380 + 40 * k, 0.55)
        for q in range(2 if k != 2 else 3):
            x += weld(n, 1.35 + 0.62 * q, rng.uniform(0.25, 0.5), rng) * 0.75
        fade = np.clip((n - np.arange(n)) / (0.25 * SR), 0, 1)
        save(out, "RF_Cell_Work", k, room(x, rng) * fade, 0.8)
    # Loops: whole numbers of cycles in 6 s, noise that repeats, so the ends meet.
    rng = np.random.default_rng(7)
    n = 6 * SR
    t = np.arange(n) / SR
    cut = np.clip(np.sin(2 * np.pi * t * 2 / 6) * 1.6 + 0.5, 0.12, 1)
    chat = sum(a * np.sin(2 * np.pi * f * t + p) for f, a, p in ((200, .3, 0), (400, .5, 1), (800, .34, 2), (1200, .18, .4), (2000, .10, 1.3)))
    x = 0.34 * chat * (0.55 + 0.45 * np.sin(2 * np.pi * 50 * t) ** 2) * cut + 0.35 * np.sin(2 * np.pi * 100 * t) + 0.16 * np.sin(2 * np.pi * 50 * t)
    x += 0.42 * band(n, 350, 2600, rng, -0.5) * (0.35 + 0.65 * cut) + 0.16 * band(n, 2500, 7000, rng, -0.5)
    save(out, "RF_Mill_Loop", 1, x, 0.6)
    x = 0.6 * band(n, 120, 1400, rng, -0.8) + 0.12 * np.sin(2 * np.pi * 100 * t) + 0.05 * np.sin(2 * np.pi * 2400 * t) * (np.sin(2 * np.pi * t * 4) > 0.2)
    pos = np.abs(((t * 0.5) % 1) * 2 - 1)
    f = 170 + 90 * np.round(np.sin(2 * np.pi * t / 1.5) * 2) / 2
    ph = 2 * np.pi * np.cumsum(f) / SR
    ph *= np.round(ph[-1] / (2 * np.pi)) * 2 * np.pi / ph[-1]
    x += 0.16 * np.sign(np.sin(ph)) * (pos > 0.12) * 0.6
    save(out, "RF_Printer_Loop", 1, x, 0.5)


if __name__ == "__main__":
    main()
