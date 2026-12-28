"""Lays the storm over film.py's plates with the game's own look: python3 comp.py <work> <sim out> <look program> <out folder> cam to lens"""
import sys, os, subprocess, numpy as np, OpenEXR
from PIL import Image
from scipy.ndimage import maximum_filter, minimum_filter
WK, SIM, LOOK, OUT = sys.argv[1:5]; CAM, TO = (np.array([float(x) for x in q.split(',')]) for q in sys.argv[5:7]); LENS = float(sys.argv[7]); os.makedirs(OUT, exist_ok=True)
G = float(os.environ.get('GROUND', '0')); TOP = float(os.environ.get('TOP', '0')); storm = {}; fr = 0
for l in open(SIM):
    t = l.split()
    if t[0] == 'frame': fr = int(t[1])
    elif t[0] == 'storm': storm[fr] = [float(x) for x in t[1:]]
F = TO - CAM; F /= np.linalg.norm(F); K = 18 / LENS
for f in sorted(os.listdir(WK + '/plates')):
    ch = {n: c.pixels for p in OpenEXR.File(f'{WK}/plates/{f}').parts for n, c in p.channels.items()}; c = next(v for n, v in ch.items() if n.endswith('Combined'))[..., :3].astype('f4'); z = next(v for n, v in ch.items() if n.endswith('Z')); z = np.minimum(z if z.ndim == 2 else z[..., 0], 5000).astype('f4'); z = minimum_filter(maximum_filter(z, 3), 3); h, w = z.shape  # a blurred board's lone specks of depth would stay bright in the dust
    x = ((np.arange(w) + .5) / w * 2 - 1) * K; y = (1 - (np.arange(h) + .5) / h * 2) * K * h / w; z *= np.sqrt(1 + x[None] ** 2 + y[:, None] ** 2)
    k = storm.get(min(max(storm), int(round((int(f[:4]) - 1) * 30 / 24))))
    if k:
        sx, sy, strong, sec, core, outer, peak, wide = k; t = f'{OUT}/t'; z.astype('f4').tofile(t + '.z')
        open(t + '.txt', 'w').write(' '.join(map(str, [w, h, *CAM, *TO, LENS, -.55, .45, .70, .85, .80, .72, .42, .47, .54, .27, .215, .155, 110, sx, sy, G, core, outer, peak, 1, strong, sec, int(wide), TOP or (220 if wide else core * 11.5), .3, 1])))
        subprocess.run([LOOK, t + '.txt', t + '.o', t + '.z'], check=True); a = np.fromfile(t + '.o', 'f4').reshape(h, w, 4); c = c * (1 - a[..., 3:]) + a[..., :3]
    c = np.clip(c * float(os.environ.get('EXP', '1')), 0, None); c = c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14); Image.fromarray((np.clip(c, 0, 1) ** (1 / 2.2) * 255 + .5).astype('u1')).save(f'{OUT}/{f[:4]}.jpg', quality=94)
for e in ('.z', '.txt', '.o'):
    if os.path.exists(f'{OUT}/t{e}'): os.remove(f'{OUT}/t{e}')
