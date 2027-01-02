"""Lays the spells' own live looks over film.py's plates: python3 comp.py <work> <spell> <out folder> [frame,frame..]
<work> holds streak and look (tools/spellfx, built as their headers say) and, for the maw, gas/ (live.cpp's steps at 24 a second)."""
import sys, os, json, math, subprocess, numpy as np, OpenEXR
from PIL import Image
from concurrent.futures import ThreadPoolExecutor
from scipy.ndimage import map_coordinates, gaussian_filter
WK, SPELL, OUT = sys.argv[1:4]; os.makedirs(OUT, exist_ok=True); J = json.load(open(f'{WK}/o/{SPELL}.json')); ALL = [int(x) for x in sys.argv[4].split(',')] if len(sys.argv) > 4 else range(J['frames'])
K0 = J.get('sky', 1.); SUN, SKY = (' '.join(f'{x * K0:.4f}' for x in q) for q in ((1.25, 1.16, 1.04), (.30, .38, .50)))
TINT = np.array([[0, 0, 0], [1, .13, .08], [.20, 1, .34], [1, .80, .16]])


if J.get('rime') and not os.path.exists(WK + '/scan.f32'):
    d = (np.asarray(Image.open(WK + '/ph/snow_02_diff.jpg').convert('RGB').resize((1024, 1024))) / 255.) ** 2.2; q = np.asarray(Image.open(WK + '/ph/snow_02_disp.jpg').convert('L').resize((1024, 1024))) / 255.; q = (q - q.min()) / np.ptp(q); np.dstack([d / d.mean((0, 1)), q]).astype('f4').tofile(WK + '/scan.f32')


def outlines(c, m):
    """M_MawOutline (MindArtCommandlet.cpp), on the finished picture: a line round each, a glow, a breath of its colour."""
    line, glow, mark = np.zeros(m.shape), np.zeros(m.shape), m.copy()
    for ring, wide in enumerate((1., 2.6, 5.)):
        for i in range(8):
            a = 2 * math.pi * (i + .33 * ring) / 8; n = np.roll(m, (round(math.sin(a) * wide * 1.15), round(math.cos(a) * wide * 1.15)), (0, 1)); d = (n != m)
            if ring == 0: line += .25 * d
            else: glow += (.07 if ring == 1 else .03) * d
            mark = np.where(m == 0, np.maximum(mark, n), mark)
    k = np.clip(np.clip(line, 0, 1) * .95 + glow * .8 + .05 * (m > 0), 0, 1)[..., None] * (mark > 0)[..., None]; return c + (TINT[mark] - c) * k


def frame(i):
    f = OpenEXR.File(f'{WK}/plates/{SPELL}/{i:04d}.exr'); ch = {n: c.pixels for p in f.parts for n, c in p.channels.items()}; c = next(v for n, v in ch.items() if n.endswith('Combined'))[..., :3].astype('f4'); z = next(v for n, v in ch.items() if n.endswith('Z')); z = np.minimum(z if z.ndim == 2 else z[..., 0], 900).astype('f4'); h, w = z.shape
    at, to, lens = J['cam'][i]; at, to = np.array(at), np.array(to); K = 18 / lens; F = to - at; F /= np.linalg.norm(F); R = np.array([F[1], -F[0], 0]); R /= np.linalg.norm(R); U = np.cross(R, F)
    x = ((np.arange(w) + .5) / w * 2 - 1) * K; y = (1 - (np.arange(h) + .5) / h * 2) * K * h / w; z = z * np.sqrt(1 + x[None] ** 2 + y[:, None] ** 2); t = f'{OUT}/t{i}'; z2 = np.repeat(np.repeat(z, 2, 0), 2, 1); z2.astype('f4').tofile(t + '.z'); env = dict(os.environ, OMP_NUM_THREADS='1'); v = ' '.join(map(str, [w * 2, h * 2, *at, *to, lens]))
    def over(c): a = np.fromfile(t + '.o', 'f4').reshape(h, 2, w, 2, 4).mean((1, 3)); return c * (1 - a[..., 3:]) + a[..., :3]
    if J.get('rime'):
        # Frost on the ground as far as the ring has run (the blizzard's own rime: tools/blizzard/look.cpp built as `rime`).
        goes, speed, reach = J['rime']; age = i / J['fps'] - goes; d_ = (F + x[None, :, None] * R + y[:, None, None] * U); d_ /= np.linalg.norm(d_, axis=2)[..., None]; P = at + d_ * z[..., None]
        if age > .03:
            sun, sky = np.array([1.25, 1.16, 1.04]) * K0, np.array([.30, .38, .50]) * K0; up = np.zeros((h, w, 3), 'f4'); up[..., 2] = 1; ground = (np.abs(P[..., 2]) < .012 * np.maximum(1, z / 8)); much = np.where(ground, -1, 0).astype('f4')[..., None]; whole = sun * .742 + sky; lit = np.clip((c.mean(2) / np.maximum(gaussian_filter(c.mean(2), 9), 1e-3)), .55, 1); np.concatenate([P, up, P, much, c / whole, c, lit[..., None]], 2).astype('f4').tofile(t + '.in')
            open(t + '.txt', 'w').write(' '.join(map(str, [w, h, *at, *to, lens, -.467, -.481, .742, *sun, *sky, 40, 0, 0, 0, max(.3, min(reach, speed * age)) * .95, 6, 0, 0, min(.46, age * 1.5), age, .37]))); subprocess.run([WK + '/rime', 'rime', t + '.txt', t + '.in', t + '.o', WK + '/scan.f32'], check=True, env=env); c = np.where(ground[..., None], np.fromfile(t + '.o', 'f4').reshape(h, w, 3), c); os.remove(t + '.in')
    # Air pushed aside: what lies behind it bends, in the game a haze ring.
    for q in J['rings'][i]:
        o = np.array(q[:3]) - at; d = o @ F
        if d < .3: continue
        px, py = (o @ R / d / K + 1) * w / 2, (1 - o @ U / d / K * w / h) * h / 2; rad = q[3] / K / d * w / 2; Y, X = np.mgrid[0:h, 0:w].astype('f4'); dx, dy = X - px, Y - py; l = np.hypot(dx, dy) + 1e-3; band = np.exp(-((l - rad) / (rad * .22 + 1)) ** 2) * q[4] * (z > d - .6); b = band * .20 * min(rad, 60) / l; c = np.stack([map_coordinates(c[..., k], [Y - dy * b, X - dx * b], order=1, mode='nearest') for k in range(3)], -1) * (1 + .10 * band[..., None])
    if J.get('air') and J['air'][i][4] > .02:
        # Held up: what lies behind them wavers, most half way out, and nothing of it glows.
        q = J['air'][i]; o = np.array(q[:3]) - at; d = o @ F; px, py, rad = (o @ R / d / K + 1) * w / 2, (1 - o @ U / d / K * w / h) * h / 2, q[3] / K / d * w / 2; Y, X = np.mgrid[0:h, 0:w].astype('f4'); u, e = (X - px) / rad, (Y - py) / rad; l = np.hypot(u, e); s = i / J['fps']
        k = q[4] * np.clip(1 - l, 0, 1) ** .5 * np.clip(l * 1.6, 0, 1) * (z > d + .25) * rad * .022; to_ = [Y + k * (np.sin(u * 9 + s * 3.1) + np.sin(e * 13 - s * 4.3 + u * 4)), X + k * (np.sin(e * 11 - s * 3.7) + np.sin(u * 15 + s * 2.9 + e * 5))]
        clear = map_coordinates((z < d + .25).astype('f4'), to_, order=1, mode='nearest') < .02; c = np.where(clear[..., None], np.stack([map_coordinates(c[..., n], to_, order=1, mode='nearest') for n in range(3)], -1), c)
    if J.get('gas'):
        # A shadowbolt's burst or a frost nova's ring: gas_<spell>/ holds live.cpp's steps.
        m = J['gas']; g = f"{WK}/gas_{SPELL}/{1000 + int(round((i / J['fps'] - m['opens']) * 24))}.liv"
        if i / J['fps'] >= m['opens'] and os.path.exists(g):
            e, l_ = at - m['at'], to - m['at']; open(t + '.txt', 'w').write(' '.join(map(str, [w * 2, h * 2, *e, *l_, lens, 0, 1, -.467, -.481, .742, *(np.array([1.25, 1.16, 1.04]) * K0), *(np.array([.30, .38, .50]) * K0), m['reach']]))); subprocess.run([WK + '/look', t + '.txt', g, t + '.o', t + '.z'], check=True, env=dict(env, **{m['look']: m['value']})); c = over(c)
    if 'maw' in J:
        m = J['maw']; age = i / J['fps'] - m['opens']
        g = f"{WK}/gas/{1000 + int(round(age * 24))}.liv"
        if age >= 0 and os.path.exists(g):
            e, l_ = at - m['at'], to - m['at']; open(t + '.txt', 'w').write(' '.join(map(str, [w * 2, h * 2, *e, *l_, lens, 0, 1, *(-.467, -.481, .742), 1.25, 1.16, 1.04, .30, .38, .50, m['reach'], .8, .3, 0, 0, 0, J['see'][i]]))); subprocess.run([WK + '/look', t + '.txt', g, t + '.o', t + '.z'], check=True, env=env); c = over(c)
    S = sorted(J['streaks'][i], key=lambda q: -np.linalg.norm((np.array(q[:3]) + q[3:6]) / 2 - at))
    if S:
        open(t + '.txt', 'w').write(f'{v} {SUN} {SKY}\n' + '\n'.join(' '.join(f'{x:.5f}' for x in q) for q in S)); subprocess.run([WK + '/streak', t + '.txt', t + '.o', t + '.z'], check=True, env=env); c = over(c)
    if J.get('strips') and J['strips'][i]:
        # Lightning: over the picture as the eye is set, with the camera's bloom.
        open(t + '.txt', 'w').write(' '.join(map(str, [w * 2, h * 2, *at, *to, lens, i / J['fps']])) + '\n' + '\n'.join(' '.join(map(str, q)) for q in J['strips'][i])); subprocess.run([WK + '/strips', t + '.txt', t + '.o', t + '.z'], check=True, env=env); b = np.fromfile(t + '.o', 'f4').reshape(h, 2, w, 2, 3).mean((1, 3)); g = np.minimum(b, 30); wide = sum(k * np.stack([gaussian_filter(g[..., n], q) for n in range(3)], -1) for k, q in ((.10, 6), (.05, 24), (.03, 70))); c = c + (b + wide) / float(os.environ.get('EXP', '1'))
    marks = next((v for n, v in ch.items() if 'IndexOB' in n or 'Object Index' in n), None)
    [os.remove(t + x) for x in ('.z', '.txt', '.o') if os.path.exists(t + x)]
    c = c * float(os.environ.get('EXP', '1')); c = c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14); c = np.clip(c, 0, 1) ** (1 / 2.2)
    if marks is not None and J['see'][i] and i / J['fps'] > J['maw']['opens'] + .15: c = outlines(c, np.rint(marks if marks.ndim == 2 else marks[..., 0]).astype(int))
    Image.fromarray((c * 255 + .5).astype('u1')).save(f'{OUT}/{i:04d}.jpg', quality=94)


with ThreadPoolExecutor(int(os.environ.get('JOBS', '4'))) as t: list(t.map(frame, ALL))
