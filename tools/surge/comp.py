"""Lays the live fire or the bent air of a surge over film.py's plates, with the game's own looks:
  python3 comp.py <work> <shock|blast|breath> <out folder> [frame,frame..]
<work> holds o/ and plates/ (tools/spellfilm), look (tools/spellfx/look.cpp), surge (look.cpp here) and gas_blast/ or gas_breath/ (live.cpp at 24 a second)."""
import sys, os, json, math, subprocess, numpy as np, OpenEXR
from PIL import Image
from scipy.ndimage import gaussian_filter, median_filter
WK, SPELL, OUT = sys.argv[1:4]; os.makedirs(OUT, exist_ok=True); J = json.load(open(f'{WK}/o/{SPELL}.json')); ALL = [int(x) for x in sys.argv[4].split(',')] if len(sys.argv) > 4 else range(J['frames']); U, GOES, FPS = J['surge'], J['goes'], J['fps']
SUN, LIGHT, SKY = (-.467, -.481, .742), (1.25, 1.16, 1.04), (.30, .38, .50); ease = lambda a, b, x: (q := min(1, max(0, (x - a) / (b - a)))) * q * (3 - 2 * q)


def frame(i):
    f = OpenEXR.File(f'{WK}/plates/{SPELL}/{i:04d}.exr'); ch = {n: c.pixels for p in f.parts for n, c in p.channels.items()}; c = next(v for n, v in ch.items() if n.endswith('Combined'))[..., :3].astype('f4'); z = next(v for n, v in ch.items() if n.endswith('Z')); z = np.minimum(z if z.ndim == 2 else z[..., 0], 900).astype('f4'); h, w = z.shape
    eye, to, lens = J['cam'][i]; t = i / FPS - GOES; T = f'{OUT}/t{i}'
    if t >= 0 and SPELL == 'shock':
        front = J['front'][i]; spent = sum(q >= .999 * U['reach'] for q in J['front'][:i]) / FPS; force = 1 / (1 + (1 / U['far'] - 1) * min(1, max(0, (front - 1) / (U['reach'] - 1)))) * (1 - ease(.88, 1, front / U['reach'])); np.ascontiguousarray(c).tofile(T + '.c'); median_filter(z, 3).tofile(T + '.z')
        open(T + '.txt', 'w').write(' '.join(map(str, [w, h, *eye, *to, lens, *SUN, *LIGHT, *SKY, .30, .235, .165, 0, 0, .05, 0, 1, U['half'], front, force, max(0, front - 1.5) + 2.5 * spent, 3.7, 60, 2, 1 - ease(0, 1.8, spent)])))
        subprocess.run([WK + '/surge', T + '.txt', T + '.c', T + '.z', T + '.o'], check=True); c = np.fromfile(T + '.o', 'f4').reshape(h, w, 3)
    g = f'{WK}/gas_{SPELL}/{1000 + int(round(t * FPS))}.liv'
    if t >= 0 and SPELL != 'shock' and os.path.exists(g):
        k = 18 / lens; a, b = np.meshgrid((np.arange(w) + .5) / w * 2 - 1, 1 - (np.arange(h) + .5) / h * 2); (z * np.sqrt(1 + (a * k) ** 2 + (b * k * h / w) ** 2)).astype('f4').tofile(T + '.z')
        open(T + '.txt', 'w').write(' '.join(map(str, [w, h, *eye, *to, lens, .12 + .75 * ease(.15, 1.3, t), 5 if SPELL == 'blast' else 6, *SUN, *LIGHT, *SKY, U['reach'], .6, .2])))
        subprocess.run([WK + '/look', T + '.txt', g, T + '.o', T + '.z'], check=True, env={**os.environ, 'FLAME': 'ring' if SPELL == 'blast' else 'breath'}); q = np.fromfile(T + '.o', 'f4').reshape(h, w, 4); c = c * (1 - q[..., 3:]) + q[..., :3]
    for e in ('.z', '.c', '.txt', '.o'):
        if os.path.exists(T + e): os.remove(T + e)
    hot = np.clip(np.minimum(c, 12) - 1., 0, None); s = w / 1280; c = c + sum(q * np.stack([gaussian_filter(hot[..., n], r * s) for n in range(3)], -1) for q, r in ((.08, 4), (.05, 14), (.025, 48)))
    c = np.clip(c, 0, None); c = c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14); Image.fromarray((np.clip(c, 0, 1) ** (1 / 2.2) * 255 + .5).astype('u1')).save(f'{OUT}/{i:04d}.jpg', quality=94)


for i in ALL: frame(i)
