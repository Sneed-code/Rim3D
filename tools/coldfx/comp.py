"""Lays the live icy wind and its fast splinters over film.py's plates: python3 comp.py <work> <first> <last> <out folder> cam to lens
Splinters slower than 5 m/s are in the plates as solid ice; faster ones are streaks here, as a camera sees them."""
import sys, os, math, subprocess, numpy as np, OpenEXR
from PIL import Image, ImageDraw, ImageFilter
from concurrent.futures import ThreadPoolExecutor
WK, A, B, OUT = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]; CAM, TO = (np.array([float(x) for x in q.split(',')]) for q in sys.argv[5:7]); LENS = float(sys.argv[7]); os.makedirs(OUT, exist_ok=True)
WAY = os.environ.get('WAY', '0 0.9998 -0.02'); SUN = np.array([-.467, -.481, .742]); FPS = 24.; EXP = float(os.environ.get('EXP', '1'))
AHEAD = int(round(float(os.environ.get('BLAST', '.625')) * 24)); MADE = os.environ.get('MADE', WK + '/o'); WHERE = os.environ.get('PLATES', WK + '/plates')
PL = sorted(int(f[:4]) for f in os.listdir(WHERE) if f.endswith('.exr')); BI = np.loadtxt(MADE + '/bits.txt', ndmin=2)
F = TO - CAM; F /= np.linalg.norm(F); R = np.array([F[1], -F[0], 0]); R /= np.linalg.norm(R); U = np.cross(R, F); K = 18. / LENS
_c = {}


def plate(i):
    if i not in _c:
        f = OpenEXR.File(f'{WHERE}/{i:04d}.exr'); ch = {n: c.pixels for p in f.parts for n, c in p.channels.items()}
        c = next(v for n, v in ch.items() if n.endswith('Combined'))[..., :3].astype('f4'); z = next(v for n, v in ch.items() if n.endswith('Z')); z = (z if z.ndim == 2 else z[..., 0]).astype('f4'); h, w = z.shape
        from scipy.ndimage import median_filter, uniform_filter; m = median_filter(np.minimum(z, 900), 5); q = uniform_filter(m, 7); o = np.abs(np.minimum(z, 900) - m); z = np.where((uniform_filter(o, 7) > .02) & (np.abs(q - m) < .1 * m), q, np.where(o > .1 * m, m, z))  # a grass tuft's lone specks of depth would stay dark in the wind
        x = ((np.arange(w) + .5) / w * 2 - 1) * K; y = (1 - (np.arange(h) + .5) / h * 2) * K * h / w; _c[i] = c, np.minimum(z, 900) * np.sqrt(1 + x[None] ** 2 + y[:, None] ** 2)
    return _c[i]


def px(p, w, h):
    o = p - CAM; d = o @ F; return np.stack([(o @ R / d / K + 1) * w / 2, (1 - o @ U / d / K * w / h) * h / 2, np.linalg.norm(o, axis=-1), d], -1)


def fire(c, z, f):
    """Marches through fire.py's gas: what is hot glows, thin and bright at its rims, and hides little."""
    if not os.path.exists(f): return c
    d = np.load(f); T = d['heat'].astype('f4'); S = d['smoke'].astype('f4'); lo = d['low']; H = float(d['cell']); n = np.array(T.shape); h, w = z.shape
    if T.max() < .05 and S.max() < .02: return c
    q = px(np.array([lo + n * H * [a & 1, a >> 1 & 1, a >> 2] for a in range(8)]), w, h); x0, x1 = max(0, int(q[:, 0].min())), min(w, int(q[:, 0].max()) + 1); y0, y1 = max(0, int(q[:, 1].min())), min(h, int(q[:, 1].max()) + 1)
    if x1 <= x0 or y1 <= y0: return c
    x, y = np.meshgrid((np.arange(x0, x1) + .5) / w * 2 - 1, 1 - (np.arange(y0, y1) + .5) / h * 2); D = F + x[..., None] * K * R + y[..., None] * K * h / w * U; D /= np.linalg.norm(D, axis=-1, keepdims=True); a, b = q[:, 2].min(), q[:, 2].max(); Z = z[y0:y1, x0:x1]
    light = np.zeros(D.shape, 'f4'); left = np.ones(Z.shape, 'f4'); st = .012; r = np.random.default_rng(1).random(Z.shape)
    for s in np.arange(a, b, st):
        t = s + r * st; p = (CAM + D * t[..., None] - lo) / H - .5; i = np.floor(p).astype(int); ok = ((i >= 0) & (i < n - 1)).all(-1) & (t < Z)
        if not ok.any(): continue
        i, u = i[ok], (p[ok] - i[ok]).astype('f4'); hot = np.zeros(len(i), 'f4'); sm = np.zeros(len(i), 'f4')
        for k in range(8): o = np.array([k & 1, k >> 1 & 1, k >> 2]); W_ = np.prod(np.where(o, u, 1 - u), -1); j = i + o; hot += W_ * T[j[:, 0], j[:, 1], j[:, 2]]; sm += W_ * S[j[:, 0], j[:, 1], j[:, 2]]
        g = np.clip(hot * 1.5, 0, 1.6); e = np.stack([g ** 1.3, .42 * g ** 2.3, .10 * g ** 4.], -1) * 26 * np.exp(-((hot - .38) / .55) ** 2)[:, None]; k_ = 1 - np.exp(-st * (sm * 1.6 + g * 1.2)); light[ok] += left[ok][:, None] * (e * st * 3 + np.array([.10, .095, .09]) * k_[:, None]); left[ok] *= 1 - k_
    c = c.copy(); c[y0:y1, x0:x1] = c[y0:y1, x0:x1] * left[..., None] + light; return c


def frame(i):
    lo = max(p for p in PL if p <= i); hi = min([p for p in PL if p >= i] or [lo]); c, z = plate(lo)
    if hi != lo: q = plate(hi); u = (i - lo) / (hi - lo); c = c * (1 - u) + q[0] * u; z = z if u < .5 else q[1]
    h, w = z.shape; g = f'{WK}/fog/{1000 + i - AHEAD}.liv'
    c = fire(c, z, f'{MADE}/fire/{i:04d}.npz')
    if i >= AHEAD and os.path.exists(g):
        t = f'{OUT}/t{i}'; np.repeat(np.repeat(z, 2, 0), 2, 1).astype('f4').tofile(t + '.z')  # twice as fine, then evened out: its threads are thinner than a pixel
        open(t + '.txt', 'w').write(' '.join(map(str, [w * 2, h * 2, *CAM, *TO, LENS, 0, 1, *SUN, 1.25, 1.16, 1.04, .30, .38, .50, 8, .3, .2])) + ' ' + WAY)
        subprocess.run([WK + '/look', t + '.txt', g, t + '.o', t + '.z'], check=True, env=dict(os.environ, OMP_NUM_THREADS='1')); a = np.fromfile(t + '.o', 'f4').reshape(h, 2, w, 2, 4).mean((1, 3)); [os.remove(t + x) for x in ('.z', '.txt', '.o')]
        c = c * (1 - a[..., 3:]) + a[..., :3]
    b = BI[BI[:, 0] == i - AHEAD]; v = np.linalg.norm(b[:, 11:14], axis=1); b = b[(v >= 5) & (b[:, 8] <= .03)]
    if len(b):
        S = 3; im = Image.new('L', (w * S, h * S)); d = ImageDraw.Draw(im); p0 = px(b[:, 1:4], w, h); p1 = px(b[:, 1:4] - b[:, 11:14] / FPS * .30, w, h)
        for q, e, k in zip(p0, p1, b):
            if q[3] < .1 or e[3] < .1 or not (0 <= q[0] < w and 0 <= q[1] < h) or z[int(q[1]), int(q[0])] < q[2]: continue
            wide = k[8] * k[9] * 1.3 / K / q[3] * w / 2; run = math.hypot(q[0] - e[0], q[1] - e[1]); al = min(1, (wide / max(.34, wide)) * (k[8] * 2 / K / q[3] * w / 2 + wide) / max(run, 1) * 2.2 + .12); d.line([e[0] * S, e[1] * S, q[0] * S, q[1] * S], fill=int(255 * min(.55, al)), width=max(1, int(round(wide * S))))
        im = im.filter(ImageFilter.GaussianBlur(1.6)); m = np.asarray(im.resize((w, h), Image.BOX), 'f4')[..., None] / 255; c = c * (1 - m) + np.array([.95, 1.03, 1.12]) * m
    c = c * EXP; c = c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14); Image.fromarray((np.clip(c, 0, 1) ** (1 / 2.2) * 255 + .5).astype('u1')).save(f'{OUT}/{i:04d}.jpg', quality=93)


with ThreadPoolExecutor(int(os.environ.get('JOBS', '3'))) as t: list(t.map(frame, [i for i in range(A, B + 1)] if 'ONLY' not in os.environ else [int(x) for x in os.environ['ONLY'].split(',')]))
