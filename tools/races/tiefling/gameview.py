"""The game's own pieces on the game's own shapes, in plain clay: the body as the exported target files add up, a person who is part one face and part another, and
the horns, spurs and fangs as tools/races/build_parts.py lays them (basis + the skin's move at the root + the piece's own move). It shows what the painted pictures
can't: whether what the GAME gets sits right.    python3 gameview.py m|f "4:1" "0:.5,6:.5" ... [chip]   -> /home/user/tf/game_<sex>_<i>.png"""
import sys, json, gzip, subprocess, os, numpy as np
from fit import *
sys.path.insert(0, L.R + 'tools/races'); sys.path.insert(0, L.R + 'tools/makehuman')
import kinds as K
sex = sys.argv[1]; A = L.R + 'assets/mh_races/'; USUAL = dict(m=dict(weight=0., muscle=.5, frame=0.), f=dict(weight=0., muscle=.2, frame=0.)); K.USUAL.update(USUAL); B = L.base(sex); use = K.build(sex, **USUAL[sex])


def target(name):
    d = np.zeros((L.NV, 3)); r = np.array([[float(x) for x in l.split()] for l in gzip.open(A + f'{sex}_imp_{name}.target.gz', 'rt') if l[0] != '#']); d[r[:, 0].astype(int)] = np.c_[r[:, 1], -r[:, 3], r[:, 2]] * .1; return d


Z = np.load(A + f'parts_imp_{sex}.npz'); plain = np.load(A + f'skin_{sex}.npz')['p']; ends = np.cumsum(Z['size'].astype(int)); fc = [[int(i) for i in Z['corner'][a - n:a]] for a, n in zip(ends, Z['size'].astype(int))]
print('plain against the base, mm', np.round(np.abs(plain[:S] - B[:S]).max() * 1000, 2)); dd, near = cKDTree(plain[:S]).query(Z['root'], k=3); w = 1 / (dd + 2e-4) ** 2; w /= w.sum(1, keepdims=True); at = lambda d: (d[near] * w[..., None]).sum(1)
every = sum(target(k) for k in ('head', 'body', 'hands', 'feet', 'ears')); uv = np.asarray(L.H.uv)[L.H.uv_faces].reshape(-1, 4, 2); i = 0
for who in [a for a in sys.argv[2:] if ':' in a]:
    mix = {int(a.split(':')[0]): float(a.split(':')[1]) for a in who.split(',')}; move = use + every; part = Z['p'] + at(use + every)
    for f, x in mix.items(): d = target(f'face{f}'); move = move + d * x; part = part + (at(d) + Z[f'move_Face{f}']) * x
    for c, x in mix.items():
        if 'chip' in sys.argv and f'move_Chip{c}Left' in Z: part = part + Z[f'move_Chip{c}Left'] * x      # one horn broken, as the game does it: every face's own break, by its share
    P = B + move; q = dict(mat='horn', p=part, faces=fc, col=np.tile([.10, .07, .07], (len(part), 1)), rough=.5); eye = []
    for side in (0, 1): e = P[EYE[side]]; c = e.mean(0); r = .0118; t, p = np.meshgrid(np.linspace(0, np.pi, 40), np.linspace(0, 2 * np.pi, 48, endpoint=False), indexing='ij'); v = np.stack([np.sin(t) * np.cos(p), -np.cos(t), np.sin(t) * np.sin(p)], -1).reshape(-1, 3) * r + c; eye.append(dict(mat='ball', p=v, faces=[[a * 48 + b, a * 48 + (b + 1) % 48, (a + 1) * 48 + (b + 1) % 48, (a + 1) * 48 + b] for a in range(39) for b in range(48)], col=np.where((np.repeat(np.linspace(0, np.pi, 40), 48) < .5)[:, None], .05, .7) * np.ones(3), rough=.2))
    D = dict(p=P[:S], faces=F, uv=uv, parts=3); [D.__setitem__(f'part{j}', np.array(x, object)) for j, x in enumerate([q, *eye])]; np.savez(f'{T}gv.npz', **D); ez = np.mean([P[e][:, 2].mean() for e in EYE]); y0 = P[:S][abs(P[:S, 2] - ez) < .1][:, 1].mean()
    v = [dict(dir=[yaw, 2.], px_m=1900, centre=[y0 * np.sin(np.radians(yaw)), ez + .02], size=[620, 760], out=f'{T}gv_{k}.png') for k, yaw in enumerate((0, 40, 90))]; json.dump(dict(data=f'{T}gv.npz', tex='', clay=1, samples=12, views=v, k=.8), open(f'{T}gv.json', 'w'))
    r = subprocess.run(['blender', '-b', '--python-exit-code', '1', '-P', os.path.dirname(os.path.abspath(__file__)) + '/shot.py', '--', f'{T}gv.json'], capture_output=True, text=True); assert 'RENDERDONE' in r.stdout, r.stdout[-800:] + r.stderr[-800:]
    import cv2; im = np.hstack([(lambda x: (x[..., :3] * (x[..., 3:] / 255.) + 90 * (1 - x[..., 3:] / 255.)).astype('u1'))(cv2.imread(f'{T}gv_{k}.png', -1)) for k in range(3)]); cv2.imwrite(f'{T}game_{sex}_{i}.png', im); i += 1
