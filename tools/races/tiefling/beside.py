"""Renders one head in front and side view at the picture's own size and lays them under sneed's picture.
    python3 beside.py 0 [clay] [nohair] [k=1] [s=40]   -> beside_<n>.png"""
import sys, json, subprocess, cv2
from fit import *
def go(n, opt):
    pc = Pic(n); x0 = int(n % 8 * 2172 / 8); pm = 3 / pc.s; W, H = 813, 1086; g = lambda k, d: next((type(d)(o[len(k) + 1:]) for o in opt if o.startswith(k + '=')), d)
    cf = [(pc.x(x0) + pc.x(x0 + 271)) / 2, (pc.z(0) + pc.z(362)) / 2]; cs = [(pc.y(x0) + pc.y(x0 + 271)) / 2, (pc.zs(362) + pc.zs(724)) / 2]
    j = dict(data=f'{T}scene_{n}.npz', tex=f'/tmp/tf_{n}', clay='clay' in opt, samples=g('s', 40), k=g('k', 1.), views=[dict(dir='front', px_m=pm, centre=cf, size=[W, H], out=f'{T}b{n}_front.png'), dict(dir='side', px_m=abs(3 / (pc.y(x0 + 1) - pc.y(x0))) / 3, centre=cs, size=[W, H], out=f'{T}b{n}_side.png')])
    j['views'][1]['px_m'] = pm if not 0.8 < j['views'][1]['px_m'] / pm < 1.25 else j['views'][1]['px_m']
    if 'nohair' not in opt and ('clay' not in opt or 'mane' in opt): j['hair'] = f'{T}hair_{n}.npz'
    if 'eye' in opt:     # both eyes and the mouth, close
        P = np.load(f'{T}head_{n}.npy'); ez = np.mean([P[e][:, 2].mean() for e in EYE]); j['hair'] = ''; j['views'] = [dict(dir='front', px_m=9500, centre=[0, ez + .008], size=[1080, 560], out=f'{T}q0_{n}.png'), dict(dir='front', px_m=9500, centre=[0, P[IDS['chin'], 2] + .045], size=[800, 560], out=f'{T}q1_{n}.png')]
    json.dump(j, open(f'{T}job{n}.json', 'w')); r = subprocess.run(['blender', '-b', '--python-exit-code', '1', '-P', os.path.dirname(os.path.abspath(__file__)) + '/shot.py', '--', f'{T}job{n}.json'], capture_output=True, text=True)
    if 'RENDERDONE' not in r.stdout: print(r.stdout[-1500:], r.stderr[-1500:]); sys.exit(1)
    if 'eye' in opt: cv2.imwrite(f'{T}eye_{n}.png', np.hstack([cv2.imread(f'{T}q{i}_{n}.png') for i in (0, 1)])); return
    out = []
    for v in ('front', 'side'): im = cv2.imread(f'{T}b{n}_{v}.png', -1).astype(float); a = im[..., 3:] / 255; out.append(im[..., :3] * 1 + 0 * a if False else np.clip(im[..., :3] * a + 250 * (1 - a), 0, 255))
    own = np.hstack(out); ref = cv2.imread(f'{T}ref{n}.png'); own = cv2.resize(own, (ref.shape[1], ref.shape[0]), interpolation=cv2.INTER_AREA) if own.shape[:2] != ref.shape[:2] else own; cv2.imwrite(f'{T}beside_{n}.png', np.vstack([ref, own.astype('u1')]))
for n in [int(a) for a in sys.argv[1:] if a.isdigit()]: go(n, sys.argv[1:])
