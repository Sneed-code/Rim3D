"""Lays the meteor's sounds under a film cut from film_sim's frames, as UMeteorSubsystem plays them:
  python3 mix.py <sim out> <sound set> <out.wav> cam first-last[,first-last...]      (the sim's frames shown, one run after the other)"""
import sys, wave, numpy as np
SIM, SET, OUT = sys.argv[1:4]; CAM = np.array([float(x) for x in sys.argv[4].split(',')]); RUNS = [tuple(int(x) for x in q.split('-')) for q in sys.argv[5].split(',')]; R = 48000
rock, lump, fr = {}, {}, -1
for l in open(SIM):
    t = l.split()
    if t[0] == 'frame': fr = int(t[1])
    elif t[0] == 'rock': rock[fr] = [float(x) for x in t[1:]]
    elif t[0] == 'lump': lump.setdefault(int(t[1]), {})[fr] = [float(x) for x in t[2:]]
STRUCK = next(f for f in rock if rock[f][10] >= 0); N0 = RUNS[0][0]; N = sum(b - a + 1 for a, b in RUNS); T = np.zeros(int((N / 30 + .5) * R)); HIT = np.array(rock[STRUCK][:3])


def take(cue, k=1):
    w = wave.open(f'{SET}/Spell_{cue}/Spell_{cue}_{k:02d}.wav'); return np.frombuffer(w.readframes(w.getnframes()), '<i2') / 32768


def lay(s, frame, gain, out=0.):  # out: metres off, for the air's delay
    at = int(((frame - N0) / 30 + out / 340) * R)
    if at < 0: s = s[-at:]; at = 0
    n = min(len(s), len(T) - at)
    if n > 0: T[at:at + n] += s[:n] * gain


def fade(s, a, b): s = s.copy(); s[:a] *= np.linspace(0, 1, a); s[len(s) - b:] *= np.linspace(1, 0, b); return s


# The roar: louder and higher the nearer it is, silent the moment it strikes.
f = take('MeteorFall'); n = int((STRUCK - N0) / 30 * R); down = (N0 / 30 + np.arange(n) / R) / (STRUCK / 30); at = np.cumsum(.82 + .40 * down ** 2) % (len(f) - 1); roar = np.interp(at, np.arange(len(f)), f) * (.10 + 1.10 * down ** 3); T[:n] += fade(roar, 4000, 240) * .8
lay(take('MeteorHeave'), 0, .5); lay(take('MeteorClose'), STRUCK - 45, .9)
lay(take('MeteorPunch', 1), STRUCK, .5); lay(take('MeteorPunch', 3), STRUCK + 1, .4); lay(take('MeteorImpact', 1), STRUCK, 1.15); lay(take('MeteorRain', 1), STRUCK + 24, .75)
for i, p in lump.items():
    was = None
    for f in sorted(p):
        if p[f][4] and was is not None and not p[was][4]: far = float(np.linalg.norm(np.array(p[f][:3]) - CAM)); lay(take('MeteorLump', 1 + i % 5), f, .8 * min(1, 14 / far), 0)
        was = f
c = take('MeteorCrackle'); m = len(T) - int((STRUCK + 15 - N0) / 30 * R)
if m > 0: s = np.tile(c, m // len(c) + 1)[:m]; close = np.clip((np.arange(m) / R + .5 - (RUNS[1][1] - STRUCK) / 30 if len(RUNS) > 2 else np.zeros(m)) * 8, 0, 1); T[-m:] += fade(s, 24000, 100) * (.6 + 1.3 * close)
T = np.tanh(T * .95); T[-R // 2:] *= np.linspace(1, 0, R // 2) ** 2
w = wave.open(OUT, 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(R); w.writeframes((T * 32000).astype('<i2').tobytes()); w.close()
print(f'{len(T) / R:.2f} s, strike at {(STRUCK - N0) / 30:.2f} s, loudest {abs(T).max():.2f}, rms by second', [round(float(np.sqrt((T[i:i + R] ** 2).mean())), 3) for i in range(0, len(T), R)])
