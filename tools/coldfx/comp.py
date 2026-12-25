"""Lays the live icy wind and its fast splinters over film.py's plates: python3 comp.py <work> <first> <last> <out folder> cam to lens
Splinters slower than 5 m/s are in the plates as solid ice; faster ones are streaks here, as a camera sees them."""
import sys, os, math, subprocess, numpy as np, OpenEXR
from PIL import Image, ImageDraw, ImageFilter
from concurrent.futures import ThreadPoolExecutor
WK, A, B, OUT = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]; CAM, TO = (np.array([float(x) for x in q.split(',')]) for q in sys.argv[5:7]); LENS = float(sys.argv[7]); os.makedirs(OUT, exist_ok=True)
WAY = os.environ.get('WAY', '0 0.9998 -0.02'); SUN = np.array([-.467, -.481, .742]); FPS = 24.; EXP = float(os.environ.get('EXP', '1'))
PL = sorted(int(f[:4]) for f in os.listdir(WK + '/plates') if f.endswith('.exr')); BI = np.loadtxt(WK + '/o/bits.txt', ndmin=2)
F = TO - CAM; F /= np.linalg.norm(F); R = np.array([F[1], -F[0], 0]); R /= np.linalg.norm(R); U = np.cross(R, F); K = 18. / LENS
_c = {}


def plate(i):
    if i not in _c:
        f = OpenEXR.File(f'{WK}/plates/{i:04d}.exr'); ch = {n: c.pixels for p in f.parts for n, c in p.channels.items()}
        c = next(v for n, v in ch.items() if n.endswith('Combined'))[..., :3].astype('f4'); z = next(v for n, v in ch.items() if n.endswith('Z')); z = (z if z.ndim == 2 else z[..., 0]).astype('f4'); h, w = z.shape
        x = ((np.arange(w) + .5) / w * 2 - 1) * K; y = (1 - (np.arange(h) + .5) / h * 2) * K * h / w; _c[i] = c, np.minimum(z, 900) * np.sqrt(1 + x[None] ** 2 + y[:, None] ** 2)
    return _c[i]


def px(p, w, h):
    o = p - CAM; d = o @ F; return np.stack([(o @ R / d / K + 1) * w / 2, (1 - o @ U / d / K * w / h) * h / 2, np.linalg.norm(o, axis=-1), d], -1)


def frame(i):
    lo = max(p for p in PL if p <= i); hi = min([p for p in PL if p >= i] or [lo]); c, z = plate(lo)
    if hi != lo: q = plate(hi); u = (i - lo) / (hi - lo); c = c * (1 - u) + q[0] * u; z = z if u < .5 else q[1]
    h, w = z.shape; g = f'{WK}/fog/{1000 + i}.liv'
    if os.path.exists(g):
        t = f'{OUT}/t{i}'; z.astype('f4').tofile(t + '.z')
        open(t + '.txt', 'w').write(' '.join(map(str, [w, h, *CAM, *TO, LENS, 0, 1, *SUN, 1.25, 1.16, 1.04, .30, .38, .50, 8, .3, .2])) + ' ' + WAY)
        subprocess.run([WK + '/look', t + '.txt', g, t + '.o', t + '.z'], check=True, env=dict(os.environ, OMP_NUM_THREADS='1')); a = np.fromfile(t + '.o', 'f4').reshape(h, w, 4); [os.remove(t + x) for x in ('.z', '.txt', '.o')]
        c = c * (1 - a[..., 3:]) + a[..., :3]
    b = BI[BI[:, 0] == i]; v = np.linalg.norm(b[:, 11:14], axis=1); b = b[v >= 5]
    if len(b):
        S = 3; im = Image.new('L', (w * S, h * S)); d = ImageDraw.Draw(im); p0 = px(b[:, 1:4], w, h); p1 = px(b[:, 1:4] - b[:, 11:14] / FPS * .30, w, h)
        for q, e, k in zip(p0, p1, b):
            if q[3] < .1 or e[3] < .1 or not (0 <= q[0] < w and 0 <= q[1] < h) or z[int(q[1]), int(q[0])] < q[2]: continue
            wide = k[8] * k[9] * 1.3 / K / q[3] * w / 2; run = math.hypot(q[0] - e[0], q[1] - e[1]); al = min(1, (wide / max(.34, wide)) * (k[8] * 2 / K / q[3] * w / 2 + wide) / max(run, 1) * 2.2 + .12); d.line([e[0] * S, e[1] * S, q[0] * S, q[1] * S], fill=int(255 * min(.55, al)), width=max(1, int(round(wide * S))))
        im = im.filter(ImageFilter.GaussianBlur(1.6)); m = np.asarray(im.resize((w, h), Image.BOX), 'f4')[..., None] / 255; c = c * (1 - m) + np.array([.95, 1.03, 1.12]) * m
    c = c * EXP; c = c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14); Image.fromarray((np.clip(c, 0, 1) ** (1 / 2.2) * 255 + .5).astype('u1')).save(f'{OUT}/{i:04d}.jpg', quality=93)


with ThreadPoolExecutor(int(os.environ.get('JOBS', '3'))) as t: list(t.map(frame, [i for i in range(A, B + 1)] if 'ONLY' not in os.environ else [int(x) for x in os.environ['ONLY'].split(',')]))
