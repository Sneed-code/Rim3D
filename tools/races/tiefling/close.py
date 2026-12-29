"""One head at full size in shaped light (large soft key from the side, weak fill, a rim), through the game's own Natural curve.
    python3 close.py 0 4 [yaw=32] [s=48] [nohair] [px=4600] [ex=1]   -> close_<n>.png"""
import os
os.environ['OPENCV_IO_ENABLE_OPENEXR'] = '1'
import sys, json, subprocess, cv2
from fit import *
CV = '/mnt/project-files/eae9vc/curve/tools/look'; sys.path.insert(0, CV)
LIGHTS = [((-1.15, .55, .85), 105, 1.0), ((1.0, .1, .9), 5, 1.8), ((-.30, .42, 1.2), 5, .10), ((1.0, .75, -.95), 60, .5), ((-.8, .5, -1.0), 18, .6)]
def go(n, opt):
    g = lambda k, d: next((type(d)(o[len(k) + 1:]) for o in opt if o.startswith(k + '=')), d); P = np.load(f'{T}head_{n}.npy'); ez = np.mean([P[e][:, 2].mean() for e in EYE]); yaw = g('yaw', 32.); y0 = P[:S][abs(P[:S, 2] - ez) < .1][:, 1].mean(); cx = y0 * np.sin(np.radians(yaw)) * .25
    j = dict(data=f'{T}scene_{n}.npz', tex=f'/tmp/tf_{n}', samples=g('s', 48), sky=.05, lights=LIGHTS, k=g('k', 1.), views=[dict(dir=[yaw, 2.], px_m=g('px', 4600.), centre=[cx + g('dx', 0.), ez + g('dz', -.005)], size=[g('w', 1300), g('h', 1500)], out=f'{T}raw_{n}.png', raw=1)])
    if 'nohair' not in opt: j['hair'] = f'{T}hair_{n}.npz'
    json.dump(j, open(f'{T}jobc{n}.json', 'w')); r = subprocess.run(['blender', '-b', '--python-exit-code', '1', '-P', os.path.dirname(os.path.abspath(__file__)) + '/shot.py', '--', f'{T}jobc{n}.json'], capture_output=True, text=True)
    if 'RENDERDONE' not in r.stdout: print(r.stdout[-1500:], r.stderr[-1500:]); sys.exit(1)
    import make_curves as mc
    im = cv2.imread(f'{T}raw_{n}.png', -1).astype(float) / 65535; a = im[..., 3:] if im.shape[2] == 4 else 1; L_ = im[..., 2::-1] * g('ex', 1.) + .10 * (1 - a); tb = mc.table('natural'); out = np.concatenate([mc.through_game(tb, L_[i:i + 200]) for i in range(0, len(L_), 200)]); cv2.imwrite(f'{T}close_{n}.png', np.clip(out[..., ::-1] * 255, 0, 255))
for n in [int(a) for a in sys.argv[1:] if a.isdigit()]: go(n, sys.argv[1:])
