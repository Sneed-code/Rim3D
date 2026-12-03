# Input: the 2026-12-01 Stable Audio takes (git show 7aa5ff2:game/Content/Rim3D/Sounds/cues/TechShotgun_Fire/<n>.wav).
# Usage: python3 tools/sounds/tech_shotgun_fire.py <old take.wav> <out.wav> <take number>
# Tech shotgun shot (sneed 2026-12-03: "a powerful magnetic bullet spray sound"): a railgun discharge. A hard magnetic
# snap (a falling FM zap), a chest-thump sub boom, the old take's boom and crack underneath, then the spray itself: a
# fast ripple of a few dozen supersonic slug cracks fanning out (each a tiny bright snap, panned in time, thinning out),
# a metallic coil ring and an electric fizz that dies away.
import sys, wave, numpy as np
SR = 48000
def read(p):
    w = wave.open(p); a = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(np.float32) / 32768; return a
def write(p, a):
    a = np.clip(a, -1, 1); w = wave.open(p, 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
    w.writeframes((a * 32767).astype(np.int16).tobytes()); w.close()
src, out, seed = sys.argv[1], sys.argv[2], int(sys.argv[3])
rng = np.random.default_rng(seed * 977 + 13)
T = 1.6; n = int(SR * T); t = np.arange(n) / SR
old = read(src)
old = np.pad(old, (0, max(0, n - len(old))))[:n]
def phase(f): return 2 * np.pi * np.cumsum(f) / SR
def lowpass(a, a1):
    y = np.zeros_like(a); acc = 0.0
    for i in range(len(a)):
        acc += a1 * (a[i] - acc); y[i] = acc
    return y
# magnetic snap: an FM zap falling 2400 -> 90 Hz in 90 ms
zf = 90 + 2310 * np.exp(-t / 0.025)
zap = np.sin(phase(zf) + 3.0 * np.sin(phase(zf * 1.5))) * np.exp(-t / 0.07)
# sub boom: 62 -> 34 Hz thump with a fast attack
bf = 34 + 28 * np.exp(-t / 0.08)
boom = np.sin(phase(bf)) * (1 - np.exp(-t / 0.002)) * np.exp(-t / 0.28)
# the spray: 28-40 slug cracks over ~140 ms, each a bright N-wave snap, quieter and duller as they go
spray = np.zeros(n)
count = int(rng.integers(28, 41))
for i in range(count):
    when = 0.006 + 0.14 * (rng.random() ** 1.6)
    pos = int(SR * when); ln = int(SR * rng.uniform(0.0015, 0.004))
    if pos + ln >= n:
        continue
    k = np.arange(ln) / ln
    snap = np.where(k < 0.5, 1 - 4 * k, -1 + 2 * (k - 0.5) * 2) * np.exp(-k * 3)
    snap += rng.uniform(-0.6, 0.6, ln) * np.exp(-k * 6)
    spray[pos:pos + ln] += snap * rng.uniform(0.45, 1.0) * np.exp(-when / 0.12)
# coil ring: two inharmonic metal partials ringing out
ring = (np.sin(2 * np.pi * 1310 * t) + 0.6 * np.sin(2 * np.pi * 2177 * t) + 0.35 * np.sin(2 * np.pi * 3420 * t)) * np.exp(-t / 0.35) * 0.12
# electric fizz: crackling noise bursts thinning out over ~0.9 s
fizz = rng.uniform(-1, 1, n) * (rng.random(n) < (0.25 * np.exp(-t / 0.3))) * np.exp(-t / 0.45) * 0.35
air = lowpass(rng.uniform(-1, 1, n), 0.05) * np.exp(-t / 0.5) * 0.9  # the blast's air rumble
mix = 0.75 * old + 0.55 * zap + 1.1 * boom + 0.9 * spray + ring + fizz + air
mix = np.tanh(mix * 1.8) / np.tanh(1.8)
mix[-2400:] *= np.linspace(1, 0, 2400)
mix *= 0.95 / max(1e-6, np.max(np.abs(mix)))
write(out, mix)
