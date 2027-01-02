"""python3 comp.py <work> <out folder> [frame,frame..]: lays the door over film.py's plates (<work>/look built from look.cpp), then glow and the camera's curve."""
import json, os, subprocess, sys
import numpy as np, OpenEXR
from PIL import Image
from scipy.ndimage import gaussian_filter
WK, OUT = sys.argv[1:3]; ONLY = {int(x) for x in sys.argv[3].split(',')} if len(sys.argv) > 3 else None; J = json.load(open(WK + '/film.json')); W, H = J['w'], J['h']; os.makedirs(OUT, exist_ok=True); TMP = WK + '/tmp'; os.makedirs(TMP, exist_ok=True)


def load(p):
    ch = {q: c.pixels for part in OpenEXR.File(p).parts for q, c in part.channels.items()}; one = lambda e: next(v if v.ndim == 2 else v[..., 0] for q, v in ch.items() if any(x in q for x in e)).astype('f4')
    return next(v for q, v in ch.items() if q.endswith('Combined'))[..., :3].astype('f4'), np.minimum(one(('Depth', '.Z')), 3000), one(('IndexOB', 'Object Index'))


for f, fr in enumerate(J['frames']):
    if ONLY and f not in ONLY or not os.path.exists(f'{WK}/plates/{f:04d}_m.exr'): continue
    c, z, who = load(f'{WK}/plates/{f:04d}_m.exr'); seen = [load(p)[0] if os.path.exists(p := f'{WK}/plates/{f:04d}_{i}.exr') else np.zeros((H, W, 3), 'f4') for i in (1, 2)]
    names = [f'{TMP}/{q}' for q in ('scene', 'depth', 'who', 's0', 's1', 'out')]
    for n, q in zip(names, (c, z, (np.abs(who - 49) < .5).astype('f4'), *seen)): np.ascontiguousarray(q, 'f4').tofile(n)
    open(TMP + '/view.txt', 'w').write(' '.join(f'{x:.6f}' for x in (W, H, *fr['eye'], *fr['to'], J['lens'], fr['t'] + 3, *J['ends'][0], fr['open'], .17, *J['ends'][1], fr['open'], .61)))
    subprocess.check_call([WK + '/look', TMP + '/view.txt', *names]); c = np.fromfile(names[-1], 'f4').reshape(H, W, 3)
    c = np.clip(c, 0, None); hot = np.clip(np.minimum(c, 12) - 1., 0, None); s = W / 1280
    c = c + sum(q * np.stack([gaussian_filter(hot[..., i], r * s) for i in range(3)], -1) for q, r in ((.16, 3), (.10, 12))); c = np.clip(c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14), 0, 1) ** (1 / 2.2)
    Image.fromarray((c * 255 + .5).astype('u1')).save(f'{OUT}/{f:04d}.png')
