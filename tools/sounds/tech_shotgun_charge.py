# Input: the 2026-12-01 Stable Audio takes (git show 7aa5ff2:game/Content/Rim3D/Sounds/cues/TechShotgun_Charge/<n>.wav).
# Usage: python3 tools/sounds/tech_shotgun_charge.py <old take.wav> <out.wav> <take number>
# Tech shotgun charge (sneed 2026-12-02: "more powerful, magnetic"): the old take pitched down under a rising sub-bass,
# an accelerating magnetic wub, a railgun coil spool and growing crackle, ending in a hard lock-in thunk.
import sys, wave, numpy as np
SR = 48000
def read(p):
    w = wave.open(p); a = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(np.float32) / 32768; return a
def write(p, a):
    a = np.clip(a, -1, 1); w = wave.open(p, 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
    w.writeframes((a * 32767).astype(np.int16).tobytes()); w.close()
src, out, seed = sys.argv[1], sys.argv[2], int(sys.argv[3])
rng = np.random.default_rng(seed)
T = 1.2; n = int(SR * T); t = np.arange(n) / SR; u = t / T
old = read(src)[:n]
# pitch the old take down ~4 semitones (resample), keep length by looping the tail
k = 2 ** (-4 / 12); idx = np.arange(n) * k; old = np.interp(idx, np.arange(len(old)), old)
def phase(f): return 2 * np.pi * np.cumsum(f) / SR
# sub-bass rising 38 -> 95 Hz, swelling
sub = np.sin(phase(38 + 57 * u ** 1.4)) * (0.15 + 0.55 * u ** 1.2)
# magnetic wub: a 70->140 Hz saw-ish body, amplitude wobbling 3 -> 26 Hz
body_f = 70 + 70 * u ** 1.5
body = np.sin(phase(body_f)) + 0.5 * np.sin(2 * phase(body_f)) + 0.25 * np.sin(3 * phase(body_f))
wob = 0.5 + 0.5 * np.sin(phase(3 + 23 * u ** 1.6))
body *= wob * (0.1 + 0.35 * u)
# coil spool: FM metallic whine 180 -> 1900 Hz
cf = 180 + 1720 * u ** 2.2
coil = np.sin(phase(cf) + 2.2 * np.sin(phase(cf * 1.41))) * (0.03 + 0.17 * u ** 2)
# crackle: sparse sparks getting denser
crack = np.zeros(n)
for i in range(int(60 + seed * 7)):
    pos = int(n * rng.random() ** 0.45)
    ln = int(SR * rng.uniform(0.002, 0.012))
    if pos + ln < n:
        crack[pos:pos + ln] += rng.uniform(-1, 1, ln) * np.exp(-np.arange(ln) / (ln / 4)) * (0.1 + 0.5 * u[pos])
# lock-in thunk at the end: a low knock and a short magnetic clamp
lock = np.zeros(n); s0 = int(n * 0.93); ln = n - s0; tl = np.arange(ln) / SR
lock[s0:] = (np.sin(2 * np.pi * 55 * tl) * 0.9 + rng.uniform(-1, 1, ln) * 0.25) * np.exp(-tl * 40)
mix = 0.55 * old + sub + body + coil + 0.6 * crack + lock
# soft saturation for weight, fade in a touch
mix = np.tanh(mix * 1.6) / np.tanh(1.6)
mix[:240] *= np.linspace(0, 1, 240); mix[-120:] *= np.linspace(1, 0, 120)
mix *= 0.92 / max(1e-6, np.max(np.abs(mix)))
write(out, mix)
