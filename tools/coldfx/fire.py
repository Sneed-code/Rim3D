"""A fire in a drum that the icy wind puts out, for film.py: a small real gas simulation. python3 fire.py <out folder> x y z [seconds] [blast at]
Leaves <out>/fire/NNNN.npz, one a frame (heat, smoke, where the box begins and its cell); comp.py marches through them. The game draws its own fire; this one stands in for it in the film."""
import sys, os
import numpy as np
from scipy.ndimage import map_coordinates, gaussian_filter
from scipy.fft import dctn, idctn
a = sys.argv[1:]; OUT = a[0] + '/fire'; X0, Y0, Z0 = map(float, a[1:4]); SECS = float(a[4]) if len(a) > 4 else 2.2; BLAST = float(a[5]) if len(a) > 5 else .625; os.makedirs(OUT, exist_ok=True)
H = .02; N = (56, 104, 80); LOW = np.array([X0 - N[0] * H / 2, Y0 - .5, Z0 - .10]); FPS = 24; SUB = 4; DT = 1 / FPS / SUB; WARM = 1.6; R = np.random.default_rng(5)
G = np.stack(np.meshgrid(*[np.arange(n, dtype='f4') for n in N], indexing='ij')); P = LOW[:, None, None, None] + (G + .5) * H; rad = np.hypot(P[0] - X0, P[1] - Y0); up = P[2] - Z0
bed = np.exp(-(rad / .20) ** 6) * (np.abs(up - .0) < .05); V = np.zeros((3, *N), 'f4'); T = np.zeros(N, 'f4'); F = np.zeros(N, 'f4'); S = np.zeros(N, 'f4')
drum = (rad > .24) & (rad < .30) & (up < .02)
k = [2 - 2 * np.cos(np.pi * np.arange(n) / n) for n in N]; L = k[0][:, None, None] + k[1][None, :, None] + k[2][None, None, :]; L[0, 0, 0] = 1
samp = lambda f, q: map_coordinates(f, q, order=1, mode='nearest', prefilter=False)
def grad(f): return np.stack([np.gradient(f, axis=i) for i in range(3)])
n1 = [gaussian_filter(R.normal(size=N), 2.2, mode='wrap').astype('f4') for _ in range(3)]; n1 = [n / n.std() for n in n1]
t = -WARM; frame = 0; i = 0
while frame <= int(SECS * FPS):
    now = t - BLAST; blown = now > .05; q = G - V * DT / H; q2 = q
    V = np.stack([samp(v, q) for v in V]); T, F, S = samp(T, q), samp(F, q), samp(S, q)
    if not blown:
        sh = int(t * 60) % N[2]; w = np.clip(1. + .75 * np.roll(n1[0], sh, 2), 0, 2.4) * bed; F = np.maximum(F, w); T = np.maximum(T, .75 * w); V[2] += bed * 9 * DT
    burn = np.minimum(F, DT * 5.0 * (T > .18)); F -= burn; T = np.minimum(T + burn * 3.0, 1.3); S += burn * .30
    T -= DT * (2.6 * T ** 2 + 1.5 * T + .55); T = np.maximum(T, 0); S *= np.exp(-DT * .9)
    V[2] += DT * 9.5 * T; swirl = [np.roll(n1[j], int(i * 1.3) % N[2], 2) for j in range(3)]
    for j in range(3): V[j] += DT * 5. * swirl[j] * (T > .1)
    if blown:  # the wind: over the drum, from its side, cold
        s = (P[1] - Y0 + .5); on = np.clip(now * 40 - s, 0, 1) * np.exp(-np.maximum(0, now - .42) / .06) * np.clip((up + .02) / .10, 0, 1); e = 1 - np.exp(-DT * 22 * on)
        V[1] += (15 * (1 + .35 * swirl[1]) - V[1]) * e; V[0] += 2.5 * swirl[0] * e; V[2] += (1.2 * swirl[2] - .8) * e; T *= np.exp(-DT * 11 * on * (P[1] > Y0 - .3)); F *= np.exp(-DT * 9 * on)
        T *= np.exp(-DT * 3)
    c = np.stack([np.gradient(V[2], axis=1) - np.gradient(V[1], axis=2), np.gradient(V[0], axis=2) - np.gradient(V[2], axis=0), np.gradient(V[1], axis=0) - np.gradient(V[0], axis=1)]); g = grad(np.sqrt((c ** 2).sum(0))); g /= np.sqrt((g ** 2).sum(0)) + 1e-4
    V += DT * 7. * np.cross(g, c, axis=0).astype('f4'); V[:, drum] = 0; V = np.clip(V, -30, 30)
    d = sum(np.gradient(V[j], axis=j) for j in range(3)); p = idctn(dctn(-d.astype('f4'), type=2) / (L), type=2).astype('f4'); V -= grad(p).astype('f4'); V[:, drum] = 0
    t += DT; i += 1
    if t > frame / FPS - 1e-6 and i % SUB == 0 and t >= 0:
        np.savez_compressed(f'{OUT}/{frame:04d}.npz', heat=np.clip(T - .12, 0, 2).astype('f2'), smoke=S.astype('f2'), low=LOW, cell=H); print('FIRE', frame, 'hot', round(float((T > .3).sum()) * H ** 3 * 1000, 1), 'l, top', round(float(up[T > .3].max()) if (T > .3).any() else 0, 2), flush=True); frame += 1
