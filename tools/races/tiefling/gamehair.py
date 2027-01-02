"""The game's own hairstyles (tools/makehuman/grow_hair.py, loosen_hair.py) grown on a fitted head, parted round its horns, for the preview pictures.
    python3 gamehair.py 0=Messy 6=Bob        -> hair_<n>.npz      (needs person.py's head_<n>.npy and horn_<n>.pkl)"""
import os, sys, json, pickle, subprocess, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); MK = HERE + '/../../makehuman/'; W = '/home/user/tf/gh/'
STYLES = {0: 'Messy', 1: 'Buzz', 2: 'Messy', 3: 'LongWavy', 4: 'Braid', 5: 'Short', 6: 'Bob', 7: 'LongWavy', 8: 'Short', 10: 'ShoulderWavy', 11: 'Short', 12: 'Ponytail', 13: 'Braid', 14: 'Bob', 15: 'ShoulderWavy'}
READ = """
import bpy, sys, numpy as np
a = sys.argv[sys.argv.index('--') + 1:]; out = {}
for k, f in enumerate(a[1:]):
    bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.wm.alembic_import(filepath=f); P, N = [], []
    for o in bpy.context.scene.objects:
        if o.type == 'CURVES': d = o.data; p = np.zeros(len(d.points) * 3, 'f4'); d.attributes['position'].data.foreach_get('vector', p); s = np.zeros(len(d.curves), 'i4'); d.curves.foreach_get('points_length', s)
        elif o.type == 'CURVE': s = np.array([len(c.points) for c in o.data.splines]); p = np.concatenate([np.array([q.co[:3] for q in c.points]) for c in o.data.splines]).ravel()
        else: continue
        M = np.array(o.matrix_world); p = p.reshape(-1, 3) @ M[:3, :3].T + M[:3, 3]; P.append(p); N.append(s)
    out[f'p{k}'] = np.concatenate(P); out[f'n{k}'] = np.concatenate(N)
np.savez(a[0], **out)
"""
def blend(*a):
    r = subprocess.run(['blender', '-b', '-noaudio', '--python-exit-code', '1', '--python', *a], capture_output=True, text=True)
    if r.returncode: sys.exit(r.stdout[-2000:] + r.stderr[-2000:])
def go(n, style):
    sys.path.insert(0, HERE); from fit import L, F, S, T; import person as PR
    P = np.load(f'{T}head_{n}.npy'); d = f'{W}{n}_{style}/'; os.makedirs(d, exist_ok=True); J = L.H.joint_verts
    with open(d + 'body.obj', 'w') as h: h.write('o body\n' + ''.join('v %.6f %.6f %.6f\n' % tuple(v) for v in P[:S]) + ''.join('f ' + ' '.join(str(i + 1) for i in dict.fromkeys(q)) + '\n' for q in F.tolist()))
    head, neck = (P[J[b]].mean(0) for b in ('head', 'neck_01')); json.dump(dict(head=head.tolist(), neck=neck.tolist()), open(d + 'joints.json', 'w'))
    if not os.path.exists(d + 'out/' + style + '.abc') or 'again' in sys.argv:
        for tool, to in (('grow_hair.py', [d + 'grown', '--no-hats']), ('loosen_hair.py', [d + 'grown', d + 'out'])): blend(MK + tool, '--', d + 'body.obj', *to, '--styles', style, '--joints', d + 'joints.json')
    open(W + 'read.py', 'w').write(READ); fs = [f for f in (d + 'out/' + style + '.abc', d + 'grown/' + style + 'Under.abc') if os.path.exists(f)]; blend(W + 'read.py', '--', d + 'raw.npz', *fs); z = np.load(d + 'raw.npz'); h = pickle.load(open(f'{T}horn_{n}.pkl', 'rb')); H = {}
    sides = [(1, 1, 1), (-1, 1, 1)] if n != 9 else [(1, 1, 1)]; ln = np.concatenate([h['line'] * s for s in sides]); rd = np.tile(h['rad'], len(sides)); ln = np.concatenate([ln[:-1] * (1 - t) + ln[1:] * t for t in (0, .5)]); rd = np.concatenate([rd[:-1]] * 2); ok = np.linalg.norm(np.diff(np.concatenate([ln, ln[-1:]]), axis=0), axis=1) < .03; from scipy.spatial import cKDTree; tr = cKDTree(ln)
    for k in range(len(fs)):
        p, m = z[f'p{k}'].astype(float), z[f'n{k}']; p = p * .01 if np.ptp(p[:, 2]) > 3 else p; p = p + (head if np.linalg.norm(p.mean(0) - head) > .5 else 0); M = 48; at = np.r_[0, np.cumsum(m)]; t = np.linspace(0, 1, M); idx = at[:-1, None] + t[None] * (m - 1)[:, None]; lo = np.minimum(idx.astype(int), (at[1:] - 2)[:, None]); w = (idx - lo)[..., None]; c = p[lo] * (1 - w) + p[lo + 1] * w
        d0, i0 = tr.query(c[:, 0]); c = c[d0 > rd[i0] * .92]      # none grows out of a horn
        for _ in range(3):       # and none goes through one: what would lies round it, its neighbours along the hair give way too
            dd, i = tr.query(c.reshape(-1, 3)); q = c.reshape(-1, 3) - ln[i]; push = np.maximum(rd[i] + .0012 - dd, 0); mv = (q / np.maximum(dd, 1e-5)[:, None] * push[:, None]).reshape(c.shape); mv[:, 0] = 0; s = np.stack([np.convolve(np.ones(M), [.25, .5, .25], 'same')] * 1)
            for _ in range(2): mv[:, 1:-1] = np.where(np.linalg.norm(mv[:, 1:-1], axis=2, keepdims=True) > 0, mv[:, 1:-1], .5 * (mv[:, :-2] + mv[:, 2:]))
            c = c + mv
        H[f'h{k}'] = c.astype('f4'); H[f'r{k}'] = (np.linspace(1, .3, M)[None] ** .7 * 5.5e-5 * np.ones((len(c), 1))).astype('f4'); print(n, style, len(c), 'hairs', c.reshape(-1, 3).min(0).round(2), c.reshape(-1, 3).max(0).round(2), 'eyes at', P[13365].round(2))
    np.savez(f'{T}hair_{n}.npz', col=np.array(PR.LOOK[n]['hair']), **H)
if __name__ == '__main__':
    os.makedirs(W, exist_ok=True)
    for a in sys.argv[1:]:
        if a == 'again': continue
        n, _, s = a.partition('='); go(int(n), s or STYLES[int(n)])
