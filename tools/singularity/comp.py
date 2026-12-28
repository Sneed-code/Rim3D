"""Lays the hole over film.py's plates with the game's own look: python3 comp.py <work> <sim out> <look program> <out folder> cam to lens [frame,frame..]"""
import sys, os, subprocess, numpy as np, OpenEXR
from PIL import Image
from scipy.ndimage import gaussian_filter, median_filter
WK, SIM, LOOK, OUT = sys.argv[1:5]; CAM, TO = (np.array([float(x) for x in q.split(',')]) for q in sys.argv[5:7]); LENS = float(sys.argv[7]); ONLY = {int(x) for x in sys.argv[8].split(',')} if len(sys.argv) > 8 else None; os.makedirs(OUT, exist_ok=True); EXP = float(os.environ.get('EXP', '1')); well = {}; fr = 0
for l in open(SIM):
    t = l.split()
    if t[0] == 'frame': fr = int(t[1])
    elif t[0] == 'well': well[fr] = [float(x) for x in t[1:]]
for f in sorted(os.listdir(WK + '/plates')):
    n = int(f[:4])
    if ONLY and n not in ONLY: continue
    ch = {n_: c.pixels for p in OpenEXR.File(f'{WK}/plates/{f}').parts for n_, c in p.channels.items()}; c = next(v for q, v in ch.items() if q.endswith('Combined'))[..., :3].astype('f4'); z = next(v for q, v in ch.items() if q.endswith('Z')); z = np.minimum(z if z.ndim == 2 else z[..., 0], 5000).astype('f4'); z = median_filter(z, 5); h, w = z.shape
    k = well.get(n); dust = heat = 1.
    if not k and n > max(well):  # gravity::going: it falls in on itself, its dust thins out
        last = well[max(well)]; ago = (n - max(well) - 1) / 30
        if ago < 1.3: q = min(1, ago / .24); strong = max(1.45 * (1 - q * q), .004); dust = (1 - ago / 1.3) ** 2 / min(1, strong); heat = 1 + 1.6 * q if q < 1 else 0; k = last[:3] + [strong, last[4] + ago, last[5]]
    if k:
        x, y, up, strong, sec, spin = k[:6]; t = f'{OUT}/t'; np.ascontiguousarray(c).tofile(t + '.c'); np.ascontiguousarray(z).tofile(t + '.z')
        # The disc leans and goes round slowly, as UGravitySubsystem has it.
        ax = [.30 * np.cos(sec * .35 + .8), .30 * np.sin(sec * .35 + .8), 1.]
        size = strong if strong < 1 else 1 + .25 * (strong - 1)
        open(t + '.txt', 'w').write(' '.join(map(str, [w, h, *CAM, *TO, LENS, -.55, -.45, .62, 1.5, 1.35, 1.18, .34, .42, .54, .30, .235, .165, x, y, up, .212, 6., *ax, spin, size, sec, .31, heat, dust, 90, 2])))
        subprocess.run([LOOK, t + '.txt', t + '.c', t + '.z', t + '.o'], check=True); c = np.fromfile(t + '.o', 'f4').reshape(h, w, 3)
    c = np.clip(c * EXP, 0, None); hot = np.clip(np.minimum(c, 12) - 1., 0, None); s = w / 1280
    c = c + sum(q * np.stack([gaussian_filter(hot[..., i], r * s) for i in range(3)], -1) for q, r in ((.10, 4), (.06, 14), (.035, 48)))  # the camera's own bloom
    c = c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14); Image.fromarray((np.clip(c, 0, 1) ** (1 / 2.2) * 255 + .5).astype('u1')).save(f'{OUT}/{n:04d}.jpg', quality=94)
for e in ('.z', '.c', '.txt', '.o'):
    if os.path.exists(f'{OUT}/t{e}'): os.remove(f'{OUT}/t{e}')
