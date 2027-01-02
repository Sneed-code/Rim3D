"""Rime, shade and storm over film.py's plates with the game's own shader text: python3 comp.py <work> <shot> <out folder> [frame,frame..]
<work>: look (look.cpp), ph/snow_02 (Poly Haven's scanned snow)."""
import json, math, os, subprocess, sys
import numpy as np, OpenEXR
from concurrent.futures import ThreadPoolExecutor
from PIL import Image
WK, SHOT, OUT = sys.argv[1:4]; os.makedirs(OUT, exist_ok=True); J = json.load(open(f'{WK}/o/{SHOT}.json')); ALL = [int(x) for x in sys.argv[4].split(',')] if len(sys.argv) > 4 else range(J['frames'])
SUN = np.array([-.62, .50, .75]) / np.linalg.norm([-.62, .50, .75]); LIGHT = np.array([1, .93, .84]) * 3.2 / math.pi
sky = os.environ.get('SKYLIGHT'); SKY = np.array([float(x) for x in sky.split(',')]) if sky else np.array([.30, .36, .46])
scan = WK + '/scan.f32'
if not os.path.exists(scan):
    d = (np.asarray(Image.open(WK + '/ph/snow_02_diff.jpg').convert('RGB').resize((1024, 1024))) / 255.) ** 2.2; h = np.asarray(Image.open(WK + '/ph/snow_02_disp.jpg').convert('L').resize((1024, 1024))) / 255.; h = (h - h.min()) / np.ptp(h); np.dstack([d / d.mean((0, 1)), h]).astype('f4').tofile(scan)
SS = int(os.environ.get('SS', '2'))


def frame(i):
    ch = {n: c.pixels for p in OpenEXR.File(f'{WK}/plates/{SHOT}/{i:04d}.exr').parts for n, c in p.channels.items()}; get = lambda k: next(v for n, v in ch.items() if n.endswith(k))
    one = lambda k: (lambda v: v if v.ndim == 2 else v[..., 0])(get(k)).astype('f4')
    c = get('Combined')[..., :3].astype('f4'); z = one('Depth.Z'); n_ = np.stack([one('Normal.' + q) for q in 'XYZ'], -1); alb = get('DiffCol')[..., :3].astype('f4') if any(n.endswith('DiffCol') for n in ch) else get('Diffuse Color')[..., :3].astype('f4'); ob = np.rint(next(v for n, v in ch.items() if 'IndexOB' in n or 'Object Index' in n)); ob = (ob if ob.ndim == 2 else ob[..., 0]).astype(int); rest = get('Rest')[..., :3].astype('f4')
    h, w = z.shape; at, to, lens = J['cam'][i]; at, to = np.array(at), np.array(to); K = 18 / lens; F = to - at; F /= np.linalg.norm(F); R = np.array([F[1], -F[0], 0]); R /= np.linalg.norm(R); U = np.cross(R, F); x = ((np.arange(w) + .5) / w * 2 - 1) * K; y = (1 - (np.arange(h) + .5) / h * 2) * K * h / w
    d = F + x[None, :, None] * R + y[:, None, None] * U; z = np.minimum(z, 900); P = at + d * z[..., None]; ln = np.linalg.norm(d, axis=2); st = J['storm'][i]; t = f'{OUT}/t{i}'; env = dict(os.environ, OMP_NUM_THREADS='1')
    view = lambda k: ' '.join(map(str, [w * k, h * k, *at, *to, lens, *SUN, *LIGHT, *SKY, 40, 0, 0, 0, J['radius'], J['high'], st['strong'], st['gather'], st['rime'], st['clock'], .37]))
    much = np.zeros((h, w), 'f4'); much[ob == 1] = -1
    for k, a in enumerate(J['amount']): much[ob == 2 + k] = a[i]
    G = np.where((ob == 1)[..., None], P, rest); face = np.clip(n_ @ SUN, 0, None); E = c / np.maximum(alb, .03); lit = np.clip((E.mean(2) - SKY.mean() * .8) / np.maximum(face * LIGHT.mean(), .05), 0, 1) * (face > .02)
    np.concatenate([P, n_, G, much[..., None], alb, c, lit[..., None]], 2).astype('f4').tofile(t + '.in'); open(t + '.txt', 'w').write(view(1)); subprocess.run([WK + '/look', 'rime', t + '.txt', t + '.in', t + '.o', scan], check=True, env=env); m = np.fromfile(t + '.o', 'f4').reshape(h, w, 3); c = np.where((ob > 0)[..., None], m, c)
    c = np.where((ob == 60)[..., None], c + np.array([.80, .90, .98]) * SKY * .9, c)  # light goes through ice, as in the game's own ice
    z2 = np.repeat(np.repeat(z * ln, SS, 0), SS, 1); z2.astype('f4').tofile(t + '.z'); open(t + '.txt', 'w').write(view(SS)); subprocess.run([WK + '/look', t + '.txt', t + '.o', t + '.z'], check=True, env=env); a = np.fromfile(t + '.o', 'f4').reshape(h, SS, w, SS, 4).mean((1, 3)); c = c * (1 - a[..., 3:]) + a[..., :3]
    [os.remove(t + q) for q in ('.in', '.o', '.z', '.txt')]; c = c * float(os.environ.get('EXP', '.9')); c = c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14); Image.fromarray((np.clip(c, 0, 1) ** (1 / 2.2) * 255 + .5).astype('u1')).save(f'{OUT}/{i:04d}.jpg', quality=94)


with ThreadPoolExecutor(int(os.environ.get('JOBS', '4'))) as t: list(t.map(frame, ALL))
